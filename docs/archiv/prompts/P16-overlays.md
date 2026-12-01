# P16 – Chat-Overlay (Twitch/YouTube) und Hintergrund mit Farbwahl über Kanalpunkte (Plan)

Plan von Lotse (geschrieben vom beauftragten Agenten) vom 2026-12-01. Gebaut wird **ohne Rückfragen an den Nutzer**; er sieht das Ergebnis bei der Präsentation. Grundlage:
- Wunsch des Nutzers vom 01.12.2026 (unten wörtlich) und die Vorgaben von Lotse, vom Nutzer mit «los» bestätigt
- Pläne P13 (`P13-twitch.md`, Ereignisfluss, EventSub), P14 (`P14-chatbot.md`, Laufzustand, Probelauf), P14 Emotes (`P14-emotes-plan.md`, Emotes und GIFs im Fenster), P15 (`P15-kamera.md`, Aufbau dieses Plans)
- `docs/01-festlegungen.md` (K-01 bis K-08, «Einsatz»), `docs/06-overlay-format.md` (Format 5), `docs/08-kern-schnittstelle.md` (Version 19, «Ereignisfluss», «Anbindung an Twitch», «Overlay-Server», «Laufzustand»)
- Vorlage des Hintergrunds aus dem Lotse-Tool in `build/vorlage-p16/lotse-hintergrund/` (nicht im Repo)
- Regeln 1 bis 18 (`CLAUDE.md`)

**Voraussetzung:** P13 bis P15 gebaut (Stand `lotse/p16` = `main` mit d26f400). Keine Pakete neu (Abschnitt 14).

**Ausführung:** Abschnitt G seriell auf `lotse/p16`, danach zwei Spuren **parallel in zwei Arbeitsordnern** (Spur A Chat, Spur B Hintergrund), dann Abschnitt V (Zusammenführen, Vorführung, Doku) und die Prüfstufe «Baustein». Jeder Abschnitt ist **ein Commit** und hat **weniger als 200 Züge**; wird er grösser, teilt ihn der Agent und meldet es.

## Wunsch des Nutzers (wörtlich, 01.12.2026)

«Kannst du mir im Studio 2 Sachen bauen: 1. ein Overlay mit dem Chat, alle Emotes, alle GIFs, Twitch oder YouTube Chat, Be Vietnam Font. 2. ein Background-Overlay wie der Background vom Lotse-Tool, nur dass die Farbbar unten über die ganze Länge ist und die Zuschauer können mit Kanalpunkten die Farbe wählen; der Slider geht dahin, wo mehr Kanalpunkte liegen. Ich möchte, dass du diese 2 Dinge komplett baust, ohne mein Zutun, und es mir am Schluss präsentierst.»

## Vorgaben von Lotse (vom Nutzer mit «los» bestätigt)

Kurzfassung; die volle Fassung steht im Auftrag an den Planer und gilt unverändert:
- **Chat-Quelle** «Chat» (E-17): Plattform-Symbol vor dem Namen (eigene Symbole des Nutzers), Name in der Farbe des Zuschauers, Be Vietnam Pro, viel Luft, feiner Schatten. Alle Emotes (Twitch, BTTV, FFZ, 7TV, animiert) und GIFs, vorhandenen Code wiederverwenden. Weiches Ausblenden nach einstellbarer Zeit (auch «nie»). Einstellbar: Plattform Twitch/YouTube/beide, Schriftgrösse, Zeilen bzw. Höhe, Ausblendzeit. Gelöschte Nachrichten und gebannte Nutzer verschwinden.
- **YouTube-Chat:** Anmeldung bei Google wie bei Twitch, Token verschlüsselt (Regel 12), Live-Chat des aktiven Streams lesen, Kontingent beachten, Takt nach `pollingIntervalMillis`, nur lesen. Gebaut und getestet ohne Netz mit Attrappen.
- **Hintergrund-Quelle:** Wellenbild mit eingefärbten Wellen und Glow wie im Lotse-Tool, unten über die ganze Breite eine Farbleiste mit Regler, die Farbe am Regler färbt die Wellen, weiche Übergänge.
- **Kanalpunkte-Abstimmung:** sechs Belohnungen «Farbe: Rot, Orange, Grün, Türkis, Blau, Violett», Kosten einstellbar, Gewicht verblasst (Halbwertszeit einstellbar), Stand überlebt einen Neustart, Anlegen auf Twitch nur per Knopf des Nutzers.
- **Vorführung ohne Konten** mit nachgestellten Nachrichten und Einlösungen, nichts geht nach Twitch oder YouTube.
- **Grafik:** fein, modern, HD, mehr Luft; Einstellungen im Stil des Studios (Yami).

## Wichtigste Befunde

| Befund | Beleg |
|---|---|
| Emotes von BTTV, 7TV **und FFZ** gibt es schon: Listen lesen, Vorrang, Erkennung im Text, Bild-Adressen, Laden mit Zwischenspeicher und erlaubten Servern, GIFs nur im Arbeitsspeicher. **FFZ muss nicht ergänzt werden.** Alles ohne Qt Gui (`dss_common`) | `src/common/emotes.h` (`EmoteIndex`, `chatSegments`, `chatGifs`, `emoteImageUrl`), `src/common/emoteloader.h` (`EmoteLoader`, `EmoteEndpoints`, `kGifMaxBytes`) |
| Geladen wird heute **im Fenster**; Dekodieren und Animieren ebenso | `src/app/emoteimages.{h,cpp}`, `src/app/mainwindowemotes.cpp`, `src/app/chatbotpage.cpp:85–93` (Takt 30 ms) |
| Plattform-Symbole: `twitch-farbig.svg`, `youtube-farbig.svg` über `symbolPath` (zuerst Ordner des Nutzers); YouTube-Datei hat Schutzraum, Faktor `kYouTubeBoxFactor` | `src/app/chatbotpage.cpp:90–93`, `:464–517` |
| `ChatPlatform::YouTube` gibt es schon in der Ansicht des Chat-Bots, YouTube sonst nur als Verbindungsknopf | `src/common/chatbotlive.h:93`, `src/app/headerbar.cpp:201` |
| `twitch.chat_message` trägt `color`, `fragments` (mit `emote_format`, `gif_url`), `badges`, `message_id` | `src/events/eventtypes.h:68–83`, `docs/08`, «Ereignisfluss» |
| `twitch.reward_redeemed` kommt schon (EventSub `channel.channel_points_custom_reward_redemption.add`) mit `redemption_id`, `reward_id`, `reward_title`, `reward_cost`, `status`, `user_*`; kein Auslöser | `src/events/eventtypes.h:146–154`, `:229` |
| EventSub hat heute 10 Abos; **Löschen von Nachrichten, Bann/Timeout und «Chat leeren» fehlen** | `docs/08`, «Anbindung an Twitch» |
| Der Kern hat **kein Qt Gui**; Schriftmasse liest er selbst aus der TTF (`head`, `hhea`), Werte wie Qt | `src/core/CMakeLists.txt:6`, `src/common/sourcegeometry.{h,cpp}:97–233` |
| **K-04, Nachtrag (Nutzer, 2026-11-02):** Den Zeilenumbruch rechnet nur der Kern und schickt fertige Zeilen; die Zeichner brechen nie selbst um | `docs/01-festlegungen.md:135` |
| Format 5, `kind` nur `text`, `image`, `video`; jede neue Pflichtangabe bisher mit neuer Version und `--umwandeln` | `docs/06-overlay-format.md`, «Versionen» |
| Laufzustand je Element (`overlay_live`, SSE `live`) ändert nur sichtbar, Text, Bild; nur im Speicher | `docs/08`, «Laufzustand» |
| `test_event` legt Ereignisse auf den Fluss, nur mit `dss-core --testereignisse` | `docs/08:617` |
| Dock «Eigenschaften»: je Art eine Seite im `QStackedWidget` (`kEmptyPage` … `kTextPage`), Wahl in `mainwindow.cpp:1582–1603`; Menü «+» im Dock «Quellen»: «Bild …», «Video …», «Text» | `src/app/docks.cpp:81–91`, `:222–306`, `src/app/docks.h:96–99` |
| Dialog «Einstellungen» ist ein `QFormLayout` **ohne Bildlauf** mit drei Bereichen (OBS, Twitch, Kamera-Dienst); mit YouTube und Farbwahl wird er höher als der Bildschirm (1080 px, geschätzt ~1050 px Inhalt, nicht gemessen) | `src/app/settingsdialog.cpp:23–190` |
| Vorlage Hintergrund: `bild.jpg` 1920×1080 (JPEG), `maske-wellen.png` 1920×1080 RGBA, `maske-glow.png` 960×540 RGBA; drei Farbschichten mit Verlauf 60° in OKLCH (Farbton −25, 0, +25), Masken `center / cover`, Mischmodi `overlay` (Grund), `hard-light` (Kräftig, erst ab Sättigung über 100 %), `screen` (Glow); Faktoren `--bild-kraeftig .35`, `--bild-schein .36`, Vorgaben `--bild-bunt .5`, `--bild-glow .2`, Grundfarbe `#0d0b0a` | `build/vorlage-p16/lotse-hintergrund/stil-auszug.css:7–24`, `stil-variablen.css:9`, `file` am 2026-12-01 |

## 1. Übersicht

```
                         Ereignisfluss (Regel 14)
Twitch (EventSub) ──► twitch.chat_message, twitch.chat_message_deleted, … ─┐
YouTube (Data API) ─► youtube.chat_message, youtube.message_deleted, …  ───┤
Twitch (EventSub) ──► twitch.reward_redeemed ──────────────────────────────┤
Probelauf (dss-cli) ► dieselben Typen mit Marke «demo» ────────────────────┘
                                   │
         Kern: ChatFeed je Chat-Quelle (Filter, Emotes, Umbruch, Ausblenden)
               ColorVote (sechs Farben, Halbwertszeit, Zielfarbton, Übergang)
                                   │
         ┌─────────────────────────┴──────────────────────────┐
  Fenster: overlay_chat, color_vote (Socket)      Seite: SSE «chat», «hue»
  Zeichner Editor (dss_render)                    Zeichner Seite (web/chat.js,
                                                  web/hintergrund.js)
```

