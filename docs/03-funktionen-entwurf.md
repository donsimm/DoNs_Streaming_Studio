# 03 – Funktionen je Modul (Entwurf)

Stand: 2026-12-02 (Abschnitt «Chat-Laufrichtung, Durchlauf und Farbfläche» nach P17; E-17 teilweise und Abschnitt «Chat-Quelle und Hintergrund» nach P16; 2026-11-17: Abschnitt «Kameras und Licht» nach P15; E-22 ergänzt nach Entscheid vor P08, E-28 nach P10a, E-20 und E-21 nach P12b). Dieser Entwurf fasst zusammen, was der Nutzer genannt hat (du), was auf dem Bild der Oberfläche zu sehen ist (Bild) und was im alten Repo `donstv_Studio` stand (altes Repo, Funktionsliste `docs/01-funktionen.md`). Die Prioritäten des Editors sind entschieden (2026-11-02). Alles andere ist zu bestätigen und noch nicht priorisiert.

## Editor (Hauptfokus)

Prioritäten entschieden (2026-11-02, vom Nutzer bestätigt). MUSS: gehört in die erste lauffähige Version. SOLL: direkt danach. KANN: später oder abhängig von einem anderen Modul. Herkunft der Funktionen: du, Bild, altes Repo (siehe oben).

