# Kafel – dokumentacja dla programistów

## Architektura

Jeden proces: C++ (Qt 6) + QML, oparty o **Qt Wayland Compositor**. Domyślnie Kafel sam steruje kartą graficzną
i wejściem (tryb KMS), bez kompozytora pod spodem. Komentarze w kodzie i komunikaty są po polsku.

### Rdzeń

| Plik | Rola |
|---|---|
| `src/main.cpp` | start, opcje wiersza poleceń (`--quit`, `--init-config`, `--restore-shared-appearance`…), rejestracja usług dla QML, koniec sesji (SIGTERM → `endSession` ze strażnikiem) |
| `src/kms/` | tryb KMS: `seat.*` (libseat/logind; otwarcie karty w Qt przekierowane do libseat), `kmsinput.*` (libinput: klawiatura z xkb, mysz, dotyk, rysik, gesty gładzika, przełączanie konsol; przy kilku ekranach okno z wciśniętym przyciskiem dostaje ruch do puszczenia, kliknięcie przenosi fokus klawiatury na okno ekranu, dotyk i rysik – na panel wbudowany), `kmsoutputs.*` (tryby wyjścia), `kmsintegration.cpp` (wybór karty, `KAFEL_KMS_CARD`; konfiguracja eglfs: układ ekranów `display.order/primary/off/heads` z `system.json`, podłączanie w trakcie pracy `QT_QPA_EGLFS_HOTPLUG_ENABLED`; nazwy wyjść jak w Qt – `eDP1`, `HDMI1`, bez myślnika z jądra) |
| `src/kms/kmsplugin.cpp` | integracja eglfs **kafel_kms** (`QT_QPA_EGLFS_INTEGRATION`, statyczna wtyczka w pliku `kafel`, `Q_IMPORT_PLUGIN`): eglfs_kms z GBM z Qt, ale ekran (`KafelKmsScreen`) zgłasza zakończenie page flip – numer i czas vblank od sterownika (`Kms::setPageFlipHandler`, wątek czytnika zdarzeń DRM). Urządzenie tworzone jak w Qt (wybór karty, podłączanie monitorów, obserwacja konfiguracji) i podmieniane na `KafelKmsDevice` z własnym `createScreen`. Destruktor `QKmsDevice` Qt nie eksportuje – sam symbol podany etykietą asemblera (woła się tylko przy zamykaniu, tryb atomic wyłączony) |
| `src/displays.*`, `qml/ExtraScreen.qml` | kilka ekranów: model ekranów poza głównym (zmiany wierszami – okna pozostałych ekranów zostają), `Main.qml` tworzy dla każdego `WaylandOutput` z oknem `ExtraScreen` (tapeta, warstwa okien, zasłona blokady); okno pokazywane dopiero na swoim ekranie (eglfs: jedno okno OpenGL na ekran); konteksty GL współdzielone (`AA_ShareOpenGLContexts`) |
| `src/dmabuf/` | wtyczka `kafel-dmabuf`: bufory GPU programów przez `zwp_linux_dmabuf_v1` v4 (import EGLImage bez kopiowania); wideo YUV (NV12, P010, YUV420/444…) – płaszczyzny jako osobne tekstury i własny shader YUV→RGB (`kafelyuv.*`, macierz BT.601/709/2020, zakres pełny/ograniczony; konwerter i FBO osobno dla każdego kontekstu GL – ekrany rysują w osobnych wątkach); przestrzeń barw od programu przez własny `wp_color_representation_v1` (XML w `protocols/`) |
| `src/pixel/` | wtyczka `kafel-pixel`: `wp_single_pixel_buffer_manager_v1` (bufor 1×1 w jednym kolorze, rozciągany przez `wp_viewporter` – tło i pasy w odtwarzaczach). Integracja buforów Qt (`QT_WAYLAND_HARDWARE_INTEGRATION`: `kafel-dmabuf;kafel-pixel;wayland-egl` – wayland-egl na końcu, bo przyjmuje każdy nieznany bufor): tekstura GL 1×1 z premnożoną alfą, `QImage` 1×1 dla zrzutów. Qt rysuje bufory spoza `wl_shm` tylko przez OpenGL, więc przy Qt Quick programowym globalu nie ma. Kod protokołu z `wayland-scanner` (C) – `qtwaylandscanner` generuje tu kolizję nazw (argument `r`) |
| `src/globalversion.cpp` | podniesienie wersji globali Qt (`xdg_wm_base` 2/3, `wl_output` 4 z `name`/`description` przed pierwszym `done` – xwayland-satellite; `wl_seat` 5 i `wl_data_device_manager` 3 – foot; `wl_data_source`/`device`/`offer` w wersji menedżera programu – Qt tworzy je zawsze w 1) |
| `src/protocolcompat.*` | brakujące zachowanie rdzenia (rejestrator protokołu): `wl_pointer.frame` po każdej grupie zdarzeń wskaźnika dla v5 (kolejką Qt po bieżącej obsłudze wejścia, bez podwójnych), negocjacja akcji przeciągania v3 (`source_actions` przed `enter`, `action` po `set_actions`, `dnd_drop_performed`, `dnd_finished`) |
| `src/wm/dragdrop.*` | cel przeciągania między programami: Qt szuka go `pickClickableItem` (tylko bezpośrednie dzieci okna) – nie znajdował okien Kafla; na czas przeciągania własne szukanie powierzchni w głąb po z (gałęzie bez powierzchni pomijane) i `QWaylandDrag::dragMove` |
| `src/securitycontext.*` | `wp_security_context_manager_v1` (Flatpak 1.15+): gniazdo piaskownicy (nieblokujące – accept), połączenia oznaczone jako piaskownica do zamknięcia `close_fd`; `wl_display_set_global_filter` chowa przed nimi `ext_data_control`, `zwlr_screencopy`, menedżer piaskownic |
| `src/xwayland.*` | programy X11: rezerwacja ekranu `:N`, `xwayland-satellite` uruchamiany na żądanie |
| `src/portal/` | udostępnianie ekranu: własny backend portalu `org.freedesktop.impl.portal.ScreenCast` (v5) pod nazwą `org.freedesktop.impl.portal.desktop.kafel` (`screencastportal.*`, plik `data/kafel.portal`), wybór ekranu/okna w powłoce, klatki z kompozytora (`framegrabber.*`: odczyt bufora okna w wątku renderowania; okno – tekstura warstwy powierzchni, więc bez okien na wierzchu; tryb programowy – zrzut sceny), strumień PipeWire BGRx w pamięci współdzielonej (`pipewirestream.*`); tryby kursora: ukryty i wrysowany w obraz (`cursor_mode=2` – Discord prosi tylko o ten; kursor z motywu, `src/cursortheme.*`) |
| `src/screencast.*` | serwer `wlr-screencopy` tylko dla narzędzi spoza portalu (grim…), po włączeniu w Ustawieniach; zgoda na każdą sesję |
| `src/osk.*`, `qml/OnScreenKeyboard.qml` | klawiatura ekranowa: tryb tabletu z przełącznika libinput (`SW_TABLET_MODE`, `KmsInput`), ekran dotykowy, pole tekstowe programu = włączony text-input (v3/v2) na powierzchni z fokusem; tekst przez `sendFullKeyEvent` bez kodu klawisza (Qt wysyła `commit_string` – każdy znak, także „ą”), bez text-input – klawisze układu; Backspace/Enter/strzałki z kodem klawisza; pola powłoki (hasło blokady, Uruchom) – wprost do `TextInput`; pokazywanie: tryb tabletu albo pole dotknięte palcem |
| przesuwanie nad klawiaturą | `ShellWindow.oskPan`: obszar roboczy okien nie maleje (okna zachowują rozmiar), warstwa okien ekranu głównego przesuwa się w górę tak, by kursor pola (`Qt.inputMethod.cursorRectangle`) był nad klawiaturą z uchwytem; prostokąt wysłany przy innym rozmiarze okna uznajemy za nieaktualny (Qt w programie nie ponawia go po maksymalizacji) – wtedy przesunięcie o całą klawiaturę; uchwyt (`oskHandle`) przesuwa ręcznie; panele powłoki w `visibleArea` |
| `src/clipboard.*` | schowek (przejęcie – `overrideSelection` – tylko gdy program z fokusem ma `wl_data_device`: Qt wysyła mu ofertę bez sprawdzenia i wywracał się przy programie bez schowka): `KafelCompositor` (WaylandCompositor z `retainedSelection`) odczytuje każdy skopiowany schowek i przejmuje go (`overrideSelection`, jak Klipper) – wklejanie po zamknięciu programu; Qt oferuje przejęty schowek tylko oknu z fokusem w chwili przejęcia, więc przy zmianie fokusu oferujemy go ponownie; `set_selection` programu widać od razu przez rejestrator protokołu libwayland (bez nadpisywania świeżego schowka); historia Super+V w pamięci, bez `x-kde-passwordManagerHint=secret`; wklejanie `sendFullKeyEvent` (modyfikatory) i przywrócenie stanu |
| `src/nightlight.*` | światło nocne: harmonogram (przez północ, 20-minutowe przejścia), przełącznik z zasobnika do najbliższej zmiany harmonogramu, temperatura barwowa → mnożniki kanałów; krzywe gamma przez DRM (`Kms::setGamma`: eglfs i tryb programowy), neutralne przy zmianie konsoli i na końcu sesji, ponownie po powrocie |
| `src/autostart.*` | programy startowe XDG (wspólne dla Kafla i Ustawień): lista bez wpisów innych pulpitów i niezainstalowanych; wyłączenie tylko w Kaflu = kopia w `~/.config/autostart` z `NotShowIn=Kafel` (Plasma dalej je uruchamia), włączenie usuwa zbędną kopię; Kafel pomija xwaylandvideobridge bez XWaylanda |
| `src/launcher.*` | uruchamianie programów, środowisko aktywacji D-Bus/systemd (z przywróceniem, nie obok innej sesji), `graphical-session.target` przez `kafel-session.target`, prywatna magistrala D-Bus obok innej sesji, autostart XDG, zasilanie |
| `src/keyfilter.*` | skróty globalne przed programami (Super, Alt+Tab, Ctrl+Alt+Backspace…), śledzenie wskaźnika i dotyku dla okien z własną dekoracją, Caps Lock |
| `src/gestures.*` | gesty od krawędzi i wielopalcowe (ekran dotykowy, gładzik) |

