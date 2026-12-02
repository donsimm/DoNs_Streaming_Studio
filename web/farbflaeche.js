// Zeichner der Art «color_area» in der Browserquelle (P17). Gerüst aus G2: Die Quelle bleibt
// durchsichtig, bis Spur A sie zeichnet (gleiches Bild wie src/render/colorarearenderer.cpp, K-07).
// overlay.js ruft create(s) beim Einblenden, render(inner, s, data) bei jedem Stand und
// remove(inner) beim Entfernen.
'use strict';

window.dssColorArea = {
  create(s) {
    return document.createElement('div');
  },
  render(inner, s, data) {
  },
  remove(inner) {
  },
};
