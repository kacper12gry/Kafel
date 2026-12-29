# Co potrafi Kafel

Pełna lista funkcji. Skrót, instalacja i znane ograniczenia: [README](../README.md).

- **Ekran Start** – własna skala niezależna od reszty pulpitu, grupy kafelków w czterech rozmiarach, żywe kafelki (zegar, kalendarz, komputer,
  multimedia – co gra, okładka i sterowanie odtwarzaczem, zdjęcia z folderu Obrazy, miniatury okien; „Dodaj kafelek” na pasku poleceń),
  przeciąganie, widok grup (zoom semantyczny), lista wszystkich aplikacji.
- **Wyszukiwanie** od pierwszej litery: aplikacje, pojedyncze ustawienia (otwierane na właściwej stronie), pliki z katalogu domowego,
  polecenia i kalkulator (`2+3*4`, `sqrt(2)`, `15%` – Enter kopiuje wynik).
- **Okna** – dekoracje rysowane przez Kafla, przyciąganie do połówek i ćwiartek ekranu (myszą i Super+strzałki),
  pulpity wirtualne, Alt+Tab z miniaturami, menedżer zadań (programy, procesy, wykresy procesora, pamięci, dysku i sieci), wykrywanie programów, które nie odpowiadają.
- **Tryb tabletu** – programy na całym ekranie, jeden na raz (okno o stałym rozmiarze – na środku); pozostałe
  na liście okien z boku z podglądem (przeciągnięcie od lewej krawędzi albo przycisk obok Start), stuknięcie
  przełącza, przesunięcie karty w bok zamyka program; po zamknięciu ostatniego okna wraca ekran Start. Włącza się
  sam po złożeniu laptopa 2 w 1, ręcznie – przełącznikiem w zasobniku albo w Ustawieniach → Gesty.
- **Kilka monitorów** – ekrany obok siebie, podłączanie i odłączanie w trakcie pracy (okna wracają wtedy na ekran
  główny); okno przechodzi na inny ekran przeciągnięciem albo Super+Shift+←/→ i dostaje jego rozmiar
  (maksymalizacja, przyciąganie, pełny ekran). W Ustawieniach: kolejność ekranów, ekran główny, kopia głównego (rzutnik), wyłączenie ekranu
  i rozdzielczość każdego z osobna – zmienia się od razu, a bez potwierdzenia wraca poprzednia.
- **Pasek zadań i zasobnik** – przypinanie, grupy okien z podglądem, sieć, dźwięk, jasność, bateria i tryb
  zasilania, powiadomienia (z „Nie przeszkadzaj”, także o stałych godzinach; na ekranie blokady sama liczba, nazwy programów albo treść; kliknięcie dymka otwiera to, czego dotyczy – np. rozmowę,
  przyciski akcji programu), ikony programów działających w tle. Klawisze multimediów sterują odtwarzaczem
  (MPRIS), z podpowiedzią, co gra.
- **Pasek boczny i gesty** – gesty od krawędzi ekranu dotykowego, gesty 3 i 4 palcami na gładziku i ekranie.
- **Ekran blokady** – kurtyna z zegarem i stanem komputera, logowanie hasłem konta (PAM), ostrzeżenie o Caps Lock.
  Wygaszanie ekranu po bezczynności (wyłączenie wyjścia); blokada i wygaszanie czekają, gdy oglądasz film
  (przeglądarka, mpv, VLC, programy we Flatpaku).
- **Klawiatura ekranowa** – własna, w stylu Windows 8, z polskimi znakami (przytrzymaj literę: a→ą, l→ł…);
  w trybie tabletu (laptop 2 w 1) pokazuje się sama przy polu tekstowym – także przy haśle na ekranie blokady, poza nim po dotknięciu pola palcem;
  przycisk w zasobniku na urządzeniach z ekranem dotykowym. Okna nie zmieniają rozmiaru: ekran podjeżdża tak, żeby
  pole tekstowe było nad klawiaturą (jak w telefonie), a uchwyt nad klawiaturą przesuwa obszar w dół i w górę.
- **Schowek** – zaznaczony tekst wkleja się środkowym przyciskiem myszy (jak w X11), narzędzia bez okna
  (wl-clipboard) widzą go i ustawiają; skopiowany tekst czy obraz zostaje po zamknięciu programu; historia pod Super+V (tylko w
  pamięci, bez haseł z menedżerów haseł), wybrany wpis wkleja się do okna, także do terminala.
