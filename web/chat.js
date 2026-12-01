// Zeichner der Art «chat» in der Browserquelle (P16). Gerüst aus G2: Die Quelle bleibt
// durchsichtig, bis Spur A sie zeichnet (gleiches Bild wie src/render/chatrenderer.cpp, K-07).
// overlay.js ruft create(s) beim Einblenden, render(inner, s, data) bei jedem Stand und
// remove(inner) beim Entfernen.
'use strict';

window.dssChat = {
  create(s) {
    return document.createElement('div');
  },
  render(inner, s, data) {
  },
  remove(inner) {
  },
};