| Nr. | Funktion | Stufe | Grund |
|---|---|---|---|
| E-01 | Overlays anlegen, umbenennen, kopieren, löschen; Auflösung pro Overlay | MUSS | Grundlage für alles |
| E-02 | Overlays speichern und beim Start wieder laden | MUSS | Ohne geht alles bei jedem Neustart verloren |
| E-03 | Quelle Text | MUSS | Vom Nutzer genannt. Umfang: Tabelle TX-01 bis TX-16 unten |
| E-04 | Quelle Bild | MUSS | Vom Nutzer genannt |
| E-05 | Quelle Video und WebM mit Alpha | MUSS | Vom Nutzer genannt; Dekodierweg in P02 (M1) gemessen |
| E-06 | Quelle GIF | SOLL | Bild und Video zuerst |
| E-07 | Quellen hinzufügen, entfernen, Reihenfolge ändern, ein- und ausblenden | MUSS | Bild der Oberfläche |
| E-08 | Verschieben, skalieren, drehen mit der Maus und per Zahleneingabe (X, Y, Breite, Höhe, Drehung), ganze Pixel | MUSS | Bild der Oberfläche, CLAUDE.md Regel 11 |
| E-09 | Lineale, Zoom «Einpassen», Anzeige der Zeigerposition | MUSS | Bild der Oberfläche |
| E-10 | Einrasten, Raster, Hilfslinien, Ausrichten | SOLL | Bearbeiten geht auch ohne |
| E-11 | Schriften als Dateien: Be Vietnam Pro als Standard, eigene Schriftdateien | MUSS | Beide Zeichner laden dieselbe Datei. Systemschriften des Studio-PCs fehlen in OBS auf dem Streaming-PC (Einschätzung, nicht gemessen) |
| E-12 | Ausgabe als Browserquelle mit kopierbarer URL (mit Token), Aktualisierung in OBS ohne Neuladen | MUSS | Hauptweg der Ausgabe; Prüfung in OBS wartet auf T-04 Umgesetzt mit P10 (abgenommen 2026-11-04). |
| E-13 | Vorschau mit einstellbarer Bildrate und Verkleinerung | SOLL | Leinwand funktioniert auch mit fester Bildrate |
| E-14 | Animationen pro Quelle (Schweben, Atmen, Schreibmaschine) | SOLL | Grösstes Risiko für Abweichungen zwischen den Zeichnern, erst nach dem Konzept der zwei Zeichner |
| E-15 | Konfiguration exportieren und importieren | SOLL | Speichern (E-02) reicht für den Anfang |
| E-16 | ~~Helles Design~~ | gestrichen | Entscheid des Nutzers 2026-11-02: kein helles Design |
| E-17 | Spezialquellen: Chat-Box, Alert-Box, Ereignisliste, Zielbalken | KANN | Brauchen die Twitch-Anbindung, kommen mit dem Chat-Bot. **Chat-Box gebaut mit P16** (Quelle «Chat», Twitch und YouTube, Abschnitt «Chat-Quelle und Hintergrund»); Alert-Box, Ereignisliste und Zielbalken offen |
| E-18 | Quellen an die aktive OBS-Szene koppeln | KANN | Braucht obs-websocket, wartet auf T-05 |
| E-19 | NDI, höchstens 2 Ausgänge | KANN | Bereits als «später» entschieden, wartet auf T-03 und das NDI-SDK |
| E-20 | Ton von Videos über eine Audiokarte des Studio-PCs (über das Mischpult zum Streaming-PC) | MUSS | Entscheid des Nutzers 2026-11-02, gehört zu E-05. Gebaut mit P12b (2026-11-14, Handtest steht aus): Der Kern spielt den Ton über PipeWire nach den Meldungen der Seite in OBS, von vorne beim Aktivieren der Szene; Lautstärke 0–100 % und «Stumm» je Videoquelle im Dock «Eigenschaften», Bereich «Video»; Editor und Browserquelle bleiben stumm |
| E-21 | Audioausgang des Editors wählbar (ein Ausgang für alle Quellen) | SOLL | Nutzer: «schön wäre, wenn man den wählen könnte». Gebaut mit P12b (2026-11-14, Handtest steht aus): Zeile «Ton Videos» im Dock «Steuerung» mit Ausgang («Kein Ausgang» zuerst), Versatz −500 bis +500 ms und Hinweis «Ausgang fehlt»; Ausgang je Zweck (Antwort des Nutzers 2026-11-09), heute nur «Ton der Videos» |
| E-22 | Rückgängig und Wiederholen | SOLL | Entscheid des Nutzers 2026-11-02 (vor P08): Änderungen wirken sofort, Rückgängig kommt später |
| E-23 | Kopfbereich fest über die ganze Fensterbreite, Docks immer darunter | MUSS | Wunsch des Nutzers 2026-11-03 (Handtest P08), Umsetzung P09 |
| E-25 | Transformieren wie OBS: kopieren, einfügen (auch in ein anderes Overlay), zurücksetzen (Lage 0/0, Originalgrösse, Drehung 0°, nicht gespiegelt; bei Text bleibt die Grösse), 90° im und gegen den Uhrzeigersinn, 180°, waagrecht und senkrecht spiegeln, auf Leinwand einpassen, auf Leinwand strecken, zentrieren, senkrecht und waagrecht zentrieren. Per Rechtsklick auf die Quelle (Leinwand und Dock «Quellen») und im Menü «Bearbeiten». Zuschneiden nicht enthalten | MUSS | Wunsch des Nutzers 2026-11-03, nach Menü «Transform» von OBS (`frontend/data/locale/en-US.ini`) |
| E-26 | Dock «Eigenschaften» in Bereiche geteilt: oben Name; Bereich «Transformation» (X, Y, Breite, Höhe, Drehung, Spiegeln); Bereich nach Art («Text», «Video», «Bild») mit den übrigen Eigenschaften. Kleine Titel, feine Trennlinien wie im Kopfbereich. Das Mausrad scrollt im ganzen Dock nur und ändert keine Auswahlliste, kein Zahlenfeld und keinen Schieberegler, auch mit Fokus (`docs/01-festlegungen.md`, «Bearbeiten im Fenster») | MUSS | Wunsch des Nutzers 2026-11-03; Mausrad Wunsch des Nutzers 2026-12-03 |
| E-27 | Mehrfachauswahl wie OBS: mehrere Quellen wählen (Strg+Klick), gemeinsam verschieben, drehen und die Befehle aus E-25 auf alle anwenden | SOLL | Entscheid des Nutzers 2026-11-03 (Punkt 62) |
| E-28 | Dock «Medien»: Mediendateien des Datenordners als Liste mit Spalten (Vorschaubild, Name, Typ, Grösse), Ordner beliebig tief, ursprünglicher Name umbenennbar, Hinzufügen mehrerer Dateien, Löschen nur ungenutzter Dateien («verwendet in …»), Ziehen auf die Leinwand und in die Liste «Quellen» | MUSS | Wunsch und Entscheide des Nutzers 2026-11-03 (nach P10a), Einzelheiten in `docs/archiv/04-erledigte-punkte.md`, «Wünsche nach P10a». Baustein P10b |
| E-29 | Browserquelle direkt in OBS anlegen und nachführen über obs-websocket: Knopf im Editor (zum Beispiel «In OBS anlegen»), Adresse in OBS nach «Neuer Token» oder neuer Adresse vom Kern nachgeführt; kein Kopieren zwischen den PCs mehr | MUSS | Wunsch und Entscheid des Nutzers 2026-11-04 (Handtest P10: Weg der Adresse über Mousepad und `ssh` nur als Notlösung). Braucht T-05; Passwort von OBS nie im Klartext (CLAUDE.md, Regel 12). Baustein P10c |
| E-24 | Schalter pro Overlay «Ausgabe ein/aus» links neben dem Eintrag in der Liste; aus = Browserquelle zeigt nichts (leer, durchsichtig), Editor bleibt bearbeitbar | MUSS | Wunsch des Nutzers 2026-11-03, Umsetzung P10 Umgesetzt mit P10 (abgenommen 2026-11-04). |

