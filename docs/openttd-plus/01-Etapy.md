# Etapy wdrożenia OpenTTD++

Numery F identyfikują funkcje. M określa proponowaną kolejność dostarczania grywalnych wersji. Jedna funkcja może dojrzewać w kilku etapach. Priorytet mają tunele miejskie, perony pod ziemią, łuki i pochylnie. Testy T opisano w [scenariuszach odbioru](08-Odbior.md).

## M0 — ustal punkt odniesienia

1. Sprawdź bieżący commit, lokalne zmiany i gałęzie. Zachowaj pracę lokalnego agenta. Odczytaj instrukcje dla tej wersji repozytorium i zasady budowania. Nie pobieraj innego forka jako bazy.
2. Zbuduj lokalną wersję bez nowych zmian. Zanotuj system, kompilator, opcje CMake, zestaw bazowy, komendy i wyniki testów. Sprawdź, czy wykryto testy. Osobno opisz wcześniejsze błędy.
3. Przygotuj małą mapę regresyjną z miastem, dwoma portalami, klasycznym tunelem, stacją i pociągiem. Zachowaj kopię zapisu, położenie pojazdu, rozkazy, saldo i czas przejazdu. Zmierz pamięć i czas kroku także na dużej mapie bez nowych elementów.
4. Prześledź budowę, trasowanie, ruch, rezerwację, rysowanie, zapis oraz usuwanie jednego tunelu. Porównaj z [propozycją architektury](02-Architektura.md). Zapisz różnice i wybór reprezentacji.

**Odbiór M0.** Powtarzalna procedura bazowa i lista miejsc integracji. Dla każdej niedostępnej próby podaj przyczynę.

## M1 — przestrzeń i pierwszy przejazd pod miastem

### M1.1 — dwa poziomy i trwałość danych

- Dodaj podpisaną wysokość w jednostkach 1/16 i rzadki indeks dodatkowych odcinków. Pierwsze narzędzie może być diagnostyczne.
- Na płaskiej mapie Z=0 umieść prosty tor na −1 i poprzeczny na −2 pod tą samą ulicą. Daj możliwość wyboru poziomu, podglądu i usunięcia jednego toru.
- Wykryj próbę ponownego zajęcia identycznej przestrzeni. Dopuszczaj legalne połączenie wskazane narzędziem. Oddziel kosztorys od wykonania.
- Dodaj zapis, odczyt, kontrolę błędnych danych i test bez nowej sekcji w starym zapisie. W tym kroku pojazdy nie muszą korzystać z nowych torów.

**Odbiór.** T01–T03 oraz część T04 dotycząca wyboru poziomu. Po ponownym wczytaniu każdy tor da się wskazać osobno. Usunięcie dolnego nie zmienia górnego ani ulicy.

### M1.2 — przejazd

Połącz powierzchnię z jednym odcinkiem podziemnym przez dwa portale. Dodaj przejazd całego składu, zajętość, wybór trasy i powrót na powierzchnię. Wprowadź minimalny widok podziemny oraz automatyczne śledzenie. Obsłuż zapis z częścią wagonów w portalu. Odbiór T04–T06. To pierwszy grywalny wycinek, bez pełnego metra.

## Kolejne wydania

| Etap | Główne prace i zależności | Scenariusz kończący etap |
|---|---|---|
| M2 · geometria | Po M1 dodaj F04–F06 i podstawy F11. Najpierw proste spadki, potem łuki, rozjazdy i przecięcia | Skład pokonuje łuk na spadku i wybiera gałąź bez przeskoku pozycji. T07–T09 |
| M3 · kolej pod miastem | F07, F08, podstawy F19. Rezerwacje poprzedzają jednoczesną obsługę sektorów | Dwa składy obsługują podziemny dworzec, metro przecina zwykłą kolej na innym Z. T10–T13, T24 |
| M4 · magistrale | F10, F17, fizyczna część F28, podstawowe koszty F14 | Od jednego do ośmiu torów na wspólnych i oddzielnych konstrukcjach. T14–T16 |
| M5 · inwestycje | F12, F16, prognoza przejazdu F11, podstawy F27. Wykorzystaj wspólną walidację z M1 | Projekt na pauzie, jedna trasa, kosztorys, zmiana świata, etapowanie i kontrola rezerwy. T17–T19 |
| M6 · projektowanie | F13, F18, F25, modernizacja F06 i F17 | Korekta w dwóch widokach, powiązane szablony i aktualizacja wybranych obiektów. T20–T21 |
| M7 · drogi | F09, F20 i programy sygnalizacji. Ruch testowy można wygenerować bez F21 | Wielopasmowy węzeł, sygnalizacja i bezpieczna zmiana kierunku pasa. T22–T23 |
| M8 · zarządzanie | F14, F23, F24, F26–F28, F30, operacyjna część F19 | Finansowanie, współdzielenie, podział składu, analiza kosztów i schemat sieci. T12, T24–T27 |
| M9 · woda | F22 po doprecyzowaniu. Uwzględnij wcześniej uzgodnione akwedukty i mosty F10 | Statek przechodzi przez akwedukt i most zwodzony. T15. Lotnictwo poza szczegółowym zakresem pakietu |
| M10 · odległy termin | F21, F29, F32, docelowe godziny szczytu F19, analiza ruchu F20 i pełne prognozy F27 | Miasto reaguje na nową linię. Zmiana kamery i wyłączenie nocy nie zaburzają ruchu. T28–T29 |

F31 ma osobną, późniejszą kolejkę po ustaleniu zasad uzupełniania energii. F15 obowiązuje przekrojowo od M0. Termin sieciowej gry wieloosobowej pozostaje otwarty. Dostęp do infrastruktury można najpierw sprawdzić między firmami w jednej symulacji.

## Raport po każdej zmianie

Podaj etap, zakres F, bazowy commit, zmienione mechanizmy, sposób uruchomienia, scenariusze zaliczone i pominięte, wpływ na starsze zapisy, wynik pomiarów oraz następny mały krok. Przy zmianach widoku dołącz obraz tej samej lokalizacji przed zmianą i po niej. Oddziel prototyp, działającą część i pełne spełnienie wymagań.
