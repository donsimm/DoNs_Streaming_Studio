# 05 – Quellen

Stand: 2026-12-02 (Abschnitt «Durchlauf und Farbfläche», P17; Abschnitt «Chat und Hintergrund», P16; 2026-11-17: Abschnitt «Kameras und Licht», P15; sonst 2026-11-02 mit Nachträgen).

## Angaben des Nutzers

Hardware des Studio-PCs (Bildschirmfotos, 32 GB DDR3), Streaming-PC (i9-14900KF, RTX 4090, Nobara), alle Entscheide, Bild der Oberfläche, Dokument mit den Lehren aus dem alten Projekt, Ausgaben der Terminalbefehle auf dem Studio-PC.

## Alter Entwurf (nur gelesen)

https://github.com/donsimm/donstv_Studio (CLAUDE.md, docs/01 bis 05)

## Betriebssysteme und Qt

- Debian 13, PyQt6: https://packages.debian.org/ja/trixie/python3-pyqt6
- Debian 13, PySide6: https://packages.debian.org/tr/trixie/libpyside6-py3-6.8
- Debian 13 Veröffentlichung: https://www.omgubuntu.co.uk/2025/08/debian-13-trixie-released
- Ubuntu 26.04 LTS: https://www.debugpoint.com/ubuntu-26-04-lts/?amp=1
- Fedora 44 (Qt): https://linuxsecurity.com/advisories/fedora/qt6-fedora-44-2026-70776c2dc3 und https://packages.fedoraproject.org/pkgs/qt6-qtdeclarative/qt6-qtdeclarative/
- Fedora Mass Rebuild: https://fedoraproject.org/wiki/Fedora_44_Mass_Rebuild und https://fedoraproject.org/wiki/Fedora_43_Mass_Rebuild
- X11 und Wayland (Sekundärquelle): https://www.besthub.dev/articles/why-linux-desktops-are-abandoning-x11-for-wayland-in-2026-after-40-years-effbf2257ca0
- PyQt-Mailingliste: https://riverbankcomputing.com/pipermail/pyqt/2025-April/046191.html
- Qt Quick Szenengraph: https://doc.qt.io/qt-6.2/qtquick-visualcanvas-scenegraph.html
- Qt Multimedia: https://doc.qt.io/qt-6.4/qtmultimedia-index.html

## OBS

- Browserquelle: https://obsproject.com/kb/browser-source.html
- Installation: https://obsproject.com/wiki/Install-Instructions
- OBS 33 (CEF, Plugin-Umbau): https://www.linuxcompatible.org/story/obs-studio-330rc1-released-major-plugin-rework-and-cef-upgrade-lead-the-way/
- Flatpak-Unterstützung: https://www.gamingonlinux.com/2022/02/obs-studio-272-is-out-bringing-flatpak-support-and-much-more/page=1/
- obs-websocket: https://github.com/obsproject/obs-websocket und https://github.com/obsproject/obs-websocket/blob/release/5.0.0/docs/generated/protocol.md
- obs-websocket, Stand `master`, gelesen für P10c am 2026-11-07: https://raw.githubusercontent.com/obsproject/obs-websocket/master/docs/generated/protocol.md, https://raw.githubusercontent.com/obsproject/obs-websocket/master/src/utils/Obs_ArrayHelper.cpp, https://raw.githubusercontent.com/obsproject/obs-websocket/master/src/requesthandler/RequestHandler_Inputs.cpp, https://raw.githubusercontent.com/obsproject/obs-websocket/master/src/requesthandler/RequestHandler_SceneItems.cpp, https://raw.githubusercontent.com/obsproject/obs-websocket/master/src/requesthandler/rpc/Request.cpp
- Fernsteuerung und Browserquelle: https://obsproject.com/kb/remote-control-guide, https://raw.githubusercontent.com/obsproject/obs-browser/master/obs-browser-source.cpp
- Qt WebSockets und Speichern (P10c): https://doc.qt.io/qt-6.8/qwebsocket.html, https://doc.qt.io/qt-6.8/qwebsockethandshakeoptions.html, https://doc.qt.io/qt-6.8/qwebsocketserver.html, https://doc.qt.io/qt-6.8/qsavefile.html
- Passwort von OBS (P10c): https://www.freedesktop.org/software/systemd/man/latest/systemd-creds.html
- Bild einer Quelle (P11, `GetSourceScreenshot`, vormultipliziert): https://raw.githubusercontent.com/obsproject/obs-websocket/5.7.4/src/requesthandler/RequestHandler_Sources.cpp, https://raw.githubusercontent.com/obsproject/obs-browser/master/obs-browser-source.cpp

