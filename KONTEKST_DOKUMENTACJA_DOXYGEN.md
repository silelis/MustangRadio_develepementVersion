# Dokumentacja kodu (Doxygen) – kontekst

## Stan (2027-01-02): posprzątane na polecenie użytkownika
- W `02_Firmware/05 Documentation/` został sam `make_documentation.py`. Dokumentacja, tłumaczenia, ustawienia, Doxygen, Graphviz, Ollama i model są usunięte z komputera użytkownika; program przy następnym uruchomieniu zapyta o ustawienia i zainstaluje je od nowa.
- **Gotowe tłumaczenia (ok. 40 min pracy modelu i ręczne poprawki) są w gicie, w commicie `ba63375f`.** Przywrócić przed następnym tworzeniem dokumentacji: `git checkout ba63375f -- "02_Firmware/05 Documentation/translations_en.json" "02_Firmware/05 Documentation/translations_pl.json"`.

## Cel (ustalenia z użytkownikiem, 2027-01-01)
- **Dokumentacja w dwóch językach: polskim i angielskim (działa).** Opisy w kodzie pisać na razie po polsku.
- Jeden plik na Windows i Linux, uruchamiany dwuklikiem, sam instaluje to, czego brakuje.
- **Ollama i model tylko po zgodzie użytkownika**, a wcześniej sprawdzenie, czy już są (serwer, PATH, typowe katalogi, podana ścieżka, własne modele); języki do wyboru; język oryginału rozpoznawany (opisy bywają mieszane polsko-angielskie).

## Narzędzie: `02_Firmware/05 Documentation/make_documentation.py` (Python 3)
- Dwuklik albo `python3 make_documentation.py` otwiera **menu** (strzałki, Enter, Esc; spacja i `a` na listach): utwórz, otwórz gotową, ustawienia, odinstaluj, koniec. Gdy ustawienia są zapisane, po 10 s bez klawisza (`AUTO_START`) dokumentacja powstaje sama. Opcje pomijają menu: `--setup` (ustawienia + tworzenie), `--uninstall`, `--no-open` (bez przeglądarki). Bez klawiatury (uruchomienie z innego programu) menu nie ma. Odinstalowanie: lista z zaznaczaniem, na początku nic nie jest zaznaczone, potem jedno potwierdzenie. Menu sprawdzone symulowanymi klawiszami na Windows i Linux (9 scenariuszy, odinstalowanie na atrapie, 2027-01-02). Blokada (`only_one`): drugie uruchomienie w tym samym czasie kończy się komunikatem; plik blokady jest w katalogu tymczasowym systemu, po awarii zwalnia ją system.
- Odinstalowanie pokazuje tylko modele, programy i pakiety, które zainstalował skrypt (lista `installed` w ustawieniach), oraz wygenerowane strony, tłumaczenia i ustawienia. Ustawienia zostają, dopóki jest coś do odinstalowania.
- Do działania wystarczy sam `make_documentation.py` w tym katalogu. Kolejne uruchomienia korzystają z `translations_*.json`; bez nich tłumaczenie trwa od nowa ok. 40 min.
- Zakres: nasz kod z `02_Firmware/01_ESP32/HMI_and_bluetooth` i `02_Firmware/02_STM32` (bez bibliotek, HAL i buildów).
- Doxygen czyta tylko komentarze w swoim formacie, więc skrypt jest też filtrem (`--filter <język> <plik>`): zamienia w locie zwykłe `//` i `/* */`. Źródła bez zmian.
- Za każdym razem dokumentacja powstaje od nowa z bieżącego kodu; poprzednia znika dopiero, gdy nowa jest gotowa.
- Strona główna to `README.md` projektu z odnośnikami do części **STM32** i **ESP32** oraz do drugiego języka. Części są osobne, bo oba układy mają klasę `StepperOptoPowerOFF` i Doxygen mieszał je na jednej stronie.
- Pliki obok skryptu:
  - `html_pl/`, `html_en/` – wynik (nie w gicie),
  - `documentation_settings.json` – języki, zgoda na tłumaczenie, model (nie w gicie, osobno na każdym komputerze),
  - `translations_pl.json`, `translations_en.json` – gotowe tłumaczenia (w gicie, można poprawiać ręcznie).

