# Ruch, stacje i konstrukcje

## F07 — sygnalizacja kolejowa

Wszystkie obsługiwane typy semaforów, w tym PBS, działają na powierzchni, pod ziemią, na obiektach nadziemnych, łukach, pochylniach i przy stacjach. Automatyczne rozmieszczanie jest domyślnie włączone, wyłączalne w ustawieniach i przy generowaniu głowicy.

- Konfiguracja obejmuje typ, odstęp wzdłuż toru (propozycja 1–64 pól), stronę semafora, stronę ruchu, ustawianie przy rozjazdach i peronach oraz długość składu. Kierunek każdego toru jest niezależny, także dwukierunkowy.
- Przy składzie długości 7 pól unikaj miejsca oczekiwania, które zostawia ogon na rozjeździe lub przejeździe. Koryguj rozstaw lokalnie, ostrzegaj o nierozwiązywalnych konfliktach.
- Sygnalizacja wielostawna z wyprzedzającym hamowaniem. Zielony pozwala kontynuować, żółty zapowiada ograniczenie, czerwony wymaga zatrzymania. Sygnał nie zastępuje walidacji rezerwacji.
- Pięć poziomów priorytetu od 1 do 5. Zwiększaj efektywny priorytet oczekujących. Nie odbieraj przyznanej rezerwacji. Remisy rozstrzygaj powtarzalnie.
- Warunki semafora mogą uwzględniać rodzaj przewozu, długość, prędkość maksymalną, grupę, cel oraz zajętość innego odcinka. Wyjaśniaj niespełniony warunek.
- Warstwa diagnostyczna rozróżnia tor wolny, zarezerwowany, zajęty, konflikt i trasę wskazanego pojazdu. Kliknięcie ujawnia przyczynę czerwonego sygnału, blokujący skład, rezerwację, długość odcinka i kierunek.
- Zgłaszaj cykl wzajemnych blokad wraz z lokalizacją i podświetleniem uczestników. Zwykła kolejka nie jest zakleszczeniem. W pierwszej wersji rozwiązanie pozostaw graczowi.
- Zbiorcza zmiana typu, rozstawu i kierunku, usuwanie i ponowne rozmieszczanie muszą uwzględniać bieżące rezerwacje.

## F08 — kompleksy stacyjne

Jedna stacja może łączyć ruch pasażerski i towarowy, kolej, metro, tramwaje, autobusy oraz wiele poziomów o różnej orientacji. Perony mogą być przesunięte względem siebie, różnej długości, proste lub łukowe, zawsze poziome. Dostępne także na estakadach i w istniejących tunelach bez wcześniejszego usuwania tunelu.

**Budowa.** Zachowaj szybkie przeciągnięcie kompletnej stacji. Moduły obejmują perony boczne, wyspowe i końcowe, tory przelotowe bez peronów, budynki, wejścia, przejścia, zadaszenia, hale, place i parkingi. Wzdłuż istniejącego toru wskaż początek, koniec, stronę i styl. Rozbudowa pozwala wydłużać perony, dodawać równoległe, kopiować poziom, dodawać tory przelotowe oraz dostosowywać głowice i sygnały.

**Obsługa miasta.** Stacja podziemna potrzebuje przynajmniej jednego wejścia na powierzchni do przyjmowania lokalnych pasażerów. Bez wejść obsługuje przesiadki. Zasięg to suma obszarów wejść bez wielokrotnego liczenia tych samych budynków. Przesiadki w kompleksie są natychmiastowe. Czekanie na kolejny kurs jest odrębne. Warunek wejścia pasażerskiego nie blokuje terminala towarowego pod zakładem.

**Ruch.** Automatyczne numery, edytowalne nazwy i grupy. Rozkaz może wybrać peron automatyczny, preferowany z alternatywą, wymagany, grupę lub najkrótszy pasujący. Obsłuż przypisanie dla grupy pociągów. Zakładka peronów pokazuje poziom, długość, stan, skład, przyjazd, odjazd i przejście kamery na właściwe Z.

**Sektory.** Dwa krótkie składy mogą obsługiwać oddzielne sektory A/B jednego toru przy bezpiecznym dojeździe. Długi skład może zarezerwować sąsiednie sektory razem, jeśli są wolne. Sprawdzaj całą drogę do sektora, nie pozwalaj przejechać przez stojący skład.

## F09 — drogi i tramwaje

