# Dalszy zakres i decyzje otwarte

Poniższa tabela rozdziela ustalenia od rozszerzeń wymagających kolejnej rozmowy. Numery zachowujemy dla ciągłości. Nie trzeba implementować całego wiersza, żeby dostarczyć powiązaną funkcję z F01–F21.

| ID i temat | Ustalony zakres lub źródło | Pozostaje do zaprojektowania |
|---|---|---|
| F22 · infrastruktura wodna | F10 obejmuje akwedukty z zakrętami, skrzyżowaniami i rozgałęzieniami oraz mosty zwodzone | Wielostopniowe śluzy, windy dla statków, tunele żeglugowe i porty to propozycje |
| F23 · dynamiczne składy | F11 pozwala automatycznie połączyć dwa składy na stacji, przejechać wspólny odcinek i rozdzielić je do różnych celów. Uwzględnij sektory F08 | Reguły oczekiwania na spóźnionego partnera, dziedziczenie rozkazów, numeracja i stacje rozrządowe |
| F24 · realizacja inwestycji | F12 domyślnie buduje natychmiast. Opcjonalny czas robót zależy od inwestycji. Działają etapy, rezerwa i zakaz budowy na pauzie bez cheatu | Rozliczanie robót w toku, objazdy, czas zamknięć, maszyny i animacje |
| F25 · edytor 2D | Opcjonalny rzut z góry do projektowania prostych, łuków i rozjazdów tego samego projektu co F13 | Jednoczesne wyświetlanie obu edytorów, układ okien i skróty |
| F26 · dostęp do infrastruktury | F14 dopuszcza płatne korzystanie innych firm z dróg, mostów, tuneli, torów, peronów i terminali. Możliwa firma infrastrukturalna bez pojazdów | Taryfy, priorytety, wygaszanie dostępu podczas przejazdu, wspólne finansowanie |
| F27 · rentowność | F16 szacuje wynik przed budową z ludności, produkcji, pojazdów, kosztów budowy i utrzymania. Szacunek ma wskazywać założenia | Horyzont, okres zwrotu, konkurencja, scenariusze zmian popytu i model prognozy |
| F28 · magistrale | F17 zatwierdza nazwane magistrale kolejowe, statystyki i zbiorcze zarządzanie. Odcinek może należeć do kilku magistral | Rozszerzenie na autostrady, drogi, metro i tramwaje oraz przypisywanie wspólnych kosztów |
| F29 · rozwój miast i dzielnic | F19 i F21 wiążą dostępność transportu publicznego z kierunkiem i intensywnością zabudowy, popytem i ruchem | Tempo zmian, typy dzielnic, miejsca pracy, ograniczenie sprzężenia zwrotnego wzrostu |
| F30 · schematy sieci | F19 zatwierdza automatyczny schemat kolorowych linii metra, przesiadki, korekty i przejście do mapy | Jeden schemat dla całej firmy i wszystkich środków transportu, obsługa bardzo dużych sieci |
| F31 · paliwo i energia | Opcjonalne zużycie oraz uzupełnianie paliwa lub energii we wszystkich rodzajach transportu, domyślnie wyłączone. Uwzględnij parę, spalinowe, zasilanie ciągłe, akumulatory, flotę wodną i lotnictwo | Zapasy, zasięg, obsługa braku energii, taryfy i automatyczne postoje. Nie wymagaj ładowania pojazdu zasilanego stale z sieci |
| F32 · dzień i noc | Zatwierdzony wizualny cykl oświetlenia świata, ulic, budynków, stacji, tuneli, świateł pojazdów i semaforów. Niezależny wyłącznik wobec zegara F21 | Krzywa jasności, widoczność podczas budowy, grafiki zastępcze i budżet renderowania |

## Decyzje potrzebne przed konkretnym etapem

1. **M1–M2.** Ustalić wysokości graniczne w kodzie, wybór ułamkowego Z i regułę próbkowania łuków na siatce. Sprawdzić ciągłość przy ujemnym Z oraz styku portalu ze spadkiem.
2. **M3.** Dobrać parametry hamowania i pierwszeństwa. Ustalić zachowanie przy braku osiągalnego wymaganego sektora oraz bezpieczny sposób przebudowy zajętych torów.
3. **M4.** Czy R32 ogranicza tylko wybór gracza, czy także wynik na torze zewnętrznym? Określić współczynniki kosztów 5–8 torów i maksymalną dopłatę za głębokość.
4. **M5–M6.** Ustalić zachowanie przy przekroczeniu budżetu, zależnościach w częściowej realizacji i brakujących dodatkach w szablonach. Zmiany kosztu lub geometrii muszą być widoczne przed zakupem.
5. **M7 i później.** Uzgodnić liczenie pasów pomocniczych względem limitu czterech, skalę zegara, lata dostępności technologii, parametry ekonomiczne i zakres testów wydajności.

Nie ma zatwierdzonego projektu rozbudowy lotnictwa jako osobnego obszaru. Zachowaj istniejące lotniska i ich integracje wymienione w innych funkcjach. Nie przypisuj nowych numerów bez uzgodnienia.
