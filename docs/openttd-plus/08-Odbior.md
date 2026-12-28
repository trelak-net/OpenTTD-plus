# Scenariusze odbioru OpenTTD++

To specyfikacja testów do wykonania. Nie zawiera wyników uruchomienia gry. Identyfikatory F w tabeli stanowią macierz pokrycia. Po wdrożeniu dopisz identyfikator testu automatycznego lub procedurę ręczną, commit, wynik i dane do odtworzenia.

## Pierwsza mapa testowa

Płaski fragment miasta na Z=0 z ulicą i budynkiem nad planowaną trasą. Pod ulicą wyznacz tor A na −1 i poprzeczny B na −2. Pozostaw miejsce na portale poza zabudową. Przy kolejnych etapach dodaj rozjazd na A, semafor przed nim, peron z dwoma sektorami i niezależną linię metra na B. Przygotuj też mapę z klasycznym tunelem w dodatnim Z.

| Test | Zakres | Czynność i oczekiwany wynik |
|---|---|---|
| T01 | F01, F03 | Postaw A i B na tych samych XY. Ulica i dom pozostają bez zmian, brak połączenia A–B i kary za ingerencję w powierzchnię |
| T02 | F01, F15 | Zapisz, zamknij, otwórz. Usuń B. A i powierzchnia pozostają. Powtórne wczytanie pierwotnego zapisu odtwarza oba tory |
| T03 | F01, F12 | Spróbuj postawić sprzeczne elementy w tej samej przestrzeni. Polecenie nie zmienia salda ani mapy. Prawidłowo wskazane skrzyżowanie jest osobnym przypadkiem |
| T04 | F02 | Przesuń kamerę ze zbocza w dolinę. Wybrane Z pozostaje stałe. Sprawdź każdy widok, wybór i usunięcie tylko wskazanego poziomu |
| T05 | F02, F03 | Śledź pociąg w tunelu powyżej morza i pod miastem. Sprawdź wyjazd, ręczne zawieszenie, ponowne śledzenie i wyłączenie automatyki |
| T06 | F03, F15 | Zapisz skład w połowie portalu. Po odczycie wszystkie wagony przejeżdżają raz we właściwej kolejności. Stary zapis z tunelem i rozkazami nadal działa |
| T07 | F04 | Zbuduj 5 pól 1:8 od zera, zapisz, dobuduj 3. Z wynosi kolejno 0,625 i 1. Powtórz w dół. Po rozbiórce odtwórz teren |
| T08 | F04–F06 | Sprawdź R2, R7, R32, klasyczny zakręt, S i łuk na spadku. Zgodny rozjazd działa. Pochyły peron jest odrzucony, poziomy łukowy na Z=2,5 przyjęty |
| T09 | F06, F11 | Przejedź na wprost i odgałęzieniem wszystkich typów rozjazdów. Hamowanie poprzedza ograniczenie, tył opuszcza łuk przed przyspieszeniem. Porównaj oba modele ruchu |
| T10 | F06, F07 | Zbuduj głowicę uniwersalną z automatem i bez niego. Sprawdź osiągalność, semafory na różnych Z i brak zatrzymania ogona na rozjeździe |
| T11 | F07 | Dwa składy żądają konfliktowej drogi. Sprawdź priorytet, starzenie, warunek grupy, żółty sygnał i ochronę przyznanej rezerwacji. Pokaż cykl blokad, nie zgłaszaj zwykłej kolejki |
| T12 | F08, F23 | Dwa krótkie składy zajmują oddzielne sektory 12-polowego peronu. Długi czeka na oba. W dalszym etapie połącz dwa składy i rozdziel je zgodnie z dalszymi celami |
| T13 | F03, F08 | Dodaj stację w tunelu. Bez wejścia możliwa przesiadka, bez lokalnych pasażerów. Dodaj dwa wejścia o wspólnym zasięgu, sprawdź brak podwójnego popytu i natychmiastową przesiadkę |
| T14 | F10, F17 | Zbuduj estakadę drogową nad koleją na wspólnych podporach. Budynek mieszczący się pod spodem jest dozwolony, za wysoki odrzucony. Przesunięcie podpory nie może przekroczyć rozpiętości |
| T15 | F10, F22 | Przeprowadź statek przez rozgałęziony akwedukt i most zwodzony. Zapisz podczas otwierania. Po odczycie ruch lądowy pozostaje zablokowany do zamknięcia |
| T16 | F05, F14, F17, F28 | Sprawdź wszystkie 56 uporządkowanych zmian liczby torów 1–8 na zgodnej geometrii. Dla 8 torów rozdziel grupy, połącz przebiegi, dodaj mijanki i przypisz odcinek dwóm magistralom bez zdublowania kosztów |
| T17 | F12, F24 | Planuj na pauzie. Bez cheatu także automat nie buduje, z cheatem realizacja jest dozwolona. Sprawdź granicę rezerwy finansowej i zapis postępu |
| T18 | F12, F16 | Zmień świat po wycenie. Konflikt jest wskazany, nie ma cichego wyburzenia. Rezerwacja tylko na +3 nie blokuje niskiej zabudowy. Wcześniejsza opłata jest odliczona raz |
| T19 | F11, F16, F27 | Oblicz jedną trasę przez kilka miast. Zablokuj fragment i wyklucz powierzchnię. Zmień strategię, anuluj obliczenia i sprawdź, że stary wynik nie zastąpił projektu. Pokaż przejazd i prognozę przed budową |
| T20 | F13, F25 | Przesuń punkt w profilu, rozdziel dwa tory i sprawdź sześć wykresów. Widok izometryczny i 2D pokazują ten sam przebieg. Cofnięcie przywraca koszt |
| T21 | F18 | Skopiuj wyłącznie geometrię konkurenta. Odbij własny szablon, zmień stronę ruchu, wstaw w innej grze. Zmień parametr, odłącz jedną instancję, uaktualnij tylko wybrane |
| T22 | F09, F20 | Zbuduj podziemny terminal, drogę 3+2, BUS+TRAM i sterowane skrzyżowanie miejskie. Sprawdź wyprzedzanie, zakazy, dozwolone relacje i synchronizację świateł |
| T23 | F20 | Przełącz 4+2 na 3+3 przy zajętym pasie. Ruch przeciwny rusza dopiero po opróżnieniu. Wygeneruj obwodnicę i porównaj warianty modernizacji węzła |
| T24 | F19, F30 | Poprowadź dwie linie wspólnym odcinkiem. Sprawdź przesiadkę na schemacie, ręczną korektę, skrócony kurs, granice liczebności taboru i odmowę wjazdu niezgodnego pojazdu |
| T25 | F14, F26 | Rozlicz ratę, wcześniejszą spłatę, obligację i dotację. Sprawdź przychód właściciela i wydatek użytkownika infrastruktury. Wyłączone zużycie nie pogarsza stanu |
| T26 | F15 | Otwórz klasyczny zapis, scenariusz i mapę wysokościową. Sprawdź grafiki ośmiokierunkowe, klasyczne AI, profile i ponowny zapis bez zmiany oryginału |
| T27 | F15, F16 | Porównaj powtarzalność świata po tych samych poleceniach przy różnych liczbach wątków. Na pustej dużej mapie brak pełnych kopii mapy dla kolejnych Z |
| T28 | F21, F29 | Porównaj dzielnicę przed i po uruchomieniu metra oraz P+R. Sprawdź przepływy, strefy, miejsca parkingowe, ruch pieszy i rowerowy. Wyłączenie aut prywatnych zachowuje przewozy firmowe |
| T29 | F21, F32 | Wyłącz grafikę nocy w środku doby. Zegar i kursy nadal działają. Przy tej samej sekwencji poleceń kamera nad innym miastem nie likwiduje zatoru |
| T30 | F31 | Nowa gra domyślnie nie wymaga tankowania. Po włączeniu sprawdź pojazdy z zapasem paliwa, akumulatorem i ciągłym zasilaniem oraz transport wodny i lotniczy |

## Próg odbioru

Przy każdym etapie wróć do odpowiednich prób importu, zapisu i usuwania. Porównuj saldo oraz stan sąsiednich obiektów również po błędnej operacji. Dla części jeszcze niewdrożonych raportuj „poza bieżącym etapem”. Próby interfejsu nie zastępują testów trasowania i symulacji.
