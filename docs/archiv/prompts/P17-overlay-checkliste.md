# Checkliste P17: Aussehen von Chat «oben», Durchlauf und Farbfläche in beiden Zeichnern (C2, F2, F3, B3, B4)

Ergebnis von `ui-consistency:finding-patterns` für den Plan `P17-overlays-erweitert.md`, Abschnitt 7. Eingeordnet als **neue Teile über zwei Seiten** (das Bild der Leinwand im Editor und die Seite der Browserquelle, die der Zuschauer im Stream sieht), also die ganze Phase. Liegt auf Auftrag im Repo. Lesestand 2026-12-02, Branch `lotse/p17` = e83fd55. Der Code gewinnt.

**Kein Entwurf.** Die Gestalt steht im Plan (Abschnitte 3.4, 4, 5, 6, Entscheide Lotse 3 bis 9). Das Overlay hat **kein Theme**: Seine Werte stehen im Format (Plan 2) oder als benannte Konstanten in `dss_common`, die Seite liest dieselben Zahlen als Kopie in JavaScript mit Test (wie P16).

**Referenz:** die Art `background` (Editor `src/render/backgroundrenderer.{h,cpp}`, Seite `web/hintergrund.js`), gewählt nach Stufe 7: neueste Art, gleiche Farbquelle (Regler), schon mit Zeit aus dem Kern (`transitionHue`, `elapsed_ms`) und Bildvergleich. Für Chat «oben» ist die Referenz die Art `chat` selbst (Änderung einer Region).

**Art und Familie:** «Art einer Quelle, gezeichnet von beiden Zeichnern» (K-01 bis K-08). Familie: 5 Mitglieder (`text`, `image`, `video`, `chat`, `background`) von 5 Kandidaten. Grenze: `src/render`, `src/common`, `web/`.

---

## 1. Blockierend oder offen in der Logik

Nichts blockiert. `[OFFEN]` Canvas `filter: blur` und dauerndes `requestAnimationFrame` in Chromium von OBS (L2); Grenze des Bildvergleichs für den Grundschein wird gemessen.

## 2. Baum der Rollen

```
Quelle «Chat» (newest_at = top)
  Nachricht × n            neueste oben bündig, ältere darunter, Abstand 0,75 × Schriftgrösse
  Nachrücken               ältere rücken nach unten, neueste kommt von oben (250 ms ease-out)
  Ausblenden               unten, nach fade_after_s, 1 s
Quelle «Hintergrund» im Durchlauf
  Schichten (Wellen, Glow) Farbton stepHue (0,5°-Stufen), zwischengespeichert
  Farbleiste               wie P16
  Regler                   Farbton hue, stufenlos, über den Rand rechts → links
Quelle «Farbfläche»
  Grundschein (Glow an)    Strich b auf der Randlinie, Gauss σ 8 px, 60 %, hinter dem Rahmen, ausserhalb der Öffnung
  Fläche bzw. Rahmen       barColor(stepHue), Ecken r', Öffnung durchsichtig
  Lichtlauf (Glow an)      Komet, Uhrzeigersinn, 6 s je Runde, Schweif 30 %, Lichtpunkte alle 3 px
```

---

## 3. Checkliste

Grundlage: `docs/08` «Chat-Quelle» (Zeichnen, `chatRiseOffset`), «Hintergrund und Farbwahl», «Seite (zweiter Zeichner)», `docs/01` K-01 bis K-08, Plan P16 5.2. Suchen: `chatRiseOffset|chatMessageOpacity|double top|chatBoxLayout` über `src/*.h` (`chatlayout.h:156–178`, `protocol.h:730`), `chatShadow|Gauss` in `src/render` (`chatrenderer.h:168–170`), `overflow|setClip|clip\(` über `web/*.js` und `src/render/*.cpp` (nur Text `sourcerenderer.cpp:330` und Chat `chatrenderer.cpp:531` beschneiden ausdrücklich), `function |setVote|requestAnimationFrame|kind ===` über `web/overlay.js`, `web/hintergrund.js`.

