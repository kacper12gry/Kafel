# Kafel

**Kafel** to środowisko graficzne dla Linuksa z pełnoekranowym, kafelkowym ekranem Start, paskiem bocznym i obsługą dotyku.
Układem nawiązuje do Windows 8.1, ale ma własną nazwę, logo i grafikę. Jest samodzielnym **kompozytorem Wayland** napisanym
w C++ i Qt 6/QML: sam rysuje na karcie graficznej, zarządza oknami i powłoką. Interfejs jest po polsku i angielsku.

[English](#english) · [Funkcje](docs/FUNKCJE.md) · [Instalacja](#instalacja) · [Skróty](#najważniejsze-skróty) · [Ograniczenia](#znane-ograniczenia) · [Dla programistów](docs/ROZWOJ.md)

![Ekran Start](docs/zrzuty/start.png)

> **Stan: wczesna wersja (0.7).** Spodziewaj się błędów i zostaw sobie drugi pulpit, do którego możesz wrócić.
> Kafel powstaje na Fedorze 44 i jednym laptopie z grafiką AMD i ekranem dotykowym. Większość funkcji sprawdzają testy automatyczne
> i maszyna wirtualna, a na prawdziwym sprzęcie tylko część ([lista prób](docs/PROBA-NA-SPRZECIE.md)).
> [Zgłoszenia błędów](../../issues) są mile widziane.

## Co potrafi

- **Ekran Start** – kafelki w czterech rozmiarach i grupach, żywe kafelki, wyszukiwanie programów, ustawień i plików od pierwszej litery, kalkulator.
- **Okna** – przyciąganie do połówek i ćwiartek, pulpity wirtualne, Alt+Tab z miniaturami, kilka monitorów, menedżer zadań.
- **Dotyk i tryb tabletu** – gesty, własna klawiatura ekranowa z polskimi znakami, obracanie ekranu, rysik.
- **Ustawienia** – sieć, dźwięk, Bluetooth, drukarki, wyświetlacz, zasilanie, użytkownicy, skróty, wygląd i reszta w jednej aplikacji.
- **Na co dzień** – powiadomienia, historia schowka, zrzuty i nagrywanie ekranu, światło nocne, pendrive'y i telefony, usypianie, ekran blokady.
- **Dostępność** – lupa, wysoki kontrast, klawisze trwałe, wskaźnik z klawiatury, czytnik ekranu Orca.
- **Zgodność** – programy Wayland, X11 (przez `xwayland-satellite`) i Flatpak; udostępnianie ekranu i zdalne sterowanie zawsze za zgodą.
- **Spójny wygląd** – tryb jasny i ciemny oraz kolor akcentu także w programach Qt i GTK, tylko w sesji Kafla.

Wszystko, ze szczegółami: [docs/FUNKCJE.md](docs/FUNKCJE.md).

## Programy

Menedżer plików, przeglądarka zdjęć, edytor tekstu i terminal są w osobnym repozytorium
[Kafel-Pliki](https://github.com/kacper12gry/Kafel-Pliki). Są opcjonalne: Kafel działa też z programami KDE, GNOME i każdymi innymi.

![Pliki, Zdjęcia, Edytor tekstu i Terminal w czterech rogach ekranu](docs/zrzuty/programy.png)

<details>
<summary><b>Więcej zrzutów ekranu</b></summary>

| Tryb jasny | Tryb ciemny |
|---|---|
| ![Pulpit w trybie jasnym: Ustawienia i program Qt obok siebie](docs/zrzuty/pulpit-jasny.png) | ![Pulpit w trybie ciemnym](docs/zrzuty/pulpit-ciemny.png) |

![Ekran blokady](docs/zrzuty/blokada.png)

| Zasobnik: jasność ekranu | Menu okna |
|---|---|
| ![Panel jasności w zasobniku nad paskiem zadań](docs/zrzuty/zasobnik.png) | ![Menu okna z przyciąganiem i pulpitami](docs/zrzuty/menu-okna.png) |
| **Alt+Tab** | **Kalendarz w zasobniku** |
| ![Przełączanie okien z miniaturami](docs/zrzuty/alttab.png) | ![Kalendarz po kliknięciu zegara](docs/zrzuty/kalendarz.png) |
| **Tryb tabletu: lista okien** | **Klawiatura ekranowa** |
| ![Tryb tabletu z listą otwartych okien z boku](docs/zrzuty/tablet-lista.png) | ![Klawiatura ekranowa przy polu tekstowym w trybie tabletu](docs/zrzuty/klawiatura.png) |

![Ustawienia: Dostępność](docs/zrzuty/ustawienia.png)

![Dwa monitory: Ustawienia na ekranie głównym, program Qt na drugim](docs/zrzuty/monitory.png)

</details>

## Wymagania

- Linux z systemd-logind i kartą graficzną **Intel** albo **AMD**. NVIDIA tylko na sterowniku Nouveau; sterownik własnościowy nie jest wspierany.
- Qt 6.5 lub nowsze z modułem Qt Wayland Compositor, CMake 3.21 lub nowszy, kompilator C++17.

Gotowych paczek jeszcze nie ma, Kafel buduje się ze źródeł. Sprawdzone budowanie:

| Dystrybucja | Qt | Uwagi |
|---|---|---|
| Fedora 44/45 | 6.11 | wszystko z repozytorium |
| Arch Linux | 6.12 | wszystko z repozytorium |
| openSUSE Tumbleweed | 6.12 | wszystko z repozytorium |
| Ubuntu 26.04 LTS | 6.10 | programy X11: `xwayland-satellite` ze źródeł (`cargo install`) |
| Debian 13 | 6.8 | programy X11: `xwayland-satellite` ze źródeł |

## Instalacja

Zainstaluj `git`, a potem:

```bash
mkdir -p ~/kafel && cd ~/kafel          # obok Kafla znajdą się tu jeszcze dwa repozytoria
git clone https://github.com/kacper12gry/Kafel.git
cd Kafel
scripts/install.sh
```

Skrypt pokazuje każdy krok i nie uruchamia się go przez `sudo` – sam poprosi o hasło, gdy będzie potrzebne. Po kolei:

1. instaluje brakujące pakiety na Fedorze, Arch, openSUSE, Debianie i Ubuntu (menedżer pakietów pyta o zgodę),
2. pobiera do katalogu obok [Kafel-Ui](https://github.com/kacper12gry/Kafel-Ui) i [Kafel-Pliki](https://github.com/kacper12gry/Kafel-Pliki),
3. buduje wszystko i sprawdza, czy sesja będzie mogła działać (kilka do kilkunastu minut),
4. kopiuje pliki do `/usr/local` i dodaje sesję „Kafel” na ekranie logowania. Inne pulpity zostają bez zmian.

| | |
|---|---|
| `scripts/install.sh --no-apps` | bez Plików, Zdjęć, Edytora tekstu i Terminala |
| `scripts/install.sh --update` | nowa wersja wszystkich trzech repozytoriów; także po aktualizacji Qt w systemie |
| `scripts/uninstall.sh` | usuwa Kafla i jego programy, ustawienia w `~/.config/kafel` zostają |

Na innej dystrybucji zainstaluj zależności samodzielnie (listy: [`install-lib.sh`](https://github.com/kacper12gry/Kafel-Ui/blob/main/scripts/install-lib.sh))
i dodaj `--no-deps`.

### Uruchomienie i wyjście

- **Z ekranu logowania:** wyloguj się i wybierz sesję **Kafel**.
- **Na próbę, bez wylogowania:** przejdź na konsolę (Ctrl+Alt+F3), zaloguj się i wpisz `kafel-session`. Do poprzedniego pulpitu
  wrócisz przez Ctrl+Alt+F1 albo F2.
- **Wyjście:** Start → przycisk zasilania → Wyloguj. Programy mogą wtedy zapytać o niezapisane zmiany.
- **Wyjście awaryjne, bez pytania:** Ctrl+Alt+Backspace albo `kafel --quit` z innego terminala.

Gdy coś nie działa, zajrzyj do dziennika `~/.local/state/kafel/session.log`. Dołącz go też do zgłoszenia, ale najpierw przejrzyj,
czy nie ma w nim prywatnych danych.

## Najważniejsze skróty

To skróty domyślne. Zmienisz je i dodasz własne w **Ustawienia → Skróty klawiszowe**.

| Akcja | Skrót / gest |
|---|---|
| Ekran Start | **Super**, przycisk na pasku zadań, lewy dolny róg ekranu |
| Wyszukiwanie | zacznij pisać na ekranie Start, **Super+S** |
| Pasek boczny | **Super+C**, prawy górny/dolny róg, przesunięcie od prawej krawędzi |
| Ustawienia | **Super+I** |
| Pulpit | **Super+D** |
| Przełączanie okien | **Alt+Tab**, **Super+Tab** (poprzednia aplikacja) |
| Przyciąganie okien | przeciągnij pasek tytułu do krawędzi lub narożnika, **Super+←/→/↑/↓** |
| Lista okien (tryb tabletu) | przeciągnięcie od lewej krawędzi, przycisk obok Start na pasku zadań |
| Okno na inny monitor | przeciągnij je na drugi ekran, **Super+Shift+←/→** |
| Pulpity wirtualne | **Ctrl+Alt+←/→**, okno na inny pulpit: **Ctrl+Alt+Shift+←/→** (albo Super+Ctrl+Shift+←/→) |
| Uruchom | **Super+R**, **Alt+F2** |
| Historia schowka | **Super+V** (strzałki, Enter wkleja do okna, Delete usuwa) |
| Menedżer zadań | **Ctrl+Shift+Esc** |
| Blokada ekranu | **Super+L** |
| Przywrócenie skrótów Kafla | **Super+Esc** (gdy przejęła je maszyna wirtualna albo zdalny pulpit; także powrót myszy i klawiatury z drugiego komputera) |
| Odtwarzacz | klawisze ⏯ ⏭ ⏮ ⏹ (działający odtwarzacz MPRIS; inaczej trafiają do programu) |
| Zrzut ekranu | **Print** (cały ekran), **Alt+Print** (okno), **Shift+Print** (obszar) → `~/Obrazy/Zrzuty ekranu/` i schowek |
| Nagrywanie ekranu | **Super+Shift+R** (początek i koniec) → `~/Wideo/Nagrania ekranu/` |
| Zamknij okno | **Alt+F4** |
| Menu okna | **Alt+spacja**, dalej strzałki i Enter |
| Gesty | 3 palce w górę – Start, w dół – pulpit, w bok – pulpit wirtualny; 4 palce – poprzednia aplikacja |

## Znane ograniczenia

- Kilka monitorów: ekran Start, pasek zadań i paski boczne są tylko na ekranie głównym. Każdy ekran ma
  własną skalę, ale programy X11 mają jedną dla wszystkich. Okno przeciągane przez granicę ekranów widać w danej chwili na jednym z nich. Tryb programowy
  (zapasowy, bez GPU) obsługuje jeden ekran.
- Programy X11 wymagają `xwayland-satellite`; przy skalowaniu powyżej 100% mogą być rozmyte (tak jak starsze
  programy Wayland bez skali ułamkowej – rysują w skali 2, a Kafel je zmniejsza).
- Rysik: bez przycisków, pierścieni i pasków na samym tablecie graficznym (pady) – działa sam rysik (i gumka).
- Formaty wideo YUV upakowane (YUYV, UYVY, AYUV) nie idą przez GPU – programy wysyłają wtedy inny format;
  NV12, P010 i YUV420/444 są obsługiwane.

## Dla programistów

- [`docs/ROZWOJ.md`](docs/ROZWOJ.md) – budowa, budowanie w kontenerze i testy.
- [`docs/PLAN.md`](docs/PLAN.md) – co zrobione i czego brakuje.
- [Kafel-Ui](https://github.com/kacper12gry/Kafel-Ui) – wspólne komponenty i zasady tłumaczeń. Kod i komentarze są po polsku.

## English

Kafel is a Wayland desktop environment for Linux with a full-screen tiled Start screen, touch gestures and a tablet mode. The layout is
inspired by Windows 8.1; the name, logo and artwork are its own. It is a standalone compositor written in C++ and Qt 6/QML, and the
user interface is available in Polish and English.

**Status: early version (0.7).** Expect bugs and keep another desktop installed. It is developed on Fedora 44 and one AMD laptop; most features
are checked by automated tests and in a virtual machine, only some on real hardware. Intel and AMD graphics are supported, NVIDIA only
with the Nouveau driver. There are no packages yet.

To install it on Fedora, Arch, openSUSE, Debian or Ubuntu, install `git`, then:

```bash
mkdir -p ~/kafel && cd ~/kafel
git clone https://github.com/kacper12gry/Kafel.git
cd Kafel
scripts/install.sh          # packages, the other two repositories, build, install to /usr/local; not with sudo
```

Update with `scripts/install.sh --update`, remove with `scripts/uninstall.sh`. Log out and pick the **Kafel** session. To leave: Start → power button → log out, or Ctrl+Alt+Backspace in an emergency (this does not ask
about unsaved work). The file manager, photo viewer, text editor and terminal are in
[Kafel-Pliki](https://github.com/kacper12gry/Kafel-Pliki). The documentation is in Polish; bug reports in English are welcome.

## Licencja

Kafel jest wolnym oprogramowaniem na licencji **GNU GPL w wersji 3 lub (według Twojego wyboru) dowolnej
późniejszej** (`GPL-3.0-or-later`) – pełny tekst w pliku [`LICENSE`](LICENSE). Licencję wyznacza m.in. użyty
moduł Qt Wayland Compositor (GPL-3.0).

Windows jest znakiem towarowym firmy Microsoft. Kafel nie jest z nią związany i nie zawiera jej kodu ani grafik.
