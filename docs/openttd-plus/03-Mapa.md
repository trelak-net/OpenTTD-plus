# Mapa, widoki i geometria

## F01 — wielopoziomowy świat

Zachowujemy klasyczną siatkę XY i teren. Z oznacza wysokość bezwzględną względem morza. Nie ma trybu nawigacji względem lokalnej powierzchni. Przy przesuwaniu mapy z doliny w góry Z pozostaje stałe.

| Parametr | Wartość projektowa |
|---|---|
| Krok terenu | 1 poziom |
| Rozdzielczość infrastruktury | 1/16 poziomu |
| Odstęp pionowy płaskich torów jeden nad drugim | minimum 1 poziom |
| Dodatkowa warstwa gruntu nad tunelem | 0 |
| Dolna granica proponowana | −64 względem morza |
| Górna granica | według konfiguracji mapy |

Na jednym XY mogą współistnieć np. ulica na 0, tor na −1, metro na −2 i estakada na +2. Każdy poziom ma własne pojazdy i urządzenia. Swobodne budowanie nad i pod terenem podlega kolizjom zajętej przestrzeni.

**Trzy tryby.** Klasyczny podąża za terenem. Stała wysokość utrzymuje wybrane Z. Nachylenie zmienia Z w wybranym kierunku. W jednym przeciągnięciu gra dobiera powierzchnię, nasyp, wykop, most nad wodą, estakadę, tunel lub tunel pod dnem. Gracz może wymusić konstrukcję. Nielegalny wybór ma wskazać przeszkodę.

## F02 — widok i nawigacja

| Widok | Zachowanie |
|---|---|
| Klasyczny | Powierzchnia, obiekty, mosty i portale |
| Podziemny | Półprzezroczysta powierzchnia, kontury zabudowy, dostępne nazwy, aktywne tory, animacje, perony i sygnały |
| Przekrojowy | Ukrycie wszystkiego nad wybranym Z i przekrój terenu |
| X-Ray | Infrastruktura wszystkich poziomów rozróżniona kolorami |

Pionowy selektor pokazuje bieżące Z i zajęte poziomy w oglądanym obszarze. Z=0 oznacz jako morze, powierzchnia może leżeć wyżej. Daj osobny powrót do widoku powierzchni. Robocze skróty Page Up/Down, Home, Ctrl+kółko, U i Shift+U sprawdź względem istniejących skrótów. Umożliwiaj wybór obiektów na ułamkowym Z.

Automatyczne śledzenie poziomu pociągu można wyłączyć w ustawieniach. Proponowane domyślnie włączone. Wjazd do tunelu odsłania wnętrze nawet przy dodatnim Z, pochylnia zmienia oglądany poziom, wyjazd przywraca powierzchnię. Estakada pozostaje widoczna z powierzchni. Ręczna zmiana Z zawiesza automat do ponownego wybrania śledzenia. Ten sam mechanizm przewidziano dla pojazdów drogowych.

## F03 — tunele

Budowa klasyczna przez zbocze, ręczna na wskazanym poziomie albo automatyczna w trasie. Portal poziomy w zboczu oraz zagłębiony na płaskim terenie z wykopem i pochylnią zależną od głębokości. Kanały, rzeki, jeziora i morze dopuszczają tunel bez dodatkowego odstępu od dna, z wyższym kosztem.

- W środku działają tory, drogi, tramwaje, przejazdy drogowo-kolejowe na zasadach powierzchniowych, rozjazdy, sygnały, perony, zajezdnie, punkty kontrolne, łuki i zmiany Z.
- Zwykła kolej, elektryczna, metro, monorail, maglev, tramwaje i drogi mogą działać w tunelu, na powierzchni i na estakadzie. Metro ma też własny typ toru i tabor.
- Pod domami, zakładami i lotniskami nie wymagaj zgody miasta ani nie obniżaj reputacji, jeżeli powierzchnia pozostaje nienaruszona. Portal lub wejście na powierzchni podlega osobnej walidacji.
- Dodanie rozjazdu, toru lub stacji automatycznie poszerza obudowę i aktualizuje koszt. Po usunięciu zwolnij zbędną część, zachowując obudowę używaną przez pozostałe elementy.

## F04 — spadki i wzniesienia

Tory i drogi obsługują 1:1, 1:2, 1:4, 1:8 i 1:16. Wybór wznoszenia, stałego Z lub opadania oraz długości potrzebnej do zmiany o jeden poziom. Podgląd pokazuje długość, początkowe i końcowe Z, różnicę oraz koszt. Można zakończyć budowę po pięciu polach 1:8 na Z=0,625 i kontynuować później.

Łuki, serpentyny, spirale, geometrycznie zgodne rozjazdy i skrzyżowania są dopuszczalne na spadkach. Peron musi mieć stałe Z na całej długości, również na łuku. Dopuszczalne jest poziome Z ułamkowe. Nasypy i wykopy są niezależnymi konstrukcjami. Po rozbiórce odsłoń pierwotny teren, nie naruszając sąsiednich obiektów.

## F05 — łuki

Zachowaj ostre zakręty klasyczne bez dodatkowych ograniczeń konstrukcyjnych. Nowe łuki dla kolei, dróg i tramwajów mają każdy całkowity promień od R2 do R32. Obsłuż 45°, 90°, 135°, 180° i połączenia S, także w tunelach, na mostach i pochylniach. Rozjazd na łuku jest dozwolony.

- Ręcznie wybierz koniec, stronę i promień za pomocą myszy. W podglądzie podaj przewidywane ograniczenie prędkości.
- Przy łączeniu odcinków dopasuj największy wykonalny promień zgodny z ich kierunkami. Przesunięte odcinki równoległe połącz łukiem S.
- Na wspólnym zakręcie utrzymaj współśrodkowość i rozstaw. R oznacza promień wewnętrzny. Dla R6 i czterech sąsiednich torów wynik to 6, 7, 8, 9. Granicę dla zewnętrznych torów ponad R32 rozstrzygnij przed M4.
- Każdy wagon podąża za własną pozycją. Cel graficzny to 32 orientacje z obsługą istniejących ośmiu. Szczegóły F15.

## F06 — rozjazdy i skrzyżowania

Dostępne warianty to klasyczny, zwyczajny lewy i prawy, symetryczny Y, łukowy wewnętrzny i zewnętrzny, podwójny trójdrożny oraz angielski. Obsłuż powierzchnię, most, estakadę i tunel. Rozpoczęcie lub zakończenie toru na istniejącym odcinku proponuje rozjazd z możliwością ręcznej korekty.

Narzędzia obejmują pojedyncze i podwójne przejścia międzytorowe, przejście krzyżowe X, drabinkę torową i głowicę. Dla wskazanych torów i peronów zaproponuj układ kompaktowy, szybki, uniwersalny lub bezkolizyjny. Wariant uniwersalny sprawdza osiągalność każdego wskazanego peronu. Automatyczne semafory można wyłączyć. Przy przecięciu zaproponuj ten sam poziom, przejście górą lub dołem wraz z rampami.

Przejazd prosty bez dodatkowej kary za sam rozjazd, gałąź według promienia, klasyczne według dawnych reguł. Modernizacja zaznaczenia proponuje łagodniejsze łuki, większe promienie rozjazdów, mniejsze spadki i skrzyżowania bezkolizyjne w projekcie F12. Odpowiednik drogowy opisuje F20.
