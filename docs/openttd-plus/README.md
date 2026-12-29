> See the [current roadmap](ROADMAP.md) for the stages on `main`. The Polish documents below describe the original plan.

# OpenTTD++ — pakiet wdrożeniowy 01

**Wersja 0.1 · 28 grudnia 2026 · nazwa robocza OpenTTD++ (wcześniej OpenTTD Plus)**

Pierwszy cel gracza to poprowadzić zwykłą kolej pod istniejącym miastem, zobaczyć pociąg w tunelu, skierować go rozjazdem do podziemnego peronu i wrócić na powierzchnię. Nad tunelem miasto działa dalej. Zachowujemy skalę pól, izometrię, prostotę budowania i klasyczne zakręty TTD. Nie przeliczamy świata na metry ani nie modelujemy wytrzymałości konstrukcji.

## Polecenie dla lokalnego agenta

> Pracujesz nad OpenTTD++ na bazie standardowego OpenTTD w C++ i CMake. Przeczytaj dokumenty 01, 02, F01–F03, F15 oraz testy T01–T06. Sprawdź instrukcje repozytorium i istniejące zmiany, uwzględnij rozpoczęte prace. Wykonaj M0 i pierwszy działający wycinek M1.1. Uruchom testy bazowe i nowe. Pokaż sposób odtworzenia, wyniki, ograniczenia i następny krok. Nie oznaczaj całego F01 ani M1 jako gotowych na podstawie samego podglądu. Kolejne etapy realizuj według zależności i zakresu bieżącego zadania.

## Jak czytać pakiet

- [01 — Etapy i pierwsze zadanie](01-Etapy.md) ustala proponowaną kolejność i warunki ukończenia.
- [02 — Architektura i ryzyka](02-Architektura.md) zawiera rekomendacje techniczne do weryfikacji w lokalnym kodzie.
- [03 — Mapa i geometria](03-Mapa.md) obejmuje F01–F06.
- [04 — Ruch i konstrukcje](04-Ruch.md) obejmuje F07–F11.
- [05 — Inwestycje i kompatybilność](05-Inwestycje.md) obejmuje F12–F16.
- [06 — Sieci i miasta](06-Sieci.md) obejmuje F17–F21.
- [07 — Dalszy zakres](07-Dalszy-zakres.md) porządkuje F22–F32 i otwarte decyzje.
- [08 — Odbiór](08-Odbior.md) zawiera scenariusze i macierz pokrycia.

**Status produktu.** F01–F21 opisują zaakceptowany kierunek funkcjonalny. F22–F32 rozwijają późniejsze tematy, część ich wymagań została już przyjęta. Zatwierdzenie zakresu nie oznacza implementacji ani przetestowania. Pakiet nie zawiera zmian w kodzie gry ani audytu lokalnego repozytorium.

**Pierwszeństwo.** Późniejsze decyzje zastępują wcześniejsze propozycje. Obowiązuje 1–8 torów, jedna trasa na przeliczenie, bezwzględne Z, dwa modele ruchu i cztery profile gry. Parametry opisane jako startowe, przykładowe lub proponowane podlegają strojeniu. Architektura, kolejność prac i testy są zaleceniami wykonawczymi. W przypadku rozbieżności zachowaj uzgodnione zachowanie gracza i odnotuj zmianę rozwiązania technicznego.

**Zakres na później.** Pełna symulacja mieszkańców i nocne oświetlenie mają odległy termin. Zachowaj możliwość rozbudowy, bez budowania ich w pierwszym wydaniu. Nie zmieniaj automatycznie identyfikatorów aplikacji, zapisów ani nazw w repozytorium tylko z powodu roboczej nazwy projektu.