### Quelle Text (E-03)

Umfang entschieden (2026-11-02, vom Nutzer bestätigt). Stufen wie beim Editor. Alle Werte in ganzen Pixeln der Overlay-Auflösung (CLAUDE.md Regel 11). Animationen gehören zu E-14.

| Nr. | Eigenschaft | Stufe | Grund |
|---|---|---|---|
| TX-01 | Inhalt mehrzeilig, Zeilenwechsel von Hand (Enter) | MUSS | Grundfunktion |
| TX-02 | Schriftdatei und Schnitt (Gewicht, kursiv) | MUSS | Baut auf E-11 auf |
| TX-03 | Schriftgrösse in Pixeln | MUSS | Grundfunktion |
| TX-04 | Textfarbe mit Deckkraft | MUSS | Grundfunktion |
| TX-05 | Ausrichtung waagrecht: links, Mitte, rechts | MUSS | Grundfunktion |
| TX-06 | Ausrichtung senkrecht in der Box: oben, Mitte, unten | SOLL | Nützlich bei fester Boxgrösse |
| TX-07 | Zeilenabstand und Zeichenabstand | SOLL | Feinarbeit |
| TX-08 | Umriss (Farbe, Breite) | SOLL | Lesbarkeit im Stream |
| TX-09 | Schatten (Farbe, Versatz X/Y, Unschärfe) | SOLL | Lesbarkeit im Stream |
| TX-10 | Hintergrundfläche hinter dem Text (Farbe, Innenabstand, runde Ecken) | SOLL | Ersetzt eine separate Bildquelle |
| TX-11 | Automatischer Zeilenumbruch an der Breite der Box | SOLL | Rechnet nur der Kern, die Zeichner brechen nie selbst um (K-04) |
| TX-12 | Verhalten bei zu langem Text: abschneiden oder Schrift verkleinern | KANN | Erst nach TX-11 sinnvoll |
| TX-13 | Farbverlauf als Füllung | KANN | Gestaltung |
| TX-14 | Unterschiedliche Formate in einem Text (einzelnes Wort fett oder farbig) | KANN | Aufwendig in beiden Zeichnern |
| TX-15 | Umwandlung in Gross- oder Kleinbuchstaben | KANN | Gestaltung |
| TX-16 | Platzhalter im Text, zum Beispiel letzter Follower | KANN | Braucht die Twitch-Anbindung, kommt mit dem Chat-Bot |

## Kopfbereich und Allgemeines

- Modul-Reiter, Verbindungsanzeige für Twitch, YouTube, OBS und NDI, Leistungsanzeige für CPU, RAM und LAN (Bild).
- Einstellungen: dunkles und helles Design (altes Repo).
- Konfiguration speichern, laden, exportieren, importieren (altes Repo).

