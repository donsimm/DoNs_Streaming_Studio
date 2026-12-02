// Zeichner der Art «background» in der Browserquelle (P16 B4, Plan Abschnitt 5.2; gleiches Bild wie
// src/render/backgroundrenderer.cpp, K-07). P17 B4 (Plan 6): zwei <canvas> übereinander in einer
// Hülle (<div class="background">), beide in Grösse des Kastens (Pixel des Overlays):
//   unten (Schichten), neu nur bei neuer Farbstufe (dssRegler.stepHue, im Durchlauf 0,5°):
//   1. Grundfarbe #0d0b0a, darüber bild.jpg mit «cover» in den Kasten
//   2. drei Farbschichten mit Verlauf 60°, je in einem Zwischen-Canvas durch ihre Maske beschnitten
//      (destination-in) und mit overlay, hard-light bzw. screen über den Grund gelegt
//   oben (durchsichtig), neu bei jedem neuen Farbton am Regler (dssRegler.hue, stufenlos):
//   3. Farbleiste über die ganze Breite ganz unten, Regler mit Schatten, weissem Ring und Füllung
// Fehlt eines der drei Bilder (null in data.background) oder ist es nicht lesbar, bleiben
// Grundfarbe und Leiste (Plan 5.1). Neu gezeichnet wird bei einem neuen Stand und je
// requestAnimationFrame nur, solange ein Übergang oder der Durchlauf läuft; sonst steht das Bild.
// Die Farben rechnet die Seite selbst mit denselben Formeln wie src/common/backgroundcolors.cpp
// (K-06); tst_bildvergleich vergleicht die Stopps beider Seiten.
// overlay.js ruft create(s) beim Einblenden, render(inner, s, data) bei jedem Stand und
// remove(inner) beim Entfernen. Den Farbton liest der Zeichner aus window.dssRegler (regler.js, P17
// G3) und zeichnet bei jedem neuen Stand neu; setVote(hue, fromHue, elapsedMs) und setClock(fn)
// leiten dorthin weiter wie BackgroundRenderer::setVote und ::setClock (Tests).
//
// Quellen (ohne Netz gesammelt, build/vorlage-p16/recherche-apis.md; nicht online nachgeprüft):
//   OKLab: https://bottosson.github.io/posts/oklab/
//   Beschneiden, Farbton «shorter»: https://www.w3.org/TR/css-color-4/ (#binsearch, #hue-interpolation)
//   Mischmodi und globalAlpha: https://www.w3.org/TR/compositing-1/
//   linear-gradient(60deg): https://www.w3.org/TR/css-images-3/#linear-gradients
//   «cover»: https://www.w3.org/TR/css-backgrounds-3/#background-size
//   shadowBlur (Gauss mit halber Unschärfe): https://html.spec.whatwg.org/multipage/canvas.html#shadows
//   requestAnimationFrame: https://html.spec.whatwg.org/multipage/imagebitmap-and-animations.html#animation-frames
'use strict';