- [ ] **Kasten:** Alle drei nutzen die Transformation der Quelle (Lage, Grösse, Drehung, Spiegeln). Chat und Hintergrund bleiben am Kasten beschnitten; **nur die Farbfläche zeichnet bis 24 px darüber hinaus** (`kColorAreaGlowMargin`), die Seite mit einem um 24 px grösseren Canvas. Entschieden: Mehrheit, 5 von 5 Arten für die Transformation; die Ausnahme ist Entscheid Lotse 6 (Glow nach aussen), Auswahl und Fangen bleiben am Kasten.
- [ ] **Zeit aus dem Kern, Formeln an einer Stelle:** Durchlauf, Farbstufe und Phase des Lichtlaufs aus `ReglerState` (C++) bzw. `window.dssRegler` (`web/regler.js`), gleiche Formeln, ein Test vergleicht C++ und JavaScript. Kein Zeichner hat eine eigene Uhr für den Regler. Entschieden: Festlegung K-06 (Stufe 2); Weg wie die Referenz (`transitionHue`, `elapsed_ms`, `backgroundrenderer.h:50–66`).
- [ ] **Chat «oben»:** Lage aus `top` des Kerns (neueste oben bündig); kein Zeichner rechnet, was passt. `chatRiseOffset` mit Richtung: bei `top` negativ (Inhalt rückt nach unten), sonst wie heute. Einblenden, Ausblenden, Schatten unverändert. Entschieden: K-04 mit Nachtrag (Kern legt an, Stufe 2); Spiegelbild Entscheid Lotse 5.
- [ ] **Farbstufen und Regler:** Wellen, Glow des Hintergrunds und Farbe der Farbflächen aus `stepHue` (0,5°), der Regler-Kreis aus `hue` (stufenlos); Leiste und Regler über den zwischengespeicherten Schichten je Bild. Entschieden: Entscheid Lotse 4.
- [ ] **Farbe der Farbfläche:** `barColor(stepHue)` aus `backgroundcolors.h` (L 0,75, C 0,15, beschnitten), voll deckend; die Seite nimmt dieselbe Rechnung aus `web/hintergrund.js`/`web/regler.js`, nicht `oklch()` von CSS. Entschieden: Entscheid Lotse 7; Weg wie die Referenz (vorab gerechnete sRGB-Farben statt CSS, Annahme P16).
- [ ] **Form:** Umriss mit Eckradius r' = min(`radius`, halbe kürzere Seite), Öffnung um b versetzt mit max(r' − b, 0), gerade-ungerade-Füllung (Qt `QPainterPath::addRoundedRect` mit `Qt::OddEvenFill`, Canvas `fill('evenodd')`); Masse in ganzen Pixeln der Overlay-Auflösung. Entschieden: wie verlangt (Rahmen, Randbreite, Eckenrundung), Regel 11.
- [ ] **Grundschein:** Maske einmal je Grösse/Form (Editor `chatShadow` bzw. gemeinsame Unschärfe in `dss_render`, Seite `filter: blur(8px)` einmal), je Farbstufe eingefärbt (`SourceIn` bzw. `source-in`), Deckkraft 60 %, hinter dem Rahmen, Öffnung ausgespart. Entschieden: Entscheid Lotse 6; geteilte Unschärfe des Chats (Stufe 4, `chatrenderer.h:170`), nicht neu geschrieben.
- [ ] **Lichtlauf:** Lichtpunkte auf der Randlinie im Abstand 3 px (höchstens 400), radialer Verlauf einer Farbe (L 0,90, C 0,10), Radius b/2 + 14 px, Stopps 1 / 0,45 / 0, Deckkraft 0,35 × (1 − u)², Uhrzeigersinn, 6 s je Runde, Schweif 30 % (höchstens 1 200 px), Start am linken Ende der oberen Geraden, Phase aus `orbitPhase` (alle Rahmen im Gleichtakt), Öffnung ausgespart. Alle Zahlen als Konstanten in `colorarea.h`, gespiegelt in `web/farbflaeche.js`. Entschieden: Entscheid Lotse 6 (Form, Länge, Tempo); keine Mitglieder mit umlaufender Bewegung, Stelle ohne Mitglied.
- [ ] **Neu zeichnen nur bei Bedarf:** Editor-Takt 33 ms nur, solange ein Übergang, der Durchlauf, ein Lichtlauf oder Chat-Nachrücken läuft; die Seite `requestAnimationFrame` nur dann. Schichten des Hintergrunds nur bei neuer Farbstufe. Entschieden: Mehrheit der animierten Arten (Chat und Hintergrund, 2 von 2: «nur, solange etwas läuft», `docs/08:1181`, `:1183`, `backgroundrenderer.h:30–31`).
- [ ] **Bildvergleich (K-07, K-08):** «Chat oben» (festes Alter, eine Nachricht mitten im Nachrücken), «Hintergrund Durchlauf» (feste Zeit, Regler über dem Rand), «Farbfläche» (Fläche ohne Radius, Rahmen r 24, Rahmen mit Glow bei fester Phase, Rahmen gedreht 90° und gespiegelt mit Glow); Grenzen gemessen und im Test begründet wie P11/P16. Entschieden: Festlegung K-07/K-08 (Stufe 2).
- [ ] **Nicht übernehmen:** keine `QGraphicsBlurEffect` oder Unschärfe je Bild; kein CSS `box-shadow`/`oklch()` für die Seite (Canvas wie die Referenz); kein Takt im Kern für den Durchlauf; keine Farbe im Format der Farbfläche; keine Bilder des Nutzers oder Markenlogos in Testdaten.

---

## 4. Entscheide

- Stufe 2 (Festlegungen des Nutzers): K-04 mit Nachtrag, K-06, K-07, K-08.
- Stufe 3 (wie verlangt): Chat oben/unten, Durchlauf mit Tempo, Farbfläche als Fläche oder Rahmen, Farbe vom Regler, Glow schaltbar und um das PiP bewegt.
- Stufe 4: `barColor`, `transitionHue`, `chatShadow`, `chatRiseOffset`.
- Entscheide Lotse 3 bis 9 (Plan 14.) für alle Masse, Zeiten und Farben ohne Vorbild.
- Keine Theme-Werte (das Overlay hat keines); jede Zahl als benannte Konstante an einer Stelle in C++ und gespiegelt in JavaScript mit Test.

## 5. Nicht gelesen, Kosten

- Nicht geöffnet: `src/render/backgroundrenderer.cpp`, `chatrenderer.cpp`, `web/chat.js`, `web/hintergrund.js` ausser über die Suche, `tests/bildvergleich.cpp`. C2, F2, F3, B3, B4 lesen sie vor dem Bau und prüfen diese Zeilen gegen den Code.
- Kosten: gemeinsam mit `P17-quellen-checkliste.md`, Abschnitt 5.
