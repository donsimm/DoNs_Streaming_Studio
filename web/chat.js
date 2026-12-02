// Zeichner der Art «chat» in der Browserquelle (P16 A7, Plan 4.1). Zeichnet den fertigen Stand
// des Kerns (SSE «chat», docs/08-kern-schnittstelle.md, «Chat-Quelle»; K-04: nie selbst umbrechen)
// wie der Editor (src/render/chatrenderer.cpp, K-07): Kopfzeile mit Symbol und Name, Textzeilen,
// Emotes (Zero-Width über dem vorigen), GIFs, Schatten, Einblenden, Ausblenden und Nachrücken.
// overlay.js ruft create(s) beim Einblenden, render(inner, s, data) bei jedem Stand des Overlays,
// remove(inner) beim Entfernen und update(data) bei jedem «chat». setClock(fn) ersetzt die Uhr
// (Prüfungen, wie ChatRenderer::setClock).
//
// Gleiche Formeln wie dss_common (K-06): chatEaseOut, chatMessageOpacity (chatfeed.h),
// chatRiseOffset, chatIconRect, kYouTubeBoxFactor, kShadow* (chatlayout.h).
//   - Alter = age_ms + Zeit seit dem Empfang; Deckkraft chatMessageOpacity(0, Alter, fade_at_ms / 1000).
//   - Nachrücken: alle Nachrichten um (1 − ease-out(Alter der neuesten / 250 ms)) × (height der
//     neuesten + 0,75 × font_size) tiefer als top; was über den Kasten geht, ist abgeschnitten. Bei
//     chat.newest_at top (P17 C2) gespiegelt: um denselben Betrag höher, die neueste kommt von oben.
//   - Symbol: Datei mit Seitenverhältnis im Quadrat icon_size (YouTube × kYouTubeBoxFactor), mittig
//     auf dem Platz icon_size; ohne Schatten. Die Grösse der Datei wie Qt (QSvgRenderer::defaultSize):
//     width/height des Wurzelelements, sonst viewBox.
//   - Schatten: SVG-Filter auf Text, Namen, Emotes und GIFs zusammen (eine Ebene wie im Editor):
//     Alpha nach Gauss-Unschärfe mit Standardabweichung kShadowBlur / 2 = 1,5 px, 1 px nach unten,
//     Schwarz mit 55 %; Filterbereich = Kasten (ausserhalb durchsichtig wie im Editor).
//   - Schriften: dieselbe Datei als FontFace ohne Angabe von Gewicht und Stil; Chromium nimmt die
//     Datei, wie sie ist (Gewicht aus der Datei, wie der Editor aus usWeightClass).
//   - Der Kern nennt nur Bilder, die er hat (P16 N1, sonst steht das Wort im Text). Fehlt ein
//     genanntes Bild trotzdem (404), bleibt sein Platz frei. Fehlt eine Schrift, zeichnet die Quelle
//     nichts (wie der Editor).
//   - Animierte Bilder (GIF, animiertes WebP) spielt das Bild-Element des Browsers selbst ab.
//
// Quellen:
//   SVG filter, feGaussianBlur (stdDeviation), feOffset, feComponentTransfer, feMerge, SourceAlpha:
//     https://drafts.fxtf.org/filter-effects/
//   SVG image (href, preserveAspectRatio): https://www.w3.org/TR/SVG2/embedded.html#ImageElement
//   Gruppen-Deckkraft (opacity): https://www.w3.org/TR/css-color-4/#transparency
//   FontFace, document.fonts: https://drafts.csswg.org/css-font-loading/
//   DOMParser: https://html.spec.whatwg.org/multipage/dynamic-markup-insertion.html#dom-parsing-and-serialization
//   requestAnimationFrame: https://html.spec.whatwg.org/multipage/imagebitmap-and-animations.html#animation-frames
'use strict';