- **Der Kern rechnet alles, was beide Zeichner gleich zeigen müssen** (K-02, K-04, K-06): welche Nachrichten sichtbar sind, Erkennung der Emotes, Zeilenumbruch, Namensfarbe, Zeitpunkte von Einblenden und Ausblenden, Zielfarbton und Übergang. Die Zeichner zeichnen nur.
- **Neu im Format** sind nur die Einstellungen der Quellen (Abschnitt 2). Nachrichten und Abstimmung sind **Laufdaten** und stehen nie in der Overlay-Datei.

## 2. Format der Overlay-Datei: Version 6

Neue Arten `chat` und `background`. Neue Version **6**, weil ein Programm mit Version 5 eine Datei mit einer neuen Art als ungültig verwerfen würde; mit Version 6 meldet es «neueres Format» (Exit-Code 5 bei `--format-pruefen`). Für `text`, `image`, `video` ändert sich nichts; Version 5 wird gelesen wie bisher, geschrieben wird immer 6. `--umwandeln` hebt nur die Nummer.

### Art `chat`

| Feld | Typ | Bereich | Standard beim Hinzufügen | Bedeutung |
|---|---|---|---|---|
| `platforms` | Text | `twitch`, `youtube`, `both` | `both` | welche Chats |
| `font_file` | Verweis `media/…` | Schrift | Be Vietnam Pro Regular | Text der Nachricht |
| `name_font_file` | Verweis `media/…` | Schrift | Be Vietnam Pro SemiBold | Name |
| `font_size` | ganze Zahl | 8 bis 200 | 26 | Schriftgrösse in Pixeln |
| `max_messages` | ganze Zahl | 0 bis 50 | 0 | höchstens so viele Nachrichten, 0 = so viele wie in den Kasten passen |
| `fade_after_s` | ganze Zahl | 0 bis 3600 | 60 | nach so vielen Sekunden weich ausblenden, 0 = nie |
| `text_color` | `#RRGGBBAA` | | `#F4F4F5FF` | Farbe des Textes |
| `shadow` | true/false | | `true` | feiner Schatten |
| `platform_icon` | true/false | | `true` | Symbol der Plattform vor dem Namen |

- Hinzufügen: Lage rechts unten im Overlay, Grösse 520 × 640 px (bei kleineren Overlays die halbe Breite und die ganze Höhe); Schriften kommen in `media/` wie beim Overlay «Chat-Bot» (`docs/06`, «Aktionen», letzter Punkt).
- **Höhe = Kasten der Quelle** («Anzahl Zeilen bzw. Höhe»): Der Kasten bestimmt, wie viel Platz es gibt; `max_messages` begrenzt zusätzlich.

### Art `background`

| Feld | Typ | Bereich | Standard | Bedeutung |
|---|---|---|---|---|
| `hue_mode` | Text | `vote`, `fixed` | `vote` | Farbe aus der Kanalpunkte-Abstimmung oder fest |
| `hue` | ganze Zahl | 0 bis 359 | 195 (Türkis) | fester Farbton; bei `vote` der Farbton, solange es keine Stimme gibt |
| `saturation` | ganze Zahl | 0 bis 200 | 50 | `--bild-bunt` in Prozent (0 = Originalbild) |
| `glow` | ganze Zahl | 0 bis 100 | 20 | `--bild-glow` in Prozent |
| `bar` | true/false | | `true` | Farbleiste mit Regler zeigen |
| `bar_height` | ganze Zahl | 4 bis 100 | 12 | Höhe der Leiste in Pixeln |

- Hinzufügen: ganzes Overlay (Lage 0, 0, Grösse des Overlays), ganz hinten in der Liste (erstes Element).
- Die **Bilder** stehen nicht im Format (Abschnitt 5.1).
- Standard von `saturation` und `glow` aus `stil-variablen.css` (`--bild-bunt .5`, `--bild-glow .2`). `[OFFEN]` Welche Werte der Nutzer im Lotse-Tool eingestellt hat, prüft Lotse vor der Präsentation (Konfiguration des Lotse-Tools) und stellt die Quelle der Vorführung darauf.

## 3. Laufdaten: Schnittstelle Fenster–Kern und Seite

### 3.1 Nummern der Schnittstelle (fest vergeben)

| Version | Abschnitt | Inhalt |
|---|---|---|
| 20 | G2 | Overlays mit den Arten `chat` und `background` (ein Fenster der Version 19 würde sie verwerfen), Hinzufügen der Arten |
| 21 | Spur A (A5, A12) | `overlay_chat`, `youtube_status`, `youtube_login_*`, Felder `youtube_*` in `settings`/`update_settings` |
| 22 | Spur B (B6, B8) | `color_vote`, `color_vote_reset`, `color_rewards_create`, `background_files`, Felder `color_vote_*` in `settings`/`update_settings` |

Die Reihenfolge beim Zusammenführen ist fest (A vor B), darum sind die Nummern schon jetzt fest: Spur B baut auf G (Version 20) und setzt gleich 22; nach dem Zusammenführen enthält 22 auch alles aus 21. Kein Umnummerieren wie in P14.

### 3.2 `overlay_chat` (Kern → Fenster, Version 21)

Nach `hello` und bei jeder Änderung an alle; je Chat-Quelle der fertige Stand. Felder (Namen vorläufig, Doku in A5):
- `overlay_id`, `source`, `messages`: Liste, älteste zuerst, je `id` (Kennung, `twitch:<message_id>` bzw. `youtube:<id>`), `platform`, `name`, `name_color` (`#RRGGBB`, schon aufgehellt, 4.3), `lines` (Zeilen; je Zeile Liste von Stücken `{"text": …}` oder `{"emote": key, "width": px, "height": px, "animated": bool}` oder `{"gif": key, "width": px, "height": px}`), `height` (Pixel der ganzen Nachricht), `age_ms` (Alter beim Senden), `fade_at_ms` (Alter, ab dem ausgeblendet wird, oder `null`).
- `images`: Schlüssel → echte Adresse (für das Fenster, das selbst lädt, 4.5).
- Die Seite bekommt dasselbe als SSE `event: chat` mit `data` je Quelle (`{"sources": {"<quelle>": {…}}}`); Bilder als `…/chat-bild/<key>` (4.5).

### 3.3 `color_vote` (Kern → Fenster, Version 22)

Nach `hello` und bei jeder Änderung an alle:
`hue` (Zielfarbton 0 bis 359 oder `null` ohne Stimme), `from_hue`, `transition_ms` (Dauer), `elapsed_ms` (seit Beginn des Übergangs, beim Senden), `points` (je Farbe die verblasste Summe, ganze Zahlen), `rewards` (`missing`, `created`, `foreign`, `error` mit Meldung), `half_life_min`, `cost`. SSE: `event: hue` mit `hue`, `from_hue`, `transition_ms`, `elapsed_ms`. Fenster → Kern: `color_vote_reset` (Stand leeren, mit Rückfrage im Fenster), `color_rewards_create` (Belohnungen anlegen, nur per Knopf des Nutzers, 5.4).

### 3.4 `background_files` (Kern → Fenster, Version 22)

Nach `hello` und bei Änderung: je Datei (`image`, `waves`, `glow`) `present`, `sha256`, `width`, `height`, Meldung bei ungültiger Datei. Das Fenster zeigt den Hinweis «Bilder fehlen» im Dock «Eigenschaften» (Checkliste Quellen).

### 3.5 Neue Typen auf dem Ereignisfluss

| Typ | Herkunft | Felder | Abschnitt |
|---|---|---|---|
| `twitch.chat_message_deleted` | twitch | `message_id`, `user_id` | A1 |
| `twitch.chat_user_cleared` | twitch | `user_id` (Bann oder Timeout: alle Nachrichten des Nutzers weg) | A1 |
| `twitch.chat_cleared` | twitch | – | A1 |
| `youtube.chat_message` | youtube | `message_id`, `user_id` (Kanal-ID), `user_name`, `text`, `is_owner`, `is_moderator`, `is_member`, `is_verified`, `super_chat` (Betrag als Text oder `null`) | A11 |
| `youtube.message_deleted` | youtube | `message_id` | A11 |
| `youtube.user_banned` | youtube | `user_id`, `ban_type`, `duration_s` | A11 |

Kein Auslöser im Aktionssystem für diese Typen in P16 (wie `twitch.reward_redeemed`).

## 4. Spur A: Chat-Quelle

### 4.1 Aussehen (Vorschlag, Entscheide Lotse 1 bis 6)

```
 ┌────────────────────────────────────────┐
 │  [TW]  Zuschauer42                     │  Kopf: Symbol (Zeilenhöhe), Name SemiBold, Farbe des Zuschauers
 │        Hallo zusammen [Kappa] wie geht │  Text Regular, text_color, Emotes so hoch wie die Zeile
 │        es euch heute?                  │  Umbruch vom Kern, Einzug unter den Namen
 │        ┌──────────┐                    │
 │        │   GIF    │                    │  GIF in eigener Zeile, höchstens 4 Zeilen hoch
 │        └──────────┘                    │
 │                                        │  Abstand zwischen Nachrichten 0,75 × Schriftgrösse
 │  [YT]  Andere Person                   │
 │        neueste Nachricht unten         │
 └────────────────────────────────────────┘
```

