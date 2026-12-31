# KONTEKST: Mustang Radio – licencje projektu

> Utworzony 2026-12-31. Tu: zasady, projekt własnej licencji i lista rzeczy do zrobienia. Nie powtarzam tego, co jest w `KONTEKST_MONETYZACJA_PODPIS_Ed25519.md`: wykaz bibliotek (pkt 4), co dołączyć do programu (4b), co wolno zamknąć w `.o` (4a), warunki WMA (pkt 5), podpis Ed25519 (pkt 3).
> To nie jest porada prawna. Przed publikacją licencji i przed sprzedażą pokazać prawnikowi.

## 1. Decyzje użytkownika (2026-12-31)
- Projekt jest **darmowy do użytku niekomercyjnego**.
- **Użycie komercyjne sprzętu i firmware wymaga zgody autora.**
- Firmware **ESP32: open source**. Firmware **STM32: freemium** (wersja darmowa i płatne funkcje odblokowywane podpisem Ed25519).
- Własną licencję trzeba dopiero napisać (projekt: pkt 4).

## 2. Stan na dziś
- Plik `LICENSE` w repo jest pusty, więc nowy kod i projekty nie mają żadnej licencji: formalnie nikt poza autorem nie ma do nich praw.
- **Do 2025-11-03 w `LICENSE` był Unlicense (domena publiczna, także użycie komercyjne)**; usunięty w commicie `44aa5496`. Repo jest publiczne, więc wersje z tamtego czasu każdy prawdopodobnie może nadal używać, też komercyjnie. Nowa licencja obejmie tylko to, co powstało później. Zapytać prawnika.

## 3. Podział projektu

| Część | Katalog | Licencja (plan) | Użycie komercyjne |
|---|---|---|---|
| Firmware ESP32 | `02_Firmware/01_ESP32/HMI_and_bluetooth` | GPLv3 | **wolno każdemu na warunkach GPLv3 – zgody nie da się wymagać** (pkt 3a) |
| Firmware STM32, własny kod | `02_Firmware/02_STM32/Radio_main/Core` (bez plików ST) | własna, niekomercyjna | tylko za zgodą autora |
| Płatne funkcje STM32 | osobne pliki, poza repo publicznym | własna, zamknięta, klucz na jedno radio | tylko za zgodą autora |
| Sprzęt: schematy, płytki, obudowy | `01 Hardware - *`, `03 Manufacturing`, `05 Mustang radio final version` | propozycja: CC BY-NC-SA 4.0 | tylko za zgodą autora (pkt 3b) |
| Biblioteki innych autorów | `Middlewares/`, `Drivers/`, `Components/` | każda zostaje na swojej | według ich licencji |
| Materiały producentów | `02_Firmware/04_si468x`, noty katalogowe PDF | producenta | pkt 5 |

### 3a. Sprzeczność do rozstrzygnięcia: ESP32
Biblioteka `arduino-audio-tools` jest na GPLv3, więc cały program ESP32 też musi być na GPLv3. GPLv3 pozwala każdemu używać go i sprzedawać (z kodem źródłowym) i **zabrania dopisywania ograniczeń takich jak „tylko niekomercyjnie”**. Do wyboru:
1. **Zostawić GPLv3 (propozycja).** ESP32 jest naprawdę open source, a komercyjnie chronione są STM32 i sprzęt. Bez nich sam ESP32 nie jest radiem.
2. Zastąpić `I2SStream` własnym wyjściem I2S i dać ESP32 na licencję niekomercyjną. Wtedy jest to „kod dostępny”, a nie open source w ścisłym znaczeniu.

Pliki wspólne `main/common` są własne: w ESP32 na GPLv3, w STM32 na własnej licencji.

### 3b. Sprzęt
Prawo autorskie chroni rysunki i pliki projektu. Samo wykonanie i sprzedaż urządzenia według schematu może nie być nim objęte. Zapytać prawnika, czy potrzebna jest dodatkowa ochrona (umowa, wzór, znak towarowy).

### 3c. STM32: na co uważać
- **WMA (LGPL 2.1):** nasza licencja musi pozwalać odbiorcy zmieniać program na własny użytek i analizować go, żeby te zmiany debugować. Zakaz użycia komercyjnego nie może ograniczać praw do samego dekodera. Najprościej: wersja sprzedawana bez `ffmpeg_wma`.
- **USB Host ST (SLA0044):** nie obejmować naszą licencją.
- Skoro kod jawny wolno zmieniać na własny użytek, każdy może w nim wyłączyć sprawdzanie klucza. Dlatego płatnych funkcji nie umieszczać w repo publicznym.
- Patenty (AAC, HE-AAC, WMA) nie są objęte żadną z tych licencji.

