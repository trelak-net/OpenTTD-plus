# Sieci transportowe i miasta

## F17 — od jednego do ośmiu torów

Zakres 1–8 obowiązuje w ręcznym budowaniu, projektancie, kosztorysie, przekrojach, sygnalizacji i modernizacji. Nie zmienia limitu czterech pasów drogowych na kierunek. Proponowany odstęp 0–8 wolnych pól. Konfiguracja wspólna lub osobna dla każdego toru obejmuje rodzaj, klasę, trakcję, kierunek, limity, sygnały i profil wysokości. Możliwe jest prowadzenie metra między torami regionalnymi.

- Rozsuwaj i zbliżaj tory łukami S przy peronach wyspowych, przeszkodach, rezerwie przestrzeni i rozdzielaniu tuneli. Utrzymuj kolejność torów bez przypadkowych przecięć.
- Obsłuż każdą zmianę liczby torów od 1 do 8 i odwrotnie. Generuj rozjazdy i opcjonalne sygnały z kontrolą dozwolonych kierunków. Nie wymuszaj połączeń między niekompatybilnymi typami torów.
- Mijanki i tory wyprzedzania na zaznaczeniu lub cyklicznie wzdłuż trasy. Parametry to długość, strona, długość składów, promienie i sygnalizacja.
- Wspólne lub niezależne nasypy, wykopy i estakady. Tunele i mosty również w grupach, np. osiem torów w czterech parach. Projektant może puścić tory ekspresowe tunelem, pozostałe powierzchnią i ponownie je zbliżyć.
- Modernizacja dobudowuje tory z lewej, prawej, obu stron lub pomiędzy istniejącymi. Dostosuj obiekty, głowice i semafory. Pokaż koszt i zachowaj działające odcinki.
- Nazwana magistrala ma numer, kolor, długość, liczbę torów i stacji, liczbę korzystających składów, prędkości, wykorzystanie przepustowości i utrzymanie. Zaznaczanie, analiza i modernizacja obejmują całą magistralę. Odcinek może należeć do kilku. Dalszy zakres F28.

## F18 — szablony

Biblioteka użytkownika jest wspólna dla rozgrywek. Utwórz szablon z projektu albo wybudowanej infrastruktury. Zaznacz aktywny poziom, wszystkie poziomy, zakres Z, całą konstrukcję logiczną lub ręcznie wybrane elementy. Dla infrastruktury konkurenta kopiuj **wyłącznie geometrię**, bez prywatnych reguł, identyfikatorów i przypisań.

- Dla własnego układu wybierz tory, drogi, obiekty, stacje, sygnalizację, reguły, zasilanie, kierunki, ograniczenia i programy świateł. Teren, nazwy i grupy są opcjonalne. Domyślnie pomiń tabor i ładunki.
- Obracaj o wielokrotności 90°, odbijaj w obu osiach, zmieniaj XY i Z, dopasowuj wysokość do lokalnego terenu i konwertuj stronę ruchu. Transformuj też reguły pasów i kierunki semaforów.
- Parametryzuj m.in. liczbę torów i poziomów, długość i odstęp peronów, tory przelotowe, promień, typ głowicy, zadaszenie i automat sygnałów. Przelicz całość po zmianie parametrów.
- Punkty przyłączeniowe opisują typ, liczbę torów, kierunek, lokalne przesunięcie Z względem kotwicy szablonu, rozstaw i spadek. Dopasuj orientację i zaproponuj brakujące połączenia. Korekty podpór, ramp, tuneli, klasy mostu czy toru wymagają zatwierdzenia.
- Biblioteka oferuje wyszukiwanie, miniatury, kategorie własne, ulubione, wymiary, zakres Z i orientacyjną cenę. Wstawienie do innego świata ponownie sprawdza dostępność dodatków, technologię i rok.
- Powiązane instancje można odłączyć. Po zmianie wzorca pokaż koszt oraz podział na możliwe, wymagające korekty i niemożliwe. Modernizuj tylko zatwierdzone obiekty. Samo otwarcie starszego świata nie uruchamia przebudowy.
- Fabryczna biblioteka zatwierdzona. Proponowana pula 88 wzorców obejmuje 15 skrzyżowań kolejowych, 12 głowic, 10 dworców, 8 terminali, 8 stacji metra, 12 węzłów autostradowych, 10 skrzyżowań miejskich, 8 zajezdni i 5 obiektów wodnych. Liczebność jest celem orientacyjnym.

## F19 — metro i kolej miejska

Lekkie, standardowe i ekspresowe metro z prędkościami startowymi 80, 120 i 160 km/h. Trzecia szyna, sieć trakcyjna i pojazdy hybrydowe. Przejazd z metra na zwykłą kolej elektryczną wymaga zgodności taboru, zasilania i torowiska. Zwykła kolej pozostaje dostępna w tunelach.

Stacje boczne, wyspowe, jednotorowe, ekspresowe z torami przelotowymi, przesiadkowe, końcowe, nadziemne i zintegrowane. Wiele wejść z własnym zasięgiem może obsługiwać kilka poziomów. Samodzielne wejście od jednego pola, możliwe też płatne wejście w istniejącym budynku bez rozbiórki.

Linia przewozowa ma nazwę, numer, kolor, stacje, odgałęzienia i pojazdy. Kilka linii może dzielić tor. Generuj schemat sieci z przesiadkami i połączeniami z innymi środkami transportu, możliwością korekty położenia stacji, podglądem składów i przejściem do mapy. Rozszerzenie F30.