- **Skróty programów w tle** – np. „naciśnij i mów” w komunikatorze albo zmiana sceny w OBS, gdy na wierzchu jest inne okno. Program
  prosi, a klawisze ustalasz Ty; zmienisz je w Ustawieniach → Skróty klawiszowe.
- **Okna wracają po zalogowaniu** (Ustawienia → Autostart, domyślnie wyłączone) – Kafel uruchamia programy z poprzedniej sesji i ustawia
  ich okna na tych samych miejscach, pulpitach i ekranach, także po ponownym uruchomieniu komputera albo awarii.
- **Awaria nie kończy sesji** – gdy Kafel padnie, w kilka sekund uruchamia się ponownie. Programy Qt i KDE działają dalej z niezapisaną
  pracą; pozostałe (GTK, Firefox, programy X11) otwierają się od nowa na swoich miejscach, ale niezapisane zmiany w nich przepadają.
  Zablokowany ekran zostaje zablokowany.
- **Dostępność** (Ustawienia → Dostępność) – lupa na cały ekran (Super i „+”, „-”, „0” albo Super z kółkiem), wysoki kontrast
  i mniej animacji także w programach GTK, Qt i KDE, klawisze trwałe (Shift, Ctrl, Alt, Super po kolei zamiast naraz), wskaźnik
  sterowany klawiaturą numeryczną albo strzałkami (Super + M). Klawisze trwałe i wskaźnik z klawiatury: sesja na karcie graficznej.
- **Pismo chińskie, japońskie i koreańskie** (Ustawienia → Klawiatura) – Fcitx 5 albo IBus; lista znaków przy kursorze, w programach
  i w polach Kafla, nigdy w polach haseł.
- **Czytnik ekranu** (Ustawienia → Dostępność, Super + Alt + S) – Kafel uruchamia Orkę przy logowaniu, daje jej klawisze poleceń
  i mówi przez nią to, co pokazuje sam: ekran Start, menu, Alt+Tab, pytania, powiadomienia, blokadę. Super + Alt + I podaje godzinę,
  baterię i sieć. Wpisywanego hasła czytnik nie widzi. Potrzebny pakiet `orca`: sprawdzone z wersją 50; 48 (Debian 13) nie przyjmuje zdań powłoki.
- **Obracanie ekranu** – każdy monitor osobno (Ustawienia → Wyświetlacz); laptop 2 w 1 w trybie tabletu obraca obraz sam,
  według czujnika położenia (`iio-sensor-proxy`), a blokada obrotu jest w zasobniku. Sesja na karcie graficznej.
- **Pełny ekran bez pośrednika** – obraz odtwarzacza albo gry na pełnym ekranie karta wyświetla wprost z bufora
  programu, bez ponownego rysowania przez Kafla (mniej pracy GPU); wideo YUV i skalowanie też, jeśli karta to umie. Dymek, menu czy pasek nad oknem – i wraca zwykłe składanie.
  Gra z wyłączoną synchronizacją pionową może zmieniać obraz bez czekania na odświeżenie (wyłącznik w Ustawieniach → Wyświetlacz),
  a telewizor na HDMI dowiaduje się, czy ogląda film, czy grę.
- **Światło nocne** – cieplejsze barwy wieczorem według harmonogramu albo na stałe, z płynnym przejściem;
  szybki przełącznik w zasobniku. Kafel ustawia krzywe gamma karty sam, bez dodatkowych programów.
- **Aplikacja Ustawienia** – klawiatura (układy, powtarzanie, rola Caps Lock, Num Lock, Compose), mysz i gładzik (szybkość, przewijanie,
  stuknięcie, zamiana przycisków), wygląd (jasny/ciemny, kolor akcentu), motywy programów,
  język, data i czas (strefa, synchronizacja, format zegara), wyświetlacz, gesty, dźwięk, Bluetooth, sieć, drukarki, prywatność, czcionki, miejsce na dysku, aktualizacje, programy domyślne, autostart (wyłączany tylko w Kaflu),
  blokada, wygaszanie ekranu i tryb zasilania.