### Zarządzanie oknami

| Plik | Rola |
|---|---|
| `qml/WindowChrome.qml` | okno: jawny stan (normal / maximized / tiled / fullscreen + zapamiętana geometria normalna), ramka i pasek tytułu, jedno przesuwanie i jedna zmiana rozmiaru dla okien z ramką Kafla i z własną dekoracją (GTK), przerywanie przeciągania, dialogi (rodzic, modalność); powierzchnia to zwykły `WaylandQuickItem` – bez wbudowanej integracji Qt, która była drugim menedżerem okien |
| `src/wm/windowgeometry.*` | geometria bez stanu: rozmieszczanie, strefy przyciągania, zmiana rozmiaru z kotwicą i limitami programu, utrzymanie na ekranie, menu wg `xdg_positioner` – testy `tests/tst_windowgeometry.cpp` |
| `src/wm/popupgrab.*`, `qml/PopupItem.qml` | menu programów: położenie w obszarze roboczym, `xdg_popup.reposition` (v3), grab klawiatury, zamykanie kliknięciem obok |
| `qml/ShellWindow.qml` | warstwy powłoki, fokus i aktywacja, pulpity wirtualne, menu, panele zasobnika, okna dialogowe, skróty; ekrany (`hosts`: okno powłoki + `ExtraScreen`), nowe okno na ekranie z kursorem, `moveToHost` (Super+Shift+←/→, menu okna, odłączenie monitora) |
| tryb tabletu | `ShellWindow.tabletMode` (`SystemConfig.tabletMode` auto/on/off, auto = przełącznik `SW_TABLET_MODE` z `Osk.tabletMode`), widoczne tylko okno główne `tabletFront` z dialogami; `WindowChrome.tabletManaged`: maksymalizacja (tryb sprzed tabletu w `tabletPrevMode`, wraca po wyłączeniu), prośby o zwykły rozmiar i przesuwanie zablokowane, okno o stałym rozmiarze na środku; `qml/WindowList.qml` – lista okien z miniaturami (`updateThumbnail` aktywnego okna co 2,5 s i przy przełączeniu); brak okien – ekran Start |
| koniec sesji | `qml/SessionEnd.qml`: `ShellWindow.powerAction` → `sendClose` do każdego okna głównego, karta z pozostałymi po 0,8 s (nie zabiera klawiatury), po zamknięciu ostatniego do 1,5 s na zakończenie procesów, potem `Launcher.power` (logind przez D-Bus; odmowa → dymek). Ekran blokady: pytanie bez nazw programów, potem najwyżej 5 s. Ctrl+Alt+Backspace, `--quit` i SIGTERM – od razu |
| słaba bateria | `qml/BatteryWatch.qml`: 15% – dymek (raz na rozładowanie, także przy „Nie przeszkadzaj”), 5% – okno, 60 s odliczania i `suspend` (`SystemConfig.criticalSleep`, tylko w sesji i na aktywnej konsoli; po wybudzeniu od nowa). `SysStatus.discharging` = sterownik mówi „Discharging”; kilka baterii liczonych razem, błąd odczytu nie zmienia stanu. UPower działa dopiero przy ok. 2% |
| mysz, gładzik, klawiatura | `SystemConfig.mouse` / `touchpad` (pola i zakresy: `normalizePointer`) → `KmsInput::configurePointer` na każdym urządzeniu libinput, od razu; szybkość przewijania i reszty zaokrągleń w `handleScroll` (krok 12, bo Qt wysyła programom kąt / 12 jako liczbę całkowitą). Powtarzanie: `KmsInput` we własnych polach, programy przez `KafelCompositor::setKeyRepeat` (działającym `ProtocolCompat::sendRepeatInfo`). Caps Lock: opcja xkb w `keyboardOptions()` |
| data i czas | `src/timedate.*` (Kafel i Ustawienia): strefa, NTP i czas przez `org.freedesktop.timedate1`; `clockChanged` po skoku zegara (timerfd z `TFD_TIMER_CANCEL_ON_SET`) i zmianie strefy – `MinuteClock` woła wtedy `Date.timeZoneUpdated()`, bo silnik JS pamięta przesunięcie. Format: `SystemConfig.clock` → `timeFormat` / `barTimeFormat` / `dateFormat` (nowe zegary powłoki mają ich używać) |
| hasło administratora | `src/polkitagent.*`: agent polkit na magistrali systemowej (przyjmuje wywołania tylko od polkitd), kolejka próśb, trzy próby. Hasło sprawdza `polkit-agent-helper-1` (gniazdo systemd albo setuid), Kafel go nie ocenia. Okno: `qml/AuthDialog.qml`; `ownsKeyboard()` decyduje, czy klawiatura należy do niego – nowe okna i kliknięcia jej nie zabiorą, a ekran blokady ma pierwszeństwo. Gdy rejestracja się nie uda, rusza agent innego środowiska (`Launcher::startForeignPolkitAgent`) |
| pendrive'y i dyski | `src/disks.*`: UDisks2 przez D-Bus; po każdym sygnale pełny odczyt obiektów i porównanie z poprzednim. Dyski wbudowane (`HintSystem`) pomijane. Montowanie samo tylko w prawdziwej sesji i nie przy zablokowanym ekranie (`paused`). Wysuwanie: Unmount → Lock → PowerOff albo Eject; zajęty nośnik – nazwy programów z `/proc`. `qml/DiskPrompt.qml`: dymki i hasło nośnika; panel `disks` w `TrayFlyout.qml`. Ustawienie `media.autoMount` |
| Bluetooth | `src/bluetooth.*`, wprost na `org.bluez`. `Bluetooth` – strona Ustawień: szukanie, parowanie, łączenie, widoczność, zdejmowanie blokady rfkill. `BluetoothAgent` – agent domyślny w powłoce (tylko prawdziwa sesja), przyjmuje wywołania tylko od bluetoothd, przy zablokowanym ekranie odmawia; po zgodzie oznacza urządzenie jako zaufane. Okno: `qml/PairingDialog.qml` – Enter nie potwierdza, bo prośba może przyjść z zewnątrz w trakcie pisania |
| sieć | `src/network.*`, wprost na `org.freedesktop.NetworkManager`, wspólne dla Ustawień i panelu na pasku (VPN). Hasła zapisuje NetworkManager, nie ma agenta haseł: przy braku hasła Ustawienia pytają i zapisują je w połączeniu. Certyfikaty 802.1X idą w całości, nie jako ścieżka. Nieudana nowa sieć jest usuwana. Zapis zmienia tylko to, co zmieniono w formularzu. `nmcli` potrzebne tylko do importu `.ovpn` i wskaźnika w zasobniku |
| `src/sessionevents.*` | sygnały logind (Lock, PrepareForSleep) i blokada `delay` na uśpienie: puszczana po trzech klatkach każdego ekranu od zablokowania (najpóźniej po 2 s, gdy ekran nie rysuje), brana od nowa po wybudzeniu |
| `qml/WindowChrome.qml` – ekrany | `host` = ekran okna (rodzic wizualny: jego `windowLayer`; właścicielem QObject zostaje warstwa ekranu głównego, więc okno przeżywa odłączenie monitora), `output` powierzchni = wyjście ekranu (wywołania frame, `wl_surface.enter`), `transferTo` (przeliczenie położenia, nowy rozmiar trybu), `followPointer` – przeciąganie przez granicę ekranów przechodzi na śledzenie wskaźnika powłoki |