## Farben und Drehung von Videos (P11)

- Wahl von Matrix und Bereich, Display-Matrix in Chromium: https://raw.githubusercontent.com/chromium/chromium/146.0.7680.177/media/ffmpeg/ffmpeg_common.cc, https://raw.githubusercontent.com/chromium/chromium/122.0.6261.171/media/ffmpeg/ffmpeg_common.cc
- swscale: https://raw.githubusercontent.com/FFmpeg/FFmpeg/n7.1/libswscale/swscale.h, https://raw.githubusercontent.com/FFmpeg/FFmpeg/n7.1/libswscale/utils.c; Kennungen: https://www.itu.int/rec/T-REC-H.273
- Matroska und EBML: https://www.rfc-editor.org/rfc/rfc8794, https://www.rfc-editor.org/rfc/rfc9559, https://raw.githubusercontent.com/FFmpeg/FFmpeg/n7.1/libavformat/matroskadec.c, https://raw.githubusercontent.com/FFmpeg/FFmpeg/n7.1/libavformat/matroskaenc.c

## NDI

- Leistung und Umsetzung: https://docs.ndi.video/all/developing-with-ndi/sdk/performance-and-implementation
- Bandbreite: https://docs.ndi.video/docs/white-paper/bandwidth/ndi-high-bandwidth-based-on-speedhq7-8bit-4-2-2-4
- Last auf älterer CPU (Forum, alt): https://forums.vmix.com/posts/t7077-CPU-usage-with-multiple-NDI-desktop-capture-s

## WebM mit Alpha

- FFmpeg-Ticket: https://trac.ffmpeg.org/ticket/8344

## Grafikkarte und Treiber

- GTX 1660 SUPER (Datenblatt): https://preisvergleich.heise.de/gigabyte-geforce-gtx-1660-super-oc-6g-gv-n166soc-6gd-a2167345.html?va=b
- NVIDIA-Treiber und offene Kernel-Module: https://hn.jakechampion.name/reader/https://archlinux.org/news/nvidia-590-driver-drops-pascal-support-main-packages-switch-to-open-kernel-modules
- Installation des Debian-13-Treibers (Sekundärquelle): https://linuxcapable.com/install-nvidia-drivers-on-debian/

## Claude Code und Abbild

- Installation von Claude Code: https://code.claude.com/docs/en/setup
- Clonezilla Live: https://clonezilla.org/clonezilla-live-doc.php

## Twitch und Chat-Bot

- EventSub per WebSocket: https://dev.twitch.tv/docs/eventsub/handling-websocket-events/
- Streamer.bot: https://docs.streamer.bot/guide/actions und https://streamer.bot/features

Seit P13 (gelesen 2026-11-09, bestätigt in Schritt 0 am 2026-11-15, Bericht `docs/archiv/recherchen/2026-11-15-schritt0-twitch-streamerbot.md`; dazu die Quellen in den Kommentaren unter `src/twitch/`, `src/events/eventtypes.h` und `src/secrets/secretstore.h`):

