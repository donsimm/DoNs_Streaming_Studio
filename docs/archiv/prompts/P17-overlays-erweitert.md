# P17 – Chat-Laufrichtung, Durchlauf von Farbe und Glow, Quelle «Farbfläche» (Plan)

Plan von Lotse (geschrieben vom beauftragten Agenten) vom 2026-12-02. Der Nutzer sieht den Plan kurz an; danach wird **ohne Halt gebaut** und am Schluss präsentiert. Grundlage:
- Wunsch des Nutzers vom 02.12.2026 (unten wörtlich) und seine Wahl auf die Rückfragen von Lotse
- Plan P16 (`P16-overlays.md`, Aufbau dieses Plans, Abschnitte 2, 3.3, 4.1, 5.2, 8) und die Checklisten P16
- `docs/06-overlay-format.md` (Format 6), `docs/08-kern-schnittstelle.md` (Version 22, «Chat-Quelle», «Hintergrund und Farbwahl», «Overlay-Server», `update_settings`)
- Regeln 1 bis 19 (`CLAUDE.md`); `.claude/HANDOFF.md` ist veraltet (Stand 08.11.), massgebend sind die Pläne P13 bis P16 und die Doku

**Voraussetzung:** P16 gebaut (Stand `lotse/p17` = e83fd55, P16 N2). Keine Pakete neu (Abschnitt 13).

**Ausführung:** Abschnitt G seriell auf `lotse/p17`, danach **zwei Spuren parallel in zwei Arbeitsordnern** (Spur A Chat und Farbfläche, Spur B Regler und Durchlauf), dann Abschnitt V (Zusammenführen, Dock «Regler», Vorführung, Doku) und die Prüfstufe «Baustein». Jeder Abschnitt ist **ein Commit** und hat **weniger als 200 Züge**; wird er grösser, teilt ihn der Agent und meldet es.

## Wunsch des Nutzers (wörtlich, 02.12.2026)

«2 Sachen möchte ich noch kurz eingebaut haben: 1. die Laufrichtung des Chats möchte ich ändern können. 2. die Farbe und Glow automatisch durchlaufen lassen. Ausserdem möchte ich Farbflächen als Element erstellen können, die die Farben des Reglers haben (diese dienen als Rahmen für Kamera und Game-PiP).»

Seine Wahl auf die Rückfragen von Lotse:
- **Chat-Laufrichtung:** Einstellung im Chat-Element: «Neue Nachrichten unten» (wie heute, Vorgabe) oder «Neue Nachrichten oben» (der Chat läuft nach unten). Kein waagrechtes Laufband.
- **Durchlauf:** Umschalter im Hintergrund-Element: «Kanalpunkte» (wie heute) oder «Automatisch», dazu ein Tempo (Richtwert eine Runde durch den Farbkreis in 1 bis 10 min). Bei «Automatisch» wandert der Regler langsam und weich durch den Farbkreis; Wellen und Glow folgen.
- **Farbfläche:** neue Quellenart: volle Fläche oder nur Rahmen (innen durchsichtig), Randbreite, Eckenrundung. Die Farbe folgt immer dem Regler (auch beim Durchlauf). Glow ein- und ausschaltbar; **der Glow bewegt sich um das PiP**.

## Wichtigste Befunde

| Befund | Beleg |
|---|---|
| Der **Reglerstand lebt im Kern, einmal für alle**: `ColorVote` (Ziel «Spitze mit Nachbarn», Gewichte, `farbwahl.json`) in `colorcore.cpp`; Kern → Fenster `color_vote` (`hue`, `from_hue`, `transition_ms`, `elapsed_ms`), Kern → Seite SSE `event: hue` nur an Overlays mit Hintergrund-Quelle | `src/common/colorvote.h:91–145`, `docs/08:1044–1072`, `docs/08:1111` |
| Die Zeit des Übergangs rechnen **die Zeichner** aus `elapsed_ms` plus Zeit seit dem Empfang (gleiche Formel `transitionHue`, K-06); der Kern schickt nur bei neuem Ziel | `src/common/backgroundcolors.h:108–115`, `src/render/backgroundrenderer.h:50–66`, `web/hintergrund.js:284`, `:365` |
| Der Zeichner Hintergrund im Editor zeichnet **Wellen, Leiste und Regler in ein Bild**; neu nur bei Änderung, während eines Übergangs 30 Bilder/s (`kTransitionFrameMs` 33) | `src/render/backgroundrenderer.h:23–31`, `:68–71` |
| Die Seite verteilt nach Art über `kindPainter` (`dssChat`, `dssBackground`); `hue` geht direkt an `dssBackground.setVote`; `overlay.html` lädt `chat.js`, `hintergrund.js`, `overlay.js` | `web/overlay.js:326–330`, `:443`, `web/overlay.html:25–27` |
| `hue_mode` je Hintergrund-Quelle: `vote` oder `fixed`; das Dock zeigt «Kanalpunkte», «Fest» | `docs/06:179–190`, `src/app/backgroundproperties.cpp:55–58` |
| Chat: Der Kern legt die neueste Nachricht **unten bündig** (`chatBoxLayout`, Feld `top`), die Zeichner rücken mit `chatRiseOffset` nach (neueste kommt von unten) | `src/common/chatlayout.h:156–178`, `src/common/protocol.h:730`, `docs/08:1168`, `:1177` |
| Gauss-Unschärfe der Alpha-Maske gibt es im Editor schon (`chatShadow`, getrennt, 3 σ) | `src/render/chatrenderer.h:168–170` |
| Der Editor beschneidet nur Text und Chat am Kasten; Bild, Video, Hintergrund nicht ausdrücklich | `src/render/sourcerenderer.cpp:330`, `src/render/chatrenderer.cpp:531` |
| `update_settings` ändert nur angegebene Werte (Teiländerung möglich) | `docs/08:901` |
| Menü «+»: «Bild …», «Video …», «Text», «Chat», «Hintergrund»; Seiten `kTextPage` 3, `kChatPage` 4, `kBackgroundPage` 5. Das Kontextmenü der Leinwand kennt nur Bild, Video, Text | `src/app/docks.cpp:73–78`, `src/app/docks.h:107–109`, `src/app/mainwindowedit.cpp:588–590` |
| Format 6, Schnittstelle 22; jede neue Art oder neue Pflichtangabe bisher mit neuer Version | `docs/06:99`, `:356`, `docs/08:3` |
| Editor-Leistung: P16 N2 hob den Editor unter Chat-Last von 4,3 auf 36,7 Bilder/s; jede neue Daueranimation kostet dort | Commit e83fd55, Bericht P16 Abschnitt N2 |

## 1. Übersicht

