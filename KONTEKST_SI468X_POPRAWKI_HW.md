# KONTEKST: Mustang Radio – moduł radia Si4689 (DAB/FM/AM) – poprawki SPRZĘTU (schematy KiCad)

> **Dla Claude:** przeczytaj cały plik, zanim cokolwiek zrobisz. To kontekst przeglądu schematów modułu Si4689 – co jest źle, co proponujemy i co zostało do decyzji.
> Kontekst firmware (ESP32 ↔ STM32, BT, I2C) jest osobno: `KONTEKST_MUSTANG_RADIO.md` – tam obowiązują te same zasady pracy (sekcja 0).
> Stan na: **2026-12-01**. Nic w schematach KiCad jeszcze NIE zostało zmienione. 2026-12-01: dobrano w LTspice elementy dipleksera (pkt 18) – patrz pkt 18 i katalog `LtSpice/`.

---

## 0. Zasady pracy (skrót – pełne w `KONTEKST_MUSTANG_RADIO.md`, sekcja 0)

1. **Nie zmieniaj schematów/PCB z własnej inicjatywy.** Kolejność: plan → akceptacja → zmiana krok po kroku, każdy krok osobno akceptowany.
2. Akceptacja musi być jednoznaczna („akceptuję”, „tak, wprowadź punkt X”). Krótkie „ok / dalej” = dopytaj.
3. Problemy zauważone przy okazji – **zgłaszaj, nie poprawiaj**.
4. Części: przed propozycją sprawdź kartę katalogową (wartości z pamięci oznaczaj jako „do sprawdzenia”) i dostępność w TME.
5. Commit / push – tylko na prośbę użytkownika; przed commitem zaktualizuj ten plik.

---

## 1. Pliki i narzędzia

| | |
|---|---|
| Schemat główny | `01 Hardware - developement/05 si468x/si468x.kicad_sch` (+ `.kicad_pcb`) |
| Breakout przekaźnikowy | `01 Hardware - developement/05 si468x/05b Relay RF switch/Relay_RF_switch.kicad_sch` (AZ850P2) |
| Breakout GaAs | `01 Hardware - developement/05 si468x/05c RF switch/RF_switch.kicad_sch` (2× HMC544A) |
| Breakout flash | `01 Hardware - developement/05 si468x/05a sst25vf016b breakout/` (nie przeglądany) |
| Rysunki koncepcji | `01 Hardware - developement/05 si468x/docs/` – `pkt05_…`, `pkt16_…`, `pkt17_…`, `pkt18_…` (PNG + PDF), zbiorczo `Si4689_tor_antenowy_koncepcje.pdf` |
| Generator rysunków | `docs/rf_figs.py` – `pip install --user schemdraw matplotlib pypdf` (zainstalowane 2026-12-01), potem `python rf_figs.py <katalog_wyjściowy>` (uruchamiać BEZ `python -I`, bo pakiety są w user site). Zbiorczy PDF wychodzi jako `…_koncepcje_v2.pdf` (nazwa w skrypcie) – w repo skopiowany jako `Si4689_tor_antenowy_koncepcje.pdf` |
| Symulacje LTspice | `05 si468x/LtSpice/`: `1_si4689_diplekser_50R.asc` (strojenie filtrów, węzeł wspólny 50 Ω, wartości startowe Butterworth), `2_si4689_diplekser_frontend.asc` (to samo + front-end Si4689, wyniki porównawcze), `3_si4689_dobrane_elementy_do_schematu.asc` (DOBRANE elementy, narysowane do przeniesienia na schemat; ramki „SYM” = tylko symulacja). W plikach opis użycia i czytania wyników. LTspice 26: `C:\Program Files\ADI\LTspice\LTspice.exe -b plik.asc` (log UTF-16, czytać `tr -d '\000'`). W `.meas` używać `mag()`, nie `db()` (db daje podwójne dB) |
| `.gitignore` | `*.raw` globalnie + `**/LtSpice/**/*.{net,log,db,fft}` – śledzone tylko `.asc` (i ew. `.plt`) |
| Dokumentacja Si468x | `01 Hardware - developement/000 Datasheets/si468x/` – `Si4689-A10Rev1.1.pdf` (pełny DS, Rev 1.1; istnieje Rev 1.2, niepubliczna), `Si4689-A10-short.pdf` (Skyworks 2023), `…AN851.pdf` (Rev 0.2, Skyworks 2021 – treść = wersja 2014), `…an649.pdf` (programming guide) |
| KiCad CLI | `C:\Program Files\KiCad\10.0\bin\kicad-cli.exe` – `sch export netlist --format kicadxml -o <out.xml> <plik.kicad_sch>`, `sch export pdf …`. Plik `si468x.xml` w repo to STARY netlist z 2023 – nie używać, eksportować świeży |
| PDF → tekst | `pdftotext -layout` (Git Bash, `/mingw64/bin`) |

