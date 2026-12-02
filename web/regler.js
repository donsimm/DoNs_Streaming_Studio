// Gemeinsame Rechnung des Reglers in der Browserquelle (P17 G3, Plan Abschnitt 3.4): Farbton im Modus
// «Kanalpunkte» (Übergang aus der Abstimmung, P16) und «Automatisch» (Durchlauf durch den
// Farbkreis, Plan 3.1), Farbstufe und Phase des Lichtlaufs für hintergrund.js und farbflaeche.js.
// Gleiche Formeln wie src/common/reglerstate.cpp (K-06); tst_regler vergleicht beide.
//
// Alle Zeitpunkte sind Millisekunden der ersetzbaren Uhr (setClock). Die Setter merken sich den
// Empfang mit dieser Uhr; die Abfragen bekommen den Zeitpunkt now (meist now()). Modus 'points'
// oder 'auto' wie in der Schnittstelle. Die Zeichner melden sich mit listen(fn) an (erst beim
// Zeichnen, nicht beim Laden) und zeichnen bei jedem neuen Stand neu.
// Lädt nach hintergrund.js: normalizeHue, hueDelta und transitionHue kommen von dort (wie
// reglerstate.cpp sie aus backgroundcolors.cpp nimmt).
'use strict';

(() => {
  const { normalizeHue, hueDelta, transitionHue } = window.dssBackground.colors;
  const kHueTransitionMs = 4000;
  const kStepDegrees = 0.5;  // Farbstufe im Modus «Automatisch» (Entscheid Lotse 4)
  const kOrbitMs = 6000;     // eine Runde des Lichtlaufs (Plan 5.3)

  // Durchlauf: normalize(anchorHue + 360 × elapsedMs / cycleMs); cycleMs ≤ 0: anchorHue
  const reglerHue = (anchorHue, elapsedMs, cycleMs) =>
    normalizeHue(cycleMs <= 0 ? anchorHue : anchorHue + 360 * elapsedMs / cycleMs);
  const reglerStep = (hue) => Math.floor(hue / kStepDegrees) * kStepDegrees;
  function reglerOrbitPhase(coreClockMs) {
    let phase = coreClockMs % kOrbitMs;
    if (phase < 0)
      phase += kOrbitMs;
    phase /= kOrbitMs;
    return phase >= 1 ? 0 : phase;
  }

  let clock = () => performance.now();
  const state = {
    mode: 'points',
    voteHue: null, voteFrom: 0, voteStart: 0,
    anchorHue: 0, anchorStart: 0, cycleMs: 0,
    coreClock: 0, coreClockReceived: 0,
  };
  const listeners = new Set();
  let batching = false; // P17 B4: setFromCore meldet nur einmal
  const notify = () => {
    if (!batching)
      for (const fn of listeners) fn();
  };

  function hue(now) {
    if (state.mode === 'auto')
      return reglerHue(state.anchorHue, now - state.anchorStart, state.cycleMs);
    if (state.voteHue === null)
      return null;
    return transitionHue(state.voteFrom, state.voteHue, now - state.voteStart);
  }

  window.dssRegler = {
    setClock(fn) {
      clock = fn;
    },
    now: () => clock(),
    // Stand der Abstimmung (event: hue): hue null = keine Stimme
    setVote(h, fromHue, elapsedMs) {
      state.voteHue = h === null || h === undefined ? null : h;
      state.voteFrom = fromHue;
      state.voteStart = clock() - Math.max(elapsedMs, 0);
      notify();
    },
    setMode(mode, anchorHue = 0, anchorElapsedMs = 0, cycleMs = 0) {
      state.mode = mode === 'auto' ? 'auto' : 'points';
      state.anchorHue = anchorHue;
      state.anchorStart = clock() - Math.max(anchorElapsedMs, 0);
      state.cycleMs = cycleMs;
      notify();
    },
    // Monotone Uhr des Kerns beim Senden (clock_ms), für den Lichtlauf
    setCoreClock(clockMs) {
      state.coreClock = clockMs;
      state.coreClockReceived = clock();
      notify();
    },
    // P17 B1: alle Felder aus «event: hue» (Schnittstelle 24) auf einmal, wie
    // ReglerState::setFromCore; anchor_* sind bei 'points' null. Die Zeichner hören einmal davon
    // (P17 B4), nicht je Feld.
    setFromCore(v) {
      batching = true;
      try {
        this.setVote(v.hue, v.from_hue, v.elapsed_ms);
        this.setMode(v.mode, v.anchor_hue ?? 0, v.anchor_elapsed_ms ?? 0, v.cycle_ms);
        this.setCoreClock(v.clock_ms);
      } finally {
        batching = false;
      }
      notify();
    },
    listen(fn) {
      listeners.add(fn);
    },
    mode: () => state.mode,
    hue,
    stepHue(now) {
      const h = hue(now);
      return h === null || state.mode !== 'auto' ? h : reglerStep(h);
    },
    orbitPhase: (now) => reglerOrbitPhase(state.coreClock + (now - state.coreClockReceived)),
    running(now) {
      if (state.mode === 'auto')
        return state.cycleMs > 0;
      // Gleicher Start und gleiches Ziel: nichts läuft (wie reglerstate.cpp, P16 N2)
      return state.voteHue !== null && hueDelta(state.voteFrom, state.voteHue) !== 0
        && now - state.voteStart < kHueTransitionMs;
    },
    formulas: { reglerHue, reglerStep, reglerOrbitPhase },
  };
})();