- Pod ziemią i na powierzchni buduj drogi jedno- i dwukierunkowe, autostrady, tramwaje samodzielne i na jezdni, ronda, skrzyżowania, terminale pasażerskie i towarowe, przystanki i zajezdnie. Obsłuż estakady zgodnie z F10.
- Do czterech pasów na kierunek, także 3+2. Szerokość wpływa na zajmowane pola. Pasy ogólne, autobusowe, ciężarowe, tramwajowe, BUS+TRAM i ograniczone do grupy, z dozwolonymi skrętami.
- Zmiana pasa, wyprzedzanie i powrót, omijanie stojącego autobusu, wybór pasa przed skrętem, włączanie i wyłączanie oraz reakcja na zator. Sprawdzaj lukę i legalność manewru.
- Stanowiska przelotowe i końcowe, rezerwacje dla grup lub linii, automatyczny wybór wolnego stanowiska, wspólne wejścia z metrem i koleją.
- Sygnalizacja automatyczna zależna od natężenia albo ręczna z programem faz, czasami, kierunkami i priorytetem dróg, autobusów i tramwajów. Synchronizacja skrzyżowań tworzy zieloną falę.
- Organizacja ruchu na drogach miejskich bez wykupu. Obejmuje pierwszeństwo, ograniczenia prędkości, zakazy skrętu, zawracania, wyprzedzania i wjazdu ciężarówek oraz czasowe zamknięcia.
- Widok płynności od ruchu swobodnego przez spowolnienie i korek do zakleszczenia, analogiczny dla kolei. Prywatne auta są wyłączalne niezależnie od istnienia dróg.

## F10 — mosty, estakady i akwedukty

Brak odrębnego limitu całkowitej długości mostu. Maksymalne przęsło zależy od konstrukcji. Typy drewniane, kamienne łukowe, stalowe kratownicowe i belkowe, betonowe zwykłe i segmentowe, podwieszane, wiszące i zwodzone. Uwzględniaj rok dostępności. Preferencje automatyczne obejmują koszt, prędkość, kompromis lub styl.

Most może zmieniać nachylenie, skręcać, zawierać rozjazdy, sygnały, skrzyżowania, stacje i przystanki. Dopuszczaj wiele niezależnych poziomów na wspólnych podporach z osobnymi wjazdami. Automatycznie omijaj podporami drogi, budynki, inne mosty i szlaki żeglugowe. Pozwól przesunąć lub zmienić podporę w granicach dopuszczalnego przęsła. Nad istniejącym budynkiem sprawdź wolną wysokość. Pod estakadą dopuszczaj tylko pasującą zabudowę, także przy późniejszej przebudowie.

**Most zwodzony.** Wykryj statek, zablokuj nowe wjazdy, poczekaj na zwolnienie pomostu i bezpieczne zakończenie przyznanych przejazdów, otwórz, przepuść statki, zamknij, przywróć ruch lądowy. Obsłuż priorytet lądowy, wodny, zrównoważony i harmonogram. Zapis w każdej fazie zachowuje blokady.

Modernizacja obejmuje zmianę typu, szerokości, poziomów, wysokości, geometrii, trakcji i sygnalizacji. Akwedukty mogą skręcać, krzyżować się i rozgałęziać. Nie zakładaj automatycznie spadku lustra wody na wzór toru.

## F11 — ruch pojazdów

Dwa modele ruchu. Klasyczny zachowuje dotychczasowe zachowanie tam, gdzie geometria na to pozwala. Rozszerzony jest domyślny w Extended. Nie dodawaj trzeciego modelu dla profilu Advanced.

| Promień kolejowy | R2 | R3 | R4 | R6 | R8 | R12 | R16 | R24 | R32 |
|---|---|---|---|---|---|---|---|---|---|
| km/h na start | 60 | 80 | 100 | 140 | 180 | 240 | 300 | 400 | 500 |

Interpoluj między punktami, zachowaj zasady klasycznych łuków. Odrębne charakterystyki dla dróg, tramwajów, metra i maglevu wymagają strojenia. Startowe klasy toru niezależne od trakcji to przemysłowa 60, lokalna 100, regionalna 160, magistralna 200, dużych prędkości 350 km/h i specjalna bez dodatkowego limitu. Dopuszczaj modernizację i ręczny limit osobno w każdym kierunku.

Stosuj najniższe obowiązujące ograniczenie. Planuj hamowanie przed sygnałem, peronem, łukiem, rozjazdem, ograniczeniem i wolniejszym pojazdem. Po ograniczeniu torowym uwzględnij ostatni wagon. Wpływ podjazdu 1:n przyjmij początkowo jako 1/n wpływu podjazdu 1:1, z uwzględnieniem masy pojazdów i ładunku na poszczególnych odcinkach oraz mocy. Płynnie orientuj wagony i zachowuj odstępy. Samochody płynnie zmieniają pas.

Przed budową symuluj wybrany model lokomotywy i skład. Pokaż długość, czas, prędkość maksymalną, średnią, minimum na podjeździe, liczbę hamowań i kolory prędkości wzdłuż trasy. Oznacz założenia dotyczące ruchu. Automatyczne łączenie i rozdzielanie składów rozwija F23.
