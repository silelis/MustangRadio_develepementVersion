# KONTEKST: Mustang Radio – odtwarzacz plików audio (MP3 / AAC / MP4 / WAV / WMA / FLAC …) – „jukebox”

> Utworzony 2026-12-13, uporządkowany 2026-12-27 (rzeczy wdrożone – w kodzie i historii git). Stan: **karta SD (wykrywanie, montowanie, skan) i I2S STM32 z przełączaniem high-Z działają na sprzęcie; USB nietestowane; odczyt pliku i dekodery – do zrobienia**. Zacząć od 9.0, plan dekoderów w 9.5, testy końcowe w 9.9.
> Zasady pracy jak w `KONTEKST_I2C.md`, sekcja 0 (małe kroki, diff → akceptacja → zmiana, test na sprzęcie).

## 1. Cel
Programowe dekodowanie plików audio z nośnika (źródła w menu STM32: **USB**, **SD**) i odtwarzanie przez wspólną szynę I2S → DAC → TDA741x. Formaty: **MP3, AAC (ADTS), MP4/M4A (AAC, ew. ALAC), WAV (PCM, ew. ADPCM), WMA, FLAC**, opcjonalnie OGG Vorbis / Opus. Funkcje odtwarzacza („jukebox”): przeglądanie katalogów, lista odtwarzania, następny / poprzedni, losowo / powtarzanie, wznowienie od miejsca zatrzymania (NVS), tagi (ID3, MP4) na wyświetlaczu.

„jukebox” = funkcje odtwarzacza jak wyżej; Rockbox (sekcja 8, GPL) tylko jako wzór działania – jego kodu nie używamy (9.5).

## 2. Stan sprzętu / firmware
- STM32H7A3 (Cortex-M7 280 MHz, FPU podwójnej precyzji, ~1,4 MB RAM). FatFs, SDMMC1, USB Host MSC i I2S1 skonfigurowane.
- **Wspólna szyna I2S → DAC** (STM32, ESP32, Si4689): naraz nadaje jedno źródło, reszta w high-Z. Obsługa w kodzie: STM32 `audioFilesPlayer::i2sOn()` / `i2sOff()`, ESP32 `bt_audio_sink` (`bt_audio.h` – „HIGH-Z”).
- **Tor I2S (ze schematów, 2026-12-23):** STM32 **PA5 = CLK (BCK), PA4 = WS (LRCK), PA7 = SDO** (piny I2S1 / SPI1) → płytka TDA741x, złącze **I2S3** → rezystory szeregowe R18 (BCK), R16 (WCK), R17 (DIN) → DAC **GY-PCM5102** (bez osobnej linii MCLK). Na tym samym DAC: ESP32 przez złącze I2S2, Si468x przez I2S1 – dlatego naraz nadaje tylko jedno źródło, reszta w high-Z.

## 3. Gdzie dekodować
- **Rekomendacja: STM32H7** – nośniki są w menu STM32, ma dużo RAM i szybki rdzeń; ESP32 jest zajęty BT (A2DP) i ma mało RAM.
- Alternatywa: ESP32 (arduino-audio-tools ma gotowe dekodery: Helix MP3/AAC, FLAC, WAV…) – tylko jeśli nośnik siedzi przy ESP32; konflikt z BT (nie oba naraz).

## 4. Biblioteki – kandydaci (do weryfikacji licencji i wydajności przed wyborem)
| Format | Kandydaci | Licencja | Uwagi |
|---|---|---|---|
| MP3 | **minimp3** (float, jeden nagłówek) / **Helix MP3** (stałoprzecinkowy) / libmad / ST X-CUBE-AUDIO | CC0 / RPSL-RCSL / GPL / licencja ST | patenty MP3 wygasły |
| AAC (ADTS) | **Helix AAC** (LC, HE-AAC) / FAAD2 / fdk-aac | RPSL / GPL / licencja Fraunhofer (ograniczenia) | HE-AAC (SBR) potrzebuje więcej RAM |
| MP4 / M4A (kontener) | **minimp4** (demuxer) + dekoder AAC / ALAC (Apple, Apache 2.0) | CC0 / Apache | kontener ≠ kodek: najpierw demuxer |
| WAV | **`dr_wav`** (mackron/dr_libs, jeden plik `.h`) – 9.5 | public domain / MIT-0 | PCM, float, A-law, µ-law, ADPCM |
| FLAC | **dr_flac** / libFLAC | public domain / BSD | bezstratny, większy strumień z nośnika |
| WMA | Rockbox `libwma` (WMA Standard) + `libwmapro` (WMA Pro, wg wiki Rockbox) – stałoprzecinkowe, z FFmpeg / FFmpeg `wmadec` | GPL / LGPL | WMA Lossless – brak potwierdzenia w Rockbox; pliki z DRM – nie da się żadnym otwartym dekoderem; najwięcej pracy przy przeniesieniu (nie: „nie da się”) |
| OGG Vorbis / Opus (opcja) | stb_vorbis / Tremor; libopus | public domain / BSD; BSD | |

**Licencje – zdecydowane 2026-12-26:** bez GPL (Rockbox, libmad, FAAD2) i RPSL (Helix); wybrane biblioteki – 9.5 „Plan dekoderów”. Tabela wyżej to przegląd kandydatów.

## 5. Architektura (szkic)
Nośnik (SDMMC / USB MSC Host) → FatFS (długie nazwy, UTF-8) → rozpoznanie formatu (rozszerzenie + nagłówek) → demuxer (MP4 / OGG / RIFF / ID3-skip) → dekoder → PCM (bufor kołowy w RAM) → ewentualna zmiana częstotliwości / głośności programowej → SAI/I2S z DMA (podwójny bufor, przerwanie połowy / końca) → DAC.
- Osobny task dekodera (priorytet nad UI), task odczytu nośnika z buforem (nośnik bywa wolny / z przerwami), interfejs do menu (play / pauza / następny / poprzedni / przewijanie, czas, tagi).
- Wspólny interfejs dekodera (np. klasa bazowa: `open`, `decode(frame)`, `seek`, `info`) – kolejne formaty jako klasy pochodne.
- **WYMAGANIE BEZWZGLĘDNE – high-Z na końcu każdej ścieżki wyjścia:** stop, zmiana źródła, błąd nośnika, wyjęcie karty / pendrive'a, power off. Mechanizm jest w kodzie (`i2sOff()`); podpiąć go do błędu odczytu i wyjęcia nośnika (9.9).

## 6. Po dekoderach
Funkcje „jukebox”: przeglądanie, listy, losowo / powtarzanie, wznowienie (NVS – `KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md`), tagi na wyświetlaczu; USB jako drugi nośnik. Kolejność dekoderów: 9.5.

## 8. TUTORIAL – dekodery Rockbox na STM32 (plik → bufor → dekoder → PCM → I2S)

> Opis na podstawie budowy Rockboxa; **nazwy funkcji i plików Rockbox do weryfikacji w aktualnych źródłach** (git.rockbox.org / github.com/Rockbox/rockbox) przed implementacją. Licencja: **GPL v2+** – cały firmware radia staje się GPL.

### 8.1 Najważniejsze: dekodery Rockbox to NIE są zwykłe biblioteki
- W Rockbox każdy format to **„kodek”** (`lib/rbcodec/codecs/*.c`, np. `mpa.c` – MP3, `aac.c`, `wma.c`, `wmapro.c`, `flac.c`, `wav.c`, `alac.c`, `vorbis.c`, `opus.c`) zbudowany na **bibliotece dekodera** (`lib/rbcodec/codecs/lib*`, np. `libmad`, `libfaad`, `libwma`, `libwmapro`, `libffmpegFLAC`, `libalac`, `libtremor`).
- Kodek **nie czyta pliku sam** – rozmawia z odtwarzaczem przez strukturę wskaźników na funkcje **`struct codec_api *ci`** (plik `codecs.h`): prosi o dane wejściowe, oddaje próbki PCM, pyta o polecenia (stop / przewijanie). Metadane (tagi, długość, częstotliwość, offset pierwszej ramki) parsuje osobna część: `lib/rbcodec/metadata/` → `get_metadata()` → struktura `struct mp3entry` (`ci->id3`). Pełny tor z nazwami funkcji: sekcja 8.3.
- W źródłach jest program testowy **`lib/rbcodec/test/warble.c`** – uruchamia kodeki Rockbox na zwykłym komputerze (plik → PCM / WAV). **To najlepszy wzór**: implementuje `codec_api` bez reszty Rockboxa. Plan: najpierw zbudować i uruchomić warble na PC, potem przenieść jego „klej” na STM32.

### 8.2 Dwie drogi użycia
- **A (zalecana na start): sama biblioteka dekodera bez kodeka** – np. z `libwma` / `libmad` wziąć funkcje inicjalizacji i dekodowania ramki, a demuxer / nagłówek pisać samemu (wzór: odpowiedni `codecs/*.c`). Mniej zależności, więcej własnego kodu.
- **B: cały kodek + własny „shim” `codec_api`** – jak w warble: implementujemy kilkanaście funkcji `ci->…`, kodek działa bez zmian. Mniej pracy na format, ale trzeba zrozumieć cały interfejs.

### 8.3 Tor danych z nazwami funkcji Rockbox (sprawdzone w źródłach master 2026-12-13: `codecs.h`, `warble.c`, `wma.c`, `metadata.h`)

**Kto co robi:** po lewej NASZ kod na STM32 (FatFS / HAL / FreeRTOS), po prawej kod Rockbox. Strzałka `ci->xxx` = Rockbox woła funkcję, którą MY implementujemy i wpisujemy do `struct codec_api ci` (wzór implementacji: `warble.c`, funkcje `ci_*`).

