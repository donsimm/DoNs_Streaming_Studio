// Zeichner der Art «color_area» in der Browserquelle (P17 F3, Plan Abschnitte 5.1 bis 5.3; gleiches
// Bild wie src/render/colorarearenderer.cpp, K-07). overlay.js ruft create(s) beim Einblenden,
// render(inner, s, data) bei jedem Stand und remove(inner) beim Entfernen. Ein Canvas je Quelle,
// kColorAreaGlowMargin auf jeder Seite grösser als der Kasten (der Glow reicht darüber hinaus; der
// Kasten selbst dreht und spiegelt um seine Mitte, das Canvas mit). Von unten nach oben:
//   1. Grundschein (nur mit Glow): Strich der Breite b auf der Randlinie mit spitzen Ecken,
//      Unschärfe σ 8 (filter blur), Deckkraft 60 %, Öffnung entfernt; Maske nur bei neuer Grösse,
//      Form, Rand oder Radius, je Farbstufe eingefärbt (source-in).
//   2. Fläche oder Rahmen (gerade-ungerade-Füllung) in barColor(stepHue), ohne Stimme 195°.
//   3. Lichtlauf (nur mit Glow): Lichtpunkte aus colorAreaLights mit radialem Verlauf in der
//      aufgehellten Farbe (OKLCH L 0,90, C 0,10) in einer eigenen Ebene, Öffnung entfernt.
// Farbton und Phase kommen aus window.dssRegler (regler.js). Mit Glow wird je Bild des Browsers
// gezeichnet (requestAnimationFrame), ohne Glow nur bei neuer Farbstufe.
//
// Quellen:
//   Canvas filter (blur: Standardabweichung in Pixeln): https://developer.mozilla.org/en-US/docs/Web/API/CanvasRenderingContext2D/filter,
//     https://drafts.fxtf.org/filter-effects/#funcdef-filter-blur
//   roundRect: https://developer.mozilla.org/en-US/docs/Web/API/CanvasRenderingContext2D/roundRect
//   fill mit «evenodd»: https://developer.mozilla.org/en-US/docs/Web/API/CanvasRenderingContext2D/fill
//   globalCompositeOperation (destination-out, source-in): https://developer.mozilla.org/en-US/docs/Web/API/CanvasRenderingContext2D/globalCompositeOperation
//   createRadialGradient: https://developer.mozilla.org/en-US/docs/Web/API/CanvasRenderingContext2D/createRadialGradient
//   lineJoin «miter»: https://developer.mozilla.org/en-US/docs/Web/API/CanvasRenderingContext2D/lineJoin
//
// geometry (P17 F1, Plan 5.1 und 5.3): Umriss, Öffnung, Randlinie, Umfang, Punkt bei Bogenlänge und
// Lichtpunkte, gleiche Rechnung wie src/common/colorarea.cpp (K-06); tst_farbflaeche vergleicht
// beide. Lagen in Pixeln im Kasten der Quelle (0, 0 = links oben, y nach unten). Ein Kasten ist
// { x, y, width, height, radius }.
'use strict';