```
            Einlösungen (twitch.reward_redeemed)        Einstellung «Kanalpunkte | Automatisch», Runde
                          │                                          │
       Kern: ColorVote (Ziel)  ──►  Regler (ein Stand für alle, colorcore.cpp)
                                    Modus, Anker-Farbton, Übergang, Runde, Uhr des Kerns
                                                  │
              ┌───────────────────────────────────┴────────────────────────────────┐
   Fenster: color_vote (Socket)                                   Seite: SSE «hue» (Overlays mit
   ReglerState (dss_common)                                       Hintergrund oder Farbfläche)
     ├─ Hintergrund (Wellen, Glow, Leiste, Regler)                web/regler.js (gleiche Formeln)
     └─ Farbfläche (Fläche/Rahmen, Grundschein, Lichtlauf)          ├─ hintergrund.js
                                                                    └─ farbflaeche.js
   Chat: Kern legt die Nachrichten oben oder unten an (chatBoxLayout), Zeichner rücken in die passende Richtung nach
```

- **Ein Regler für alles** (Entscheid Lotse 1): Modus und Runde gelten im ganzen Kern, nicht je Quelle. So zeigen alle Hintergründe mit «Kanalpunkte/Automatisch» und alle Farbflächen in allen Overlays, im Editor und in OBS dieselbe Farbe.
- **Die Zeit läuft in den Zeichnern** wie beim Übergang in P16: Der Kern schickt nur bei Änderungen einen Anker (Farbton, Alter, Runde), beide Zeichner rechnen mit derselben Formel weiter (K-06). Kein Takt des Kerns für den Durchlauf.
- **Neu im Format** sind nur Einstellungen der Quellen (Abschnitt 2); Modus und Runde stehen in `kern.ini` (Abschnitt 3).

## 2. Format der Overlay-Datei: Version 7

Neue Art `color_area` und neues Pflichtfeld `chat.newest_at`. Neue Version **7**: Ein Programm mit Version 6 würde eine Datei mit unbekannter Art oder unbekanntem Feld als ungültig verwerfen; so meldet es «neueres Format» (`--format-pruefen`, Exit-Code 5). Version 6 wird gelesen wie bisher (`newest_at` = `bottom`), geschrieben wird immer 7; `--umwandeln` (6 → 7) setzt `newest_at` auf `bottom`. Für `text`, `image`, `video`, `background` ändert sich nichts.

### Art `chat`, neues Feld

| Feld | Typ | Bereich | Standard | Bedeutung |
|---|---|---|---|---|
| `newest_at` | Text | `bottom`, `top` | `bottom` | wo neue Nachrichten erscheinen: `bottom` = unten, ältere wandern nach oben (wie bisher); `top` = oben, ältere wandern nach unten |

### Art `color_area` (neu)

| Feld | Typ | Bereich | Standard beim Hinzufügen | Bedeutung |
|---|---|---|---|---|
| `shape` | Text | `frame`, `fill` | `frame` | Rahmen (innen durchsichtig) oder volle Fläche |
| `border` | ganze Zahl | 1 bis 500 | 12 | Randbreite in Pixeln (nur bei `frame` wirksam, bleibt bei `fill` gespeichert) |
| `radius` | ganze Zahl | 0 bis 2000 | 16 | Eckenrundung: Radius der äusseren Ecke in Pixeln; wirksam höchstens die halbe kürzere Seite |
| `glow` | true/false | | `false` | Glow mit Lichtlauf (Abschnitt 5.3) |

- Hinzufügen: zuoberst in der Liste, Kasten **664 × 384** mittig im Overlay (innen 640 × 360 bei Rand 12, Entscheid Lotse 9); ist das Overlay kleiner, die Grösse des Overlays bei Lage 0, 0. Name «Farbfläche».
- Keine Farbe im Format: Die Farbe kommt immer vom Regler (Wunsch). Keine Datei, keine Originalgrösse (wie `chat`, `background`).
- Abwärtsverträglichkeit (Vorgabe Lotse): alte Overlays bekommen «unten»; der Regler steht ohne Eintrag in `kern.ini` auf «Kanalpunkte»; Farbflächen gibt es in alten Dateien nicht, neue haben den Glow aus.

## 3. Regler und Durchlauf

### 3.1 Modus und Runde im Kern

- **`kern.ini [farbwahl]`:** `modus=kanalpunkte|automatisch` (Standard `kanalpunkte`), `runde_min` (1 bis 10, Standard **5**, Entscheid Lotse 3). Fehlt ein Eintrag: Standard. Schnittstelle: `color_mode` (`points`, `auto`) und `color_cycle_min` in `settings` und `update_settings` (Teiländerung, `docs/08:901`).
- **`dss-cli farbwahl`** zeigt zusätzlich Modus und Runde; neu **`dss-cli farbwahl-modus kanalpunkte|automatisch [--runde MIN]`** (für Vorführung und Prüfung; Exit-Code 4 ohne Kern).
- **Durchlauf:** Der Farbton steigt gleichmässig, eine Runde (360°) in `runde_min` Minuten: Rot → Orange → Gelb → Grün → Türkis → Blau → Violett → Rot; der Regler fährt dabei von links nach rechts und springt am rechten Rand weich über den Rand nach links (beide Ränder gezeichnet wie beim Übergang in P16, Plan P16 5.2, 6). Formel `reglerHue(anchorHue, elapsedMs, cycleMs)` = normalize(anchorHue + 360 × elapsedMs / cycleMs) in `dss_common` und gleich in `web/regler.js` (K-06).
- **Wechsel «Kanalpunkte» → «Automatisch»:** Der Durchlauf beginnt beim gerade gezeigten Farbton (auch mitten in einem Übergang), ohne Sprung. **«Automatisch» → «Kanalpunkte»:** Gibt es ein Ziel der Abstimmung mit Gewicht, fährt der Regler mit dem Übergang von 4 s dorthin; sonst bleibt er stehen, wo er ist (der Kern nimmt den Farbton als Ziel). **Neue Runde** während des Durchlaufs: neuer Anker beim gezeigten Farbton, Tempo ändert sich ohne Sprung.
- **Nach einem Neustart** des Kerns im Modus «Automatisch» beginnt der Durchlauf beim gespeicherten Ziel (`hue` in `farbwahl.json`), sonst bei 195° (Türkis). `farbwahl.json` ändert sein Format nicht.

### 3.2 Einlösungen im Modus «Automatisch» (Entscheid Lotse 2)

- Einlösungen **zählen weiter** (Gewicht, Verblassen, `counted`, Erledigen auf Twitch wie bisher), **wirken aber nicht**, solange «Automatisch» läuft. Beim Wechsel zurück zählt der Stand von dann.
- **Die sechs Belohnungen werden auf Twitch pausiert**, solange «Automatisch» läuft (`is_paused` über `PATCH /helix/channel_points/custom_rewards`), und beim Wechsel auf «Kanalpunkte» wieder freigegeben. So gibt kein Zuschauer Punkte für nichts aus. Nur bei Belohnungen, die das Studio angelegt hat (`created`); bei `foreign` geht das nicht (Twitch erlaubt Änderungen nur der App, die sie angelegt hat) → Hinweis im Dock («Jetzt»). Beim Anmelden des Kanals gleicht der Kern den Zustand ab. Im Modus `--vorfuehrung` und für Ereignisse mit `demo` nie ein `PATCH`.
- Gegenargument: ein Aufruf nach aussen je Wechsel und eine Abhängigkeit von Twitch; dafür keine verlorenen Punkte der Zuschauer. Wählt der Nutzer bei der Plan-Vorlage «nur zählen, nicht pausieren», entfällt Abschnitt B2.
- Quelle (Regel 4, vor B2 lesen, beim Planen nicht gelesen): https://dev.twitch.tv/docs/api/reference/#update-custom-reward (Feld `is_paused`).

