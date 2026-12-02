# Checkliste P17: Menü «+» und Dock «Eigenschaften» (G2, C1, F4, V1)

Ergebnis von `ui-consistency:finding-patterns` für den Plan `P17-overlays-erweitert.md`, Abschnitt 7. Eingeordnet als **neue Seite** (Bereich «Farbfläche» mit Eintrag im Menü «+») und **zwei Änderungen an je einer Region bestehender Seiten** (Bereich «Chat»: Zeile «Neue Nachrichten»; Bereich «Hintergrund»: dritter Eintrag in «Farbe» und Zeile «Runde»). Für die neue Seite die ganze Phase, für die zwei Regionen die Zählung an genau dieser Stelle. Wie bei P16 liegt die Checkliste auf Auftrag im Repo. Lesestand 2026-12-02, Branch `lotse/p17` = e83fd55. Der Code gewinnt: Weicht er ab, gilt er, und die Zeile wird neu geprüft.

**Kein Entwurf.** Die Gestalt kommt aus dem Wunsch des Nutzers, seiner Wahl auf die Rückfragen von Lotse und den Entscheiden Lotse (Plan, Abschnitte 2, 3, 4, 5, 14).

**Referenz:** der Bereich «Hintergrund» (`src/app/backgroundproperties.cpp:48–108`), gewählt nach Stufe 7: neueste Seite je Art (P16 B7), dieselbe Herkunft der Farbe (Regler), dieselben Rollen (Auswahl, Kästchen, Pixelfeld, «Jetzt», Hinweis). Für Zahlenfelder mit Einheit zählt der Bereich «Chat» (`chatproperties.cpp:44–99`) mit.

**Art und Familie:** «Seite je Art im Dock «Eigenschaften»» (`kindPages`, `docks.h:107–109`). Familie: 5 Mitglieder (Bild, Video, Text, Chat, Hintergrund) von 6 Kandidaten (der Bereich «Chat-Bot» ist keine Seite je Art und zählt nur für «Jetzt», wie in P16). Grenze der Zählung: `src/app`. Theme: `src/app/theme.{h,cpp}` (Platzhalter `@name@` im Stylesheet), kein `DESIGN.md`. Abstände setzt nur der geteilte Baustein `section` (`panels.cpp:137–163`); keine Seite setzt eigene Ränder.

---

## 1. Blockierend oder offen in der Logik

Nichts blockiert die Oberfläche. Daten: Werte der Farbfläche und `newest_at` aus der Overlay-Datei (Format 7, G1), Änderungen über `update_source` (Schnittstelle 23, G2); Modus und Runde des Reglers aus `settings`, geändert über `update_settings` (Schnittstelle 24, B1), darum die Zeilen «Regler» erst in V1. «Jetzt» aus `color_vote`.

## 2. Baum der Rollen

```
Dock «Quellen»
  Knopf «+»  QMenu
    «Bild …», «Video …», «Text», «Chat», «Hintergrund»    vorhanden
    «Farbfläche»                                           neu (G2), nach «Hintergrund», ohne «…»
Dock «Eigenschaften»
  section «Transformation»                                 vorhanden, gilt auch für die Farbfläche
  kindPages (QStackedWidget)
    section «Chat»               kChatPage
      Plattform                  vorhanden
      Schrift, Grösse, Höchstens vorhanden
      Neue Nachrichten           neu (C1): QComboBox «Unten», «Oben», nach «Höchstens»
      Ausblenden nach … Jetzt    vorhanden
    section «Hintergrund»        kBackgroundPage
      Farbe                      geändert (V1): QComboBox «Kanalpunkte», «Automatisch», «Fest»
      Runde                      neu (V1): numberBox 1–10 « min», nach «Farbe», frei nur bei «Automatisch»
      Farbton … Jetzt, Hinweis   vorhanden («Farbton» grau bei «Automatisch»)
    section «Farbfläche»         kColorAreaPage = 6, neu (G2 Gerüst, F4, V1)
      Form                       QComboBox «Rahmen», «Fläche»
      Randbreite                 pixelBox, grau bei «Fläche»
      Eckenrundung               pixelBox
      Glow                       QCheckBox «Glow (läuft um den Rahmen)» über alle Spalten
      Farbe                      (V1) QComboBox «Kanalpunkte», «Automatisch» (gleicher Regler wie «Hintergrund»)
      Runde                      (V1) numberBox 1–10 « min», frei nur bei «Automatisch»
      Hinweis                    #hintLabel, drei Zeilen reserviert wie «Hintergrund» (nur bei fremden, nicht pausierbaren Belohnungen)
      Jetzt                      QLabel, Farbe des Reglers («Türkis, 195 °», «Automatisch, 212 °»), letzte Zeile
```

