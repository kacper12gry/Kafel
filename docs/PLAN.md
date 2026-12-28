# Kafel – czego brakuje i plan rozwoju

Porównanie z Plasmą, GNOME i Windows na podstawie przeglądu kodu (2026-12-22, wersja 0.3.0; stan pozycji: 2026-12-24, wersja 0.5.0).
Podstawy są gotowe: okna, pulpity, blokada, portal ekranu, schowek, rysik, `wp_presentation`.
Brakuje głównie próby na prawdziwym sprzęcie (`docs/PROBA-NA-SPRZECIE.md`) (także czytnika ekranu z osobą, która go używa) i paczek.

Wielkość pracy: **M** mała, **Ś** średnia, **D** duża. Zrobione pozycje zaznaczaj `[x]`.

## 1. Najpilniejsze: można stracić dane

- [x] **Bezpieczne wylogowanie** (Ś) – programy dostają prośbę o zamknięcie i mogą zapytać o zapis
  (`qml/SessionEnd.qml`, 2026-12-22).
- [x] **Blokada przed uśpieniem** (M) – uśpienie czeka, aż ekran blokady jest na monitorze
  (`src/sessionevents.*`, 2026-12-22).
- [x] **Słaba bateria** (M) – dymek przy 15%, przy 5% odliczanie minuty i uśpienie (`qml/BatteryWatch.qml`,
  2026-12-22).

## 2. Codzienna praca

- [x] **Pendrive'y i dyski** (Ś) – montowanie, bezpieczne wysuwanie, nośniki zaszyfrowane (`src/disks.*`,
  `qml/DiskPrompt.qml`, 2026-12-22).
- [x] **Dyski, dalej** (Ś) – partycje dysków wbudowanych (np. Windows) w Plikach i w Ustawieniach → Miejsce na dysku, telefony i aparaty przez USB
  (`src/mtp/`, Kafel-Ui: `src/phones.*`), niesformatowane nośniki (2026-12-26). Formatowanie i partycje: Zarządzanie partycjami KDE – tak zdecydował
  użytkownik, własnego nie będzie. Z prawdziwym telefonem i aparatem jeszcze niesprawdzone. Zostaje: miniatury z telefonu, postęp wysyłania w Plikach poza opisem urządzenia.
- [x] **Własny agent polkit** (Ś) – okno hasła administratora rysuje Kafel (`src/polkitagent.*`, `qml/AuthDialog.qml`,
  2026-12-22).
- [x] **Parowanie Bluetooth z kodem PIN** (Ś) – własny agent i strona Bluetooth wprost na BlueZ (`src/bluetooth.*`,
  `qml/PairingDialog.qml`, 2026-12-22).
- [x] **Sieć** (Ś) – Wi-Fi (ukryte, WPA3, firmowe 802.1X), adresy IP, WireGuard i OpenVPN wprost na NetworkManagerze
  (`src/network.*`, `qml/settings/NetworkPage.qml`, 2026-12-22). Zostaje: hasła jednorazowe do VPN, hasła trzymane w cudzym portfelu, proxy, punkt dostępu.
- [x] **Dźwięk** (Ś) – własny klient PipeWire zamiast pactl i wpctl: głośność i wyjście każdego programu, gniazda, profile kart,
  klawisz mikrofonu (`src/audio.*`, `qml/settings/SoundPage.qml`, 2026-12-22). Wskaźnik używanego mikrofonu: ikony w zasobniku (Prywatność). Głośność do 150% i balans (2026-12-27).
- [x] **Powiadomienia** (Ś) – obrazki w danych (`image-data`), odpowiedź w dymku i z listy, dźwięki, reguły dla programów
  (`src/notifications.*`, `src/notedata.*`, `src/sounds.*`, `qml/NoteContent.qml`, `qml/settings/NotificationsPage.qml`, 2026-12-22).
  „Nie przeszkadzaj” według godzin i powiadomienia na ekranie blokady (2026-12-26). Pasek postępu i odnośniki w treści (2026-12-27).
- [x] **Własne skróty klawiszowe** (Ś) – zmiana skrótów Kafla i własne: program albo polecenie (`src/shortcuts.*`,
  `qml/settings/ShortcutsPage.qml`, 2026-12-22). Zostaje: Alt+Tab na innym klawiszu.
