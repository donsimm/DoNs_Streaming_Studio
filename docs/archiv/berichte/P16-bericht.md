# Bericht P16 – Chat-Overlay (Twitch/YouTube) und Hintergrund mit Farbwahl

Stand: 2026-12-02 (Abschnitt V3). Plan: `docs/archiv/prompts/P16-overlays.md` (Checklisten `P16-quellen-checkliste.md`, `P16-einstellungen-checkliste.md`, `P16-overlay-checkliste.md`). Wunsch des Nutzers vom 2026-12-01: ein Overlay mit dem Chat (alle Emotes, alle GIFs, Twitch oder YouTube, Be Vietnam) und ein Hintergrund-Overlay wie im Lotse-Tool mit Farbleiste über die ganze Breite, deren Farbe die Zuschauer mit Kanalpunkten wählen. Gebaut ohne Rückfragen an den Nutzer. Branch `lotse/p16`, nicht gepusht, nicht auf `main`, nicht installiert.

Dieser Bericht fasst die Abschnitte G1 bis V3 zusammen. Die Berichte der Abschnitte und die Messwerte stehen in den Rückmeldungen an Lotse und in den Commit-Texten; die Zahlen des Bildvergleichs und der Tests nennt dieser Bericht nur, wo `docs/08-kern-schnittstelle.md` oder der Test sie führen. **Die Prüfstufe «Baustein» (Plan Abschnitt 10) ist noch nicht gelaufen.**

## Geändert

Nach Abschnitt (Commits siehe `git log lotse/p16`):

- **G1–G3 Grundlage:** Overlay-Format 6 mit den Arten `chat` und `background` (`docs/06-overlay-format.md`, `--format-pruefen`, `--umwandeln` 5 → 6); Arten durch die Schnittstelle (Version 20), Menü, Seiten im Dock «Eigenschaften», `dss-cli quelle-neu --art`; Dialog «Einstellungen» mit Bildlauf (Höhe höchstens verfügbare Höhe des Bildschirms).
- **A1–A9 Chat:** EventSub-Abos für gelöschte Nachrichten, Bann/Timeout und «Chat leeren»; `ChatFeed` (Filter, Moderation, Namensfarbe, Zeiten) und Zeilenumbruch im Kern (`chatlayout`, Breiten aus der Schriftdatei, Reserve 0,97); Emotes und GIFs im Kern (`ChatCore`, eigener Zwischenspeicher, `chat-bild/`, `symbol/`); `overlay_chat` und SSE `chat` (Version 21); Zeichner Editor (`chatrenderer`) und Seite (`web/chat.js`); Dock «Eigenschaften», Bereich «Chat»; Probelauf (`dss-core --vorfuehrung`, `dss-cli probelauf-chat`, Marke `demo`).
- **A10–A13 YouTube:** `dss_youtube` (Anmeldung, Live-Chat, Kontingent), Kern und Dialog (Version 21: `youtube_status`, `youtube_login_*`, `connections.youtube`), Chat-Quelle mit YouTube (Symbol, Palette, Moderation, Probelauf).
- **B1–B9 Hintergrund:** Farbrechnung ohne Qt Gui (OKLCH, Stopps, Übergang); Bilder des Nutzers (`hintergrund/`, `background_files`, Version 22); Zeichner Editor (`backgroundrenderer`) und Seite (`web/hintergrund.js`, Canvas 2D); `ColorVote` (`farbwahl.json`); Kern mit Helix-Belohnungen, `color_vote`, SSE `hue`, `dss-cli farbwahl`; Dock «Eigenschaften», Bereich «Hintergrund»; Dialog «Einstellungen», Bereich «Farbwahl mit Kanalpunkten»; Probelauf Farbe.
- **V1 Zusammenführen:** Spur B auf `lotse/p16`; Bildvergleich «Chat» erwartet 14 Bilder (seit A13 je Quelle ein Symbol mehr).
- **V2 Vorführung:** `scripts/vorfuehrung.sh [--fenster] --chat|--farbe|--alles [--ohne-netz]` mit eigenen Ordnern unter `build/vorfuehrung/` (`XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_CACHE_HOME`, Laufordner unter `XDG_RUNTIME_DIR`), kopiert Symbole und Hintergrundbilder aus dem Ordner des Nutzers (nur lesen), legt «Vorführung Chat» (1920 × 1080, Chat rechts) und «Vorführung Hintergrund» an, Twitch, YouTube, OBS und Kamera-Dienst aus, gibt die Adressen aus; beenden mit `--aufraeumen`. `--ohne-netz` nutzt `--emote-testserver` mit `scripts/vorfuehrung-stub.py`. Test `vorfuehrung_pruefen` in `ctest`.
- **V3 Doku (dieser Abschnitt):** `docs/01` (Nachtrag K-04, Abschnitt «Chat und Hintergrund (P16)» mit den Entscheiden Lotse), `docs/02` (YouTube: Adressen und Anleitung zur Anmeldung, Ordner `hintergrund/` und `symbole/`), `docs/03` (E-17 teilweise, Abschnitt «Chat-Quelle und Hintergrund»), `docs/04` (Punkte 139 bis 146), `docs/05` (Quellen), `docs/07` (P16), Kopf «Stand» in `docs/08`, dieser Bericht.