```
NASZ KOD (STM32)                                        ROCKBOX (lib/rbcodec)
================                                        =====================
1. OTWARCIE + METADANE
   fd = open("0:/muzyka/a.wma")  --(shim POSIX->FatFS)--> get_metadata(&id3, fd, path)          [metadata/metadata.h]
        open/read/lseek/close -> f_open/f_read/f_lseek       wypełnia struct mp3entry id3:
                                                              .codectype  (AFMT_MPA_L3 / AFMT_WMA / AFMT_WMAPRO /
                                                                           AFMT_MP4_AAC / AFMT_PCM_WAV / AFMT_FLAC ...)
                                                              .frequency, .length [ms], .bitrate,
                                                              .first_frame_offset, .filesize,
                                                              .title / .artist / .album, .toc[]
   ci.id3 = &id3;  ci.filesize = rozmiar;  ci.curpos = 0;
   wybór kodeka po id3.codectype (audio_formats[codectype].codec_root_fn = nazwa kodeka, np. "wma")

2. START KODEKA (na STM32 kodeki linkujemy statycznie, bez dlopen jak w warble)
   codec_main(CODEC_LOAD)  ---------------------------->  np. wma.c: ci->configure(DSP_SET_SAMPLE_DEPTH, 29)
   codec_run()  -------------------------------------->   pętla dekodowania (niżej) aż do końca pliku / HALT
   codec_main(CODEC_UNLOAD)
   (warble woła to przez nagłówek: c_hdr->entry_point(CODEC_LOAD), c_hdr->run_proc(), entry_point(CODEC_UNLOAD);
    w nagłówku jest codec_start - jego definicja w codeclib, do sprawdzenia)

3. KONFIGURACJA FORMATU (Rockbox -> my)
   ci_configure(setting, value)  <--------------------   ci->configure(DSP_SET_FREQUENCY, wfx.rate)
     zapamiętać: częstotliwość, głębię, tryb stereo     ci->configure(DSP_SET_STEREO_MODE, STEREO_MONO / STEREO_NONINTERLEAVED)
     -> przestawić zegar SAI (44,1 / 48 kHz)            ci->configure(DSP_SET_SAMPLE_DEPTH, 29)

4. DANE WEJŚCIOWE (Rockbox prosi -> my dajemy z bufora wypełnianego przez f_read)
   ci_request_buffer(&realsize, reqsize) <-----------   ci->request_buffer()   - wskaźnik do danych w NASZYM buforze
   ci_advance_buffer(amount)            <-----------   ci->advance_buffer()   - "zużyłem tyle bajtów" (curpos += amount)
   ci_read_filebuf(ptr, size)           <-----------   ci->read_filebuf()     - kopiowanie do bufora kodeka
   ci_seek_buffer(newpos)               <-----------   ci->seek_buffer(id3->first_frame_offset) - skok w pliku (f_lseek)
   ci_seek_complete()                   <-----------   ci->seek_complete()    - po przewinięciu
   (WMA czyta pakiety przez asf_read_packet() z libasf, które pod spodem woła powyższe)

5. DEKODOWANIE (wewnątrz kodeka, np. wma.c codec_run):
                                                       wma_decode_init(&wmadec, &wfx)
                                                       asf_read_packet(&audiobuf, &audiobufsize, &packetlength, &wfx)
                                                       wma_decode_superframe_init(&wmadec, packet, packetsize)
                                                       wma_decode_superframe_frame(&wmadec, packet, packetsize)
                                                       ci->yield()

6. PCM WYJŚCIE (Rockbox oddaje próbki -> my do bufora DMA)
   ci_pcmbuf_insert(ch1, ch2, count)    <-----------   ci->pcmbuf_insert(frame_out[0], frame_out[1], count)
     NASZE: skalowanie z głębi 29 bit do 16/24 bit       (ch1 = lewy, ch2 = prawy przy NONINTERLEAVED;
     (przesunięcie + obcięcie), przeplot L/R,              przy MONO tylko ch1)
     zapis do wolnej połowy bufora DMA; gdy brak
     miejsca - CZEKAĆ (xTaskNotifyWait) aż DMA zwolni
   [lub zamiast własnego skalowania: dsp_process(ci.dsp, &src, &dst, true) z lib/rbcodec/dsp - jak warble]

7. CZAS / STEROWANIE
   ci_set_elapsed(ms)                   <-----------   ci->set_elapsed(elapsedtime)  - czas utworu na wyświetlacz
   ci_set_offset(bytes)                 <-----------   ci->set_offset()
   ci_get_command(&param)               <-----------   ci->get_command(&param) - co ramkę; MY zwracamy:
     CODEC_ACTION_NULL  - graj dalej                     CODEC_ACTION_SEEK_TIME (param = ms) - przewijanie
     CODEC_ACTION_HALT  - stop / następny utwór
   ci_sleep(ticks) -> vTaskDelay;  yield -> taskYIELD;  commit_dcache -> SCB_CleanDCache (lub nic)

8. WYJŚCIE AUDIO (tylko NASZ kod)
   HAL_SAI_Transmit_DMA(&hsai, dmaBuf, ...) tryb kołowy
   HAL_SAI_TxHalfCpltCallback / HAL_SAI_TxCpltCallback -> vTaskNotifyGiveFromISR(task dekodera) -> ci_pcmbuf_insert dostaje miejsce
```

**Najważniejsze do zapamiętania:**
- `get_metadata()` pracuje na **deskryptorze pliku `int fd`** (POSIX `open/read/lseek/close`) – na STM32 potrzebna mała warstwa (shim) mapująca te funkcje na FatFS (`f_open/f_read/f_lseek/f_close`).
- Kodek **sam steruje pętlą** (`codec_run()` wraca dopiero na końcu pliku / po HALT) – dlatego dekoder musi mieć **własny task FreeRTOS**, a „czekanie na miejsce w buforze DMA” odbywa się wewnątrz naszego `ci_pcmbuf_insert()`.
- Próbki z kodeka są stałoprzecinkowe o głębi podanej w `DSP_SET_SAMPLE_DEPTH` (WMA: 29 bit) i zwykle **niepoprzeplatane** (`STEREO_NONINTERLEAVED`) – konwersja do formatu I2S to nasza robota (albo `dsp_process()` z biblioteki DSP Rockbox).
- Nie zweryfikowane (pliki nie czytane): wartości `DSP_SET_*` / `STEREO_*` (`dsp_core.h`, `dsp_misc.h`), definicja `codec_start` i `codec_init` (`codeclib`), wnętrze `asf_read_packet` (`libasf/asf.h`), API `libwma/wmadec.h`.

### 8.4 Szkic kodu (C++ – wzór, nie gotowy kod)
```cpp
// wspólny interfejs dekodera – każdy format (WAV, MP3/Rockbox, WMA/Rockbox...) jako klasa pochodna
class audioDecoder {
public:
    virtual bool open(FIL *file) = 0;                 // nagłówek / metadane, ustawia info
    virtual int  decode(int16_t *pcm, int maxFrames) = 0; // ile ramek stereo zapisał (0 = koniec, <0 = błąd)
    virtual bool seek(uint32_t ms) = 0;
    struct { uint32_t sampleRate; uint8_t channels; uint32_t lengthMs; } info{};
    virtual ~audioDecoder() = default;
};

// task dekodera: czeka na wolną połowę bufora DMA i ją wypełnia
static int16_t __attribute__((aligned(32))) dmaBuf[2][AUDIO_HALF_FRAMES * 2]; // w RAM dostępnym dla DMA (AXI SRAM, NIE DTCM)
void audioDecodeTask(void *p) {
    for (;;) {
        uint32_t half = 0;
        xTaskNotifyWait(0, UINT32_MAX, &half, portMAX_DELAY);   // 0 / 1 z callbacku DMA
        int n = decoder->decode(dmaBuf[half], AUDIO_HALF_FRAMES);
        if (n < AUDIO_HALF_FRAMES) memset(&dmaBuf[half][n * 2], 0, (AUDIO_HALF_FRAMES - n) * 4); // cisza zamiast śmieci
        SCB_CleanDCache_by_Addr((uint32_t *)dmaBuf[half], sizeof(dmaBuf[half]));            // H7: D-cache -> RAM przed DMA
        if (n == 0) { /* koniec utworu -> następny plik */ }
    }
}
void HAL_SAI_TxHalfCpltCallback(SAI_HandleTypeDef *) { notifyDecoderFromISR(0); }
void HAL_SAI_TxCpltCallback(SAI_HandleTypeDef *)     { notifyDecoderFromISR(1); }
```
WAV (pierwszy krok) – `decode()` to tylko `f_read()` próbek PCM po przeskoczeniu nagłówka RIFF (`fmt `, `data`). MP3/WMA przez Rockbox – `decode()` woła dekoder biblioteki (droga A) albo kręci pętlą kodeka z shimem `codec_api`, a `pcmbuf_insert` kopiuje (ze skalowaniem) do `pcm` (droga B).

### 8.5 Pułapki STM32H7
- **D-cache:** bufory DMA (SAI i SDMMC) – wyrównanie 32 B, `SCB_CleanDCache_by_Addr` przed wysyłką, `SCB_InvalidateDCache_by_Addr` po odczycie z SD przez DMA; albo region MPU bez cache dla buforów.
- **Pamięć dla DMA:** DTCM nie jest dostępny dla DMA1/2 – bufory w AXI SRAM / SRAM1-3 (sekcja w skrypcie linkera).
- **Zegar audio:** 44,1 kHz i 48 kHz wymagają różnych ustawień PLL (PLL2/PLL3 z częścią ułamkową) – sprawdzić dokładność w CubeMX; MCLK, jeśli DAC go potrzebuje.
- **Stos / sterta:** dekodery Rockbox mają duże tablice statyczne i bufory (MP3 kilkadziesiąt KB, AAC / WMA Pro więcej) – mierzyć zapas stosu tasków (jak w `KONTEKST_I2C.md`, pomiar 0xa5) i zużycie RAM.
- **Wspólna szyna I2S z ESP32:** STM32 może nadawać dopiero, gdy ESP32 trzyma piny I2S w high-Z (opis klasy `bt_audio_sink`, `bt_audio.h` – „HIGH-Z”).
- **Rockbox a FreeRTOS:** kodeki zakładają własny wątek i `yield()` – na STM32 = osobny task FreeRTOS dla dekodera; funkcje typu `ci->yield` / `ci->sleep` mapować na `taskYIELD()` / `vTaskDelay()`.

### 8.6 Kolejność nauki / prób
1. Na PC: sklonować Rockbox, zbudować **warble**, odtworzyć MP3 / WMA do pliku WAV – zrozumieć `codec_api`.
2. STM32: FatFS + WAV (klasa `audioDecoder` dla WAV).
3. STM32: pierwszy kodek Rockbox (MP3 – `libmad` / `mpa.c`), potem WMA (`libwma`), AAC, FLAC.

### 8.7 Linkowanie kodeków Rockbox na STM32 (statycznie) – wyjaśnienie
- **Rockbox na odtwarzaczu / warble na PC ładuje kodek W TRAKCIE DZIAŁANIA:** każdy kodek to osobny plik (`mpa.codec`, `wma.codec`…) z nagłówkiem `CODEC_HEADER` (magic `RCOD`, `entry_point` = `codec_start`, `run_proc` = `codec_run`, `api` = wskaźnik na `ci`). warble: `dlopen()` → `dlsym("__header")` → `*c_hdr->api = &ci` → `entry_point(CODEC_LOAD)` → `run_proc()` → `entry_point(CODEC_UNLOAD)`. Dzięki temu w pamięci jest naraz tylko jeden kodek.
- **Na STM32 nie ma ładowania kodu z pliku** (brak systemu operacyjnego z loaderem) → kod kodeków **wkompilowujemy w firmware** (flash): linkowanie **statyczne**. Dwie równoważne drogi:
  1. pliki `.c` kodeka i jego biblioteki dodane wprost do projektu CubeIDE;
  2. kodek zbudowany osobno jako **biblioteka statyczna `libxxx.a`** i dołączona do projektu (tak było z Helix MP3) – zaleta: biblioteka ma **własne flagi kompilacji / `#define` / ścieżki include / pliki asemblera**, które gryzą się z ustawieniami projektu; projekt widzi tylko gotowy `.a` + nagłówek z API.
- **Problem przy kilku kodekach Rockbox naraz:** KAŻDY kodek definiuje funkcje o tych samych nazwach `codec_main()` i `codec_run()` → linker: „multiple definition”. Rozwiązanie: **zmiana nazw per kodek**, np. przy kompilacji kodeka WMA `-Dcodec_main=wma_codec_main -Dcodec_run=wma_codec_run` (albo po zbudowaniu `.a`: `arm-none-eabi-objcopy --redefine-sym codec_main=wma_codec_main --redefine-sym codec_run=wma_codec_run libwmacodec.a`). Odtwarzacz wybiera parę funkcji po `id3.codectype` (tabela: `AFMT_WMA` → `wma_codec_main / wma_codec_run`, `AFMT_MPA_L3` → `mpa_…`).
- Wskaźnik `ci` (API) – jeden wspólny dla wszystkich kodeków (ta sama tablica funkcji) – zostaje jedną zmienną.
- `CODEC_HEADER` (sekcja `.header`) na STM32 niepotrzebny – do wyłączenia / pominięcia (SPRAWDZIĆ w codeclib, jak jest budowany dla symulatora).
- Wspólne biblioteki pomocnicze kodeków (`codeclib`, `libasf`, `fixedpoint`…) – dołączone RAZ.
- Szkic: `audioPlayerRockbox.h.szkic`, `audioPlayerRockbox.cpp.szkic` (katalog główny repozytorium).

