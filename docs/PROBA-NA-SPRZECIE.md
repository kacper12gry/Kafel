# Próba na laptopie

Lista ułożona 2026-12-23 dla wersji 0.5.0 i laptopa IdeaPad Flex 5 (AMD, ekran dotykowy, rysik, czujnik położenia, HDMI i USB-C).
Prawie wszystko niżej było sprawdzane tylko w maszynie wirtualnej. Zostały punkty, których tam nie widać: prawdziwa karta
graficzna, monitory, dotyk, dźwięk, uśpienie i zwykłe programy.

**Jak zgłaszać:** numer punktu, godzina i co było widać, np. „3.4, 18:20, po włożeniu kabla czarny ekran”. Nie trzeba robić
wszystkiego naraz. Część A (ok. 30 minut) wystarczy, żeby znaleźć najpoważniejsze błędy.

## Przygotowanie

- [ ] Zapisz pracę i zamknij programy.
- [ ] Doinstaluj brakujące pakiety: bez pierwszego nie działają programy X11 (Steam, starsze gry), bez drugiego portfel haseł
      pyta o hasło po zalogowaniu. `sudo dnf install xwayland-satellite pam-kwallet`
- [ ] Zachowaj ustawienia: `cp -a ~/.config/kafel ~/kafel-ustawienia-kopia`
- [ ] Zainstaluj Kafla (katalog `Kafel`): `scripts/build-host.sh && scripts/install.sh`
- [ ] Zainstaluj Pliki (katalog `Kafel-Pliki`): `scripts/build.sh && sudo cmake --install build-host`
- [ ] **Wyloguj się ze wszystkich sesji, także z Plasmy**, i dopiero wtedy wybierz **Kafel** na ekranie logowania. Obok Plasmy Kafel
      celowo wyłącza część funkcji (własne jednostki programów, wspólne środowisko), więc próba byłaby niepełna.
- [ ] Miej pod ręką telefon: do tej listy, sposobów wyjścia i zdjęć ekranu.

## Gdy coś pójdzie nie tak

1. Zły obraz po zmianie ustawień ekranu: nic nie klikaj przez 20 sekund. Niepotwierdzona rozdzielczość i układ wracają same (skala nie).
2. **Ctrl+Alt+Backspace** kończy sesję bez pytania.
3. **Ctrl+Alt+F3**, zaloguj się i wpisz `kafel --quit`.
4. Kafel wstaje ze złym obrazem: na konsoli `mv ~/.config/kafel ~/kafel-zle`. Następnym razem wstanie z ustawieniami domyślnymi.
   Powrót do kopii, przy zamkniętym Kaflu: `mv ~/.config/kafel ~/kafel-po-probie; cp -a ~/kafel-ustawienia-kopia ~/.config/kafel`
5. Po awarii zbierz dziennik (koniec listy), **zanim** zalogujesz się drugi raz. Kafel trzyma tylko bieżący i poprzedni.

---

# Część A – szybki przegląd (ok. 30 minut)

## 1. Start i to, co wcześniej nie działało

- [X] 1.1 Kafel wstaje, obraz jest płynny, kursor nie zostawia śladów.
- [X] 1.2 `grep tryb ~/.local/state/kafel/session.log` pokazuje „tryb KMS (GPU)”, nie „tryb programowy”.
- [X] 1.3 Film w Firefoksie (YouTube) gra z obrazem i dźwiękiem.
- [X] 1.4 Film z dysku w odtwarzaczu gra z obrazem i dźwiękiem.
- [ ] 1.5 Dolphin otwiera plik (film, zdjęcie, PDF) bez długiego czekania, także za drugim razem.(nie działa)
  2026-12-25: PDF-y nie otwierały się przy stylu programów „Kafel”, bo domyślny Okular dla telefonów jest programem Qt Quick – naprawione.
  Zdjęcia w obecnej sesji się otwierają. Do sprawdzenia po instalacji: PDF i film (czy naprawdę gra).