### Powłoka

| Plik | Rola |
|---|---|
| `qml/StartScreen.qml`, `qml/Tile.qml`, `qml/LiveTile.qml`, `qml/AllApps.qml`, `qml/AppBar.qml` | ekran Start, kafelki i żywe kafelki, lista aplikacji, pasek poleceń; własna skala Start (`display.startScale`, 0 = jak reszta): w `ShellWindow` rozmiar logiczny ekranu / k i `Scale` k, gdzie k = skala Start / skala powłoki – zmiana od razu, bez ponownego logowania |
| `qml/Taskbar.qml`, `qml/Tray.qml` | pasek zadań i zasobnik |
| `qml/Charms.qml`, `qml/SidePane.qml`, `qml/PersonalizePane.qml` | pasek boczny i panele |
| `qml/LockScreen.qml`, `src/authenticator.*` | ekran blokady (kurtyna + logowanie), PAM w osobnym wątku |
| `qml/KTheme.qml` | paleta jasna/ciemna, akcent, siatka kafelków, czcionki |
| `src/appmodel.*`, `src/startlayout.*` | aplikacje z plików `.desktop` (wyszukiwanie z oceną trafności: początek nazwy, początek słowa, nazwa ogólna, `Keywords`, polecenie, opis; bez polskich znaków; częste użycie rozstrzyga remisy – testy `tests/tst_appsearch.cpp`), układ ekranu Start (`~/.config/kafel/start.json`) |
| `src/search.*` | wyszukiwanie na ekranie Start poza aplikacjami: kalkulator (własny parser, bez eval), pojedyncze ustawienia (tabela w `search.cpp` – nowe opcje Ustawień dopisuje się tam), indeks nazw plików z katalogu domowego w wątku tła (bez inotify; odświeżany przy otwarciu Startu, gdy starszy niż 5 min; premia z `recently-used.xbel`), polecenie z PATH – testy `tests/tst_search.cpp`; wyniki w grupach w `qml/AllApps.qml` |
| `src/media.*`, `qml/MediaTile.qml`, `qml/PhotosTile.qml` | żywe kafelki: odtwarzacze MPRIS (nowe przez `NameOwnerChanged`; klawisze multimediów – `ShellKeys.mediaKeys`, gdy jest odtwarzacz, i wskaźnik `osdKind: "media"`; co gra, okładka, sterowanie – przyciski w `Tile.qml` nad obszarem przeciągania), pokaz zdjęć z folderu Obrazy; lista kafelków do dodania – `StartScreen.liveKinds` |
| `src/idleinhibit.*` | wstrzymywanie automatycznej blokady: serwer `zwp_idle_inhibit_manager_v1` (Firefox, Chromium, mpv – liczy się tylko widoczne okno, ocenia `ShellWindow.idleInhibitors`), usługa `org.freedesktop.ScreenSaver` (Inhibit/UnInhibit z sprzątaniem po zniknięciu programu, Lock, GetActive) i portal `org.freedesktop.impl.portal.Inhibit` (Flatpak) na obiekcie portalu Kafla; lista programów w panelu baterii |
| `src/pointerconstraints.*`, `src/pointerinput.h` | gry i programy 3D: serwery `zwp_pointer_constraints_v1` (zablokowany / zamknięty w oknie wskaźnik, oneshot i persistent, obszar jako prostokąt go obejmujący, podpowiedź położenia po odblokowaniu) i `zwp_relative_pointer_manager_v1` (ruch z przyspieszeniem i surowy z libinput, po nim `wl_pointer.frame`); ograniczenie działa, gdy powierzchnia ma fokus klawiatury i jest pod kursorem, a `allowed` z `Main.qml` (bez Startu, nakładek, Alt+Tab, blokady) – inaczej zdjęte. KMS: `KmsInput::handlePointerMotion` przez `PointerInput::motion` (zablokowany – kursor stoi, program nie dostaje zwykłego ruchu); Kafel w oknie: ruch względny z kolejnych położeń, kursor hosta wraca `QCursor::setPos` |
| `src/tablet.*`, `src/tabletinput.h` | rysik: serwer `zwp_tablet_manager_v2` (tablet, narzędzia: rysik, gumka…; bez padów). Rysik przechodzi przez powłokę jako mysz (`KmsInput::tabletAsMouse`), ale dostarczana od razu (`SynchronousDelivery`) między `TabletInput::begin` i `end` – w tym czasie wskaźnik Kafla (`TabletPointer` z `KafelCompositor::createPointerDevice`) przejmuje ruch i przyciski dla okna programu z `zwp_tablet_seat_v2`: zamiast `wl_pointer` – `end()` wysyła `proximity_in/out`, `motion`, nacisk, nachylenie, `down/up`, przyciski i `frame`. Okno bez rysika i powłoka – mysz jak dotąd. Qt nie dostarcza ruchu bez zmiany położenia: wtedy rysik zostaje nad tym samym oknem (sam nacisk), a po samoczynnym `proximity_out` libinput (rysik bez ruchu ~50 ms) wraca nad zapamiętane okno. Kursor rysika (`set_cursor`) – ta sama ścieżka co `wl_pointer.set_cursor` (`cursorSurfaceRequested`); `ShellWindow.clientUnderCursor`, `CursorShape` bierze program spod rysika |
| `src/presentation.*` | `wp_presentation` (v2): prośba czeka na commit powierzchni (rejestrator protokołu – przed obsługą przez Qt; nowszy commit przed wyświetleniem = `discarded`), synchronizacja sceny okna (`beforeSynchronizing`, wątek renderowania przy wstrzymanym GUI) przypisuje treść widocznych powierzchni do klatki okna, `frameSwapped` – w trybie KMS klatka czeka w kolejce ekranu na page flip (czas i numer vblank z `kafel_kms`, flagi vsync, hw_clock, hw_completion), bez KMS – czas zamiany buforów, bez flag. `presented` z `sync_output` wyjścia okna |
| `src/screenpower.*` | wygaszanie ekranu: w trybie KMS okna ukryte (jak przy zmianie konsoli, `Kms::setBlanked` w `src/kms/kms.cpp`) i DPMS wyłączony (eglfs: `QKmsOutput::setPowerState`; tryb programowy: właściwość DPMS złączy z `softkms.cpp`); pierwsze zdarzenie wejścia tylko budzi (`KmsInput::handle`). Poza KMS – czarna zasłona w powłoce. Kiedy: `ShellWindow` (czas z Ustawień, wstrzymania jak przy blokadzie, ekran blokady – minuta od zablokowania) |
| `src/sysstatus.*`, `src/powerprofiles.*` | bateria, głośność, sieć, jasność; tryb zasilania (API power-profiles-daemon) |
| `src/trayhost.*`, `src/notifications.*` | StatusNotifierItem + dbusmenu, demon `org.freedesktop.Notifications` (akcje: kliknięcie dymka = `default`, do 3 przycisków; przed `ActionInvoked` sygnał `ActivationToken` z tokenem xdg-activation) |
| `src/xdgactivation.*` | `xdg_activation_v1`: token ważny 60 s, jednorazowy; ważny, gdy wydany programowi z fokusem klawiatury albo przez Kafla (`Launcher::start(…, activate)` – Start, Uruchom, pliki: `XDG_ACTIVATION_TOKEN`/`DESKTOP_STARTUP_ID`; powiadomienia). Ważny – `ShellWindow.activationRequested` (okno na wierzch, fokus), inny – `attentionRequested` (`WindowChrome.attention`, przycisk na pasku zadań w kolorze akcentu do aktywacji) |
| `src/shortcutsinhibit.*` | `zwp_keyboard_shortcuts_inhibit_manager_v1`: aktywne, gdy powierzchnia ma fokus klawiatury i `allowed` (bez blokady, Startu, nakładek) – `ShellKeys.shortcutsInhibited`: `KeyFilter` przepuszcza do programu wszystko poza Super+Esc (`RestoreShortcuts` → `suspend()` do ponownego wejścia w okno), Ctrl+Alt+Backspace i klawiszami głośności/jasności/multimediów; zmiana konsoli działa w `KmsInput`; dymek przy pierwszym przejęciu (`announce`) |
| `src/fractionalscale.*`, `WindowChrome.surfaceScale` | `wp_fractional_scale_manager_v1`: `preferred_scale` = `devicePixelRatio` ekranu × 120. Qt rysuje powierzchnię w skali `wl_output.scale / devicePixelRatio` (przy 125 %: 2/1,25 = 1,6 – programy wychodziły w 200 % i poza ramkę), więc `surfaceItem` (i kursor programu) ma odwrotną `scale` – jednostka powierzchni = jednostka powłoki; podpowierzchnie i menu dziedziczą. Bufor 1:1 z pikselami ekranu – `smooth: false` (ostro także w ułamku piksela) |
| `src/cursorshape.*`, `qml/ClientCursor.qml` | kursor programu pod wskaźnikiem – osobno dla każdego programu: kształt po nazwie i własna powierzchnia (`wl_pointer.set_cursor`, `set_cursor` rysika). `WaylandCursorItem` z Qt pokazywał ostatnią prośbę dowolnego programu (Qt nie sprawdza numeru seryjnego ani fokusu) – program w tle, np. GTK po zmianie rozmiaru okna, zostawiał strzałki nad innym oknem; `ClientCursor` pokazuje `CursorShape.surface` programu pod wskaźnikiem (myszą albo rysikiem). Kursor uchwytów zmiany rozmiaru (`shellCursor`) zdejmuje też ruch wskaźnika poza uchwytem (`ShellWindow.checkCursorOwner`). Kształt na oknach powłoki (`ShellKeys.setCursor`) ustawia `applyCursor` przez `Qt.callLater` – po przeliczeniu wiązań (wywołane od razu w `onShellCursorChanged` czytało stare `effectiveCursor`); ustawiony kształt w stanie testów: `applied`. `wp_cursor_shape_manager_v1` (v2): kształt programu pod kursorem → `Qt::CursorShape` (`CursorShape.toQt`), rysuje go kursor powłoki z motywu (`ShellWindow.clientShape`, `effectiveCursor` – też dla udostępniania ekranu); `wl_pointer.set_cursor` przywraca powierzchnię programu. `WaylandCursorItem` liczy „kursor programu” z warunku (`wanted`), nie z `visible` – Qt chowa element przy pustej powierzchni, a ukryty kursor programu pokazywał wtedy strzałkę |
| `src/primaryselection.*` | `zwp_primary_selection_device_manager_v1` (wklejanie środkowym przyciskiem): oferta dla programu z fokusem klawiatury przy zmianie fokusu i nowym zaznaczeniu, dane wprost od źródła przez deskryptor; zaznaczenie znika z programem |
| `src/datacontrol.*` | `ext_data_control_manager_v1` (wl-clipboard 2.2+, cliphist, KDE Connect): urządzenia dostają `ClipboardHistory::current()` (kopia Kafla, także hasła ze znacznikiem menedżera) przy każdej zmianie; dane do rury w osobnym wątku. `set_selection` narzędzia: odczyt wszystkich typów (`SourceReader`, nieblokujące rury, limit 16 MB, 5 s) → `ClipboardHistory::received` (historia, przejęcie) → `cancelled` (wl-copy kończy pracę). Zaznaczenie (primary) – nieobsługiwane, źródło od razu `cancelled`. `wlr-data-control` – brak (XML spoza wayland-protocols) |
| `src/idlenotify.*` | `ext_idle_notifier_v1` (v2): licznik na powiadomienie, `ShellKeys.activity` / `ScreenSaver.activity` → `resumed`; v1 czeka z `idled`, gdy `inhibited` (film na ekranie, `ScreenSaver.Inhibit`), `get_input_idle_notification` – bez względu na wstrzymania |
| `src/systembell.*` | `xdg_system_bell_v1`: najwyżej 5 razy/s; `ShellWindow.bell` – okno w tle `attention`, aktywne – błysk (`WindowChrome.bell`, `bellCount`) |
| `src/toplevelicon.*` | `xdg_toplevel_icon_manager_v1`: rozmiary 24/32/48/64, obrazy wl_shm (ARGB/XRGB, kwadratowe) kopiowane przy `add_buffer`; nazwa z motywu, gdy motyw ją ma, inaczej `toplevel-icon:N` (`iconProviderHook` w `IconProvider`) → `WindowChrome.customIcon`; ikona sprzed powstania okna – `ShellWindow.pendingIcons`. `xdg_toplevel_interface` z `wayland-scanner private-code` (Qt go nie eksportuje) |
| `src/xdgoutputs.h` | `zxdg_output_v1` przez `KafelXdgOutput` (jawnie wyjście i menedżer): `XdgOutputV1` z QML szuka menedżera, zanim kompozytor zarejestruje rozszerzenia, a ekrany z `Instantiator` nie mają go wśród rodziców – niezarejestrowane wyjście = błąd protokołu u programów Qt. Rozmiar logiczny = rozmiar okna powłoki |