- **Pendrive'y i dyski** – nośnik jest gotowy zaraz po włożeniu, dymek i ikona na pasku pozwalają go otworzyć
  i bezpiecznie wysunąć; zaszyfrowane pytają o hasło, a zajęty nośnik pokazuje, który program go używa. Partycje innych systemów
  (np. Windows) otwiera się w Plikach albo w Ustawieniach → Miejsce na dysku, a formatuje w Zarządzaniu partycjami KDE.
- **Telefony i aparaty** – po podłączeniu przez USB ich pliki są zwykłym katalogiem dla wszystkich programów (MTP i PTP, własny program `kafel-mtp`;
  potrzebuje `fusermount3` z pakietu fuse3). Zablokowany telefon trzeba odblokować i zezwolić na dostęp do plików.
- **Dźwięk** – głośność i wyjście osobno dla każdego programu, profile kart, klawisz wyciszenia mikrofonu.
- **Powiadomienia** – obrazki, odpowiadanie wprost w dymku i z listy, dźwięki, reguły dla każdego programu.
- **Sieć** – Wi-Fi (także ukryte i firmowe 802.1X), ręczne adresy IP, VPN z plików WireGuard i OpenVPN, włączany też z paska.
- **Aktualizacje** – system przez PackageKit (instalacja przy uruchamianiu) i programy z Flatpaka.
- **Miejsce na dysku** – co je zajmuje w katalogu domowym, opróżnianie kosza.
- **Prywatność** – ikony, gdy ktoś używa mikrofonu, kamery albo położenia, uprawnienia programów z Flatpaka.
- **Drukarki** – kolejka, stan i tusz, strona testowa, dodawanie znalezionych w sieci i z adresu (CUPS).
- **Bluetooth** – parowanie z kodem, także rozpoczęte na telefonie; klawiatury i starsze urządzenia z kodem PIN.
- **Hasło administratora** – własne okno potwierdzenia (agent polkit), rysowane nad wszystkimi programami; żaden
  z nich nie przejmie wpisywanego hasła. Nie potrzeba agenta z KDE ani GNOME.
- **Użytkownicy** – hasło, nazwa i obraz konta, dodawanie i usuwanie kont, odblokowanie ekranu odciskiem palca,
  zmiana użytkownika bez zamykania programów
- **Usypianie i hibernacja** – uśpienie po bezczynności (osobno na baterii i przy zasilaczu), wybór, co robi przycisk
  zasilania i zamknięcie pokrywy, hibernacja tam, gdzie system ją obsługuje. Z podłączonym monitorem zamknięcie pokrywy
  gasi tylko ekran laptopa: pulpit przechodzi na monitor, a po otwarciu wraca
- **Czas pracy na baterii** – szacowany z uśrednionego poboru: w panelu baterii (przy ładowaniu czas do pełna), na ekranie
  blokady i w czytniku ekranu.
- **Słaba bateria** – przypomnienie o ładowarce przy 15%, a przy 5% ostrzeżenie z odliczaniem i uśpienie, żeby otwarte
  programy przetrwały (do wyłączenia w Ustawieniach).
- **Spójny wygląd programów** – własny styl Qt „Kafel” i motyw GTK „Kafel” w kolorach akcentu; jasny/ciemny
  i akcent zmieniają się od razu, także w otwartych programach Qt. Wygląd obowiązuje tylko w sesji Kafla –
  po wylogowaniu Plasma czy GNOME wracają do swoich ustawień.
- **Zgodność** – programy Wayland (także wymagające nowszego rdzenia, np. terminale **foot** i **weston-terminal**),
  programy X11 przez `xwayland-satellite`, przeciąganie i upuszczanie między programami (pliki, tekst),
  przyspieszanie grafiki przez GPU (dmabuf, także wideo YUV), udostępnianie wybranego monitora albo jednego okna dla OBS i przeglądarek – własny
  portal ScreenCast Kafla (obraz prosto do PipeWire), zawsze z wyborem w oknie Kafla.
- **Płynne wideo i gry** – programy dostają dokładny czas wyświetlenia każdej klatki (`wp_presentation`): w sesji
  na karcie graficznej to czas i numer odświeżenia ekranu prosto od sterownika, więc odtwarzacze (mpv, Firefox,
  GStreamer) i gry równają tempo do ekranu i wiedzą, czy klatka zdążyła. Klatki wysłane naprzód
  (Vulkan, `wp_fifo`, `wp_commit_timing`) pokazują się po kolei, po jednej na odświeżenie.