## 9. FatFs / nośniki USB i SD – fundament odtwarzacza

> Pliki: `device_fatfs.h/.cpp`, `device_audioFilesPlayer.h/.cpp` (STM32).

### 9.0 ZACZĄĆ OD TEGO – następna sesja

#### Stan i kolejność prac (decyzja użytkownika 2026-12-23)
- **Następny krok:** odczyt pliku z karty SD z sumą kontrolną porównaną z komputerem, potem MP3 (`minimp3`).
- **USB: NIETESTOWANE** – użytkownik nie ma przewodu. Testy pendrive'a zrobić dopiero, gdy dojdziemy do odtwarzania z USB (przypomnieć wtedy).
- **Kod odtwarzacza piszemy dalej na karcie SD** (radio startuje na SD: `switchToAudioDevice(6, true)`).
- **Kolejność playerów:** MP3 → WAV → FLAC → OGG → AAC / M4A → Opus, WMA na końcu lub wcale (plan w 9.5).
- **PRZYPOMNIEĆ UŻYTKOWNIKOWI, GDY ODTWARZACZ NIE GRA: sprawdzić, czy I2S STM32 jest fizycznie podłączone** (PA5 / PA4 / PA7 → złącze I2S3 płytki TDA741x, rezystory R16–R18; sekcja 2).
- **Po każdym generowaniu z CubeMX, przed wgraniem:** sprawdzić, że w `main()` nie ma wywołania `MX_I2S1_Init()` („Do Not Generate Function Call”) – woła je tylko `audioFilesPlayer::i2sOn()`.

#### Odtwarzacz MP3 – postęp (2026-12-29; kompiluje się, NIC z tego nie było sprawdzone na radiu)
- **W kodzie:** `fatfsMedia::getDevice()` (obiekt nośnika dla odtwarzacza, konstruktor `audioFilesPlayer` go dostaje); `fatfsMedia::getFilePath(katalog, plik)` – wspólny kod ze skanem (`walkAudioFiles()`), kolejność jak na karcie, nie alfabetyczna; klasa `CircularBuffer` (`CircularBuffer_threadSafe.h/.cpp`) – dwie połowy, semafory na połowę, wersja dla przerwania DMA; w odtwarzaczu będą dwa obiekty: `fileBuffer` i `i2sBuffer`.
- **Kroki 1–10a w kodzie (2026-12-29), kompilują się, NIC nie sprawdzone na radiu:** `getFilePath()`, odczyt pliku, `CircularBuffer`, test CRC32 (tymczasowy), `minimp3` + interfejs dekoderów, `i2sSetSampleRate()`, DMA I2S z obsługą błędu, taski `fileReadTask` / `audioDecodeTask` (opis przebiegu: konstruktor `audioFilesPlayer`). Granie MP3 napisane (`playFile()`, `decodeFile()`), działa dopiero przy zakomentowanym `TEST_FILE_CRC32`. Co gra teraz: `radioStruct.audioDevices.mp3Player.nowPlaying`.
- **Następne kroki:** testy na radiu (BT wg zasady nieudanego Init – zrobione 2026-12-29; `NDEBUG` przy wersji Release) → I-Cache (gdy użytkownik usłyszy muzykę) → klawisze z losowaniem → powrót SD → BT → SD → następne kodeki.
- **Granie z USB dopiero po dokończeniu SD (użytkownik 2026-12-29).** Bufory USB bez cache już zrobione (krok 11c, nietestowane): `usbhMalloc()` / `usbhFree()` w `device_usb.cpp`, `hUsbHostHS`, `scratch`. Wszystkie bufory DMA są teraz w `RAM_DMA` (56 z 64 KB); D-Cache włącza użytkownik po testach na radiu.
- **Pliki nośników:** `device_fatfs` – wspólna klasa `fatfsMedia`, systemy plików i obiekty plików; `device_sd` – `sdCardMedia`; `device_usb` – `usbMedia` i pamięć biblioteki USB (nagłówek dla C++ i C). W plikach CubeMX tylko pojedyncze linie w `USER CODE`.
- **Kolejność (użytkownik 2026-12-29):** po teście MP3 najpierw klawisze (z losowaniem i przewijaniem) i zapamiętywanie miejsca grania, potem **analiza wyścigów i wycieków pamięci** całego odtwarzacza (także pomiar wolnej sterty po wielu przejściach SD ↔ BT), dopiero potem następne kodeki – każdy jako kolejny `case` w dekoderze.
- **ZASADA dla KAŻDEGO kodeka (użytkownik 2026-12-29) – kompilacja warunkowa:** usunięcie biblioteki z dysku (np. problem z licencją) nie może psuć kompilacji; dany format po prostu znika z programu.
  - `device_audioFilesPlayer_decoder.h`: `#if __has_include("…biblioteka….h")` → `#include` biblioteki i `#define AUDIO_CODEC_MP3` (**format** jest dostępny). Druga biblioteka tego samego formatu (np. Helix) = `#elif` w tym samym bloku: na dysku obie → działa pierwsza, druga się nie kompiluje; zmiana wyboru = zamiana kolejności.
  - `#ifdef AUDIO_CODEC_MP3` (format): wpis na liście rozszerzeń. `#ifdef MINIMP3_H` (strażnik nagłówka **biblioteki**): cały plik klasy dekodera `.h/.cpp` i tworzenie dekodera w `createDecoder()`. Każda biblioteka ma własną klasę i własną parę plików. Wartość w `audioFormat_t` i `case` zostają zawsze.
  - Każdy kodek sprawdzić w obu wariantach: z biblioteką i bez niej (kompilacja; bez niej skan pomija pliki). Po usunięciu katalogu biblioteki zrobić czystą kompilację (Clean).
- **I2S przełącza tylko `audioDecodeTask`** (krok 10): karta gotowa i ESP32 w high-Z → I2S, karta wyjęta / błąd DMA → zera i high-Z. Bez odpytywania: dekoder śpi na semaforze `fatfsMedia::wakePlayer()` (daje go task skanu, parser stanu pinów ESP32, `ReturnInit`, `stopTasks()`; klawisze – ten sam semafor).
- **Punkt wznowienia (decyzja użytkownika 2026-12-29):** zapisywany do `resume` raz, na koniec grania na urządzeniu (zmiana źródła, power off), nie na bieżąco – żeby nie obciążać MCU. Miejsce = ramka, która GRA, nie miejsce odczytu. Po wznowieniu z NVS ustalić też `dirIdx` / `fileIdx` (w `resume` jest tylko ścieżka), inaczej nie wiadomo, który plik jest następny.
- **Czy to ten sam plik (przy wznowieniu, decyzja użytkownika 2026-12-29):** tak jak jest w `resumePoint_t` – numer karty + ścieżka + rozmiar pliku; bez CRC32 i bez daty modyfikacji. Niezgodne = plik od początku.
- **Start grania:** najpierw cały bufor pliku i obie połowy bufora I2S, dopiero potem DMA.

#### Testy HW do zrobienia z użytkownikiem (przypomnieć na początku sesji)
- **Warunek przed testami grania (użytkownik 2026-12-29):** obsługa błędów DMA I2S w kodzie (`HAL_I2S_ErrorCallback` → obudzenie tasków, stop, log). Bez niej błąd DMA = dekoder czeka bez końca.

0. **TEST CRC32 – PIERWSZY test na radiu, przed graniem MP3; potem zakomentować `#define` (użytkownik 2026-12-29).** Tylko Debug, w Release nie ma go nigdy: makro `TEST_FILE_CRC32` (`device_audioFilesPlayer.h`, blok `#ifdef DEBUG` razem z `AUDIO_DECODE_TIME_MEASURE`), `testFilesCrc32()` i jej wywołanie w `mediaScanTask` (`tasksFunctions.cpp`); wszystko oznaczone „TEST CRC32”. Po skanie log `TEST CRC32: <suma>, <rozmiar>, <kB/s>, <ścieżka>` dla każdego pliku audio.
   - Porównać z komputerem (karta w czytniku): `python -c "import zlib,sys;[print('%08X'%zlib.crc32(open(f,'rb').read()),f) for f in sys.argv[1:]]" plik1.mp3 plik2.mp3`. Sprawdzić też wyjęcie karty w trakcie testu.
   - Test i odtwarzacz nie mogą działać razem (`openFile()` – jeden plik naraz): na czas testu odtwarzacz wyłączony, do grania zakomentować `#define TEST_FILE_CRC32`.
   - Gdy sumy się zgadzają: zakomentować `#define TEST_FILE_CRC32`; kod testu zostaje do sprawdzania karty / USB w przyszłości, w Release nie zajmuje pamięci. `crc32Buffer` leży w zwykłym RAM: przy włączonym D-Cache sumy mogą być błędne – do powtórki testu z cache dać mu `DMA_NOCACHE`.
   - **Po uruchomieniu grania MP3 (użytkownik 2026-12-29) – 44,1 / 48 kHz:** ten sam utwór w obu częstotliwościach, jeden po drugim i z powrotem. Ma brzmieć tak samo (wysokość, tempo, czas trwania); w logu `I2S sample rate: 44100 Hz` / `48000 Hz`. Pliki: `ffmpeg -i utwor.mp3 -ar 44100 t44.mp3`, `ffmpeg -i utwor.mp3 -ar 48000 t48.mp3`.
   - **Mono → stereo (użytkownik 2026-12-29):** `ffmpeg -i utwor.mp3 -ac 1 mono.mp3`. Dźwięk w obu głośnikach jednakowo, normalne tempo (bez konwersji grałby 2× za szybko). Zagrać na przemian z plikiem stereo.
   - **Obciążenie dekodera (krok 11a, decyzja użytkownika 2026-12-29: tylko development):** log na końcu pliku – obciążenie [%] i najdłuższa ramka [us]; zapisać dla każdego kodeka, bez cache i z cache. Pomiar ma się kompilować **tylko w Debug, w Release ma go nie być**; po sprawdzeniu wszystkich kodeków na sam koniec wyłączyć (zakomentować `#define`).
   - **Nieudany Init (zasada: `KONTEKST_I2C.md` sekcja 0 pkt 20; użytkownik 2026-12-29):** wymusić debuggerem brak pamięci (`pAudioFilesPlayer` / `pEsp32BtControl` = `nullptr` po `new`). Debug: log i zatrzymanie na `assert`. Release – dopiero po dodaniu `NDEBUG` (przedtem przejrzeć wszystkie `assert`, czy nie wykonują potrzebnej operacji): led3 czerwona, radio zostaje w menu, pozostałe klawisze i przejście do następnego źródła działają, bez HardFault.
   - **Stos taska dekodera (użytkownik 2026-12-29):** po zagraniu MP3 (stereo 320 kbit/s, VBR, mono) odczytać z logu wolny stos (`uxTaskGetStackHighWaterMark`, wynik w słowach × 4 = bajty). Przydzielone 24 KB, `minimp3` potrzebuje ok. 17,5 KB; ma zostać co najmniej 2 KB, inaczej zwiększyć.
   - **Wyjście z SD podczas grania (użytkownik 2026-12-29):** przejście na BT i power off w środku utworu – bez trzasku i śmieci w głośnikach (przed high-Z na I2S idą zera), także chwilę po przejściu w high-Z.
