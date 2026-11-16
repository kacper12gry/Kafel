# Kafel

Środowisko graficzne z kafelkowym, pełnoekranowym ekranem Start (inspirowane układem
Windows 8.1, z własną nazwą, logo i grafiką). Kafel jest **kompozytorem Wayland** –
sam zarządza oknami, rysuje ich dekoracje i powłokę (ekran Start, pasek zadań, pasek boczny).

## Architektura

Jeden proces: C++ (Qt 6) + QML, oparty o **Qt Wayland Compositor**. Domyślnie Kafel sam steruje kartą graficzną
i wejściem (tryb KMS, `src/kms/`), bez kompozytora pod spodem.

| Plik | Rola |
|---|---|
| `src/main.cpp` | start aplikacji, rejestracja usług dla QML |
| `src/appmodel.*` | lista aplikacji z plików `.desktop` (XDG, lokalizacja `Name[pl]`) |
| `src/launcher.*` | uruchamianie programów jako klientów Wayland, gniazdo `kafel-N`, zasilanie |
| `src/startlayout.*` | zapis układu ekranu Start i ustawień w `~/.config/kafel/start.json` |
| `src/sysinfo.*` | dane dla żywych kafelków (pamięć, czas pracy, CPU) |
| `src/keyfilter.*` | globalne skróty (Super, Super+litera, Alt+Tab, Alt+F4) przed przekazaniem do aplikacji |
| `src/dmabuf/*` | wtyczka `kafel-dmabuf`: bufory GPU aplikacji przez `zwp_linux_dmabuf_v1` v4 (import EGLImage bez kopiowania) |
| `qml/Main.qml` | kompozytor: wyjście, xdg-shell, xdg-decoration (dekoracje po stronie serwera) |
| `qml/ShellWindow.qml` | warstwy powłoki, zarządzanie oknami i fokusem, skróty |
| `qml/WindowChrome.qml` | okno: jawny stan (normal / maximized / tiled / fullscreen + zapamiętana geometria normalna), ramka i pasek tytułu, jedno przesuwanie i jedna zmiana rozmiaru dla okien z ramką Kafla i z własną dekoracją (GTK), dialogi (rodzic, modalność); powierzchnia to zwykły `WaylandQuickItem` – bez wbudowanej integracji Qt, która sama przesuwała okna i wysyłała własne rozmiary |
| `src/wm/windowgeometry.*` | geometria okien bez stanu (rozmieszczanie, strefy przyciągania, zmiana rozmiaru z kotwicą i limitami programu, utrzymanie na ekranie, menu wg xdg_positioner) – testy `tests/tst_windowgeometry.cpp` |
| `src/wm/popupgrab.*`, `qml/PopupItem.qml` | menu programów: położenie z ograniczeniem do obszaru roboczego, `xdg_popup.reposition` (v3), grab – klawiatura w menu, zamykanie kliknięciem obok (Qt tego nie implementuje) |
| `qml/StartScreen.qml` | ekran Start: grupy kafelków, przeciąganie, zaznaczanie, wyszukiwanie |
| `qml/Tile.qml`, `qml/LiveTile.qml` | kafelki (4 rozmiary, kolor z ikony, przechylenie przy kliknięciu) i żywe kafelki |
| `qml/AllApps.qml` | widok „Aplikacje” (alfabetycznie) + wyniki wyszukiwania |
| `qml/AppBar.qml` | dolny pasek poleceń zaznaczonego kafelka |
| `qml/Charms.qml`, `qml/SidePane.qml` | pasek boczny z prawej krawędzi i panele (Ustawienia, Urządzenia, Udostępnij) |
| `qml/Taskbar.qml`, `qml/Tray.qml` | pasek zadań (przypięte aplikacje, grupy okien, przeciąganie) i zasobnik (sieć, głośność, bateria, ikony aplikacji) |
| `src/sysstatus.*` | stan baterii (sysfs), głośności (`wpctl`), sieci (`nmcli`), jasności (logind) |
| `src/trayhost.*` | StatusNotifierWatcher/Host + menu dbusmenu: ikony aplikacji w tle |
| `src/sysconfig.*` | ustawienia systemowe `~/.config/kafel/system.json` (+ `session.env` dla skryptu sesji): układy klawiatury, motyw jasny/ciemny; Kafel obserwuje plik i stosuje zmiany na żywo |
| `src/settings/*`, `qml/settings/*` | aplikacja **Ustawienia** (`kafel-settings`): klawiatura, wygląd, język, dźwięk, sieć, o systemie |
| `src/xwayland.*` | programy X11: rezerwacja ekranu `:N`, uruchamianie `xwayland-satellite` na żądanie (`-listenfd`) |
| `src/globalversion.cpp` | podniesienie wersji globali Qt (`xdg_wm_base` 2, `wl_output` 4 z nazwą) – wymagane przez satellite |
| `src/sharedconfig.*` | wygląd tylko na czas sesji: migawka wspólnych ustawień (gsettings, `gtk-3.0/4.0`, kdeglobals) przy starcie, przywrócenie przy wylogowaniu (także po awarii – robi to `kafel-session`) |
| `src/distro.*` | różnice dystrybucji: programy pomocnicze (libexec/multiarch/`/usr/lib`), PAM (`/etc/pam.d`, `/usr/lib/pam.d`), polecenia instalacji (dnf/apt/pacman/zypper) |
| `src/notifications.*` | demon powiadomień `org.freedesktop.Notifications` (dymki w prawym górnym rogu) |
| `qml/KTheme.qml` | kolory, siatka kafelków, czcionki |