- **Gry i programy 3D** – program może przechwycić mysz: kursor stoi, a gra dostaje ruch względny (kamera w grach,
  obracanie w Blenderze, gry przez Wine/XWayland), albo zostaje zamknięty w oknie (strategie). **Super**, **Alt+Tab**
  i blokada ekranu zawsze uwalniają kursor.
- **Rysik** (laptop 2 w 1, tablet graficzny) – programy do rysowania i notatek (Xournal++, Rnote, GIMP, Inkscape)
  dostają nacisk, nachylenie i przyciski rysika, a gdy rysik jest nad ich oknem – także swój kursor (np. obrys
  pędzla). Nad paskiem zadań, ekranem Start i w programach bez obsługi rysika rysik działa jak mysz: dotknięcie
  to kliknięcie, przycisk rysika – prawy przycisk.
- **Okna na wierzchu na prośbę programu** (xdg-activation) – link kliknięty w komunikatorze wyciąga przeglądarkę,
  ponowne uruchomienie programu z jedną instancją pokazuje jego okno. Program w tle nie zabierze fokusu: jego
  przycisk na pasku zadań tylko podświetla się, prosząc o uwagę.
- **Maszyny wirtualne i zdalny pulpit** – okno, które o to poprosi (virt-manager, GNOME Boxes, Remmina…), dostaje
  wszystkie skróty, także Super i Alt+Tab; Kafel mówi o tym dymkiem, a **Super+Esc** przywraca skróty Kafla.
- **Zdalne sterowanie** (portal RemoteDesktop) – program może poruszać myszą i pisać, np. gdy telefon służy za gładzik
  albo ktoś pomaga z daleka. Kafel najpierw pyta, w zasobniku miga czerwona kropka, a kliknięcie w nią kończy
  sterowanie. Na ekranie blokady nie działa. Zapamiętane zgody: Ustawienia → Prywatność.
- **Jedna mysz i klawiatura do kilku komputerów** (Deskflow, Input Leap) – wskaźnik wypchnięty za krawędź ekranu
  przechodzi na drugi komputer razem z klawiaturą. Wraca tą samą drogą albo po **Super+Esc**; ikona myszy w zasobniku
  pokazuje, że krawędź jest zajęta, a kliknięcie w nią to kończy.
- **Skala 125 %, 150 %** – programy GTK 4, Qt 6, Firefox i Chromium rysują dokładnie w pikselach ekranu
  (skala ułamkowa), bez rozmycia; kursory programów z motywu Kafla (kształty po nazwie), jednakowe wszędzie.
- **Portfel haseł** – KWallet otwiera się razem z logowaniem (pakiet `pam-kwallet`), korzystają z niego też programy z Flatpaka,
  Chrome i Electron
- **Nagrywanie ekranu** (Super+Shift+R) – cały ekran, obszar albo okno, z dźwiękiem komputera i mikrofonem, z przerwami; koduje karta
  graficzna, jeśli potrafi. Wymaga programu `ffmpeg`
- **Zrzuty ekranu** – cały ekran, okno albo zaznaczony obszar (Shift+Print) w natywnej rozdzielczości, od razu
  w schowku. Działa też **Spectacle** z KDE (wszystkie tryby: ekran, okno, okno pod kursorem, obszar) oraz programy
  korzystające z portalu – flameshot, ksnip, programy z Flatpaka i próbnik koloru w GIMP-ie i Inkscapie.
  Po cichu zrzutu nie zrobi żaden program: Spectacle ma na to zgodę w swoim pliku `.desktop` (jak w KDE), inne
  pokazują wybór na ekranie.
- **Programy z Flatpaka** – w piaskownicy nie widzą schowka w tle ani przechwytywania ekranu poza portalem (Flatpak
  1.15+ łączy je z Kaflem przez osobne gniazdo); zrzuty i udostępnianie ekranu mają wybór na ekranie.
- **Narzędzia i drobiazgi** – `wl-copy`/`wl-paste`, menedżery historii schowka (cliphist) i KDE Connect widzą
  schowek; programy wiedzą, że odszedłeś od komputera (status w komunikatorze); okna bez pliku `.desktop`
  (AppImage, gry) mają na pasku zadań własną ikonę; dzwonek terminala podświetla okno w tle; narzędzia do zrzutów
  (grim, slurp) znają układ ekranów.