- Neueste unten, ältere wandern nach oben. Was nicht ganz in den Kasten passt, zeigt keiner der Zeichner (der Kern rechnet, was passt).
- Zeilenhöhe 1,45 × Schriftgrösse; Emotes so hoch wie die Zeilenhöhe, Breite nach Seitenverhältnis; Zero-Width-Emotes über dem vorigen Emote (wie `chatSegments`).
- **Schatten:** Versatz 0/1 px, Unschärfe 3 px, Schwarz mit 55 % Deckkraft, für Text, Namen und Emotes; im Editor über eine eigene, getrennte Gauss-Unschärfe der Alpha-Maske, in der Seite `filter: drop-shadow` bzw. `shadowBlur` im Canvas (A6/A7 messen die Abweichung).
- **Einblenden** neuer Nachrichten 250 ms (Deckkraft 0 → 1), gleichzeitig rücken die älteren in 250 ms nach oben (ease-out, Formel in `dss_common`, gleiche in `web/chat.js`, K-06). **Ausblenden** nach `fade_after_s` über 1 s (Deckkraft 1 → 0), danach entfernt der Kern die Nachricht.
- Symbol: `twitch-farbig.svg` bzw. `youtube-farbig.svg` aus dem Ordner des Nutzers über den Kern (4.5), Höhe der Kopfzeile, YouTube mit `kYouTubeBoxFactor`; fehlt die Datei, steht kein Symbol und der Name rückt nach links (beide Zeichner gleich). **Kein Agent legt Markenlogos ab**; Tests nutzen eigene einfache Testsymbole (Quadrat, Kreis) unter `tests/daten/chat/`.

### 4.2 Nachrichten im Kern (`ChatFeed`, `dss_common`, ohne Qt Gui)

- Je Chat-Quelle aller Overlays eine Liste, höchstens 50 Nachrichten; Filter nach `platforms`.
- Aus `twitch.chat_message` und `twitch.first_message` (ohne `is_bot_account`? → Entscheid Lotse 7: Nachrichten des Bots **werden gezeigt**, wie im Twitch-Chat), aus `youtube.chat_message`; `twitch.chat_sent` nicht (das Echo kommt als `chat_message`).
- **Moderation:** `twitch.chat_message_deleted` entfernt die Nachricht, `twitch.chat_user_cleared` alle Nachrichten des Nutzers, `twitch.chat_cleared` alle Twitch-Nachrichten; YouTube entsprechend. Entfernen ohne Ausblenden (sofort, Entscheid Lotse 8: Gelöschtes soll nicht noch eine Sekunde sichtbar sein).
- Neustart des Kerns: Liste leer (Nachrichten sind Laufdaten, nicht gespeichert; Datenschutz wie `twitch-sitzung.json`).
- Probelauf-Nachrichten (Marke `demo`) zeigt der Feed wie echte; das Aktionssystem übergeht sie (4.6).

### 4.3 Namensfarbe

- Twitch: `color` aus dem Ereignis; leer → Farbe aus einer festen Liste von 15 Farben nach Twitch-Benutzer-ID (Liste der Standardfarben von Twitch, Quelle in A2 nach Regel 4 lesen, sonst eigene Liste mit Vermerk).
- YouTube: keine Farbe von YouTube → dieselbe Liste nach Kanal-ID.
- **Lesbarkeit:** Ist die Helligkeit (OKLab L) unter 0,62, hebt der Kern sie auf 0,62 an (Farbton bleibt). Rechnung in `dss_common`, getestet; beide Zeichner bekommen die fertige Farbe.

### 4.4 Zeilenumbruch im Kern (K-04)

- Breiten der Zeichen aus der TTF selbst lesen (`cmap` Format 4 und 12, `hmtx`), wie `sourcegeometry.cpp` die Masse liest; ohne Kerning. **Reserve:** Umbruch bei 97 % der verfügbaren Breite, damit Kerning und Rundung der Zeichner nie über den Rand gehen (A4 misst die grösste Abweichung zwischen Kern, Qt und Chromium an einem Satz Testtexten und setzt die Reserve danach).
- Zeichen, die die Schrift nicht hat (Emoji, CJK): Breite 1,2 em als Schätzung, im Bericht vermerkt; gezeichnet wird mit der Ersatzschrift des Systems. `[OFFEN]` Farbige Emoji hängen von den Schriften des Systems ab (Studio-PC: Editor, Streaming-PC: OBS); der Bildvergleich nimmt Emoji darum aus.
- Umbruch an Leerzeichen; ein Wort, das allein breiter ist als die Zeile, wird an der Zeichengrenze geteilt. Emotes sind unteilbar.
- Ändert sich Grösse, Schrift oder Kasten der Quelle, rechnet der Kern alle Nachrichten neu.

### 4.5 Emotes, GIFs, Symbole: wer lädt

- **Erkennen im Kern:** `EmoteLoader` und `EmoteIndex` laufen zusätzlich im Kern (globale Listen; Kanal-Listen mit der Twitch-ID des angemeldeten Kanals). Eigener Zwischenspeicher `~/.cache/dons-streaming-studio[-entwicklung]/emotes-kern/` (das Fenster nutzt seinen eigenen; zwei Prozesse dürfen keinen `QNetworkDiskCache` teilen).
- **Seite:** lädt Bilder nur vom Kern: `…/chat-bild/<key>` (`key` = SHA-256 der echten Adresse, hex). Der Kern liefert Emote-Bilder aus seinem Zwischenspeicher, GIFs **nur aus dem Arbeitsspeicher** und nur, solange eine Nachricht sie zeigt (Giphy: nicht speichern; die Adresse geht unverändert hinaus, P14 Emotes em-9). Symbole als `…/symbol/twitch-farbig.svg` bzw. `youtube-farbig.svg` aus dem Ordner des Nutzers, nur diese zwei Namen. Unbekannter Schlüssel: 404.
- **Editor:** lädt mit seinem vorhandenen `EmoteLoader` über die echte Adresse aus `images` (gleiche Bytes vom selben Server); Symbole wie heute über `symbolPath`.
- Für Tests und Vorführung ersetzt `dss-core --emote-testserver http://127.0.0.1:PORT` alle Emote- und GIF-Server (wie `--twitch-testserver`; jede andere Adresse: Exit-Code 1).
- Animiert (GIF, animiertes WebP): Seite über das Bild-Element des Browsers; Editor dekodiert wie `emoteimages.cpp` mit eigener Uhr, Takt 30 ms. Der Bildvergleich nimmt ein festes Einzelbild (K-05: erstes Bild).

### 4.6 Probelauf ohne Konten

- `dss-core --vorfuehrung`: erlaubt die Anfrage `demo_event` (wie `test_event`, aber auch ausserhalb der Tests) und setzt die Marke `demo` an jedes so erzeugte Ereignis. **Das Aktionssystem übergeht Ereignisse mit `demo`** (kein Auslöser, kein «Chat senden»), auch wenn ein Konto angemeldet wäre.
- `dss-cli probelauf-chat [--plattform twitch|youtube|beide] [--anzahl N] [--abstand MS]`: nachgestellte Nachrichten mit Twitch-Emotes (Fragmente), Wörtern aus den geladenen globalen Listen von BTTV, 7TV und FFZ (der Kern nennt sie, animierte zuerst), einem GIF, langen Texten zum Umbruch, Löschen einer Nachricht und Timeout eines Nutzers. Ohne Netz nimmt er die Testbilder des Emote-Testservers.
- Den ganzen Ablauf mit eigenen Ordnern übernimmt `scripts/vorfuehrung.sh` (Abschnitt V2).

## 5. Spur B: Hintergrund mit Farbwahl

### 5.1 Bilder des Nutzers

- **Ort:** `~/.config/dons-streaming-studio/hintergrund/` mit `bild.jpg`, `maske-wellen.png`, `maske-glow.png` (Namen wie in der Vorlage). Beide Versionen lesen nur (wie `symbole/`, `docs/01`, «Einsatz»). Lotse legt die Dateien vor der Vorführung aus der Vorlage dorthin; sie kommen **nie ins Repo**.
- Der Kern prüft beim Start und alle 10 s (Änderungszeit): JPEG bzw. PNG nach den ersten Bytes, höchstens 20 MiB, Masken mit Alpha. Er liefert sie der Seite unter `…/hintergrund/<sha256>.<jpg|png>` (nur wenn das Overlay eine Hintergrund-Quelle hat, `Cache-Control` wie `media/`) und meldet den Stand in `background_files`.
- Fehlt eine Datei: beide Zeichner zeichnen die Grundfarbe `#0d0b0a` und die Leiste; das Dock zeigt den Hinweis.
- Tests: eigene kleine Testbilder (zum Beispiel 64 × 36 mit einfachen Bändern), erzeugt von `tests/daten/hintergrund/erzeugen.sh`, eingefroren im Repo.

### 5.2 Zeichnen (beide Zeichner dieselbe Rechnung)

1. Grund: Fläche `#0d0b0a`, darüber `bild.jpg` mit `cover` in den Kasten.
2. Drei Schichten mit Verlauf 60°, je durch die Maske beschnitten (`cover`), Mischung mit dem Grund:
   - Grund: Helligkeiten 0,74 / 0,82 / 0,88, Chroma 0,17 / 0,16 / 0,13 × max(1, s), Mischmodus `overlay`, Deckkraft min(s, 1)
   - Kräftig: 0,62 / 0,68 / 0,74, Chroma × 1,3, `hard-light`, Deckkraft 0,35 × clamp(s − 1, 0, 1)
   - Glow (Maske `maske-glow.png`): 0,55 / 0,6 / 0,65, Chroma × 1,2, `screen`, Deckkraft 0,36 × g × min(s, 1)
   - Farbtöne der drei Stopps: h − 25, h, h + 25 bei 0 %, 55 %, 100 %; s = `saturation`/100, g = `glow`/100
