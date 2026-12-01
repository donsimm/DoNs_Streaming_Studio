# Checkliste P16: Dialog «Einstellungen» mit «YouTube» und «Farbwahl mit Kanalpunkten» (G3, A12, B8)

Ergebnis von `ui-consistency:finding-patterns` für den Plan `P16-overlays.md`, Abschnitt 7. Eingeordnet als **neue Teile einer bestehenden Seite über zwei Spuren** (zwei neue Bereiche und ein Bildlauf für den ganzen Dialog), also die ganze Phase. Liegt auf Auftrag im Repo. Lesestand 2026-12-01, Branch `lotse/p16` = d26f400. Der Code gewinnt.

**Kein Entwurf.** Gestalt aus den Vorgaben von Lotse (Plan 5.4, 6., Entscheid 14).

**Referenz:** der Bereich «Twitch» im Dialog (`settingsdialog.cpp:85–124`, `218–296`), benannt durch die Vorgabe «Anmeldung … wie bei Twitch» (Stufe 3) für «YouTube»; für «Farbwahl» gewählt nach Stufe 7 (der einzige Bereich mit Knöpfen, die sofort etwas beim Kern auslösen).

**Art und Familie:** «Bereich im Dialog «Einstellungen»» (Titel `#propertySectionTitle` und Linie `#propertySectionLine` im selben `QFormLayout`). Familie: 3 Mitglieder (OBS, Twitch, Kamera-Dienst) von 4 Kandidaten (der Kopf ohne Titel mit Port und Adresse zählt nicht). Grenze: `src/app/settingsdialog.cpp`, für den Bildlauf `src/app`. Theme: `src/app/theme.{h,cpp}`; kein `DESIGN.md`.

---

## 1. Blockierend oder offen in der Logik

Nichts blockiert. Daten: `youtube_status` und Felder `youtube_*` (A12), `color_vote` und Felder `color_vote_*`, `color_rewards_create`, `color_vote_reset` (B6). `[OFFEN]` Die Höhe des Dialogs heute ist nicht gemessen (Plan, Befunde: geschätzt ~1050 px mit beiden neuen Bereichen); G3 misst sie im Test.

## 2. Baum der Rollen

```
Dialog «Einstellungen»            QDialog, QVBoxLayout
  Bildlauf                        neu (G3): QScrollArea wie #propertiesScroll, darin das QFormLayout
    Kopf                          Port, Adresse, Datei, Hinweis (vorhanden)
    Bereich «OBS»                 vorhanden
    Bereich «Twitch»              vorhanden
    Bereich «YouTube»             neu (A12), nach «Twitch»
      Titel + Linie               #propertySectionTitle, #propertySectionLine
      «Mit YouTube verbinden»     QCheckBox, Zeile ohne Beschriftung
      Client-ID                   QLineEdit, Platzhalter
      Client Secret               QLineEdit Password + «Secret löschen» (gilt mit OK)
      Konto                       Kontozeile wie «Kanal» bei Twitch (Seite 0: Name, «Anmelden …»/«Abmelden»;
                                  Seite 1: Code gross, Adresse, Restzeit, «Im Browser öffnen», «Code kopieren»,
                                  «Abbrechen»)
      Tageskontingent             QSpinBox, Suffix « Einheiten»
      Zustand                     QLabel, drei Zeilen reserviert (Live-Chat, Kontingent)
    Bereich «Kamera-Dienst»       vorhanden
    Bereich «Farbwahl mit Kanalpunkten»  neu (B8), am Ende
      Titel + Linie
      Kosten                      QSpinBox, Suffix « Punkte»; Hinweis «ändert die Kosten auf Twitch mit «OK»»
      Halbwertszeit               QSpinBox, Suffix « min»
      Belohnungen                 QLabel Zustand + QPushButton «Auf Twitch anlegen …» (sofort, mit Rückfrage)
      Abstimmung                  QLabel Stand («Türkis 900, Rot 120 …») + QPushButton «Zurücksetzen …»
  Meldung                         #settingsProblem, drei Zeilen (vorhanden, ausserhalb des Bildlaufs)
  Knopfzeile                      QDialogButtonBox OK, Abbrechen, Zurücksetzen (vorhanden, ausserhalb)
```

---

## 3. Checkliste

Suchen (2026-12-01) über `src/app/settingsdialog.cpp`: `sectionTitle|addSection|section\(|Twitch|Kamera-Dienst|QLineEdit|setEchoMode|QPushButton|settingsProblem|QSpinBox` (Zeilen 15–466); über `src/app`: `setSpecialValueText|pixelBox\(|propertySectionTitle"|createTwitchAccountRow\(|new QSlider|colorButton"|QScrollArea\(` (26 Treffer, 9 Dateien; `propertySectionTitle"` in `settingsdialog.cpp` 3-mal, `createTwitchAccountRow(` 3-mal = 1 Erklärung + 2 Aufrufe); in `theme.cpp`: `propertySectionTitle|propertySectionLine|hintLabel|propertiesScroll|settingsProblem|stateError|stateConnecting` (Zeilen 309–412). Jede Suche traf die Referenz.