(() => {
  const kColorAreaGlowMargin = 24;
  const kColorAreaTailShare = 0.3;
  const kColorAreaTailMax = 1200;
  const kColorAreaGlowSigma = 8;
  const kColorAreaGlowOpacity = 0.6;
  const kColorAreaLightSpacing = 3;
  const kColorAreaLightMax = 400;
  const kColorAreaLightExtra = 14;
  const kColorAreaLightOpacity = 0.35;

  const inset = (box, d) => ({
    x: box.x + d, y: box.y + d,
    width: Math.max(box.width - 2 * d, 0), height: Math.max(box.height - 2 * d, 0),
    radius: Math.max(box.radius - d, 0),
  });
  const isEmpty = (box) => box.width <= 0 || box.height <= 0;

  // shape 'frame' oder 'fill' wie in der Datei
  function colorAreaGeometry(width, height, shape, border, radius) {
    width = Math.max(width, 0);
    height = Math.max(height, 0);
    const half = Math.min(width, height) / 2;
    const outer = { x: 0, y: 0, width, height, radius: Math.min(radius, half) };
    const b = Math.min(Math.max(border, 0), half);
    if (shape === 'frame')
      return { outer, opening: inset(outer, b), hasOpening: true, line: inset(outer, b / 2), border: b };
    return { outer, opening: { x: 0, y: 0, width: 0, height: 0, radius: 0 }, hasOpening: false,
             line: outer, border: b };
  }

  function roundedBoxPerimeter(box) {
    if (isEmpty(box))
      return 0;
    const r = box.radius;
    return 2 * (box.width - 2 * r) + 2 * (box.height - 2 * r) + 2 * Math.PI * r;
  }

  // Punkt bei Bogenlänge s im Uhrzeigersinn ab dem linken Ende der oberen Geraden, s modulo Umfang
  function roundedBoxPoint(box, s) {
    const perimeter = roundedBoxPerimeter(box);
    if (perimeter <= 0)
      return { x: box.x, y: box.y };
    s %= perimeter;
    if (s < 0)
      s += perimeter;
    const r = box.radius;
    const sw = box.width - 2 * r;
    const sh = box.height - 2 * r;
    const arc = Math.PI * r / 2;
    const left = box.x;
    const top = box.y;
    const right = box.x + box.width;
    const bottom = box.y + box.height;
    // [Länge, Anfang x, y, Richtung x, y, Mitte der Ecke danach x, y, Startwinkel]
    const sides = [
      [sw, left + r, top, 1, 0, right - r, top + r, -Math.PI / 2],
      [sh, right, top + r, 0, 1, right - r, bottom - r, 0],
      [sw, right - r, bottom, -1, 0, left + r, bottom - r, Math.PI / 2],
      [sh, left, bottom - r, 0, -1, left + r, top + r, Math.PI],
    ];
    for (const [length, x0, y0, dx, dy, cx, cy, angle] of sides) {
      if (s <= length)
        return { x: x0 + dx * s, y: y0 + dy * s };
      s -= length;
      if (s <= arc && r > 0) {
        const a = angle + s / r;
        return { x: cx + r * Math.cos(a), y: cy + r * Math.sin(a) };
      }
      s -= arc;
    }
    return { x: left + r, y: top };
  }

  // Lichtpunkte { x, y, radius, opacity } bei Phase 0 bis unter 1, Schweifende zuerst, Kopf zuletzt
  function colorAreaLights(geometry, phase) {
    const lights = [];
    const perimeter = roundedBoxPerimeter(geometry.line);
    if (perimeter <= 0)
      return lights;
    const tail = Math.min(perimeter * kColorAreaTailShare, kColorAreaTailMax);
    const count = Math.min(Math.floor(tail / kColorAreaLightSpacing) + 1, kColorAreaLightMax);
    const head = phase * perimeter;
    const radius = geometry.border / 2 + kColorAreaLightExtra;
    for (let i = count - 1; i >= 0; --i) {
      const back = i * kColorAreaLightSpacing;
      const u = tail > 0 ? back / tail : 0;
      const p = roundedBoxPoint(geometry.line, head - back);
      lights.push({ x: p.x, y: p.y, radius, opacity: kColorAreaLightOpacity * (1 - u) * (1 - u) });
    }
    return lights;
  }

  // Zeichnen (F3); Werte wie ColorAreaRenderer und kColorAreaDefaultHue (colorarea.h)
  const kColorAreaDefaultHue = 195;
  const kLightLightness = 0.90;
  const kLightChroma = 0.10;
  const canvases = new Set();
  let frameRequest = null;
  let listening = false;

  const clamp = (v, lo, hi) => Math.min(Math.max(v, lo), hi);
  const css = (c) => 'rgb(' + clamp(c.r, 0, 1) * 255 + ', ' + clamp(c.g, 0, 1) * 255 + ', ' + clamp(c.b, 0, 1) * 255 + ')';
  const cssAlpha = (c, a) => 'rgba(' + clamp(c.r, 0, 1) * 255 + ', ' + clamp(c.g, 0, 1) * 255 + ', ' + clamp(c.b, 0, 1) * 255 + ', ' + a + ')';
  const colors = () => window.dssBackground.colors;
  const areaColor = (hue) => colors().barColor(hue);
  const lightColor = (hue) => colors().gamutMapToSrgb({ l: kLightLightness, c: kLightChroma, h: colors().normalizeHue(hue) });

  function currentHue() {
    const regler = window.dssRegler;
    const hue = regler.stepHue(regler.now());
    return hue === null ? kColorAreaDefaultHue : hue;
  }

  // Kasten als Pfad (um d verschoben); leer zeichnet nichts
  function addBox(ctx, box, d) {
    if (isEmpty(box))
      return;
    if (box.radius > 0)
      ctx.roundRect(box.x + d, box.y + d, box.width, box.height, box.radius);
    else
      ctx.rect(box.x + d, box.y + d, box.width, box.height);
  }

  function layer(w, h) {
    const c = document.createElement('canvas');
    c.width = w;
    c.height = h;
    return c;
  }

  function clearOpening(ctx, g, d) {
    if (!g.hasOpening || isEmpty(g.opening))
      return;
    ctx.globalCompositeOperation = 'destination-out';
    ctx.fillStyle = '#000';
    ctx.beginPath();
    addBox(ctx, g.opening, d);
    ctx.fill();
    ctx.globalCompositeOperation = 'source-over';
  }

  // Grundschein: Maske je Form, eingefärbt je Farbe (st.glow)
  function glowImage(st, g, w, h, color) {
    const m = kColorAreaGlowMargin;
    const a = st.source.color_area;
    const maskKey = [w, h, a.shape, a.border, a.radius].join('|');
    let glow = st.glow;
    if (!glow || glow.maskKey !== maskKey) {
      const stroke = layer(w, h);
      const sctx = stroke.getContext('2d');
      sctx.strokeStyle = '#fff';
      sctx.lineWidth = g.border;
      sctx.lineJoin = 'miter';
      sctx.beginPath();
      addBox(sctx, g.line, m);
      sctx.stroke();
      const mask = layer(w, h);
      const mctx = mask.getContext('2d');
      mctx.filter = 'blur(' + kColorAreaGlowSigma + 'px)';
      mctx.globalAlpha = kColorAreaGlowOpacity;
      mctx.drawImage(stroke, 0, 0);
      mctx.filter = 'none';
      mctx.globalAlpha = 1;
      clearOpening(mctx, g, m);
      glow = st.glow = { maskKey, mask, colored: layer(w, h), color: null };
    }
    const colorKey = css(color);
    if (glow.color !== colorKey) {
      const cctx = glow.colored.getContext('2d');
      cctx.globalCompositeOperation = 'copy';
      cctx.drawImage(glow.mask, 0, 0);
      cctx.globalCompositeOperation = 'source-in';
      cctx.fillStyle = colorKey;
      cctx.fillRect(0, 0, w, h);
      cctx.globalCompositeOperation = 'source-over';
      glow.color = colorKey;
    }
    return glow.colored;
  }

  // Lichtlauf in eigener Ebene (st.lights), Öffnung dort entfernt
  function lightsImage(st, g, w, h, color) {
    const m = kColorAreaGlowMargin;
    if (!st.lights || st.lights.width !== w || st.lights.height !== h)
      st.lights = layer(w, h);
    const ctx = st.lights.getContext('2d');
    ctx.clearRect(0, 0, w, h);
    const regler = window.dssRegler;
    const full = css(color), mid = cssAlpha(color, 0.45), end = cssAlpha(color, 0);
    for (const light of colorAreaLights(g, regler.orbitPhase(regler.now()))) {
      const x = light.x + m, y = light.y + m;
      const gradient = ctx.createRadialGradient(x, y, 0, x, y, light.radius);
      gradient.addColorStop(0, full);
      gradient.addColorStop(0.4, mid);
      gradient.addColorStop(1, end);
      ctx.globalAlpha = light.opacity;
      ctx.fillStyle = gradient;
      ctx.beginPath();
      ctx.arc(x, y, light.radius, 0, 2 * Math.PI);
      ctx.fill();
    }
    ctx.globalAlpha = 1;
    clearOpening(ctx, g, m);
    return st.lights;
  }

  function draw(canvas, force) {
    const st = canvas.dssState;
    if (!st)
      return;
    const s = st.source, a = s.color_area;
    const hue = currentHue();
    if (!force && !a.glow && st.drawnHue === hue)
      return;
    const m = kColorAreaGlowMargin;
    const w = Math.max(s.width, 1) + 2 * m, h = Math.max(s.height, 1) + 2 * m;
    if (canvas.width !== w || canvas.height !== h) {
      canvas.width = w;
      canvas.height = h;
    }
    canvas.style.width = w + 'px';
    canvas.style.height = h + 'px';
    const ctx = canvas.getContext('2d');
    ctx.clearRect(0, 0, w, h);
    st.drawnHue = hue;
    const g = colorAreaGeometry(s.width, s.height, a.shape, a.border, a.radius);
    if (isEmpty(g.outer))
      return;
    const color = areaColor(hue);
    if (a.glow)
      ctx.drawImage(glowImage(st, g, w, h, color), 0, 0);
    ctx.fillStyle = css(color);
    ctx.beginPath();
    addBox(ctx, g.outer, m);
    if (g.hasOpening)
      addBox(ctx, g.opening, m);
    ctx.fill('evenodd');
    if (a.glow)
      ctx.drawImage(lightsImage(st, g, w, h, lightColor(hue)), 0, 0);
  }

  // Takt: je Bild des Browsers, solange eine Quelle Glow hat oder der Regler läuft
  const needsFrames = () => [...canvases].some((c) => c.dssState && c.dssState.source.color_area.glow)
    || (canvases.size > 0 && window.dssRegler.running(window.dssRegler.now()));

  function frame() {
    frameRequest = null;
    for (const c of canvases)
      draw(c, false);
    schedule();
  }

  function schedule() {
    if (frameRequest === null && needsFrames())
      frameRequest = requestAnimationFrame(frame);
  }

  function listen() {
    if (listening)
      return;
    window.dssRegler.listen(() => {
      for (const c of canvases)
        draw(c, true);
      schedule();
    });
    listening = true;
  }

  window.dssColorArea = {
    create(s) {
      listen();
      const canvas = document.createElement('canvas');
      canvas.style.position = 'absolute';
      canvas.style.display = 'block';
      canvas.style.left = -kColorAreaGlowMargin + 'px';
      canvas.style.top = -kColorAreaGlowMargin + 'px';
      canvases.add(canvas);
      return canvas;
    },
    render(inner, s, data) {
      const old = inner.dssState || {};
      inner.dssState = { source: s, glow: old.glow, lights: old.lights, drawnHue: null };
      draw(inner, true);
      schedule();
    },
    remove(inner) {
      canvases.delete(inner);
      inner.dssState = null;
    },
    geometry: {
      kColorAreaGlowMargin, kColorAreaTailShare, kColorAreaTailMax, kColorAreaGlowSigma,
      kColorAreaGlowOpacity, kColorAreaLightSpacing, kColorAreaLightMax, kColorAreaLightExtra,
      kColorAreaLightOpacity,
      colorAreaGeometry, roundedBoxPerimeter, roundedBoxPoint, colorAreaLights,
    },
  };
})();