3. **Farben:** OKLCH → sRGB in `dss_common` (`backgroundcolors.{h,cpp}`), mit Beschneiden auf den sRGB-Raum (Chroma senken, bis die Farbe passt). Der Verlauf wird **vorab in 17 Stopps in OKLab gerechnet** und als sRGB-Stopps an beide Zeichner gegeben; so zeichnet die Seite über Canvas 2D und der Editor über `QLinearGradient` dasselbe, unabhängig davon, wie ein Browser `oklch()` mischt. Die Seite rechnet dieselben Formeln in `web/hintergrund.js`; ein Test vergleicht die Stopps aus C++ und JavaScript (Qt WebEngine) auf ±1 je Kanal.
4. **Seite:** ein `<canvas>` in Grösse des Kastens; Schichten in einem Zwischen-Canvas mit `destination-in` maskieren, dann mit `globalCompositeOperation` `overlay`, `hard-light`, `screen` über den Grund. **Editor:** `QImage` (ARGB32 vormultipliziert), `QPainter::CompositionMode_DestinationIn`, `_Overlay`, `_HardLight`, `_Screen`. Neu gezeichnet wird nur bei Änderung und während eines Übergangs (30 Bilder/s), sonst steht das Bild.
5. **Farbleiste:** ganz unten über die **ganze Breite** des Kastens, Höhe `bar_height`, Verlauf über den ganzen Farbkreis (Farbton 0 → 360, L 0,75, C 0,15, beschnitten; vorab 37 Stopps). **Regler:** Kreis mit Durchmesser 2,5 × `bar_height`, mittig auf der Leiste, Füllung = aktuelle Farbe (L 0,75), weisser Ring 0,25 × `bar_height`, weicher Schatten (Schwarz 40 %, Unschärfe 0,5 × `bar_height`). Der Kreis darf über die Leiste nach oben ragen; unten wird er am Kasten abgeschnitten (Entscheid Lotse 12).
6. **Übergang:** Der Regler fährt vom alten zum neuen Farbton auf dem **kürzeren Weg auf dem Farbkreis**; wird dabei 0/360 überschritten, verlässt er die Leiste an einem Rand und erscheint am anderen (beide Zeichner zeichnen ihn dann an beiden Rändern, beschnitten). Dauer 4 s, Verlauf «ease-in-out» (kubisch), Formel in `dss_common` und `web/hintergrund.js` (K-06). Die Wellen nehmen in jedem Bild den Farbton am Regler.

### 5.3 Abstimmung (`ColorVote`, `dss_common`, ohne Qt Gui)

- **Farben und Farbtöne (OKLCH):** Rot 25°, Orange 60°, Grün 145°, Türkis 195°, Blau 255°, Violett 305°.
- **Gewicht:** Jede Einlösung legt ihre Kosten (`reward_cost`) auf ihre Farbe; das Gewicht verblasst mit 2^(−Alter / Halbwertszeit). Halbwertszeit einstellbar 1 bis 1440 min, Standard 30 min.
- **Zielfarbton: «Spitze mit Nachbarn»** (Entscheid Lotse 9): Die Farbe mit dem grössten Gewicht ist die Spitze. Ziel ist der gewichtete Mittelwert auf dem Farbkreis aus der Spitze und ihren zwei Nachbarn in der Liste (Violett und Rot sind Nachbarn). Begründung: Ein Mittelwert über alle sechs ergäbe bei «Rot gegen Türkis» ein Gelbgrün, das niemand gewählt hat; die reine Spitze springt von Farbe zu Farbe. So wandert der Regler zur Farbe mit den meisten Punkten und neigt sich zu benachbarten Stimmen. Gegenargument: Zwei gleich starke, weit entfernte Farben wechseln hart; der Übergang (5.2, 6) macht das weich.
- **Gleichstand** der Spitze: die Farbe, die zuletzt Punkte bekam. **Ohne Gewicht** (alles unter 1 Punkt): `hue` der Quelle bzw. letzter Zielfarbton bleibt.
- **Neu gerechnet** bei jeder Einlösung und jede Minute (Verblassen); ein neuer Übergang beginnt nur, wenn sich das Ziel um mindestens 2° ändert.
- **Gespeichert** in `<Datenordner>/farbwahl.json` (atomar, `QSaveFile`, verzögert 1 s, streng gelesen wie `liste.json`): `format_version` 1, je Farbe `weight` und `at` (UTC), `reward_ids` (Farbe → Twitch-Kennung, Herkunft `studio` oder `foreign`), `counted` (die letzten 500 `redemption_id`, gegen doppeltes Zählen), `hue` (letztes Ziel). Ohne Zuschauernamen. Ungültige Datei: melden, nicht überschreiben, mit leerem Stand weiter (wie `liste.json`). Prüfen beim Installieren über `--format-pruefen`.
- **`kern.ini [farbwahl]`:** `kosten=250`, `halbwertszeit_min=30` (Standard, Entscheid Lotse 10).

### 5.4 Belohnungen auf Twitch

- **Anlegen nur per Knopf** «Belohnungen auf Twitch anlegen …» im Dialog «Einstellungen» (mit Rückfrage). Der Kern holt zuerst die Belohnungen des Kanals (`GET /helix/channel_points/custom_rewards`); gibt es eine mit gleichem Titel, nimmt er deren Kennung (`foreign`, nicht anlegen); sonst `POST …/custom_rewards` je Farbe: Titel «Farbe: Rot» usw., Kosten aus `kern.ini`, `background_color` = Farbe der Leiste an dieser Stelle (`#RRGGBB`), Text «Färbt den Hintergrund. Der Regler wandert dorthin, wo am meisten Kanalpunkte liegen.», ohne Eingabe des Zuschauers.
- **Einlösung als erledigt** (Entscheid Lotse 11): Die Belohnungen bleiben in der Warteschlange von Twitch (`should_redemptions_skip_request_queue` = false). Der Kern zählt die Einlösung und setzt sie danach mit `PATCH …/redemptions` auf `FULFILLED`. Beim Start (Kanal angemeldet) holt er offene Einlösungen der sechs Belohnungen (`status=UNFULFILLED`) nach, zählt sie mit ihrem Zeitpunkt (`redeemed_at`) und setzt sie auf erledigt. So gehen Stimmen nicht verloren, wenn der Kern gerade nicht lief. `counted` verhindert doppeltes Zählen. Bei `foreign` kann der Kern den Status nicht ändern (Twitch erlaubt das nur der App, die die Belohnung angelegt hat): zählen ja, erledigen nein, Hinweis im Dialog. Gegenargument: Ein Helix-Aufruf je Einlösung; dafür keine verlorenen Stimmen und eine leere Warteschlange.
- **Kosten ändern:** Sind die Belohnungen vom Studio angelegt, setzt «OK» im Dialog die neuen Kosten auch auf Twitch (`PATCH …/custom_rewards`). Ein Hinweis neben dem Feld sagt das.
- Rechte: Der Kanal hat alle Rechte (`channel:manage:redemptions` eingeschlossen, P13). `[OFFEN]` Kanalpunkte gibt es nur für Affiliates und Partner; prüft Lotse vor dem Handtest.
- **Tests nie gegen Twitch:** nur gegen `--twitch-testserver` (`tests/twitchtestserver.h` erweitert).
- Quellen (Regel 4, vor B6 lesen): https://dev.twitch.tv/docs/api/reference/#create-custom-rewards, https://dev.twitch.tv/docs/api/reference/#get-custom-reward, https://dev.twitch.tv/docs/api/reference/#update-custom-reward, https://dev.twitch.tv/docs/api/reference/#get-custom-reward-redemption, https://dev.twitch.tv/docs/api/reference/#update-redemption-status. Nicht gelesen beim Planen.

### 5.5 Probelauf

`dss-cli probelauf-farbe FARBE [PUNKTE] [--anzahl N] [--abstand MS]`: nachgestellte `twitch.reward_redeemed` mit den Kennungen aus `farbwahl.json` (ohne Belohnungen: feste Test-Kennungen, die der Kern im Modus `--vorfuehrung` als die sechs Farben annimmt). Nur mit `--vorfuehrung`; nichts geht nach Twitch (kein `PATCH` für Ereignisse mit `demo`).

## 6. YouTube-Anbindung (Spur A, nach der Chat-Quelle)