- [ ] **Bildlauf (G3, die Stelle, die die Arbeit ändert):** Das `QFormLayout` kommt in ein Widget in einer `QScrollArea` mit `setWidgetResizable(true)`, `NoFrame`, ohne waagrechte Leiste; Objektnamen in die Selektorliste neben `#propertiesScroll, #propertiesForm` (`theme.cpp:363`). Meldung und Knopfzeile bleiben ausserhalb, immer sichtbar. Höhe des Dialogs höchstens die verfügbare Höhe des Bildschirms (`screen()->availableGeometry()`). Entschieden: Mehrheit, die Bildlaufbereiche des Projekts sind alle so geschrieben (4 von 4 laut Checkliste P15 e, dazu 2 in `camerapage.cpp`); nötig, weil der Dialog sonst höher wird als 1080 px (Plan, Befunde).
- [ ] **Bereich:** Titel `QLabel` mit `#propertySectionTitle`, darunter `QFrame` `#propertySectionLine` mit `setFixedHeight(1)`, beide als eigene Zeile im selben `QFormLayout`, damit die Felder bündig stehen. Gebaut in eigener Methode `createYouTubeSection(form)` bzw. `createColorVoteSection(form)` (Plan 8.2). Entschieden: Mehrheit, 3 von 3 Bereichen (`settingsdialog.cpp:51–57`, `87–93`, `128–134`).
- [ ] **«Mit YouTube verbinden»:** `QCheckBox` in einer Zeile ohne Beschriftung (`addRow(QString(), box)`), Objektname `settingsYouTubeEnabled`. Entschieden: Mehrheit, 3 von 3 («Mit OBS verbinden», «Mit Twitch verbinden», «Mit dem Kamera-Dienst verbinden»).
- [ ] **Client-ID und Client Secret:** wie bei Twitch: Client-ID `QLineEdit` mit Platzhalter «aus der Google Cloud Console, kein Passwort»; Secret `QLineEdit` mit `Password`, daneben «Secret löschen» (`setAutoDefault(false)`, Tooltip «Löscht das gespeicherte Secret mit «OK»»), Beschriftung mit `setBuddy`; Secret beim Schliessen leeren (Regel 12). Entschieden: wie verlangt («wie bei Twitch»), Schreibweise der Referenz (`settingsdialog.cpp:96–113`, `154–162`); 2 von 2 verdeckte Felder im Dialog so geschrieben (OBS-Passwort, Twitch-Secret).
- [ ] **Kontozeile «Konto»:** dieselbe Zeile wie «Kanal»/«Bot» bei Twitch (zwei Seiten: angemeldet/abgemeldet bzw. Anmeldung unterwegs mit Code, Adresse, Restzeit, «Im Browser öffnen», «Code kopieren», «Abbrechen»). **Kein Kopieren:** `createTwitchAccountRow` wird zu `createAccountRow(row, service, account, objectPrefix)` verallgemeinert und von Twitch (2-mal) und YouTube (1-mal) genutzt; die Ansicht kommt aus `dss_common` (`youTubeAccountView` neben `twitchAccountView`). Bei Loopback statt Gerätecode (Plan 6., A10) zeigt Seite 1 statt des Codes «Anmeldung im Browser läuft …» mit «Abbrechen». Entschieden: wie verlangt, Herausziehen nach Skill Schritt 5 («zwei Stellen schreiben dasselbe»); Entscheid Lotse (Interna, gleiche Datei, kein neuer Baustein ausserhalb des Dialogs), im Bericht A12 nennen.
- [ ] **Zahlenfelder** («Tageskontingent», «Kosten», «Halbwertszeit»): `QSpinBox` mit Suffix mit Leerzeichen (« Einheiten», « Punkte», « min»), `keepValueVisible`, Bereich aus den Grenzen des Kerns (wie `m_port`, «Bereich aus der Nachricht des Kerns»). Gelten mit «OK» über `update_settings`. Entschieden: Mehrheit der Suffixe mit Leerzeichen (4 von 4 im Dock «Eigenschaften»), Bereich nach der Referenz `m_port` (`settingsdialog.cpp:31–34`).
- [ ] **Zustand YouTube:** `QLabel` mit Umbruch, `AlignLeft | AlignTop`, feste Höhe `lineSpacing() * 3` (Regel 9), Beschriftung «Zustand», Objektname `settingsYouTubeStatus`; Text nur aus der Ansichtslogik. Entschieden: Referenz `#settingsTwitchStatus` (`settingsdialog.cpp:118–124`, 1 von 1).
- [ ] **Sofort-Knöpfe der Farbwahl:** «Auf Twitch anlegen …» und «Zurücksetzen …» als `QPushButton` mit `setAutoDefault(false)`, jeder mit Rückfrage über den geteilten Baustein `confirm()` (Text nennt, was auf Twitch entsteht: sechs Belohnungen, Kosten); senden sofort (`color_rewards_create`, `color_vote_reset`), nicht erst mit «OK», wie «Anmelden …» bei Twitch. Frei nur, wenn der Kanal angemeldet ist bzw. es einen Stand gibt; sonst Tooltip mit Grund. Antwort des Kerns in `#settingsProblem`. Entschieden: Referenz «Anmelden …» für «sofort mit …» (1 von 1 Sofort-Knopf im Dialog); Rückfrage über `confirm` als geteilter Baustein (`dialogs.h`; Suche `bool confirm\(|confirm\(this|confirm\(window` über `src/app`: 19 Treffer in 10 Dateien, 2026-12-01).
- [ ] **Zustandszeilen der Farbwahl** («Belohnungen», «Abstimmung»): `QLabel` links, Knopf rechts in einer `QHBoxLayout`-Zeile (wie die Zeile «Passwort» mit Knopf, `settingsdialog.cpp:74–83`), Farbe über `state` mit `#hintLabel[state=…]` («nicht angelegt» grau, «angelegt» normal, `foreign` gelb mit Hinweis «nicht vom Studio angelegt: Einlösungen zählen, werden aber nicht als erledigt markiert», `error` rot). Entschieden: Zeile mit Feld und Knopf nach der Referenz (2 von 2 im Dialog); Farben über den geteilten Selektor (`theme.cpp:334–335`).
- [ ] **Graue Bereiche:** ohne YouTube im Kern (`DSS_CORE_YOUTUBE` aus) bleibt «YouTube» grau, ohne Twitch im Kern «Farbwahl», wie «Twitch» und «Kamera-Dienst» (`settingsdialog.cpp:451–458`). Entschieden: Mehrheit, 2 von 2 Bereichen mit Schalter.
- [ ] **Nicht übernehmen:** keinen zweiten Zustand für YouTube in der Kopfzeile des Fensters ausser dem vorhandenen Knopf «YouTube» (`headerbar.cpp:201`); keine eigene Farbe für Titel; keine Gerätecode-Seite von Hand nachgebaut (über `createAccountRow`); die Platzhalter-Adresse von OBS («192.0.2.116») nicht für YouTube.