## 4. Projekt własnej licencji (DO POPRAWY I ZATWIERDZENIA, NIE OBOWIĄZUJE)
Dotyczy własnego kodu STM32. Zamiast własnego tekstu można wziąć gotową, sprawdzoną licencję **PolyForm Noncommercial 1.0.0** (propozycja: ją, z osobną informacją o zgodzie komercyjnej). Potrzebna wersja angielska.

> **Licencja Mustang Radio, użytek niekomercyjny**
> Copyright (c) [lata] [autor]
>
> 1. **Zakres.** Licencja obejmuje własny kod STM32 autora w tym repozytorium. Nie obejmuje bibliotek innych autorów, materiałów producentów, firmware ESP32 (GPLv3) ani projektów sprzętu (osobna licencja).
> 2. **Co wolno bezpłatnie.** Używać, kopiować, zmieniać i przekazywać kod dalej wyłącznie w celach niekomercyjnych: na własny użytek, do nauki, badań i hobby.
> 3. **Warunki.** Zachować tę licencję i informację o autorze, oznaczyć zmiany, a zmienioną wersję przekazywać na tych samych zasadach.
> 4. **Użycie komercyjne** wymaga wcześniejszej pisemnej zgody autora. Jest nim w szczególności sprzedaż kodu, programu, urządzeń lub zestawów, które go zawierają, oraz płatny montaż i płatne usługi z jego użyciem.
> 5. **Funkcje płatne** wymagają klucza wydanego przez autora dla konkretnego radia. Licencja nie daje prawa do takich kluczy ani do części zamkniętych.
> 6. **Zmiany na własny użytek.** Wolno zmieniać program na własny użytek i analizować go w celu debugowania tych zmian, w zakresie wymaganym przez licencje użytych bibliotek (np. LGPL 2.1). Praw z tych licencji nic tu nie ogranicza.
> 7. **Bez gwarancji.** Program jest dostarczany „tak jak jest”. Autor nie odpowiada za szkody w zakresie, na jaki pozwala prawo.
> 8. **Zakończenie.** Naruszenie warunków kończy prawa z tej licencji.

## 5. Rzeczy w repo, które trzeba sprawdzić
- **Obrazy firmware Si468x** (`02_Firmware/04_si468x`, producent: Skyworks / Silicon Labs) są w publicznym repo. Nie znam zgody na ich rozpowszechnianie; sprawdzić warunki producenta, do tego czasu nie wkładać do nowego repo publicznego. Dotyczy też wgrywania ich do QSPI w sprzedawanym radiu.
- **Noty katalogowe i inne PDF** (w repo jest 227 plików PDF): prawa mają producenci. W repo publicznym lepiej dać linki.
- **BTstack:** `btstack-master.zip` i `btstack.pdf` leżą w `02_Firmware/01_ESP32`, a README linkuje jego licencję (tylko niekomercyjna). Firmware go nie używa (stos to Bluedroid). Do decyzji: usunąć archiwum i link.
- **External Loader W25Q128** (Hossein Bakhshipoor): MIT, zachować jego plik licencji.
- **`02_Firmware/02_STM32/testowe/old`:** zawiera Helix (RPSL), nie kopiować do repo publicznego.
- **Symbole, obrysy i modele 3D KiCad** pobrane z zewnątrz: pochodzenie i licencje niesprawdzone.
- **Nazwa i znaki:** „Mustang” i ewentualne logo Forda są cudzymi znakami towarowymi; sprawdzić przed sprzedażą.
- **Biblioteki retro** (libxmp, cRSID, Game Music Emu): licencję przeczytać w źródle przed dodaniem; Game Music Emu bez emulatora YM2612 z MAME (z nim całość jest na GPL).

## 6. Do zrobienia
1. Odpowiedzi użytkownika (pkt 7).
2. Prawnik: tekst licencji, Unlicense z przeszłości, sprzęt, sprzedaż, patenty.
3. Pliki: `LICENSE` (krótki podział jak w pkt 3), licencja STM32, `LICENSE` GPLv3 w katalogu ESP32, licencja sprzętu w katalogach sprzętu, krótka nota w nagłówkach własnych plików.
4. `THIRD_PARTY_LICENSES` (lista: monetyzacja pkt 4b) do firmware, instrukcji i menu „o radiu”.
5. Repo publiczne z nową historią i listą dozwolonych plików (monetyzacja pkt 2).
6. Po każdej zmianie licencji poprawić sekcję „Licencje” w `README.md`.

## 7. Pytania do użytkownika
1. ESP32: zostaje GPLv3 (komercyjnie wolno bez zgody), czy usuwamy `arduino-audio-tools`?
2. Licencja STM32: gotowa PolyForm Noncommercial czy własny tekst z pkt 4?
3. Sprzęt: czy CC BY-NC-SA 4.0 pasuje?
4. Jaki podpis autora ma być w licencji (imię i nazwisko, nick, firma) i jaki kontakt w sprawie zgody komercyjnej?
5. Czy złożenie jednego radia znajomemu za zwrot kosztów to jeszcze użytek niekomercyjny?