- [x] **Zasilanie** (M) – hibernacja, uśpienie po bezczynności, pokrywa i przycisk zasilania (`src/powercontrol.*`,
  `qml/PowerMenu.qml`, 2026-12-22). Ekran laptopa gaśnie z zamkniętą pokrywą, gdy jest drugi monitor (2026-12-26; tylko w maszynie).
  Zostaje: pomoc w przygotowaniu hibernacji (swap na dysku, wznawianie).
- [x] **Nagrywanie ekranu** (Ś) – ekran, obszar albo okno, dźwięk komputera i mikrofon, kursor, 30/60 kl./s, zapis przez ffmpeg
  (`src/recorder.*`, `src/recordwriter.*`, `src/recordaudio.*`, `qml/RecordPanel.qml`, 2026-12-22). Wstrzymanie i wznowienie (2026-12-26). Zostaje:
  obszar na dodatkowym monitorze.
- [x] **Magazyn haseł** (Ś) – bez własnego magazynu: portfel KDE (KWallet) otwierany hasłem z logowania, portal Secret dla Flatpaków,
  Chrome i programy Electron zapisują hasła w portfelu, stan w Ustawieniach → Użytkownicy (`src/wallet.*`, 2026-12-22).
  GNOME Keyring: bez osobnej obsługi.

## 3. Brakujące ustawienia

- [x] **Mysz i gładzik** (M) – szybkość, przyspieszenie, przewijanie, zamiana przycisków, stuknięcie, blokada przy
  pisaniu (`qml/settings/MousePage.qml`, 2026-12-22).
- [x] **Klawiatura** (M) – opóźnienie i tempo powtarzania, rola Caps Lock (2026-12-22).
- [x] **Klawiatura, dalej** (M) – diody Caps/Num/Scroll Lock, Num Lock po zalogowaniu, klawisz Compose; składanie znaków i martwe
  klawisze także w polach Kafla (`src/kms/kmsinput.*`, 2026-12-22).
- [x] **Data i czas** (M) – strefa, synchronizacja, ręczne ustawienie, format zegara i kalendarza
  (`qml/settings/DateTimePage.qml`, 2026-12-22).
- [x] **Użytkownicy** (Ś) – hasło, nazwa i obraz konta, nowe konta, odcisk palca (także odblokowanie ekranu), zmiana użytkownika
  (`src/accounts.*`, `src/passwordchange.*`, `src/fingerprint.*`, `qml/settings/UsersPage.qml`, 2026-12-22). Zostaje: logowanie
  automatyczne (zależy od menedżera logowania), usuwanie pojedynczego odcisku, hasło portfela KDE razem z hasłem konta.
- [x] **Drukarki** (Ś) – lista, stan i tusz, kolejka, strona testowa, dodawanie znalezionych i z adresu, także ze sterownikiem
  (`src/printers.*`, `src/ipp.*`, `qml/settings/PrintersPage.qml`, 2026-12-22). Zostaje: powiadomienia o wydrukach
  i braku papieru, domyślne opcje (format, dwustronnie), skanery.
- [x] **Prywatność** (Ś) – kto używa mikrofonu, kamery i położenia (ikony w zasobniku), zgody na położenie, uprawnienia
  i zgody programów z Flatpaka (`src/flatpakaccess.*`, `src/locationagent.*`, `src/camerawatch.*`,
  `qml/settings/PrivacyPage.qml`, 2026-12-22). Zostaje: pojedyncze katalogi i szyny D-Bus (jak Flatseal), historia
  ostatnio używanych plików, mikrofon otwarty wprost przez ALSA.
- [x] **Pozostałe** (M/Ś) – czcionki, wybór i rozmiar kursora (od razu, także sprzętowy), zajętość dysku z opróżnianiem kosza,
  aktualizacje systemu (PackageKit, instalacja przy uruchamianiu) i programów z Flatpaka (`src/storageusage.*`,
  `src/updates.*`, `src/cursortheme.*`, `src/sharedconfig.*`, 2026-12-22). Powiadomienie o nowych
  aktualizacjach raz dziennie (`src/updatewatch.*`, 2026-12-27). Zostaje: oprogramowanie układowe (fwupd), kursor w trybie programowym, wygładzanie czcionek.

## 4. Monitory i obraz

- [x] Zmiana rozdzielczości i częstotliwości bez ponownego logowania, z powrotem po 20 s bez potwierdzenia
  (`src/kms/kmsoutputs.*`, `Kms::setMode`, 2026-12-22). Przy okazji: mysz, dotyk i rysik przy skali powyżej 100%.