---

## 3. Checkliste

Suchen über `src/app` (2026-12-02):
- `addAction\(|kChatPage|kBackgroundPage|kTextPage =|addChat|addBackground` → Menü `docks.cpp:73–78`, Seiten `docks.h:107–109`, Wahl `mainwindow.cpp:1602–1606`, Kontextmenü der Leinwand `mainwindowedit.cpp:588–590`
- `QSpinBox \*(numberBox|pixelBox)\(|numberBox\(|pixelBox\(` → Bausteine `panels.cpp:84`, `:94`; `numberBox` 3 von 3 Zahlenfeldern mit Einheit in `chatproperties.cpp:57–67`; `pixelBox` 8 Treffer in `docks.cpp`, 1 in `backgroundproperties.cpp:72`
- `numberBox\(|pixelBox\(|setToolTip\(|addItem\(QStringLiteral|new QCheckBox|setSpecialValueText|setEnabled\(` (Anzahl) → `docks.cpp` 42, `chatproperties.cpp` 13, `backgroundproperties.cpp` 7
- `hintLabel|colorButton|propertySectionTitle|setSpacing|setContentsMargins` in `theme.cpp`, `panels.cpp` und den zwei Seiten → `#hintLabel` `theme.cpp:334–337`, `:369`; Abstände nur `panels.cpp:137–163`, keine in den Seiten

Jede Suche hat die Referenz getroffen (`backgroundproperties.cpp`).

### Dock «Quellen»
- [ ] **Menü «+»:** ein `addAction` «Farbfläche» nach «Hintergrund», ohne «…» (öffnet keinen Dialog), neues Feld `SourcesDock::addColorArea` neben `addChat`, `addBackground`. Entschieden: wie verlangt («Farbflächen als Element erstellen»); Schreibweise nach dem Muster der 3 Einträge ohne Dialog («Text», «Chat», «Hintergrund», `docs/08:687–688`, `docks.cpp:75–78`). Das Kontextmenü der Leinwand bleibt unverändert (kennt schon Chat und Hintergrund nicht, Punkt in Plan 16.).