(() => {
  const SVG = 'http://www.w3.org/2000/svg';
  // chatfeed.h und chatlayout.h
  const kFadeInMs = 250;
  const kFadeOutMs = 1000;
  const kMessageGapFactor = 0.75;
  const kYouTubeBoxFactor = 515.868 / (396.570 - 119.168);
  const kShadowOffsetY = 1.0;
  const kShadowBlur = 3.0;
  const kShadowAlpha = 0.55;

  const views = new Map();   // Kennung der Quelle → Ansicht (create)
  let chat = {};             // Kennung der Quelle → { messages, received }
  const fonts = new Map();   // Verweis media/… → { family, state: 'loading'|'ok'|'error' }
  const symbols = new Map(); // twitch|youtube → { state: 'loading'|'ok'|'missing', href, width, height }
  let filters = 0;
  let frame = 0;
  let timer = 0;
  let clock = () => performance.now(); // P17 C2: fest in Prüfungen (setClock), wie ChatRenderer::setClock

  function say(text) {
    if (typeof report === 'function') // overlay.js
      report(text);
  }

  function clamp01(t) {
    return Math.min(1, Math.max(0, t));
  }

  // chatEaseOut
  function easeOut(t) {
    const u = 1 - clamp01(t);
    return 1 - u * u * u;
  }

  // chatMessageOpacity(0, ageMs, fadeAfterS)
  function messageOpacity(ageMs, fadeAfterS) {
    const fadeIn = clamp01(ageMs / kFadeInMs);
    if (fadeAfterS <= 0)
      return fadeIn;
    return Math.min(fadeIn, clamp01(1 - (ageMs - fadeAfterS * 1000) / kFadeOutMs));
  }

  // chatRiseOffset, bei newest_at top gespiegelt (P17 C2)
  function riseOffset(newestAgeMs, newestHeight, fontSize, newestAt) {
    const sign = newestAt === 'top' ? -1 : 1;
    return sign * (1 - easeOut(newestAgeMs / kFadeInMs)) * (newestHeight + fontSize * kMessageGapFactor);
  }

  // chatIconRect
  function iconRect(iconSize, fileWidth, fileHeight, youtube) {
    if (iconSize <= 0 || fileWidth <= 0 || fileHeight <= 0)
      return null;
    const side = iconSize * (youtube ? kYouTubeBoxFactor : 1);
    const scale = Math.min(side / fileWidth, side / fileHeight);
    const w = fileWidth * scale;
    const h = fileHeight * scale;
    return { x: (iconSize - w) / 2, y: (iconSize - h) / 2, width: w, height: h };
  }

  function el(name, attributes) {
    const e = document.createElementNS(SVG, name);
    for (const [k, v] of Object.entries(attributes || {}))
      e.setAttribute(k, v);
    return e;
  }

  // Alles neu aufbauen (Schrift oder Symbol ist da)
  function rebuildAll() {
    for (const v of views.values()) {
      clearMessages(v);
      sync(v);
    }
  }

  function font(file) {
    let f = fonts.get(file);
    if (f)
      return f;
    f = { family: 'dss-chat-' + file.replace(/[^a-z0-9]/gi, ''), state: 'loading' };
    fonts.set(file, f);
    const face = new FontFace(f.family, 'url("' + file + '")');
    face.load().then(() => {
      document.fonts.add(face);
      f.state = 'ok';
      rebuildAll();
    }, () => {
      f.state = 'error';
      say('Schrift nicht lesbar: ' + file);
    });
    return f;
  }

  // Grösse einer SVG-Datei wie QSvgRenderer::defaultSize: width/height, sonst viewBox
  function svgSize(text) {
    const root = new DOMParser().parseFromString(text, 'image/svg+xml').documentElement;
    if (!root || root.localName !== 'svg')
      return null;
    const length = (name) => {
      const value = root.getAttribute(name);
      return value && !value.trim().endsWith('%') ? parseFloat(value) : NaN;
    };
    let w = length('width');
    let h = length('height');
    if (!(w > 0 && h > 0)) {
      const box = (root.getAttribute('viewBox') || '').trim().split(/[\s,]+/).map(Number);
      w = box[2];
      h = box[3];
    }
    return w > 0 && h > 0 ? { width: w, height: h } : null;
  }

  function symbol(platform) {
    let e = symbols.get(platform);
    if (e)
      return e;
    e = { state: 'loading', href: '', width: 0, height: 0 };
    symbols.set(platform, e);
    const file = 'symbol/' + platform + '-farbig.svg';
    fetch(file).then((r) => (r.ok ? r.text() : Promise.reject(new Error('HTTP ' + r.status)))).then((text) => {
      const size = svgSize(text);
      if (!size)
        throw new Error('ohne Grösse');
      e.href = 'data:image/svg+xml;charset=utf-8,' + encodeURIComponent(text);
      e.width = size.width;
      e.height = size.height;
      e.state = 'ok';
      rebuildAll();
    }).catch((error) => {
      e.state = 'missing';
      say('Symbol nicht lesbar: ' + file + ' (' + error.message + ')');
    });
    return e;
  }

  // Bild eines Emotes oder GIFs vom Kern, gestreckt in den Kasten
  function image(key, x, y, width, height) {
    const i = el('image', { x, y, width, height, preserveAspectRatio: 'none' });
    i.dssDone = false;
    const done = () => { i.dssDone = true; };
    i.addEventListener('load', done);
    i.addEventListener('error', done); // Platz bleibt frei
    i.setAttribute('href', 'chat-bild/' + key);
    return i;
  }

  function text(x, y, content, family, size, fill) {
    const t = el('text', { x, y, fill });
    t.style.fontFamily = '"' + family + '"';
    t.style.fontSize = size + 'px';
    t.textContent = content;
    return t;
  }

  function create(s) {
    const svg = el('svg');
    const id = 'dss-chat-schatten-' + (++filters);
    const filter = el('filter', { id, filterUnits: 'userSpaceOnUse', x: 0, y: 0, 'color-interpolation-filters': 'sRGB' });
    const transfer = el('feComponentTransfer');
    transfer.appendChild(el('feFuncA', { type: 'linear', slope: kShadowAlpha }));
    const merge = el('feMerge');
    merge.append(el('feMergeNode'), el('feMergeNode', { in: 'SourceGraphic' }));
    filter.append(el('feGaussianBlur', { in: 'SourceAlpha', stdDeviation: kShadowBlur / 2 }),
                  el('feOffset', { dy: kShadowOffsetY }), transfer, merge);
    const defs = el('defs');
    defs.appendChild(filter);
    const content = el('g');
    const icons = el('g'); // Symbole ohne Schatten darüber
    svg.append(defs, content, icons);
    svg.dssView = { id: s.id, s, key: '', filterId: id, filter, content, icons, messages: new Map() };
    return svg;
  }

  function clearMessages(v) {
    for (const e of v.messages.values()) {
      e.content.remove();
      if (e.icon)
        e.icon.remove();
    }
    v.messages.clear();
  }

  // Unveränderliche Teile einer Nachricht (ohne Alter und Lage im Kasten)
  function messageKey(m) {
    const { age_ms: age, top, ...rest } = m;
    return JSON.stringify(rest);
  }

  function buildMessage(v, m, textFont, nameFont) {
    const c = v.s.chat;
    const content = el('g');
    content.appendChild(text(m.name_x, m.name_baseline, m.name, nameFont.family, c.font_size, m.name_color));
    for (const line of m.lines) {
      for (const run of line.runs) {
        if (run.emote === undefined) {
          const t = text(run.x, line.y + m.text_baseline, run.text, textFont.family, c.font_size, c.text_color);
          t.dssWidth = run.width; // Breite nach dem Kern, für Prüfungen (Reserve beim Umbruch)
          content.appendChild(t);
        } else { // senkrecht mittig in der Zeile; Zero-Width kommt danach, also darüber
          content.appendChild(image(run.emote, run.x, line.y + (m.line_height - run.height) / 2, run.width, run.height));
        }
      }
    }
    for (const g of m.gifs)
      content.appendChild(image(g.gif, g.x, g.y, g.width, g.height));
    let icon = null;
    if (m.icon) {
      const file = symbol(m.platform);
      const r = file.state === 'ok' ? iconRect(m.icon_size, file.width, file.height, m.platform === 'youtube') : null;
      if (r) {
        icon = el('g');
        const i = el('image', { x: r.x, y: r.y, width: r.width, height: r.height, preserveAspectRatio: 'none' });
        i.setAttribute('href', file.href);
        icon.appendChild(i);
      }
    }
    return { key: messageKey(m), content, icon };
  }

  // Nachrichten der Quelle an den Stand anpassen (nur Neues bauen, Weggefallenes entfernen)
  function sync(v) {
    const c = v.s.chat;
    const textFont = font(c.font_file);
    const nameFont = font(c.name_font_file);
    const state = chat[v.id];
    if (textFont.state !== 'ok' || nameFont.state !== 'ok' || !state) {
      clearMessages(v);
      schedule();
      return;
    }
    const ids = new Set();
    for (const m of state.messages) {
      ids.add(m.id);
      let e = v.messages.get(m.id);
      if (e && e.key !== messageKey(m)) {
        e.content.remove();
        if (e.icon)
          e.icon.remove();
        e = undefined;
      }
      if (!e) {
        e = buildMessage(v, m, textFont, nameFont);
        v.messages.set(m.id, e);
      }
      v.content.appendChild(e.content); // älteste zuerst
      if (e.icon)
        v.icons.appendChild(e.icon);
    }
    for (const [id, e] of [...v.messages]) {
      if (!ids.has(id)) {
        e.content.remove();
        if (e.icon)
          e.icon.remove();
        v.messages.delete(id);
      }
    }
    schedule();
  }

  // Lage und Deckkraft zum Zeitpunkt now; Rückgabe: bewegt sich etwas, ms bis zum nächsten Ausblenden
  function place(v, now) {
    const result = { moving: false, next: Infinity };
    const state = chat[v.id];
    if (!state || state.messages.length === 0)
      return result;
    const elapsed = now - state.received;
    const newest = state.messages[state.messages.length - 1];
    const rise = riseOffset(newest.age_ms + elapsed, newest.height, v.s.chat.font_size, v.s.chat.newest_at);
    for (const m of state.messages) {
      const e = v.messages.get(m.id);
      if (!e)
        continue;
      const age = m.age_ms + elapsed;
      const fadeAfterS = m.fade_at_ms === null ? 0 : Math.trunc(m.fade_at_ms / 1000);
      const opacity = messageOpacity(age, fadeAfterS);
      const top = m.top + rise;
      const display = opacity <= 0 || top >= v.s.height || top + m.height <= 0 ? 'none' : '';
      for (const g of e.icon ? [e.content, e.icon] : [e.content]) {
        g.style.display = display;
        g.setAttribute('transform', 'translate(0 ' + top + ')');
        g.setAttribute('opacity', opacity);
      }
      if (age < kFadeInMs)
        result.moving = true;
      if (m.fade_at_ms !== null) {
        if (age >= m.fade_at_ms && age < m.fade_at_ms + kFadeOutMs)
          result.moving = true;
        else if (age < m.fade_at_ms)
          result.next = Math.min(result.next, m.fade_at_ms - age);
      }
    }
    return result;
  }

  // Bild für Bild nur, solange sich etwas bewegt; sonst einmal zum nächsten Ausblenden
  function tick() {
    frame = 0;
    timer = 0;
    const now = clock();
    let moving = false;
    let next = Infinity;
    for (const v of views.values()) {
      const r = place(v, now);
      moving = moving || r.moving;
      next = Math.min(next, r.next);
    }
    if (moving)
      frame = requestAnimationFrame(tick);
    else if (Number.isFinite(next))
      timer = setTimeout(tick, Math.max(1, next));
  }

  function schedule() {
    if (frame)
      cancelAnimationFrame(frame);
    if (timer)
      clearTimeout(timer);
    tick();
  }

  window.dssChat = {
    create,
    render(inner, s, data) {
      const v = inner.dssView;
      v.s = s;
      views.set(s.id, v);
      inner.setAttribute('width', s.width);
      inner.setAttribute('height', s.height);
      v.filter.setAttribute('width', s.width);
      v.filter.setAttribute('height', s.height);
      if (s.chat.shadow)
        v.content.setAttribute('filter', 'url(#' + v.filterId + ')');
      else
        v.content.removeAttribute('filter');
      // Andere Schrift, Grösse oder Farbe: neu bauen (der Kern schickt dazu auch einen neuen Stand)
      const key = JSON.stringify(s.chat);
      if (key !== v.key) {
        v.key = key;
        clearMessages(v);
      }
      sync(v);
    },
    remove(inner) {
      const v = inner.dssView;
      if (views.get(v.id) === v)
        views.delete(v.id);
    },
    // SSE «chat»: alle Chat-Quellen des Overlays
    update(data) {
      const now = clock();
      chat = {};
      for (const [id, source] of Object.entries(data.sources))
        chat[id] = { messages: source.messages, received: now };
      for (const v of views.values())
        sync(v);
      if (window.dssState)
        window.dssState.chat = (window.dssState.chat || 0) + 1;
    },
    // Für Prüfungen (P17 C2): Uhr in ms ersetzen, z. B. fest für ein Bild mitten im Nachrücken
    setClock(fn) {
      clock = fn;
      schedule();
    },
    // Für Prüfungen: Schriften und Symbole entschieden, alle Bilder geladen oder gescheitert, nichts
    // blendet ein oder rückt nach
    ready() {
      for (const f of fonts.values())
        if (f.state === 'loading')
          return false;
      for (const e of symbols.values())
        if (e.state === 'loading')
          return false;
      const now = clock();
      for (const v of views.values()) {
        const state = chat[v.id];
        if (!state)
          continue;
        for (const m of state.messages)
          if (!v.messages.has(m.id) || m.age_ms + now - state.received < kFadeInMs)
            return false;
        for (const i of v.content.querySelectorAll('image'))
          if (!i.dssDone)
            return false;
      }
      return true;
    },
  };
})();
