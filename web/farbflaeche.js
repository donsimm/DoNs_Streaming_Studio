// Zeichner der Art «color_area» in der Browserquelle (P17). Gerüst aus G2: Die Quelle bleibt
// durchsichtig, bis Spur A sie zeichnet (gleiches Bild wie src/render/colorarearenderer.cpp, K-07).
// overlay.js ruft create(s) beim Einblenden, render(inner, s, data) bei jedem Stand und
// remove(inner) beim Entfernen.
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

  window.dssColorArea = {
    create(s) {
      return document.createElement('div');
    },
    render(inner, s, data) {
    },
    remove(inner) {
    },
    geometry: {
      kColorAreaGlowMargin, kColorAreaTailShare, kColorAreaTailMax, kColorAreaGlowSigma,
      kColorAreaGlowOpacity, kColorAreaLightSpacing, kColorAreaLightMax, kColorAreaLightExtra,
      kColorAreaLightOpacity,
      colorAreaGeometry, roundedBoxPerimeter, roundedBoxPoint, colorAreaLights,
    },
  };
})();
