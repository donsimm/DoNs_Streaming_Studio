# Checkliste P16: Quellen «Chat» und «Hintergrund» im Fenster (G2, A8, B7)

Ergebnis von `ui-consistency:finding-patterns` für den Plan `P16-overlays.md`, Abschnitt 7. Eingeordnet als **neue Teile über mehrere Seiten** (zwei Einträge im Menü «+» des Docks «Quellen», zwei neue Seiten je Art im Dock «Eigenschaften»), also die ganze Phase. Wie bei P14 und P15 liegt die Checkliste auf Auftrag im Repo (die Skill legt sonst nichts im Repo ab). Lesestand 2026-12-01, Branch `lotse/p16` = d26f400. Der Code gewinnt: Weicht er ab, gilt er, und die Zeile wird neu geprüft.

**Kein Entwurf.** Die Gestalt kommt aus den Vorgaben von Lotse (Plan, Abschnitte 2, 4, 5, 15); der Nutzer wird während des Baus nicht gefragt.

**Referenz:** die Seite «Video» im Dock «Eigenschaften» (`docks.cpp:235–261`), gewählt nach Stufe 7: neueste Seite je Art (P12b b5) und die einzige mit Regler und Wertanzeige. Für Felder ohne Gegenstück auf «Video» zählt die Seite «Text» (`docks.cpp:263–305`) mit.

**Art und Familie:** «Seite je Art im Dock «Eigenschaften»» (Name des Projekts: `kindPages`, `kImagePage` … `kTextPage`, `docks.h:96–99`). Familie: 3 Mitglieder von 4 Kandidaten (Bild, Video, Text; der Bereich «Chat-Bot» ist keine Seite je Art, sondern immer da, und zählt nur für die Zeile «Jetzt»). Grenze der Zählung: `src/app`. Theme: `src/app/theme.{h,cpp}` (Platzhalter `@name@` im Stylesheet); kein `DESIGN.md`.

---

## 1. Blockierend oder offen in der Logik

Nichts blockiert die Oberfläche. Woher die Daten kommen, legt der Plan fest: Werte aus der Overlay-Datei (Format 6, Plan 2), «Jetzt» aus `overlay_chat` (A5) und `color_vote` (B6), Hinweis «Bilder fehlen» aus `background_files` (B2). Bis dahin zeigen die Seiten «–».

## 2. Baum der Rollen

```
Dock «Quellen»
  Knopf «+» (symbolButton hinzufuegen.svg)  QMenu
    «Bild …», «Video …», «Text»             vorhanden
    «Chat», «Hintergrund»                   neu, nach «Text», ohne «…» (kein Dateidialog)
Dock «Eigenschaften»
  Name, Hinweis                             vorhanden
  section «Transformation»                  vorhanden, gilt für alle Arten
  kindPages (QStackedWidget)
    section «Chat»          kChatPage       neu (A8)
      Plattform             QComboBox «Twitch und YouTube», «Nur Twitch», «Nur YouTube»
      Schrift               QLabel «Be Vietnam Pro» (nur Anzeige, Entscheid Lotse 3)
      Grösse                pixelBox (" px")
      Höchstens             QSpinBox, Sonderwert «so viele wie passen» bei 0
      Ausblenden nach       QSpinBox " s", Sonderwert «nie» bei 0
      Textfarbe             colorButton wie «Farbe» bei Text
      Schatten              QCheckBox über alle Spalten
      Plattform-Symbol      QCheckBox über alle Spalten
    section «Hintergrund»   kBackgroundPage neu (B7)
      Farbe                 QComboBox «Kanalpunkte», «Fest»
      Farbton               Regler 0–359 + Wert fester Breite («359 °»)
      Sättigung             Regler 0–200 + Wert («200 %»)
      Glow                  Regler 0–100 + Wert («100 %»)
      Farbleiste            QCheckBox «Farbleiste zeigen» über alle Spalten
      Höhe der Leiste       pixelBox (" px"), grau ohne Leiste
      Hinweis               #hintLabel «Bilder fehlen: …» (zwei Zeilen reserviert)
  section «Chat-Bot»        vorhanden («Jetzt», «Ausblenden»)
```

«Jetzt» der neuen Arten: in der jeweiligen Seite als letzte Zeile (Chat: «12 Nachrichten», Hintergrund: «Türkis, 195 °» bzw. «fest»), nicht im Bereich «Chat-Bot» (der gehört zum Laufzustand der Elemente).

---

## 3. Checkliste

