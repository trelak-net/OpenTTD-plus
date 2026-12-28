# Architektura — propozycja dla lokalnego agenta

Punkty wejścia sprawdzone w [bazowej rewizji forka](https://github.com/trelak-net/OpenTTD-plus/tree/180785442151f9d8d347ecba26beab44ef89b14f). Potwierdź ich odpowiedniki w lokalnej gałęzi. To wskazówki do analizy, a nie gotowe interfejsy API.

| Obszar | Punkt wejścia | Co ustalić |
|---|---|---|
| Budowa i ruch w portalu | [tunnelbridge_cmd.cpp](../../src/tunnelbridge_cmd.cpp), `CmdBuildTunnel`, `Track::Wormhole` | Gdzie klasyczny portal przejmuje pojazd i kiedy aktualizuje widoczność |
| Wybór drogi | [follow_track.hpp](../../src/pathfinder/follow_track.hpp), `FollowTileExit` | Jak zastąpić przejście między portalami dla odcinka z rozjazdem |
| Ruch wagonów | [train_cmd.cpp](../../src/train_cmd.cpp) | Przejścia do i z `Track::Wormhole`, cofanie oraz odwracanie składu |
| Zapis | [map_sl.cpp](../../src/saveload/map_sl.cpp), [opis formatu](../savegame_format.md) | Wersjonowanie, obsługa dawnych zapisów i odbudowa indeksów |

## 1. Przestrzeń

- Zachowaj istniejący teren. Dodatkowe odcinki indeksuj po polu XY tylko tam, gdzie występują. Jedno pole może zawierać wiele części tego samego łuku i kilka niezależnych wysokości.
- Proponowana reprezentacja Z16 to liczba całkowita ze znakiem. Morze = 0, poziom −1 = −16, pięć pól podjazdu 1:8 od zera daje +10. Podczas zmiany kierunku sprawdź zaokrąglanie wartości ujemnych. Nie utożsamiaj Z16 z pikselami widoku.
- Przechowuj stabilną tożsamość odcinka oraz końcówki z pozycją, wysokością, kierunkiem i zgodnością typów ruchu. Powiąż łuk lub pochylnię z przebiegiem wzdłuż całej długości. Indeks pól jest pochodny. Nie kopiuj pełnego obiektu na każde pole.
- Kolizje i połączenia rozpatruj w miejscu przecięcia. Wspólne XY nie tworzy połączenia. Na zgodnym Z rozróżnij rozjazd, przecięcie bez przejścia między torami i niedozwolone nakładanie. Dla pochylni nie wystarcza wysokość na początku pola.
- Jedna jednostka różnicy poziomu pozwala piętrować płaskie tory. Zerowa warstwa gruntu nad stropem nie oznacza zerowej wysokości tunelu. Nie dodawaj modelu fundamentów. Rozdziel regułę budowy pod domem od kontroli wysokości domu pod estakadą.

## 2. Sieć i ruch

Wspólne zapytanie o możliwy następny odcinek powinno służyć wyznaczaniu trasy, rezerwacji i faktycznemu ruchowi. Dla starego prostego tunelu można zachować optymalizację, o ile nie ukrywa wewnętrznych decyzji, sygnałów i zajętości. Przy rozbudowie wyeliminuj alternatywny skrót omijający stację.

Rezerwuj odcinki, miejsca konfliktu i sektory. Zwolnienie następuje po przejeździe ostatniego wagonu. Zapamiętaj przebytą drogę składu, żeby wagony nie wybierały gałęzi ponownie. Wspólna długość drogi steruje odstępem wagonów, sygnałami, profilem i kosztorysem. Warstwa rysowania może aproksymować orientację bez zmiany fizyki.

## 3. Od szkicu do wykonania

1. Narzędzie ręczne, projektant i szablon tworzą ten sam opis planowanych zmian.
2. Walidator odczytuje świat z nałożonym projektem. Zwraca koszty, kolizje, zależności oraz dokładne miejsce problemu. Żadne saldo ani pole nie zmienia się w podglądzie.
3. Optymalizacja w tle czyta spójny obraz danych. Najpierw odrzuć zakazy, dopiero potem porównaj koszt, czas i preferencje. Przy remisie użyj stabilnej kolejności. Wynik ma identyfikator wersji projektu.
4. Przed realizacją ponownie sprawdź świat, pauzę, uprawnienia, saldo i wymagane rezerwacje. Odrzuć spóźnione wyniki. Wykonaj jawnie wybraną jednostkę prac bez przypadkowo pozostawionej połowy konstrukcji. Częściowa realizacja wymaga trybu etapowego lub budżetowego.
5. Oddziel płatną rezerwację przestrzeni od szkicu i od operacyjnej rezerwacji przejazdu. Uwzględnij wcześniej wniesione opłaty dokładnie raz. Zmiana preferencji użytkownika lub kamery nie wpływa na stan świata.

## 4. Trwałość i wydajność

Wersjonuj dane dodatkowe. Przy starym zapisie zbuduj zgodne odwzorowanie portali, identyfikatorów i rozkazów. Sprawdź brakujące odwołania, granice i cykle zależności. Zachowuj definicje użytych szablonów lub ich wersje w świecie, aby brak lokalnej biblioteki nie niszczył zapisu. Nie zapisuj cache tras jako źródła prawdy.

Unieważniaj zmienione regiony i zależne trasy. Mierz czas kroku, pamięć, rozmiar zapisu, czas przywrócenia oraz koszt wyszukania drogi na identycznych mapach. Porównuj stan przy różnych ustawieniach obrazu i liczbach wątków. Przyszły serwer powinien móc wykonywać polecenia bez renderera.

## 5. Próby wymagające wczesnego prototypu

- Łuk o zadanym promieniu i kącie nie zawsze kończy się w legalnym punkcie siatki. Pokaż próbę dla 45° i łuku S, sprawdź styczność i brak szczelin. Nie zmieniaj po cichu promienia.
- Na łuku wielotorowym z podjazdem różne długości torów mogą dać różne końcowe Z. Sprawdź zgodność końców albo zaproponuj korektę profilu.
- Wybór Z przy ułamkowym peronie i obiektach nad sobą wymaga jawnego wskazania zaznaczonej konstrukcji. Testuj usuwanie w widoku przekrojowym.
- Nie mieszaj klasy toru, zasilania, typu pojazdu, kierunku ruchu, zarządcy i logicznej nazwy linii. Zmiana jednej właściwości nie może usuwać pozostałych.