## Chat-Bot (nochmals zu prüfen)

- Zuerst: Twitch-Anmeldung, Chat ansehen, Nachrichten senden, Commands verwalten und ausführen (Name, Befehl, Berechtigung, Cooldown, Antwort), Protokoll (altes Repo).
- Gebaut mit P13 (2026-11-15, Handtest steht aus): Anmeldung von Kanal und Bot (Bereich «Twitch» im Dialog «Einstellungen»), Ereignisse von Twitch auf dem Ereignisfluss (Chat-Nachricht, erste Nachricht im Stream, Follow, Sub, Resub, Geschenk einzeln und als Bündel, Cheer, Raid, Kanalpunkte, Stream online und offline, dazu `obs.scene_changed`), Reiter «Chat-Bot» mit Kopfzeile und Unterreiter «Live» mit der Liste «Ereignisse» (höchstens 200). Nachrichten senden, Befehle und Aktionen kommen mit P14 (Aktionssystem, `docs/archiv/prompts/P14-chatbot.md`).
- Danach: Actions, Queues, Variablen, Timer, Trigger (Streamer.bot-Stil) und Import einer früheren Streamer.bot-Installation (altes Repo; der Nutzer hatte den Import als wichtig bezeichnet).
- Chat-Spiele mit Anzeige im Overlay (du). Ablauf: Chat-Ereignis, Spiellogik, Anzeige per Browserquelle.

## Kameras und Licht

Gebaut mit P15 (2026-11-15 bis 2026-11-17; Prüfstufe «Baustein» und Gerätetest stehen aus). Entscheide: `docs/01-festlegungen.md`, «Kamerasteuerung (P15)»; Schnittstelle des Dienstes: `docs/09-kamera-dienst.md`; Bericht `docs/archiv/berichte/P15-bericht.md`.

- **Kamera-Dienst** auf dem Streaming-PC (du): Kameras finden und beim Ein- und Ausstecken nachführen, alle Bildwerte der Kameras lesen und setzen (Umfang wie cameractrls), verstellte Werte merken und beim Erscheinen der Kamera neu setzen (zum Beispiel Netzfrequenz der C922 auf 50 Hz). Tiny 2: Wecken, Schlafen, HDR, Bildwinkel (weit, mittel, eng), KI-Verfolgung «Aus»/«Oberkörper»; Schutzregeln (nichts bewegen im Schlaf, Neigen unten begrenzt auf −66°, nie unter −75°, KI-Verfolgung vor jeder Bewegung aus, Totmann 500 ms). Bewegen als Dauerbewegung, Schritt, Mitte. Kamera-Presets (Position und Zoom, wahlweise Bildwerte), Lampen mit Ein/Aus, Helligkeit, Farbtemperatur, Licht-Presets, Ereignisse, Export. Läuft ohne Studio (Stream Deck).
- **Reiter «Kameras»** (Variante 1B, drei Spalten): Kopfzeile mit Kamera-Auswahl (Name und Zustand), «Wecken»/«Schlafen» und Zustand des Dienstes. Links «Bewegen» (Steuerkreuz 3 × 3 mit «Mitte»: Klick = ein Schritt, Halten = fahren bis Loslassen, Pfeiltasten mit Fokus auf dem Kreuz; Zoom «−»/«+»; «Tempo», «Schritt»), «KI-Verfolgung», «Positionen» (Abrufen, Speichern mit «Bildwerte mitspeichern», Überschreiben, Umbenennen, Löschen). Mitte «Bildwerte» mit den Bereichen «Bild», «Belichtung», «Fokus», «Weissabgleich», «Weitere», «OBSBOT», Regler gebündelt höchstens alle 100 ms, «Zurücksetzen» je Wert und Bereich. Rechts je Lampe «Ein», «Helligkeit» 3–100 %, «Farbtemperatur» 2900–7000 K, «Alle ein»/«Alle aus», «Licht-Presets», «Lampen …».
- **Dialoge:** «Kamera einrichten» (geöffnet über Werkzeuge → «Kamera einrichten …» für die im Reiter gewählte Kamera; Name, Grenzen, Richtung umkehren, Tempo, Schritt, gemerkte Werte mit «Vergessen»), «Lampen» (Name, Adresse, «Hinzufügen», «Lampe löschen», «Verbindung prüfen» ohne Schalten), Bereich «Kamera-Dienst» im Dialog «Einstellungen» (Aktiv, Adresse, Port).
- **Reihenfolge der Anfragen:** Der Kern schickt schreibende Anfragen je Lampe, je Kamera, für «Licht» als Ganzes und für «Kamera» als Ganzes nacheinander (jede wartet auf die Antwort der vorigen); so wirkt beim Loslassen eines Reglers immer der letzte Wert. Bewegen (`move`, `stop`) und Lesen gehen ohne Warten (`docs/08-kern-schnittstelle.md`, `camera_call`, «Reihenfolge»).