Die gemeinsamen Suchen über `src/app` (2026-12-01):
- `section\(QStringLiteral|addAction\(|new QSlider|setSuffix|keepValueVisible|QComboBox|QCheckBox` in `docks.cpp`: Treffer in Zeilen 87–89 (Menü), 228, 235, 263, 310 (Bereiche), 244 (Regler), 201, 411, 450, 459 (Suffixe)
- `setSpecialValueText|pixelBox\(|propertySectionTitle"|createTwitchAccountRow\(|new QSlider|colorButton"|QScrollArea\(` (Anzahl): 26 Treffer in 9 Dateien; `pixelBox` und `colorButton` in `docks.cpp`, `setSpecialValueText` in `camerasetupdialog.cpp`
- `kindPages->setCurrentIndex|kTextPage|kVideoPage|kImagePage|kEmptyPage`: `docks.h:96–99`, `mainwindow.cpp:1582–1603`

Jede Suche hat die Referenz getroffen (`docks.cpp:235–261`).

### Dock «Quellen»
- [ ] **Menü «+»:** zwei `addAction` nach «Text»: «Chat», «Hintergrund», ohne «…», weil sie keinen Dialog öffnen (wie «Text», 1 von 1 Eintrag ohne Dialog; «Bild …», «Video …» öffnen einen Dateidialog). Neue Felder in `SourcesDock` (`addChat`, `addBackground`). Entschieden: wie verlangt (Plan G2), Schreibweise nach dem Muster der 3 Einträge (`docks.cpp:87–89`).

### Dock «Eigenschaften», Seiten je Art
- [ ] **Seite:** je `section("Chat" | "Hintergrund", r.kindPages, &g)` als neue Seite im `QStackedWidget`, Konstanten `kChatPage = 4`, `kBackgroundPage = 5` nach `kTextPage`; Wahl in `mainwindow.cpp` neben den drei bestehenden. Gebaut in eigenen Dateien `chatproperties.{h,cpp}` bzw. `backgroundproperties.{h,cpp}` (Plan 8.2), aufgerufen aus `createPropertiesDock`. Entschieden: geteilter Baustein `section`, 3 von 3 Seiten; eigene Dateien nach Plan 8.2 (Konflikte der zwei Spuren), das Aussehen bleibt das von `section`.
- [ ] **Raster:** Beschriftung `QLabel` in Spalte 0, Feld in Spalte 1, `setColumnStretch(1, 1)`, `setRowStretch(<letzte>, 1)`. Entschieden: Mehrheit, 3 von 3 Seiten (`docks.cpp:231–232`, `259–260`, `302–304`).
- [ ] **Kästchen** («Schatten», «Plattform-Symbol», «Farbleiste zeigen»): `QCheckBox` über alle Spalten (`addWidget(box, row, 0, 1, 3)`), damit ihre Breite die Spalte der Beschriftungen nicht bestimmt. Entschieden: Mehrheit, 3 von 4 Kästchen auf den Seiten («Wiederholen», «Am Ende anhalten», «Stumm»; «Kursiv» steht neben dem Schnitt).
- [ ] **Auswahl** («Plattform», «Farbe»): `QComboBox` mit Wert in den Daten des Eintrags (`addItem(text, int(...))`) und `setAccessibleName` wie die Beschriftung. Entschieden: Mehrheit, 3 von 3 Auswahlen auf «Text» (`docks.cpp:268–288`).
- [ ] **Pixelfelder** («Grösse», «Höhe der Leiste»): geteilter Baustein `pixelBox` (Suffix « px», `keepValueVisible`). Entschieden: geteilter Baustein, 11 Treffer in `docks.cpp`.
- [ ] **Zahlenfelder mit Einheit oder Sonderwert** («Höchstens», «Ausblenden nach»): `QSpinBox` mit `setKeyboardTracking(false)`, `keepValueVisible`, Suffix mit Leerzeichen (« s»), Sonderwert am kleinsten Wert über `setSpecialValueText` («so viele wie passen», «nie»). Entschieden: Suffix mit Leerzeichen als Mehrheit (« px», « °», « ms», « Bilder/s», 4 von 4 in `docks.cpp`); Sonderwert wie im Dialog «Kamera einrichten» («Standard», `camerasetupdialog.cpp`, 1 von 1 Muster für «kein Wert»).
- [ ] **Regler** («Farbton», «Sättigung», «Glow»): `QSlider` waagrecht, `setPageStep(10)`, `setAccessibleName`, Wert als `QLabel` rechts, rechtsbündig, Mindestbreite aus dem längsten Text («359 °», «200 %», «100 %»), Spalten 0/1/2 wie «Lautstärke». Entschieden: Referenz (`docks.cpp:244–257`, 1 von 1 Regler im Dock). Beim Ziehen gehen Änderungen wie alle Felder über das verzögerte Speichern (`savescheduler`), nicht bei jedem Schritt eine Datei.
- [ ] **Textfarbe:** `QToolButton` mit Objektname `colorButton` und dem Farbdialog mit Deckkraft wie «Farbe» bei Text. Entschieden: geteilter Baustein (`docks.cpp:279–283`), 1 von 1.
- [ ] **«Jetzt»:** letzte Zeile der Seite, `QLabel` mit `Qt::PlainText`, Beschriftung «Jetzt» wie im Bereich «Chat-Bot». Text nur aus der Ansichtslogik (`dss_common`, Regel 9: `chatSourceNowText`, `backgroundNowText`), ein neuer Stand ändert nur den Text. Entschieden: Referenz für diese Rolle ist der Bereich «Chat-Bot» (`docks.cpp:310–320`, 1 von 1).
- [ ] **Hinweis «Bilder fehlen»:** `QLabel` mit Objektname `hintLabel` (Theme `@textMuted@`, gelb über `[state="warning"]`), Höhe für zwei Zeilen immer reserviert; Text nennt den Ordner (`~/.config/dons-streaming-studio/hintergrund/`) und die fehlenden Dateien. Entschieden: geteilter Selektor `#hintLabel` (`theme.cpp:334–335`, `367`), Höhe wie die Zustandszeilen des Projekts (`lineSpacing() * n`, `settingsdialog.cpp:123`).
- [ ] **Freigaben:** «Farbton» frei nur bei «Fest» oder als Startwert bei «Kanalpunkte» (Tooltip «Farbton, solange niemand gewählt hat»); «Höhe der Leiste» grau ohne Leiste. Nur aus der Ansichtslogik, kein Umbau der Anordnung (Regel 9). Entschieden: wie die Freigaben der Seite «Video» («Am Ende anhalten» grau bei «Wiederholen», `docs/06`, «Art video»).
- [ ] **Nicht übernehmen:** keine Werte aus `stil-auszug.css` der Vorlage ins Dock (die gelten nur im Zeichner); kein eigener Bereich «Farbwahl» im Dock (die Einstellungen der Belohnungen stehen im Dialog «Einstellungen», Entscheid Lotse 14); keine Schriftauswahl wie bei «Text» (Entscheid Lotse 3); die Seite «Video» hat keine Sonderwerte, ihr Muster gilt dafür nicht.