### Ustawienia i wygląd

| Plik | Rola |
|---|---|
| `src/settings/*`, `qml/settings/*` | aplikacja **Ustawienia** (`kafel-settings`); polecenia systemowe (pactl, xdg-mime) w tle; strony złożone wyłącznie z komponentów Kafel.Ui, wyszukiwanie stron w nawigacji (`keys` w `SettingsMain.qml`) |
| `qml/ui/*` (moduł **Kafel.Ui**) | własny zestaw komponentów (bez Qt Quick Controls), styl Metro – zasady niżej |
| `src/sysconfig.*` | `~/.config/kafel/system.json` (+ `session.env`): klawiatura, wygląd, akcent, zasilanie; obserwowany na żywo; wygląd stosowany w tle (`applyAppearance`) |
| `src/sharedconfig.*` | wygląd tylko na czas sesji: migawka wspólnych ustawień (gsettings, `gtk-3.0/4.0`, kdeglobals) przy starcie, przywrócenie przy wylogowaniu i po awarii |
| `src/qtstyle/` | styl Qt „Kafel” (nakładka na Fusion), zmiana palety na żywo; podgląd: `kafel-style-demo` |
| `src/distro.*` | różnice dystrybucji: ścieżki programów pomocniczych, PAM, polecenia instalacji |