- Anmeldung: https://dev.twitch.tv/docs/authentication/getting-tokens-oauth/ (Gerätecode, Client Credentials), https://dev.twitch.tv/docs/authentication/refresh-tokens/, https://dev.twitch.tv/docs/authentication/validate-tokens/, https://dev.twitch.tv/docs/authentication/revoke-tokens/, https://dev.twitch.tv/docs/authentication/scopes/, https://dev.twitch.tv/docs/authentication/register-app/
- EventSub: https://dev.twitch.tv/docs/eventsub/websocket-reference/, https://dev.twitch.tv/docs/eventsub/manage-subscriptions/, https://dev.twitch.tv/docs/eventsub/reference/ (Unterseiten `chat`, `channel`, `channel-points`, `stream`; die früheren Seiten `eventsub-subscription-types` und `eventsub-reference` sind dorthin umgezogen)
- API (Helix): https://dev.twitch.tv/docs/api/reference/ (Get Streams, Send Chat Message), https://dev.twitch.tv/docs/api/guide/#twitch-rate-limits
- Chat und Abzeichen «Chat Bot»: https://dev.twitch.tv/docs/chat/, https://dev.twitch.tv/docs/chat/authenticating/, https://dev.twitch.tv/docs/chat/send-receive-chat/ (im Code), https://dev.twitch.tv/docs/chat/send-receive-messages/ (in Schritt 0), https://dev.twitch.tv/docs/chat/irc-migration/
- Twitch CLI (nicht genommen): https://dev.twitch.tv/docs/cli/websocket-event-command/
- Argumentnamen von Streamer.bot: https://docs.streamer.bot/api/triggers/twitch/, https://docs.streamer.bot/api/triggers/core/commands/command-triggered, https://github.com/Streamerbot/docs/tree/main/streamerbot/3.api/.variables
- Qt: https://doc.qt.io/qt-6/qoauth2deviceauthorizationflow.html (erst ab 6.9), https://packages.debian.org/trixie/qt6-networkauth-dev, https://doc.qt.io/qt-6.8/qwebsocket.html, https://doc.qt.io/qt-6.8/qsslsocket.html#supportsSsl
- Ablage der Geheimnisse (F1): https://www.freedesktop.org/software/systemd/man/latest/systemd-creds.html

## Kameras und Licht (P15)

Grundlage: Recherche von Lotse «Kamera- und Lichtsteuerung unter Linux» vom 2026-11-15 mit Nachtrag «Probeläufe am Gerät» (nicht im Repo). Am Gerät gemessen und geprüft: Schritt 0 (2026-11-15, Plan `docs/archiv/prompts/P15-kamera.md`, «Ergebnis Schritt 0») und Prüfung a bis c sowie b4 bis b7 (2026-11-16, Bericht `docs/archiv/berichte/P15-bericht.md`); die Messwerte am Gerät haben Vorrang vor den Quellen. Die Quellen der Recherche hat Lotse am 2026-11-15 gelesen. Mit «nicht abgerufen» vermerkt sind Quellen, die laut Bericht oder `docs/09-kamera-dienst.md` im Bau nicht neu geöffnet wurden (kein Netz ausser `127.0.0.1`). Die tragenden Werte sind gegen die Kernel-Header des Studio-PCs (`kd_v4l2`) oder am Gerät geprüft.