## Geprüft

- **V3:** nur Doku, Stufe «Klein» ohne Bau und ohne Tests (Auftrag von Lotse; `build/` blieb unberührt, weil Lotse dort parallel die Vorführung ausführt). Nach dem Commit `git show --stat`. Fenster- und Bildtests (`bildschirmfoto`, `tst_fenster*`, `tst_leinwand*`, `tst_browserquelle`, `tst_bildvergleich`) betrifft V3 nicht.
- **Ältere Abschnitte:** Ergebnisse stehen in den Rückmeldungen der Abschnitte; hier nicht wiederholt, weil nicht neu gemessen. Aus `docs/08`: Bildvergleich «Chat» (Qt WebEngine 6.8.2, 10 Läufe am 2026-12-01): mit Schatten Mittel 1,631, grösste Abweichung ausserhalb der Kanten 9; Grenze «Chat» 2,1 / 12 / 19 %. Grenze «Hintergrund» in `tests/tst_bildvergleich.cpp`: 0,6 / 9 / 1 % (gemessen 0,426 bei festem Farbton, 7 am Regler).
- **Nicht geprüft:** Prüfstufe «Baustein» (voller `ctest` mit aktiver X11-Sitzung, frischer Klon, Start- und Dienstprüfung, 50 Wiederholungen, Lastprobe nach Plan Abschnitt 10); Vorführung mit Fotos und Videos; alles mit echtem Twitch, Google und YouTube (die Tests laufen gegen Attrappen auf `127.0.0.1`); Browserquelle in OBS (Schriften, Emoji, Canvas-Mischmodi).

## Handtest

### Prüft Lotse (Rechte aus `CLAUDE.md`, «Umgebung»; nie während eines Streams)

- **L1 Vorführung** (Plan 11): `scripts/vorfuehrung.sh --chat`, danach `--farbe`, am Studio-PC mit aktiver X11-Sitzung. Vorher die drei Bilder in `~/.config/dons-streaming-studio/hintergrund/` und die Symbole `twitch-farbig.svg`, `youtube-farbig.svg` in `symbole/` prüfen; das Skript kopiert nur beim ersten Einrichten (nach einer Änderung zuerst `--aufraeumen`). Fotos der Seite und des Editors, Videos von 30 s, Foto des Docks «Eigenschaften» und des Dialogs «Einstellungen», Ablage nur im Scratchpad. Warum: Aussehen kann der Agent nur im Bildvergleich prüfen, nicht beurteilen.
- **L2 Browserquelle in OBS:** nach der Installation beide Overlays als Browserquelle in der Szene «test 2» (über obs-websocket), Bild der Quelle holen, Probelauf nur mit `--vorfuehrung` in eigenem Ordner, danach Testquellen löschen, Szene zurück. Warum: Chromium von OBS auf dem Streaming-PC (Schriften, Emoji, Canvas-Mischmodi, Punkt 146).

### Prüft der Nutzer

- **N1 Aussehen** von Chat und Hintergrund (Grösse, Luft, Schatten, Farben, Leiste, Regler) und die Entscheide Lotse 1 bis 14. Warum: sichtbar, entscheidet der Nutzer.
- **N2 YouTube-Anmeldung** (Google-Cloud-Projekt nach `docs/02-umgebung.md`, «YouTube: Anmeldung und Adressen») und ein kurzer, nicht öffentlicher Test-Livestream auf YouTube mit eigener Nachricht. Warum: Konto des Nutzers.
- **N3 Belohnungen anlegen** (Knopf im Dialog «Einstellungen») und eine eigene Einlösung im Stream oder mit einem zweiten Konto. Vorher prüft Lotse, ob der Kanal Kanalpunkte hat (Affiliate). Warum: echte Kanalpunkte.
- **N4 Moderation:** eine eigene Testnachricht im Twitch-Chat löschen (Kanal), sie verschwindet im Overlay. Warum: echte Moderation auf Twitch.

