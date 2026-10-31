# Kafel

Środowisko graficzne z kafelkowym, pełnoekranowym ekranem Start (inspirowane układem
Windows 8.1, z własną nazwą, logo i grafiką). Kafel jest **kompozytorem Wayland** –
sam zarządza oknami, rysuje ich dekoracje i powłokę (ekran Start, pasek zadań, pasek boczny).

## Architektura

Jeden proces: C++ (Qt 6) + QML, oparty o **Qt Wayland Compositor**.

| Plik | Rola |
|---|---|
| `src/main.cpp` | start aplikacji, rejestracja usług dla QML |
| `src/appmodel.*` | lista aplikacji z plików `.desktop` (XDG, lokalizacja `Name[pl]`) |
| `src/launcher.*` | uruchamianie programów jako klientów Wayland, gniazdo `kafel-N`, zasilanie |
| `src/startlayout.*` | zapis układu ekranu Start i ustawień w `~/.config/kafel/start.json` |
| `src/sysinfo.*` | dane dla żywych kafelków (pamięć, czas pracy, CPU) |
| `src/keyfilter.*` | globalne skróty (Super, Super+litera, Alt+F4) przed przekazaniem do aplikacji |
| `qml/Main.qml` | kompozytor: wyjście, xdg-shell, xdg-decoration (dekoracje po stronie serwera) |
| `qml/ShellWindow.qml` | warstwy powłoki, zarządzanie oknami i fokusem, skróty |
| `qml/WindowChrome.qml` | ramka okna: pasek tytułu, przyciski, przesuwanie, zmiana rozmiaru, maksymalizacja |
| `qml/StartScreen.qml` | ekran Start: grupy kafelków, przeciąganie, zaznaczanie, wyszukiwanie |
| `qml/Tile.qml`, `qml/LiveTile.qml` | kafelki (4 rozmiary) i żywe kafelki (zegar, kalendarz, system) |
| `qml/AllApps.qml` | widok „Aplikacje” (alfabetycznie) + wyniki wyszukiwania |
| `qml/AppBar.qml` | dolny pasek poleceń zaznaczonego kafelka |
| `qml/Charms.qml`, `qml/SidePane.qml` | pasek boczny z prawej krawędzi i panele (Ustawienia, Urządzenia, Udostępnij) |
| `qml/Taskbar.qml` | pasek zadań pulpitu |
| `qml/KTheme.qml` | kolory, siatka kafelków, czcionki |

## Budowanie i uruchamianie

Kompilacja odbywa się w kontenerze `debian` (Qt 6.8, Debian 13):

```bash
scripts/build.sh                 # -> build/kafel
scripts/run-nested.sh            # Kafel w oknie, w bieżącej sesji (przez distrobox)
scripts/test-headless.sh OUT < kroki   # test bez ekranu (Xvfb) ze zrzutami ekranu
```

Zależności (Debian): `qt6-base-dev qt6-declarative-dev qt6-wayland-dev qt6-wayland
qml6-module-qtwayland-compositor qml6-module-qtquick qml6-module-qtquick-shapes
qml6-module-qtquick-controls qml6-module-qtqml-workerscript cmake g++ breeze-icon-theme fonts-noto-core`.

Sesja na prawdziwym sprzęcie: `cmake --install build` instaluje `kafel`, `kafel-session`
i wpis `wayland-sessions/kafel.desktop` – Kafel pojawi się w menedżerze logowania (SDDM/GDM).
W tym trybie działa na DRM/KMS przez `eglfs_kms`.

## Obsługa

| Akcja | Jak |
|---|---|
| Ekran Start | klawisz **Super**, przycisk na pasku zadań, lewy dolny róg |
| Wyszukiwanie | zacznij pisać na ekranie Start, **Super+Q/S**, ikona lupy |
| Wszystkie aplikacje | strzałka w lewym dolnym rogu ekranu Start |
| Opcje kafelka | prawy przycisk (lub przytrzymanie) → pasek poleceń: odepnij, rozmiar, nowa grupa |
| Przenoszenie kafelka | przeciągnij (także do innej grupy lub za ostatnią – nowa grupa) |
| Nazwa grupy | kliknij nagłówek grupy i wpisz nową |
| Przypięcie aplikacji | prawy przycisk na aplikacji w widoku „Aplikacje” |
| Pasek boczny | prawy górny/dolny róg, potem ruch wzdłuż krawędzi; **Super+C** |
| Ustawienia | pasek boczny → Ustawienia, **Super+I** (kolor akcentu, tło Start, zasilanie) |
| Pulpit | **Super+D**, wąski pasek w prawym rogu paska zadań |
| Poprzednia aplikacja | lewy górny róg, **Super+Tab** |
| Zamknij okno | **Alt+F4**, środkowy przycisk na pasku zadań |

## Stan i ograniczenia (v0.1)

Przetestowane (Xvfb): ekran Start z żywymi kafelkami, widok aplikacji, wyszukiwanie,
pasek poleceń, zmiana rozmiaru kafelków, przeciąganie między grupami, okna klientów Qt
z dekoracjami serwera, przesuwanie/maksymalizacja/przywracanie, pasek zadań, klawisz Super,
pasek boczny, panel ustawień (zmiana akcentu i tła na żywo).

Ograniczenia:
- **Wersje protokołów Qt 6.8**: `wl_seat` v4 i `wl_data_device_manager` v1. Część nowszych
  klientów odmawia działania (np. terminal **foot**, **weston-terminal**). Aplikacje Qt/KDE
  działają (np. Konsole jako terminal).
- Brak **XWayland** – działają tylko aplikacje natywne Wayland.
- Brak integracji z **logind** w trybie KMS – użytkownik potrzebuje dostępu do `/dev/dri`
  i `/dev/input` (grupy `video`, `input`). Nie testowane jeszcze na prawdziwym sprzęcie.
- Jeden monitor, brak ekranu blokady, powiadomień, zasobnika systemowego, schowka między aplikacjami.
- Przeciąganie kafelków: precyzja miejsca wstawienia w grupie do dopracowania.

## Pomysły na dalsze kroki

1. Sesja na sprzęcie (KMS) i obsługa logind/seatd.
2. Ekran blokady i logowania w tym samym stylu.
3. Panel „Ustawienia komputera” (pełnoekranowa aplikacja ustawień).
4. Przyciąganie okien do krawędzi (pół ekranu) i pełnoekranowe aplikacje „kafelkowe”.
5. Powiadomienia (org.freedesktop.Notifications) i zasobnik (StatusNotifierItem).
6. Pakiet .deb oraz integracja z dystrybucją IzzyOS (folder obok).