- [X] 1.6 Plik tekstowy kliknięty w Dolphinie otwiera się w Kate.
- [X] 1.7 Blender: gesty gładzika (przesuwanie, zbliżanie) działają w Blenderze, a Kafel na nie nie reaguje.
- [X] 1.8 Spectacle robi zrzut obszaru i nie pada.(nie da się drugi raz zrobić zrzut ekranu trzeba go zamknąć i wtedy znóœ zrobić)
  2026-12-25: na maszynie wirtualnej kolejne zrzuty działają. W ustawieniach Spectacle na laptopie jest opóźnienie 7 s: pierwszy zrzut
  robi się od razu, a następny z okna programu dopiero po odliczaniu (widać je w tytule okna). Do sprawdzenia z opóźnieniem 0.
- [X] 1.9 Po przeglądzie kodu z 2026-12-25: przy otwartym edytorze Super+L, wpisz hasło. Po odblokowaniu w edytorze nie ma jego liter,
  a pisanie od razu działa.
- [X] 1.10 Zamknij kilka razy program z ikoną w zasobniku (np. Discord): pulpit działa dalej, ikona znika.

## 2. Dotyk, tablet i rysik

- [X] 2.1 Dotyk trafia w to, co wskazujesz; przeciągnięcia od krawędzi otwierają paski.
- [X] 2.2 Złożenie w tablet: okna na cały ekran, klawiatura ekranowa przy polu tekstowym. Rozłożenie: okna wracają.
- [X] 2.3 Obrót tabletu obraca obraz we właściwą stronę, w każdej z czterech pozycji.
- [X] 2.4 Po obrocie dotyk i rysik dalej trafiają w to samo miejsce.
- [X] 2.5 Blokada obrotu w zasobniku działa.
- [ ] 2.6 Rysik: nacisk w programie do rysowania, dłoń na ekranie nie przeszkadza.(laptop nie ma rysika)
- [X] 2.7 Po przeglądzie kodu z 2026-12-25: rozłożony laptop, Super+L, dotknij ekranu palcem – jest klawiatura ekranowa, a hasło wpisane
  palcem odblokowuje. Złożony w tablet: pisanie na ekranie Start szuka programów i nie trafia do programu za nim.

## 3. Uśpienie i zasilanie

- [X] 3.1 Zamknięcie i otwarcie klapy: laptop zasypia, wstaje na ekranie blokady, pulpit nie miga.
- [X] 3.2 Po wybudzeniu działają Wi-Fi, dźwięk, dotyk i gładzik.
- [X] 3.3 Przycisk zasilania pokazuje menu zamiast wyłączać. (fizyczny przycisk zasilania nic nie robi)
- [ ] 3.4 Wygaszony po bezczynności ekran budzi się po ruchu myszy.
- [X] 3.5 Ctrl+Alt+F3 i powrót na konsolę Kafla: obraz i klawiatura działają.

## 4. Nowe: okna po zalogowaniu (Ustawienia → Autostart, włącz)

- [ ] 4.1 Otwórz Firefoksa, Dolphina i Kate, jedno okno przyciągnij do krawędzi, jedno daj na drugi pulpit. Poczekaj pół minuty,
      wyloguj się z menu i zaloguj: okna są na swoich miejscach.
- [ ] 4.2 To samo po ponownym uruchomieniu laptopa.
- [ ] 4.3 To samo z programem z Flatpaka i z programem X11. Zapisz nazwy tych, które nie wróciły albo stanęły gdzie indziej.
- [ ] 4.4 Zaraz po zalogowaniu otwórz coś innego i pisz: wracające okna nie zabierają klawiatury.

## 5. Nowe: dostępność (Ustawienia → Dostępność)

- [X] 5.1 Lupa: Super i „+” kilka razy, potem klikaj w małe przyciski, menu i zasobnik. Klik trafia w to, co widać. Super i „0” wyłącza.
- [ ] 5.2 Lupa na dotyku: palec przytrzymany przy brzegu przesuwa obraz.
- [X] 5.3 Super + M: strzałki ruszają wskaźnikiem, Enter klika, Esc kończy.
- [X] 5.4 Klawisze trwałe: Shift, potem litera – wychodzi wielka.
- [X] 5.5 Wysoki kontrast: Start, pasek, Ustawienia, Pliki, program GTK i KDE są czytelne. Po wyłączeniu wszystko wraca. (tylko na to reaguje pliki ustawienia i powłoka środowiska graficznego GTK i QT nic to nie zmienia)

---

# Część B – drugi monitor (HDMI albo USB-C)