## Tłumaczenie
- Lokalny model Ollama (domyślnie `gemma3:12b`), opisy nie wychodzą z komputera. Do modelu idą tylko opisy nowe i zmienione.
- Wejście może być w wielu językach naraz. Opis na pewno już w języku docelowym nie idzie do modelu; w pozostałych model najpierw podaje język oryginału i opis już w języku docelowym zostaje słowo w słowo (bez tego polski bez „ą, ę” trafiał do polskiej wersji po angielsku).
- Nieprzetłumaczone opisy: `translations_review_<język>.txt`. Uszkodzony plik JSON jest odkładany jako `.bad`, a praca trwa dalej.
- Odrzucane (3 próby, potem opis zostaje w oryginale) jest tłumaczenie bez nazw z kodu, z nazwami zmyślonymi, w złym języku, zamienione w pytanie albo bez pogrubienia `**`.
- Nie są tłumaczone: teksty licencji (ważny jest oryginał) i zakomentowany kod.
- Znane ograniczenie: w próbce 150 krótkich opisów ok. 5 % angielskich tłumaczeń było niedokładnych. README przejrzany w całości i poprawiony; resztę poprawiać w `translations_en.json` (klucz = opis z kodu).
- Podgląd kodu źródłowego na stronach pokazuje oryginalne komentarze, bez tłumaczenia.
- Bez zgody na tłumaczenie powstaje jedna wersja, z opisami w oryginale.
- Dobór modelu: skrypt odczytuje RAM, kartę graficzną i jej pamięć i zaleca największy model, który się zmieści (od 22 GB `gemma3:27b`, od 10 GB `gemma3:12b`, od 4 GB `gemma3:4b`; słabsza karta i co najmniej 8 GB RAM: `gemma3:4b` na procesorze).

## Wyświetlanie (wymagania użytkownika)
- W trakcie widać pasek postępu: tłumaczenie (opis n/N, pozostały czas) i generowanie (czytanie kodu, strony, grafy n/N).
- Na końcu skrypt wypisuje, który plik otworzyć (`html_pl/index.html`, `html_en/index.html`), i otwiera go w przeglądarce.

## Obsługa błędów (dokumentacja ma powstać zawsze, gdy działa Doxygen)
- Brak zgody na Ollamę lub model, nieudana instalacja lub pobieranie: sam Doxygen na podstawie tego, co jest (pierwszy język i te, które mają wcześniejsze tłumaczenia).
- Awaria Ollamy w trakcie albo Ctrl+C: dokumentacja z tego, co już przetłumaczone; reszta przy następnym uruchomieniu. Chwilowe błędy 5xx są ponawiane.
- Brak Graphviz: dokumentacja bez grafów. Brak Doxygen: komunikat błędu, nic nie powstaje.

## Sprawdzone (2027-01-02)
- Cały kod: filtr nie zmienia kodu w żadnym z 253 plików (Windows i Linux); pl + en po 1113 stron, żadnego zepsutego odnośnika. Pierwsze tłumaczenie ok. 35 min, następne uruchomienia ok. 5 min.
- Czysty Linux (Ubuntu 24.04 w WSL): prawdziwa instalacja, dokumentacja w 3 językach, odinstalowanie bez resztek. Windows: prawdziwa instalacja wszystkiego oraz odinstalowanie i ponowna instalacja Ollamy (modele zostają).
- Odinstalowanie modelu, Ollamy, Doxygen i Graphviz na Windows: działa (Graphviz kończy usuwanie w tle, program czeka do 30 s). Po Ollamie zostają resztki, których program nie usuwa: `%APPDATA%\ollama app.exe`, `%TEMP%\WinGet\Ollama.Ollama.*` (2 GB instalatora), wpis w PATH użytkownika, `~/.ollama`.
- **Niesprawdzone:** dwuklik na pulpicie Linuksa, Fedora / Arch / openSUSE.

## Otwarte (propozycje Claude, użytkownik jeszcze nie odpowiedział)
- Użytkownikowi brakuje opisu działania i powiązań. Powiązania są na stronach klas (`html_pl/stm32/annotated.html`, `html_pl/esp32/annotated.html`: diagram współpracy, przy funkcjach grafy wywołań), ale trudno tam trafić ze strony głównej, a ok. 445 z 1279 funkcji nie ma w kodzie żadnego opisu (np. `radioMenu`, `StepperOptoPowerOFF`, `bt_audio_sink`).
- Propozycje: (1) strona „Jak to działa” dla STM32, ESP32 i łącza I2C: zadania, kolejki, główne klasy, przepływ danych, z diagramami; (2) opisy brakujących funkcji pisane przez model, tylko w dokumentacji, z dopiskiem „opis automatyczny”; (3) odnośniki do list klas na górze strony głównej.
- Zauważone w kodzie, niepoprawione (zmiana tylko po zgodzie): zniszczone polskie litery („�”) w komentarzach `Leds_backlight.h`, `StepperOptoPowerOFF.h`, `tasksFunctionsStepperMotor.cpp` (5 linii) i literówka „estruktor klasy” w `i2c_engine_slave.cpp`.