1. **Karta SD** – detekcja działa. Zostało: wyjęcie W TRAKCIE skanu (nośnik z tysiącami plików), karta bez plików audio, zapas stosu tasków `mediaDetect` / `sdScan`.
2. **Pendrive – ODŁOŻONE do etapu odtwarzania z USB** (brak przewodu): `USB: inserted` → `mounted` → `scanned`, wyjęcie → `no media`, ponowne włożenie kilka razy, wyjęcie w trakcie skanu, oba nośniki naraz, zapas stosu `usbScan`, led3; nie działa → 9.7.
3. **Telefon BT:** połącz → led3 zielony ciągły, rozłącz → miga czerwony/zielony; po przełączeniu VOL na BT dioda od razu wg stanu.
4. **Fizyczne klawisze** VOL / EQU (krótkie, długie EQ).
5. **SDIO bez zewnętrznych rezystorów podciągających – DOPIERO, gdy MP3 z karty SD już gra** (użytkownik 2026-12-25, przypomnieć wtedy): wylutować fizyczne rezystory podciągające z linii SDIO (R25–R29, R31 – 9.7) i sprawdzić, czy karta nadal działa: detekcja, montowanie, skan, odtwarzanie, wyjęcie / ponowne włożenie. Wewnętrzne podciąganie STM32 jest już włączone na CMD i D0–D3 (`sdmmc.c`, `GPIO_PULLUP`), CLK bez podciągania. Gdy nie działa – wlutować z powrotem na CMD / D0–D3.
6. **`ReturnInit` po zawieszeniu STM32 i powrocie keep-alive** (użytkownik 2026-12-26) – najpóźniej, gdy MP3 już gra; można sprawdzić wcześniej na BT. Zatrzymać STM32 debuggerem na ponad 5 s i wznowić (`resume`, bez resetu).
   - **Log ESP32:** `no KEEPALIVE from STM32` → DOWN, po wznowieniu `KEEPALIVE in link DOWN - no ACK, waiting for SYNC`. **Log STM32:** `KEEPALIVE_ACK missing (n/5)` → DOWN → SYNC → UP → `ESP32 link UP - ReturnInit of current device.` (~6 s od wznowienia).
   - **BT:** ESP32 przy DOWN wyłącza BT i ustawia I2S w high-Z; po UP `ReturnInit` ma włączyć BT ponownie: led3 wg stanu, telefon łączy się i gra, klawisze działają.
   - **SD (MP3):** diody i klawisze odtworzone, odtwarzacz gra dalej albo daje się wznowić; `ReturnInit` nie tworzy drugiego `audioFilesPlayer`; ESP32 nadal trzyma I2S w high-Z.

Zachowanie OCZEKIWANE, nie błąd: `resume` poza `serialNumber` puste (wypełni je odtwarzacz). Podgląd w debuggerze: `radioStruct.audioDevices.mp3Player.pStorage[0]` (USB) / `[1]` (SD).

#### Karta testowa SD „MUSTANG” – pliki (2026-12-27)
Karta 16 GB, FAT32, włożona do radia. `Formaty/`: 26 typów po 2 pliki (173 MB), sprawdzone na PC: audio i moduły zdekodowane w całości przez ffmpeg, SID – 15 s w emulatorze, MIDI – tylko budowa pliku.

| Katalog | Pliki | Uwagi |
|---|---|---|
| `Muzyka/` | `SoundHelix-Song-1.mp3`, `SoundHelix-Song-2.mp3` | pliki użytkownika |
| `Muzyka — kopia/` | `SoundHelix-Song-3.mp3` | plik użytkownika; nazwa katalogu spoza ASCII |
| `Formaty/MP3/` | `sample1.mp3`, `soundhelix4.mp3` | 44,1 kHz stereo |
| `Formaty/MP2/` | `adts48.mp2`, `harry.mp2` | 48 / 44,1 kHz stereo |
| `Formaty/MP1/` | `iso_layer1_32k.mp1`, `iso_layer1_48k.mp1` | tylko 0,6 s i 0,4 s |
| `Formaty/WAV/` | `minuet_g.wav`, `sample15s.wav` | PCM 16 bit, 44,1 kHz stereo |
| `Formaty/AIFF/` | `dragon.aif`, `luckynight_pcm16.aif` | `dragon`: mono 22,05 kHz, 3 s |
| `Formaty/W64/` | `minuet_g.w64`, `pcm16.w64` | `pcm16`: mono 11,025 kHz, 1,7 s |
| `Formaty/FLAC/` | `sample1.flac`, `sample2.flac` | 16 bit, 44,1 kHz stereo |
| `Formaty/OGG/` | `sample1.ogg`, `sample2.ogg` | Vorbis, 44,1 kHz stereo |
| `Formaty/AAC/` | `sample1.aac`, `sample2.aac` | ADTS, AAC-LC, 44,1 kHz stereo |
| `Formaty/HE-AAC/` | `nero_heaac.mp4`, `sbr_48.mp4` | HE-AAC w MP4, 44,1 / 48 kHz |
| `Formaty/M4A/` | `sample1.m4a`, `sample2.m4a` | AAC-LC, 44,1 kHz stereo |
| `Formaty/MP4/` | `al04_44.mp4`, `faac.mp4` | AAC-LC, 44,1 kHz; `al04_44`: mono |
| `Formaty/OPUS/` | `paper_lights.opus`, `sample1.opus` | 48 kHz stereo |
| `Formaty/ALAC/` | `inside.m4a`, `luckynight.m4a` | ALAC w M4A, 16 bit, 44,1 kHz |
| `Formaty/APE/` | `luckynight.ape`, `sh3.ape` | 44,1 kHz stereo |
| `Formaty/WAVPACK/` | `luckynight.wv`, `minuet_g.wv` | 44,1 kHz stereo |
| `Formaty/MPC/` | `glinka_sv8.mpc`, `inside_sv7.mpc` | Musepack SV8 / SV7 |
| `Formaty/TTA/` | `inside.tta`, `luckynight.tta` | 16 bit, 44,1 kHz stereo |
| `Formaty/SPEEX/` | `minuet_g.spx`, `talk109.spx` | mono 32 / 48 kHz; `talk109`: 27 min mowy |
| `Formaty/MOD/` | `anarchymenu01.mod`, `ballerina.mod` | `ballerina`: 8 s |
| `Formaty/XM/` | `chiptjat.xm`, `infinity.xm` | |
| `Formaty/S3M/` | `autonomus.s3m`, `darkness.s3m` | |
| `Formaty/IT/` | `bookworm.it`, `candee.it` | `bookworm`: 2,3 MB – większy niż cały RAM, test „za duży plik” (9.5) |
| `Formaty/SID/` | `Alpha_Centauri.sid`, `Elvendance.sid` | PSID v2 |
| `Formaty/MIDI/` | `bach_prelude1.mid`, `venture.mid` | typ 1; 3 i 9 ścieżek |
| `Formaty/WMA/` | `sample1.wma`, `sample2.wma` | WMA Standard (v2), 44,1 kHz stereo |

- **Wynik skanu:** od 2026-12-29 lista rozszerzeń to tylko `mp3` → oczekiwane 5 plików w 3 katalogach (niesprawdzone na radiu); wcześniej `mp3`, `aac`, `wav`: 9 plików w 5 katalogach – potwierdzone w logu 2026-12-27. Każde nowe rozszerzenie w `audioFilesPlayerDecoder::extension` zwiększa te liczby.
- Pliki tylko do testów: licencje utworów niesprawdzone → nie dodawać do repo ani do produktu.

#### Zasady menu / led3 potrzebne przy dalszych pracach
- **Enum urządzeń** `radioDeviceEnumToName::radioDevice_t` (`uint16_t`; `menu_radioDeviceEnumToName.h/.cpp`): `NONE = 0`, SETUP 1–999, AUDIO od 1000, PERIPHERY od 2000, `RADIO_DEVICE_MAIN_MENU_ROOT = UINT16_MAX`. Nie rzutować na `uint8_t` (1005 → 237). Porównania po `enumVal`, NIGDY po adresie `pName`.
- **Pozycja ≠ urządzenie:** `inMenuNodeIndex` (od 1) = pozycja w menu, służy do przełączania; enum = tożsamość (led3, NVS). Klasy `myList` w tym zakresie nie ruszać.
- **Led3** – mechanizm niżej („Led3 – jak działa”). Najpierw ustalić stan → kolor, potem zgłaszać każdą zmianę stanu zmieniającą kolor.
- **Nieudany Init → led3 czerwona, zostajemy w menu:** wspólna zasada, `KONTEKST_I2C.md` sekcja 0 pkt 20. Dotyczy SD i USB: brak pamięci na odtwarzacz albo jego taski.
- Do decyzji: osobne kolory BT dla CONNECTING / DISCONNECTING / BT off (wymaga zgłaszania każdej zmiany w `device_audio_esp32bluetooth.cpp`). Funkcje led3 FM/DAB/AM/Aux/peryferia – puste.
- **Dokumentacja (użytkownik):** pełna (`@brief` / PO CO / `@param` / `@return` / `@note`) w .c/.cpp, w .h krótkie komentarze; jedna funkcja zamiast pod-funkcji / szablonów.
- **Build:** STM32 wymaga GNU++17 (ustawione w `.cproject`, CubeMX tej opcji nie ma) – przy błędzie `undefined reference to ...audioFilesPlayerDecoder::extension` sprawdzić to ustawienie.

#### Led3 – jak działa
Pełny opis i zasady: komentarz `parserFunction::led3RefreshToRadioMenu()` (`comunication_esp32i2cComunicationDriver.cpp`); kolory: makra `COLOR_MEDIA_…` (`device_ledsController.h`).
- W skrócie: task zapisuje stan SWOJEGO urządzenia i woła `led3RefreshToRadioMenu(swój enum)`; kolor ustawia TYLKO `xxx_Led3Refresh()` aktywnego urządzenia, w tasku menu.
- Koloru nie przekazywać w kolejce: po przełączeniu urządzenia trafiłby na cudzą diodę. Mutexu w guardzie nie dodawać (groziłby zakleszczeniem: ReturnInit → led3Refresh).
- Makro koloru ma jeden kolor (świeci ciągle) albo dwa (miga) → wybór przez `if / else`, nie `?:`.
- Słaby punkt: przy pełnej kolejce menu zgłoszenie przepada (log), kolor zostaje stary do następnego zgłoszenia / `ReturnInit`.

#### Zasady dostępu do nośnika – obowiązują odtwarzacz
- `lockIo()` / `unlockIo()` wokół KAŻDEGO pojedynczego wywołania FatFs (nie na cały plik); `lockIo()` = `false` → nośnika nie ma, FatFs nie wołać.
- Tasku, który używa FatFs, NIE usuwać ani nie wstrzymywać z zewnątrz (zajęta blokada wolumenu → inne taski czekają bez końca). Task sam zauważa polecenie stop, zamyka plik i kończy.
- Błąd `f_read` zgłosić przez `reportIoError()` → nośnik przechodzi w `ERROR` aż do wyjęcia. Dlatego **uszkodzonego pliku (błąd dekodera) tak NIE zgłaszać** – tylko log i następny plik.
- Zatrzymanie grania PRZED odmontowaniem (`clearData()`).
- Ograniczenie: zawieszony pendrive blokuje odczyt do 10 s na sektor, karta SD do 1 s (`SD_TIMEOUT`).