## 6. Podłączenie i układ

- [X] 6.1 Podłączenie w trakcie sesji: monitor się zapala, tapeta jest na obu.
- [X] 6.2 Kolejność ekranów w Ustawieniach zgadza się z ruchem myszy.
- [X] 6.3 Zmiana ekranu głównego: pasek i Start przechodzą, okna zostają na swoich monitorach.
- [X] 6.4 Wyłączenie ekranu w Ustawieniach: naprawdę gaśnie, okna przechodzą na główny. Włączenie: wraca.
- [X] 6.5 „Powielaj ekran główny”: ten sam obraz na obu, kursor i dotyk się zgadzają.
- [X] 6.6 Zmiana rozdzielczości i częstotliwości: obraz wraca w kilka sekund, bez potwierdzenia wraca poprzednia.
- [X] 6.7 Obrót samego monitora o 90° (jeśli da się go ustawić pionowo).

## 7. Skala

- [X] 7.1 Skala 125%, 150%, 200% i z powrotem 100% na laptopie: tekst ostry w Ustawieniach, przeglądarce i programie GTK.
- [X] 7.2 Przy 150% mysz, dotyk i rysik trafiają w to, co wskazujesz. (mysz okej)
- [X] 7.3 Różna skala na obu ekranach: okno przeniesione Super+Shift+strzałka jest ostre na każdym.
- [X] 7.4 To samo okno przeciągnięte myszą przez granicę: nie skacze i trzyma się kursora.
- [X] 7.5 Kursor zmienia rozmiar przy przejściu i nie miga.
- [ ] 7.6 Print przy różnych skalach daje poprawny zrzut.
- [ ] 7.7 Program X11 przy różnych skalach: zapisz, czy jest rozmyty i czy da się go używać.
- [X] 7.8 Lupa na dwóch monitorach: powiększenie podąża za wskaźnikiem na oba, klik trafia.

## 8. Odłączanie i usypianie

- [ ] 8.1 Wyjęcie kabla dodatkowego monitora: okna wracają na laptop, sesja działa.
- [ ] 8.2 Wyjęcie kabla monitora **głównego**: pasek przechodzi na laptop. Podłączenie: układ i skala wracają.
- [ ] 8.3 Szybkie wyjęcie i włożenie kabla kilka razy z rzędu.
- [ ] 8.4 Uśpienie i wybudzenie z podłączonym monitorem.
- [ ] 8.5 Uśpienie, odłączenie monitora w czasie snu, wybudzenie.
- [ ] 8.6 Zamknięcie klapy z podłączonym monitorem: ekran laptopa gaśnie, pasek i okna są na monitorze, laptop nie zasypia.
  Otwarcie: wszystko wraca na laptop. Potem zamknij klapę i wyjmij kabel: laptop zasypia.
- [ ] 8.7 Ctrl+Alt+F3 i powrót z jednym ekranem wyłączonym w Ustawieniach: dalej jest zgaszony.

## 9. Koniec i początek sesji

- [ ] 9.1 Wylogowanie, gdy ekran główny **nie** jest pierwszy z lewej: wraca ekran logowania.
- [ ] 9.2 Ponowne zalogowanie: ten sam układ, rozdzielczości i skale, okna na swoich ekranach.
- [ ] 9.3 Zalogowanie bez monitora, który był główny: pasek i okna są na laptopie.

---

# Część C – codzienna praca (najlepiej cały dzień)

## 10. Wideo i gry

- [ ] 10.1 Film na pełnym ekranie, na laptopie i na monitorze: płynny, bez rwania, dymek z głośnością pokazuje się nad filmem.
- [ ] 10.2 Po filmie: `grep 'nie wyświetla wprost' ~/.local/state/kafel/session.log`. Brak wyniku jest w porządku. Jeśli coś się
      pokaże, dołącz to do zgłoszenia, nawet gdy obraz był dobry (karta odmówiła oszczędniejszego wyświetlania).
- [ ] 10.3 Gra z wyłączoną synchronizacją pionową: obraz może się rozrywać, ale nie gaśnie i nie miga.
- [ ] 10.4 Telewizor na HDMI: przy filmie i grze obraz nie znika na dłużej niż chwilę.

## 11. Rozmowy, dźwięk, urządzenia