- [x] Zmiana układu ekranów (kolejność, główny, wyłączony) i skali bez ponownego logowania (D). Układ z potwierdzeniem
  jak rozdzielczość, skala od razu (`KmsOutputs::SetLayout`, `Kms::moveShellTo`, `Displays::setScale`, 2026-12-22).
- [x] Osobna skala dla każdego ekranu (D) – `Displays::setScales`, `SystemConfig.displayScales` (2026-12-22).
- [ ] Pasek zadań na każdym ekranie (Ś).
- [x] Udostępnianie wybranego monitora (Ś) – wybór w oknie portalu, nazwy na monitorach, strumień zostaje przy swoim
  monitorze po zamianie głównego (`ScreenCastPortal::refreshScreens`, `FrameGrabber::setWindow`, 2026-12-23).
- [x] Obracanie ekranu, także automatyczne z czujnika (Ś) – obraca karta graficzna przed oddaniem klatki, czujnik przez
  iio-sensor-proxy, blokada w zasobniku (`src/kms/rotatedtarget.*`, `src/screenrotation.*`, 2026-12-23).
- [x] Klonowanie obrazu (Ś) – ekran powtarza obraz głównego, także przy innej rozdzielczości, skali i obrocie; dotyk na
  kopii działa (`src/screenmirror.*`, `qml/MirrorScreen.qml`, `ActiveScreens::setMirrors`, 2026-12-23).
- [ ] VRR (Ś), profile ICC (D), HDR (D) – tryb atomic KMS jest wyłączony, a HDR go wymaga.
- [x] Bezpośrednie wyświetlanie pełnego ekranu (D) – mniejsze zużycie baterii przy wideo. Bufor programu w rozmiarze
  ekranu idzie page flipem na kartę, sceny Kafel wtedy nie rysuje (`src/kms/directscanout.*`, `src/kms/scanout.h`, 2026-12-23).
- [x] …także wideo YUV w podpowierzchni i w innym rozmiarze niż ekran (Ś) – skalowanie i barwy na płaszczyźnie karty,
  pasy obok filmu muszą być czarne (`DirectScanout::fits`, `KafelKmsScreen::placePlane`, 2026-12-23).

## 5. Zgodność z programami

Protokoły Wayland:

- [x] `wp_fifo_v1` i `wp_commit_timing_v1` (Ś) – równe tempo klatek: kolejka commitów powierzchni (`src/framequeue.*`, 2026-12-23).
- [x] `xdg_foreign` i `xdg_dialog` (M) – okna portali przypięte do programu (`src/xdgforeign.*`, v1 i v2; `xdg_dialog` daje
  Qt), dialog przechodzi na pulpit i monitor rodzica, za duże nowe okno mieści się nad paskiem (2026-12-23).
- [x] `content_type`, `tearing_control` (M) – gry i wideo (`src/surfacehints.*`): gra bez synchronizacji pionowej na pełnym
  ekranie zmienia obraz od razu, telewizor na HDMI dostaje rodzaj treści (2026-12-23; na prawdziwej karcie do sprawdzenia).
- [x] `input_method_v2` (D, 2026-12-27) – fcitx5/IBus: chiński, japoński, koreański (`src/inputmethod.*`, `qml/InputPopups.qml`), wybór
  w Ustawieniach → Klawiatura. Z fcitx5 sprawdzone w teście, na prawdziwym sprzęcie jeszcze nie.
- [ ] `layer-shell` (D) – zewnętrzne paski i nakładki; do decyzji, pasek Kafla go nie potrzebuje.

Portale:

- [x] GlobalShortcuts (Ś) – np. „naciśnij i mów” w Discordzie (`src/portal/globalshortcutsportal.*`, `qml/ShortcutAsk.qml`); programy
  z menu i autostartu we własnych jednostkach systemd, żeby portal znał ich nazwy (2026-12-23).
- [x] Background (M, 2026-12-25) – programy z Flatpaka bez okna: Kafel mówi portalowi, kto ma okna, i pyta w powiadomieniu
  (`src/portal/backgroundportal.*`, `qml/BackgroundApps.qml`).
- [x] Settings (M, 2026-12-27) – jasny/ciemny, akcent, kontrast i mniej animacji wprost z Kafla, także bez portalu KDE i GTK
  (`src/portal/settingsportal.*`).