- OBSBOT Tiny 2, Erweiterungseinheit, Statusblock, Wecken/Schlafen, KI-Modus (Vorlage, Lizenz EUPL-1.2, kein Code kopiert): https://github.com/cgevans/tiny2, https://raw.githubusercontent.com/cgevans/tiny2/main/src/lib.rs, https://github.com/cgevans/tiny2/issues (Issue #7, `EPROTO`); https://github.com/OpenFoxes/Tiny4Linux, https://github.com/OpenFoxes/Tiny4Linux/blob/main/LICENSE.md
- Schlaf bei Kopf unten (Tiny 2 Lite): https://www.manualslib.com/answers/4463421/obsbot-tiny-2-lite-dedicated-software-functionality.html
- UVC und V4L2 im Kernel: https://docs.kernel.org/userspace-api/media/drivers/uvcvideo.html (`UVCIOC_CTRL_QUERY`, `UVCIOC_CTRL_MAP`), https://docs.kernel.org/6.3/userspace-api/media/v4l/control.html (`power_line_frequency`), https://www.kernel.org/doc/html/latest/userspace-api/media/v4l/ext-ctrls-camera.html (Pan/Tilt absolut, `V4L2_CID_PAN_SPEED`, `V4L2_CID_TILT_SPEED`), https://docs.kernel.org/userspace-api/media/v4l/vidioc-queryctrl.html (`V4L2_CTRL_FLAG_READ_ONLY`), https://www.kernel.org/doc/html/latest/userspace-api/media/v4l/vidioc-g-ctrl.html (`__s32 value`); Minimum der Speed-Werte: https://lkml.iu.edu/2511.2/02322.html, https://lkml.iu.edu/2512.1/00400.html (alle nicht abgerufen)
- cameractrls (Umfang, `cameractrlsd`, LGPL-3.0-or-later): https://github.com/soyersoyer/cameractrls
- OBS schreibt beim Start keine Kamerawerte: https://raw.githubusercontent.com/obsproject/obs-studio/master/plugins/linux-v4l2/v4l2-input.c, https://raw.githubusercontent.com/obsproject/obs-studio/master/plugins/linux-v4l2/v4l2-controls.c
- Elgato Key Light (Bereiche, stiller Fehler, `Content-Length`): https://apihandyman.io/hacking-elgato-key-light-with-postman/
- firewalld (reiche Regeln, Zone einer Schnittstelle): https://firewalld.org/documentation/man-pages/firewalld.richlanguage.html, https://firewalld.org/documentation/man-pages/firewall-cmd.html; `ip route get`: https://man7.org/linux/man-pages/man8/ip-route.8.html (nicht abgerufen)
- systemd-Benutzerdienst: https://www.freedesktop.org/software/systemd/man/latest/systemd.service.html, https://www.freedesktop.org/software/systemd/man/latest/systemd.special.html (`default.target`) (nicht abgerufen)
- Python: https://docs.python.org/3/library/http.server.html, https://docs.python.org/3/library/threading.html#lock-objects (Reihenfolge der Wartenden nicht festgelegt, Punkt 129) (nicht abgerufen)
- Server-Sent Events: https://html.spec.whatwg.org/multipage/server-sent-events.html (nicht abgerufen)
- Qt im Reiter «Kameras» und im Kamera-Client: https://doc.qt.io/qt-6/qabstractspinbox.html#specialValueText-prop, https://doc.qt.io/qt-6/qabstractslider.html#sliderDown-prop, https://doc.qt.io/qt-6/qwidget.html#customContextMenuRequested, https://doc.qt.io/qt-6/qsizepolicy.html#setRetainSizeWhenHidden, https://doc.qt.io/qt-6.8/qfontmetrics.html#elidedText, https://doc.qt.io/qt-6.8/qstyle.html#drawItemText, https://doc.qt.io/qt-6.8/qwidget.html#minimumSizeHint-prop, https://doc.qt.io/qt-6.8/qnetworkrequest.html#setTransferTimeout (genannt in den Berichten e2, e3 und f2a; ob dort abgerufen, vermerkt nur e3: nicht neu abgerufen)

## Chat und Hintergrund (P16)

Grundlage: Recherche von Lotse ohne Netz `build/vorlage-p16/recherche-apis.md` (nicht im Repo; Werte dort mit [belegt], [Wissen], [unsicher] gekennzeichnet) und die Kommentare im Code. **Beim Bau mit keinem Netz nicht abgerufen**; wo der Code Werte als `[Wissen]` führt, sind sie vor der ersten echten Anmeldung an der Quelle zu prüfen (Punkte 144 und 145).