- [ ] 11.1 Rozmowa wideo z udostępnieniem ekranu: raz okno, raz wybrany monitor.
- [ ] 11.2 Discord albo OBS: skrót działający w tle („naciśnij i mów”, zmiana sceny).
- [ ] 11.3 Słuchawki Bluetooth: parowanie, dźwięk, mikrofon, powrót na głośniki po wyłączeniu.
- [ ] 11.4 Klawisze głośności, wyciszenia, mikrofonu i jasności.
- [ ] 11.5 Pendrive: otwarcie, kopiowanie, bezpieczne wysunięcie.
- [ ] 11.6 Sieć: Wi-Fi z zasobnika, powrót połączenia po uśpieniu, VPN, jeśli używasz.
- [ ] 11.7 Drukarka, jeśli masz: znaleziona sama, strona testowa.
- [ ] 11.8 Nagranie ekranu z dźwiękiem (Super+Shift+R) odtwarza się poprawnie. Zrób też przerwę przyciskiem obok zegara: na filmie jej nie ma, a dźwięk zgadza się z obrazem.
- [ ] 11.9 Telefon z Androidem przez USB („Przesyłanie plików”): dymek, zdjęcia w Plikach, skopiowanie zdjęcia na dysk i dużego filmu na telefon,
  zmiana nazwy i usunięcie. Folder ze zdjęciami pokazuje miniatury (pionowe zdjęcia stoją prosto), a pasek przy kopiowaniu na telefon
  rośnie równo do końca. Zacznij od plików, których nie szkoda. To samo po podłączeniu z zablokowanym ekranem.
- [ ] 11.10 Aparat albo iPhone, jeśli masz: zdjęcia się otwierają (zapisu na nie nie ma).
- [ ] 11.11 Partycja innego systemu (np. Windows), jeśli jest: Pliki → panel boczny, hasło administratora, odmontowanie.
- [ ] 11.12 Menedżer zadań (Ctrl+Shift+Esc) przy filmie i kilku kartach przeglądarki: liczby są sensowne, wykresy się przesuwają, zakończenie
  zbędnego programu działa.
- [ ] 11.13 Powiadomienie „Są aktualizacje” kilka minut po zalogowaniu (gdy są nowe): „Pokaż” otwiera stronę Aktualizacje, następnego dnia nie wraca bez nowych poprawek bezpieczeństwa.
- [ ] 11.14 Ustawienia → Dźwięk: balans słychać po właściwej stronie; po włączeniu „Głośność do 150%” suwaki i klawisze idą ponad 100%, po wyłączeniu głośność wraca do 100%.

## 12. Pliki (Kafel-Pliki)

- [ ] 12.1 Otwieranie plików różnych typów, miniatury zdjęć, filmów i PDF.
- [ ] 12.2 Dwa panele: kopiowanie i przenoszenie między nimi.
- [ ] 12.3 Przeciąganie plików do innego programu i z powrotem.
- [ ] 12.4 Kosz: usunięcie i przywrócenie. Zacznij od plików, których nie szkoda.
- [ ] 12.5 Skopiuj duży katalog w Dolphinie: karta w rogu, postęp na ikonie, „Wstrzymaj”, „Wznów”, „Anuluj”.
- [ ] 12.6 Zdjęcia (`kafel-zdjecia`, w Plikach „Otwórz za pomocą”): strzałki, powiększanie kółkiem i dwoma palcami, pokaz slajdów (spacja), dane (I).
- [ ] 12.7 Zdjęcia: obrót (R) z zapisaniem i usunięcie z cofnięciem (Delete, Ctrl+Z). Zacznij od kopii zdjęć.
- [ ] 12.8 Edytor tekstu (`kafel-edytor`): otwarcie i zapis przez okno wyboru, polskie litery, szukanie (Ctrl+F), kopiowanie do innego programu i z powrotem.
- [ ] 12.9 Edytor: napisz coś, odczekaj 3 s, zabij program w Menedżerze zadań i uruchom ponownie – tekst ma wrócić.
- [ ] 12.10 Pliki na pulpicie (włącz: Ustawienia → Wygląd → „Ikony na pulpicie”): otwarcie dwukliknięciem, przeciągnięcie z okna Plików na pulpit i z powrotem, menu prawego przycisku, Delete i Ctrl+Z.
  Zacznij od plików, których nie szkoda. To samo po podłączeniu drugiego monitora i po zmianie skali.