#### Do rozwiązania później
- **Start radia:** `menu_radioMenu.cpp:65` `switchToAudioDevice(6, true)` (SD) – wartość TYLKO testowa; docelowo ostatnie urządzenie audio z NVS jako enum (`KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md` pkt 6) → odszukanie pozycji węzła o tym enumie po stronie `radioMenu` (`myList` bez zmian). Wyczyszczona pamięć 0xFFFF = `MAIN_MENU_ROOT` → odczyt walidować `isAudio()`.
- **Menu konfiguracji przy pustym NVS ESP32** (użytkownik 2026-12-21): pozycje grupy SETUP (region FM, kalibracja wskazówki L/P, podświetlenie) tylko przy pierwszym uruchomieniu; po zapisie restart. `TIP_CAL_*` i `BACKLIGHT` są celowo w SETUP i PERIPHERY.
- **Zgłoszone, nieruszane:** literówka `menuFunction_swithPeripheryDeviceToAudioDevice`; stare komentarze `// = new myList(nodeName, execFunctionArraySize);` w `menu_myList.cpp:32, :48`; `device_StepperOptoPowerOFF.cpp` bez `<assert.h>`; komentarz „FM (indeks 1)” przy `menu_radioMenu.cpp:65` (6 = SD); `#warning` w `comunication_esp32i2cComunicationDriver`.

### 9.1 Stan CubeMX
- Ustawienia FatFs, SDMMC1, USB Host i I2S1: `Radio_main.ioc`. Karta SD bez pinu detekcji (PC5 wolny). VBUS gniazda USB – zasilanie na stałe z LDO zasilacza radia (brak sterowania pinem, `Drive_VBUS_HS` puste).
- Stary kod F4 (github silelis/STM32-libs-and-drivers, `STM32F4_MP3-AAC-WAV_player_helixMP3_helixAAC_USB_and_sdCard`): bufor odczytu **liniowy** (`FillReadBuffer`: memmove resztki + `f_read`), bez RTOS. Przyczyna zawieszania przy wyjęciu nośnika: `uint32_t offset` z `MP3FindSyncWord` (-1 → ogromny skok `read_ptr`) + brak sprawdzania błędu `f_read`.

### 9.2 Architektura – dwie części
**A. Nośnik – stała część (obiekty statyczne, tworzone przy starcie radia)** – opis w `device_fatfs.h/.cpp`.
- **Do dodania:** `countFilesInDir()` (z klawiszem „poprzedni”); `getFilePath(dirIdx, fileIdx)` jest w kodzie. Nowe funkcje przez wspólne `walkAudioFiles()` – TA SAMA reguła pomijania co w skanie, inaczej indeksy się rozjadą. Dostęp dopiero od `MEDIA_STATE_SCANNED`.
- Użytkownik chce nawigacji po indeksie (katalog / plik). Do ustalenia: czy potrzebny globalny indeks pliku (0…totalAudioFiles-1, np. losowanie) – wymaga przejścia katalogów albo tablicy liczby plików na katalog (RAM). Ewentualna zmiana nazwy `count` → `extensionCount` – do decyzji użytkownika.
- **Punkt wznowienia – ZASADA (decyzja użytkownika 2026-12-29, zastępuje ustalenia z 2026-12-22 / 27): karta siedzi w gnieździe → granie wraca do miejsca; wyjęcie karty zeruje punkt.** NVS: `KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md` pkt 7, 8.

| Zdarzenie | Punkt wznowienia |
|---|---|
| Przejście SD / USB → inne źródło (np. BT), nośnik zostaje | zapis do `resume` w `xxx_DestroyInit`, przed zakończeniem tasków odtwarzacza |
| Powrót na SD / USB, nośnik nie był wyjmowany | granie od tego pliku i miejsca |
| Power off z włożonym nośnikiem → power on | zapis do NVS, po włączeniu wznowienie |
| Wyjęcie nośnika (w trakcie grania, na pauzie, gdy gra inne źródło) | zerowany, bez zapisu |
| Ponowne włożenie, także tej samej karty | pusty – granie od początku |

  - Miejsce: istniejące `storageMedia::resume` w obiekcie nośnika (statyczny, przetrwa wyjście z menu; podgląd `radioStruct...pStorage[]`) – bez nowego pola w `radioMegaStruct`. Zerowanie przy wyjęciu jest w kodzie (`clearData()`).
  - Przed wznowieniem: plik istnieje i ma ten sam rozmiar; po power on także ten sam numer seryjny. Inaczej – od pierwszego pliku. Indeksy katalogu i pliku odszukać po ścieżce.
  - Kolejność prac: powrót z innego źródła – po teście MP3, PRZED następnym kodekiem; NVS – osobny wątek.
  - Wznowienie od MIEJSCA w utworze: przy zapisie odtwarzacz wpisuje `filePath` (katalog + nazwa), `fileOffset` (miejsce ramki, która GRA, nie `f_tell` – bufor pliku wyprzedza dźwięk nawet o ~2 s), `fileSize`. MP3/AAC: ponowna synchronizacja ramki, WAV: wyrównanie do bloku. `label` tylko do logów, nie do NVS.
  - Bieżąca pozycja grania (dirIndex, fileIndex, totalFilesInDir, currentDirPath[256]) i tryby losowo / powtarzanie – w `audioFilesPlayer`, NIE w nośniku. Spójność pól `resume` – blokada, dodać z odtwarzaczem.

**B. Odtwarzacz – część dynamiczna (`audioFilesPlayer`)**
- W menu SD klasa już powstaje w `Init` i znika w `DestroyInit`; to samo dodać w menu USB.
- Metody do dodania: `play`, `pause`, `stop`, `next`, `previous`, `fastForward`, `fastRewind`.
- Bufor odczytu audio (liniowy jak w F4, AXI SRAM, wyrównanie 32 B), dwie połowy (schemat niżej), wspólny dla dekoderów MP3 / AAC / WAV; `f_read` blokami po 512 B → DMA prosto do bufora; przed każdym odczytem sprawdzana flaga „wyjęty”. Ochrona Helixa: wynik `FindSyncWord` ze znakiem, limit iteracji bez postępu.
- **SCHEMAT PRACY – taski i semafory (użytkownik 2026-12-26; wzór: stary kod F4).** Trzy etapy, tak samo dla każdego formatu:

| Etap | Gdzie | Na co czeka |
|---|---|---|
| 1. Odczyt pliku | task odczytu, metoda klasy `fatfsMedia` (`device_fatfs`) | wolna połowa bufora pliku |
| 2. Dekodowanie do PCM – `switch` po formacie; mono → stereo | task dekodera, `audioFilesPlayer` | pełna połowa bufora pliku |
| 3. PCM → bufor I2S | funkcja w tasku dekodera | wolna połowa bufora I2S (przerwanie DMA: połowa / koniec) |

  - **Semafory binarne osobno dla każdej połowy** – dwa sygnały na jednym semaforze binarnym zlewają się w jeden.
  - WAV tą samą drogą: „dekodowanie” = kopiowanie / konwersja do 16 bitów (`dr_wav`, 9.5).
  - Ramka na granicy bufora: z połowy 1 do 2 dane są ciągłe; przy przejściu z końca na początek resztę skopiować tuż PRZED pierwszą połowę (miejsce na najdłuższą ramkę).
  - **DMA czy procesor:** plik → bufor = DMA (SDMMC / USB); bufor I2S → szyna = DMA kołowe; PCM → bufor I2S = procesor (`memcpy` / mono → stereo). To ostatnie to ~176 KB/s przy 44,1 kHz stereo – szacunkowo poniżej 1% CPU przy 280 MHz (nie zmierzone); DMA pamięć–pamięć nic by nie dało, a mono i tak wymaga procesora.
  - **Bufor PCM NIE w `RAM_DMA`:** DMA go nie dotyka, a dekoder intensywnie na nim pracuje – ma być z cache.
  - **Błąd odczytu / wyjęcie nośnika w czasie grania:** pełny przebieg w 9.9. Odczyt może czekać (karta SD do 1 s, pendrive do 10 s) → przerwanie I2S samo wpisuje zera, gdy następna połowa nie jest gotowa. Nagłe zero może pstryknąć → w miarę możliwości wyciszenie przez kilka ms.
  - **Błędy starego kodu F4 – nie przenosić:** `offset` bez znaku (`offset < 0` nigdy nie zadziała → zawieszenie); pominięty wynik `f_read`; czekanie na DMA bez limitu czasu; zawsze 2304 próbki – MP3 24 kHz i niższe dają mniej (brać `outputSamps`); WAV: nagłówek na sztywno 44 B, bez sprawdzania bitów na próbkę.
- **Klawisze odtwarzacza (użytkownik 2026-12-26)** – układ jak w menu Bluetooth, bindowane w `ReturnInit`:

| Klawisz | Działanie |
|---|---|
| BUT3 krótko | play / pause |
| BUT4 krótko / długo | następny utwór / przewijanie w przód |
| BUT2 krótko / długo | poprzedni utwór / przewijanie w tył |
| BUT3 długo, po puszczeniu (`BUT3_LONG_RELEASED`) – decyzja użytkownika | losowo ↔ po kolei (`audioPlayRandom`) |

  - ESP32 powtarza długie naciśnięcie co 750 ms: przewijanie = jeden skok na powtórzenie; przełącznik losowania dlatego na `BUT3_LONG_RELEASED` (wysyłane raz, po puszczeniu), nie na `BUT3_LONG_PRESS`.
  - **Kolor led3 przy losowaniu (użytkownik):** nośnik gotowy (`isAudioReady`) i `audioPlayRandom` → lekkie miganie dwoma odcieniami zieleni; po kolei → zielony ciągły (`COLOR_MEDIA_CONNECTED`). Nowe definicje w `device_ledsController.h` (nazwy i odcień PROPOZYCJA, dobrać na płytce): `COLOR_GREEN_DARK {0, 48, 0}`, `COLOR_MEDIA_CONNECTED_RANDOM COLOR_GREEN, COLOR_GREEN_DARK`. Wybór w funkcji led3 SD i USB; klawisz po zmianie trybu odświeża led3. Pozostałe stany nośnika bez zmian.
  - Funkcja klawisza (task menu) tylko zgłasza polecenie do tasków odtwarzacza, sama nie czeka na kartę.
  - Pauza: I2S gra zera (DMA dalej działa) – bez trzasku i bez zwalniania szyny.
  - Przewijanie: skok w pliku → wyczyszczenie buforów → ponowna synchronizacja ramki (MP3 / AAC) albo wyrównanie do bloku (WAV).