- Twitch, Kanalpunkte (Helix, `src/twitch/helixrewards.h`): https://dev.twitch.tv/docs/api/reference/#create-custom-rewards, https://dev.twitch.tv/docs/api/reference/#get-custom-reward, https://dev.twitch.tv/docs/api/reference/#update-custom-reward, https://dev.twitch.tv/docs/api/reference/#get-custom-reward-redemption, https://dev.twitch.tv/docs/api/reference/#update-redemption-status
- Twitch, Chat-Abos von A1 (gelöschte Nachrichten, Bann/Timeout, «Chat leeren»): https://dev.twitch.tv/docs/eventsub/eventsub-subscription-types/ (Seite umgezogen, siehe «Twitch und Chat-Bot» oben); Quellen im Kommentar von `src/twitch/eventsub*`
- Google, Anmeldung (Loopback mit PKCE, Tausch, Erneuern, Widerrufen): https://developers.google.com/identity/protocols/oauth2/native-app, https://developers.google.com/youtube/v3/guides/auth/installed-apps, https://developers.google.com/identity/protocols/oauth2 (Refresh-Token im Status «Testing» 7 Tage), Gerätecode (nicht genommen): https://developers.google.com/identity/protocols/oauth2/limited-input-device#allowedscopes; RFC 7636 (PKCE) https://datatracker.ietf.org/doc/html/rfc7636, RFC 8252, Abschnitt 7.3 (Loopback) https://datatracker.ietf.org/doc/html/rfc8252#section-7.3
- YouTube Data API: https://developers.google.com/youtube/v3/docs/channels/list, https://developers.google.com/youtube/v3/live/docs/liveBroadcasts/list, https://developers.google.com/youtube/v3/live/docs/liveChatMessages/list, https://developers.google.com/youtube/v3/live/docs/liveChatMessages, https://developers.google.com/youtube/v3/live/docs/liveChatMessages/streamList (nicht gebaut), https://developers.google.com/youtube/data/live/streaming-live-chat, https://developers.google.com/youtube/v3/docs/errors
- YouTube Kontingent: https://developers.google.com/youtube/v3/determine_quota_cost (`liveChatMessages.list` 5 Einheiten, Standard 10 000 je Tag [belegt]; übrige Kosten [Wissen]), https://developers.google.com/youtube/v3/getting-started#quota
- Farben (OKLab, OKLCH, Beschneiden): https://bottosson.github.io/posts/oklab/, https://www.w3.org/TR/css-color-4/, https://www.w3.org/TR/css-images-4/
- Mischmodi und Zeichnen: https://www.w3.org/TR/compositing-1/ (CSS), https://doc.qt.io/qt-6/qpainter.html#CompositionMode-enum (Qt), https://www.w3.org/TR/css-images-3/#linear-gradients, https://www.w3.org/TR/css-backgrounds-3/#background-size, https://html.spec.whatwg.org/multipage/canvas.html#shadows (Canvas)
- Bilder des Nutzers: PNG https://www.w3.org/TR/png-3/, JPEG ITU-T T.81 https://www.w3.org/Graphics/JPEG/itu-t81.pdf
- GIFs: `docs/archiv/recherchen/2026-11-16-twitch-gif.md`
- Qt: https://doc.qt.io/qt-6.8/qsavefile.html, https://doc.qt.io/qt-6.8/qt.html#DateFormat-enum (`farbwahl.json`)

## Durchlauf und Farbfläche (P17)

Grundlage: Plan `docs/archiv/prompts/P17-overlays-erweitert.md`, Abschnitt «Quellen», und die Kommentare im Code. Beim Bau mit keinem Netz nicht abgerufen; wo nichts anderes steht, sind die Seiten vor dem ersten Einsatz zu lesen (Regel 4).

- Twitch, Belohnung pausieren (`is_paused` im Update Custom Reward, `src/twitch/helixrewards.h`, B2): https://twurple.js.org/reference/api/interfaces/HelixUpdateCustomRewardData.html und https://cdn.jsdelivr.net/npm/twitch-api-types@0.8.0/api/channel-points.d.ts (von Lotse am 2026-12-02 geprüft); die offizielle Seite https://dev.twitch.tv/docs/api/reference/#update-custom-reward nicht im Wortlaut gelesen (Punkt 154)
- Canvas (Zeichner der Seite, `web/farbflaeche.js`): `filter` https://html.spec.whatwg.org/multipage/canvas.html#dom-context-2d-filter, Radialverlauf https://html.spec.whatwg.org/multipage/canvas.html#dom-context-2d-createradialgradient
- Qt (Zeichner im Editor, `src/render/colorarearenderer.cpp`): `QRadialGradient` https://doc.qt.io/qt-6/qradialgradient.html, `QPainterPath` (`addRoundedRect`, gerade-ungerade-Füllung) https://doc.qt.io/qt-6/qpainterpath.html
- Farben (Abstand der Stufen, Farbe des Reglers): OKLab https://bottosson.github.io/posts/oklab/, https://www.w3.org/TR/css-color-4/#ok-lab
- Animation der Seite: `requestAnimationFrame` https://html.spec.whatwg.org/multipage/imagebitmap-and-animations.html#dom-animationframeprovider-requestanimationframe

