# Inwestycje, zgodność i projektant

## F12 — planowanie

Planowanie działa na pauzie bez opłat, robót, wyburzeń ani zmian terenu. Realizacja na pauzie wymaga aktywnego cheatu, również przy automatyzacji. Bez niego wyłącz przycisk z podpowiedzią. Po wznowieniu sprawdź stan i cenę ponownie. Rezerwacja terenu jest osobną płatną operacją.

- Menedżer wielu projektów przechowuje nazwę, opis, kolor, widoczność, historię zmian, postęp, koszt całkowity i pozostały, konflikty i zależności etapów. Zapisuj projekty wraz z grą. W multiplayerze prywatne do świadomego udostępnienia.
- Wszystkie narzędzia mają obsługiwać planowanie, także stacje, lotniska, porty, kanały, akwedukty, sygnalizacja, teren, wyburzenia i modernizacje. Półprzezroczysty podgląd rozróżnia możliwość budowy, zmianę terenu, wyburzenie, konflikt i edycję. Pokaż też przyczynę tekstową.
- Cofaj i ponawiaj zmiany szkicu, kopiuj, wycinaj, wklejaj, obracaj, odbijaj, przesuwaj w XY i Z, grupuj i blokuj elementy. Pozwól skopiować istniejącą konstrukcję. Oddziel porzucenie edycji od usunięcia projektu.
- Kosztorys na bieżąco według rodzaju, liczby pól i ceny. Zbuduj całość, etap, zaznaczenie lub spójny fragment mieszczący się w budżecie. Automatyczna realizacja po zgromadzeniu środków respektuje minimalną rezerwę firmy. Przy saldzie 120, rezerwie 30 i koszcie 91 czekaj. Przy koszcie 90 można rozpocząć.
- Wykup powierzchni blokuje zabudowę, rezerwacja przestrzeni blokuje wyłącznie kolidujące wysokości. Bez rezerwacji sam plan nie ogranicza rozwoju świata.
- Nowy dom, infrastruktura konkurenta, zmieniony teren, cena lub usunięte przyłącze wymagają przeliczenia. Pokaż problem, pozwól poprawić ręcznie lub zatwierdzić propozycję naprawy. Nie wprowadzaj automatycznie nowego wyburzenia.
- Powiel projekt i porównaj długość, koszty budowy i utrzymania, mosty, tunele, czas oraz średnią prędkość. Jedno obliczenie F16 nadal daje jedną trasę.
- Brak eksportu i importu projektów do zewnętrznych plików. Biblioteka szablonów F18 jest osobnym mechanizmem wewnątrz gry. Budowa natychmiastowa domyślna, czas budowy opcjonalny F24.

## F13 — profil pionowy

Przekrój wzdłuż drogi pokazuje odległość w polach, bezwzględne Z, teren, wodę, projekt, infrastrukturę przecinającą trasę, przeszkody, stacje i spadki. Niezależne skalowanie osi. Najechanie podświetla odpowiadający fragment w obu kierunkach, dwuklik centruje mapę.

Dodawaj, usuwaj, przeciągaj i blokuj punkty. Narzędzia wypłaszczają, wyrównują nachylenie, podnoszą, opuszczają, dopasowują do terenu i wygładzają. Edytuj kilka torów lub jezdni razem i rozdziel ich profile. Przeliczaj długości, rampy, konstrukcje, koszt oraz prędkość. Wymuś powierzchnię, nasyp, wykop, estakadę lub tunel albo pozostaw automat.

Strategie profilu to ekonomiczna, szybka, płaska, powierzchniowa, podziemna i zrównoważona. Zachowuj blokady i granice nachylenia. Wykresy obejmują wysokość, prędkość pojazdu, nachylenie, krzywiznę, koszt i przepustowość. Modernizacje trafiają do F12. Widok z góry opisuje F25.

## F14 — ekonomia

Wartości startowe do balansowania. Utrzymuj osobne składniki ceny terenu, konstrukcji, toru lub jezdni, elektryfikacji, sygnałów i rozbiórek. Nie naliczaj rabatu konstrukcyjnego na tabor i wyposażenie.

| Konstrukcja | Mnożnik startowy | Dodatek za kolejny poziom |
|---|---|---|
| Powierzchnia | 1,0 | — |
| Nasyp / wykop | 1,3 / 1,5 | po 20% |
| Estakada | 2,0 | 10% |
| Most standardowy / podwieszany / wiszący / zwodzony | 2,5 / 4 / 5 / 6 | do strojenia |
| Tunel / podwodny | 3 / 5 | 5% z ograniczeniem maksymalnym |
| Stacja podziemna / na estakadzie | 4 / 2,5 | do strojenia |

Wysokość i głębokość kosztową licz względem lokalnego terenu. Przykładowy wspólny tunel dla 1/2/3/4 torów kosztuje konstrukcyjnie 100/170/230/280% pojedynczego. Ustal tabelę dla 5–8 i limit dopłaty głębokości przed balansem M4. Analogicznie uwzględnij wspólne mosty, estakady i podpory. Rezerwacja startowo 100% ceny gruntu za wykup albo 25% za poziom przestrzeni. Rozlicz przy realizacji bez podwójnego pobrania.