### Schritte im Aktionssystem

| Schritt | Typ | Feld | Verhalten |
|---|---|---|---|
| «Kamera-Position» | `camera_preset` | `preset` (Kennung des Kamera-Presets) | ruft die Position über den Kern beim Dienst ab (`POST camera-presets/<id>/recall`); weckt die Tiny 2 zuerst (bis 10 s) |
| «Licht-Preset» | `light_preset` | `preset` (Kennung des Licht-Presets) | ruft das Licht-Preset ab (`POST light-presets/<id>/recall`) |

- **Im Editor:** eigener Abschnitt «Kamera und Licht» im Menü «Schritt hinzufügen» (nach «Overlay und Ton»). Die Auswahl zeigt die Presets des Dienstes nach Name, «Keine» vorne; ein gelöschtes Preset erscheint als «<Kennung> (fehlt)» mit Hinweis. Ohne verbundenen Dienst ist das Feld ausgegraut, der Grund steht im Tooltip und unter dem Abschnitt. Der Kurzinhalt in der Mitte zeigt den Namen des Presets. Ohne Nummer bei Streamer.bot (eigene Schritte des Studios).
- **Kein `wake`:** Abrufen einer Position weckt die Tiny 2 immer (Entscheid 6, 2026-11-17).
- **Kein `wait`:** Der Dienst antwortet, sobald das Ziel gesetzt ist, und meldet das Ende der Bewegung nicht; der Lauf wartet also nicht, bis die Kamera steht (offener Punkt 130).
- **Probelauf:** ruft nichts ab, sondern meldet «Probelauf: würde Position «<Name>» abrufen» bzw. «Probelauf: würde Licht-Preset «<Name>» abrufen» (wie die Schritte zu Twitch und OBS, weil sie etwas im Raum ändern). Die Stumm-Regel gilt wie für alle Schritte: Läuft die Version im Einsatz, startet die Version in Arbeit keine Läufe aus Ereignissen.
- **Fehler im Verlauf:** Dienst aus («Kamera-Dienst ist aus.»), keine Antwort (Meldung des Kamera-Clients, Zeitgrenze 15 s je Anfrage), Fehler des Dienstes mit seiner Meldung (zum Beispiel gelöschtes Preset). Antwortet beim Licht-Preset eine Lampe nicht, sind die anderen gesetzt, und der Schritt meldet einen Fehler mit allen Meldungen. Der Lauf geht immer weiter und endet wie bei anderen Schritten als «Fehler» mit der ersten Meldung. Ein Kern ohne Kamera-Dienst (Schalter `DSS_CORE_CAMERA` aus) meldet «nicht verfügbar».
- **Zwei Licht-Presets direkt nacheinander** gehen in dieser Reihenfolge an den Dienst: Der zweite Abruf geht erst los, wenn der erste beantwortet ist; am Ende gilt das zweite Preset. Dasselbe gilt für zwei Positionen nacheinander (die zweite fährt los, wenn die erste ihr Ziel gesetzt hat, nicht erst, wenn die Kamera steht).
- **Später:** Kamera-Fernbedienung per Chat (baut auf diesen Schritten auf), Stream-Deck-Tasten direkt am Dienst (eigener Auftrag).