- [x] RemoteDesktop (D, 2026-12-27) – mysz i klawiatura dla programu z daleka, z obrazem albo bez (`src/portal/screencastportal.*`,
  `src/remoteinput.h`), także przez `ConnectToEIS` – własny serwer protokołu EI (`src/portal/eisserver.*`). Prawdziwy KDE Connect
  sprawdzony w maszynie (drugi egzemplarz jako telefon); z telefonem i RustDeskiem jeszcze nie. Bez dotyku i schowka.
- [x] InputCapture (D, 2026-12-28) – jedna mysz i klawiatura dla kilku komputerów (`src/portal/inputcaptureportal.*`): krawędź ekranu
  prowadzi na drugi komputer, Super+Esc wraca. Input Leap i Deskflow sprawdzone w maszynie; na dwóch prawdziwych komputerach,
  z kilkoma monitorami i skalą jeszcze nie. Bez dotyku, gestów i schowka.
- [x] Własny wybór plików (D, 2026-12-24) – okno z Kafel-Pliki (`kafel-pliki --portal`); gdy Plików nie ma, okno KDE lub GTK.
  Z prawdziwym Firefoksem i Flatpakiem jeszcze niesprawdzone.

## 6. Dostępność i języki

- [x] **Czytnik ekranu** (D, 2026-12-27) – nazwy i role kontrolek w Kafel.Ui, a przez to w Ustawieniach, Plikach, Zdjęciach i Edytorze
  (`scripts/test-accessibility.sh`); uruchamianie Orki, klawisze poleceń i zdania powłoki (`src/screenreader.*`, `qml/Narrator.qml`,
  `scripts/test-screenreader.sh`, prawdziwa Orca: `scripts/test-vm.sh reader`). Nie robi: poruszania się klawiaturą po pasku zadań
  i zasobniku, przycisków zasilania na ekranie blokady z klawiatury, czytania pod wskaźnikiem myszy (`org.freedesktop.a11y.PointerLocator`).
- [x] **Menu z klawiatury** (M, 2026-12-27) – strzałki, Home, End, Enter i spacja we wszystkich menu na `MenuList`; menu okna pod Alt+spacja;
  podpowiedzi na przyciskach z samą ikoną.
- [x] **Lupa, wysoki kontrast, mniej animacji** (Ś, 2026-12-23) – `qml/Magnifier.qml`, `Style.highContrast` i `Style.ms()`; kontrast i animacje także w programach GTK, Qt i KDE.
- [x] **Klawisze trwałe i mysz z klawiatury** (Ś, 2026-12-23) – `src/keyassist.*`; tylko w sesji KMS.
- [x] **Tłumaczenia** (D) – polski i angielski, własny mechanizm (`Translator` w Kafel-Ui, `i18n/*.json`), wybór języka w Ustawieniach, test pilnuje braków. Kafel-Pliki też.

## 7. Własne programy

- [x] **Menedżer plików** (D, 2026-12-24) – Kafel-Pliki, osobne repozytorium: karty i dwa panele, kosz, archiwa (też z hasłem),
  udziały sieciowe, własne ikony i wygląd katalogów, szybki podgląd, zmiana wielu nazw. Zostaje: lista w jego README.
- [x] Przeglądarka zdjęć: `kafel-zdjecia` w repozytorium Kafel-Pliki.
- [x] Edytor tekstu: `kafel-edytor` w repozytorium Kafel-Pliki.
- [x] Pliki z katalogu Pulpit na pulpicie (D, 2026-12-27) – rysuje je `kafel-pliki --desktop` w osobnym procesie, Kafel kładzie jego okno
  pod innymi (`src/desktopfiles.*`, `qml/DesktopLayer.qml`); domyślnie wyłączone, włącza się w Ustawieniach → Wygląd. Tylko na ekranie głównym, ikon nie da się
  ustawić w dowolnym miejscu.
- [x] Terminal (D, 2026-12-28): `kafel-terminal` w repozytorium Kafel-Pliki, własny od sekwencji sterujących po rysowanie. Bez dzielenia
  karty, obrazów, OSC 52 i czytania treści przez czytnik ekranu.
- [x] Menedżer zadań: procesor, pamięć, dysk, sieć i procesy (`src/processes.*`, `scripts/test-task-manager.sh`).

Zamiast brakujących wystarczą na razie programy KDE lub GNOME.