## Nicht erledigt, `[OFFEN]`

- Prüfstufe «Baustein» und Vorführung (siehe «Geprüft»).
- **[OFFEN]** Ausführungsrecht: `scripts/vorfuehrung.sh`, `scripts/vorfuehrung-stub.py` und `tests/vorfuehrung_pruefen.py` stehen im Git mit Modus 100644 (V2). In V3 liess sich `chmod` nicht ausführen (Bash im «don't ask»-Modus verweigert). Lotse setzt `chmod +x` und committet die Änderung, bevor der Nutzer die Skripte direkt aufruft. Der Test `vorfuehrung_pruefen` ruft die Dateien über den Interpreter auf; ob er ohne Ausführungsrecht läuft, ist nicht geprüft.
- Punkte 139 bis 143 (nicht gebaut) und 144 bis 146 (nicht geprüft) in `docs/04-offene-punkte.md`.
- Echte Anmeldung bei Google, Anlegen der Belohnungen auf Twitch, Übernahme auf `main`, Push, Installation (Format 6 wird beim Installieren umgewandelt): Halte, je mit Freigabe in der Sitzung (Plan Abschnitt 12).

## Annahmen, Interna-Entscheide

| Entscheid | Begründung |
|---|---|
| Entscheide Lotse 1 bis 14 (Plan Abschnitt 15, `docs/01`) | Vorgabe von Lotse; der Nutzer sieht sie bei der Präsentation und kann sie ändern |
| Anmeldung bei Google über Loopback mit PKCE statt Gerätecode (A10) | Ob `youtube.readonly` im Gerätecode-Ablauf erlaubt ist, ist widersprüchlich belegt; Vorgabe von Lotse: gleich Loopback bauen |
| Format 6 statt neuer Felder in Version 5 | Ein Programm mit Version 5 meldet bei einer unbekannten Art «ungültig»; mit Version 6 «neueres Format» |
| Nachrichten und Abstimmung als Laufdaten | ändern sich laufend, Datenschutz, K-02 gilt nur für die Datei |
| Kern rechnet Umbruch, Sichtbarkeit, Farben, Übergänge | K-04 (Nachtrag), K-06: beide Zeichner zeigen dasselbe |
| Kern lädt Emote-Listen selbst, Seite lädt Bilder nur über den Kern | Erkennung gehört zum Umbruch; eine Liste erlaubter Server, ohne Netz testbar, GIFs nur im Speicher |
| Verlauf der Wellen vorab in 17 Stopps (OKLab), Seite zeichnet mit Canvas 2D | gleiches Bild in Canvas und `QPainter`, unabhängig von der Chromium-Version in OBS |
| Bilder des Hintergrunds aus `~/.config/dons-streaming-studio/hintergrund/` | gehören dem Nutzer, nicht ins Repo, wie `symbole/` |
| Marke `demo` und `--vorfuehrung` | Vorführung ohne Wirkung nach aussen, auch bei angemeldeten Konten |
| Versionen 20, 21, 22 fest vergeben | feste Reihenfolge beim Zusammenführen; nach V1 enthält 22 alles aus 21 |
| Neuer Schalter `DSS_CORE_YOUTUBE`, keiner für Chat und Hintergrund | YouTube ist eine neue Verbindung mit Zugangsdaten (Regel 8); die Quellen sind ohne Konten harmlos |
| V3: Punkte 139 bis 146 wie Plan Abschnitt 13, dazu 144 bis 146 aus Kommentaren des Codes | `[Wissen]`-Werte und Annahmen sollen nicht verloren gehen (Regel 2, 3) |
| V3: Zahlen nur aus `docs/08`, Tests und Commit-Texten übernommen | nichts neu gemessen (Regel 3) |

## Quellen

Alle Quellen von P16 stehen in `docs/05-quellen.md`, Abschnitt «Chat und Hintergrund (P16)», und in den Kommentaren der Dateien unter `src/youtube/`, `src/twitch/helixrewards.h`, `src/common/backgroundcolors.h`, `src/common/chatfeed.cpp` und `src/render/backgroundrenderer.cpp`. Beim Bau stand kein Netz zur Verfügung; die Aussagen zu Google, YouTube und Twitch stammen aus der Recherche von Lotse `build/vorlage-p16/recherche-apis.md` (nicht im Repo) und sind vor der ersten echten Anmeldung an der Quelle zu prüfen.