(() => {
  // --- Farbrechnung, wie src/common/backgroundcolors.cpp ---

  const toLinear = (c) => {
    const m = Math.abs(c);
    return Math.sign(c) * (m <= 0.04045 ? m / 12.92 : Math.pow((m + 0.055) / 1.055, 2.4));
  };
  const toGamma = (c) => {
    const m = Math.abs(c);
    return Math.sign(c) * (m <= 0.0031308 ? 12.92 * m : 1.055 * Math.pow(m, 1 / 2.4) - 0.055);
  };
  const clamp = (v, lo, hi) => Math.min(Math.max(v, lo), hi);
  const clip = (c) => ({ r: clamp(c.r, 0, 1), g: clamp(c.g, 0, 1), b: clamp(c.b, 0, 1) });

  function srgbToOkLab(c) {
    const r = toLinear(c.r), g = toLinear(c.g), b = toLinear(c.b);
    const l = Math.cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const m = Math.cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const s = Math.cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    return { l: 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
             a: 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
             b: 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s };
  }

  function okLabToSrgb(c) {
    const l_ = c.l + 0.3963377774 * c.a + 0.2158037573 * c.b;
    const m_ = c.l - 0.1055613458 * c.a - 0.0638541728 * c.b;
    const s_ = c.l - 0.0894841775 * c.a - 1.2914855480 * c.b;
    const l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
    return { r: toGamma(+4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s),
             g: toGamma(-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s),
             b: toGamma(-0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s) };
  }

  function normalizeHue(hue) {
    let h = hue % 360;
    if (h < 0)
      h += 360;
    return h >= 360 ? 0 : h;
  }

  const okLabToOkLch = (c) => ({ l: c.l, c: Math.hypot(c.a, c.b), h: normalizeHue(Math.atan2(c.b, c.a) * 180 / Math.PI) });
  const okLchToOkLab = (c) => {
    const rad = c.h * Math.PI / 180;
    return { l: c.l, a: c.c * Math.cos(rad), b: c.c * Math.sin(rad) };
  };
  const deltaEOk = (x, y) => Math.hypot(x.l - y.l, x.a - y.a, x.b - y.b);
  const inSrgbGamut = (c) => [c.r, c.g, c.b].every((v) => v >= -1e-5 && v <= 1 + 1e-5);

  // CSS Color 4, «Binary Search Gamut Mapping with Local MINDE», wie gamutMapToSrgb
  function gamutMapToSrgb(color) {
    if (color.l >= 1)
      return { r: 1, g: 1, b: 1 };
    if (color.l <= 0)
      return { r: 0, g: 0, b: 0 };
    const origin = okLabToSrgb(okLchToOkLab(color));
    if (inSrgbGamut(origin))
      return clip(origin);
    const jnd = 0.02, epsilon = 0.0001;
    const current = { l: color.l, c: color.c, h: color.h };
    let clipped = clip(origin);
    let e = deltaEOk(srgbToOkLab(clipped), okLchToOkLab(current));
    if (e < jnd)
      return clipped;
    let min = 0, max = color.c, minInGamut = true;
    while (max - min > epsilon) {
      const chroma = (min + max) / 2;
      current.c = chroma;
      const candidate = okLabToSrgb(okLchToOkLab(current));
      if (minInGamut && inSrgbGamut(candidate)) {
        min = chroma;
        continue;
      }
      clipped = clip(candidate);
      e = deltaEOk(srgbToOkLab(clipped), okLchToOkLab(current));
      if (e < jnd) {
        if (jnd - e < epsilon)
          return clipped;
        minInGamut = false;
        min = chroma;
      } else {
        max = chroma;
      }
    }
    return clipped;
  }

  const kLayerStopCount = 17, kLayerMiddleStop = 0.55, kBarStopCount = 37;
  const kBarLightness = 0.75, kBarChroma = 0.15, kHueTransitionMs = 4000, kKnobRadiusFactor = 1.25, kKnobBottomGap = 1;

  // Werte der Vorlage (.hg-grund, .hg-kraeftig, .hg-glow), Plan 5.2, Punkt 2
  function layerValues(layer, s) {
    const chroma = [0.17, 0.16, 0.13];
    if (layer === 'base')
      return { lightness: [0.74, 0.82, 0.88], chroma, factor: Math.max(1, s) };
    if (layer === 'strong')
      return { lightness: [0.62, 0.68, 0.74], chroma, factor: 1.3 };
    return { lightness: [0.55, 0.6, 0.65], chroma, factor: 1.2 };
  }

  // Stopps einer Schicht ('base', 'strong', 'glow'): je 9 von 0 bis 55 % und von 55 bis 100 %, der
  // Stopp bei 55 % gemeinsam, in OKLab gemischt und erst danach beschnitten
  function layerStops(layer, hue, saturationPercent) {
    const v = layerValues(layer, saturationPercent / 100);
    const ends = [0, 1, 2].map((i) => okLchToOkLab({ l: v.lightness[i], c: v.chroma[i] * v.factor, h: normalizeHue(hue + (i - 1) * 25) }));
    const mix = (x, y, t) => ({ l: x.l + (y.l - x.l) * t, a: x.a + (y.a - x.a) * t, b: x.b + (y.b - x.b) * t });
    const perHalf = (kLayerStopCount - 1) / 2;
    const stops = [];
    for (let i = 0; i < kLayerStopCount; ++i) {
      const first = i <= perHalf;
      const t = first ? i / perHalf : (i - perHalf) / perHalf;
      const position = first ? t * kLayerMiddleStop : kLayerMiddleStop + t * (1 - kLayerMiddleStop);
      const lab = first ? mix(ends[0], ends[1], t) : mix(ends[1], ends[2], t);
      stops.push({ position, color: gamutMapToSrgb(okLabToOkLch(lab)) });
    }
    return stops;
  }

  function layerOpacity(layer, saturationPercent, glowPercent) {
    const s = saturationPercent / 100, g = glowPercent / 100;
    if (layer === 'base')
      return clamp(s, 0, 1);
    if (layer === 'strong')
      return 0.35 * clamp(s - 1, 0, 1); // --bild-kraeftig
    return 0.36 * clamp(g, 0, 1) * clamp(s, 0, 1); // --bild-schein
  }

  const barColor = (hue) => gamutMapToSrgb({ l: kBarLightness, c: kBarChroma, h: normalizeHue(hue) });

  function barStops() {
    const stops = [];
    for (let i = 0; i < kBarStopCount; ++i) {
      const t = i / (kBarStopCount - 1);
      stops.push({ position: t, color: barColor(t * 360) });
    }
    return stops;
  }

  // Kürzerer Weg, −180 bis 180; genau 180 Grad in positiver Richtung (wie hueDelta)
  function hueDelta(from, to) {
    let d = normalizeHue(to) - normalizeHue(from);
    if (d > 180)
      d -= 360;
    else if (d <= -180)
      d += 360;
    return d;
  }

  function easeInOutCubic(t) {
    t = clamp(t, 0, 1);
    if (t < 0.5)
      return 4 * t * t * t;
    const u = -2 * t + 2;
    return 1 - u * u * u / 2;
  }

  const transitionHue = (from, to, elapsedMs) => normalizeHue(from + hueDelta(from, to) * easeInOutCubic(elapsedMs / kHueTransitionMs));

  // --- Zeichnen ---

  const kBase = 'rgb(13, 11, 10)'; // #0d0b0a
  const css = (c) => 'rgb(' + clamp(c.r, 0, 1) * 255 + ', ' + clamp(c.g, 0, 1) * 255 + ', ' + clamp(c.b, 0, 1) * 255 + ')';

  const images = new Map(); // Adresse → { img, done, ok }
  const views = new Set();  // Hüllen der Quellen (P17 B4)
  let frameId = 0;          // requestAnimationFrame, 0 = steht
  let listening = false; // P17 G3: bei window.dssRegler angemeldet (erst beim Zeichnen, regler.js lädt danach)
  let layerRenders = 0;  // P17 B4: gezeichnete Schichtbilder seit dem Laden (Tests)
  let cachedBarStops = null; // die Leiste hängt nicht vom Farbton ab

  function image(url) {
    let e = images.get(url);
    if (!e) {
      e = { img: new Image(), done: false, ok: false };
      e.img.addEventListener('load', () => { e.done = true; e.ok = true; drawAll(); });
      e.img.addEventListener('error', () => {
        e.done = true;
        if (typeof report === 'function')
          report('Hintergrundbild nicht lesbar: ' + url);
        drawAll();
      });
      e.img.src = url;
      images.set(url, e);
    }
    return e;
  }

  // «cover»: kleinster Massstab, der den Kasten füllt, mittig
  function drawCover(ctx, img, w, h) {
    const scale = Math.max(w / img.naturalWidth, h / img.naturalHeight);
    const dw = img.naturalWidth * scale, dh = img.naturalHeight * scale;
    ctx.drawImage(img, (w - dw) / 2, (h - dh) / 2, dw, dh);
  }

  // linear-gradient(60deg): 0deg nach oben, im Uhrzeigersinn; Länge |W sin a| + |H cos a| durch die Mitte
  function layerGradient(ctx, w, h, stops) {
    const a = 60 * Math.PI / 180;
    const dx = Math.sin(a), dy = -Math.cos(a);
    const half = (Math.abs(w * dx) + Math.abs(h * dy)) / 2;
    const g = ctx.createLinearGradient(w / 2 - dx * half, h / 2 - dy * half, w / 2 + dx * half, h / 2 + dy * half);
    for (const stop of stops)
      g.addColorStop(stop.position, css(stop.color));
    return g;
  }

  function drawLayer(ctx, work, mask, layer, hue, bg, mode) {
    const opacity = layerOpacity(layer, bg.saturation, bg.glow);
    if (opacity <= 0)
      return;
    const w = work.width, h = work.height;
    const wctx = work.getContext('2d');
    wctx.globalCompositeOperation = 'copy';
    wctx.fillStyle = layerGradient(wctx, w, h, layerStops(layer, hue, bg.saturation));
    wctx.fillRect(0, 0, w, h);
    wctx.globalCompositeOperation = 'destination-in';
    drawCover(wctx, mask, w, h);
    ctx.globalCompositeOperation = mode;
    ctx.globalAlpha = opacity;
    ctx.drawImage(work, 0, 0);
    ctx.globalCompositeOperation = 'source-over';
    ctx.globalAlpha = 1;
  }

  // knobTrack (backgroundcolors.h): Mitte des Kreises von start (Farbton 0) bis end (360), der
  // Kreis liegt immer ganz im Kasten; der Verlauf der Leiste liegt auf derselben Bahn
  function knobTrack(w, bh) {
    const radius = kKnobRadiusFactor * bh;
    return w < 2 * radius ? { start: w / 2, end: w / 2 } : { start: radius, end: w - radius };
  }

  // Leiste und Regler: Kreis 1 px über dem unteren Rand (kKnobBottomGap); über 0/360 springt er von einem Ende der
  // Bahn zum anderen (gleiche Farbe). Ausserhalb der Bahn gehen die Enden des Verlaufs weiter
  // (Canvas: Farbe des ersten bzw. letzten Stopps).
  function drawBar(ctx, w, h, bh, hue) {
    const radius = kKnobRadiusFactor * bh;
    const track = knobTrack(w, bh);
    const bar = ctx.createLinearGradient(track.start, 0, track.end, 0);
    if (!cachedBarStops)
      cachedBarStops = barStops();
    for (const stop of cachedBarStops)
      bar.addColorStop(stop.position, css(stop.color));
    ctx.fillStyle = bar;
    ctx.fillRect(0, h - bh, w, bh);
    const cy = h - radius - kKnobBottomGap;
    const cx = track.start + normalizeHue(hue) / 360 * (track.end - track.start);
    ctx.save();
    ctx.shadowColor = 'rgba(0, 0, 0, 0.4)';
    ctx.shadowBlur = 0.5 * bh;
    ctx.shadowOffsetX = 0;
    ctx.shadowOffsetY = 0;
    ctx.fillStyle = '#ffffff';
    ctx.beginPath();
    ctx.arc(cx, cy, radius, 0, 2 * Math.PI);
    ctx.fill();
    ctx.restore();
    ctx.fillStyle = css(barColor(hue));
    ctx.beginPath();
    ctx.arc(cx, cy, radius - 0.25 * bh, 0, 2 * Math.PI);
    ctx.fill();
  }

  // P17 G3/B4: Farbton nur aus window.dssRegler (Plan 3.4), wie BackgroundRenderer::layerHue und
  // ::currentHue: Schichten aus stepHue, Regler aus hue (beide zum selben Zeitpunkt); bei «Fest» und
  // ohne Stimme der Farbton der Quelle, auch im Durchlauf
  function currentHues(bg) {
    const regler = window.dssRegler;
    if (bg.hue_mode !== 'vote')
      return { layer: bg.hue, knob: bg.hue };
    const now = regler.now();
    const knob = regler.hue(now);
    return knob === null ? { layer: bg.hue, knob: bg.hue } : { layer: regler.stepHue(now), knob };
  }

  const running = () => window.dssRegler.running(window.dssRegler.now());

  // Neuer Stand des Reglers: zeichnen, was sich geändert hat, und den Takt neu beginnen
  function reglerChanged() {
    if (frameId)
      cancelAnimationFrame(frameId);
    frame();
  }

  function listen() {
    if (listening)
      return;
    window.dssRegler.listen(reglerChanged);
    listening = true;
  }

  // Grösse setzen; true, wenn sie sich geändert hat (der Inhalt ist dann gelöscht)
  function resize(canvas, w, h) {
    if (canvas.width === w && canvas.height === h)
      return false;
    canvas.width = w;
    canvas.height = h;
    return true;
  }

  function drawLayers(st, bg, w, h, files, ok, hue) {
    const ctx = st.layers.getContext('2d');
    ctx.globalCompositeOperation = 'source-over';
    ctx.globalAlpha = 1;
    ctx.fillStyle = kBase;
    ctx.fillRect(0, 0, w, h);
    if (ok) {
      drawCover(ctx, files[0].img, w, h);
      if (!st.work || st.work.width !== w || st.work.height !== h) {
        st.work = document.createElement('canvas');
        st.work.width = w;
        st.work.height = h;
      }
      drawLayer(ctx, st.work, files[1].img, 'base', hue, bg, 'overlay');
      drawLayer(ctx, st.work, files[1].img, 'strong', hue, bg, 'hard-light');
      drawLayer(ctx, st.work, files[2].img, 'glow', hue, bg, 'screen');
    }
    ++layerRenders;
  }

  // force: neuer Stand der Quelle oder neues Bild; sonst nur, was sich geändert hat
  function draw(view, force) {
    const st = view.dssState;
    if (!st)
      return;
    const s = st.source, bg = s.background;
    const hues = currentHues(bg);
    const refs = st.refs;
    const files = refs.every((r) => r !== null) ? refs.map(image) : null;
    const complete = !files || files.every((f) => f.done);
    const ok = files && files.every((f) => f.ok);
    const w = Math.max(s.width, 1), h = Math.max(s.height, 1);
    const resized = resize(st.layers, w, h) | resize(st.top, w, h);
    const layerKey = [hues.layer, ok].join('|');
    if (force || resized || st.layerKey !== layerKey) {
      drawLayers(st, bg, w, h, files, ok, hues.layer);
      st.layerKey = layerKey;
    }
    const topKey = bg.bar ? hues.knob : null;
    if (force || resized || st.topKey !== topKey) {
      const ctx = st.top.getContext('2d');
      ctx.clearRect(0, 0, w, h);
      if (bg.bar)
        drawBar(ctx, w, h, bg.bar_height, hues.knob);
      st.topKey = topKey;
    }
    st.complete = complete;
  }

  function drawAll() {
    for (const v of views)
      draw(v, true);
  }

  // Ein Bild: Lief beim Start des Bildes etwas, folgt ein weiteres. So zeigt das letzte Bild nach dem
  // Ende eines Übergangs den Zielfarbton genau.
  function frame() {
    frameId = 0;
    const more = running();
    for (const v of views)
      draw(v, false);
    if (more && views.size > 0)
      frameId = requestAnimationFrame(frame);
  }

  function canvasLayer() {
    const c = document.createElement('canvas');
    c.style.position = 'absolute';
    c.style.left = '0';
    c.style.top = '0';
    c.style.display = 'block';
    c.style.width = '100%';
    c.style.height = '100%';
    return c;
  }

  window.dssBackground = {
    create(s) {
      listen();
      const view = document.createElement('div');
      view.className = 'background';
      view.style.position = 'absolute';
      view.style.left = '0';
      view.style.top = '0';
      view.style.width = '100%';
      view.style.height = '100%';
      view.dssLayers = view.appendChild(canvasLayer());
      view.dssTop = view.appendChild(canvasLayer());
      views.add(view);
      return view;
    },
    render(inner, s, data) {
      const b = data.background || {};
      const old = inner.dssState || {};
      inner.dssState = { source: s, refs: [b.image || null, b.waves || null, b.glow || null], work: old.work,
                         layers: inner.dssLayers, top: inner.dssTop };
      draw(inner, true);
      // Kam der Stand des Reglers vor der ersten Quelle, läuft der Takt noch nicht
      if (!frameId && running())
        frameId = requestAnimationFrame(frame);
    },
    remove(inner) {
      views.delete(inner);
      inner.dssState = null;
    },
    // P17 B4: gezeichnete Schichtbilder seit dem Laden (Tests: neu nur bei neuer Farbstufe)
    layerRenders: () => layerRenders,
    // Weiterleitung an window.dssRegler (Tests aus P16); zeichnet auch ohne Anmeldung neu
    setVote(hue, fromHue, elapsedMs) {
      listen();
      window.dssRegler.setVote(hue, fromHue, elapsedMs);
    },
    setClock(fn) {
      window.dssRegler.setClock(fn);
    },
    // Alle Quellen gezeichnet, ihre Bilder geladen oder gescheitert (Tests)
    ready() {
      return [...views].every((v) => v.dssState && v.dssState.complete);
    },
    colors: { layerStops, layerOpacity, barStops, barColor, normalizeHue, hueDelta, easeInOutCubic, transitionHue,
              gamutMapToSrgb }, // P17 A (F3): Lichtfarbe der Farbfläche
  };
})();