## Chat-Quelle und Hintergrund (P16)

Gebaut mit P16 (2026-12-01 bis 2026-12-02; Prüfstufe «Baustein», Vorführung und Handtest stehen aus). Entscheide: `docs/01-festlegungen.md`, «Chat und Hintergrund (P16)»; Schnittstelle: `docs/08-kern-schnittstelle.md` (Version 22, «Chat-Quelle», «Anbindung an YouTube», «Hintergrund und Farbwahl»); Format 6: `docs/06-overlay-format.md`; Bericht `docs/archiv/berichte/P16-bericht.md`.

- **Quelle «Chat»** (E-17, Chat-Box; Menü «+» im Dock «Quellen», Bereich «Chat» im Dock «Eigenschaften»): Chat von Twitch und YouTube (Plattform: Twitch, YouTube oder beide), Plattform-Symbol vor dem Namen (eigene Symbole des Nutzers), Name in der Farbe des Zuschauers (aufgehellt, OKLab L mindestens 0,62), Text darunter mit Einzug in Be Vietnam Pro, alle Emotes (Twitch, BTTV, FFZ, 7TV, animiert) und GIFs, feiner Schatten, weiches Einblenden mit Nachrücken und Ausblenden nach einstellbarer Zeit (auch «nie»). Einstellbar: Plattform, Schriftgrösse, Höchstzahl, Ausblenden nach, Textfarbe, Schatten, Symbol. Gelöschte Nachrichten, Timeout, Bann und «Chat leeren» entfernen Nachrichten sofort. Nachrichten sind nur im Speicher; der Kern bricht um (K-04) und schickt den fertigen Stand.
- **YouTube:** Anmeldung bei Google (Bereich «YouTube» im Dialog «Einstellungen»), Live-Chat des aktiven Streams lesen (nur lesen), Kontingent beachten. YouTube-Nachrichten haben keine Fragmente, GIFs und Namensfarbe; Wörter aus BTTV, 7TV und FFZ werden auch dort zu Emotes.
- **Quelle «Hintergrund»** (Bereich «Hintergrund» im Dock «Eigenschaften», Vorlage aus dem Lotse-Tool): Bild des Nutzers mit drei Farbschichten (Verlauf in OKLCH, Masken für Wellen und Glow, Mischmodi), unten über die ganze Breite eine Farbleiste mit Regler; die Farbe am Regler färbt die Wellen, Übergänge weich. Einstellbar: Farbe (Farbwahl über Kanalpunkte oder fester Farbton), Sättigung, Glow, Farbleiste und ihre Höhe, «Jetzt».
- **Farbwahl mit Kanalpunkten:** Sechs Belohnungen «Farbe: Rot, Orange, Grün, Türkis, Blau, Violett» (Kosten und Halbwertszeit im Dialog «Einstellungen», Bereich «Farbwahl mit Kanalpunkten»). Jede Einlösung legt ihre Kosten auf ihre Farbe; das Gewicht verblasst; der Regler geht dahin, wo am meisten Punkte liegen («Spitze mit Nachbarn»). Der Stand überlebt einen Neustart (`farbwahl.json`). Die Belohnungen legt nur ein Knopf des Nutzers an; Einlösungen werden vom Kern erledigt.
- **Vorführung ohne Konten:** `scripts/vorfuehrung.sh [--fenster] --chat|--farbe|--alles [--ohne-netz]`, beenden mit `--aufraeumen`; `dss-cli probelauf-chat` und `probelauf-farbe` mit der Marke `demo` (Aktionssystem übergeht sie).
- **Nicht gebaut:** Punkte 139 bis 143 in `docs/04-offene-punkte.md`.

## Chat-Laufrichtung, Durchlauf und Farbfläche (P17)