- Roczne utrzymanie raportuj według długości, szerokości, rodzaju, klasy, urządzeń i elektryfikacji. Przy modernizacji zachowaj wartość użytecznej konstrukcji i odlicz odzysk materiałów.
- Zużycie opcjonalne, domyślnie wyłączone. Polityka bieżąca, ekonomiczna, intensywna lub ręczna. Przykładowe progi sprawności od 70% pełna prędkość, od 50% lekkie ograniczenie, od 25% znaczne, poniżej 25% poważne, przy 0% zamknięcie do naprawy.
- Kredyty przypisane do projektu z okresem, ratami i wcześniejszą spłatą. Obligacje z odsetkami i wykupem. Dotacje miejskie m.in. na metro, komunikację, obwodnice, usunięcie przejazdów i redukcję korków. Płatny dostęp innych firm rozwija F26.

Trzy konfigurowalne poziomy ekonomii. Klasyczna obejmuje koszty i wspólne konstrukcje. Rozszerzona dodaje utrzymanie, kredyty, dotacje i dostęp. Zaawansowana udostępnia też obligacje i zużycie. Wyraźnie pokaż stan opcjonalnych mechanik. To odrębne ustawienie od profilu całej gry i modelu ruchu.

## F15 — zgodność

Baza to standardowy OpenTTD, C++ i CMake. JGR może posłużyć jako odniesienie dla wybranych mechanizmów. Pierwsze platformy to Linux x86-64, Windows x86-64 i macOS ARM64, dodatkowe Linux i Windows ARM64.

- Import zapisów, scenariuszy i map wysokościowych. Zachowuj klasyczną geometrię, stacje, identyfikatory, nazwy, rozkazy, pojazdy i działanie starych połączeń. Nowe dane zapisuj w wersjonowanym formacie bez nadpisywania oryginału przy migracji. Brak wymogu eksportu do starego formatu. Udokumentuj rzeczywiście sprawdzone wersje.
- Maksymalna zgodność NewGRF dla taboru, budynków, przemysłu, ładunków i krajobrazu. Adaptacja torów, dróg, stacji, mostów, tuneli i sygnałów. Tryby grafiki natywny, adaptacyjny lub klasyczny. Przy braku kierunku użyj najbliższego dostępnego, przy brakujących konstrukcjach elementu zastępczego. Nie obiecuj pełnej zgodności bez testów.
- Rozszerz i udokumentuj możliwości NewGRF dla orientacji 16/32/64, geometrii, poziomów, metra, podpór, pasów i sygnalizacji. Zachowuj klasyczne API AI i skryptów, dodaj odczyt poziomów, planowanie, budowę, zarządzanie projektami, dostępem i finansami.
- Profile gry Classic, **Extended domyślny**, Advanced i Custom. Classic możliwie bliski bazie, Extended obejmuje nową infrastrukturę i rozszerzony ruch. Advanced udostępnia dodatkowe mechaniki. Zachowaj indywidualne przełączniki i jawne domyślne wyłączenia.
- Multiplayer i serwer dedykowany później. Docelowo LAN, Internet, wspólne firmy, udostępnianie projektów i infrastruktury między zgodnymi wersjami forka. Nie wymagamy połączenia ze standardowym serwerem. Od początku dbaj o deterministyczność i niezależność od grafiki.

## F16 — automatyczny projektant

Wybierz infrastrukturę, 1–8 torów lub pasy według reguł F09, początek i koniec, również na istniejącym torze, drodze, peronie lub portalu. Oblicz **jedną edytowalną trasę**. Zmiana strategii uruchamia ponowne przeliczenie z zachowaniem blokad. Własne kopie F12 służą do porównań.

| Strategia | Cel |
|---|---|
| Ekonomiczna | koszt budowy |
| Najkrótsza | długość przebiegu |
| Najszybsza | czas przejazdu według F11 |
| Zrównoważona | kompromis koszt/czas, proponowana domyślna |
| Płaska | mało zmian Z |
| Powierzchniowa | ograniczenie mostów i tuneli |
| Podziemna | preferencja tuneli |
| Własna | priorytety gracza |

Parametry obejmują rozstaw, klasę, trakcję, minimalny promień, maksymalny spadek, długości mostów i tuneli, głębokość, wysokość, prędkość projektową, kierunek, sygnały i budżet. Limit wybrany dla projektu nie ogranicza globalnie długości mostu.

- Dla konstrukcji, wyburzeń, przejazdów, omijania stacji i użycia istniejących sieci wybierz zabronione, unikaj, dozwolone lub preferowane. Zakazu nie można nadpisać korzystniejszą ceną.
- Przeciąganie dodaje punkt obowiązkowy, preferowany lub geometryczny z kierunkiem i Z. Można zablokować fragment. Obszar wykluczenia obejmuje wszystkie Z lub wybrany zakres, np. zakaz na powierzchni dopuszcza tunel.
- Uwzględnij własne odcinki, perony, mosty, dobudowę toru, poszerzenie tunelu i dostęp umowny. Wylistuj zmiany przed realizacją. Obliczaj w tle, również na pauzie, z postępem, anulowaniem i weryfikacją aktualności.
- Dla wielu miast lub zakładów w zadanej kolejności zaproponuj stacje, perony, głowice, zajezdnie, sygnały, etapy i szacunek opłacalności. Wszystko pozostaje edytowalne.
- Przy niepowodzeniu wskaż konflikt i wykonalną korektę, jeśli została sprawdzona. Rozróżnij przekroczenie czasu obliczeń od udowodnionej niewykonalności. Nie nazywaj najlepszego znalezionego wariantu globalnym minimum bez dowodu.