---

## 2. Fakty o układzie (ustalone z netlisty 2026-11-30)

- Si4689 ma **2 wejścia RF**: `VHFI` (pin 10, FM + DAB wspólnie) i `LOOPP/LOOPN` (piny 7/6, AM). **Jeden tuner = jedno pasmo naraz.**
- Anteny: **XW1 FAKRA** (AM + FM na jednym kablu), **X3 SMB** (DAB, z zasilaniem phantom 5/12 V przez U5 + R3 + JP1).
  Antena AM/FM zasilana osobnym przewodem J3 (przez U4 + R4 z +12VA) – w FAKRA nie ma DC.
- Tor VHFI (zgodny z AN851): `C27 33 pF → [D4] → L2 18 nH (blokada ESD) → VHFI`; `L1 120 nH` do masy, `L3 22 nH` przez VHFSW, `C26 2,7 pF` (filtr spurów VCO).
- Tor AM: `T1 Coilcraft SWB2010-PCL 1:1` + `R10 49,9 Ω` = obwód „conducted test” z datasheetu; `D2/D3` na LOOPP/LOOPN.
- **C27 i strona pierwotna T1 łączą się ze złączami WYŁĄCZNIE przez U1 (RF switch breakout, piny 7 i 8)** – bez breakoutu (albo zmiany płyty) anteny nie są podłączone do układu.
- Sterowanie breakoutu z J4: `si468x_switchFM` (J4.5), `si468x_switchDAB/AM` (J4.6). Zasilanie anten: `si468x_DAB_ANT_PS` (J4.8 → U5), `si468x_FM/AM_ANT_PS` (J4.7 → U4).
- Logika obu breakoutów jest poprawna: stan A = DAB → VHFI + FAKRA → AM; stan B = FAKRA → VHFI, AM odłączone.

---

## 3. DO POPRAWY – lista (źródło: przegląd 2026-11-30)

### A. Płyta główna si468x

1. **Za duża pojemność D2, D3, D4** – ESD5Z5.0 = 80 pF max, AN851 wymaga ≤ 1 pF.
   D4 przy 100–240 MHz zwiera FM/DAB (≈ 8–20 Ω); D2+D3 ≈ 40 pF na AM przy budżecie ≈ 29 pF (300 µH, 1710 kHz).
   → D2, D3, D4 = **Nexperia PESD5V0X1BT** (SOT-23, dwukierunkowa, Cd 0,9 pF typ., VRWM 5 V, AEC-Q101, producent wymienia ochronę anten).
   CM1213-01ST z AN851 jest **obsolete**. Do sprawdzenia: pinout SOT-23 i Cd max w aktualnej karcie.
2. **D2–D4 jednokierunkowe** (ESD5Z) – na RF dwukierunkowe → PESD5V0X1BT.
3. **Niespójne pola diod:** Value ESD5Z5.0, TME ESD5Z3.3, symbol ESD9B3.3 (SOD-923), footprint SOD-523 → ujednolicić (footprint `Package_TO_SOT_SMD:SOT-23`).
4. **Brak TVS przy złączach** (ESD trafia najpierw w przełącznik – HMC544A to GaAs):
   XW1 → PESD5V0X1BT; X3 (phantom do 12 V) → **Littelfuse PGB1010603MR** (0603, 0,06 pF, max 24 VDC; 150 V to napięcie clampingu, nie pracy).
5. **Brak dławika RF w phantom DAB** – U5 łączy DAB_SMB wprost z C1/C2/C28/C29 → przy włączonym zasilaniu DAB zwarty do masy.
   → `DAB_SMB ─ L 390 nH ─ węzeł A (100 pF C0G + 100 nF X7R → GNDA) ─ U5 ─ R3 ─ JP1`;
   L = **Murata LQW18ANR39G80D** (SRF min ~1,1 GHz, ~190 mA). NIE `…G00` (80 mA, 6,2 Ω). C1/C2/C28/C29 do węzła A. Rysunek: `docs/pkt05_phantom_DAB.png`.
6. **Wejście AM = układ laboratoryjny.** Wybór wg anteny:
   a) ramowa 10–20 µH → transformator 1:6 zwojowo, bez R10: SL755TF01 (typowa aplikacja), Jiaxin SL9x5x4MWTF1, UMEC TG-UTB01527S / TG-UTB01526 (AN851 tab. 6) – raczej niedostępne w TME;
   b) ferrytowa 180–450 µH → wprost na LOOPP/N;
   c) samochodowa aktywna przez FAKRA (~50 Ω) → obecny układ może zostać, zweryfikować czułość.
   Mini-Circuits T1-6/ADT1-6 to 1:6 **impedancyjnie** – nie pasują.

### B. 05c RF switch (HMC544A)