## Qt (Bau ab P03)

Abgerufen in P04 (2026-11-02):

- QStandardPaths (AppDataLocation unter Linux `~/.local/share/<APPNAME>`): https://doc.qt.io/qt-6.8/qstandardpaths.html
- QSaveFile (atomares Speichern über `commit()`): https://doc.qt.io/qt-6.8/qsavefile.html
- QRandomGenerator::system() (Zufallsquelle des Betriebssystems, kryptografisch sicher unter Linux): https://doc.qt.io/qt-6.8/qrandomgenerator.html

Genannt in P05 (2026-11-02, nicht abgerufen, siehe Bericht P05):

- Qt Style Sheets, Referenz: https://doc.qt.io/qt-6.8/stylesheet-reference.html
- QMainWindow (saveState/restoreState, Docks): https://doc.qt.io/qt-6.8/qmainwindow.html
- QWidget::grab: https://doc.qt.io/qt-6.8/qwidget.html#grab
- PNG, IHDR-Block: https://www.w3.org/TR/png-3/#11IHDR

Abgerufen in P06 (2026-11-02):

- OBS Studio, Design «Yami» und Standardwerte, Commit `65c320b46e1af5c7a555161aea6182cdf7a8c524`: https://github.com/obsproject/obs-studio (`frontend/data/themes/Yami.obt`, `frontend/OBSApp.cpp` Zeile 420, Lizenz `COPYING`, GPL Version 2)
- Open Sans 3.003, Commit `bd7e37632246368c60fdcbd374dbf9bad11969b6`: https://github.com/googlefonts/opensans (Lizenz `OFL.txt`, SIL Open Font License 1.1)
- Qt 6.8.2, `qstylesheetstyle.cpp`: https://raw.githubusercontent.com/qt/qtbase/v6.8.2/src/widgets/styles/qstylesheetstyle.cpp

Abgerufen in P07 (2026-11-02):

- QLocalServer, QLocalSocket (Unix-Socket, `UserAccessOption`, `removeServer`): https://doc.qt.io/qt-6.8/qlocalserver.html, https://doc.qt.io/qt-6.8/qlocalsocket.html
- Qt 6.8.2, `qlocalsocket_unix.cpp` (Fehler vor Zustandswechsel, Fehlertexte): https://code.qt.io/cgit/qt/qtbase.git/tree/src/network/socket/qlocalsocket_unix.cpp?h=v6.8.2
- QLockFile (`setStaleLockTime`): https://doc.qt.io/qt-6.8/qlockfile.html
- unix(7) (Länge des Socket-Pfads): https://man7.org/linux/man-pages/man7/unix.7.html
- proc_stat(5), proc_meminfo(5), proc_pid_net(5): https://man7.org/linux/man-pages/man5/proc_stat.5.html, https://man7.org/linux/man-pages/man5/proc_meminfo.5.html, https://man7.org/linux/man-pages/man5/proc_pid_net.5.html
- `RTF_UP` aus `/usr/include/linux/route.h` (Paket linux-libc-dev 6.12.113-1, lokal gelesen)
- systemd: systemd.service(5), systemd.unit(5), systemctl(1), sd_notify(3), systemd-system.conf(5), D-Bus-Eigenschaften der Einheiten: https://www.freedesktop.org/software/systemd/man/latest/systemd.service.html, https://www.freedesktop.org/software/systemd/man/latest/systemd.unit.html, https://www.freedesktop.org/software/systemd/man/latest/systemctl.html, https://www.freedesktop.org/software/systemd/man/latest/sd_notify.html, https://www.freedesktop.org/software/systemd/man/latest/systemd-system.conf.html, https://www.freedesktop.org/software/systemd/man/latest/org.freedesktop.systemd1.html
- NDI-Markenhinweis: https://docs.ndi.video/docs/sdk/licensing