---

## 4. Entscheide

- Stufe 3: «Anmeldung wie bei Twitch», Knopf zum Anlegen nur durch den Nutzer, Kosten und Halbwertszeit einstellbar.
- Stufe 4: `#propertySectionTitle`/`Line`, `confirm`, `keepValueVisible`, `#hintLabel`, `#settingsProblem`.
- Stufe 6: Bildlauf, Kästchen ohne Beschriftung, verdeckte Felder, graue Bereiche.
- Stufe 7: «Anmelden …» als Muster der Sofort-Knöpfe.
- Herausziehen `createAccountRow`: Entscheid Lotse (sonst müsste der Nutzer gefragt werden, Skill Schritt 5; der Auftrag verbietet Fragen, die Wahl steht im Plan unter «Entscheide Lotse» sinngemäss bei den Interna).

### Neue Texte (zum Lesen durch den Nutzer)
- «YouTube», «Mit YouTube verbinden», «Client-ID», Platzhalter «aus der Google Cloud Console, kein Passwort», «Client Secret», «Secret löschen», «Konto», «Tageskontingent», Suffix « Einheiten», «Zustand» mit zum Beispiel «Live-Chat: kein aktiver Stream», «Live-Chat verbunden», «Kontingent heute: 1 240 von 10 000», «Kontingent fast aufgebraucht, Abfragen angehalten bis 09:00»
- «Farbwahl mit Kanalpunkten», «Kosten» mit Suffix « Punkte» und Hinweis «gilt auch auf Twitch, sobald du «OK» drückst», «Halbwertszeit» mit Suffix « min», «Belohnungen» mit «nicht angelegt», «6 angelegt», «nicht vom Studio angelegt: …», «Auf Twitch anlegen …», «Abstimmung» mit «noch keine Stimme» bzw. «Türkis 900 · Rot 120 · …», «Zurücksetzen …»
- Rückfragen: «Sechs Belohnungen «Farbe: Rot» bis «Farbe: Violett» zu je 250 Punkten auf deinem Twitch-Kanal anlegen?», «Abstimmung zurücksetzen? Alle Punkte verfallen, die Farbe bleibt stehen.»

## 5. Nicht gelesen, Kosten

- Nicht geöffnet: `settingsdialog.cpp` ab Zeile 220 ausser über die Suche, `settingsdialog.h`, `headerbar.cpp`, die Funktion `confirm` (nur aus der Checkliste P15 e).
- Kosten: gemeinsam mit `P16-quellen-checkliste.md`, Abschnitt 5.