## Kafel.Ui – zestaw komponentów

Moduł QML `Kafel.Ui` (`qml/ui/`, biblioteka statyczna `kafelui`, w Kaflu i Ustawieniach `Q_IMPORT_QML_PLUGIN(Kafel_UiPlugin)`).
Powłoka ustawia `Style.dark`/`Style.accent` (ShellWindow), a `KTheme` bierze z `Style` kolory paneli – ekran Start, pasek
zadań i ekran blokady zostają na akcencie/tapecie.
Styl Metro: ostre narożniki, płasko, akcent; żadnych gotowych kontrolek Qt.

- **`Style`** – jedyne źródło kolorów (jasny/ciemny), odstępów (siatka 4 px: `s1`…`s7`), rozmiarów, typografii i czasów
  animacji. Aplikacja ustawia tylko `Style.dark` i `Style.accent` (Ustawienia: `Binding` z `SystemConfig`). Kolorów
  i rozmiarów czcionek nie wpisuje się na stronach.
- **Układ strony:** `Page` (tytuł, opis) → `Section` (nagłówek, opis, karta) → `SettingRow` (ikona, tytuł, opis po lewej,
  kontrolka po prawej; `clickable`/`chevron`, `selected`, `below` – treść pod wierszem) albo `CardBlock` (dowolna treść).
  W jednej karcie wszystkie wiersze mają ikonę albo żaden (wyrównanie tekstu). `Section { bare: true }` – bez karty.
- **Wybór:** 2 opcje – `Switch`; 3–4 krótkie – `Segmented`; więcej – `Dropdown`; długie listy z wyszukiwaniem –
  `SelectList` (+ `TextField`); jedna z wielu opisanych opcji – wiersze `SettingRow` z `Radio`.
- **Powłoka:** `MenuList` (menu okna, pulpitu, paska zadań, programu z zasobnika), `Flyout` (panele zasobnika –
  `qml/TrayFlyout.qml`), `Dialog` (zgoda i wybór udostępniania, „nie odpowiada”, Uruchom).
- **Komunikaty:** `InfoBar` (info/success/warning/error, z działaniem); małe etykiety – `Badge`.
- **Ikony:** własne, liniowe, 24×24 w `icons.js` (`Icon { name }`); nowe dopisuje się tam. Katalog wszystkich
  komponentów i ikon: `kafel-settings --page ui`.
- Fokus klawiatury (Tab) pokazuje `FocusRing`; przyciski, przełączniki i listy obsługują Spację/Enter/strzałki.

## Sesja (`data/kafel-session.in`)

- **Tryb KMS (domyślny):** Kafel jest jedynym kompozytorem – rysuje przez Qt `eglfs_kms` (GBM), wejście czyta
  z libinput, sprzęt dostaje od logind przez libseat (bez grup `video`/`input`), obsługuje przełączanie konsol.
  Wewnątrz innego pulpitu (`WAYLAND_DISPLAY`/`DISPLAY`) tryb KMS się nie włącza.