Abgerufen in P08 (2026-11-02 und 2026-11-03):

- Be Vietnam Pro 1.002 im Repo google/fonts, Commit `c13390277dfb1fcc7415d84ef7ef9cfc1e52f8c1`: https://github.com/google/fonts/tree/c13390277dfb1fcc7415d84ef7ef9cfc1e52f8c1/ofl/bevietnampro (Dateien über https://raw.githubusercontent.com/google/fonts/c13390277dfb1fcc7415d84ef7ef9cfc1e52f8c1/ofl/bevietnampro/, Lizenz `OFL.txt`, SIL Open Font License 1.1, Verweis in der Datei: https://scripts.sil.org/OFL); Projekt der Schrift: https://github.com/bettergui/BeVietnamPro
- fontconfig, Muster und Ausgabeformat von fc-list/fc-query: https://www.freedesktop.org/software/fontconfig/fontconfig-user.html; Umrechnung des Gewichts (FcWeightToOpenType): https://gitlab.freedesktop.org/fontconfig/fontconfig/-/blob/2.15.0/src/fcweight.c
- QAbstractItemView (DragDropMode, DropIndicatorPosition): https://doc.qt.io/qt-6.8/qabstractitemview.html
- QAbstractSpinBox::keyboardTracking: https://doc.qt.io/qt-6.8/qabstractspinbox.html#keyboardTracking-prop
- Qt::TimerType (Genauigkeit von CoarseTimer, ±5 %): https://doc.qt.io/qt-6.8/qt.html#TimerType-enum
- QStatusBar::showMessage: https://doc.qt.io/qt-6.8/qstatusbar.html#showMessage
- QProcess: https://doc.qt.io/qt-6.8/qprocess.html
- Qt Test: https://doc.qt.io/qt-6.8/qttest-index.html

Abgerufen in P09 (2026-11-03):