### Dock «Eigenschaften», neue Seite «Farbfläche»
- [ ] **Seite:** `section("Farbfläche", pages, &g)` als Seite `kColorAreaPage = 6` nach `kBackgroundPage`, in eigenen Dateien `colorareaproperties.{h,cpp}` mit `createColorAreaPage`, `showColorAreaSource`, `enableColorAreaPage`, `connectColorAreaPage` wie die Referenz. Entschieden: geteilter Baustein `section`, 5 von 5 Seiten; Aufteilung in vier Funktionen wie die Referenz (Stufe 7).
- [ ] **Raster:** Beschriftung `QLabel` in Spalte 0, Feld in Spalte 1, Wert in Spalte 2 wo nötig, `setColumnStretch(1, 1)`, `setRowStretch(<letzte>, 1)`; keine eigenen Ränder oder Abstände (die setzt `section`). Entschieden: Mehrheit, 5 von 5 Seiten.
- [ ] **Auswahl** «Form» («Rahmen», «Fläche»), Rahmen zuerst (Standard beim Hinzufügen): `QComboBox` mit dem Wert in den Daten (`addItem(text, int(...))`), `setAccessibleName` wie die Beschriftung. Entschieden: Mehrheit, 5 von 5 Auswahlen auf Text, Chat, Hintergrund.
- [ ] **Pixelfelder** «Randbreite» (1–500), «Eckenrundung» (0–2000): geteilter Baustein `pixelBox` mit Grenzen aus `dss_common` (`kColorAreaBorderMin` …), «Randbreite» grau bei «Fläche». Entschieden: geteilter Baustein (8 + 1 Treffer); Freigabe wie «Höhe der Leiste» grau ohne Leiste (Referenz, `backgroundproperties.cpp:152`).
- [ ] **Kästchen** «Glow (läuft um den Rahmen)» über alle Spalten (`addWidget(box, row, 0, 1, 3)`). Entschieden: Mehrheit, 6 von 7 Kästchen auf den Seiten (P16: 3 von 4, dazu Chat 2, Hintergrund 1).
- [ ] **«Jetzt»:** letzte Zeile, `QLabel` mit `Qt::PlainText`; Text aus der Ansichtslogik in `dss_common` (`colorAreaNowText`, nutzt dieselben Wörter wie `backgroundNowText`: «Türkis, 195 °», «Automatisch, 212 °», «noch keine Stimme»). Entschieden: Referenz (`backgroundproperties.cpp:77–82`), Regel 9.
- [ ] **Hinweis:** `QLabel` `hintLabel`, gelb über `state="warning"`, Höhe fest für drei Zeilen wie die Referenz (`backgroundproperties.cpp:91`); Text nur, wenn «Automatisch» läuft und Belohnungen fremd sind und darum nicht pausiert werden können («Belohnungen nicht pausiert: von einem anderen Programm angelegt»). Entschieden: geteilter Selektor `#hintLabel` (`theme.cpp:334`, `:369`), wie «Bilder fehlen» in der Referenz.

### Region «Neue Nachrichten» im Bereich «Chat» (C1)
- [ ] **Zeile** «Neue Nachrichten» nach «Höchstens»: `QComboBox` «Unten» (Standard), «Oben» mit `int(dss::ChatNewestAt::…)` in den Daten, `setAccessibleName("Neue Nachrichten")`, Objektname `chatNewestAt`; die folgenden Zeilen rücken um eins, `setRowStretch` auf die neue letzte. Entschieden: Wahl des Nutzers («Neue Nachrichten unten/oben»); Auswahl wie «Plattform» auf derselben Seite (1 von 1, `chatproperties.cpp:49–53`), Gross am Anfang wie alle Einträge der Familie («Nur Twitch», «Kanalpunkte», «Fest»).

### Region «Farbe» und «Runde» in «Hintergrund» und «Farbfläche» (V1)
- [ ] **Auswahl «Farbe» im Hintergrund:** drei Einträge «Kanalpunkte», «Automatisch», «Fest». Angezeigt wird «Fest» bei `hue_mode` `fixed`, sonst der Modus des Reglers aus `settings`. Wahl «Kanalpunkte»/«Automatisch» schickt `update_source` (`hue_mode` `vote`, nur wenn nötig) und `update_settings` (`color_mode`); «Fest» nur `update_source`. Tooltip «Kanalpunkte und Automatisch gelten für alle Hintergründe und Farbflächen». Entschieden: Wahl des Nutzers («Umschalter im Hintergrund-Element»), Entscheid Lotse 1; Tooltip als Träger der Erklärung wie `hueToolTip` (Referenz, `backgroundview.h:35`).
- [ ] **Zeile «Runde»** nach «Farbe»: geteilter Baustein `numberBox(1, 10, " min")` mit `setKeyboardTracking(false)` und `keepValueVisible` wie die Zahlenfelder des Chats; frei nur bei «Automatisch»; schickt `update_settings` (`color_cycle_min`). «Farbton» grau bei «Automatisch» (Tooltip «Im Modus Automatisch läuft der Farbton von selbst»). Entschieden: geteilter Baustein, 3 von 3 Zahlenfeldern mit Einheit (`chatproperties.cpp:57–67`); Suffix mit Leerzeichen wie « s», « px».
- [ ] **Dieselben zwei Zeilen im Bereich «Farbfläche»** (nur «Kanalpunkte», «Automatisch»), gebaut aus einer gemeinsamen Hilfe `src/app/reglerrows.{h,cpp}`, die beide Seiten aufrufen. Entschieden: Entscheid Lotse 1; eine Hilfe statt zweier Kopien, weil zwei Seiten dieser Arbeit dieselbe Region schreiben (Skill, «By copy»), Ort im Bereich `src/app` neben den Seiten (nur das Dock nutzt sie).
- [ ] **Freigaben** nur aus der Ansichtslogik in `dss_common`, kein Umbau der Anordnung bei Wechseln (Regel 9); ohne Verbindung zum Kern alles grau wie heute (`enableBackgroundPage`).
- [ ] **Nicht übernehmen:** keine Regler (`QSlider`) für Randbreite oder Eckenrundung (Pixelwerte sind ganze Pixel, Regel 11, Feld wie die übrigen Pixelfelder); keine Farbwahl (`colorButton`) in der Farbfläche (Farbe kommt immer vom Regler); keine eigenen Ränder, Abstände oder Schriftgrössen in den Seiten; kein Bereich «Regler» im Dialog «Einstellungen».