## 8. Stabilność i wydawanie

- [x] Podział `qml/ShellWindow.qml` (z 2383 do 1367 wierszy, 17 nowych plików) przed większymi zmianami (Ś, 2026-12-23).
- [x] Dwa niestabilne scenariusze w `scripts/test-windows.sh` (M) – test chwytał okno w trakcie otwierania (2026-12-23).
- [ ] Automatyczne budowanie i testy (CI) (Ś) – odłożone (2026-12-23).
- [ ] Paczka COPR, potem AUR (Ś).
- [x] Przywracanie okien po zalogowaniu (Ś, 2026-12-23) – `qml/WindowRestore.qml`, `src/sessionstore.*`; do włączenia w Ustawieniach → Autostart. Bez protokołu `xdg-session-management` (programy z kilkoma oknami w jednym procesie odtwarzają je same).
- [x] Przetrwanie awarii (D, 2026-12-25) – `kafel-guard` trzyma gniazdo Wayland i uruchamia Kafla ponownie; programy Qt zostają, resztę
  Kafel otwiera od nowa na dawnych miejscach, zablokowany ekran zostaje zablokowany. Nie obejmuje zawieszenia (proces działa, ale nie odpowiada).
- [x] Programy Qt Quick przy stylu „Kafel” i Fusion (M, 2026-12-25) – Spectacle i Okular dla telefonów nie otwierały okna, bo
  `QT_STYLE_OVERRIDE` jest dla nich nazwą modułu QML. Styl podaje teraz wtyczka motywu platformy (`src/qtstyle/kafeltheme.cpp`).
- [x] Postęp i licznik na ikonie paska zadań (M, 2026-12-25) – `com.canonical.Unity.LauncherEntry` (odliczanie w Spectacle, pobieranie,
  nieprzeczytane); licznik także na kafelku (`src/launcherentries.*`, `qml/CountBadge.qml`). Kafel-Pliki pokazują tak kopiowanie.
- [x] Kopiowanie i inne długie operacje programów KDE (Ś, 2026-12-25) – `org.kde.JobViewServerV2` (`src/jobviews.*`): karta z postępem,
  wstrzymaniem i anulowaniem w rogu i na liście powiadomień, postęp na ikonie programu, powiadomienie po błędzie i po dłuższej pracy.
  Kopiowanie wstrzymuje też uśpienie (nazwa `org.freedesktop.PowerManagement.Inhibit`). Sprawdzone z prawdziwym Dolphinem w maszynie, także po awarii Kafla w trakcie kopiowania.
- [x] Przegląd całego kodu (D, 2026-12-25) – Kafel, Kafel-Ui i Kafel-Pliki, też z kontrolą pamięci (ASAN). Naprawione m.in.: hasło z ekranu
  blokady mogło trafić do programu, zakończenie albo zamrożenie pulpitu przez program (ikona w zasobniku, schowek, obrazek powiadomienia, tytuł
  okna, bufor zrzutu), udostępnianie ekranu po restarcie PipeWire i przy wolnym starcie obok innego pulpitu, zgoda na nagrywanie spoza portalu
  ważna dla każdego programu zamiast tylko dla tego, o który pytano, klawiatura ekranowa pisząca do programu za ekranem Start. Zasady na przyszłość: ROZWOJ.md, „Dane i klawisze programów”.
- [x] Portal `Inhibit.CreateMonitor` (M, 2026-12-25) – programy z Flatpaka dowiadują się o blokadzie ekranu i końcu sesji.

## Proponowana kolejność

Stan 2026-12-24: punkty 1–3 zrobione poza paskiem na każdym ekranie (odłożony), z punktu 4 zostają COPR i CI (odłożone),
z punktu 5 – HDR (pominięty). **Teraz:** próba na laptopie i poprawki po niej.

1. **0.4, bezpieczeństwo i codzienność:** cała część 1, mysz i klawiatura, pendrive'y, agent polkit.
2. **0.5, programy i gry:** fifo i commit-timing, `xdg_foreign`, GlobalShortcuts, głośność programów, własne skróty.
3. **0.6, monitory:** podział `ShellWindow.qml`, zmiany na żywo, skala na ekran, obracanie.
4. **0.7, dla innych ludzi:** tłumaczenia, dostępność, COPR, CI.
5. **1.0:** menedżer plików, wybór plików, HDR.