Gebaut mit P17 (2026-12-02; Prüfstufe «Baustein», Vorführung und Handtest stehen aus). Entscheide: `docs/01-festlegungen.md`, «Chat-Laufrichtung, Durchlauf und Farbfläche (P17)»; Schnittstelle: `docs/08-kern-schnittstelle.md` (Version 24, «Chat-Quelle», «Hintergrund und Farbwahl», «Farbfläche»); Format 7: `docs/06-overlay-format.md`; Bericht `docs/archiv/berichte/P17-bericht.md`.

- **Chat-Laufrichtung** (Bereich «Chat», Zeile «Neue Nachrichten»): «Unten» (wie bisher) oder «Oben». Bei «Oben» steht die neueste Nachricht oben, ältere rücken nach unten, ausgeblendet wird unten. Der Wechsel gilt sofort auch für die vorhandenen Nachrichten.
- **Durchlauf des Reglers** (Zeile «Farbe» in den Bereichen «Hintergrund» und «Farbfläche»): «Kanalpunkte» (wie bisher), «Automatisch» (der Regler wandert gleichmässig durch den Farbkreis, Zeile «Runde» 1 bis 10 min, Standard 5 min), «Fest» (seit P17b: der Regler steht still auf dem Farbton der Zeile «Farbton», 0 bis 359,5° in Schritten von 0,5°, Standard 195°; alle Quellen in diesem Farbton, Wechsel mit Übergang von 4 s). Kanalpunkte, Automatisch und Fest gelten für den ganzen Kern; seit P17b-3 gibt es keine Einstellung je Quelle mehr (Entscheid des Nutzers 2026-12-03, «Fest (nur dieser Hintergrund)» gestrichen). Bei «Automatisch» und «Fest» zählen Einlösungen weiter, wirken aber erst nach dem Wechsel zu «Kanalpunkte»; die eigenen Belohnungen sind auf Twitch pausiert. «Jetzt» zeigt im Durchlauf «Automatisch» mit dem Farbton, im Modus «Fest» «Fest» mit Farbname und Zielfarbton. «Farbton» ist in beiden Bereichen derselbe Wert des Kerns: bei «Fest» die Farbe, bei «Kanalpunkte» die Farbe, solange niemand gewählt hat, bei «Automatisch» gesperrt. Auch über `dss-cli farbwahl-modus fest --farbton GRAD`.
- **Quelle «Farbfläche»** (Menü «+» im Dock «Quellen», Bereich «Farbfläche»): Form «Rahmen» oder «Fläche», Randbreite 1 bis 500 px, Eckenrundung 0 bis 2000 px, Kästchen «Glow (läuft um den Rahmen)». Die Farbe ist die Farbe des Reglers, in Stufen von 0,5° (ohne Stimme der feste Farbton, Standard 195°). Der Glow besteht aus einem Grundschein und einem Lichtlauf um den Rahmen (eine Runde in 6 s, Schweif 30 % des Umfangs, alle Rahmen im Gleichtakt); er reicht bis 24 px über den Kasten, die Öffnung bleibt frei. Gedacht als Rahmen für Kamera und Game-PiP.
- **Vorführung ohne Konten:** `scripts/vorfuehrung.sh` mit dem Overlay «Vorführung Rahmen» (Rahmen für Kamera 1104 × 624 und Game 664 × 384 mit Glow, Bauchbinde 600 × 80 als Fläche), dem Chat mit «Oben» neben dem Chat mit «Unten» und dem Schalter `--durchlauf [MIN]`.
- **Nicht gebaut:** Punkte 147 bis 154 in `docs/04-offene-punkte.md` (unter anderem Kontextmenü der Leinwand, Lichtlauf einstellbar, Verlauf und Deckkraft der Farbfläche).

## Spätere Module (nur Ideen)

- Live-Modul: Funktionen für die Zeit, in der der Nutzer live ist. Inhalt wird später geklärt.
- Zuschauer-Minispiele, zum Beispiel «Pflanze giessen» und «Katze streicheln» (altes Repo).
- Musikplayer: Audio über die Standard-Audiokarte und ein externes Mischpult. Die Audiokarte ist in der Software wählbar. Audio per NDI ist als Option vorgesehen.