## Budowanie i uruchamianie

### Sesja na prawdziwym sprzęcie (host)

```bash
# Fedora:
sudo dnf install qt6-qtbase-devel qt6-qtbase-private-devel qt6-qtdeclarative-devel qt6-qtwayland-devel \
                 libdrm-devel wayland-protocols-devel cmake gcc-c++ cage xwayland-satellite
# Debian/IzzyOS:
sudo apt install qt6-base-dev qt6-declarative-dev qt6-wayland-dev qml6-module-qtwayland-compositor \
                 qt6-wayland-private-dev qt6-base-private-dev qt6-declarative-private-dev qt6-wayland-dev-tools \
                 libdrm-dev libegl-dev wayland-protocols qml6-module-qtquick-shapes cmake g++ cage xwayland
# xwayland-satellite (programy X11) nie ma w Debianie 13 – zbuduj: cargo install --git https://github.com/Supreeeme/xwayland-satellite

scripts/build-host.sh        # -> build-host/kafel
scripts/check-session.sh     # czy host jest gotowy (cage, agent polkit, portale, wpctl, nmcli...)
scripts/run-cage-window.sh   # próba generalna: cała sesja w oknie, bez wylogowania
scripts/test-session.sh      # test prawdziwego kafel-session w izolacji (headless, prywatny D-Bus) + zrzut
scripts/test-xwayland.sh     # test programów X11 (xwayland-satellite) w izolacji + zrzut
scripts/test-shared-appearance.sh   # wygląd Kafla w sesji, a po wylogowaniu/awarii z powrotem ustawienia Plasmy
scripts/test-windows.sh      # zarządzanie oknami: 42 scenariusze (program testowy tests/wm-client.qml) + testy jednostkowe
scripts/build-distro.sh arch # budowanie + próba uruchomienia w kontenerze: arch | suse | ubuntu | debian | fedora
scripts/install.sh           # /usr/local + sesja „Kafel” w SDDM/GDM
scripts/uninstall.sh
```

Potem: wyloguj się i wybierz sesję **Kafel** albo uruchom `kafel-session` z konsoli tekstowej
(Ctrl+Alt+F3). Wyjście: Ustawienia → Wyloguj. Log: `~/.local/state/kafel/session.log`.