---

## 4. Entscheide (Stufe, was entschied)

- Stufe 3 (wie verlangt): Laufrichtung im Chat-Element, Umschalter und Tempo im Hintergrund-Element, Felder der Farbfläche (Form, Randbreite, Eckenrundung, Glow).
- Stufe 4 (geteilte Bausteine): `section`, `pixelBox`, `numberBox`, `keepValueVisible`, `#hintLabel`.
- Stufe 6 (Mehrheit): Raster, Kästchen über alle Spalten, Auswahl mit Daten, Suffix mit Leerzeichen.
- Stufe 7 (Referenz gewählt): Aufbau wie «Hintergrund», «Jetzt» und Hinweis wie dort.
- Vorschlag (neuer geteilter Teil im Bereich `src/app`): `reglerrows` für die zwei Zeilen «Farbe»/«Runde», weil zwei Seiten dieser Arbeit sie schreiben. Liegt in V1 bei Lotse; ohne Zustimmung schreibt jede Seite die zwei Zeilen selbst.
- Keine neuen Theme-Werte.

### Neue Texte (zum Lesen durch den Nutzer)
- Menü und Bereich: «Farbfläche»
- Chat: «Neue Nachrichten» mit «Unten», «Oben»
- Hintergrund: «Farbe» mit «Kanalpunkte», «Automatisch», «Fest»; «Runde» mit « min»; Tooltips «Kanalpunkte und Automatisch gelten für alle Hintergründe und Farbflächen», «Im Modus Automatisch läuft der Farbton von selbst»; «Jetzt» «Automatisch, 212 °»
- Farbfläche: «Form» mit «Rahmen», «Fläche»; «Randbreite»; «Eckenrundung»; «Glow (läuft um den Rahmen)»; «Farbe», «Runde» wie oben; «Jetzt»; Hinweis «Belohnungen nicht pausiert: von einem anderen Programm angelegt»

## 5. Nicht gelesen, Kosten

- Nicht geöffnet: `mainwindow.cpp` (nur Suche), `panels.cpp` ausser über die Suche, `backgroundview.cpp`, `windowdata.cpp`, `coreclient.cpp`. F4 und V1 lesen sie vor dem Bau.
- Kosten (für beide Checklisten P17 und den Plan zusammen): etwa 16 geöffnete Dateien bzw. Ausschnitte im Projekt, etwa 20 Suchen; Skill-Dateien: `finding-patterns` (SKILL, `words.md`, `checklist.md`), `values` (SKILL). `conventions` und `decisions` nicht geöffnet; ihre Regeln stammen aus der Skill und den Checklisten P16. Keine Subagenten. Zahlen geschätzt, nicht genau mitgezählt.