- **Tryb programowy (zapasowy):** gdy Kafel w trybie KMS na GPU padnie w ciągu 5 s, skrypt uruchamia go ponownie
  z `KAFEL_KMS_SOFTWARE=1`: ta sama karta (libseat) i wejście (libinput), ale obraz liczy procesor – Qt `linuxfb`
  na buforach DRM i Qt Quick „software”, bez EGL/GBM. `src/kms/softkms.cpp` uzupełnia `linuxfb`: przywraca tryb
  ekranu po powrocie na konsolę i nie pozwala mu zawisnąć w czekaniu na przełączenie bufora (karta od logind ma
  `O_NONBLOCK`). Programy rysują wtedy przez `wl_shm`. Na stałe: `echo software > ~/.config/kafel/session-mode`
  (lub `KAFEL_SESSION_MODE=software`). Żadnego innego kompozytora pod spodem.
- **Tryb testowy** `KAFEL_SESSION_MODE=headless`: Qt `offscreen` + rysowanie programowe, bez karty i ekranu
  (testy sesji, wyglądu, X11; `KAFEL_HEADLESS_SIZE=SZERxWYS`).
- **Obok innej sesji graficznej tego konta** (np. `kafel-session` z konsoli, gdy działa Plasma): prywatna
  magistrala D-Bus z portalami Kafla (`kafel --private-bus-config`); portal dokumentów z własnym katalogiem
  runtime, magazyny haseł i gvfs zablokowane; wspólne środowisko systemd nietknięte.
- **Pamięć usług KDE:** `KDESYCOCA=~/.cache/ksycoca6_kafel` dla procesów sesji (i jej magistrali D-Bus), bez
  wpisu do środowiska systemd. Wspólny z Plasmą `ksycoca6_<język>_<skrót>` przy obu sesjach naraz był przebudowywany
  w kółko: lista plików `*-mimeapps.list` w nagłówku zależy od `XDG_CURRENT_DESKTOP` (`kafel-` / `kde-`), więc
  programy KDE z każdej sesji uznawały wersję drugiej za nieaktualną – procesor zajęty, zacięcia w obu sesjach.
- **Jako jedyna sesja:** środowisko aktywacji D-Bus/systemd wskazuje na Kafla (poprzednie wartości wracają przy
  wylogowaniu), `graphical-session.target` aktywny przez `kafel-session.target` (bez niego nie startują portale).
- Udostępnianie ekranu, wstrzymywanie blokady i zrzuty: portal Kafla (`ScreenCast=kafel`, `Inhibit=kafel`, `Screenshot=kafel` w `data/kafel-portals.conf`); `kafel.portal` instaluje
  się do `/usr/share/xdg-desktop-portal/portals` (tylko tam szuka go xdg-desktop-portal; `KAFEL_PORTAL_DIR`).
  Portal wybiera backend po `XDG_CURRENT_DESKTOP` z chwili startu – `kafel-session` ustawia je przed `dbus-run-session`,
  a na prywatnej magistrali Kafel restartuje xdg-desktop-portal uruchomiony wcześniej bez `Kafel` (start z konsoli).
- W trybie próbnym (`KAFEL_SAFE_POWER=1`) Kafel nie zmienia środowiska D-Bus/systemd, nie uruchamia agenta
  polkit ani autostartu i nie wyłącza komputera.

## Budowanie

```bash
scripts/build-host.sh          # na hoście -> build-host/ (instalacja: scripts/install.sh)
scripts/build.sh               # w kontenerze „debian” (distrobox) -> build/ – do testów bez ekranu
scripts/build-distro.sh arch   # czysty kontener: budowanie + próba uruchomienia (arch|suse|ubuntu|debian|fedora)
```

## Testy

Testy nigdy nie dotykają działającego pulpitu: osobny `HOME`, osobny `XDG_RUNTIME_DIR` i prywatny D-Bus
(drugi portal dokumentów na prawdziwym `/run/user/UID` odmontowałby katalog flatpaków), tryb KMS tylko w maszynie
wirtualnej. Testy potrzebujące GPU bez ekranu (`test-yuv`, `test-output`) używają `cage` – tylko jako narzędzia
testowego; sesja Kafla żadnego innego kompozytora nie potrzebuje.