Jak działa sesja (`data/kafel-session.in`):
- **Tryb KMS (domyślny): Kafel jest jedynym kompozytorem.** Sam rysuje na karcie graficznej (Qt `eglfs_kms`, GBM)
  i sam czyta wejście (libinput) – bez drugiego kompozytora pod spodem. Sprzęt dostaje przez logind (libseat):
  bez grup `video`/`input`, z przełączaniem konsol (Ctrl+Alt+F1…F12 – przy wyjściu Kafel przestaje rysować
  i zamyka wejście, po powrocie ustawia tryb ekranu od nowa). Kod: `src/kms/` – `seat.*` (libseat; otwarcie
  karty w Qt przekierowane do libseat), `kmsinput.*` (klawiatura z układem z Ustawień, mysz, przewijanie,
  ekran dotykowy, gesty gładzika), `kmsoutputs.*` (Ustawienia → Wyświetlacz: tryb zapisywany i stosowany
  przy następnym logowaniu), `kmsintegration.cpp` (wybór karty: `boot_vga`, potem pierwsza z ekranem).
  Bezpieczniki: wewnątrz innego pulpitu (`WAYLAND_DISPLAY`/`DISPLAY`) tryb KMS się nie włącza; gdy Kafel w trybie
  KMS padnie w ciągu 5 s, skrypt uruchamia go na kafel-host. Na stałe tryb hosta: `echo host > ~/.config/kafel/session-mode`
  (albo `KAFEL_SESSION_MODE=host`). Test w maszynie wirtualnej (prawdziwa sesja logind na tty1): `scripts/test-vm.sh`.
- Tryb zapasowy – Kafel jako pełnoekranowy klient hosta sesji: **`kafel-host`** (własny kompozytor kioskowy na wlroots 0.20,
  katalog `host/`, wywodzi się z cage 0.3.0, licencja MIT – `host/LICENSE-cage`) albo, gdy go brak lub przy awarii
  zaraz po starcie, **cage**. `kafel-host` dodaje to, czego cage nie ma: protokół gestów gładzika
  (`zwp_pointer_gestures_v1`, gesty z libinput trafiają do Kafla bez grupy `input`) i tryb testowy gestów
  (`KAFEL_HOST_TEST="swipe3-up@4000;pinch-in@6000"`). Budowanie wymaga `wlroots-devel` (`scripts/build-host.sh`).
- (poniżej opis cage dotyczy obu hostów)
- Kafel działa jako pełnoekranowy klient kompozytora kioskowego **cage** (wlroots). cage przez
  logind przejmuje GPU i urządzenia wejścia, więc nie trzeba należeć do grupy `input`;
  obsługuje też przełączanie konsol i wiele GPU. Kafel zarządza oknami aplikacji.
- Układ klawiatury z `/etc/default/keyboard` lub `localectl`, motyw kursora, bufory GPU
  klientów przez `linux-dmabuf`.
- W trybie próbnym (`KAFEL_SAFE_POWER=1`, np. `run-cage-window.sh`) Kafel **nie** ruszy środowiska D-Bus/systemd
  działającego pulpitu, agenta polkit ani autostartu – tylko prawdziwa sesja to robi.
- Po starcie: zmienne sesji trafiają do D-Bus/systemd, uruchamia się agent polkit
  i wpisy XDG Autostart (pomijane te z `OnlyShowIn` innych środowisk).
- `kafel-portals.conf`: portale XDG (okna plików itp.) z KDE, zapasowo z GTK.
- Wydajność (Fedora, GPU AMD, cage): start Kafla ~0,8 s, okno Konsole ~0,55 s od uruchomienia,
  ekran Start ~4% CPU (animacje żywych kafelków), pulpit bezczynny 0%. Gdy Start zasłania
  pulpit, tapeta, okna i pasek zadań nie są rysowane.

Pierwsze logowanie: `kafel --init-config` (wywoływane przez `kafel-session`) zapisuje wykryty układ klawiatury
(z `kxkbrc` Plasmy albo z języka systemu) i motyw (z `kdeglobals`). Aplikacjom Qt skrypt sesji ustawia
`QT_QPA_PLATFORMTHEME=kde` (tylko dla uruchamianych programów) – dzięki temu dziedziczą kolory z `kdeglobals`.
Okna GTK rysują wokół siebie cień, więc rozmiar i położenie liczymy po geometrii okna (`set_window_geometry`),
a przyciągnięte okno, które nie chce się zmniejszyć do strefy (minimalny rozmiar), zostaje przyklejone do prawej/dolnej
krawędzi. Test na prawdziwych aplikacjach: `KAFEL_SELFTEST="run:gtk3-icon-browser@1500;snap:tr@4000" scripts/snapshot-host.sh out.png 8`.
Okna z własną dekoracją (GTK, Firefox) same proszą o przesunięcie/zmianę rozmiaru; Kafel śledzi wtedy wskaźnik
globalnie, więc działa przyciąganie do krawędzi i narożników także dla nich.

### Inne dystrybucje

