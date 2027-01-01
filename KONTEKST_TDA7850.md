# KONTEKST: Mustang Radio – wzmacniacz mocy TDA7850 + BA3121F, filtry zasilania audio / anten, kondensatory toru audio

> Utworzony 2026-12-26 (przegląd schematów KiCad z netlisty). **W schematach nic jeszcze NIE zmieniono.** Zasady pracy: `KONTEKST_I2C.md`, sekcja 0.
> Schemat: `01 Hardware - developement/07 TDA7850/TDA7850.kicad_sch`. Powiązane: `KONTEKST_AUDIO_TDA7419.md` (procesor audio), `KONTEKST_SI468X_POPRAWKI_HW.md` (tuner, zasilanie anten: pkt 5 i 13).
> Noty: [TDA7850](https://www.st.com/resource/en/datasheet/tda7850.pdf), [BA3121F](https://fscdn.rohm.com/en/products/databook/datasheet/ic/audio_video/audio_amplifier/ba3121f-e.pdf), [TDA7419](https://www.st.com/resource/en/datasheet/tda7419.pdf); płytka testowa BA3121F: `07 TDA7850/TDA7850 reverse engeenering/ba3121f_brd_appli-e.pdf`.

## 1. DO ZROBIENIA
1. **Dobrać filtry na zasilaczach układów audio i anten** (użytkownik 2026-12-26) – stan i braki: sekcja 4.
2. **Sprawdzić, czy kondensatory w torach audio mają właściwą pojemność i nie obcinają pasma** (użytkownik 2026-12-26) – wstępne obliczenia: sekcja 5; zostały pozycje „do sprawdzenia” i pomiar 20 Hz – 20 kHz na sprzęcie.
3. **Sprawdzić, czy VM1 i VM2 układów BA3121F-E2 mają iść do `GNDA`, czy do obudowy radia (masy auta)** (użytkownik 2026-12-26) – odpowiedź z noty: sekcja 2.1; zostaje porównanie na sprzęcie.
4. **Płytka TDA7419: pin 27 `VREF` jest na `GNDA`, a wg noty to wyjście** napięcia odniesienia (używane tylko przez zewnętrzny filtr HPF) → odłączyć od masy, zostawić wolny. TDA7418 nie ma tego pinu.
5. Poprawić masę BA3121F (sekcja 2) oraz MUTE / ST-BY (sekcja 3).

## 2. BA3121F-E2 (IC1, IC2) – działa jako bufor, ale NIE tłumi zakłóceń masy
**Poprawne:** numery pinów (1 OUT1, 2 VM1, 3 IN1, 4 GND, 5 IN2, 6 VM2, 7 OUT2, 8 VCC), zasilanie (4–18 V), biegunowość kondensatorów, VM1 22 µF : VM2 10 µF (nota wymaga ok. 2:1), wzmocnienie ok. 0 dB, zworki J2–J9 (oba końce w tej samej pozycji: 1-2 = z pominięciem BA3121F, 2-3 = przez BA3121F).

**BŁĄD – masa kondensatora VM1:** C13 (IC1) i C18 (IC2) idą do `GNDA` wzmacniacza, tej samej co pin 4. W nocie minus kondensatora VM1 idzie do **masy ŹRÓDŁA sygnału**, a tylko VM2 i pin 4 do masy wzmacniacza. Układ odejmuje różnicę tych dwóch mas; gdy obie są tą samą siecią, nie ma czego odjąć.
- Złącze `A_In1` ma tylko 4 sygnały, bez masy źródła.
- **Propozycja:** `A_In1` 5-pinowe (LF, RF, LR, RR, `GND_SRC`); C13(−) i C18(−) → `GND_SRC`; `GND_SRC` prowadzić razem z sygnałami od płytki TDA741x i **nie łączyć z `GNDA` na płytce wzmacniacza**. C14, C17 i piny 4 bez zmian.
- Punkt pobrania `GND_SRC`: jedyny pin GND układu – **TDA7418 pin 11, TDA7419 pin 15** (`Power1` pin 1) (razem z minusem C4 przy CREF), bo do niego odnoszą się wyjścia. Na tej płytce to sieć **`GNDD`**, a nie `GNDA` (tam są tylko AUX i DAC).
- Brak kondensatora odsprzęgającego przy pinach 8 → dodać 100 nF przy każdym układzie (opcjonalnie wspólnie 47–100 Ω + 100 µF z +12VA).
- **BA3121F zostaje na płytce TDA7850** (przed wzmacniaczem, przy jego wejściach): zakłócenie masy powstaje między płytkami, na płytce TDA741x układ nie miałby czego usuwać.

### 2.1 VM1 / VM2: `GNDA` czy obudowa radia (masa auta)?
**Żaden z nich nie powinien iść bezpośrednio do obudowy.** Oba idą przez kondensatory, każdy do innej masy:

| Pin | Kondensator | Dokąd (−) | Dlaczego |
|---|---|---|---|
| VM1 (2) | C13, C18: 22 µF | **masa źródła sygnału** = GND układu TDA741x (`GND_SRC`) | wejście odniesienia: tu układ „widzi” zakłócenie masy, które ma odjąć |
| VM2 (6) | C14, C17: 10 µF | **`GNDA` wzmacniacza**, przy pinie 4 | odniesienie wyjścia; tak jest teraz – dobrze |

- Skąd „Car Body” na rysunku ROHM: źródło i wzmacniacz to tam osobne urządzenia, każde przykręcone do karoserii w innym miejscu. Kondensator VM1 jest podłączony do masy **urządzenia źródłowego**, a nie do dowolnego punktu blachy. U nas źródłem jest płytka TDA741x w tym samym radiu.
- VM1 wprost do obudowy: różnica napięć obudowa – masa TDA741x (prąd wzmacniacza, alternator, zapłon) zostałaby **dodana do sygnału**.
- **`GNDA` i `GNDD` są połączone (uwaga użytkownika 2026-12-26) – VM1 i tak podłączyć przy TDA741x.** Na samej `08 All_togother` to osobne sieci i pola miedzi; łączy je zworka NT1 na płytce TDA7850 (B2), prawdopodobnie także moduł GY-PCM5102 (AGND–DGND, sprawdzić omomierzem przy wyjętych płytkach). Omomierz pokaże zwarcie, ale przy prądzie wzmacniacza między masą TDA741x a `GNDA` wzmacniacza powstaje napięcie (przykład: 10 A × 5 mΩ = 50 mV) – to ono ma być odjęte.
  - `GND_SRC` = osobna ścieżka od **B6.PS1** (`GNDD` przy TDA741x) do nowego pinu B2, bez łączenia z polami `GNDD` / `GNDA` po drodze. Podłączenie VM1 do `GNDD` dopiero przy B2 nic nie da (to miejsce jest już obok NT1).
  - Do sprawdzenia: gdy moduł DAC też łączy masy, część prądu wzmacniacza wraca przez `GNDA` i płytkę TDA741x (pętla masy) → zostawić jedno połączenie `GNDA`–`GNDD`.
- Obudowę łączyć z masą w jednym punkcie. Teraz łączą ją otwory montażowe H1–H4 płytki zasilacza (`GNDD`); płytka TDA7850 ma otwory bez połączenia z masą – tak zostawić. Sprawdzić radiator / TAB (pin 1 = `GNDA`): przykręcony do obudowy bez izolacji tworzy drugi punkt masy.
- **Do sprawdzenia na sprzęcie:** dać dwa pola 0 Ω dla minusa C13 / C18 (`GND_SRC` albo `GNDA`) i porównać szum na głośnikach przy pracującym silniku, także z pominięciem BA3121F (zworki 1-2). Bez różnicy → BA3121F w jednej obudowie jest zbędny.

## 3. TDA7850 (U1)
**Poprawne:** wszystkie 25 pinów, SVR 47 µF, AC-GND 470 nF, HSD wolny (R1 10 kΩ tylko dla detektora offsetu), numery pinów BC817. PCB zgodne ze schematem (różni się tylko oznaczenie R1 „nie montować”); zwarcia zgłaszane przez DRC to celowe NT1 / NT2.

1. **R2 i R3 zamienione względem noty.** Nota: ST-BY 10 kΩ + 1 µF, MUTE 47 kΩ + 1 µF. U nas MUTE = R2 10 kΩ, ST-BY = R3 47 kΩ. Wyciszenie puszcza (~11 ms) przed wyjściem ze standby (~48 ms) → możliwy stuk przy włączeniu. → **R2 = 47 kΩ, R3 = 10 kΩ** (ST-BY ok. 1,1 V/ms, limit noty 2,5 V/ms).
2. **Stan domyślny = wzmacniacz WŁĄCZONY i niewyciszony** (przy założonych J1, J12). Logika odwrócona: stan wysoki z STM32 = MUTE / standby. Gdy PC14 / PC15 są wejściami (reset, start, brak programu), Q1 / Q2 nie przewodzą. R14 / R15 (100 kΩ do +3V3 w `08 All_togother`) są n.a., a 100 kΩ to i tak za mało: baza ~26 µA, potrzeba ~12 mA w kolektorze.
   - → R14, R15 = 10 kΩ, montować; zmierzyć napięcie na pinach 4 i 22 (musi być < 1,5 V).
   - PC14 / PC15 mają małą wydajność (do 3 mA), a przy R5 / R7 = 1 kΩ płynie ~2,6 mA → R5, R7 = 4,7 kΩ (~0,55 mA), R4, R6 = 4,7 kΩ (~2,6 mA w kolektorze). Przy 4,7 kΩ przeliczyć punkt 1.
   - J1 / J12 rozłączone = piny MUTE / ST-BY bez podciągnięcia, stan nieokreślony (pin MUTE sam podaje 7–18 µA) – nie zostawiać rozłączonych.
3. **Firmware:** PC14 (`TDA7850_ST_BY`) i PC15 (`TDA7850_MUTE`) nie są skonfigurowane w `.ioc` ani używane w kodzie. Docelowo: start = oba wysokie; włączanie: ST-BY zwolnić, odczekać na ustalenie wejść, potem MUTE; power off w odwrotnej kolejności.
4. Nota zaleca ok. 470 kΩ między zasilaniem a MUTE / ST-BY przy połączeniu na stałe z Vs. U nas jest 11 / 48 kΩ; z prądów pinów (±1 µA, do 18 µA) działanie poprawne – do rozważenia dzielnik do ~5 V.

## 4. Filtry zasilania – stan i co dobrać

| Zasilanie | Co jest teraz | Do zrobienia |
|---|---|---|
| TDA7850 +12VA | L1 50 µH 0,2 Ω + C2 10000 µF + C3 470 µF + C4 470 nF + C21 100 nF; fc ~220 Hz, bez rezonansu (Q ~0,35) | L1 0,2 Ω przy 10 A = **2 V spadku i 20 W ciepła** → dławik ≤ 20 mΩ o prądzie nasycenia ≥ 15 A (po zmianie sprawdzić rezonans z C2). Sprawdzić prąd złącza J11 (po 2 piny na biegun) i bezpiecznik. 100 nF przy pinach 6 i 20 |
| BA3121F | wprost z +12VA wzmacniacza | sekcja 2: 100 nF, opcjonalnie RC |
| TDA741x VDD, wariant A | +9 V → BC817 z R5 150 Ω + C10 100 µF (fc ~11 Hz) → ~8,3 V | minimum układu to 8,0 V – mały zapas; zmierzyć. Zalecany wariant B (2027-01-01) |
| TDA741x VDD, wariant B | +12 V → AP2204K-ADJ → ~9 V | **zalecany.** Ferryt 600 Ω, na wejściu U5 10 µF / 50 V + 100 nF; JP1 zlutować 2-3; AP2204K zamienić na AP2205K lub MIC5235 (sprawdzić nóżki i ADJ). Ciepło przy 14,4 V i 40 mA: 0,22 W, dać pole miedzi. Sprawdzić przepięcia z instalacji auta |
| DAC GY-PCM5102 (+5 V) | wprost z przetwornicy HW-613, bez filtra na płytce | ferryt + 10 µF + 100 nF |
| +5VA (Si468x, TDA7050, antena DAB) | LDO U2 w `08 All_togother`, C20 / C21 po 10 µF, z +12VA | +12VA wraca z płytki TDA7850 **zza L1** – spadki od prądu wzmacniacza trafiają na zasilanie anten → osobny filtr wprost z +12 V |
| Antena AM/FM (J3) | +12VA → R4 160 Ω → U4 → J3, **bez żadnego kondensatora** | dławik / ferryt + 1–10 µF + 100 nF + 100 pF przy J3; R4 wg poboru anteny (SI468X pkt 13) |
| Antena DAB (FAKRA/SMB) | JP1 → R3 160 Ω → C1 100 nF, C2 1 µF, C28 2,2 nF, C29 8,2 pF → U5 | dławik RF wg SI468X pkt 5; dodać filtr na małe częstotliwości |

Do ustalenia przed doborem: częstotliwość pracy HW-613, pobór anten, zakłócenia alternatora (zmierzyć oscyloskopem). Potem symulacja LTspice.

## 5. Kondensatory toru audio (fc = 1 / (2πRC); cel: fc ≤ 3–5 Hz, wtedy spadek przy 20 Hz jest < 0,3 dB)

| Miejsce | C | R wejścia | fc | Ocena |
|---|---|---|---|---|
| BA3121F wejścia C6, C7, C15, C16 | 10 µF | 44–66 kΩ | 0,3 Hz | OK |
| TDA7850 wejścia C9–C12 | 10 µF | 80–120 kΩ | 0,16 Hz | pasmo OK, ale stała czasowa ~1 s: wolne ładowanie, ryzyko stuku → 1 µF (1,6 Hz) wystarczy. Nota: 0,1 µF = 16 Hz, dla nas za mało |
| TDA741x wejścia C1, C12 (AUX), C2, C3 (DAC) | 1 µF | 70–130 kΩ | 1,2–2,3 Hz | OK |
| **TDA7419 C14, C15 (J1, J6: ACOUT → ACIN)** | **22 nF** | 50 kΩ | **145 Hz** | **OBCINA BASY**, gdy włączone sprzężenie AC (I2C) → 1 µF (3,2 Hz) albo tryb DC bez tych kondensatorów. Może być celowe tylko jako element filtru HPF |
| TDA741x wyjścia C6, C8, C11, C13 | 10 µF n.a. | – | – | sprawdzić, czy na płytce są zworki; bez nich brak sygnału. Kondensatory są już na wejściu wzmacniacza |
| Si468x wyjścia C8, C9 | 1 µF | moduł TDA7050 | ? | do sprawdzenia rezystancja wejścia modułu (dla 10 kΩ: 16 Hz – za mało) |
| Moduły GY-PCM5102 i TDA7050 | na module | – | ? | do sprawdzenia na module |

Górna granica: na schematach nie ma kondensatorów do masy, które obcinałyby pasmo do 20 kHz (przy Si468x tylko 8,2 pF); TDA7850 przenosi min. 100 kHz.