- **Kolejność grania (użytkownik):** po kolei – piosenka po piosence w katalogu, potem następny katalog; albo losowo. Po ostatnim katalogu: od początku (PROPOZYCJA). Losowanie: sprzętowy RNG (`hrng`, już używany w `comunication_esp32Link.cpp`). **Decyzja użytkownika 2026-12-29: losowanie całkowicie losowe, tylko ten sam plik nie może zagrać dwa razy z rzędu** (bez listy zagranych). Robione razem z klawiszami. Potrzebne szukanie pliku po indeksie globalnym w `walkAudioFiles()`. Do decyzji: „poprzedni” w trybie losowym – pamiętanie kilku ostatnich plików, żeby wrócić do faktycznie granego.
- **Komunikat o dekodowaniu (użytkownik; wzór ze starego kodu F4):** na początku pliku format, częstotliwość, bity, kanały (`Mp3Dec: 44100 Hz 16 Bit 2 Channel(s)`), potem co 100 ramek `Mp3Dec: frame %u, bitrate=%d` (przy MP3 44,1 kHz co ~2,6 s), na końcu informacja o zakończeniu. Wspólny dla wszystkich dekoderów, przez `pPrintf->feedPrintf()`. Pełna kolejka logów wstrzymuje wywołującego do 700 ms (`PRINTF_FEED_TIMEOUT_MS`) → w tasku dekodera groziłoby to przerwą w dźwięku; rozwiązać przy wdrażaniu.
- **Plik mono → oba kanały I2S (użytkownik 2026-12-26):** I2S zawsze nadaje ramkę stereo (L + R), więc przy pliku mono każdą próbkę wpisać dwa razy (L = R). Bez tego dźwięk gra 2× za szybko i za wysoko albo tylko w jednym kanale. Robić to w tasku dekodera, najpóźniej przy kopiowaniu PCM → bufor I2S (jedno miejsce, wspólne dla wszystkich dekoderów): stereo – `memcpy`, mono – pętla powielająca. Liczbę kanałów brać z dekodera / nagłówka dla każdego pliku (Helix: `nChans`), nie na stałe. N próbek mono zajmuje w buforze I2S 2× więcej miejsca. Test: plik mono i stereo, oba kanały, właściwa wysokość dźwięku.
- Pliki txt (odczyt / zapis) – na koniec, bez bufora audio.

### 9.3 Konfiguracja do zmiany / otwarte decyzje
- **I-Cache / D-Cache:** wyłączone (MPU włączone – region `RAM_DMA`); decyzja: włączamy, z obsługą wszystkich DMA → 9.8.
- **Do pomiaru:** stos taska USB `USBH_PROCESS_STACK_SIZE` 2048 B (`uxTaskGetStackHighWaterMark`), sterta FreeRTOS 128 KB (`xPortGetMinimumEverFreeHeapSize`). `USB_OTG_HS.dma_enable` = ENABLE przy `Host_FS` (wbudowany PHY FS) – do sprawdzenia; gdy pendrive nie działa → wyłączyć jako pierwsze.
- **Do dodania w kodzie (USER CODE w `sd_diskio.c`, przetrwa regenerację CubeMX):**
  - `ENABLE_SCRATCH_BUFFER` (sekcja `enableScratchBuffer`) – IDMA SDMMC wymaga wyrównanych adresów, bufory FatFs nie muszą być wyrównane. USB ma to już w `usbh_diskio.c` (`scratch`).
  - Przerwanie odczytu po wyjęciu karty: `HAL_SD_Abort` → `BSP_SD_AbortCallback` (sekcja `ErrorAbortCallbacks`) → `RW_ABORT_MSG` do `SDQueueID` – do sprawdzenia.

### 9.4 Kolejność kroków (każdy: diff → akceptacja → test)
1. Bufor odczytu + odczyt pliku (suma kontrolna), potem dekodery (9.5).
2. `countFilesInDir` / `getFilePath`.
3. Menu USB jak SD; gdy SD zagra – scalić pliki menu w `menu_radioMenu_audio_usb_sd.h/.cpp` (różnice: kolor led1, `pStorage[]`, enum, tekst logów).
4. Testy obsługi nośnika dla każdego formatu (9.9).
5. Pliki txt.

### 9.5 Formaty – życzenie użytkownika (2026-12-21): MP3, AAC, WAV + MP4/M4A, OGG, FLAC
- **MP4 / M4A – to NIE tylko lekka zmiana w AAC:** MP4 to kontener. Audio AAC jest w środku jako surowe ramki (bez nagłówków ADTS), położenie ramek opisują tabele w atomie `moov` (`stsd` – parametry, `stsz` – rozmiary ramek, `stco`/`co64` – offsety bloków, `stts` – czas → przewijanie). `moov` bywa na KOŃCU pliku → potrzebny `f_lseek` i odczyt tabel (duże pliki – tabele czytać porcjami, nie całe do RAM).
  - Dekoder bez zmian: **Helix AAC** w trybie surowych ramek (`AACSetRawBlockParams` – częstotliwość, kanały, profil z `esds`/AudioSpecificConfig), tylko wejście z demuxera zamiast ADTS.
  - Demuxer: **minimp4** (CC0, jeden nagłówek) albo własny prosty parser atomów (tylko ścieżka audio).
  - Część plików M4A to **ALAC** (bezstratny Apple) – dekoder Apple ALAC (Apache 2.0); na początek: wykryć i pominąć.
- **FLAC:** **dr_flac** (public domain / MIT-0, jeden nagłówek, stałoprzecinkowy) – najłatwiejszy z nowych. Uwaga: duży strumień (~700–1000 kbit/s) i pliki 24 bit / 96 kHz → zależy od DAC/SAI (ew. konwersja do 16 bit / zmiana częstotliwości).
- **OGG:** OGG to kontener. Zwykle **Vorbis** → **stb_vorbis** (public domain / MIT, jeden plik, float – H7 ma FPU; zużycie RAM do zmierzenia) albo **Tremor** (stałoprzecinkowy, BSD). Plik może też zawierać **Opus** (`.opus`, `.ogg`) → **libopus** + opusfile (BSD) – większy, ale realny na H7.
- **WAV – `dr_wav` zamiast własnego parsera (2026-12-26).** Sprawdzone w źródle v0.14.7 (na STM32 jeszcze niekompilowane): PCM 8 / 16 / 24 / 32 bit, float, A-law, µ-law, MS ADPCM, IMA ADPCM, Extensible, dodatkowe bloki w nagłówku. Dane pobiera przez naszą funkcję (`onRead`) → z bufora pliku; wynik 16 bit: `drwav_read_pcm_frames_s16()`. `#define DR_WAV_NO_STDIO`. Mono → stereo robimy sami.
- **Inne łatwe do dodania:** AIFF (PCM big-endian), MP1/MP2 (**minimp3**, CC0 – warstwy I/II/III; Helix MP3 tylko III). Trudne / na koniec: WMA (sekcje 4 i 8), HE-AAC v2.
- **Licencje:** minimp4, dr_flac, stb_vorbis, Tremor, libopus, ALAC, minimp3 – permissive, BEZ GPL. GPL tylko przy WMA (Rockbox / FFmpeg).
- **Kolejność:** zmieniona 2026-12-26 – patrz „Plan dekoderów” niżej (MP3 → WAV → FLAC → OGG → AAC / M4A → Opus).
- **Rozszerzenia:** docelowo `mp3`, `aac`, `wav`, `mp4`, `m4a`, `flac`, `ogg`, `oga`, `opus`, `mid`, `midi` (dziś w `audioFilesPlayerDecoder::extension` tylko `mp3`, kolejne dopisywać z każdym dekoderem – użytkownik 2026-12-29; porównanie bez rozróżniania wielkości liter). Rozszerzenie ≠ kodek (MP4 może mieć ALAC, OGG – Opus) → kodek ustalany z nagłówka pliku.
- **Wybór dekodera po danych z pliku, NIE po rozszerzeniu (decyzja użytkownika 2026-12-26).** Rozszerzenie służy tylko do skanu (które pliki liczyć – bez otwierania każdego). Przy starcie pliku: odczyt początku do bufora → rozpoznanie → dekoder; format nieznany / nieobsługiwany → log i następny plik.
  - Najpierw pominąć tag **ID3v2**: bajty 0–2 = `ID3`, rozmiar w bajtach 6–9 (po 7 bitów) + 10 B nagłówka. Tag z okładką może mieć setki KB → `f_lseek`, nie czytać całego; właściwy format sprawdzać dopiero ZA tagiem.
  - Sygnatury:

| Format | Początek danych | Co jeszcze sprawdzić |
|---|---|---|
| MP3 | `FF Ex` / `FF Fx`: 11 bitów synchronizacji = 1, pole warstwy = 01 (Layer III) | nagłówek następnej ramki w wyliczonym miejscu (sama synchronizacja bywa przypadkowa) |
| AAC (ADTS) | `FF F0` / `F1` / `F8` / `F9`: 12 bitów = 1, pole warstwy = 00 | jak wyżej – następna ramka |
| WAV | `RIFF`, od bajtu 8 `WAVE` | blok `fmt `: 1 = PCM, 0x11 = IMA ADPCM, 0x55 = MP3 w WAV, 0xFFFE = rozszerzony |
| MP4 / M4A | od bajtu 4 `ftyp` | kodek w atomie `stsd`: `mp4a` = AAC, `alac` = ALAC |
| OGG | `OggS` | pierwszy pakiet: `vorbis`, `OpusHead` albo FLAC |
| FLAC | `fLaC` | – |
| WMA (ASF) | `30 26 B2 75 8E 66 CF 11` | kodek w nagłówku strumienia (Standard / Pro / Lossless), DRM |
| MIDI | `MThd` | typ pliku (0 / 1 / 2) i liczba ścieżek w nagłówku |

  - MP3 i ADTS zaczynają się podobnie – rozróżnia je pole warstwy (2 bity), nie sam bajt `FF`.
  - Test: plik MP3 z rozszerzeniem `.wav` i `.aac` ma zagrać; plik tekstowy z rozszerzeniem `.mp3` ma zostać pominięty bez zawieszenia.

#### Plan dekoderów – tylko „swobodne” licencje (decyzja użytkownika 2026-12-26)
**Bez Rockboxa (GPL) i Helixa (RPSL)** – część kodu ma być publikowana jako `.o`, a radio może być sprzedawane (freemium). Tabela formatów, licencje i analiza WMA: `KONTEKST_MONETYZACJA_PODPIS_Ed25519.md`. Zastępuje to wcześniejsze wskazania na Helix / Rockbox w tym pliku (sekcje 4, 8, 9.2, 9.5, 9.6) – zostają jako materiał pomocniczy.
1. Wspólne dla wszystkich dekoderów: odczyt pliku (suma kontrolna porównana z komputerem). I2S, high-Z i klasa `audioFilesPlayer` – zrobione.
2. Pierwszy plik: **MP3 – `minimp3`** (CC0). Do sprawdzenia: stos taska – dekoder trzyma duży bufor roboczy na stosie (rzędu 16 KB, zmierzyć).
3. Potem: WAV (`dr_wav`) → FLAC (`dr_flac`) → OGG (`stb_vorbis` / Tremor) → AAC / M4A (FDK-AAC + `minimp4`; warunki licencji i patenty) → Opus. Reszta w miarę potrzeb.
4. WMA na końcu: tylko LGPL (FFmpeg) albo wcale.

**I2S i high-Z (sprawdzone na sprzęcie 2026-12-27: sinus 1000 / 500 Hz przy 48 kHz, przełączanie SD ↔ BT) – zostało do zrobienia:**
- **44,1 kHz:** przełączanie PLL2 (niżej) i test sinusem: lewy 441 Hz, prawy 220,5 Hz (100 i 200 próbek na okres). Kod testowy usunąć po teście, nie commitować.
- **Przed BT On** sprawdzić, że `stm32I2sPinsState == STM32_I2S_PINS_HIGH_Z` (dodatkowa ochrona).
- **`i2sOff()`:** krótka cisza (zera) przed zatrzymaniem DMA, żeby nie było trzasku.
- **Testy:** power off z włączonym I2S; reset samego STM32, gdy telefon naprawdę gra przez BT (2026-12-27 reset był przy włączonym BT, ale telefon był już rozłączony).