| Polecenie | Co sprawdza |
|---|---|
| `scripts/test-osk.sh` | klawiatura ekranowa: zwykły laptop (pole bez dotyku – nie pokazuje się), tryb tabletu (`KAFEL_TEST_TABLET=1`: pokazuje się i chowa sama); z kontenerem `debian` pisanie kliknięciami na Xvfb (k o t, ą, L, ł, Backspace, Enter docierają do pola text-input-v3) |
| `scripts/test-clipboard.sh` | schowek: po zamknięciu programu, historia (kolejność, powtórki), hasła z menedżera (bez historii, nie przejmowane), polskie znaki; z kontenerem `debian` także Super+V → ↓ → Enter klawiszami na Xvfb (okno dostaje Ctrl+V) – klient `tools/clipboard-test.c` |
| `build-host/tst_nightlight` | światło nocne: harmonogram, przejścia, barwa dla temperatury, przełącznik (płynnie, bez skoku) |
| `scripts/test-night-light.sh` | światło nocne w działającym Kaflu (headless, `KAFEL_TEST_GAMMA` – mnożniki do pliku): start „zawsze”, wyłączenie, harmonogram, zmiana barwy |
| `scripts/test-session-end.sh` | bezpieczne wylogowanie: programy z niezapisanymi zmianami, zapis, „Anuluj”, „mimo to”, ekran blokady (kontener, Xvfb) |
| `scripts/test-sleep-lock.sh` | blokada przed uśpieniem z atrapą logind na prywatnej magistrali |
| `scripts/test-battery.sh` | słaba i prawie pusta bateria na sztucznym `power_supply` (`KAFEL_TEST_POWER_SUPPLY`), bez usypiania komputera |
| `scripts/test-vm.sh sleep`, `poweroff` | prawdziwe uśpienie i wybudzenie maszyny wirtualnej (kolejność: blokada, potem sen; obrazu po wybudzeniu virtio nie pokaże); wyłączenie przyciskiem Zamknij na ekranie blokady |
| `scripts/test-vm.sh input` | ustawienia myszy, gładzika i klawiatury zmieniane na żywo: wirtualne urządzenia (`tools/uinput-input.c`) → libinput → program (`tools/pointer-test.c free`) |
| `scripts/test-vm.sh time` | data i czas z prawdziwym timedated: zmiany z zewnątrz od razu na pasku, format zegara, ustawienie czasu, strefy i synchronizacji w Ustawieniach (odmowa i zgoda polkit) |
| `scripts/test-vm.sh polkit` | okno hasła administratora z prawdziwym polkitd i PAM: pkexec, złe hasło, anulowanie, nowe okno w trakcie wpisywania, blokada ekranu, restart polkitd, oba sposoby uruchamiania pomocnika |
| `scripts/test-vm.sh disks` | pamięci USB wkładane i wyjmowane przez QEMU, prawdziwe UDisks2: montowanie, zajęty nośnik, wysunięcie, wyrwanie, LUKS, zablokowany ekran |
| `scripts/test-vm.sh bluetooth` | prawdziwy BlueZ z dwoma emulowanymi adapterami (`btvirt`, budowany raz w maszynie): kod, odmowa, parowanie z telefonu, zablokowany ekran; PIN i kody klawiatur przez `tests/fake_bluez.py` |
| `scripts/test-vm.sh network [wifi\|firmowa\|certyfikat\|vpn]` | prawdziwy NetworkManager z emulowanym Wi-Fi, hostapd, WireGuard i OpenVPN (`tests/wifi_lab.sh`): złe hasło, ręczny adres, sieć ukryta, 802.1X, VPN z panelu |
| `scripts/test-vm.sh night [software]` | krzywe gamma na karcie w sesji KMS i ponownie po zmianie konsoli (virtio-gpu nie ma gamma – wtedy sprawdza, że Kafel to rozpoznaje) |
| `build-host/tst_autostart` | autostart: które wpisy widać, wyłączenie tylko w Kaflu, własne wpisy, wpis wyłączony we wszystkich pulpitach |
| `build-host/tst_search` | kalkulator (kolejność działań, przecinek, %, funkcje w stopniach, błędy), ustawienia, indeks plików (bez ukrytych i `node_modules`, polskie znaki), polecenia |
| `build-host/tst_appsearch` | wyszukiwanie aplikacji (kolejność, polskie znaki, słowa kluczowe, użycie) |
| `scripts/test-windows.sh` | zarządzanie oknami: 75 scenariuszy (Kafel na Xvfb, program testowy `tests/wm-client.qml`, xdotool; kursory programów – `kafel-tablet-test cursor|stale`: spóźniona prośba programu w tle nie podmienia kursora; `wp_presentation` bez KMS – `kafel-presentation-test`; bufor jednopikselowy – `kafel-pixel-test`, kolor odczytany ze zrzutu) + testy jednostkowe geometrii |
| `scripts/test-settings-ui.sh` | Ustawienia na Kafel.Ui (`tests/settings_ui.py`, Xvfb): lista rozwijana, przełącznik, wyszukiwanie stron, przełącznik segmentowy – zapis w `system.json` |
| `scripts/test-osk-pan.sh` | klawiatura ekranowa przesuwa ekran (`tests/osk_pan.py`, program `tests/osk-field.qml`): pole nad klawiaturą, okno bez zmiany rozmiaru, uchwyt w dół i w górę, granica przesunięcia, powrót po schowaniu |
| `scripts/test-tablet.sh` | tryb tabletu (`tests/tablet.py`, Xvfb): włączenie z Ustawień w trakcie pracy, jedno okno na raz, prośby programu i przeciąganie nie zmieniają maksymalizacji, okno o stałym rozmiarze na środku, lista okien (przycisk, stuknięcie karty, Esc, „Zamknij wszystkie”), dialog z oknem, Start po zamknięciu ostatniego okna, powrót trybów po wyłączeniu |
| `scripts/test-multimonitor.sh` | dwa monitory (`tests/multimonitor.py`): Xorg z atrapą karty i dwoma wyjściami RandR (`tests/xorg-dummy.conf`; Xvfb ma jedno) – nowe okno na ekranie z kursorem, klawiatura w oknie drugiego ekranu, Super+Shift+←/→, maksymalizacja/przyciąganie/pełny ekran w rozmiarze ekranu, przeciąganie przez granicę (pasek Kafla i własna dekoracja), blokada, odłączenie i podłączenie monitora. W kontenerze: `xserver-xorg-video-dummy`, `x11-xserver-utils` |
| `scripts/test-vm.sh multi` | dwa monitory w prawdziwej sesji KMS: wirtualna karta vkms z dwoma wyjściami (configfs jądra; `KAFEL_KMS_CARD`), okno na drugi ekran, odłączenie i podłączenie złącza, zmiana konsoli |
| `scripts/test-pointer.sh` | przechwytywanie myszy (`tests/pointer_constraints.py`, Xvfb, `tools/pointer-test.c` jak gra): blokada po kliknięciu, ruch względny bez zwykłego ruchu, kursor stoi, Start i Alt+Tab uwalniają, trwała blokada wraca, podpowiedź położenia, zamknięcie w oknie |
| `scripts/test-desktop-protocols.sh` | `tests/desktop_protocols.py` (Xvfb, prywatny D-Bus, `tools/proto-test.c`): zaznaczenie środkowym przyciskiem (tylko dla programu z fokusem, znika z programem), xdg-activation (token od programu z fokusem, zmyślony = prośba o uwagę), token dla programu z okna Uruchom, akcje powiadomień (`ActivationToken` przed `ActionInvoked`), klawisze multimediów z atrapą MPRIS, przejmowanie skrótów (Super i Alt+Tab do programu, Super+Esc), kształty kursora, xdg_output, narzędzia schowka (wl-paste --watch, wl-copy → historia i wklejanie), bezczynność (z filmem i bez), dzwonek (okno w tle / aktywne), ikona okna od programu na pasku zadań, piaskownica (globale zwykłego programu i z gniazda piaskownicy, koniec gniazda po `close_fd`), `wl_pointer.frame` (v5), przeciąganie v3 między programami (akcje, upuszczony tekst), prawdziwy **foot** (okno, wpisane polecenie tworzy plik), zrzuty (Shift+Print: obszar, Esc, plik i schowek; portal Screenshot bez zgody → wybór, Enter = cały ekran, Esc = 1; PickColor z lupą; `CaptureInteractive` interfejsu KWin dla programu z plikiem `.desktop`), skala 125 % (`KAFEL_SCALE`): szachownica 1 px na ekranie czysto czarno-biała, zwykłe okno w rozmiarze ramki |
| `scripts/test-spectacle.sh` | prawdziwy Spectacle z hosta przez interfejs KWin (Kafel offscreen, osobny runtime, HOME i D-Bus; sprząta usługi uruchomione przez magistralę): `-f`, `-m`, `-a`, odmowa dla procesu bez zgody, obie wersje interfejsu |
| `scripts/test-vm.sh screenshot` | Print (cały ekran 1280×800) i Shift+Print (obszar przeciągnięty tabletem) w prawdziwej sesji KMS |
| `scripts/test-vm.sh pointer` | to samo w prawdziwej sesji KMS: mysz virtio (QMP `rel` → libinput → `KmsInput`), ruch surowy zgodny z myszą |
| `scripts/test-vm.sh presentation` | `wp_presentation` w sesji KMS (`tools/presentation-test.c`: rysowanie co klatkę z prośbą o czas): zegar monotoniczny, `discarded` dla treści zastąpionej przed wyświetleniem, czasy dla wszystkich klatek z flagami z karty, czas i numer vblank rosną, odstęp czasu = krok numeru × okres odświeżania; tempo w maszynie (37,5 kl./s przy 75 Hz – grafika programowa) |
| `scripts/test-vm.sh cursor` | kursor zmiany rozmiaru w prawdziwej sesji: stuknięcie palcem w krawędź okna (virtio-multitouch, QMP `mtt`), ruch myszy nad oknem i pulpitem – zwykły kursor; mysz nad krawędzią i z powrotem; kształt faktycznie ustawiony na ekranie (`applied`) |
| `scripts/test-vm.sh tablet` | rysik w prawdziwej sesji KMS: wirtualny rysik przez uinput (`tools/uinput-pen.c`, z naciskiem i nachyleniem) → libinput → `KmsInput` → program `tools/tablet-test.c`: tablet i narzędzie ogłoszone po podłączeniu, `proximity_in`, ruch w układzie okna, nacisk, nachylenie, `down/up`, przycisk rysika, wyjście nad pasek zadań i powrót, brak podwójnego `wl_pointer`; program bez `zwp_tablet_seat_v2` dostaje mysz; stuknięcie rysikiem w Start otwiera ekran Start |
| `scripts/test-session-exit.sh` | zakończenie (Ctrl+Alt+Backspace, `kafel --quit`) i środowisko systemd – osobna przestrzeń PID i atrapy narzędzi |
| `scripts/test-theme-switch.sh` | akcent i jasny/ciemny w GTK, KDE i stylu Qt (zmiana na żywo), zrzuty Ustawień |
| `scripts/test-shared-appearance.sh` | wygląd Kafla w sesji, a po wylogowaniu/awarii ustawienia sprzed sesji |
| `scripts/test-vm.sh smoke` | prawdziwa sesja KMS w maszynie wirtualnej (QEMU, Fedora, logind na tty1) |
| `scripts/test-vm.sh smoke-soft` | to samo w trybie programowym (linuxfb): start, program, przełączanie konsol, wylogowanie |
| `scripts/test-vm.sh screencast` | udostępnianie ekranu jak OBS w prawdziwej sesji: xdg-desktop-portal → portal Kafla → klik „Udostępnij” → klatka z PipeWire |
| `scripts/test-idle-inhibit.sh` | wstrzymywanie blokady: okno z `zwp_idle_inhibitor_v1` (`tools/idle-inhibit-test.c`, też po minimalizacji), `org.freedesktop.ScreenSaver` (cudze ciasteczko, zniknięcie programu, Lock) i portal Inhibit – scenariusze `tests/idle_inhibit.py` (headless, prywatny D-Bus) |
| `scripts/test-screen-blank.sh` | wygaszanie bez ekranu („minuta” = 1 s): czas z Ustawień, wstrzymanie przez wideo, „Nigdy”, ekran blokady, budzenie – `tests/screen_blank.py` |
| `scripts/test-vm.sh blank [software]` | wygaszanie w prawdziwej sesji: DPMS z sysfs, klawisz budzi i nie trafia do programów, zmiana konsoli przy wygaszonym ekranie, wylogowanie |
| `scripts/test-start-scale.sh [KATALOG]` | skala ekranu Start: „jak reszta”, 75 %, 150 %, powłoka 150 % + Start 100 %, zmiana na żywo; zrzuty do porównania |
| `scripts/test-session.sh`, `scripts/test-xwayland.sh` | sesja w izolacji (z autostartem: włączony, wyłączony w Kaflu, xwaylandvideobridge bez XWaylanda), programy X11 (Kafel w trybie headless: Qt offscreen) |
| `scripts/test-output.sh` | zmiana rozdzielczości, gdy Kafel jest klientem innego kompozytora (cage headless) |
| `scripts/test-screencast.sh [KATALOG]` | portal jak OBS: prawdziwy xdg-desktop-portal (`XDG_DESKTOP_PORTAL_DIR`) → Kafel (cage headless; `KAFEL_TEST_SOFT=1`: tryb programowy) → PipeWire: cały ekran (z kursorem w obrazie) i jedno okno, klatki odebrane przez GStreamer; `KAFEL_SCREENCAST_AUTO=screen;app_id` – wybory bez okna dialogowego; `KAFEL_TEST_EARLY_PORTAL=1` – start jak z konsoli: portal aktywowany przed Kaflem, bez `XDG_CURRENT_DESKTOP` |
| `scripts/test-screencast-stop.sh [KATALOG]` | „Zakończ live”: program zamyka udostępnianie w trakcie przesyłania klatek (animowane wideo na ekranie, kursor w obrazie), `ITER` razy z rzędu – Kafel nie może paść |
| `scripts/test-yuv.sh [OUT] [NV12\|I420\|YU24\|P010\|P012\|AR24\|shm] [SZERxWYS]` | wideo przez dmabuf na prawdziwym GPU (Kafel w cage headless, GStreamer VA-API → waylandsink): bufory przyjęte, paski SMPTE we właściwych kolorach na zrzucie ze screencopy cage (zrzut Qt pomija podpowierzchnie) |
| `scripts/zrzuty.sh [KATALOG]` | zrzuty do README (`docs/zrzuty`, oprócz ekranu Start z prawdziwej sesji): pulpit jasny/ciemny, menu okna, zasobnik, kalendarz, Alt+Tab, blokada, Ustawienia, tryb tabletu z listą okien i klawiaturą ekranową, dwa monitory |
| `scripts/test-headless.sh OUT < kroki` | dowolne kroki (klawisze, kliknięcia, zrzuty) na Xvfb; `KAFEL_TEST_SCHEME=light\|dark`; `KAFEL_TEST_MONITORS=1280x720,1024x768` – kilka monitorów (Xorg z atrapą); `KAFEL_TEST_APPS=katalog` – pliki .desktop od startu (ikony na pasku zadań) |

Przydatne zmienne: `KAFEL_WM_STATE=plik.json` (stan okien dla testów), `KAFEL_GRAB=plik.png:s` (zrzut powłoki),
`KAFEL_SETTINGS_GRAB=plik.png[:ms]` i `KAFEL_SETTINGS_SIZE=SZERxWYS` (zrzut Ustawień), `KAFEL_NO_DMABUF=1`,
`KAFEL_XWAYLAND=0|1`, `KAFEL_KMS_CARD=/dev/dri/cardN` (karta w trybie KMS), `KAFEL_TEST_OUTPUTS='[…]'` (lista wyjść dla strony Wyświetlacz bez Kafla), `KAFEL_TEST_MINUTE_MS` (długość „minuty” blokady i wygaszania w testach), `KAFEL_TEST_GAMMA=plik` (światło nocne bez karty), `KAFEL_TEST_TABLET=1` (tryb tabletu bez przełącznika), `KAFEL_SESSION_MODE=software|headless`, `KAFEL_NO_YUV=1` (bez formatów YUV), `KAFEL_DMABUF_DEBUG=1`
(lista ogłaszanych formatów i modyfikatorów).