### 3.3 Nachrichten (Schnittstelle 24, Spur B)

- **`color_vote`** bekommt `mode` (`points`, `auto`), `cycle_ms`, `anchor_hue`, `anchor_elapsed_ms` (Alter des Ankers beim Senden, nur bei `auto`), `clock_ms` (monotone Uhr des Kerns beim Senden, für den Lichtlauf, 5.3), `rewards_paused` (true/false). `hue`, `from_hue`, `transition_ms`, `elapsed_ms` bleiben wie in P16 für «Kanalpunkte».
- **SSE `event: hue`** bekommt dieselben Felder (`mode`, `cycle_ms`, `anchor_hue`, `anchor_elapsed_ms`, `clock_ms`) und geht an alle Overlays mit **Hintergrund- oder Farbfläche-Quelle** (die Bedingung erweitert G2).
- Gesendet wird nur bei Änderung (Moduswechsel, neue Runde, neues Ziel, Pausieren); der Durchlauf selbst schickt nichts. Neue Verbindungen bekommen den Stand beim Verbinden.

### 3.4 Gemeinsame Rechnung der Zeichner (`ReglerState`, G3)

`src/common/reglerstate.{h,cpp}` (ohne Qt Gui) und `web/regler.js` (gleiche Formeln, Test C++ gegen JavaScript in Qt WebEngine wie die Stopps in P16 B4):
- `hue(now)`: «Kanalpunkte» wie heute (`transitionHue`, ohne Stimme leer), «Automatisch» nach 3.1.
- **`stepHue(now)`** = floor(hue × 2) / 2 im Modus «Automatisch» (Schritte von 0,5°), sonst `hue(now)`. Wellen, Glow des Hintergrunds und Farbe der Farbflächen nehmen `stepHue`; **der Regler-Kreis nimmt `hue`** (stufenlos). Begründung (Entscheid Lotse 4): 0,5° Farbton sind bei Chroma 0,17 ein Farbabstand von etwa 0,0015 in OKLab, unsichtbar; so zeichnet der Editor die Wellen bei 5 min je Runde nur 2,4-mal je Sekunde neu statt 30-mal. Der Kreis bewegt sich weich, weil er billig ist.
- `orbitPhase(now)` = ((`clock_ms` + Zeit seit Empfang) mod 6000) / 6000 für den Lichtlauf: Alle Rahmen laufen im Editor und in OBS im Gleichtakt.
- Ohne Stimme und ohne Durchlauf nimmt die Farbfläche **195°** (Türkis, Standard der Hintergrund-Quelle, Entscheid Lotse 8); der Hintergrund weiter seinen Farbton `hue`.
- Der Editor nutzt einen `ReglerState` für alle Zeichner (`SourceRenderer` hält ihn, `BackgroundRenderer` und `ColorAreaRenderer` lesen ihn); die Seite ein `window.dssRegler` für `hintergrund.js` und `farbflaeche.js`.

## 4. Chat-Laufrichtung (Spur A)

- **Kern** (`chatBoxLayout`, `chatcore.cpp`): Bei `top` liegt die neueste Nachricht oben bündig (`top` = 0), ältere darunter mit demselben Abstand (0,75 × Schriftgrösse); was unten nicht ganz passt, fällt weg (wie oben bei `bottom`). Reihenfolge in `messages` bleibt «älteste zuerst». Ändert sich `newest_at`, rechnet der Kern alles neu.
- **Nachrücken gespiegelt** (Entscheid Lotse 5): Bei `top` kommt die neueste Nachricht von oben herein und die älteren rücken in 250 ms (ease-out) um Höhe plus Abstand nach unten; Formel `chatRiseOffset` mit Vorzeichen −1 (beide Zeichner, K-06). Einblenden 250 ms und Ausblenden nach `fade_after_s` bleiben gleich; ausgeblendet wird also unten.
- Keine neue Nachricht in der Schnittstelle: Die Zeichner lesen `newest_at` aus dem Overlay; `top` kommt wie bisher vom Kern.
- **Dock:** Zeile «Neue Nachrichten» mit «Unten», «Oben» (Checkliste Quellen).

## 5. Farbfläche (Spur A)

### 5.1 Form