7. **C37, C39 = 33 pF w torze AM** (~4,8 kΩ @ 1 MHz – AM nie przechodzi) → 1 µF X7R `CL10B105KA8NNNC` (jest w BOM) lub 100 nF `GRM188R71H104KA93D`.
8. **C33, C36 = 33 pF w FM/DAB** (szeregowo z C27 → ~16 pF, rozstraja) → 2,2 nF `KEMET C0603C222K3RACAUTO` (w BOM, min. 25 V) lub 1 nF C0G `GRM1885C1H102JA01D`. C27 zostaje.
9. **U1:** symbol 74AHCT1G04 (4,5–5,5 V), wartość SN74AHC1G04 → symbol `74xGxx:74AHC1G04`, BOM `SN74AHC1G04DBVR` lub `SN74LVC1G04DBVR`.

### C. 05b Relay RF switch (AZ850P2)

10. **Sieć `+3.3V` (cewki K2 piny 1/10, katody D1/D7) ≠ `+3V3` (J9.3)** – cewki bez zasilania → jeden symbol +3V3.
11. **R29, R30 = 330 Ω** – cewka AZ850P2-3 (dual coil) ma 45 Ω, dostaje ~0,4 V przy min. 2,25 V → 0 Ω (~73 mA impulsowo, max ciągłe 6 V).
12. **Q5, Q6 baza 10k/10k** (Ib ~0,2 mA przy ~73 mA) → R25, R26 = 1 kΩ; R27/R28 10 kΩ zostają; opcjonalnie BC817-40.

### D. Do sprawdzenia

13. **R3/R4 = 160 Ω** w szeregu z zasilaniem anten (30 mA → ~5 V spadku) – sprawdzić pobór anteny; propozycja 10 Ω + PTC ~100 mA (np. Bourns MF-MSMF010, 1812).
14. **Pinout cewek AZ850P2** – nie udało się odczytać rysunku z karty Zettler; potwierdzić pary 1–5 i 10–6 (symbol KiCad `Relay:AZ850P2-x`).
15. **Przekaźnik bistabilny** – firmware: tylko impulsy (~10–20 ms, set 2 ms typ.), nigdy obie cewki naraz.

### E. Warianty doprowadzenia anten (DO DECYZJI)

16. **AM/FM z FAKRA bez przełącznika** – rozgałęzienie z filtrem w gałęzi AM:
    `XW1 ─┬─ C27 → VHFI` oraz `└─ L_AM 390 nH ─┬─ 1 µF ─ T1/R10`, `C_AM 100 pF → GNDA` za L_AM.
    Bez L_AM: R10 obciąża FM (~6 dB straty). Z L_AM: FM ~0,2–0,5 dB, AM bez strat; rezonans L_AM–C_AM ≈ 25 MHz. C27 nie przeszkadza AM. Rysunek `docs/pkt16_…`.
17. **FM/DAB przez jeden HMC544A (bez UE1) + phantom DAB** – `X3 ─ C33 2,2 nF ─ RF2`, `XW1 ─ C36 2,2 nF ─ RF1`, `RFC ─ C27`.
    DC phantom tylko między X3 a C33. Bez blokady DC: L_AM → T1/R10 → GND (12 V / 50 Ω ≈ 240 mA, spalony R10). W 05b blokadą DC jest C27. Rysunek `docs/pkt17_…`.