Sprawdzone `scripts/build-distro.sh` (czysty kontener: budowanie, Kafel pod Xvfb, kafel-host headless z Kaflem). Tryb KMS (Kafel bez hosta) buduje się wszędzie, gdzie są libseat, libinput i prywatne nagłówki eglfs Qt:

| Dystrybucja | Qt | wlroots | Zapasowy host | Programy X11 |
|---|---|---|---|---|
| Fedora 44/45 | 6.11 | 0.20 | kafel-host | `xwayland-satellite` z repozytorium |
| Arch Linux | 6.12 | 0.20 | kafel-host | `xwayland-satellite` z repozytorium |
| openSUSE Tumbleweed | 6.12 | 0.20 | kafel-host | `xwayland-satellite` z repozytorium |
| Ubuntu 26.04 LTS | 6.10 | 0.19 | kafel-host | satellite ze źródeł (`cargo install`) |
| Debian 13 | 6.8 | 0.18 | cage (kafel-host wymaga wlroots 0.19+) | satellite ze źródeł |

Lista pakietów do zbudowania na każdej z nich jest w `scripts/build-distro.sh` (zmienna `SETUP`), a
`scripts/check-session.sh` podpowiada polecenie instalacji brakujących programów dla wykrytej dystrybucji.
Wymagane minimum: Qt 6.5+ z Qt Wayland Compositor, CMake 3.21+; opcjonalnie prywatne nagłówki Qt (GPU aplikacji),
wlroots 0.19/0.20 (kafel-host), libinput.

### Rozwój (kontener)

```bash
scripts/build.sh                       # kompilacja w kontenerze „debian” -> build/kafel
scripts/run-nested.sh                  # Kafel w oknie (przez distrobox)
scripts/test-headless.sh OUT < kroki   # test bez ekranu (Xvfb) ze zrzutami ekranu
scripts/snapshot-host.sh OUT.png [s]   # zrzut sesji na hoście (cage headless, GPU, prawdziwe aplikacje)
```

`KAFEL_GRAB=/ścieżka.png:sekundy` – Kafel zapisze zrzut swojego okna po podanym czasie
(przydatne w testach bez ekranu, np. w `cage` z `WLR_BACKENDS=headless`).

## Obsługa