---

## 4. Entscheide (Stufe, was entschied)

- Stufe 3 (wie verlangt): die Felder je Art (Vorgaben von Lotse: Plattform, Schriftgrösse, Zeilen bzw. Höhe, Ausblendzeit; Farbe, Sättigung, Glow, Leiste).
- Stufe 4 (geteilte Bausteine): `section`, `pixelBox`, `keepValueVisible`, `colorButton`, `#hintLabel`.
- Stufe 6 (Mehrheit): Raster, Kästchen über alle Spalten, Auswahl mit Daten, Suffix mit Leerzeichen.
- Stufe 7 (Referenz gewählt): Regler wie «Lautstärke», «Jetzt» wie «Chat-Bot».
- Keine neuen Theme-Werte. Kein neuer geteilter Baustein; die drei Regler der Seite «Hintergrund» schreiben das Muster der «Lautstärke» je Zeile (eine kleine Hilfe in `backgroundproperties.cpp`, wie die Reglerzeile in `camerapage.cpp`, Entscheid 1 des Nutzers in P15).

### Neue Texte (zum Lesen durch den Nutzer)
- Menü: «Chat», «Hintergrund»
- Bereiche: «Chat», «Hintergrund»
- Chat: «Plattform» mit «Twitch und YouTube», «Nur Twitch», «Nur YouTube»; «Schrift» «Be Vietnam Pro»; «Grösse»; «Höchstens» mit Sonderwert «so viele wie passen» und Suffix « Nachrichten»; «Ausblenden nach» mit Sonderwert «nie»; «Textfarbe»; «Schatten»; «Plattform-Symbol»; «Jetzt» «12 Nachrichten», «keine Nachricht»
- Hintergrund: «Farbe» mit «Kanalpunkte», «Fest»; «Farbton»; «Sättigung»; «Glow»; «Farbleiste zeigen»; «Höhe der Leiste»; «Jetzt» «Türkis, 195 °», «noch keine Stimme», «fest»; Hinweis «Bilder fehlen: maske-glow.png in ~/.config/dons-streaming-studio/hintergrund/»; Tooltip «Farbton, solange niemand gewählt hat»

## 5. Nicht gelesen, Kosten

- Nicht geöffnet: `mainwindow.cpp` ausser über die Suche, `panels.cpp` (`section`), `camerasetupdialog.cpp` (nur über die Suche), `savescheduler.cpp`.
- Kosten (für alle drei Checklisten zusammen): etwa 14 geöffnete Dateien bzw. Ausschnitte im Projekt, etwa 12 Suchen; Skill-Dateien: `finding-patterns` (SKILL, `words.md`, `checklist.md`), `values` (SKILL). `conventions` und `decisions` nicht geöffnet; ihre Regeln stammen aus der Skill und der Checkliste P15 e. Keine Subagenten.