**Zegar I2S – PLL2** (HSE 8 MHz, M = 1, P = 8). W CubeMX ustawione 48 kHz, sprawdzone na sprzęcie (zmierzone 1000,06 Hz dla tonu 1000 Hz); 44,1 kHz tylko policzone.

| Częstotliwości plików | N | FRACN | Zegar I2S1 |
|---|---|---|---|
| 48 / 32 / 24 / 16 / 96 kHz | 49 | 1245 | 49,152 MHz |
| 44,1 / 22,05 / 88,2 kHz | 45 | 1298 | 45,1584 MHz |

- CubeMX zapisuje jedno ustawienie → N i FRACN przełącza `audioFilesPlayer` przy zmianie utworu, gdy I2S stoi.
- MCLK nie wyprowadzamy: sprawdzić, czy SCK w PCM5102 jest na masie. Sprawdzić w dokumentacji PCM5102, czy bez MCLK obsłuży 8 / 11,025 kHz i jaki BCK (32 / 64 × fs).

**Co z oferty Rockboxa jest gdzie indziej – LISTA DO WYBORU (użytkownik zdecyduje, co jeszcze dodać).** Szczegóły licencji: `KONTEKST_MONETYZACJA_PODPIS_Ed25519.md` pkt 5.

| Format | Biblioteka | Licencja | Status |
|---|---|---|---|
| MP3, MP2, MP1 | minimp3 | swobodna | w planie |
| WAV, AIFF, Wave64 | dr_wav | swobodna | w planie |
| FLAC | dr_flac | swobodna | w planie |
| OGG Vorbis | stb_vorbis / Tremor | swobodna | w planie |
| AAC, HE-AAC, M4A / MP4 | FDK-AAC + minimp4 | własna, z warunkami / swobodna | w planie |
| Opus | libopus | swobodna | w planie |
| ALAC (M4A) | Apple ALAC | swobodna | do decyzji |
| APE | Monkey's Audio SDK | swobodna | do decyzji (duże wymagania CPU) |
| WavPack | libwavpack | swobodna | do decyzji |
| Musepack | libmpcdec | swobodna | do decyzji |
| TTA | libtta | swobodna | do decyzji |
| Speex | libspeex | swobodna | do decyzji |
| MOD, XM, S3M, IT | libxmp | swobodna | do decyzji (cały plik w RAM) |
| SID | cRSID | swobodna | do decyzji (cały plik w RAM) |
| MIDI (`.mid`, `.midi`) | Sonivox EAS; zapasowo TinySoundFont + TinyMidiLoader | swobodna | wybrane przez użytkownika 2026-12-27, po MP3 i WAV |
| WMA | FFmpeg | LGPL | do decyzji na końcu |
| AC3, ATRAC3, RealAudio (Cook), Shorten, DSD | FFmpeg | LGPL | do decyzji |
| NSF, SPC, GBS, VGM, KSS, HES, AY, SAP | Game Music Emu | LGPL | do decyzji (cały plik w RAM) |
| ADX, SMAF, VOX, SGC, VTX | nie znaleziono / nie szukano dokładnie | – | – |

- **Darmowy kod = obowiązek spełnienia jego licencji w kodzie, który trafia do repo (użytkownik 2026-12-26).** W TYM SAMYM commicie co biblioteka: plik licencji i nagłówki autorów bez zmian, wiersz w wykazie licencji; przy Apache 2.0 / FDK-AAC oznaczyć zmienione pliki. Biblioteki bez spełnionej licencji nie commitować.
- Przed dodaniem każdej biblioteki: przeczytać licencję w źródle i dopisać ją w `KONTEKST_MONETYZACJA_PODPIS_Ed25519.md` pkt 4.

**Formaty z gier (SID, SPC, NSF, GBS, HES, SGC, KSS, AY, VGM, MOD, SAP) – na sam koniec.** Dekoder wymaga CAŁEGO pliku w RAM. Szacunek z tablic w źródłach (nie zmierzony): SID ~260 KB, SPC ~130–200 KB, pozostałe zwykle mniej. Krucho przy dużych MOD (> 1 MB) i VGM (do kilku MB); VGZ po rozpakowaniu jest większy niż plik – sprawdzić, jak robi to Rockbox.
- **Plik nie mieści się w RAM → nie jest odtwarzany** (log i następny plik). Bez stałego limitu rozmiaru, bo ilość wolnego RAM będzie się zmieniać z nowymi funkcjami.
- Metoda `audioFilesPlayer::allocateWholeFile(fileSize)`: (1) próba przydziału bloku na plik (`new (std::nothrow)`), (2) próba przydziału zapasu dla radia `RAM_RESERVE_FOR_RADIO` (`hwConfigFile.h`, na start 64 KB), (3) zapas zwolnić, zwrócić blok pliku. Nieudany krok 1 albo 2 → zwolnić wszystko, `nullptr`. Samo pytanie „ile wolne” nie wystarcza: pamięć może być pocięta, a inny task może ją zabrać między sprawdzeniem a przydziałem. Pamięć dekodera przydzielić wcześniej.
- Zwolnienie: koniec utworu i `DestroyInit`. Stosy tasków są na osobnej stercie FreeRTOS (128 KB) – duży plik im nie zagraża.
- Metodę dodać dopiero z pierwszym formatem z gier (bez martwego kodu).

**MIDI (użytkownik 2026-12-27) – biblioteka do użycia w zamkniętym oprogramowaniu.** Plik zawiera nuty, nie dźwięk → syntezator + bank brzmień; wynik PCM idzie do bufora I2S jak z dekodera.
- **Wybór: Sonivox EAS** (github.com/EmbeddedSynth/sonivox, Apache 2.0): wbudowane brzmienia, 16 bit, 44,1 kHz (`USE_44KHZ`) albo 22,05 kHz, domyślnie do 64 głosów (`MAX_VOICES`). Dołączyć licencję i `NOTICE`, oznaczyć zmienione pliki.
- **Zapasowo: TinySoundFont + TinyMidiLoader** (github.com/schellingb/TinySoundFont, MIT wg README): wymaga osobnego banku SF2 z WŁASNĄ licencją. GeneralUser GS odpada na start: 30,8 MB (W25Q128 ma 16 MB), a autor nie jest pewny pochodzenia wszystkich próbek.
- Odrzucone: FluidLite (LGPL 2.1), TiMidity++ (GPL).
- Plik `.mid` w całości w RAM → `allocateWholeFile()` (wyżej).
- **Do sprawdzenia przed użyciem:** budowanie Sonivox w czystym C (bez asemblera) na Cortex-M7, zużycie flash / RAM / CPU, licencja danych brzmień, wyłączenie `ZLIB_SUPPORT` i testów; nagłówki licencji w `tsf.h` / `tml.h`.

**Jedna wspólna obsługa „nie da się zagrać”** (za duży, uszkodzony, nieznany format): log i następny plik. Po jednym pełnym przejściu bez żadnego pliku do zagrania – stop i log, bez przeskakiwania w kółko. Licznik ze skanu nadal obejmuje pominięte pliki (skan patrzy na rozszerzenia).

### 9.6 Pamięć dekoderów – RAM wystarcza (także na WMA)
- Stan (`Debug/Radio_main.elf`, 2026-12-21, przed zmianą sterty): RAM AXI 1024 KB – `.bss` ~76 KB (w tym sterta 64 KB; po zmianie na 128 KB ~140 KB) → wolne ~880 KB; RAM_CD 128 KB nieużywany; DTCM 128 KB, ITCM 64 KB; Flash ~184 KB / 2048 KB.
- Szacunek (nie zmierzony): WMA Standard ~100–150 KB RAM + 50–100 KB kodu; WMA Pro ~200–300 KB. Ograniczeniem WMA jest GPL i praca przy przeniesieniu (ASF + `codec_api`), DRM, brak WMA Lossless – nie pamięć ani CPU (Rockbox dekoduje WMA na ARM7/ColdFire ~75–100 MHz).
- **Decyzja: jeden wspólny obszar pamięci dla dekoderów (arena) w `audioFilesPlayer`:**
  - przydzielany RAZ w konstruktorze `audioFilesPlayer` (wejście do menu USB / SD), zwalniany w destruktorze;
  - między utworami / przy zmianie formatu tylko „cofnięcie wskaźnika” na początek (bez free → brak fragmentacji); w środku prosty przydział przesuwanym wskaźnikiem;
  - w arenie tylko pamięć robocza dekodera i PCM (z cache); bufor odczytu pliku i bufor DMA I2S – stałe, w regionie `RAM_DMA` bez cache (decyzja 2026-12-25, 9.8);
  - rozmiar = największy używany dekoder (pomiar) + PCM; na start ok. 64 KB dla MP3 / AAC (szacunek), dla WMA zwiększyć później jedną stałą; naraz działa tylko jeden dekoder, więc wymagania się nie sumują;
  - podpięcie bibliotek: dr_flac – `drflac_allocation_callbacks`, stb_vorbis – `stb_vorbis_alloc`, libopus – `opus_decoder_get_size()` + init w naszej pamięci, minimp3 – struktura bez alokacji, Helix – wewnętrzny `malloc` (`SimpleBufferAlloc` – sprawdzić) przekierować na arenę.
  - Sterta: arena przez `new (std::nothrow)` → sterta newlib (od końca `.bss` do `_estack - _Min_Stack_Size`, `sysmem.c` – reszta RAM AXI, ~880 KB; chroniona `__malloc_lock` w `tasksFunctions.cpp`), NIE sterta FreeRTOS (`heap_4`, 128 KB – `pvPortMalloc`). Gdy przydział się nie uda → odtwarzacz nie startuje, zgłasza błąd (bez zawieszenia).
  - **Cykl życia i brak wycieków:** `Init` – `new audioFilesPlayer(nośnik)` tylko gdy `pPlayer == nullptr`; `ReturnInit` – nie tworzy; `DestroyInit` – (1) zatrzymanie i usunięcie taska dekodera, (2) stop DMA SAI, (3) piny I2S high-Z, (4) `delete pPlayer; pPlayer = nullptr` (destruktor – jedno zwolnienie areny). Kolejność obowiązkowa: zwolnienie bufora przed stopem DMA / dekodera = odczyt zwolnionej pamięci. Między utworami tylko cofnięcie wskaźnika areny (bez free). Power off – `radioPowerOff` woła `DestroyInit` (jest w kodzie; test z włączonym I2S – 9.5). Wyjęcie nośnika w czasie gry – tylko stop, bufor zostaje do wyjścia z menu.
  - **Życzenie użytkownika 2026-12-26:** nic nie zostaje w pamięci poza menu USB / SD – klasa, arena (dekoder + PCM), taski dekodera i semafory powstają w `Init`, znikają w `DestroyInit`. Wyjątek: bufor pliku i bufor I2S stałe w `RAM_DMA` (region i tak wydzielony ze sterty, więc zwolnienie nic nie daje); `Init` je zeruje. Przed zwolnieniem pamięci poczekać, aż skończą się odczyt i dekoder. Test: wolna sterta przed i po wielu wejściach / wyjściach z menu.
  - To rozstrzyga też decyzję z 9.3: bufor audio w odtwarzaczu (nie w `fatfsMedia`).