18. **Bez RF switcha – pasywny diplekser** (NIE łączyć XW1 i X3 gołymi ścieżkami – phantom poszedłby na AM i antenę AM/FM, anteny obciążają się nawzajem 3–6 dB):
    LPF FM `56 nH – 47 pF→GNDA – 56 nH` (fc ~130 MHz), HPF DAB `22 pF – 27 nH→GNDA – 22 pF` (fc ~150 MHz), Butterworth 3. rzędu 50 Ω – **wartości startowe, do symulacji** (QUCS/LTspice) razem z C27/L1/L2/L3.
    Phantom tylko między X3 a pierwszym 22 pF; **27 nH do masy ZA pierwszym 22 pF** (inaczej zwiera phantom). Izolacja FM↔DAB ~11 dB.
    **2026-12-01 – DOBRANE w LTspice (wariant eliptyczny 3. rzędu, +2 elementy względem Butterwortha):**
    - Oznaczenia: istniejące jak w `si468x.kicad_sch`; NOWE = kolejne wolne numery (zajęte były C1–C29, D1–D4, L1–L4): C30–C35, L5–L10, D5, D6.
    - LPF FM: `xw1 ─ L5 56 nH ─┬─ L6 100 nH ─ com`, gałąź do masy `C30 24 pF + L10 27 nH` szeregowo (zero ~198 MHz).
    - HPF DAB: `X3 ─ C33 20 pF (blokuje DC) ─┬─ C34 15 pF ─ com`, gałąź do masy `L9 56 nH + C35 47 pF` szeregowo (zero ~98 MHz).
    - Gałąź AM z węzła xw1 PRZED LPF: `L7 390 nH ─┬─ C32 1 µF ─ R10/T1 → LOOPP/N`, `C31 1 nF → GNDA` (rezonans L7–C31 ~8 MHz).
    - Phantom: `X3 ─ L8 390 nH ─ węzeł A (C1 C2 C28 C29) ─ U5 ─ R3 ─ JP1`. TVS: D5 PESD5V0X1BT (XW1), D6 PGB1010603MR (X3).
    - Cewki Murata LQW18AN 0603 ±2 % (L7/L8 = LQW18ANR39G80D), kondensatory C0G 0603 50 V; końcówki PN i dostępność w TME DO SPRAWDZENIA.
    - Wyniki (LTspice, 50 Ω): strata FM 0,45–0,51 dB, DAB 0,46–0,62 dB, przeciek FM↔DAB −25…−29 dB, S11 FAKRA −19 dB / X3 −20 dB
      (start Butterworth: FM 1,2–1,6 dB, izolacja 13–21 dB, S11 −6…−8 dB). Tolerancje L ±2 %, C ±5 % (300 losowań): przecieki ≤ −22,8 dB, S11 ≤ −13 dB.
      Z front-endem: DAB na VHFI bez zmian, FM +1,7 dB, przecieki −37…−43 dB, AM −0,12 dB.
    - Zastrzeżenia: modele cewek przybliżone (Q~35 @150 MHz), T1 idealny, Rin/Cin VHFI zastępcze → przed zamówieniem biblioteka Murata + ponowna symulacja; filtr eliptyczny czuły na pojemności ścieżek (zwarty layout).
    - Pliki: `LtSpice/3_si4689_dobrane_elementy_do_schematu.asc`, rysunek `docs/pkt18_diplekser.png/.pdf` (zaktualizowany, z adnotacją „dobrane wg symulacji LTspice”).

**Rekomendacja (nie zaakceptowana):** pkt 16 + pkt 17 – proste, przewidywalne, bez strojenia. Diplekser (pkt 18) tylko jeśli koniecznie bez sterowania z MCU – po doborze w LTspice (2026-12-01) wyniki dipleksera są dobre, decyzja dalej po stronie użytkownika.

---

## 4. Otwarte decyzje (dla użytkownika)

1. Wariant anten: 16+17 (1× HMC544A) / 05b przekaźnik / 18 diplekser.
2. Typ anteny AM (ramowa / ferrytowa / samochodowa aktywna) → dobór T1 (pkt 6).
3. Pobór prądu anten aktywnych → R3/R4 (pkt 13).
4. Dostępność części w TME (PESD5V0X1BT, PGB1010603MR, LQW18ANR39G80D).
5. Czy zdobyć pełny datasheet Si4689 Rev 1.2 (Skyworks / dystrybutor).

---

## ZROBIONE (2026-11-30)

- Przegląd schematów `si468x`, `05b`, `05c` (świeże netlisty z kicad-cli 10) vs datasheet Si4689 Rev 1.1 i AN851 – wynik w sekcji 3.
- Katalog `000 Datasheets/si468x`: AN851 i `Si4689-A10-short.pdf` podmienione na wydania Skyworks (treść bez zmian); duplikaty usunięte. Pliki `dab+ ALTERNATIVES/Q88 Datasheet_20170620.pdf` i `rf q88.pdf` to RÓŻNE dokumenty – zostały oba.
- Rysunki koncepcji (pkt 5, 16, 17, 18) w `05 si468x/docs/` + skrypt `rf_figs.py`.
- Notatka „DO POPRAWY” (pkt 1–18) przekazana użytkownikowi do wklejenia na schemat – sprawdzić, czy jest już w `si468x.kicad_sch`.

## ZROBIONE (2026-12-01)

- Pasma do symulacji: AM 520–1710 kHz, FM 87,5–108 MHz, DAB III 174–240 MHz; przemiatanie `.ac dec 1000 100k 1G`.
- Katalog `LtSpice/` z plikami 1_/2_/3_ (opis w sekcji 1), `.gitignore` dla buforów LTspice.
- Dobór elementów dipleksera (pkt 18) – optymalizacja po szeregach E24/E12 + Monte Carlo tolerancji, weryfikacja w LTspice; wynik w pkt 18.
- Rysunek pkt 18 przerysowany (eliptyczny, gałąź AM → T1 → LOOPP/N, phantom z C1/C2/C28/C29, numery elementów, adnotacja o LTspice); `rf_figs.py`: `phantom_feed` dostał parametry opisów i `gap`.
- DO ZROBIENIA: przeniesienie wariantu na `si468x.kicad_sch` (po decyzji wariantu anten), sprawdzenie PN w TME, model Murata cewek.