## 13. Wrażenia ogólne

- [ ] 13.1 Gesty gładzika: 3 palce w górę, w dół i w bok, 4 palce w bok.
- [ ] 13.2 Światło nocne na obu ekranach, także po zmianie rozdzielczości i po uśpieniu.
- [ ] 13.3 Okno hasła administratora (np. przy aktualizacji) przyjmuje hasło.
- [ ] 13.4 Hasła w przeglądarce są zapamiętane, portfel nie pyta po zalogowaniu.
- [ ] 13.5 Laptop w spoczynku nie grzeje się bardziej niż w Plasmie, bateria trzyma podobnie.
- [ ] 13.6 Po kilku godzinach Kafel dalej jest płynny. Pamięć: `ps -o rss,etime,cmd -C kafel`
- [ ] 13.7 Start: kafelek zostaje tam, gdzie go upuszczono (także z pustym miejscem obok), myszą i palcem; po obrocie ekranu do pionu i z powrotem oraz po wylogowaniu układ jest ten sam.
- [ ] 13.8 Start → prawy przycisk → „Dostosuj”: „−” i „+” przy nazwie grupy zmieniają jej szerokość, myszą i palcem; poza tym grupa się nie zwęża ani nie poszerza.
- [ ] 13.9 Alt+spacja otwiera menu okna; strzałki i Enter działają w nim, w menu paska zadań, pulpitu i zasobnika, a program pod spodem nie dostaje tych klawiszy.
- [ ] 13.10 Przytrzymanie wskaźnika na przycisku z samą ikoną (Pliki, Zdjęcia, Edytor, Ustawienia) pokazuje podpowiedź.
- [ ] 13.11 Czytnik ekranu (pakiet `orca`, Super+Alt+S): słychać polski głos; czyta ekran Start, menu, Alt+Tab, blokadę i okna programów. Insert+T podaje godzinę, a w układzie laptopa Caps Lock z literą nie przełącza wielkich liter.
- [ ] 13.12 Po wylogowaniu i zalogowaniu czytnik wraca sam; po wyłączeniu nie wraca.
- [ ] 13.13 Zmiana jasny/ciemny, koloru akcentu i wysokiego kontrastu w Ustawieniach działa od razu w otwartym Firefoksie i programach z Flatpaka.
- [ ] 13.14 Ustawienia → Klawiatura → „Metoda wprowadzania” (po zainstalowaniu `fcitx5`, `fcitx5-chinese-addons`): pisanie w Firefoksie, Dolphinie i na ekranie Start, lista znaków przy kursorze; po uśpieniu i zmianie konsoli dalej działa.
- [ ] 13.15 Zdalne sterowanie: telefon z KDE Connect jako gładzik i klawiatura (pytanie, „Następnym razem nie pytaj”, czerwona kropka, koniec po kliknięciu), RustDesk z obrazem; po zablokowaniu ekranu nic nie działa.
- [ ] 13.16 Wspólna mysz i klawiatura (Deskflow lub Input Leap) z drugim komputerem: przejście przez krawędź, pisanie, przewijanie gładzikiem, powrót, Super+Esc, dwa monitory i skala inna niż 100 %; ekran nie gaśnie podczas pracy na drugim komputerze.
- [ ] 13.17 Terminal (`kafel-terminal`): polskie litery, vim/nano, kopiowanie i wklejanie, przewijanie gładzikiem, szukanie, „Otwórz terminal” z Plików; `sudo dnf upgrade` albo kompilacja – czy przewija się płynnie.

---

## Co zebrać po próbie

```bash
mkdir -p ~/kafel-proba
cp ~/.local/state/kafel/session.log* ~/.config/kafel/system.json ~/kafel-proba/
coredumpctl list kafel > ~/kafel-proba/awarie.txt 2>&1
for c in /sys/class/drm/card*-*; do echo "${c##*/} $(cat "$c/status")"; done > ~/kafel-proba/ekrany.txt
```

Dziennik zawiera nazwy uruchamianych programów. Przejrzyj go, zanim wyślesz go komuś innemu.