- Steruj odstępami w szczycie, poza nim i nocą, minimalną i maksymalną liczbą składów oraz docelowym zapełnieniem. Nadmiarowe składy zjeżdżają do zajezdni lub na tory odstawcze. Przed F21 obsłuż stały interwał.
- Zawracanie przy peronie, za stacją, na pętli lub zjazd do zajezdni. Możliwe skrócone kursy na najbardziej obciążonym odcinku.
- Metro autonomiczne od określonego roku, także jako modernizacja. Zakładamy wyższy koszt infrastruktury, niższą eksploatację i krótsze bezpieczne odstępy. Rok i parametry wymagają balansowania.
- Projektant całej sieci przyjmuje miasto, budżet i typ metra. Analizuje ludność, pracę, handel, dworce, lotniska, sieć i ruch. Proponuje trasy, stacje, wejścia, zajezdnie i składy w projekcie F12. Wpływ na korki, zabudowę, zatrudnienie, rozwój i reputację rozwijają F21 i F29.

## F20 — skrzyżowania i węzły drogowe

Ręczne i parametryczne skrzyżowania T i X klasyczne lub z wydzielonymi relacjami, Y symetryczne i asymetryczne, ronda jedno- i wielopasmowe, turbinowe, spiralne, z estakadą lub tunelem. Węzły diamentowe, trąbkowe, koniczynki, półkoniczynki, turbinowe, wielopoziomowe Stack, wiatrakowe, rozbieżne diamentowe DDI, kierunkowe T i hybrydowe.

- Wskaż dwie drogi, wybierz typ, liczbę pasów dróg i łącznic, promień, nachylenie, prędkość, poziomy, konstrukcję i rezerwę rozbudowy. Wygeneruj łącznice, pasy pomocnicze, oznaczenia, ograniczenia i światła.
- Pasy włączenia, zwalniania, zanikające, do skrętu, jezdnie zbiorczo-rozprowadzające i serwisowe, dynamiczne użycie pasa awaryjnego. Długość ręczna lub na podstawie prędkości. Automatyczny lub ręczny wybór połączeń z pasa wjazdowego na wyjazdowy.
- Sterowanie odwracalnym pasem według czasu lub natężenia. Zamknij wjazd, opróżnij, dopiero potem otwórz przeciwny kierunek. Dla sześciu pasów obsłuż 4+2, 3+3, 2+4.
- Dynamiczne znaki mogą zwalniać ruch, zamykać pasy i odcinki, otwierać awaryjny, kierować na obwodnicę lub proponować objazd ciężarówkom.
- MOP, parkingi ciężarowe, stacje paliw i ładowania, punkty poboru opłat i bramownice, zatoki awaryjne, ekrany akustyczne i oświetlenie. Funkcja tankowania zależy od F31.
- Raportuj natężenie, stosunek popytu do przepustowości, oczekiwanie, kolejkę i udział tranzytu. Porównaj zmianę programu, pasy, rondo, estakadę i węzeł pod względem kosztu i prognozy. Wybrany wariant trafia do F12.
- Projektuj obwodnicę częściową, pierścień lub trasę średnicową z węzłami, połączeniami, przekrojem, przeprawami i prognozą wpływu na centrum.

## F21 — mieszkańcy i prywatny ruch, odległy termin

Symuluj grupy mieszkańców oraz potoki podróży. Widoczne pojazdy reprezentują część ruchu. Poziomy intensywności to wyłączony, bardzo niski, niski, normalny, wysoki, bardzo wysoki i własny. Startowe wartości względne 0/10/25/50/75/100%. Dla Extended proponowany normalny. Wyłączenie prywatnych aut nie usuwa firmowego taboru.

- Niezależny zegar dobowy z regulacją długości doby, przykładowo 10, 20, 30 lub 60 minut przy normalnym tempie. Poranny i popołudniowy szczyt, szkoły, praca, handel, turystyka, rekreacja, wyjazdy służbowe, powroty i noc. Wspólny czas dla rozkładów, pasów i sygnalizacji, osobna oprawa F32.
- Cele lokalne, międzymiastowe i tranzytowe. Wybór między dojściem, rowerem, autem, autobusem, tramwajem, metrem, koleją, statkiem i lotnictwem według czasu, oczekiwania, przesiadek, dojścia, cen, paliwa, opłat, parkowania, korków i pojemności. Podróż może łączyć samochód, P+R, kolej, metro i dojście. Nie licz tej samej podróży jako kilku niezależnych źródeł popytu.
- Parkingi naziemne, wielopoziomowe, podziemne, P+R, Kiss & Ride, przydrożne i ciężarowe. Obsłuż pojemność, ceny i zwolnienia dla pasażerów. Pojazdy osobowe, dostawcze, motocykle, taksówki, kampery, elektryczne i autonomiczne zależnie od epoki. Kliknięcie ujawnia trasę, cel i oczekiwany czas.
- Strefy piesze, zamieszkania, czystego transportu, płatnego wjazdu i parkowania, bez ciężarówek oraz tylko dla transportu publicznego. Harmonogramy i wyjątki. Chodniki, przejścia, kładki, przejścia podziemne, deptaki, drogi i parkingi rowerowe oraz wypożyczalnie.
- Mapy źródeł, celów, kierunków, natężenia, niedostatecznej obsługi, czasu do centrum, dostępności transportu i zajętości parkingów. Raport dzielnicy obejmuje populację, podróże, podział modalny, średni czas i niezrealizowany popyt.
- Współdziel wyniki tras, ogranicz liczbę obiektów i szczegółowość grafiki. Zagregowany ruch nadal zużywa przepustowość. Oddalenie kamery nie likwiduje korka.