### 9.7 Sprzęt SD / USB – do sprawdzenia i poprawki (analiza schematu 08 All_togother, 2026-12-21)
- **Gdy firmware nie startuje** (albo startuje dopiero po NRST): najpierw kwarc HSE 8 MHz (X1, SYSCLK z PLL ← HSE) – kondensatory X1 (20 pF), połączenie z PH0/PH1 (zworka J3?), czy `HAL_RCC_OscConfig` nie kończy się `Error_Handler` (debugger). Na płytce testowej startuje (2026-12-22).
- **Kolejność diagnozy, gdy USB nie wykrywa pendrive'a** (USB wcześniej nigdy nie było uruchamiane): (1) zegar USB – w CubeMX teraz HSI48; w trybie HOST CRS nie dostraja HSI48 (synchronizacja do SOF działa tylko w trybie device) → przestawić zegar USB na PLL (np. PLL3Q = 48 MHz) z HSE; (2) kwarc X1 – jak wyżej; (3) `USB_OTG_HS.dma_enable` → DISABLE; (4) R12/R13 22 Ω szeregowo na D+/D− – wbudowany PHY FS ich nie wymaga (ew. 0 Ω).
- **Kolejność diagnozy, gdy SDIO nie działa:** (1) **wylutować obecne diody TVS D6–D11 (ESD5Z5.0T1G)** z linii SD – 80 pF na linię łamie specyfikację SD (~40 pF łącznie na linię); test bez ochrony, potem wlutować zamiennik (niżej); (2) wylutować rezystor podciągający na SDIO_CLK; (3) na koniec sprawdzić, czy rezystory podciągające z PCB (R25–R29, R31, 10–47k) są potrzebne, czy wystarczą wewnętrzne STM32 (~40 kΩ – mieszczą się w 10–90 kΩ wymaganych przez SD, ale działają dopiero po konfiguracji pinów; rekomendacja: zewnętrzne na CMD/D0–D3 zostawić, CLK bez rezystora, w CubeMX bez wewnętrznych).
- **Diody TVS – obecnie ESD5Z5.0T1G (onsemi):** 80 pF, ograniczanie 18,6 V @ 9,4 A – za duża pojemność na linie danych, słaba ochrona pinów 3,3 V. Na VBUS może zostać.
  - Niezgodność w schemacie: symbol `Diode:ESD9B3.3ST5G` (dwukierunkowa 3,3 V, SOD-923) vs wartość / footprint ESD5Z5.0T1G (jednokierunkowa 5 V, SOD-523) → sprawdzić na PCB orientację (katoda na linii, anoda na GND).
  - **Zamiennik – jeden typ wszędzie: USBLC6-4SC6** (ST, SOT-23-6, 4 linie, ~3–4 pF, 5 V):
    - USB: 1 szt. – D+, D− (2 linie wolne), pin 5 (VBUS) → +5V gniazda, pin 2 → GND.
    - SD: 2 szt. – (CLK, CMD, D0, D1) + (D2, D3), pin 5 → **+3V3** (zasilanie karty, NIE +5V), pin 2 → GND.
    - Numery pinów podane z pamięci – sprawdzić w karcie katalogowej ST przed zmianą PCB.
  - Alternatywa SD: EMIF06-MSD02N16 (ST, 6 linii, filtr EMI + ESD, dedykowany microSD, QFN 3,5 × 1,2 mm – trudny do lutowania ręcznie, dostępność do sprawdzenia). Alternatywa USB: USBLC6-2SC6 (2 linie + VBUS).
- Zmiany w plikach KiCad – tylko przez użytkownika.

### 9.8 Cache + MPU dla wszystkich DMA (życzenie użytkownika 2026-12-25)
**Cel:** cały tor danych ma korzystać z cache: I2C (ESP32), odczyt plików z SD (SDIO) i USB, kopiowanie zdekodowanego audio do bufora I2S, wysyłanie I2S na szynę. Wymaga konfiguracji MPU.

**Zasada:** DMA omija cache procesora, więc sam transfer nie przyspieszy. Zyskuje CPU: dekodowanie, kopiowanie, FatFs. Bez MPU (albo clean / invalidate) po włączeniu D-Cache CPU i DMA widzą różne dane. Dlatego: **bufory DMA w regionie MPU bez cache, cała reszta RAM z cache.**

**Stan w kodzie (2026-12-27):** I-Cache i D-Cache wyłączone, MPU włączone (jeden region, `RAM_DMA`); DMA mają I2C1 (DMA1 Stream0 / 1), I2S1 TX (DMA1 Stream2, kołowe; bufora jeszcze nie ma), SDMMC1 (własne IDMA) i USB HS (własne DMA). RAM AXI `0x24000000`, 1024 KB.

| Tor | Bufor dziś | Docelowo (propozycja) |
|---|---|---|
| I2C1 RX / TX | `i2cDmaBuffer` 32 B w `RAM_DMA`, wspólny dla TX i RX (mutex szyny) | jak dziś; `pData` zostaje na stercie, kopiowanie w `i2cMaster` |
| SD / USB → bufor odczytu | brak odtwarzacza; `f_read` pełnych sektorów = DMA prosto do bufora wywołującego | stały bufor 32 KB w `RAM_DMA` bez cache; wariant z cache + invalidate tylko, gdy pomiar pokaże zysk |
| SD / USB – FatFs | sektor w obiektach `FATFS` / `FIL` (też cel DMA), `scratch` | **zrobione 2026-12-29 (11b, 11c):** `fileSystemMemory`, `audioFileMemory` (`device_fatfs.cpp`) i `scratch` w `RAM_DMA`; `SDFatFS` / `USBHFatFS` z CubeMX nieużywane |
| USB HS | bufory klasy MSC z `USBH_malloc` = `malloc`, uchwyt `hUSB_Host` | **zrobione 2026-12-29 (11c):** `usbhMscMemory`, `hUsbHostHS` w `RAM_DMA`; wariant awaryjny: `dma_enable = DISABLE` (CPU czyta FIFO) |
| Dekoder → bufor I2S | brak | PCM dekodera z cache, bufor I2S bez cache; kopiuje CPU (`memcpy` / mono → stereo) |
| I2S → szyna | DMA skonfigurowane, brak bufora | DMA kołowe (połowa / koniec) z bufora bez cache |

**Region MPU `RAM_DMA`** (64 KB, `0x240F0000`) jest w kodzie: `MPU_Config()`, `STM32H7A3RITX_FLASH.ld`. Rozmiar regionu MPU = potęga 2, adres wyrównany do rozmiaru.

**Podział `RAM_DMA` (decyzja użytkownika 2026-12-25), razem ok. 54 KB z 64 KB:** odczyt pliku 32 KB, I2S 16 KB (2 połówki po 8 KB, ~93 ms przy 44,1 kHz), I2C 32 B, FatFs (`SDFatFS`, `USBHFatFS`, `FIL`, `scratch` SD / USB) ~3 KB, USB ~2 KB (szacunek). Zasada: tylko to, czego dotyka DMA – `pData` kolejek I2C i pamięć dekodera NIE. Bufor: makro `DMA_NOCACHE` (`hwConfigFile.h`). Brak miejsca = błąd linkera → region 128 KB od `0x240E0000` (`.ld` i CubeMX). Bufory audio dodać razem z `audioFilesPlayer`.

**Pułapki:**
- Sekcja NOLOAD nie jest zerowana przy starcie → zerować jawnie przed użyciem.
- DTCM się nie nadaje: DMA1 / 2 i IDMA SDMMC nie mają do niego dostępu.
- Clean / invalidate działa na liniach 32 B: bufor z cache musi mieć adres i rozmiar wyrównane do 32 B, inaczej invalidate niszczy sąsiednie zmienne. Dlatego nie robić tego na ramkach `pData` ze sterty.
- `sd_diskio.c` przy `ENABLE_SD_DMA_CACHE_MAINTENANCE` wyrównuje tylko adres początku w dół – ten sam problem przy niewyrównanym buforze.
- Skrócenie `RAM` zmniejsza stertę newlib o 64 KB (wolne było ~880 KB, 9.6).

**Kolejność (każdy krok: diff → akceptacja → test na sprzęcie):**
1. I-Cache (bez ryzyka dla DMA) → test całego radia.
2. Przeniesienie buforów: FatFs / SD, USB, potem I2S (razem z `audioFilesPlayer`).
3. D-Cache włączamy **dopiero, gdy wszystkie używane DMA są obsłużone** → test: I2C z ESP32 (BT, diody, silnik, wyłączanie), SD (skan, suma kontrolna pliku), granie; USB, gdy będzie przewód.
4. Pomiar czasu dekodowania z cache i bez (licznik DWT CYCCNT).

CubeMX: Cortex_M7 → CPU ICache / DCache oraz region MPU ustawia użytkownik.

### 9.9 Testy obsługi nośnika dla KAŻDEGO formatu – po napisaniu dekoderów (użytkownik 2026-12-27)
**Przebieg przy błędzie odczytu (także wyjęcie nośnika w czasie grania) – tak ma działać kod:**
1. Funkcja czytająca sprawdza wynik `lockIo()` i `f_read()`. Przy błędzie **NIE przekazuje danych do dekodowania – nie ustawia flagi / semafora „połowa pełna”**; także wtedy, gdy część bajtów została odczytana.
2. Bufor dekodowania (PCM) jest zerowany.
3. Na I2S idą zera: zerowany jest też cały bufor I2S, żeby kołowe DMA nie powtarzało ostatniego fragmentu dźwięku.
4. Odtwarzanie tego pliku jest zatrzymywane: dekoder zakończony, plik zamknięty, potem stop DMA i piny I2S w high-Z (`i2sOff()`).
5. **Dane do wznowienia pliku od danego miejsca (`resume`: ścieżka, `fileOffset`, `fileSize`) są zerowane** – po ponownym włożeniu granie od początku, nie od starego miejsca.
   - Dotyczy każdego wyjęcia, także gdy gra inne źródło; w NVS punkt też nie może zostać (decyzja użytkownika 2026-12-29, 9.2 A).
- Koniec pliku to nie błąd: `f_read` = `FR_OK` i mniej bajtów niż zamówiono → dane do końca zdekodować, potem następny plik.
- Kolejność jak w 9.6: bufory zwalniać dopiero po zatrzymaniu odczytu, dekodera i DMA.

**Testy – osobno dla każdego formatu** (pliki na karcie testowej: 9.0; najpierw SD, potem USB):

| Test | Oczekiwany wynik |
|---|---|
| Wyjęcie nośnika w trakcie grania | od razu cisza, bez powtarzania fragmentu i głośnego trzasku; log błędu; `no media`; led3 „brak nośnika”; piny I2S w high-Z |
| Ponowne włożenie | montowanie i skan od nowa, plik gra od początku |
| Wyjęcie na początku pliku (nagłówek, tag ID3, tabele MP4), w środku i tuż przed końcem | jak wyżej, bez zawieszenia |
| Wyjęcie podczas przewijania i podczas pauzy | jak wyżej |
| Szybkie wyjęcie i włożenie, kilkanaście razy | radio działa, pamięć nie ubywa (wolna sterta przed i po) |
| Wyjęcie, potem przejście na BT i z powrotem | BT gra, SD wraca po włożeniu karty |
| Plik uszkodzony lub ucięty | log i następny plik; nośnik NIE przechodzi w `ERROR` |

- Błąd `f_read` bez wyjmowania karty sprawdzić także wstrzyknięciem przez debugger (bez kodu testowego).
- Dźwięk sprawdzać mikrofonem i słuchem, high-Z w rejestrze `GPIOA MODER` (PA4 / PA5 / PA7 = `11`).