- **Bibliothek `src/youtube/`** (`dss_youtube`, Qt Core und Network, ohne Qt Gui, ohne `protocol.h`), angebunden an einer Stelle (`CoreService::setYouTubeService`). Schalter `DSS_CORE_YOUTUBE` (Standard ON; Regel 8: neue Verbindung nach aussen mit Zugangsdaten).
- **Anmeldung:** Google «OAuth 2.0 for TV and Limited-Input Device Applications» (Gerätecode wie Twitch: Code und Adresse im Dialog, Abfrage im Abstand `interval`), Recht `https://www.googleapis.com/auth/youtube.readonly`. Token (Access, Refresh, Ablauf, Kanal-ID, Kanalname) verschlüsselt in `youtube-token.cred`, Client Secret in `youtube-client-secret.cred` (`systemd-creds --user`, Namen `dss-youtube-token`, `dss-youtube-client-secret`), neben `kern.ini`. Erneuern 10 min vor Ablauf und nach 401. Abmelden löscht die Datei.
  - **Erst prüfen (A10, Regel 4):** Ob `youtube.readonly` im Gerätecode-Ablauf erlaubt ist (https://developers.google.com/identity/protocols/oauth2/limited-input-device#allowedscopes). Wenn nicht: Ablauf «Loopback» für Desktop-Apps (https://developers.google.com/identity/protocols/oauth2/native-app): Der Kern lauscht kurz auf `127.0.0.1:<zufälliger Port>`, das Fenster öffnet den Browser; Bedienung sonst gleich. Entscheid im Bericht A10.
- **Live-Chat:** `liveBroadcasts.list` (`mine=true`, `broadcastStatus=active`, `part=snippet`) beim Start, bei `twitch.stream_online` und alle 2 min, solange kein aktiver Stream gefunden ist → `liveChatId`. Dann `liveChatMessages.list` (`part=snippet,authorDetails`, `pageToken`), nächste Abfrage frühestens nach `pollingIntervalMillis`. Die erste Antwort nach dem Verbinden liefert ältere Nachrichten: Der Kern zeigt davon nur die der letzten 60 s (Entscheid Lotse 13). Arten: `textMessageEvent` und `superChatEvent` → `youtube.chat_message`; `messageDeletedEvent` → `youtube.message_deleted`; `userBannedEvent` → `youtube.user_banned`; Ende des Chats (`liveChatEnded`, `offlineAt`) → zurück zur Suche.
  - **Erst prüfen (A11):** ob `liveChatMessages.streamList` (Server-Streaming) per HTTP nutzbar ist und weniger Kontingent braucht; wenn ja, wird es statt der Abfrage gebaut, Entscheid im Bericht. Quellen: https://developers.google.com/youtube/v3/live/docs/liveChatMessages/list, https://developers.google.com/youtube/v3/live/docs/liveChatMessages/streamList, https://developers.google.com/youtube/v3/live/docs/liveBroadcasts/list.
- **Kontingent:** Kosten je Aufruf aus https://developers.google.com/youtube/v3/determine_quota_cost (beim Planen nicht gelesen, Werte im Code mit Quelle). Der Kern zählt den Verbrauch je Tag nach Pazifikzeit (Tageswechsel von Google), Tagesgrenze in `kern.ini [youtube] kontingent=10000`. Abstand der Abfragen = max(`pollingIntervalMillis`, Abstand, mit dem das Restkontingent für 8 h Stream reicht). Bei 95 % hält er an und meldet es in `youtube_status`; `quotaExceeded` ebenso. Nur `GET`, nichts wird gesendet.
- **Emojis von YouTube:** Unicode-Emoji bleiben Text. Eigene Emojis der Mitglieder liefert die Data API nur als `:name:` im Text `[OFFEN]` (A11 prüft die Felder; Bilder nur, wenn die API eine Adresse liefert, sonst Text).
- **Fenster–Kern (Version 21):** `youtube_status` (wie `twitch_status`: Konto, Anmeldung unterwegs mit Code, Adresse, Ablauf; Zustand des Live-Chats, Kontingent), `youtube_login_start`, `youtube_login_cancel`, `youtube_logout`; `settings`/`update_settings` mit `youtube_enabled`, `youtube_client_id`, `youtube_client_secret_set`/`youtube_client_secret`, `youtube_quota`. `connections.youtube` zeigt den echten Zustand (Knopf «YouTube» im Kopfbereich bekommt seine Zustände).
- **`kern.ini [youtube]`:** `aktiv=nein`, `client_id=`, `kontingent=10000`.
- Tests ohne Netz: `dss-core --youtube-testserver http://127.0.0.1:PORT` ersetzt alle Adressen von Google; `tests/youtubetestserver.h` (Gerätecode, Token, Broadcasts, Chat mit `pollingIntervalMillis`, Fehler `quotaExceeded`, `liveChatEnded`, 401).
- **Die echte Anmeldung** (Google-Cloud-Projekt mit YouTube Data API v3, OAuth-Client «Fernseher und Geräte mit begrenzter Eingabe» bzw. «Desktop», Client-ID und Secret) macht der Nutzer nach der Präsentation mit Lotse; Anleitung kommt in `docs/02-umgebung.md` (A13).

## 7. Oberflächen (Checklisten)

Nach `ui-consistency:finding-patterns`, je Oberfläche eine Checkliste:
- `P16-quellen-checkliste.md`: Menü «+» im Dock «Quellen», Bereiche «Chat» und «Hintergrund» im Dock «Eigenschaften»
- `P16-einstellungen-checkliste.md`: Dialog «Einstellungen» mit Bildlauf, Bereiche «YouTube» und «Farbwahl mit Kanalpunkten»
- `P16-overlay-checkliste.md`: Aussehen der Quellen «Chat» und «Hintergrund» in beiden Zeichnern

Wer eine Oberfläche baut, liest vorher ihre Checkliste und führt `ui-consistency:implementing`; A8, A12, B7, B8 enden mit `ui-consistency:verifying` durch einen getrennten Agenten (Auftrag von Lotse, nicht vom Bau-Agenten selbst gestartet).

## 8. Zwei Spuren: Dateien, Konflikte, Reihenfolge

### 8.1 Ablauf

```
lotse/p16:  G1 ─ G2 ─ G3 ─┬───────────────────────────────── (A zusammenführen) ─ (B rebasen) ─ V1 ─ V2 ─ V3 ─ Prüfstufe
                          ├─ lotse/p16-a (Ordner …-p16-a): A1 … A13
                          └─ lotse/p16-b (Ordner …-p16-b): B1 … B9
```

- G baut ein Agent im Ordner `DoNs_Streaming_Studio-p16`. Danach legt Lotse zwei Worktrees von G3 an (`lotse/p16-a`, `lotse/p16-b`) und startet je einen Agenten. **Ein Agent je Ordner**, nie zwei gleichzeitig im selben.
- **Last:** Zwei Agenten bauen gleichzeitig. Fenstertests nie gleichzeitig (`CLAUDE.md`, «Prüfstufen»): Jeder Agent führt in der Stufe «Klein» `ctest` mit `-E "tst_fenster|tst_browserquelle|tst_bildvergleich"` aus und meldet; die Fenster- und Bildtests (`ctest -R "tst_fenster|tst_browserquelle|tst_bildvergleich"`) startet er nur, wenn er den Ordner `~/DoNs_Streaming_Studio-p16/build/fenstertest-sperre` mit `mkdir` anlegen konnte (`mkdir` ist atomar; danach wieder löschen). Gibt es ihn schon, wartet er (Prüfung alle 60 s, höchstens 30 min, dann Meldung). Zeitgrenzen: Scheitert ein Zeittest, während der andere Agent baut, wiederholt er ihn einzeln, bevor er von einem Fehler spricht (Bericht).
- **Zusammenführen** macht Lotse (oder ein Agent im Auftrag): A zuerst (schnell vorwärts auf `lotse/p16`), dann B mit `git rebase` auf das neue `lotse/p16`, Konflikte nach 8.3, danach V1.

### 8.2 Wer welche Datei berührt

| Datei | G | A | B | Regel |
|---|---|---|---|---|
| `src/common/overlay.h`, `overlayjson.cpp`, `overlaystore.cpp`, `docs/06` (Format 6, beide Arten) | ✔ | – | – | nur G; Spuren ändern das Format nicht |
| `src/common/protocol.{h,cpp}` | Version 20, Arten | Version 21, eigene Nachrichten | Version 22, eigene Nachrichten | je Spur eigene Funktionen am Ende der Datei; `kProtocolVersion` setzt A auf 21, B auf 22 |
| `parseSettings`/`writeSettings` (`protocol.cpp`, `coresettings.cpp`) | – | Felder `youtube_*` | Felder `color_vote_*` | Felder in eigener Zeilengruppe mit Kommentar «P16 A» bzw. «P16 B»; beim Rebase von B beide Gruppen behalten |
| `src/events/eventtypes.h` | – | neue Typen (3.5) | – | nur A |
| `src/twitch/` | – | EventSub-Abos (A1) | Helix Belohnungen (B6) | A in `eventsub*`, B in neuer Datei `helixrewards.{h,cpp}`; in `twitchservice.cpp` je eine Stelle, Kommentar mit Abschnitt |
| `src/core/coreservice.{h,cpp}` | Arten durchreichen | `setChatFeed`, `setYouTubeService` | `setColorVote`, Hintergrund-Bilder | je Spur **eigene Datei** `src/core/chatcore.cpp` bzw. `colorcore.cpp`; in `coreservice.cpp` nur je ein Aufruf |
| `src/server/overlayserver.cpp` | Pfade `chat.js`, `hintergrund.js`, Rumpf der Ereignisse | `chat`, `chat-bild/`, `symbol/` | `hue`, `hintergrund/` | Pfadtabelle aus G mit leeren Einträgen; Spuren füllen nur ihre Einträge |
| `src/render/sourcerenderer.cpp` | Verteilung an `chatrenderer.cpp`, `backgroundrenderer.cpp` (leer) | `chatrenderer.cpp` | `backgroundrenderer.cpp` | Spuren ändern `sourcerenderer.cpp` nicht |
| `web/overlay.js`, `overlay.html` | Verteilung an `web/chat.js`, `web/hintergrund.js` (leer) | `web/chat.js` | `web/hintergrund.js` | Spuren ändern `overlay.js` nur für ihr SSE-Ereignis (je eine Zeile) |
| `src/app/docks.{h,cpp}`, `mainwindow.cpp` | Menü, Seiten `kChatPage`, `kBackgroundPage`, Aufruf von `createChatPage`/`createBackgroundPage` | `src/app/chatproperties.{h,cpp}` | `src/app/backgroundproperties.{h,cpp}` | Spuren ändern `docks.cpp` nicht |
| `src/app/settingsdialog.cpp` | Bildlauf (G3) | Bereich «YouTube» nach «Twitch» | Bereich «Farbwahl» nach «Kamera-Dienst» | je eigene Methode `createYouTubeSection()` bzw. `createColorVoteSection()` |
| `src/cli/main.cpp` | `quelle-neu --art` | `probelauf-chat`, `youtube-*` | `probelauf-farbe`, `farbwahl*` | je eigener Block am Ende der Befehlstabelle |
| `tests/CMakeLists.txt` | – | eigene Tests | eigene Tests | je Spur ein Block mit Kommentar «P16 A»/«P16 B» am Ende |
| `docs/08` | Version 20 | Abschnitt «Chat-Quelle», «YouTube», Version 21 | Abschnitt «Hintergrund und Farbwahl», Version 22 | eigene Abschnitte; Kopf «Stand» schreibt V3 |
| `docs/01, 03, 04, 05, 07`, Bericht | – | – | – | **nur V3** (keine Spur ändert sie) |

### 8.3 Konflikte klein halten

1. Gemeinsames entsteht in G zuerst (Format, Arten, Verteilung, leere Dateien, Pfadtabelle).
2. Jede Spur arbeitet in eigenen Dateien; an gemeinsamen Stellen nur je ein Aufruf oder eine Zeilengruppe mit Kommentar.
3. Feste Reihenfolge A vor B, feste Versionsnummern (3.1). Beim Rebase von B: bei `kProtocolVersion` gilt 22, die Felder beider Spuren bleiben, `docs/08` bekommt beide Abschnitte.
4. Doku ausserhalb von `06`/`08` nur in V3.
5. Nach dem Rebase von B: Bau, `ctest` vollständig, ehe V1 committet wird.

## 9. Bau-Abschnitte

Je Abschnitt ein Commit, unter 200 Züge, am Ende Stufe «Klein» (`scripts/bauen.sh`, `scripts/testen.sh`; Fenster- und Bildtests nach der Sperre in 8.1) und `git show --stat`. Schätzung: Züge des Agenten und Minuten.

### G – Grundlage (seriell, `lotse/p16`)

| Nr. | Ziel | Dateien | Tests | Schätzung |
|---|---|---|---|---|
| G1 | Format 6 mit `chat` und `background` (Abschnitt 2): Lesen, Schreiben, Standardwerte, Grenzen, `--format-pruefen`/`--umwandeln` (5 → 6) | `src/common/overlay.h`, `overlayjson.cpp`, `overlaystore.cpp`, `docs/06`, `tests/daten/formate/` (Fall «format-sechs») | `tst_overlaymodel`, `tst_overlaystore` (`formatDocExample` mit beiden Arten), `tst_datenformat` | ~120 Züge, 60 min |
| G2 | Arten durch die Schnittstelle (Version 20), Hinzufügen mit Standardlage, Menü «Chat», «Hintergrund», leere Seiten im Dock «Eigenschaften», Verteilung in beiden Zeichnern auf leere Dateien, neue Pfade `chat.js`, `hintergrund.js`, `dss-cli quelle-neu --art chat|hintergrund`, Schriften für `chat` in `media/` | `protocol.{h,cpp}`, `coreservice.cpp`, `docks.{h,cpp}`, `mainwindow*.cpp`, `chatproperties.*`, `backgroundproperties.*` (Gerüst), `sourcerenderer.cpp`, `chatrenderer.*`, `backgroundrenderer.*` (leer), `web/overlay.{js,html}`, `web/chat.js`, `web/hintergrund.js` (leer), `overlayserver.cpp`, `src/cli/main.cpp`, `docs/08` (Version 20) | `tst_protocol`, `tst_overlayserver`, `tst_fensterbearbeiten` (Hinzufügen beider Arten über das Menü), `tst_kernverbindung` | ~180 Züge, 90 min |
| G3 | Dialog «Einstellungen» mit Bildlauf (Checkliste Einstellungen, Zeile 1); Höhe höchstens verfügbare Höhe des Bildschirms | `settingsdialog.cpp`, `theme.cpp` (Selektorliste) | `tst_fensterbearbeiten` (Dialog nicht höher als der Bildschirm, alle Felder erreichbar) | ~50 Züge, 25 min |

### Spur A – Chat, dann YouTube (`lotse/p16-a`)

| Nr. | Ziel | Dateien | Tests | Schätzung |
|---|---|---|---|---|
| A1 | EventSub-Abos `channel.chat.message_delete`, `channel.chat.clear_user_messages`, `channel.chat.clear` → Typen 3.5 (Quellen vor dem Bau lesen: https://dev.twitch.tv/docs/eventsub/eventsub-subscription-types/) | `src/twitch/eventsub*`, `twitchservice.cpp`, `eventtypes.h`, `tests/twitchtestserver.h` | `tst_twitchprotokoll`, `tst_twitchverbindung`, `tst_ereignisfluss` | ~110, 55 min |
| A2 | `ChatFeed` ohne Qt Gui: Filter, Höchstzahl, Moderation, Namensfarbe mit Aufhellen (4.3), Zeiten für Einblenden/Ausblenden, Marke `demo` | `src/common/chatfeed.{h,cpp}` | neu `tst_chatfeed` | ~130, 60 min |
| A3 | Emotes im Kern (4.5): `EmoteLoader` im Kern, eigener Zwischenspeicher, Schlüssel, `chat-bild/`, `symbol/`, GIFs nur im Speicher, `--emote-testserver` | `src/core/chatcore.cpp`, `overlayserver.cpp`, `src/core/main.cpp` | `tst_overlayserver`, neu `tst_kernchat` (Kern als Prozess, Emote-Stub `tests/emotestub.h`) | ~160, 80 min |
| A4 | Zeilenumbruch im Kern (4.4): Breiten aus `cmap`/`hmtx`, Reserve, Emotes, GIF-Zeile, Höhe je Nachricht, was in den Kasten passt; Messung der Abweichung zu Qt (Test) | `src/common/chatlayout.{h,cpp}`, `sourcegeometry.cpp` (Breiten lesen) | neu `tst_chatumbruch` (Be Vietnam Pro, Testtexte mit Umlauten, langen Wörtern, Emotes) | ~170, 90 min |
| A5 | `overlay_chat` (Version 21) und SSE `chat`, Doku `docs/08` «Chat-Quelle» | `protocol.*`, `chatcore.cpp`, `overlayserver.cpp`, `coreclient.*`, `docs/08` | `tst_protocol`, `tst_overlayserver`, `tst_kernchat` | ~120, 60 min |
| A6 | Zeichner Editor: Kopf, Symbol, Name, Text, Emotes (animiert), GIF, Schatten, Einblenden/Ausblenden, Nachrücken | `src/render/chatrenderer.{h,cpp}`, `src/app/emoteimages.*` (Dekodieren gemeinsam nutzen, nach `dss_render` verschieben, wenn nötig), `mainwindowemotes.cpp` | `tst_leinwandbild` bzw. neu `tst_chatzeichner` ohne Fenster | ~180, 90 min |
| A7 | Zeichner Seite `web/chat.js`; Bildvergleich «Chat» (Testsymbole, Test-Emotes, festes Alter, Emoji ausgenommen), Grenze messen und festlegen | `web/chat.js`, `tests/bildvergleich.cpp`, `tests/daten/chat/` | `tst_browserquelle`, `tst_bildvergleich` | ~170, 90 min |
| A8 | Dock «Eigenschaften», Bereich «Chat» (Checkliste Quellen) | `src/app/chatproperties.{h,cpp}`, `mainwindowedit.cpp` | `tst_fensterbearbeiten`; danach `ui-consistency:verifying` (getrennter Agent) | ~120, 60 min |
| A9 | Probelauf (4.6): `--vorfuehrung`, `demo_event`, Marke `demo`, Aktionssystem übergeht `demo`, `dss-cli probelauf-chat` | `src/core/main.cpp`, `chatcore.cpp`, `actionservice.cpp` (eine Bedingung), `src/cli/main.cpp` | `tst_kernchat`, `tst_kernaktionen` (Ereignis mit `demo` löst nichts aus) | ~110, 55 min |
| A10 | YouTube Anmeldung (6.): `dss_youtube`, Gerätecode bzw. Loopback nach Prüfung, Token `.cred`, Erneuern, Testserver | `src/youtube/youtubeauth.*`, `youtubeendpoints.h`, `tests/youtubetestserver.h`, `CMakeLists.txt` (Schalter `DSS_CORE_YOUTUBE`) | neu `tst_youtubeanmeldung` | ~170, 90 min |
| A11 | YouTube Live-Chat lesen, Kontingent, Typen auf dem Fluss | `src/youtube/youtubelivechat.*`, `youtubequota.*`, `eventtypes.h` | neu `tst_youtubechat` | ~170, 90 min |
| A12 | Kern, Schnittstelle, Einstellungen YouTube: `[youtube]`, `youtube_status`, Login-Nachrichten, `connections.youtube`, Bereich «YouTube» im Dialog (Checkliste Einstellungen) | `src/core/youtubecore.cpp`, `protocol.*`, `coresettings.*`, `coreclient.*`, `settingsdialog.cpp`, `src/cli/main.cpp` (`youtube-status`) | `tst_kerneinstellungen`, neu `tst_kernyoutube`, `tst_fensterbearbeiten`; danach `ui-consistency:verifying` | ~180, 90 min |
| A13 | Chat-Quelle mit YouTube: Symbol, Palette, Moderation YouTube, Probelauf mit YouTube-Nachrichten; Doku `docs/08` «YouTube», Anleitung Anmeldung für `docs/02` als Abschnitt im Bericht A (V3 übernimmt) | `chatfeed.cpp`, `chatcore.cpp`, `src/cli/main.cpp`, `docs/08` | `tst_chatfeed`, `tst_kernchat`, `tst_bildvergleich` (Nachricht mit YouTube-Symbol) | ~110, 55 min |

**Summe Spur A:** 13 Abschnitte, ~1 900 Züge, ~16 h Agent.

### Spur B – Hintergrund und Farbwahl (`lotse/p16-b`)

| Nr. | Ziel | Dateien | Tests | Schätzung |
|---|---|---|---|---|
| B1 | Farbrechnung ohne Qt Gui: OKLCH → sRGB mit Beschneiden, Stopps der drei Schichten und der Leiste, Übergang (Formel), Weg auf dem Farbkreis | `src/common/backgroundcolors.{h,cpp}` | neu `tst_hintergrundfarbe` (Werte gegen Beispiele aus CSS Color 4 und Ottosson) | ~110, 55 min |
| B2 | Bilder des Nutzers (5.1): Ort, Prüfen, Nachführen, Pfad `hintergrund/`, `background_files` (Version 22), Testbilder | `src/core/colorcore.cpp`, `overlayserver.cpp`, `configpaths.*`, `protocol.*`, `tests/daten/hintergrund/` | `tst_overlayserver`, `tst_protocol`, `tst_configpaths` | ~140, 70 min |
| B3 | Zeichner Editor (5.2): Schichten, Masken, Mischmodi, Leiste, Regler, Übergang, Ränder beim Umbruch auf dem Kreis | `src/render/backgroundrenderer.{h,cpp}` | neu `tst_hintergrundzeichner` ohne Fenster (Pixel an festen Stellen) | ~170, 90 min |
| B4 | Zeichner Seite `web/hintergrund.js` (Canvas 2D); Stopps C++ gegen JS; Bildvergleich «Hintergrund» (fester Farbton, Mitte eines Übergangs, Regler am Rand), Grenze messen | `web/hintergrund.js`, `tests/bildvergleich.cpp` | `tst_browserquelle`, `tst_bildvergleich` | ~170, 90 min |
| B5 | `ColorVote` ohne Qt Gui (5.3): Gewichte, Halbwertszeit, Spitze mit Nachbarn, Gleichstand, `farbwahl.json` streng, `counted` | `src/common/colorvote.{h,cpp}` | neu `tst_farbwahl` (Verblassen mit ersetzbarer Uhr, Neustart, doppelte Einlösung, ungültige Datei) | ~140, 70 min |
| B6 | Kern: Einlösungen zählen, Helix Belohnungen (5.4) mit Anlegen, Erledigen, Nachholen, Kosten ändern; `[farbwahl]`; `color_vote`, `color_vote_reset`, `color_rewards_create`, SSE `hue`; `dss-cli farbwahl`, `farbwahl-zuruecksetzen` | `src/twitch/helixrewards.{h,cpp}`, `colorcore.cpp`, `protocol.*`, `coresettings.*`, `overlayserver.cpp`, `src/cli/main.cpp`, `docs/08` «Hintergrund und Farbwahl» | neu `tst_kernfarbwahl` (gegen `--twitch-testserver`: Anlegen, `foreign`, Erledigen, Nachholen beim Start, Neustart des Kerns behält den Stand), `tst_kerneinstellungen` | ~190, 95 min (wird es grösser: B6a Kern/Helix, B6b Schnittstelle) |
| B7 | Dock «Eigenschaften», Bereich «Hintergrund» mit «Jetzt» (Checkliste Quellen) | `src/app/backgroundproperties.{h,cpp}`, `coreclient.*` | `tst_fensterbearbeiten`; danach `ui-consistency:verifying` | ~120, 60 min |
| B8 | Dialog «Einstellungen», Bereich «Farbwahl mit Kanalpunkten» (Checkliste Einstellungen) | `settingsdialog.cpp` (`createColorVoteSection`) | `tst_fensterbearbeiten` (Knopf schickt `color_rewards_create` erst nach der Rückfrage; Test mit Testserver); danach `ui-consistency:verifying` | ~120, 60 min |
| B9 | Probelauf Farbe (5.5), Schutz «kein PATCH bei `demo`» | `colorcore.cpp`, `src/cli/main.cpp` | `tst_kernfarbwahl` | ~80, 40 min |

B9 braucht `--vorfuehrung` aus A9. Bis zum Zusammenführen baut B dafür eine Zeile mit Kommentar «P16 A9 übernimmt» in `src/core/main.cpp`; beim Rebase gilt die Fassung aus A9. **Summe Spur B:** 9 Abschnitte, ~1 240 Züge, ~10 h Agent.

### V – Zusammenführen, Vorführung, Doku (`lotse/p16`)

| Nr. | Ziel | Dateien | Tests | Schätzung |
|---|---|---|---|---|
| V1 | Nach dem Rebase von B: Reste der Konflikte, `kProtocolVersion` 22, `docs/08` Kopf und Versionen 20 bis 22 | wie Konflikte | voller `ctest` mit aktiver X11-Sitzung | ~80, 45 min |
| V2 | `scripts/vorfuehrung.sh`: eigene Ordner unter `build/vorfuehrung/` (`XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_RUNTIME_DIR`-Unterordner), Twitch und YouTube aus, Kern mit `--vorfuehrung` (wahlweise `--emote-testserver` mit `scripts/vorfuehrung-stub.py`), kopiert Symbole und Hintergrundbilder aus dem Ordner des Nutzers (nur lesen), legt Overlay «Vorführung Chat» (1920 × 1080, Chat rechts) und «Vorführung Hintergrund» an, gibt die Adressen aus, startet auf Wunsch `dss-app` mit eigenem `XDG_CONFIG_HOME` und spielt Probeläufe ab (`--chat`, `--farbe`, `--alles`); `--aufraeumen` beendet alles | `scripts/vorfuehrung.sh`, `scripts/vorfuehrung-stub.py` | neu `vorfuehrung_pruefen` in `ctest` (Lauf mit Testdaten, ohne Fenster, prüft Ausgaben und Ende ohne Reste) | ~140, 70 min |
| V3 | Doku: `01` (Entscheide P16, K-04 Nachtrag für den Chat), `02` (YouTube-Anmeldung, Ordner `hintergrund/`), `03` (E-17 teilweise: Chat-Box; neuer Abschnitt Hintergrund/Farbwahl), `04` (neue Punkte, Abschnitt 13), `05` (Quellen), `07` (P16), Bericht `docs/archiv/berichte/P16-bericht.md` | `docs/*` | – | ~90, 45 min |

**Gesamt:** 28 Abschnitte (3 G, 13 A, 9 B, 3 V; V1 nur, wenn nach dem Rebase etwas zu richten ist), ~3 650 Züge, Agentenzeit ~30 h; mit zwei Spuren parallel **~20 h Wanduhr** bis V3, dazu Prüfstufe (~3 h, 50er-Läufe nachts).

## 10. Prüfstufe «Baustein» (Ordner `build/pruefung-p16/`)

- `cmake --build build -j8`, `ctest --test-dir build` mit aktiver X11-Sitzung, 0 übersprungen
- frischer Klon (Bau und `ctest`)
- `python3 scripts/startpruefung.py --runs 20 --out build/pruefung-p16/start/startpruefung`
- `python3 scripts/dienstpruefung.py --kills 5 --out build/pruefung-p16/dienst`
- **50 Wiederholungen** (Takt, Netz, Zeichner): `tst_kernchat`, `tst_kernfarbwahl`, `tst_youtubechat`, `tst_chatzeichner`, `tst_hintergrundzeichner`, `tst_bildvergleich`, `tst_browserquelle`; ohne Last daneben, Fenstertests nie gleichzeitig.
- **Last:** Probelauf mit 20 Nachrichten je Sekunde über 60 s in zwei Chat-Quellen und einer Hintergrund-Quelle mit Übergängen alle 5 s; Seite in Qt WebEngine und Editor offen. Messwerte: CPU von `dss-core` und `dss-app` (`scripts/leistung.py`), Bilder/s der Leinwand, keine Meldung «liest nicht» im Protokoll. Ergebnis in den Bericht (Regel 3).

## 11. Vorführung (Lotse, nach der Prüfstufe)

Ohne Konten, mit `scripts/vorfuehrung.sh` (V2), am Studio-PC, X11-Sitzung aktiv:
1. Lotse legt die Vorlage in `~/.config/dons-streaming-studio/hintergrund/` (aus `build/vorlage-p16/lotse-hintergrund/`, nur die drei Bilder) und prüft, ob `twitch-farbig.svg` und `youtube-farbig.svg` im Ordner der Symbole liegen (`[OFFEN]`, beim Planen nicht geprüft, Grenze des Auftrags).
2. Chat: `vorfuehrung.sh --chat` (zuerst mit echten öffentlichen Emote-Listen, ohne Anmeldung; wenn Lotse kein Netz will: `--ohne-netz` mit Testbildern). Fotos der Seite (Chromium bzw. Qt WebEngine) und des Editors, ein Video von 30 s (Einblenden, Umbruch, GIF, Löschen, Ausblenden).
3. Hintergrund: `vorfuehrung.sh --farbe` mit Einlösungen in mehreren Farben, Video von 30 s (Regler wandert, Wellen färben sich, Übergang über den Rand Violett → Rot), Foto des Docks «Eigenschaften» und des Dialogs «Einstellungen».
4. Ablage nur im Scratchpad von Lotse; die Präsentation zeigt Fotos, Videos und die Entscheide Lotse (Abschnitt 15).

## 12. Handtest (Regel 10) und Halte nach dem Bau

**Halte (macht Lotse mit dem Nutzer, je mit Freigabe in der Sitzung):** Übernahme auf `main`, Push, Installation (`scripts/installieren.sh` durch den Nutzer; Format 6 wird umgewandelt), YouTube-Anmeldung (Google-Cloud-Projekt, Client-ID und Secret, Anmelden), Belohnungen auf Twitch anlegen (Knopf durch den Nutzer), Browserquellen in OBS am Streaming-PC.

**Prüft Lotse** (Rechte aus `CLAUDE.md`, «Umgebung»; nie während eines Streams):
- **L1 Vorführung** (11.), Fotos und Videos. Warum: Aussehen kann der Agent nur im Bildvergleich prüfen, nicht beurteilen.
- **L2 Browserquelle in OBS:** nach der Installation beide Overlays als Browserquelle in der Szene «test 2» (über obs-websocket), Bild der Quelle holen, Probelauf gegen die installierte Version nur mit `--vorfuehrung` in eigenem Ordner (nicht gegen die echten Daten), danach Testquellen löschen, Szene zurück. Warum: Chromium von OBS auf dem Streaming-PC (Schriften, Emoji, Canvas-Mischmodi).

**Prüft der Nutzer:**
- **N1 Aussehen** von Chat und Hintergrund (Grösse, Luft, Schatten, Farben, Leiste, Regler) und die Entscheide Lotse 1 bis 14. Warum: sichtbar, entscheidet der Nutzer.
- **N2 YouTube-Anmeldung** und ein kurzer Test-Livestream auf YouTube (nicht öffentlich) mit eigener Nachricht. Warum: Konto des Nutzers.
- **N3 Belohnungen anlegen** (Knopf) und eine eigene Einlösung im Stream oder mit einem zweiten Konto. Warum: echte Kanalpunkte.
- **N4 Moderation:** eine eigene Testnachricht im Twitch-Chat löschen (Kanal), verschwindet im Overlay. Warum: echte Moderation auf Twitch.

## 13. Neue offene Punkte (kommen in V3 nach `docs/04-offene-punkte.md`)

- YouTube-Nachrichten im Reiter «Chat-Bot», Unterreiter «Live» (heute nur Twitch).
- Auslöser für `youtube.*` und `twitch.reward_redeemed` im Aktionssystem.
- Schrift der Chat-Quelle wählbar (heute fest Be Vietnam Pro, Format hat die Felder schon).
- Anzeige der Punkte je Farbe im Overlay (zum Beispiel Marken an der Leiste).
- Eigene Emojis der YouTube-Mitglieder als Bild, falls die API sie liefert.

## 14. Pakete (Regel 5)

Kein neues Paket. Qt Network, Qt Gui, Qt WebEngine (Tests) sind da; `systemd-creds` ist da (P13). Emoji-Schrift: ob `fonts-noto-color-emoji` installiert ist, prüft A4 nur lesend (`fc-list`), installiert wird nichts.

## 15. Entscheide Lotse (Vorgabe, der Nutzer kann bei der Präsentation ändern)

| Nr. | Entscheid | Begründung |
|---|---|---|
| 1 | Name oben in eigener Kopfzeile mit Symbol, Text darunter mit Einzug | «viel Luft», lange Namen drücken den Text nicht zur Seite |
| 2 | Neueste Nachricht unten, ältere wandern nach oben | wie Twitch und YouTube selbst |
| 3 | Schrift fest Be Vietnam Pro (Regular für Text, SemiBold für Namen), im Dock als Text angezeigt, nicht wählbar | Wunsch «Be Vietnam Font»; das Format hat die Felder, Wahl später (Punkt 13) |
| 4 | Standard: Schriftgrösse 26 px, Ausblenden nach 60 s, Höchstzahl 0 (= so viele wie passen), Textfarbe `#F4F4F5` | lesbar in 1080p, Chat bleibt lebendig |
| 5 | Schatten: Versatz 1 px, Unschärfe 3 px, Schwarz 55 % | «feiner Schatten», lesbar auf hellen Szenen |
| 6 | Einblenden 250 ms mit Nachrücken, Ausblenden über 1 s | weich, nicht verspielt |
| 7 | Nachrichten des Bot-Kontos werden gezeigt | wie im Chat von Twitch |
| 8 | Gelöschte Nachrichten verschwinden sofort, ohne Ausblenden | Moderation soll sofort wirken |
| 9 | Zielfarbe «Spitze mit Nachbarn» | 5.3 |
| 10 | Kosten 250 Punkte je Einlösung, Halbwertszeit 30 min | spürbare Wirkung, Farbe bleibt über einen Stream lebendig |
| 11 | Einlösungen bleiben in der Warteschlange und werden vom Kern erledigt, offene beim Start nachgeholt | keine verlorenen Stimmen (5.4) |
| 12 | Leiste 12 px ganz unten, Regler als Kreis 2,5 × Leiste mit weissem Ring, Übergang 4 s auf dem kürzeren Weg im Farbkreis | fein, HD; der Kreis zeigt die Farbe deutlich |
| 13 | YouTube: beim Verbinden nur Nachrichten der letzten 60 s zeigen | kein Schwall alter Nachrichten nach einem Neustart |
| 14 | Einstellungen der Farbwahl im Dialog «Einstellungen» (nicht in der Quelle), «Jetzt» im Dock «Eigenschaften» | die Belohnungen gelten für den ganzen Kanal, nicht je Quelle; Muster der übrigen Kern-Einstellungen |

## 16. Risiken und `[OFFEN]`

| Risiko oder offene Frage | Gegenmassnahme oder Stand |
|---|---|
| Umbruch im Kern ohne Kerning weicht von Qt und Chromium ab | Reserve 97 %, Messung in A4, Bildvergleich A7 |
| Emoji und fremde Schriftzeichen je Rechner anders | Breite geschätzt, Bildvergleich ohne Emoji, L2 in OBS |
| Mischmodi Qt (`CompositionMode_Overlay` …) gegen Canvas 2D | dieselben Formeln laut Compositing-Spezifikation; Grund deckend; Bildvergleich B4 mit gemessener Grenze |
| Gerätecode von Google erlaubt `youtube.readonly` vielleicht nicht | Prüfung in A10, Ausweg Loopback (6.) |
| YouTube-Kontingent reicht für lange Streams nicht | Wächter mit Tagesgrenze, Abstand nach Restkontingent, `streamList` prüfen (A11) |
| Kanalpunkte nur für Affiliates/Partner | Lotse prüft vor N3 |
| Twitch erlaubt das Erledigen nur für Belohnungen der eigenen App | `foreign` zählt ohne Erledigen, Hinweis |
| Zwei Agenten bauen gleichzeitig: Zeittests scheitern unter Last | Fenster- und Bildtests mit Sperre, Zeittests einzeln wiederholen; Prüfstufe ohne Last |
| Konflikte beim Rebase von B | eigene Dateien je Spur, Tabelle 8.2, feste Nummern |
| Symbole des Nutzers fehlen (`youtube-farbig.svg` «erst mit der Anbindung», `chatbotpage.cpp:504`) | ohne Datei kein Symbol in beiden Zeichnern; Lotse prüft vor der Vorführung |
| Werte von Sättigung und Glow im Lotse-Tool unbekannt | Standard aus der Vorlage, Lotse stellt vor der Vorführung ein (2.) |
| Umfang (~30 h Agent) | Abschnitte einzeln lauffähig; Chat ohne YouTube ist nach A9 vorführbar, Hintergrund nach B9 |

## Annahmen und Interna-Entscheide

| Entscheid | Begründung |
|---|---|
| Format 6 statt neuer Felder in 5 | eine Datei mit neuer Art liest Version 5 nicht; so meldet sie «neueres Format» statt «ungültig» |
| Nachrichten und Abstimmung als Laufdaten, nicht im Format | ändern sich laufend, Datenschutz, K-02 gilt nur für die Datei |
| Kern rechnet Umbruch, Sichtbarkeit, Farben, Übergänge | K-04 (Nachtrag), K-06; beide Zeichner zeigen dasselbe |
| Kern lädt Emote-Listen selbst, eigener Zwischenspeicher | Erkennung gehört zum Umbruch; kein geteilter `QNetworkDiskCache` |
| Seite lädt Bilder nur über den Kern | eine Liste erlaubter Server, ohne Netz testbar, GIFs nur im Speicher |
| Editor lädt über seinen vorhandenen `EmoteLoader` | Code ist da; Fenster kennt keinen Token |
| Verlauf der Wellen vorab in 17 Stopps (OKLab) | gleiches Bild in Canvas und `QPainter`, unabhängig von der Chromium-Version in OBS |
| Seite zeichnet Hintergrund mit Canvas 2D statt CSS | dieselben Schritte wie im Editor, Bildvergleich möglich |
| Bilder des Hintergrunds aus `~/.config/dons-streaming-studio/hintergrund/` | gehören dem Nutzer, nicht ins Repo, wie `symbole/` |
| Marke `demo` und `--vorfuehrung` | Vorführung ohne Wirkung nach aussen, auch bei angemeldeten Konten |
| Feste Versionsnummern 20/21/22 | feste Reihenfolge beim Zusammenführen, kein Umnummerieren |
| Neuer Schalter `DSS_CORE_YOUTUBE`, keiner für Chat und Hintergrund | YouTube ist eine neue Verbindung mit Zugangsdaten (Regel 8); die Quellen sind ohne Konten harmlos |
| Dialog «Einstellungen» mit Bildlauf | sonst höher als 1080 px (geschätzt) |

## Quellen

- **Lokal gelesen (2026-12-01):** `CLAUDE.md`, `.claude/HANDOFF.md` (Stand 2026-11-08, älter als P13–P15), `docs/01-festlegungen.md` (Ausschnitte K-01 bis K-08, «Einsatz»), `docs/06-overlay-format.md`, `docs/07-bauplan.md`, `docs/08-kern-schnittstelle.md` (Kopf, Versionen 14–19, «Ereignisfluss», «Anbindung an Twitch», «Kamera-Dienst», «Overlay-Server», «Laufzustand»), `docs/archiv/prompts/P15-kamera.md`, `P15-e-checkliste.md`, `src/common/emotes.h`, `src/common/emoteloader.h`, `src/events/eventtypes.h:60–234`, `src/app/chatbotpage.cpp:85–93, 460–517`, `src/app/docks.cpp:75–94, 140–329`, `src/app/settingsdialog.cpp:20–219`, `src/app/theme.cpp` (Suche), `src/core/CMakeLists.txt`, `src/render/CMakeLists.txt`, Vorlage `build/vorlage-p16/lotse-hintergrund/` (`stil-auszug.css`, `stil-variablen.css`, `schale-hintergrund.js`, `schale-farbton-stellen.txt`, Bildformate mit `file`)
- **Nicht gelesen, vor dem jeweiligen Abschnitt zu lesen (Regel 4):**
  - Twitch EventSub: https://dev.twitch.tv/docs/eventsub/eventsub-subscription-types/ (A1)
  - Twitch Helix Kanalpunkte: Adressen in 5.4 (B6)
  - Google OAuth Gerätecode: https://developers.google.com/identity/protocols/oauth2/limited-input-device, Loopback: https://developers.google.com/identity/protocols/oauth2/native-app (A10)
  - YouTube Live: https://developers.google.com/youtube/v3/live/docs/liveBroadcasts/list, https://developers.google.com/youtube/v3/live/docs/liveChatMessages/list, https://developers.google.com/youtube/v3/live/docs/liveChatMessages/streamList, Kontingent https://developers.google.com/youtube/v3/determine_quota_cost (A11)
  - OKLab/OKLCH: https://bottosson.github.io/posts/oklab/, https://www.w3.org/TR/css-color-4/#ok-lab, Beschneiden: https://www.w3.org/TR/css-color-4/#gamut-mapping (B1)
  - Mischmodi: https://www.w3.org/TR/compositing-1/ (CSS), https://html.spec.whatwg.org/multipage/canvas.html#dom-context-2d-globalcompositeoperation (Canvas), https://doc.qt.io/qt-6/qpainter.html#CompositionMode-enum (Qt) (B3, B4)
  - Standardfarben der Namen bei Twitch (A2; Quelle suchen, sonst eigene Liste mit Vermerk)
  - Giphy-Bedingungen und Twitch GIF: `docs/archiv/recherchen/2026-11-16-twitch-gif.md` (A3)