- OBS Studio, Quellcode Commit `65c320b46e1af5c7a555161aea6182cdf7a8c524` (Skalieren, Seitenverhältnis, Drehen, Zeiger, Pfeiltasten): https://github.com/obsproject/obs-studio/blob/65c320b46e1af5c7a555161aea6182cdf7a8c524/frontend/widgets/OBSBasicPreview.cpp, https://github.com/obsproject/obs-studio/blob/65c320b46e1af5c7a555161aea6182cdf7a8c524/frontend/OBSBasic.cpp
- Qt 6.8.2 Quellcode (Fläche links im Baum, Übersetzungsdateien): https://github.com/qt/qtbase/blob/v6.8.2/src/widgets/itemviews/qtreeview.cpp, https://github.com/qt/qtbase/blob/v6.8.2/src/widgets/styles/qstylesheetstyle.cpp, https://github.com/qt/qtbase/blob/v6.8.2/src/corelib/kernel/qtranslator.cpp
- Qt 6.8: QTranslator::load https://doc.qt.io/qt-6.8/qtranslator.html#load-2, QFont::setVariableAxis https://doc.qt.io/qt-6.8/qfont.html#setVariableAxis, QFontDatabase::addApplicationFont https://doc.qt.io/qt-6.8/qfontdatabase.html#addApplicationFont, QRawFont https://doc.qt.io/qt-6.8/qrawfont.html, QImage::Format https://doc.qt.io/qt-6.8/qimage.html#Format-enum, QPainter https://doc.qt.io/qt-6.8/qpainter.html, QThreadPool::start https://doc.qt.io/qt-6.8/qthreadpool.html#start-1, QMetaObject::invokeMethod https://doc.qt.io/qt-6.8/qmetaobject.html#invokeMethod-5, QMainWindow::setMenuWidget https://doc.qt.io/qt-6.8/qmainwindow.html#setMenuWidget, QWidget::grab https://doc.qt.io/qt-6.8/qwidget.html#grab, QSaveFile https://doc.qt.io/qt-6.8/qsavefile.html
- FFmpeg 7.1 (Paket 7.1.5-0+deb13u1): Dekodieren https://ffmpeg.org/doxygen/7.1/group__lavc__decoding.html, Lesen und Springen https://ffmpeg.org/doxygen/7.1/group__lavf__decoding.html, AVFrame https://ffmpeg.org/doxygen/7.1/structAVFrame.html, libswscale https://ffmpeg.org/doxygen/7.1/group__libsws.html, Pixelformate https://ffmpeg.org/doxygen/7.1/pixdesc_8h.html, Matroska `alpha_mode` https://ffmpeg.org/doxygen/7.1/matroskadec_8c_source.html, VP9-Alpha nur mit libvpx-vp9 https://trac.ffmpeg.org/ticket/8344
- OpenType: Tabelle `fvar` https://learn.microsoft.com/en-us/typography/opentype/spec/fvar, Aufbau der Datei https://learn.microsoft.com/en-us/typography/opentype/spec/otff
- Urbanist[wght] (Testschrift, SIL Open Font License 1.1) im Repo google/fonts, Commit `c13390277dfb1fcc7415d84ef7ef9cfc1e52f8c1`: https://github.com/google/fonts/tree/c13390277dfb1fcc7415d84ef7ef9cfc1e52f8c1/ofl/urbanist
- std::condition_variable: https://en.cppreference.com/w/cpp/thread/condition_variable/wait
- sysstat (pidstat, mpstat) 12.7.5: https://sysstat.github.io/

Abgerufen in P09b (2026-11-03):

- OBS Studio, Quellcode Commit `65c320b46e1af5c7a555161aea6182cdf7a8c524` (Menü «Transformieren», Spiegeln durch Ziehen, Seitenverhältnis der Quelle): https://github.com/obsproject/obs-studio/blob/65c320b46e1af5c7a555161aea6182cdf7a8c524/frontend/widgets/OBSBasic_SceneItems.cpp, https://github.com/obsproject/obs-studio/blob/65c320b46e1af5c7a555161aea6182cdf7a8c524/frontend/widgets/OBSBasic_Scenes.cpp, https://github.com/obsproject/obs-studio/blob/65c320b46e1af5c7a555161aea6182cdf7a8c524/frontend/widgets/OBSBasic_Clipboard.cpp, https://github.com/obsproject/obs-studio/blob/65c320b46e1af5c7a555161aea6182cdf7a8c524/frontend/forms/OBSBasic.ui, https://github.com/obsproject/obs-studio/blob/65c320b46e1af5c7a555161aea6182cdf7a8c524/frontend/data/locale/de-DE.ini, https://github.com/obsproject/obs-studio/blob/65c320b46e1af5c7a555161aea6182cdf7a8c524/libobs/obs-scene.c
- EXIF 2.32 (CIPA DC-008-2019), Tag Orientation: https://www.cipa.jp/std/documents/e/DC-X008-Translation-2019-E.pdf
- PNG Third Edition, Chunk `eXIf`: https://www.w3.org/TR/png-3/
- CSS `image-orientation`: https://developer.mozilla.org/en-US/docs/Web/CSS/image-orientation
- Chromium, `eXIf` in PNG: https://chromium.googlesource.com/chromium/src/+/694d9d3a5cc2bc5fa8b36a5dd11b55d437555ca6
- Qt 6.8: QImageReader::setAutoTransform https://doc.qt.io/qt-6.8/qimagereader.html#setAutoTransform, eigenes Layout https://doc.qt.io/qt-6.8/layout.html#how-to-write-a-custom-layout-manager

Weitere Qt-Quellen je Baustein: `docs/archiv/berichte/`.