| Akcja | Jak |
|---|---|
| Ekran Start | klawisz **Super**, przycisk na pasku zadań, lewy dolny róg |
| Wyszukiwanie | zacznij pisać na ekranie Start, **Super+Q/S**, ikona lupy |
| Wszystkie aplikacje | strzałka w lewym dolnym rogu ekranu Start |
| Opcje kafelka | prawy przycisk (lub przytrzymanie, klawisz Menu) → pasek poleceń: odepnij, rozmiar, nowa grupa |
| Przenoszenie kafelka | przeciągnij – pozostałe kafelki rozsuwają się na żywo; za ostatnią grupą = nowa grupa; przy krawędzi ekran sam się przewija |
| Klawiatura na ekranie Start | strzałki – fokus na kafelkach, Enter – uruchom |
| Widok grup (zoom semantyczny) | Ctrl+kółko, Ctrl+−/+, przycisk „−” w prawym dolnym rogu; klik w grupę wraca do niej |
| Sortowanie aplikacji | w widoku „Aplikacje”: według nazwy albo kategorii; na górze „Najczęściej używane” |
| Dostosuj / Personalizuj | prawy przycisk w puste miejsce ekranu Start; klik w awatar – Personalizuj (tło Start: wzór lub obraz, kolor akcentu, tapeta pulpitu, awatar) |
| Żywe kafelki aplikacji | plakietka z liczbą otwartych okien, na średnich i większych kafelkach przewijana miniatura okna |
| Nazwa grupy | kliknij nagłówek grupy i wpisz nową |
| Przypięcie aplikacji | prawy przycisk na aplikacji w widoku „Aplikacje” |
| Pasek boczny | prawy górny/dolny róg, potem ruch wzdłuż krawędzi; **Super+C** |
| Ustawienia | pasek boczny → Ustawienia, **Super+I** (kolor akcentu, tło Start, zasilanie) |
| Pulpit | **Super+D**, wąski pasek w prawym rogu paska zadań |
| Poprzednia aplikacja | lewy górny róg, **Super+Tab** |
| Przełączanie okien | **Alt+Tab** / **Alt+Shift+Tab** (miniatury na żywo), Esc anuluje |
| Przyciąganie okien | przeciągnij pasek tytułu do boku (połowa), narożnika (ćwiartka) lub górnej krawędzi (maksymalizacja); przeciągnięcie przyciągniętego okna przywraca jego rozmiar |
| Przyciąganie z klawiatury | **Super+←/→** połowy, **Super+↑** maksymalizacja / górne ćwiartki, **Super+↓** przywróć / dolne ćwiartki / minimalizuj |
| Zmiana rozmiaru | dowolna krawędź lub narożnik okna |
| Zamknij okno | **Alt+F4**, prawy przycisk na pasku zadań → Zamknij |
| Pasek zadań | prawy przycisk na aplikacji: lista okien, nowa instancja, przypnij/odepnij, przesuń, zamknij; środkowy = nowa instancja; przeciąganie zmienia kolejność |
| Zasobnik | sieć, głośność (suwak, kółko), bateria; ikony aplikacji w tle (lewy = otwórz, prawy = menu) |
| Klawisze multimedialne | głośność ±5% / wyciszenie, jasność ±10% (laptopy) – ze wskaźnikiem na ekranie |
| Powiadomienia | dymki w prawym górnym rogu (klik zamyka) |
| Kafelek Pulpit | pierwszy kafelek na ekranie Start (podgląd tapety i okien): powrót do pulpitu bez zmiany okien |
| Gesty dotyku | od prawej krawędzi = pasek boczny, od lewej = poprzednia aplikacja, od dołu = Start / pasek poleceń, od góry = menu okna (krótko) / zamknięcie okna (daleko); 3 palce: góra = Start, dół = pulpit, lewo/prawo = pulpit wirtualny; 4 palce: poprzednia aplikacja; szczypanie na Start = widok grup; przytrzymanie = menu kontekstowe |
| Dopracowanie gestów | podgląd przeciągnięcia od krawędzi na żywo (pasek z podpisem, czerwony przy „zamknij”), animacja przełączania pulpitu, Ustawienia → Gesty: czułość (niska/średnia/wysoka) i odwrócenie kierunku pulpitów |
| Gesty gładzika | te same 3/4-palcowe gesty i szczypanie na Start; działają w sesji `kafel-host` (host przekazuje gesty protokołem, bez grupy `input`); w sesji cage zastępczo przez libinput z grupą `input`; Ustawienia → Gesty |
| Pulpity wirtualne | 4 pulpity: **Ctrl+Alt+←/→** (albo Super+Ctrl+←/→) przełącza, **Ctrl+Alt+1…4** wybiera, **Super+Ctrl+Shift+←/→** przenosi aktywne okno; wskaźnik z panelem w zasobniku, „Przenieś na pulpit” w menu okna |
| Motywy aplikacji | Wygląd obowiązuje **tylko w sesji Kafla**: przy logowaniu Kafel zapamiętuje wspólne ustawienia (gsettings, `~/.config/gtk-3.0|4.0`, kdeglobals), stosuje własne, a przy wylogowaniu przywraca poprzednie – Plasma/GNOME nie dziedziczą wyglądu Kafla (`~/.local/state/kafel/shared-appearance.json`, test: `scripts/test-shared-appearance.sh`). Ustawienia → Motywy aplikacji: styl **Qt** (własny styl „Kafel” – płaski, kwadratowy, z akcentem i jasnym/ciemnym motywem z Ustawień; albo KDE/Breeze, Fusion, Windows…) i motyw **GTK** (generowany „Kafel” na bazie Adwaity z akcentem Kafla albo dowolny zainstalowany). Styl „Kafel” jest instalowany w katalogu wtyczek Qt systemu, więc widać go też w ustawieniach KDE (Wygląd → Styl aplikacji, razem z Breeze/Fusion/Windows; pod KDE korzysta z kolorów schematu KDE, w sesji Kafla z jasnego/ciemnego motywu Kafla). Do stylu należą też schematy kolorów KDE „Kafel” i „Kafel Dark” (`data/color-schemes`, instalowane do `/usr/local/share/color-schemes`; Kafel generuje własne z Twoim akcentem do `~/.local/share/color-schemes` i stosuje je razem z motywem jasnym/ciemnym przez `plasma-apply-colorscheme`). Stosowane od razu do nowo uruchamianych programów (`QT_STYLE_OVERRIDE`, `QT_PLUGIN_PATH`, gsettings, `~/.config/gtk-3.0|4.0`). Kod: `src/qtstyle/` (wtyczka stylu, podgląd: `kafel-style-demo`), `SystemConfig::writeGtkTheme()` |
| Udostępnianie ekranu | Kafel udostępnia protokół `wlr-screencopy`, z którego korzysta `xdg-desktop-portal-wlr` (`sudo dnf install xdg-desktop-portal-wlr`) – dzięki temu działa ScreenCast w OBS, przeglądarkach i komunikatorach. Zabezpieczenia: domyślnie tylko portal, okno zgody przy każdej nowej sesji, czerwona kropka w zasobniku, blokada przy zablokowanym ekranie; Ustawienia → Udostępnianie ekranu. Test bez portalu: `kafel-screencopy-test` + `KAFEL_SCREENCAST_ALLOW_ANY=1` |
| Programy X11 | przez **xwayland-satellite** (`sudo dnf install xwayland-satellite`): Kafel rezerwuje ekran X (`:N`, zwykle `:1`) i ustawia `DISPLAY` programom; satellite i Xwayland startują dopiero, gdy pierwszy program X11 się połączy (bez programów X11 nic nie działa w tle). Okna X11 to zwykłe okna Kafla (ramka, pasek zadań, Alt+Tab, pulpity), działają menu, schowek w obie strony i OpenGL na GPU. `_JAVA_AWT_WM_NONREPARENTING=1` dla programów Java. `KAFEL_XWAYLAND=0` wyłącza, `=1` włącza poza sesją (np. w oknie); test: `scripts/test-xwayland.sh` |
| Menedżer zadań | **Ctrl+Shift+Esc**: okna wszystkich pulpitów z PID i pamięcią; Przełącz / Zamknij / Zakończ (SIGKILL, tylko własne procesy) |
| Program nie odpowiada | Kafel co 3 s pinguje klientów (xdg-shell); brak odpowiedzi 6 s = okno „Program nie odpowiada” (Zakończ / Czekaj), tytuł oznaczony w ramce |
| Liczba pulpitów | Ustawienia → Wygląd → Pulpity wirtualne (1–8); okna z usuniętych pulpitów trafiają na ostatni |
| Powiadomienia | dzwonek w zasobniku: historia (50), odznaka z liczbą, „Nie przeszkadzaj” |
| Rozdzielczość | Ustawienia → Wyświetlacz: lista trybów wyjścia z hosta (`zwlr_output_manager_v1`), „Zastosuj”, potwierdzenie w 15 s (Kafel cofa zmianę po 20 s bez potwierdzenia), zapamiętanie trybu; test: `scripts/test-output.sh` |
| Domyślne aplikacje, Bluetooth, Wyświetlacz | Ustawienia → odpowiednie strony (`xdg-mime`, `bluetoothctl`, skala interfejsu 100–200% po ponownym zalogowaniu) |
| Blokada ekranu | **Super+L**, menu zasilania, `loginctl lock-session`, automatycznie po bezczynności i przy uśpieniu (Ustawienia → Blokada i zasilanie); hasło sprawdza PAM (usługa `kscreensaver`/`login`) |
| Uruchom | **Super+R** albo **Alt+F2**: nazwa aplikacji (podpowiedzi) lub polecenie |
| Zrzut ekranu | **Print** (cały ekran), **Alt+Print** (aktywne okno) → `~/Obrazy/Zrzuty ekranu/` |
| Kalendarz | klik w zegar na pasku zadań |
| Menu pulpitu | prawy przycisk na tapecie (Start, Uruchom, Personalizuj, Ustawienia, Zrzut, Zablokuj) |
| Menu okna | prawy przycisk na pasku tytułu (Przywróć, Maksymalizuj, Minimalizuj, Przyciągnij, Zamknij) |
| Jasność | zasobnik → ikona słońca (suwak, kółko myszy) albo klawisze jasności |
| Podgląd okien | po chwili nad przyciskiem aplikacji na pasku zadań (miniatury na żywo) |
| Ustawienia systemu | pasek boczny → Ustawienia → „Wszystkie ustawienia”, kafelek/aplikacja „Ustawienia”, `kafel-settings --page keyboard\|appearance\|language\|sound\|network\|about` |
| Układ klawiatury | Ustawienia → Klawiatura: kilka układów (np. `pl` + `us`), skrót przełączania (Alt+Shift, Ctrl+Shift, Super+Spacja, Caps Lock); wskaźnik w zasobniku |
| Motyw jasny/ciemny | Ustawienia → Wygląd (GTK: gsettings + settings.ini, Qt/KDE: `plasma-apply-colorscheme`; `kafel-settings --set-scheme dark`) |