- **Umriss aussen** = Kasten der Quelle mit Eckradius r' = min(`radius`, halbe kürzere Seite).
- **Fläche** (`fill`): der ganze Umriss in der Farbe. **Rahmen** (`frame`): Umriss aussen minus Öffnung = Kasten um b = min(`border`, halbe kürzere Seite) nach innen versetzt, Eckradius max(r' − b, 0); Öffnung durchsichtig (gerade-ungerade-Füllung, beide Zeichner gleich).
- Drehung und Spiegeln wie jede Quelle (`docs/06`, «Quelle»).

### 5.2 Farbe

- Farbe der Fläche bzw. des Rahmens = **Farbe des Regler-Kreises** (`barColor(stepHue)`, OKLCH L 0,75, C 0,15, beschnitten; `backgroundcolors.h`), voll deckend, ohne Verlauf (Entscheid Lotse 7: «die Farben des Reglers» = Füllung des Reglers).

### 5.3 Glow mit Lichtlauf (Entscheid Lotse 6, der Nutzer kann ändern)

Ist `glow` an, zeichnen beide Zeichner zwei Teile auf der **Randlinie** (Mittellinie des Rahmens: Kasten um b/2 nach innen, Eckradius max(r' − b/2, 0); bei `fill` der Umriss aussen):
1. **Grundschein:** weicher Schein rundum, hinter dem Rahmen: Strich der Breite b auf der Randlinie, Gauss-Unschärfe σ = 8 px, Farbe des Reglers, Deckkraft 60 %. Die Alpha-Maske wird nur bei neuer Grösse, Form, Rand oder Radius gerechnet und dann je Farbstufe eingefärbt (Editor: `chatShadow` wiederverwenden, Seite: Canvas `filter: blur(8px)` einmal, dann `source-in`).
2. **Lichtlauf:** ein Lichtbogen in **Kometenform** läuft **im Uhrzeigersinn** auf der Randlinie um das PiP, **eine Runde in 6 s**, gleich schnell nach Bogenlänge (auch in den Ecken). Kopf hell, **Schweif 30 % des Umfangs** (höchstens 1 200 px). Gezeichnet als weiche Lichtpunkte im Abstand von 3 px (höchstens 400): radialer Verlauf mit Radius b/2 + 14 px, Deckkraft-Stopps 1 / 0,45 / 0 bei 0 / 0,4 / 1, Farbe = Reglerfarbe aufgehellt (OKLCH L 0,90, C 0,10, gleicher Farbton), Deckkraft je Punkt 0,35 × (1 − u)² mit u = 0 am Kopf bis 1 am Schweifende. Start (Phase 0): Kopf am linken Ende der oberen Geraden. Phase aus `orbitPhase` (3.4).
- **Die Öffnung bleibt frei:** Grundschein und Lichtlauf werden in der Öffnung des Rahmens nicht gezeichnet; das Kamerabild darunter bleibt unberührt. Nach aussen reicht der Glow **bis 24 px über den Kasten** hinaus (`kColorAreaGlowMargin`): Der Editor beschneidet diese Art nicht am Kasten, die Seite legt das Canvas 24 px grösser um den Kasten. Auswahlrahmen, Anfasser und Fangen nutzen weiter den Kasten.
- Warum so: «bewegt sich um das PiP» als sichtbarer Umlauf, der Grundschein lässt den Rahmen auch zwischen den Durchgängen leuchten. Eine Runde in 6 s ist ruhig genug für den Stream und doch deutlich als Bewegung erkennbar. Keine Unschärfe je Bild (zu teuer im Editor), darum Lichtpunkte mit weichem Verlauf; der radiale Verlauf mit nur einer Farbe zeichnet in Qt und Canvas gleich (Deckkraft vormultipliziert oder nicht gibt bei einer Farbe dasselbe).
- Neu gezeichnet wird bei Glow 30-mal je Sekunde (Editor) bzw. je Bild des Browsers (Seite), ohne Glow nur bei neuer Farbstufe.

## 6. Hintergrund mit Durchlauf (Spur B)

- Zeichner Editor: Wellen und Glow (Schichten aus P16 5.2) als zwischengespeichertes Bild je Farbstufe (`stepHue`), **Leiste und Regler getrennt darüber** in jedem Bild; Takt 33 ms nur, solange ein Übergang oder der Durchlauf läuft. Seite: zwei Canvas übereinander (Schichten neu nur bei neuer Farbstufe, Leiste und Regler je `requestAnimationFrame`, nur solange etwas läuft).
- Hintergrund mit `hue_mode` `fixed` bleibt fest, auch bei «Automatisch».
- Dock «Hintergrund»: «Farbe» mit «Kanalpunkte», «Automatisch», «Fest»; neue Zeile «Runde» (V1, Checkliste Quellen).

## 7. Oberflächen (Checklisten)

Nach `ui-consistency:finding-patterns`, je Oberfläche eine Checkliste:
- `P17-quellen-checkliste.md`: Menü «+» (Eintrag «Farbfläche»), Dock «Eigenschaften»: Bereich «Chat» (Zeile «Neue Nachrichten»), Bereich «Hintergrund» (Farbe mit «Automatisch», Zeile «Runde»), neuer Bereich «Farbfläche»
- `P17-overlay-checkliste.md`: Aussehen von Chat «oben», Durchlauf des Hintergrunds und Farbfläche mit Glow in beiden Zeichnern

Der Dialog «Einstellungen» ändert sich nicht. Wer eine Oberfläche baut, liest vorher ihre Checkliste und führt `ui-consistency:implementing`; C1, F4 und V1 enden mit `ui-consistency:verifying` durch einen getrennten Agenten (Auftrag von Lotse).

## 8. Zwei Spuren: Ablauf, Dateien, Reihenfolge

### 8.1 Ablauf und Begründung (Entscheid Lotse 10)

```
lotse/p17:  G1 ─ G2 ─ G3 ─┬────────────────────────────── (A vorwärts) ─ (B rebasen) ─ V1 ─ V2 ─ V3 ─ Prüfstufe
                          ├─ lotse/p17-a (Ordner …-p17-a): C1 C2 F1 F2 F3 F4
                          └─ lotse/p17-b (Ordner …-p17-b): B1 B2 B3 B4
```

- **Zwei Spuren lohnen:** seriell wären es ~18 h Agentenzeit bis V3, mit zwei Spuren ~13 h Wanduhr (G ~3,7 h, dann A ~7 h und B ~5 h gleichzeitig, V ~2,7 h). Die Spuren teilen nach G keine Quelldatei ausser den Listen in 8.2. Eine eigene Spur nur für die Chat-Laufrichtung lohnt nicht (~280 Züge); sie läuft in Spur A vor der Farbfläche, damit sie früh vorführbar ist.
- G baut ein Agent in `DoNs_Streaming_Studio-p17`. Danach legt Lotse zwei Worktrees von G3 an (`lotse/p17-a`, `lotse/p17-b`) und startet je einen Agenten. Ein Agent je Ordner.
- **Fenster- und Bildtests führt Lotse nach jedem Abschnitt selbst aus** (`DISPLAY=:0 scripts/testen.sh -R 'bildschirmfoto|tst_fenster|tst_leinwand|tst_browserquelle|tst_bildvergleich'` im Ordner der Spur, X11-Sitzung aktiv, nie zwei gleichzeitig). Die Agenten lassen sie aus: Stufe «Klein» mit `scripts/bauen.sh` und `scripts/testen.sh -E 'bildschirmfoto|tst_fenster|tst_leinwand|tst_browserquelle|tst_bildvergleich'`. Scheitert ein Zeittest, während der andere Agent baut, wird er einzeln wiederholt, bevor er als Fehler gilt.
- **Zusammenführen** macht Lotse: A zuerst (schnell vorwärts auf `lotse/p17`), dann B mit `git rebase` auf das neue `lotse/p17`, Konflikte nach 8.3, danach V1.

### 8.2 Versionen und Dateien

| Version | Abschnitt | Inhalt |
|---|---|---|
| Format 7 | G1 | `chat.newest_at`, Art `color_area` |
| Schnittstelle 23 | G2 | Overlays im Format 7 (ein Fenster der Version 22 würde sie verwerfen), `add_color_area_source`, `update_source` mit `changes.chat.newest_at` und `changes.color_area` |
| Schnittstelle 24 | Spur B (B1) | `color_mode`, `color_cycle_min` in `settings`/`update_settings`, neue Felder in `color_vote` und SSE `hue` |

Spur B setzt gleich 24; nach dem Zusammenführen enthält 24 alles aus 23. Spur A ändert die Schnittstelle nicht.

| Datei | G | A | B | Regel |
|---|---|---|---|---|
| `src/common/overlay.h`, `overlayjson.cpp`, `overlaystore.cpp`, `docs/06` | ✔ | – | – | nur G1 |
| `src/common/protocol.{h,cpp}` | 23 | – | 24, eigene Felder am Ende von `color_vote`/`settings` | – |
| `src/common/reglerstate.{h,cpp}`, `web/regler.js` | G3 | – | Felder `anchor_*`, `mode` lesen (B1) | A nur lesen |
| `src/common/chatlayout.*`, `chatcore.cpp`, `chatrenderer.*`, `web/chat.js`, `chatproperties.*` | – | C1, C2 | – | nur A |
| `colorarearenderer.{h,cpp}`, `web/farbflaeche.js`, `colorareaproperties.{h,cpp}`, `src/common/colorarea.{h,cpp}` | Gerüst (G2) | F1–F4 | – | nur A |
| `colorcore.cpp`, `colorvote.*`, `helixrewards.*`, `coresettings.*`, `backgroundrenderer.*`, `web/hintergrund.js` | G3 (nur `ReglerState` anbinden) | – | B1–B4 | nur B |
| `backgroundproperties.cpp`, `colorareaproperties.cpp` (Zeilen «Regler») | – | – | – | **nur V1** |
| `src/render/sourcerenderer.cpp`, `web/overlay.js`, `overlay.html`, `overlayserver.cpp` | Verteilung, Pfade, Bedingung SSE `hue` | – | je eine Zeile für neue Felder von `hue` | Spuren ändern Verteilung nicht |
| `src/cli/main.cpp` | `quelle-neu --art farbflaeche` | – | `farbwahl-modus` | je eigener Block am Ende |
| `tests/CMakeLists.txt`, `tests/bildvergleich.cpp` | – | eigener Block «P17 A», eigene Testfunktionen | eigener Block «P17 B», eigene Testfunktionen | am Ende anhängen |
| `docs/08` | 23 | Abschnitt «Farbfläche», Absatz «Laufrichtung» in «Chat-Quelle» | Absätze «Durchlauf» in «Hintergrund und Farbwahl», 24 | Kopf «Stand» schreibt V3 |
| `docs/01, 03, 04, 05, 07`, Bericht | – | – | – | nur V3 |

### 8.3 Konflikte klein halten

1. Format, Arten, Verteilung, leere Dateien, Pfade und die gemeinsame Rechnung `ReglerState` entstehen in G.
2. Jede Spur arbeitet in eigenen Dateien; an gemeinsamen Stellen Blöcke mit Kommentar «P17 A»/«P17 B» am Ende.
3. Feste Reihenfolge A vor B, feste Nummern. Beim Rebase von B gilt `kProtocolVersion` 24, `docs/08` bekommt beide Teile.
4. Die Dock-Zeilen «Regler» berühren Dateien beider Spuren; sie kommen darum erst in V1.
5. Nach dem Rebase von B: Bau, `ctest` vollständig (Fenstertests durch Lotse), ehe V1 committet wird.

## 9. Bau-Abschnitte

Je Abschnitt ein Commit, unter 200 Züge, am Ende Stufe «Klein» ohne Fenster- und Bildtests (8.1) und `git show --stat`. Spalte «Lotse»: welche Fenster- und Bildtests Lotse danach ausführt (Muster aus 8.1; «alle» = das ganze Muster). Schätzung: Züge des Agenten und Minuten.

### G – Grundlage (seriell, `lotse/p17`)

| Nr. | Ziel | Dateien | Tests (Agent) | Lotse | Schätzung |
|---|---|---|---|---|---|
| G1 | Format 7 (Abschnitt 2): `chat.newest_at`, Art `color_area` mit Grenzen und Standardwerten, Lesen von 6, `--format-pruefen`, `--umwandeln` 6 → 7 | `overlay.h`, `overlayjson.cpp`, `overlaystore.cpp`, `dataformat.cpp`, `docs/06`, `tests/daten/formate/` (Fall «format-sieben») | `tst_overlaymodel`, `tst_overlaystore` (`formatDocExample` mit `color_area` und `newest_at`), `tst_datenformat` | `tst_fenster` (Overlays laden und speichern) | ~120 Züge, 60 min |
| G2 | Schnittstelle 23: Art durch Kern und Fenster, `add_color_area_source` (Lage 2.), `update_source` mit `changes.chat.newest_at` und `changes.color_area`, Menü «Farbfläche», leere Seite `kColorAreaPage` = 6, Verteilung in beiden Zeichnern auf leere `colorarearenderer.*`/`web/farbflaeche.js`, Pfad `farbflaeche.js` und `regler.js` (leer), SSE `hue` auch an Overlays mit Farbfläche, `dss-cli quelle-neu --art farbflaeche`, `docs/08` (23, Pfade, Änderungen) | `protocol.*`, `coreservice.cpp`, `docks.{h,cpp}`, `mainwindow*.cpp`, `colorareaproperties.*` (Gerüst), `sourcerenderer.cpp`, `colorarearenderer.*`, `web/overlay.{js,html}`, `web/farbflaeche.js`, `web/regler.js`, `overlayserver.cpp`, `src/cli/main.cpp`, `docs/08` | `tst_protocol`, `tst_overlayserver`, `tst_kernverbindung` | `tst_fenster` (Menü «+» legt Farbfläche an), `bildschirmfoto`, `tst_browserquelle` | ~170, 85 min |
| G3 | `ReglerState` (3.4) in C++ und `web/regler.js` mit den Feldern aus P16; `BackgroundRenderer` und `hintergrund.js` lesen den Farbton nur noch daraus (Verhalten unverändert); Formeln für «Automatisch», `stepHue`, `orbitPhase` schon mit Tests (Werte ohne Kern) | `src/common/reglerstate.{h,cpp}`, `backgroundrenderer.*`, `sourcerenderer.cpp`, `web/regler.js`, `web/hintergrund.js`, `web/overlay.js` (Zeile `hue`) | neu `tst_regler` (Formeln, Rand 0/360, Stufen, C++ gegen JavaScript in Qt WebEngine), `tst_hintergrundzeichner` | `tst_bildvergleich`, `tst_browserquelle`, `tst_leinwand` | ~150, 75 min |

### Spur A – Chat-Laufrichtung, Farbfläche (`lotse/p17-a`)

| Nr. | Ziel | Dateien | Tests (Agent) | Lotse | Schätzung |
|---|---|---|---|---|---|
| C1 | Laufrichtung im Kern (4.): `chatBoxLayout` mit `top`, Neuberechnung bei Änderung; Dock «Chat», Zeile «Neue Nachrichten» (Checkliste Quellen); `docs/08` Absatz «Laufrichtung» | `chatlayout.{h,cpp}`, `chatcore.cpp`, `chatproperties.{h,cpp}`, `docs/08` | `tst_chatumbruch` (Kasten oben, was passt), `tst_kernchat` (Wechsel rechnet neu); danach `ui-consistency:verifying` | `tst_fenster`, `bildschirmfoto` | ~150, 75 min |
| C2 | Beide Zeichner: Nachrücken gespiegelt bei `top`, `chatRiseOffset` mit Richtung (C++ und `web/chat.js`); Bildvergleich «Chat oben» (festes Alter, eine Nachricht mitten im Nachrücken), Grenze wie «Chat» oder gemessen | `chatlayout.cpp`, `chatrenderer.cpp`, `web/chat.js`, `tests/bildvergleich.cpp` | `tst_chatzeichner` (Lage oben, Nachrücken nach unten) | `tst_bildvergleich`, `tst_browserquelle`, `tst_leinwand` | ~130, 65 min |
| F1 | Geometrie ohne Qt Gui (5.1, 5.3): Umriss, Öffnung, Randlinie, Umfang, Punkt bei Bogenlänge, Lichtpunkte (Lage, Deckkraft), Konstanten (`kColorAreaGlowMargin` 24, Runde 6 s, Schweif 30 %, σ 8); gleiche Rechnung in `web/farbflaeche.js` | `src/common/colorarea.{h,cpp}`, `web/farbflaeche.js` | neu `tst_farbflaeche` (Ecken, Radius begrenzt, Bogenlänge in Ecken gleichmässig, C++ gegen JavaScript) | – | ~120, 60 min |
| F2 | Zeichner Editor: Fläche, Rahmen, Farbe aus `ReglerState`, Grundschein (Maske einmal, eingefärbt je Stufe), Lichtlauf, nicht am Kasten beschnitten, Öffnung frei; Takt 33 ms nur mit Glow; Zeit je Bild messen (Rahmen 1280 × 720 mit Glow) | `src/render/colorarearenderer.{h,cpp}`, `chatrenderer.*` (Unschärfe wenn nötig in `src/render/blur.{h,cpp}` verschieben), `sourcerenderer.cpp` (nur `changed()` weiterleiten) | neu `tst_farbflaechezeichner` ohne Fenster (Pixel an festen Stellen: Öffnung durchsichtig, Glow ausserhalb, Kopf bei Phase 0,25) | `tst_leinwand` | ~170, 85 min |
| F3 | Zeichner Seite `web/farbflaeche.js`: Canvas 24 px grösser, Grundschein mit `filter: blur`, Lichtlauf je Bild; Bildvergleich «Farbfläche»: Fläche ohne Radius, Rahmen r 24, Rahmen mit Glow bei fester Phase, Rahmen gedreht 90° und gespiegelt mit Glow; Grenze messen und festhalten | `web/farbflaeche.js`, `tests/bildvergleich.cpp`, `docs/08` Abschnitt «Farbfläche» | `tst_overlayserver` (Pfad) | `tst_bildvergleich`, `tst_browserquelle` | ~160, 80 min |
| F4 | Dock «Eigenschaften», Bereich «Farbfläche» (Checkliste Quellen) ohne die Zeilen «Regler» (kommen in V1): Form, Randbreite, Eckenrundung, Glow, Jetzt | `src/app/colorareaproperties.{h,cpp}`, `mainwindowedit.cpp`, `src/common/` Ansichtslogik (`colorAreaNowText`) | `tst_fensterbearbeiten` (Lotse); danach `ui-consistency:verifying` | `tst_fenster`, `bildschirmfoto` | ~100, 50 min |

**Summe Spur A:** 6 Abschnitte, ~830 Züge, ~7 h.

### Spur B – Regler und Durchlauf (`lotse/p17-b`)

| Nr. | Ziel | Dateien | Tests (Agent) | Lotse | Schätzung |
|---|---|---|---|---|---|
| B1 | Kern (3.1, 3.3): `[farbwahl] modus`, `runde_min`, Schnittstelle 24, Anker bei Wechseln, Einlösungen ohne Wirkung bei «Automatisch», zurück mit Übergang, Neustart; `color_vote` und SSE `hue` mit neuen Feldern; `dss-cli farbwahl`, `farbwahl-modus`; `docs/08` | `colorcore.cpp`, `colorvote.*` (falls nötig), `coresettings.*`, `protocol.*`, `overlayserver.cpp`, `reglerstate.cpp` (Felder lesen), `web/regler.js`, `src/cli/main.cpp`, `docs/08` | `tst_kernfarbwahl` (Wechsel ohne Sprung, Einlösung ohne Wirkung, zurück zum Ziel, Neustart), `tst_kerneinstellungen`, `tst_protocol`, `tst_overlayserver`, `tst_regler` | `tst_browserquelle` | ~180, 90 min |
| B2 | Belohnungen pausieren (3.2): `is_paused` bei Wechsel und beim Anmelden, nur `created`, nie bei `--vorfuehrung`; Zustand in `rewards_paused`; Testserver erweitert | `src/twitch/helixrewards.*`, `colorcore.cpp`, `tests/twitchtestserver.h` | `tst_kernfarbwahl` (gegen `--twitch-testserver`: pausieren, freigeben, `foreign` unberührt, Vorführung ohne `PATCH`) | – | ~110, 55 min |
| B3 | Zeichner Editor im Durchlauf (6.): Schichten je Farbstufe zwischengespeichert, Leiste und Regler getrennt je Bild, Takt nur solange Übergang oder Durchlauf; Zeit je Bild messen (1920 × 1080) | `src/render/backgroundrenderer.{h,cpp}` | `tst_hintergrundzeichner` (Stufen, Regler stufenlos, Rand beim Umlauf, kein Takt bei «Kanalpunkte» in Ruhe) | `tst_leinwand` | ~140, 70 min |
| B4 | Zeichner Seite im Durchlauf: zwei Canvas, Schichten nur bei neuer Stufe, Regler je Bild; Bildvergleich «Hintergrund Durchlauf» (feste Zeit, Regler über dem Rand 359,75°, Stufe genau auf einer Grenze) | `web/hintergrund.js`, `web/regler.js`, `tests/bildvergleich.cpp` | – | `tst_bildvergleich`, `tst_browserquelle` | ~150, 75 min |

**Summe Spur B:** 4 Abschnitte, ~580 Züge, ~5 h.

### V – Zusammenführen, Dock «Regler», Vorführung, Doku (`lotse/p17`)

| Nr. | Ziel | Dateien | Tests (Agent) | Lotse | Schätzung |
|---|---|---|---|---|---|
| V1 | Reste der Konflikte nach dem Rebase (`kProtocolVersion` 24, `docs/08` Versionen 23 und 24); Dock: «Farbe» im Bereich «Hintergrund» mit «Kanalpunkte», «Automatisch», «Fest» und Zeile «Runde»; dieselben zwei Zeilen im Bereich «Farbfläche» (ohne «Fest»); senden `update_settings` (Checkliste Quellen) | `backgroundproperties.cpp`, `colorareaproperties.cpp`, gemeinsame Hilfe für die Zeilen «Regler» (`src/app/reglerrows.{h,cpp}`), `backgroundview.*` | `tst_fensterbearbeiten` (Lotse); danach `ui-consistency:verifying` | alle | ~130, 65 min |
| V2 | `scripts/vorfuehrung.sh`: Overlay «Vorführung Rahmen» (1920 × 1080: Rahmen 1296 × 744 für die Kamera mit Glow, Rahmen 664 × 384 für das Game-PiP mit Glow, eine Fläche als Bauchbinde 600 × 80), zweite Chat-Quelle mit «Oben» im Overlay «Vorführung Chat», Schalter `--durchlauf [MIN]` (stellt «Automatisch» über `dss-cli farbwahl-modus`, Standard 1 min für die Vorführung), `--alles` schliesst beides ein | `scripts/vorfuehrung.sh` | `vorfuehrung_pruefen` (Ausgaben, neue Overlays, Ende ohne Reste) | – | ~110, 55 min |
| V3 | Doku: `01` (Entscheide P17), `03` (Chat-Laufrichtung, Durchlauf, Farbfläche), `04` (neue Punkte ab 147, Abschnitt 12), `05` (Quellen), `07` (P17), Kopf `docs/08`, Bericht `docs/archiv/berichte/P17-bericht.md` | `docs/*` | – | – | ~80, 40 min |

**Gesamt:** 16 Abschnitte (3 G, 6 A, 4 B, 3 V), **~2 170 Züge**, Agentenzeit ~18 h; mit zwei Spuren **~13 h Wanduhr** bis V3, dazu die Fenstertests durch Lotse (~10 min je Abschnitt) und die Prüfstufe (~3 h, 50er-Läufe nachts).

## 10. Prüfstufe «Baustein» (Ordner `build/pruefung-p17/`)

- `cmake --build build -j8`, `ctest --test-dir build` mit aktiver X11-Sitzung, 0 übersprungen
- frischer Klon (Bau und `ctest`)
- `python3 scripts/startpruefung.py --runs 20 --out build/pruefung-p17/start/startpruefung`
- `python3 scripts/dienstpruefung.py --kills 5 --out build/pruefung-p17/dienst`
- **50 Wiederholungen** (Takt und Zeichner): `tst_regler`, `tst_kernfarbwahl`, `tst_farbflaechezeichner`, `tst_hintergrundzeichner`, `tst_chatzeichner`, `tst_bildvergleich`, `tst_browserquelle`; ohne Last daneben, Fenstertests nie gleichzeitig.
- **Last** (`scripts/leistung.py`): (a) Durchlauf mit Runde 1 min, Hintergrund 1920 × 1080 und zwei Rahmen mit Glow, Editor und Seite (Qt WebEngine) offen, 60 s; (b) dasselbe mit `--chat` (20 Nachrichten/s wie P16). Messwerte: CPU von `dss-core` und `dss-app`, Bilder/s der Leinwand, Zeit je Bild von Hintergrund und Rahmen. **Mangel**, wenn der Editor in (a) unter 25 Bilder/s fällt oder `dss-app` in (b) mehr als 10 Prozentpunkte über dem Wert aus P16 N2 (50,5 %) liegt. Ergebnis mit Datum und Befehl in den Bericht (Regel 3).

## 11. Vorführung (Lotse, nach der Prüfstufe)

Ohne Konten, mit `scripts/vorfuehrung.sh` (V2), X11-Sitzung aktiv:
1. Chat oben und unten nebeneinander (`--chat`): Video 20 s.
2. Durchlauf (`--durchlauf 1`): Video 60 s mit Hintergrund und Rahmen (eine ganze Runde, Regler über den Rand), Wechsel «Automatisch» → «Kanalpunkte» mit einer Einlösung (`--farbe`), Regler fährt zum Ziel.
3. Rahmen mit und ohne Glow, Fläche, Dock «Eigenschaften» der drei Bereiche: Fotos.
4. Ablage nur im Scratchpad von Lotse; die Präsentation zeigt Fotos, Videos und die Entscheide Lotse (Abschnitt 14).

## 12. Handtest (Regel 10) und Halte nach dem Bau

**Halte (macht Lotse mit dem Nutzer, je mit Freigabe in der Sitzung):** Übernahme auf `main`, Push, Installation (`scripts/installieren.sh` durch den Nutzer; Format 7 wird umgewandelt).

**Prüft Lotse** (Rechte aus `CLAUDE.md`, «Umgebung»; nie während eines Streams):
- **L1 Vorführung** (11.). Warum: Aussehen und Bewegung kann der Agent nur im Bildvergleich prüfen, nicht beurteilen.
- **L2 Browserquelle in OBS:** nach der Installation «Vorführung Rahmen» als Browserquelle in der Szene «test 2», Bild der Quelle holen (Glow über den Kasten hinaus, Öffnung durchsichtig über einer anderen Quelle), Durchlauf läuft weich; danach Testquelle löschen, Szene zurück. Warum: Chromium von OBS (Canvas `filter`, Bildrate der Browserquelle).

**Prüft der Nutzer:**
- **N1 Aussehen und Tempo:** Lichtlauf (Form, Länge, Tempo), Grundschein, Farbe der Rahmen, Tempo des Durchlaufs, Chat oben; dazu die Entscheide Lotse 1 bis 10. Warum: sichtbar, entscheidet der Nutzer.
- **N2 Rahmen um Kamera und Game-PiP** in seiner Szene in OBS (Lage und Grösse von Hand). Warum: echte Szene des Nutzers.
- **N3 Pausierte Belohnungen** bei «Automatisch» im eigenen Kanal ansehen (nur wenn das Studio die Belohnungen angelegt hat). Warum: echtes Konto.

## 13. Pakete (Regel 5)

Kein neues Paket. Qt Gui, Qt WebEngine (Tests) sind da.

## 14. Entscheide Lotse (Vorgabe, der Nutzer kann ändern)

| Nr. | Entscheid | Begründung |
|---|---|---|
| 1 | **Ein Regler für alles:** Modus «Kanalpunkte/Automatisch» und Runde gelten im ganzen Kern (`kern.ini [farbwahl]`), nicht je Quelle; der Umschalter steht im Bereich «Hintergrund» (wie gewünscht) und gleich auch im Bereich «Farbfläche» | Hintergrund und Farbflächen zeigen immer dieselbe Farbe, in allen Overlays, im Editor und in OBS; Rahmen ohne Hintergrund lassen sich trotzdem umschalten |
| 2 | **Einlösungen bei «Automatisch»:** zählen weiter, wirken erst nach dem Wechsel zurück; die Belohnungen werden auf Twitch pausiert, solange «Automatisch» läuft | kein Zuschauer zahlt Punkte ohne Wirkung; der Stand geht nicht verloren (3.2) |
| 3 | Runde 1 bis 10 min in ganzen Minuten, Standard 5 min; Richtung Rot → Gelb → Grün → Blau → Violett (Regler nach rechts) | Richtwert des Nutzers; 5 min ist ruhig im Stream; Richtung wie die Leiste von links nach rechts |
| 4 | Wellen und Farbflächen in Stufen von 0,5° Farbton, Regler-Kreis stufenlos | unsichtbare Stufen, viel weniger Last im Editor (3.4) |
| 5 | Chat «Oben»: neueste oben, ältere rücken nach unten, ausgeblendet wird unten; Nachrücken gespiegelt, Zeiten wie «Unten» | Spiegelbild des heutigen Verhaltens, nichts Neues zu lernen |
| 6 | **Glow:** Grundschein rundum (σ 8 px, 60 %) plus **Lichtlauf in Kometenform**: ein Lichtbogen, **Schweif 30 % des Umfangs**, **im Uhrzeigersinn, eine Runde in 6 s**, gleich schnell auch in den Ecken, Kopf hell (Reglerfarbe aufgehellt); alle Rahmen im Gleichtakt; die Öffnung bleibt frei, nach aussen bis 24 px über den Kasten | sichtbarer Umlauf um das PiP, ruhig genug für den Stream; Kamerabild unberührt (5.3) |
| 7 | Farbe der Farbfläche = Füllung des Reglers (L 0,75, C 0,15), voll deckend, ohne Verlauf | «die Farben des Reglers» |
| 8 | Ohne Stimme und ohne Durchlauf: Farbfläche in 195° (Türkis) | Standard der Hintergrund-Quelle |
| 9 | Neue Farbfläche: Rahmen, Rand 12 px, Ecken 16 px, Glow aus, Kasten 664 × 384 mittig, zuoberst | Kamera 640 × 360 passt genau hinein; Glow aus nach Vorgabe von Lotse, der Nutzer schaltet ihn ein |
| 10 | Zwei Spuren (A Chat und Farbfläche, B Regler und Durchlauf), Chat-Laufrichtung ohne eigene Spur | ~5 h weniger Wanduhr bei getrennten Dateien (8.1) |

## 15. Risiken und `[OFFEN]`

| Risiko oder offene Frage | Gegenmassnahme oder Stand |
|---|---|
| Daueranimation (Durchlauf, Lichtlauf) senkt die Bilder/s im Editor (P16 M1) | Stufen 0,5°, Schichten zwischengespeichert, Regler und Lichtpunkte billig; Messung in F2, B3 und Prüfstufe mit Grenze (10.) |
| Seite in OBS: dauerndes `requestAnimationFrame` mit Glow kostet auf dem Streaming-PC | nur solange etwas läuft; L2 prüft; Schichten nur bei neuer Stufe |
| Glow über den Kasten hinaus: Editor oder Bildvergleich schneiden ab | Rand 24 px fest, Test mit gedrehtem Rahmen (F3); Auswahl bleibt am Kasten |
| Canvas `filter: blur` gegen Gauss im Editor weicht ab | gemessene Grenze wie beim Schatten des Chats (P16 A7: höchstens 9 von 255) |
| `is_paused` bei fremden Belohnungen nicht möglich | Hinweis im Dock, zählen ohne Wirkung wie 3.2 |
| Uhren von Editor und OBS laufen auseinander | gleicher Anker vom Kern, Abweichung nur Laufzeit der Nachricht (Millisekunden); neuer Anker bei jeder Verbindung |
| Konflikte beim Rebase von B (`protocol`, `bildvergleich.cpp`, `docs/08`) | Tabelle 8.2, Blöcke am Ende, feste Nummern |
| Zwei Agenten bauen gleichzeitig: Zeittests scheitern | Fenstertests nur durch Lotse, Zeittests einzeln wiederholen; Prüfstufe ohne Last |
| Umfang (~2 170 Züge) für «kurz eingebaut» | entfällt Entscheid 2 (Pausieren), spart B2 (~110); Grundschein ohne Lichtlauf wäre ~60 Züge billiger, erfüllt aber «bewegt sich um das PiP» nicht |

## 16. Neue offene Punkte (kommen in V3 nach `docs/04-offene-punkte.md`)

- Kontextmenü der Leinwand kennt nur «Bild hinzufügen …», «Video hinzufügen …», «Text hinzufügen»; Chat, Hintergrund und Farbfläche fehlen dort (`mainwindowedit.cpp:588–590`).
- Lichtlauf einstellbar (Tempo, Länge, Richtung, zwei Bögen) und Deckkraft der Farbfläche.
- Farbfläche mit Verlauf wie die Wellen (Farbtöne h − 25 … h + 25).

## Annahmen und Interna-Entscheide

| Entscheid | Begründung |
|---|---|
| Format 7 statt neuer Felder in 6 | Version 6 verwirft unbekannte Felder und Arten; so meldet sie «neueres Format» |
| Modus und Runde in `kern.ini`, nicht im Format und nicht in `farbwahl.json` | gilt für den ganzen Kern (Entscheid 1); `update_settings` kann Teiländerungen; `farbwahl.json` behält Format 1 |
| Zeit des Durchlaufs in den Zeichnern aus einem Anker des Kerns | wie der Übergang in P16 (K-06); kein Takt im Kern, keine Flut von Nachrichten |
| `clock_ms` des Kerns für den Lichtlauf | alle Rahmen im Gleichtakt, auch zwischen Editor und OBS |
| `ReglerState` in `dss_common` und `web/regler.js` in G | beide Spuren brauchen ihn; ein Ort je Zeichner |
| Lichtpunkte mit radialem Verlauf statt Unschärfe je Bild | billig genug für 30 Bilder/s, in Qt und Canvas gleich |
| Glow nicht am Kasten beschnitten, Rand 24 px | Glow nach aussen sichtbar, Kasten = äusserer Rand des Rahmens |
| Dock-Zeilen «Regler» erst in V1 | berühren Dateien beider Spuren und brauchen Schnittstelle 24 |
| Schnittstelle 23 (G2) und 24 (B1) fest | feste Reihenfolge beim Zusammenführen, kein Umnummerieren |
| Kein neuer Schalter | keine neue Verbindung nach aussen; das Pausieren nutzt die vorhandene Anbindung mit dem Recht `channel:manage:redemptions` (P13) |

## Quellen

- **Lokal gelesen (2026-12-02):** `CLAUDE.md`, `.claude/HANDOFF.md` (Stand 2026-11-08, veraltet), `docs/archiv/prompts/P16-overlays.md`, `P16-quellen-checkliste.md`, `P16-overlay-checkliste.md`, `docs/06-overlay-format.md` (Overlay, Quelle, Arten, Versionen), `docs/08-kern-schnittstelle.md` (Kopf, Versionen 20–22, `update_settings`, «Hintergrund und Farbwahl», «Overlay-Server», «Chat-Quelle»), `docs/04-offene-punkte.md` (Punkte 140–146), `src/common/backgroundcolors.h`, `colorvote.h`, `chatlayout.h:150–181`, `backgroundview.h` (Suche), `src/render/backgroundrenderer.h`, `sourcerenderer.cpp:290–340`, `chatrenderer.h` (Suche), `src/app/backgroundproperties.cpp`, `chatproperties.cpp:44–103`, `docks.cpp`/`docks.h`/`mainwindowedit.cpp`/`panels.cpp` (Suchen), `web/overlay.js`, `web/hintergrund.js`, `web/overlay.html` (Suchen)
- **Nicht gelesen, vor dem jeweiligen Abschnitt zu lesen (Regel 4):**
  - Twitch Update Custom Reward (`is_paused`): https://dev.twitch.tv/docs/api/reference/#update-custom-reward (B2)
  - Canvas `filter`: https://html.spec.whatwg.org/multipage/canvas.html#dom-context-2d-filter, Radialverlauf: https://html.spec.whatwg.org/multipage/canvas.html#dom-context-2d-createradialgradient (F3)
  - Qt `QRadialGradient`: https://doc.qt.io/qt-6/qradialgradient.html, `QPainterPath::addRoundedRect`, gerade-ungerade-Füllung: https://doc.qt.io/qt-6/qpainterpath.html (F2)
  - OKLab/OKLCH wie P16: https://bottosson.github.io/posts/oklab/, https://www.w3.org/TR/css-color-4/#ok-lab (Abstand der Stufen, 3.4)