## Stan i ograniczenia (v0.1)

Przetestowane (Xvfb): ekran Start z żywymi kafelkami, widok aplikacji, wyszukiwanie,
pasek poleceń, zmiana rozmiaru kafelków, przeciąganie między grupami, okna klientów Qt
z dekoracjami serwera, przesuwanie/maksymalizacja/przywracanie, pasek zadań, klawisz Super,
pasek boczny, panel ustawień (zmiana akcentu i tła na żywo).

Ograniczenia:
- **Wersje protokołów Qt 6.8**: `wl_seat` v4 i `wl_data_device_manager` v1. Część nowszych
  klientów odmawia działania (np. terminal **foot**, **weston-terminal**). Aplikacje Qt/KDE
  działają (np. Konsole jako terminal).
- **Programy X11** wymagają `xwayland-satellite` (bez niego działają tylko aplikacje Wayland). Kafel ogłasza
  `xdg_wm_base` w wersji 2, więc satellite nie przestawia otwartych menu (`xdg_popup.reposition`); brak
  `xdg-activation` i skali ułamkowej dla X11 (przy skali > 1 programy X11 mogą być rozmyte lub małe).
- Sesja przetestowana na hoście (Fedora 44, Qt 6.11, GPU AMD) w cage headless: ekran Start,
  Konsole i aplikacje Qt działają. Jeszcze nie uruchamiana przez menedżer logowania na ekranie.
  Tryb zapasowy eglfs nie ma integracji z logind.
- **Akceleracja GPU aplikacji** wymaga wtyczki `kafel-dmabuf` (budowana, gdy jest prywatne API
  Qt Wayland Compositor – na Fedorze pakiet `qt6-qtbase-private-devel`). Bez niej na Mesie ≥ 26
  aplikacje OpenGL/Qt Quick/GTK4 rysują programowo (llvmpipe): ok. 66% CPU zamiast kilku procent
  dla prostej animacji. Wtyczka działa, gdy Kafel jest klientem Wayland (sesja w cage); obsługuje
  formaty RGB z modyfikatorami (także kompresję DCC na AMD), bez formatów YUV (wideo przez GPU).
  `KAFEL_NO_DMABUF=1` wyłącza ją.
- XDG Autostart uruchamia wszystkie wpisy bez `OnlyShowIn` innych środowisk (zgodnie ze
  specyfikacją), bez warunków KDE/GNOME (`X-KDE-autostart-condition` itp.).
  Przy wylogowaniu Kafel wysyła SIGTERM do procesów, które sam uruchomił.
- Jeden monitor.

## Pomysły na dalsze kroki

1. Formaty YUV w `kafel-dmabuf` (sprzętowe dekodowanie wideo bez kopiowania).
2. Wiele monitorów w trybie KMS i zmiana rozdzielczości bez ponownego logowania.
3. Ekran blokady i logowania w tym samym stylu.
4. Panel „Ustawienia komputera” (pełnoekranowa aplikacja ustawień).
5. Przyciąganie okien do krawędzi (pół ekranu) i pełnoekranowe aplikacje „kafelkowe”.
6. Powiadomienia (org.freedesktop.Notifications) i zasobnik (StatusNotifierItem).
7. Pakiet .deb oraz integracja z dystrybucją IzzyOS (folder obok).

## Licencja

Kafel jest wolnym oprogramowaniem na licencji **GNU GPL w wersji 3 lub (według Twojego wyboru) dowolnej
późniejszej** (`GPL-3.0-or-later`) – pełny tekst w pliku [`LICENSE`](LICENSE). Licencję wyznacza m.in. użyty
moduł Qt Wayland Compositor (GPL-3.0).

Wyjątek: kod w katalogu `host/` wywodzi się z kompozytora [cage](https://github.com/cage-kiosk/cage) i zachowuje
licencję MIT (`host/LICENSE-cage`), zgodną z GPL.
