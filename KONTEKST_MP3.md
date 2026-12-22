# KONTEKST: Mustang Radio – odtwarzacz plików audio (MP3 / AAC / MP4 / WAV / WMA / FLAC …) – „jukebox”

> Utworzony 2026-12-13 na prośbę użytkownika. Stan: **POMYSŁ / ROZPOZNANIE – nic nie zaimplementowane**.
> Zasady pracy jak w `KONTEKST_I2C.md`, sekcja 0 (małe kroki, diff → akceptacja → zmiana, test na sprzęcie).

## 1. Cel
Programowe dekodowanie plików audio z nośnika (źródła w menu STM32: **USB**, **SD**) i odtwarzanie przez wspólną szynę I2S → DAC → TDA741x. Formaty: **MP3, AAC (ADTS), MP4/M4A (AAC, ew. ALAC), WAV (PCM, ew. ADPCM), WMA, FLAC**, opcjonalnie OGG Vorbis / Opus. Funkcje odtwarzacza („jukebox”): przeglądanie katalogów, lista odtwarzania, następny / poprzedni, losowo / powtarzanie, wznowienie od miejsca zatrzymania (NVS), tagi (ID3, MP4) na wyświetlaczu.

**Do wyjaśnienia z użytkownikiem:** „jucebox” = **jukebox** (funkcja odtwarzacza jak wyżej)? JUCE (framework audio C++) jest na komputery, nie na mikrokontrolery – nie pasuje. Inspiracją może być **Rockbox** (otwarty firmware odtwarzaczy, zaczynał od Archos *Jukebox*) – ma dekodery stałoprzecinkowe dla wielu formatów (MP3, AAC, WMA, FLAC, Vorbis, Opus, ALAC…), licencja GPL.

## 2. Stan sprzętu / firmware (2026-12-13)
- STM32H7A3 (Cortex-M7 280 MHz, FPU podwójnej precyzji, ~1,4 MB RAM) – w `Radio_main.ioc` skonfigurowane tylko: DMA, FreeRTOS, I2C1, RNG, USART1. **Brak SDMMC, USB Host, SAI/I2S, FatFS** – do dodania.
- ESP32 (BT A2DP) już nadaje po **wspólnej szynie I2S → DAC**; przy innym źródle ESP32 musi trzymać piny I2S w high-Z (opis klasy `bt_audio_sink`, `bt_audio.h` – „HIGH-Z”; dawniej `KONTEKST_BLUETOOTH.md`, 1.0 / 1.2) – odtwarzacz plików musi się w to wpasować (przełączanie źródła I2S przez STM32).
- **Do ustalenia ze schematu:** gdzie fizycznie podłączone gniazdo SD i USB (STM32 czy ESP32?), czy STM32 ma wyjście I2S/SAI na tę samą szynę do DAC, jaki DAC / jakie częstotliwości próbkowania obsługuje (44,1 / 48 / 96 kHz, 16 / 24 bit), MCLK.

## 3. Gdzie dekodować
- **Rekomendacja: STM32H7** – nośniki są w menu STM32, ma dużo RAM i szybki rdzeń; ESP32 jest zajęty BT (A2DP) i ma mało RAM.
- Alternatywa: ESP32 (arduino-audio-tools ma gotowe dekodery: Helix MP3/AAC, FLAC, WAV…) – tylko jeśli nośnik siedzi przy ESP32; konflikt z BT (nie oba naraz).

## 4. Biblioteki – kandydaci (do weryfikacji licencji i wydajności przed wyborem)
| Format | Kandydaci | Licencja | Uwagi |
|---|---|---|---|
| MP3 | **minimp3** (float, jeden nagłówek) / **Helix MP3** (stałoprzecinkowy) / libmad / ST X-CUBE-AUDIO | CC0 / RPSL-RCSL / GPL / licencja ST | patenty MP3 wygasły |
| AAC (ADTS) | **Helix AAC** (LC, HE-AAC) / FAAD2 / fdk-aac | RPSL / GPL / licencja Fraunhofer (ograniczenia) | HE-AAC (SBR) potrzebuje więcej RAM |
| MP4 / M4A (kontener) | **minimp4** (demuxer) + dekoder AAC / ALAC (Apple, Apache 2.0) | CC0 / Apache | kontener ≠ kodek: najpierw demuxer |
| WAV | własny parser nagłówka RIFF (PCM), ew. IMA-ADPCM | – | najprostszy, dobry na pierwszy krok |
| FLAC | **dr_flac** / libFLAC | public domain / BSD | bezstratny, większy strumień z nośnika |
| WMA | Rockbox `libwma` (WMA Standard) + `libwmapro` (WMA Pro, wg wiki Rockbox) – stałoprzecinkowe, z FFmpeg / FFmpeg `wmadec` | GPL / LGPL | WMA Lossless – brak potwierdzenia w Rockbox; pliki z DRM – nie da się żadnym otwartym dekoderem; najwięcej pracy przy przeniesieniu (nie: „nie da się”) |
| OGG Vorbis / Opus (opcja) | stb_vorbis / Tremor; libopus | public domain / BSD; BSD | |

**Licencje:** GPL (Rockbox, libmad, FAAD2) wymusza GPL dla całego firmware – istotne, jeśli urządzenie ma być sprzedawane / zamknięte. Do decyzji użytkownika.

## 5. Architektura (szkic)
Nośnik (SDMMC / USB MSC Host) → FatFS (długie nazwy, UTF-8) → rozpoznanie formatu (rozszerzenie + nagłówek) → demuxer (MP4 / OGG / RIFF / ID3-skip) → dekoder → PCM (bufor kołowy w RAM) → ewentualna zmiana częstotliwości / głośności programowej → SAI/I2S z DMA (podwójny bufor, przerwanie połowy / końca) → DAC.
- Osobny task dekodera (priorytet nad UI), task odczytu nośnika z buforem (nośnik bywa wolny / z przerwami), interfejs do menu (play / pauza / następny / poprzedni / przewijanie, czas, tagi).
- Wspólny interfejs dekodera (np. klasa bazowa: `open`, `decode(frame)`, `seek`, `info`) – kolejne formaty jako klasy pochodne.
- Przełączanie źródła I2S: STM32 nadaje tylko, gdy ESP32 jest w high-Z (protokół z łączem STM32 ↔ ESP32 – do zaprojektowania razem z wątkiem BT).
- **WYMAGANIE BEZWZGLĘDNE – piny I2S/SAI STM32 w high-Z poza odtwarzaniem** (analogicznie do ESP32 / BT: `bt_audio_sink::i2sHighImpedanceEnabled()`, konstruktor → high-Z, `btAudioDeviceOn()` → zdjęcie high-Z, `btAudioDeviceOff()` → high-Z):
  1. **Start STM32** – na samym początku firmware (jak najwcześniej po resecie, przed startem tasków) piny I2S/SAI ustawione w high-Z (wejście bez podciągania / analog), SAI nie inicjalizowane. Szyna I2S wolna dla ESP32.
  2. **Początek odtwarzania** (init źródła USB / SD card) – dopiero wtedy zdjęcie high-Z: konfiguracja pinów w funkcję alternatywną SAI/I2S + init SAI + DMA; tylko gdy ESP32 jest w high-Z (`highZenabled`).
  3. **Koniec odtwarzania** (destroy / deinit źródła USB / SD) – stop DMA, deinit SAI, piny I2S znów w high-Z.
  - Każda ścieżka wyjścia (stop, zmiana źródła, błąd nośnika, wyjęcie karty / pendrive'a, power off) musi kończyć się high-Z.

## 6. Proponowana kolejność (małe kroki, każdy z testem)
1. Ustalenia sprzętowe (sekcja 2) i wybór licencji (sekcja 4).
2. SAI/I2S + DMA na STM32: odtworzenie tonu testowego (sinus) – sprawdzenie toru do DAC i przełączania źródła I2S z ESP32.
3. SD (SDMMC) + FatFS → **WAV** (PCM) – pierwszy pełny tor plik → dźwięk.
4. MP3 → AAC/ADTS → MP4/M4A → FLAC → WMA (na końcu, opcjonalnie).
5. Funkcje „jukebox”: przeglądanie, listy, losowo / powtarzanie, wznowienie (NVS – `KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md`), tagi na wyświetlaczu.
6. USB Host (MSC) jako drugi nośnik.

## 7. Pytania otwarte
- **led3 (dioda statusu) – SD / USB: „Media In” (nośnik włożony), do zrobienia przy tym wątku** (przeniesione z zamkniętego kontekstu BT 2026-12-16): ciało `radioMenu<Urządzenie>_Led3Refresh()` jest puste – wzorzec jak w BT (`radioMenuAudioBluetooth_Led3Refresh`, `menu_radioMenu_audio_bluetooth.cpp`): funkcja liczy kolor ze stanu urządzenia (`setLedErrorBlinking(MEDIA_CONNECTED / MEDIA_NOT_CONNECTED)` + `sendDataToI2cTransmitQueueLeds()`), wiązana w `ReturnInit` klawiszem wirtualnym `LED3REFRESH_VIRTUAL_KEYBOARD`; przy zmianie stanu wykrywający woła `parserFunction::led3RefreshToRadioMenu()` (nie wołać funkcji led3 bezpośrednio). led3 pokazuje stan TYLKO bieżącego urządzenia.
- „jucebox” – przyjęto: **jukebox** = funkcje odtwarzacza; wzór / źródło dekoderów: **Rockbox** (sekcja 8).
- Gdzie są gniazda SD / USB i czy STM32 ma I2S/SAI do DAC (schemat)?
- Licencja firmware (do użytku własnego czy sprzedaż) → wybór bibliotek (GPL vs permissive).
- Priorytet formatów (czy WMA naprawdę potrzebne).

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
2. STM32: SAI + DMA + sinus (bez dekodera).
3. STM32: FatFS + WAV (klasa `audioDecoder` dla WAV).
4. STM32: pierwszy kodek Rockbox (MP3 – `libmad` / `mpa.c`), potem WMA (`libwma`), AAC, FLAC.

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

## 9. FatFs / nośniki USB i SD – fundament odtwarzacza (plan 2026-12-21; stan wdrożenia w 9.0)

> Kolejność: najpierw FatFs i nośniki, potem I2S/dekodery. Pliki: `device_fatfs.h/.cpp` (STM32).

### 9.0 ZACZĄĆ OD TEGO – następna sesja (stan 2026-12-22)

> **STAN TESTÓW HW 2026-12-22 (wieczór)** – ESP32 i STM32 wgrane z bieżącego kodu (`9cfc6a97`), weryfikacja OK. STM32: build Debug z **GNU++17** z kopii projektu (to samo ustawienie co potem w repo). Klawisze i stany nośników wstrzykiwane debuggerem (gdb), nie fizycznie.
> - **OK:** pkt 2 (19 pozycji: enumy + nazwy; pętla VOL po 7 audio, pętla EQU po 11 peryferiach, powrót: długie EQ / VOL / timeout); pkt 3 – sam guard led3 (zgłoszenie USB / SD na BT pominięte, USB na USB przechodzi); pkt 5 (`pStorage[0]` / `[1]` ≠ nullptr od startu); `clearData()` zeruje `totalAudioFiles`. Łącze UP, bez braków keep-alive (~75 s; KEEPALIVE celowo bez logu).
> - **DO ZROBIENIA RAZEM Z UŻYTKOWNIKIEM PO JEGO POWROCIE (przypomnieć na początku sesji):**
>   1. telefon BT: połącz → led3 zielony ciągły, rozłącz → miga czerwony/zielony; po przełączeniu VOL na BT dioda od razu wg stanu (pkt 3);
>   2. prawdziwy pendrive i karta SD: włożenie / wyjęcie → logi „USB: …” / „SD: …”, `state` NO_MEDIA ↔ INSERTED (pkt 4, 6);
>   3. fizyczne klawisze VOL / EQU (krótkie, długie EQ).
> - **BUILD STM32 (pkt 1) – NAPRAWIONE 2026-12-22, GNU++17 w `.cproject`:** było `undefined reference to fatfsMedia::supportedAudioFiles::extension` – `0ea6bb0d` usunął definicję z `.cpp` (zakłada C++17: `static constexpr` = inline), a projekt ma domyślne `gnu++14`. Poprawka: opcja „Language standard” = GNU++17 (`...cpp.compiler.option.languagestandard.value.gnupp17`) w `Radio_main/.cproject`, Debug + Release (w CubeIDE: Properties → C/C++ Build → Settings → MCU G++ Compiler → General; CubeMX tego nie ma). Na kopii Debug i Release budują się bez błędów. **WDROŻONE** – build Debug z repo w CubeIDE (headless) bez błędów.
> - Pułapka: breakpoint na `return` guarda `pStorage == nullptr` (pkt 5) gdb przesuwa na koniec funkcji (linia 114) – zatrzymuje się ZAWSZE; sprawdzać wartość `pStorage[]`, nie trafienie pułapki.
>
> **Lista testów (opis punktów; stan – wyżej), przed jakimkolwiek nowym kodem.** Zmiany z 2026-12-22 (commity `67cf1daf` … ostatni na `praca_nad_usb`) – punkty:
> 1. **Build Project w CubeIDE** – nowy plik `menu_radioDeviceEnumToName.cpp` musi wejść do buildu. Znany wcześniejszy problem: `device_StepperOptoPowerOFF.cpp:48` `assert` bez `<assert.h>` (poza CubeIDE błąd, w CubeIDE prawdopodobnie przechodzi).
> 2. **Enumy i nazwy (pName) w logach UART:** przy starcie `FM (enum: 1000): menuItem had been created.` … `Aux (enum: 1006)`, peryferia `Antena (enum: 2000)` … `Tip calibration Right (enum: 2010)`, `MainMenu:  (enum: 65535)`; „Middle” (nie „Midle”). Start: `Audio: Bluetooth (enum: 1003): is current device.` (`switchToAudioDevice(4, true)` – 4 = Bluetooth, wartość testowa). VOL: `Exit from Audio inMenuNodeIndex 4: Bluetooth (enum: 1003)` / `Enter to Audio inMenuNodeIndex 5: USB (enum: 1004)`; EQU: `Enter to Periphery inMenuNodeIndex …`. Brak `assert` / logu „radioDeviceEnumToName: invalid device …”. Przełączanie klawiszami jak przed zmianą. Debugger: `mI_Device` = `enumVal` (nazwa stałej) + `pName` (adres + tekst).
> 3. **Guard led3:** na Bluetooth połącz telefon – zielony ciągły, rozłącz – miga czerwony/zielony; po przełączeniu VOL na BT dioda od razu wg stanu połączenia. Pominięcie zgłoszenia NIE jest widoczne na diodzie (funkcje led3 FM/USB/SD/… są puste) – sprawdzać breakpointem na `return` guarda w `led3RefreshToRadioMenu` (`comunication_esp32i2cComunicationDriver.cpp`): np. na BT włóż / wyjmij pendrive lub kartę SD → zatrzymanie na `return` (sender USB/SD ≠ bieżący BT). Gdy led3 jakiegoś urządzenia nigdy się nie odświeża – sprawdzić enum w jego `ReturnInit`.
> 4. **Detekcja USB / SD – JEST wdrożona (krok 1, bez montowania i skanu)** (`mediaDetectTask`): log zmiany stanu `"<USB|SD>: <stan>"` przy włożeniu / wyjęciu pendrive'a i karty SD („USB: inserted / no media”, „SD: …”). Firmware nie startuje → kwarc (9.7).
> 5. **Kolejność startu (wariant C guarda):** radio startuje normalnie (konstruktory `usbMedia` / `sdCardMedia` przeniesione PRZED `radioMenu` w `initTaskFunctions()` – brak HardFault, brak zawieszenia przy starcie). Breakpoint na `return` guarda `pStorage == nullptr` w `radioMenuAudioUsb_Led3Refresh` / `radioMenuAudioSd_Led3Refresh` – po przełączeniu VOL na USB / SD NIE może się zatrzymać (przy obecnej kolejności guard nie działa). W debuggerze `radioStruct.audioDevices.mp3Player.pStorage[0]` / `[1]` ≠ nullptr od początku pracy menu.
> 6. **Struktury nośnika w debuggerze (podgląd):** `pStorage[x]->state` zmienia się NO_MEDIA ↔ INSERTED przy włożeniu / wyjęciu; po wyjęciu `audioFiles.totalAudioDirs / totalAudioFiles` = 0, `resume` wyzerowany, `label` pusty (`clearData()`). `audioFiles.extension` = "mp3","aac","wav".
>
> **Czego NIE sprawdzisz (jeszcze nie ma – zachowanie OCZEKIWANE, nie błąd):** montowanie (`f_mount`), `label` / `serialNumber` (zawsze puste / 0), skan i liczniki (zawsze 0), punkt wznowienia (nikt nie wypełnia), NVS (grupa I2C NVS nieobsługiwana), odtwarzanie. **Led3 na USB / SD: dioda ZGASZONA** (ReturnInit czyści diody, funkcja led3 USB/SD ma tylko guard – kolor wg `isAudioReady()` to następny krok); led3 na FM/DAB/AM/Aux/peryferiach też bez koloru (puste funkcje). Jedyna dioda led3 z kolorem: Bluetooth.
>
> **PO POMYŚLNYCH TESTACH – PIERWSZY KROK KODU W DOMU (decyzja użytkownika 2026-12-22): `isAudioReady()` + kolor led3 USB / SD.** Diff pokazany w czacie, NIE wdrożony – pokazać ponownie i czekać na akceptację:
> - `device_fatfs.h`, `struct storageMedia`: `bool isAudioReady(void) const { return (state == MEDIA_STATE_SCANNED) && (audioFiles.totalAudioFiles > 0); }` (krótki komentarz; pełna dokumentacja w `device_fatfs.cpp`, sekcja funkcji zdefiniowanych w .h – zasada użytkownika).
> - `radioMenuAudioUsb_Led3Refresh` / `radioMenuAudioSd_Led3Refresh` (po guardzie `nullptr`, zamiast zakomentowanego wzoru): `if (pMedia->isAudioReady()) setLedErrorBlinking(MEDIA_CONNECTED); else setLedErrorBlinking(MEDIA_NOT_CONNECTED);` + `sendDataToI2cTransmitQueueLeds()` z logiem błędu „USB/SD Led3Refresh: LED send error (I2C TX queue full)”. UWAGA: NIE operator `?:` – `MEDIA_CONNECTED` / `MEDIA_NOT_CONNECTED` to makra z DWOMA argumentami (`COLOR_x, COLOR_y`), w `?:` przecinek zepsułby wyrażenie – tylko `if / else`. Dokumentacja funkcji: poprawić „tylko przy zmianie” (nieprawda) i „Na razie nic nie wykonuje”.
> - Test po wdrożeniu: na USB / SD led3 MIGA czerwony/zielony (MEDIA_NOT_CONNECTED – skanu jeszcze nie ma, więc zawsze „niegotowy”), z pendrive'em i bez. Zielony ciągły dopiero po zaimplementowaniu montowania + skanu.
> - Następny krok po nim: `mediaDetectTask` – led3 tylko przy zmianie `isAudioReady()` (pamięć poprzedniej wartości na nośnik) zamiast przy każdej zmianie stanu.

#### Zrobione 2026-12-22 – mapa do debugowania (pliki w `02_Firmware/02_STM32/Radio_main/Core/{Inc,Src}/SileliS_code/`)
- **Wykrywanie nośników (krok 1):** `fatfsMedia` / `usbMedia` / `sdCardMedia` (`device_fatfs.h/.cpp`; `detectChange()`, `clearData()`, `reportIoError()`), `mediaDetectTask` co `MEDIA_DETECT_PERIOD_MS` 250 ms (`tasksFunctions.cpp`), podgląd `radioStruct.audioDevices.mp3Player.pStorage[]` / `pSupportedFiles`. Bez montowania.
- **Enum urządzeń:** `menu_radioDeviceEnumToName.h/.cpp`, klasa `radioDeviceEnumToName` (tylko statyczne, konstruktor `= delete`). `enum radioDevice_t : uint16_t`: `NONE = 0` (brak / błąd), SETUP 1–999, AUDIO od 1000 (FM…AUX), PERIPHERY od 2000 (ANTENA…TIP_CAL_RIGHT), `RADIO_DEVICE_MAIN_MENU_ROOT = UINT16_MAX` (ostatni, poza grupami); `_FIRST` / `_END` (pierwsza wolna) – znaczniki, nie urządzenia. `constexpr isSetup / isAudio / isPeriphery / isMenuRoot / isDevice / getGroupName`. `struct radioDeviceNameEnum_t { enumVal; pName; }` (8 B, przez wartość). `getDeviceEnumAndName(radioDevice_t)` – switch BEZ `default` + `#pragma GCC diagnostic error "-Wswitch"` → nowe urządzenie bez `case` = błąd kompilacji; znaczniki / wartości spoza enuma → `feedPrintf` + `assert(0)` + `{device, "?"}`. `static_assert` zakresów (w klasie) i ROOT (za klasą – w klasie constexpr w static_assert = „non-constant condition”).
- **Węzeł menu:** `menuItem::mI_Device` (`radioDeviceNameEnum_t`; `.pName` – logi, `.enumVal` – tożsamość), jedyny konstruktor `menuItem(radioDeviceNameEnum_t)`. `myList`: konstruktor / `addAtEnd` / `addAtBeginning` przyjmują strukturę, `getCurrentDeviceEnumAndName() const` (pusta lista → `{NONE, "no node"}`). `menu_radioMenu.cpp`: 19 węzłów przez `rdev::getDeviceEnumAndName(...)` (`using rdev = radioDeviceEnumToName;`).
- **Pozycja ≠ urządzenie:** `inMenuNodeIndex` (`uint8_t`, od 1, kolejność `addAtEnd`) = POZYCJA w menu: `radioMenu::switchToAudioDevice(inMenuNodeIndex, bool)`, `getCurrentInMenuNodeIndex()`, `radioMegaStruct::audioDevices.inMenuNodeIndex` (nieużywane); w `myList` stare nazwy (`index`, `moveToIndex`, `getCurrentNodeIndex`) – klasy `myList` w tym zakresie NIE ruszamy. Enum = tożsamość (led3, NVS); przełączanie zostaje po pozycji. Enum → `uint8_t` jest obcinany (1005 → 237) – urządzenie zawsze jako `radioDeviceEnumToName::radioDevice_t`.
- **Logi:** `Exit from <grupa> inMenuNodeIndex <n>: <nazwa> (enum: <e>)`, `Enter to …`, `printList` → `inMenuNodeIndex: <grupa> <n>, Name: <nazwa> (enum: <e>).`, `printCurrent` → `<grupa>: <nazwa> (enum: <e>): is current device.`
- **Guard led3:** `radioMenu::getCurrentDeviceEnumAndName()` (`curretDevice` czytany raz; brak listy → `{NONE, "no menu"}`); `parserFunction::led3RefreshToRadioMenu(radioDeviceNameEnum_t sender)` (`comunication_esp32i2cComunicationDriver.cpp`) – po guardach `pRadioMenu` / power off: `sender.enumVal != bieżący` → `return` po cichu (bez logu – decyzja użytkownika); inaczej klawisz `LED3REFRESH_VIRTUAL_KEYBOARD` do kolejki menu. Nadawcy: BT `device_audio_esp32bluetooth.cpp:92` (wył.→wł.), `:102` (CONNECTED ↔ nie-CONNECTED); `mediaDetectTask` (USB / SD wg `getSource()`); 18 × `ReturnInit` (własny enum, pełna nazwa `radioDeviceEnumToName::`).
  - Bez mutexu (świadomie): węzły trwałe, wskaźnik 32 bit atomowy, `mI_Device` niezmienny; odczyt w trakcie przełączania = stare albo nowe urządzenie – zbędny klawisz nieszkodliwy (led3 bieżącego urządzenia liczy kolor ze swojego stanu), pominięty pokryty przez `ReturnInit` nowego urządzenia. Mutex = zakleszczenie (ReturnInit → led3Refresh) + blokowanie parsera I2C podczas Init.
- **Zasady kodu (użytkownik):** dokumentacja (`@brief` / PO CO / `@param` / `@return` / `@note`) w .c/.cpp, w .h krótkie komentarze; jedna funkcja zamiast pod-funkcji / szablonów; porównania po `enumVal`, NIGDY po adresie `pName` (-O0 nie łączy napisów; adres zmienia się między buildami).

#### Kolory led3 – jak działa
- Nadawca NIE ustawia koloru – tylko zgłasza zmianę: `led3RefreshToRadioMenu(swój enum)`. Kolor wybiera funkcja `xxx_Led3Refresh` urządzenia (task menu – jedyny użytkownik `pHmiLeds`) ze SWOJEGO zapisanego stanu: `pHmiLeds->setLedErrorBlinking(primary, secondary)` (ten sam = ciągły) lub `setLedErrorWithColor(c)`, potem `sendDataToI2cTransmitQueueLeds()`.
- Pary wspólne `MEDIA_CONNECTED` (zielony ciągły) / `MEDIA_NOT_CONNECTED` (miga czerwony/zielony) – `device_ledsController.h:29-30`; kolory `COLOR_*` (:16-24) lub własne `{R,G,B}`.
- Kolejność projektowania: NAJPIERW stan → kolor (w `xxx_Led3Refresh`), POTEM nadawca zgłasza przy KAŻDEJ zmianie stanu zmieniającej kolor (i tylko wtedy). `ReturnInit` zawsze zgłasza (czyści diody – `setLedAllCleaned`).
- `sendDataToI2cTransmitQueueLeds()` NIE sprawdza zmian – zawsze wysyła ramkę; ograniczanie po stronie nadawcy. Komentarze „tylko przy zmianie” w funkcjach led3 są nieprawdziwe (zgłoszone, nieruszane).
- BT dziś: osobne kolory dla CONNECTING / DISCONNECTING / BT off wymagałyby zgłaszania każdej zmiany w `device_audio_esp32bluetooth.cpp` (do decyzji). Funkcje led3 FM/DAB/AM/Aux/peryferia – tylko wzór w komentarzu; USB/SD – puste.

#### NASTĘPNY KROK: led3 USB / SD (plan zaakceptowany co do kierunku; diff po decyzjach)
- **Ustalenia użytkownika:** led3 USB i SD osobno (osobne enumy – guard już to zapewnia); `MEDIA_CONNECTED` TYLKO gdy znaleziono ≥ 1 obsługiwany plik audio (`state == MEDIA_STATE_SCANNED && totalAudioFiles > 0`); brak nośnika / wyjęty / nieprzeskanowany / 0 plików → `MEDIA_NOT_CONNECTED`. Bez spamu I2C – zgłoszenie tylko przy zmianie. `ReturnInit` USB/SD tylko `led3RefreshToRadioMenu(swój enum)` (jak BT – funkcja led3 czyta zapisany stan); zmiany po ReturnInit zgłasza sam `mediaDetectTask`.
- **Plan:**
  1. **ZROBIONE 2026-12-22 (kompiluje się, niezatestowane):** `device_fatfs.h` – `supportedAudioFiles` przeniesiona przed `storageMedia` i osadzona w niej jako pole `audioFiles` (`pStorage[x]->audioFiles.totalAudioFiles`); lista rozszerzeń `static constexpr` z wartościami w deklaracji (definicja w `device_fatfs.cpp` usunięta; `static` – jedna w programie, `pSupportedFiles` bez zmian); `clearData()` zeruje oba liczniki (stan `NO_MEDIA` na końcu). Pola: `volatile uint16_t totalAudioFiles = 0;` (liczba obsługiwanych plików audio na całym nośniku) + `volatile uint16_t totalAudioDirs = 0;` (liczba katalogów zawierających ≥ 1 plik audio – podstawa nawigacji po indeksie katalogu: `getFilePath(dirIdx, fileIdx)`, `resumePoint_t.dirIndex / fileIndex`, 9.2); zapis tylko task skanu (po nieprzerwanym skanie), zerowane w `clearData()`. DO ZROBIENIA (krok led3 USB/SD): `bool isAudioReady() const` (`SCANNED && audioFiles.totalAudioFiles > 0`). Nazwa `count` (liczba rozszerzeń) – zostaje; ewentualna zmiana na `extensionCount` do decyzji użytkownika. Użytkownik chce przeszukiwania i przemieszczania się po indeksie (katalog / plik). Do ustalenia przy tasku skanu: czy potrzebny globalny indeks pliku (0…totalAudioFiles-1, np. losowanie po wszystkich plikach) – mapowanie globalny → (katalog, plik) wymaga przejścia katalogów albo tablicy liczby plików na katalog (RAM).
  2. **Guard – WDROŻONE 2026-12-22 wariant C (kompiluje się):** `initTaskFunctions()` tworzy `usbMedia` / `sdCardMedia` PRZED `radioMenu` (komentarz dlaczego; `mediaDetectTask` zostaje po `radioMenu`) + na początku `radioMenuAudioUsb_Led3Refresh` / `radioMenuAudioSd_Led3Refresh` guard `pStorage[MEDIA_x] == nullptr → return` (zabezpieczenie, przy obecnej kolejności nie zadziała). DO ZROBIENIA: potem `setLedErrorBlinking(isAudioReady() ? MEDIA_CONNECTED : MEDIA_NOT_CONNECTED)` + wysłanie.
  3. `mediaDetectTask` – JEDYNY nadawca led3 dla nośników: pamięta `wasAudioReady[MEDIA_COUNT]`, zgłasza tylko przy zmianie gotowy ↔ niegotowy (dziś zgłasza przy każdej zmianie stanu – do zmiany).
  4. Dokumentacja funkcji led3 USB/SD + ten plik.
- **OTWARTE DECYZJE (zadać użytkownikowi przed diffem):**
  - nazwa pola: `totalAudioFiles`?
  - ~~guard przy starcie~~ – ROZSTRZYGNIĘTE: wariant C (wdrożony).

#### Etap później: task skanu (wymaga HW)
- **Po JEDNYM tasku na nośnik, stały** – tworzony raz w `initTaskFunctions()`, bez tworzenia / kasowania w pracy (fragmentacja sterty, brak pamięci przy ponownym `xTaskCreate`).
- **Czeka w stanie Blocked** (`ulTaskNotifyTake(pdTRUE, portMAX_DELAY)` – 0% CPU, planista go nie uruchamia); `mediaDetectTask` przy włożeniu: kasuje flagę przerwania + `xTaskNotifyGive(handle)`. Blocked ≠ Suspended: Blocked – task SAM staje w funkcji czekającej (kolejka, powiadomienie, semafor, `vTaskDelay`) w wybranym miejscu i budzi go zdarzenie (opcjonalnie timeout zamiast `portMAX_DELAY`); Suspended – `vTaskSuspend` (także z zewnątrz, w dowolnej linii), budzi tylko `vTaskResume`. Wzór w projekcie: task menu w `xQueueReceive(..., portMAX_DELAY)` (`manageRadioButtonsAndMenu`). Mechanizm zaakceptowany przez użytkownika.
- **Odporny na wyjęcie nośnika w dowolnej chwili** (użytkownika nie kontrolujemy): NIE `vTaskDelete` / `vTaskSuspend` z zewnątrz w trakcie FatFs (zajęta blokada wolumenu `_FS_REENTRANT`, otwarty katalog → inne taski czekają w nieskończoność). Flaga przerwania: `volatile bool scanAbortRequest` na nośnik (zapis `mediaDetectTask` przy wyjęciu, odczyt task skanu; 1 bajt – atomowo) – task skanu sprawdza ją między plikami (`f_readdir`), sam `f_closedir` + `f_mount(NULL)`, wraca do czekania; wyjęcie w środku wywołania FatFs → błąd (`FR_DISK_ERR` / `FR_NOT_READY`) kończy pętlę. Alternatywa do decyzji: bity w powiadomieniu (`xTaskNotify` SCAN / ABORT). Szybkie wyjęcie + włożenie: nowe powiadomienie czeka, skan rusza od nowa.
- Przy wyjęciu `mediaDetectTask`: flaga + `clearData()` (już w `detectChange()`). Task skanu NIE woła led3 – ustawia `totalAudioFiles` + `SCANNED` tylko gdy nie przerwany; `mediaDetectTask` wykryje zmianę `isAudioReady()`. Błędy FatFs przez `reportIoError()`.
- Potem: krok 2 (9.4) – `mount()` / `onRemoved()` + mutex granicy montowania (zatrzymanie odtwarzacza przed `f_mount(NULL)`), obsługa `MEDIA_STATE_ERROR`. Detekcja przerwaniem (tylko USB – callbacki USB Host; SD bez pinu detekcji, więc odpytywanie) zamiast odpytywania – opcjonalnie, nie teraz.

#### Detekcja karty SD BEZ pinu detekcji (PC5) – WDROŻONE 2026-12-22 (CubeMX + `device_fatfs`), kompiluje się, test HW DO ZROBIENIA
- **Zasada:** obecność karty z komunikacji SDMMC, co `MEDIA_DETECT_PERIOD_MS` w `mediaDetectTask`; obecna eliminacja drgań (2 jednakowe wyniki) i `detectChange()` bez zmian. Bez nowych funkcji – `BSP_SD_Init`, `BSP_SD_GetCardState` już są.
  - karty nie ma → próba `BSP_SD_Init()`; bez karty CMD8 / CMD55 bez odpowiedzi → błąd po ok. 2–4 ms (oszacowane z kodu HAL, niezmierzone);
  - karta jest → `BSP_SD_GetCardState()` (CMD13); 2 kolejne braki odpowiedzi = wyjęta. Szybka podmiana karty też wykryta (nowa karta nie odpowiada na stary adres RCA).
- **Zmiany:**
  1. **ZROBIONE w CubeMX (użytkownik):** FATFS → Platform Settings → Detect_SDIO = Undefined, PC5 zwolniony; `fatfs_platform.c/.h` usunięte, `BSP_SD_IsDetected()` zawsze `SD_PRESENT` (build Debug na kopii: 0 błędów).
  2. **ZROBIONE:** `device_fatfs.cpp`, `sdCardMedia::isMediaPresent()`: `bool rawPresent; if (stablePresent) { rawPresent = (BSP_SD_GetCardState() == SD_TRANSFER_OK); } else { rawPresent = (BSP_SD_Init() == MSD_OK); }`
  3. **ZROBIONE:** opis tej funkcji (`device_fatfs.cpp`) i komentarz w `device_fatfs.h` – komendy SD zamiast pinu.
- **Ograniczenia:** karta uszkodzona / źle podłączona wygląda jak brak karty. Od kroku 2 (montowanie, odczyt z innego taska): CMD13 nie może wejść w trakcie transferu → wspólny mutex; wyjęcie podczas grania wykrywa błąd `f_read` (`reportIoError()`); skrócić `SD_TIMEOUT` (teraz 30 s). Dziś nikt nie czyta karty – konfliktu nie ma.
- **Porównanie ze starym projektem** (`testowe/old/STM32F4_MP3-AAC-WAV_player…`, `USB_DEV_mount()` / `sdCARD_HOST_Process()`): decyzja użytkownika 2026-12-22 – wykrywanie USB i SD zostaje jak w radiu (USB: `Appli_state == APPLICATION_READY`). Do kroku 2 propozycja: montowanie po wykryciu, ponowna próba po błędzie, odmontowanie po wyjęciu – z `f_mount(..., 1)` (stary kod używa `0` = montowanie odłożone, zwraca OK bez czytania nośnika).
- **Test HW po wdrożeniu:** (1) start bez karty – brak „SD: inserted”, menu i łącze z ESP32 działają; (2) włożenie → „SD: inserted” po ok. 0,5 s; (3) wyjęcie → „SD: no media” po ok. 0,5 s; (4) start z kartą, szybkie wyjęcie + włożenie; (5) zapas stosu taska `mediaDetect` (3*128 słów) – inicjalizacja HAL działa teraz w nim.

#### Do rozwiązania później
- **Start radia:** `menu_radioMenu.cpp:63` `switchToAudioDevice(4, true)` – wartość TYLKO testowa; docelowo ostatnie urządzenie audio z NVS jako enum (`KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md` pkt 6) → odszukanie pozycji węzła o tym enumie po stronie `radioMenu` (`myList` bez zmian). Wyczyszczona pamięć 0xFFFF = `MAIN_MENU_ROOT` → odczyt walidować `isAudio()`.
- **Menu konfiguracji przy pustym NVS ESP32** (użytkownik 2026-12-21): pozycje grupy SETUP (region FM, kalibracja wskazówki L/P, podświetlenie) tylko przy pierwszym uruchomieniu; po zapisie restart. `TIP_CAL_*` i `BACKLIGHT` są celowo w SETUP i PERIPHERY.
- **Zgłoszone, nieruszane:** literówka `menuFunction_swithPeripheryDeviceToAudioDevice`; stare komentarze `// = new myList(nodeName, execFunctionArraySize);` w `menu_myList.cpp:32, :48`; `device_StepperOptoPowerOFF.cpp` bez `<assert.h>`; komentarz „FM (indeks 1)” przy `menu_radioMenu.cpp:63` (4 = Bluetooth); `#warning` w `comunication_esp32i2cComunicationDriver`.

### 9.1 Stan CubeMX (sprawdzony 2026-12-21)
- Skonfigurowane: FatFs (LFN 3, `_MAX_LFN 255`, exFAT, `_FS_REENTRANT 1`, `_FS_RPATH 0`), SDMMC1 4-bit (`sd_diskio.c` – `BSP_SD_ReadBlocks_DMA`), USB Host HS MSC (`USBH_USE_OS 1`, `dma_enable = ENABLE`), karta SD bez pinu detekcji (PC5 zwolniony 2026-12-22 – sekcja „Detekcja karty SD BEZ pinu detekcji”). VBUS gniazda USB – zasilanie na stałe z LDO zasilacza radia (brak sterowania pinem, `Drive_VBUS_HS` puste). Sekcja 2 („brak SDMMC, USB Host, FatFS”) jest nieaktualna.
- Stary kod F4 (github silelis/STM32-libs-and-drivers, `STM32F4_MP3-AAC-WAV_player_helixMP3_helixAAC_USB_and_sdCard`): bufor odczytu **liniowy** (`FillReadBuffer`: memmove resztki + `f_read`), bez RTOS. Przyczyna zawieszania przy wyjęciu nośnika: `uint32_t offset` z `MP3FindSyncWord` (-1 → ogromny skok `read_ptr`) + brak sprawdzania błędu `f_read`.

### 9.2 Architektura – dwie części
**A. Nośnik – stała część (obiekty statyczne, tworzone przy starcie radia)**
- Klasa bazowa `fatfsMedia` + pochodne `usbMedia` / `sdCardMedia`. Różnica tylko w `virtual bool isMediaPresent() = 0`: USB – `Appli_state`, SD – `BSP_SD_Init()` / CMD13 (`BSP_SD_GetCardState()`) + eliminacja drgań.
- `mediaSource_t`, `mediaState_t` i pola `storageMedia` przenoszone do `fatfsMedia` (struktura `storageMedia` znika); `supportedFiles` jako `static const` w `fatfsMedia` (potrzebne przy skanowaniu).
- Metody: `mount()` (`f_mount`, `f_getlabel` → label, serialNumber), `scanAudioDirs()` (iteracyjnie, `maxScanDepth`), `countFilesInDir()`, `getFilePath(dirIdx, fileIdx)`, `onRemoved()` (wyczyszczenie danych, `f_mount(NULL)`, punkt wznowienia zostaje), flaga „wyjęty” czytana przez odtwarzacz.
- Pola skanowania (cache, metoda leniwa – kolejność `f_readdir`, bez sortowania): `totalAudioDirs`, `currentDirPath[256]`, `totalFilesInDir`. `maxScanDepth` – nasza stała (FatFs nie ma ustawienia głębokości katalogów). Ścieżka dłuższa niż bufor → katalog pomijany TĄ SAMĄ regułą przy liczeniu i przy szukaniu katalogu N (inaczej indeksy się rozjadą). Dostęp menu / odtwarzacza dopiero od `MEDIA_STATE_SCANNED`.
- Struktura wznowienia (POD, stałe szerokości – zapis w NVS przez łącze I2C), członek `fatfsMedia`, przeżywa zniszczenie odtwarzacza:
  ```cpp
  struct resumePoint_t {
      uint32_t serialNumber;   // identyfikacja nośnika (f_getlabel)
      uint16_t dirIndex;       // dawne currentDirIndex
      uint16_t fileIndex;      // dawne currentFileIndex
      uint64_t fileOffset;     // bajt w pliku (FSIZE_t przy exFAT = 64 bit); MP3/AAC: ponowna synchronizacja ramki, WAV: wyrównanie do bloku
      uint64_t fileSize;       // kontrola: po dograniu plików na PC kolejność f_readdir mogła się zmienić
  };
  ```
  Wznowienie (ZMIENIONE 2026-12-22, użytkownik): (ZMIENIONE ponownie 2026-12-22 – pełna ścieżka) zgodny `serialNumber` → plik pod `resume.filePath` istnieje (`f_stat`) i ma ten sam `fileSize` → od razu `f_open` + granie od `fileOffset` (bez czekania na skan); potem pełny skan w tle uaktualnia liczniki i indeksy bieżącego pliku (odtwarzacz); inaczej od pierwszego pliku po skanie. label NIE w resume (rozmiar I2C). Punkt wznowienia przeżywa wyjęcie nośnika; zapis w NVS przy power off i odczyt przy starcie – `KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md` pkt 7. **STAN STRUKTUR 2026-12-22 (`device_fatfs.h`, kompiluje się, WDROŻONE):** `storageMedia { char label[24]; resumePoint_t resume; supportedAudioFiles audioFiles; volatile state; volatile lastIoError; }` (kolejność – użytkownik); `supportedAudioFiles { static constexpr count = 3; static constexpr extension[count][5] = {"mp3","aac","wav"}; volatile uint16_t totalAudioDirs; volatile uint16_t totalAudioFiles; }` (liczniki – zapis tylko task skanu); `resumePoint_t` (280 B, liczby volatile): `serialNumber` (numer seryjny WŁOŻONEGO nośnika – jedyne miejsce; 0 = brak nośnika / punktu), `fileOffset`, `fileSize`, `char filePath[256]`; `label` – tylko logi, nie do NVS. `storageIdentificationData` i `playbackPosition` USUNIĘTE (bieżąca pozycja grania – w odtwarzaczu `audioFilesPlayer`). `clearData()` (tylko wyjęcie nośnika): liczniki = 0, `resume = resumePoint_t()`, `label[0] = 0`, potem `state = NO_MEDIA`; zapis `resume` do NVS MUSI być PRZED `clearData()`. Nikt jeszcze nie wypełnia (serialNumber / label – montowanie krok 2; resume – odtwarzacz; spójność – blokada z odtwarzaczem). Wznowienie od MIEJSCA w utworze (`fileOffset` + `fileSize` zostają – użytkownik). **Kolejność przy włożeniu (ustalone 2026-12-22):** `f_mount` → `serial = f_getlabel` → `resume = { serialNumber = serial, reszta pusta }` (od razu – numer czeka na asynchroniczną odpowiedź NVS) → prośba o punkt z NVS (kilka ramek) → odpowiedź: `NVS.serialNumber == resume.serialNumber` → przepisanie `fileOffset` / `fileSize` / `filePath` → `f_stat` + `f_open(filePath)` + granie od `fileOffset` (bez czekania na skan; pełny skan w tle ustala liczniki i indeksy bieżącego pliku dla odtwarzacza); inny numer → punkt pusty, granie od pierwszego pliku po skanie. Przy zapisie punktu odtwarzacz wpisuje tylko `filePath` (ścieżka katalogu + nazwa) i `fileOffset` (`f_tell`) / `fileSize`. **Włożenie na chwilę innego nośnika KASUJE punkt wznowienia poprzedniego – tak ma być (użytkownik).** **ZMIANA – decyzja użytkownika 2026-12-22 (zastępuje „resume NIE czyszczony przy wyjęciu”):** WYJĘCIE nośnika → zapis `resume` do NVS (kilka blobów; dane skopiowane do ramek kolejki I2C) → POTEM skasowanie `resume` w RAM (`clearData()`); WŁOŻENIE (także wykrycie przy starcie radia) → odczyt punktu z NVS (złożenie z blobów) → porównanie numeru seryjnego → wznowienie albo punkt dla nowego nośnika. Power off z włożonym nośnikiem – zapis jak przy wyjęciu. W RAM punkt istnieje tylko, gdy nośnik jest włożony. Wyjście z urządzenia USB / SD w menu (nośnik zostaje) → też zapis `resume` do NVS (w `xxx_DestroyInit`), bez kasowania w RAM; tak samo zapis przy wyjściu z każdego urządzenia audio i peryferium – `KONTEKST_NVS_ZAPISYWANIE_USTAWIEN.md` pkt 8. Kod (komentarz `resumePoint_t`, kasowanie `resume` w `clearData()`) – WDROŻONE. Decyzja użytkownika 2026-12-22: wznowienie od MIEJSCA w utworze – `fileOffset` i `fileSize` (kontrola podmiany pliku) ZOSTAJĄ (64 bit). Podział ról: `resumePoint_t` – tylko do wznowienia / NVS; bieżąca pozycja grania (dirIndex, fileIndex, totalFilesInDir, currentDirPath[256] – nawigacja next / previous / katalogi po indeksie) – `playbackPosition` USUNIĘTA ze `storageMedia` (decyzja użytkownika 2026-12-22): te dane będą w odtwarzaczu `audioFilesPlayer` (tworzony w menu USB / SD), NIE w nośniku; przy zapisie punktu odtwarzacz składa `filePath` = ścieżka katalogu + nazwa bieżącego pliku, `fileOffset` = pozycja w otwartym pliku (`f_tell`); po wznowieniu ze ścieżki pełny skan ustala indeksy bieżącego pliku dla odtwarzacza. `clearData()` czyści liczniki, `resume`, `serialNumber`, `label` (zapis `resume` do NVS – PRZED). Nikt jeszcze nie wypełnia (serialNumber / label – montowanie krok 2; resume – odtwarzacz; spójność resume – blokada z odtwarzaczem). Tryby losowo / powtarzanie – ustawienia odtwarzacza, nie nośnika.
- **`mediaDetectTask`** (start w `startUpTask_initTaskFunctions`): co okres T sprawdza oba nośniki → po włożeniu powiadomienie stałego taska skanu nośnika (mount + skan; ZMIENIONE 2026-12-22: task NIE usuwa się sam – stały, Blocked, flaga przerwania – 9.0), po wyjęciu flaga przerwania + `onRemoved()` / `clearData()`; led3 tylko przy zmianie `isAudioReady()` (9.0).

**B. Odtwarzacz – część dynamiczna (`audioFilesPlayer`)**
- Tworzony w init `menu_radioMenu_audio_usb` / `menu_radioMenu_audio_sd`, niszczony przy wyjściu z menu; konstruktor dostaje `fatfsMedia&`.
- Metody: `play`, `pause`, `stop`, `next`, `previous`, `fastForward`, `fastRewind`.
- Konstruktor / destruktor = zdjęcie / przywrócenie high-Z pinów I2S (sekcja 5).
- Bufor odczytu audio (liniowy jak w F4, AXI SRAM, wyrównanie 32 B), dostęp przez semafor binarny, wspólny dla dekoderów MP3 / AAC / WAV; `f_read` blokami po 512 B → DMA prosto do bufora; przed każdym odczytem sprawdzana flaga „wyjęty”. Ochrona Helixa: wynik `FindSyncWord` ze znakiem, limit iteracji bez postępu.
- `radioMegaStruct.audioDevices.mp3Player` → wskaźniki podglądu: `fatfsMedia* media[2]`, `audioFilesPlayer* player` (nullptr poza menu).
- Pliki txt (odczyt / zapis) – na koniec, bez bufora audio.

### 9.3 Konfiguracja do zmiany / otwarte decyzje
- **SD_TIMEOUT** (`sd_diskio.c`, 30 s) ma wynikać z okresu taska detekcji (USB analogicznie). UWAGA: define jest POZA USER CODE – CubeMX nadpisze ręczną zmianę. Pomysł: task detekcji po wyjęciu karty przerywa odczyt (`HAL_SD_Abort` → `BSP_SD_AbortCallback` → komunikat do `SDQueueID`) – do sprawdzenia. USB MSC po odłączeniu sam szybko zwraca błąd.
- **D-cache:** obecnie wyłączony (brak `SCB_EnableDCache`, MPU nieużywane). Po włączeniu obsłużyć wszystkie DMA: I2C1 (DMA1 Stream0/1 – łącze ESP32), SDMMC1 (`ENABLE_SD_DMA_CACHE_MAINTENANCE` – w USER CODE), USB HS (własne DMA), przyszłe SAI/I2S. Rekomendacja: region MPU bez cache dla wszystkich buforów DMA (jedna sekcja linkera).
- **ZROBIONE w CubeMX (2026-12-21):** `USBH_PROCESS_STACK_SIZE` 128 → 2048 (przy CMSIS v2 to bajty – `osThreadNew` `stack_size`; do pomiaru `uxTaskGetStackHighWaterMark`), usunięty dysk `USER` (`_VOLUMES 2`, `user_diskio.*` skasowane), `_FS_LOCK` 2 → 12 (`maxScanDepth` 8 + plik audio + plik txt + zapas), `configTOTAL_HEAP_SIZE` 64 KB → 128 KB (do pomiaru `xPortGetMinimumEverFreeHeapSize`). `USB_OTG_HS.dma_enable` zostaje ENABLE – przy `Host_FS` (wbudowany PHY FS) do sprawdzenia; gdy pendrive nie działa → wyłączyć jako pierwsze.
- **Do dodania w kodzie (USER CODE w `sd_diskio.c`, przetrwa regenerację CubeMX):**
  - `SD_TIMEOUT` – `#undef SD_TIMEOUT` + nowy `#define` w sekcji `beforeReadSection` (define CubeMX jest poza USER CODE), wartość wg okresu taska detekcji.
  - `ENABLE_SCRATCH_BUFFER` (sekcja `enableScratchBuffer`) – IDMA SDMMC wymaga wyrównanych adresów, bufory FatFs nie muszą być wyrównane. USB ma to już w `usbh_diskio.c` (`scratch`).
  - Przerwanie odczytu po wyjęciu karty: `HAL_SD_Abort` → `BSP_SD_AbortCallback` (sekcja `ErrorAbortCallbacks`) → `RW_ABORT_MSG` do `SDQueueID` – do sprawdzenia.
- Do decyzji: bufor audio w odtwarzaczu (pamięć tylko w czasie odtwarzania – rekomendacja) czy w `fatfsMedia`.

### 9.4 Kolejność kroków (każdy: diff → akceptacja → test)
1. `device_fatfs.h`: `fatfsMedia`, `usbMedia`, `sdCardMedia`; poprawka `menu_radioMegaStruct.h`.
2. `device_fatfs.cpp`: `isMediaPresent`, `mount`, `onRemoved`.
3. `mediaDetectTask` + test włożenia / wyjęcia (printf).
   - **SD – przy uruchamianiu obsługi karty sprawdzić, czy nie trzeba wylutować rezystorów podciągających** (porównać schemat z konfiguracją pinów w CubeMX: linie SDMMC1 CMD/D0–D3 – teraz `GPIO_PULLUP` wewnętrzny; zewnętrzne + wewnętrzne naraz lub zła wartość → zakłócenia / błędy odczytu przy ~23 MHz).
   - **Jeśli SDIO nie działa – podejrzany rezystor podciągający na SDIO_CLK** (linia zegara nie powinna mieć pull-upu; do ewentualnego wylutowania).
4. `scanAudioDirs` / `countFilesInDir` / `getFilePath` + test.
5. `audioFilesPlayer`: szkielet, tworzenie / usuwanie w menu USB / SD, high-Z.
6. Bufor odczytu + odczyt pliku (suma kontrolna), potem dekodery.
7. Pliki txt.

### 9.5 Formaty – życzenie użytkownika (2026-12-21): MP3, AAC, WAV + MP4/M4A, OGG, FLAC
- **MP4 / M4A – to NIE tylko lekka zmiana w AAC:** MP4 to kontener. Audio AAC jest w środku jako surowe ramki (bez nagłówków ADTS), położenie ramek opisują tabele w atomie `moov` (`stsd` – parametry, `stsz` – rozmiary ramek, `stco`/`co64` – offsety bloków, `stts` – czas → przewijanie). `moov` bywa na KOŃCU pliku → potrzebny `f_lseek` i odczyt tabel (duże pliki – tabele czytać porcjami, nie całe do RAM).
  - Dekoder bez zmian: **Helix AAC** w trybie surowych ramek (`AACSetRawBlockParams` – częstotliwość, kanały, profil z `esds`/AudioSpecificConfig), tylko wejście z demuxera zamiast ADTS.
  - Demuxer: **minimp4** (CC0, jeden nagłówek) albo własny prosty parser atomów (tylko ścieżka audio).
  - Część plików M4A to **ALAC** (bezstratny Apple) – dekoder Apple ALAC (Apache 2.0); na początek: wykryć i pominąć.
- **FLAC:** **dr_flac** (public domain / MIT-0, jeden nagłówek, stałoprzecinkowy) – najłatwiejszy z nowych. Uwaga: duży strumień (~700–1000 kbit/s) i pliki 24 bit / 96 kHz → zależy od DAC/SAI (ew. konwersja do 16 bit / zmiana częstotliwości).
- **OGG:** OGG to kontener. Zwykle **Vorbis** → **stb_vorbis** (public domain / MIT, jeden plik, float – H7 ma FPU; zużycie RAM do zmierzenia) albo **Tremor** (stałoprzecinkowy, BSD). Plik może też zawierać **Opus** (`.opus`, `.ogg`) → **libopus** + opusfile (BSD) – większy, ale realny na H7.
- **Inne łatwe do dodania:** WAV IMA-ADPCM (rozszerzenie WAV), AIFF (PCM big-endian), MP1/MP2 (**minimp3**, CC0 – warstwy I/II/III; Helix MP3 tylko III). Trudne / na koniec: WMA (sekcje 4 i 8), HE-AAC v2.
- **Licencje:** minimp4, dr_flac, stb_vorbis, Tremor, libopus, ALAC, minimp3 – permissive, BEZ GPL. GPL tylko przy WMA (Rockbox / FFmpeg).
- **Kolejność (propozycja):** MP3 → AAC (ADTS) → WAV → FLAC → MP4/M4A (AAC) → OGG Vorbis → Opus / ALAC / ADPCM → WMA.
- **Problem w kodzie:** `supportedFiles[supportedFilesCount][4]` (`menu_radioMegaStruct.h`) mieści 3 znaki + `\0` – „flac”, „opus” się nie zmieszczą → `[5]`. Lista: `mp3`, `aac`, `wav`, `mp4`, `m4a`, `flac`, `ogg`, `oga`, `opus` (bez rozróżniania wielkości liter). Rozszerzenie ≠ kodek (MP4 może mieć ALAC, OGG – Opus) → kodek ustalany z nagłówka pliku.

### 9.6 Pamięć dekoderów – RAM wystarcza (także na WMA)
- Stan (`Debug/Radio_main.elf`, 2026-12-21, przed zmianą sterty): RAM AXI 1024 KB – `.bss` ~76 KB (w tym sterta 64 KB; po zmianie na 128 KB ~140 KB) → wolne ~880 KB; RAM_CD 128 KB nieużywany; DTCM 128 KB, ITCM 64 KB; Flash ~184 KB / 2048 KB.
- Szacunek (nie zmierzony): WMA Standard ~100–150 KB RAM + 50–100 KB kodu; WMA Pro ~200–300 KB. Ograniczeniem WMA jest GPL i praca przy przeniesieniu (ASF + `codec_api`), DRM, brak WMA Lossless – nie pamięć ani CPU (Rockbox dekoduje WMA na ARM7/ColdFire ~75–100 MHz).
- **Decyzja: jeden wspólny obszar pamięci dla dekoderów (arena) w `audioFilesPlayer`:**
  - przydzielany RAZ w konstruktorze `audioFilesPlayer` (wejście do menu USB / SD), zwalniany w destruktorze;
  - między utworami / przy zmianie formatu tylko „cofnięcie wskaźnika” na początek (bez free → brak fragmentacji); w środku prosty przydział przesuwanym wskaźnikiem;
  - z areny także bufor odczytu pliku i bufor DMA SAI (wyrównanie 32 B);
  - rozmiar = największy używany dekoder (pomiar) + bufory; naraz działa tylko jeden dekoder, więc wymagania się nie sumują;
  - podpięcie bibliotek: dr_flac – `drflac_allocation_callbacks`, stb_vorbis – `stb_vorbis_alloc`, libopus – `opus_decoder_get_size()` + init w naszej pamięci, minimp3 – struktura bez alokacji, Helix – wewnętrzny `malloc` (`SimpleBufferAlloc` – sprawdzić) przekierować na arenę.
  - Sterta: arena przez `new (std::nothrow)` → sterta newlib (od końca `.bss` do `_estack - _Min_Stack_Size`, `sysmem.c` – reszta RAM AXI, ~880 KB; chroniona `__malloc_lock` w `tasksFunctions.cpp`), NIE sterta FreeRTOS (`heap_4`, 128 KB – `pvPortMalloc`). Gdy przydział się nie uda → odtwarzacz nie startuje, zgłasza błąd (bez zawieszenia).
  - **Cykl życia i brak wycieków:** `Init` – `new audioFilesPlayer(nośnik)` tylko gdy `pPlayer == nullptr`; `ReturnInit` – nie tworzy; `DestroyInit` – (1) zatrzymanie i usunięcie taska dekodera, (2) stop DMA SAI, (3) piny I2S high-Z, (4) `delete pPlayer; pPlayer = nullptr` (destruktor – jedno zwolnienie areny). Kolejność obowiązkowa: zwolnienie bufora przed stopem DMA / dekodera = odczyt zwolnionej pamięci. Między utworami tylko cofnięcie wskaźnika areny (bez free). Power off – `radioPowerOff` woła `DestroyInit` (sprawdzić w kroku 5). Wyjęcie nośnika w czasie gry – tylko stop, bufor zostaje do wyjścia z menu.
  - To rozstrzyga też decyzję z 9.3: bufor audio w odtwarzaczu (nie w `fatfsMedia`).

### 9.7 Sprzęt SD / USB – do sprawdzenia i poprawki (analiza schematu 08 All_togother, 2026-12-21)
- **PRIORYTET – gdy firmware nie wystartuje po kompilacji:** najpierw układ kwarcu. Zegar zmieniony z wewnętrznego (HSI) na zewnętrzny HSE: SYSCLK z PLL ← HSE 8 MHz (X1, `PLLM 2`, `PLLN 140`) – kwarc do tej pory nie był używany. Sprawdzić: wlutowane kondensatory X1 (8 MHz, 20 pF), połączenie kwarcu z PH0/PH1 (zworka J3?), czy `HAL_RCC_OscConfig` nie kończy się `Error_Handler` (debugger).
- **Kolejność diagnozy, gdy USB nie wykrywa pendrive'a** (USB wcześniej nigdy nie było uruchamiane): (1) zegar USB – w CubeMX teraz HSI48; w trybie HOST CRS nie dostraja HSI48 (synchronizacja do SOF działa tylko w trybie device) → przestawić zegar USB na PLL (np. PLL3Q = 48 MHz) z HSE; (2) kwarc X1 – jak w punkcie PRIORYTET; (3) `USB_OTG_HS.dma_enable` → DISABLE; (4) R12/R13 22 Ω szeregowo na D+/D− – wbudowany PHY FS ich nie wymaga (ew. 0 Ω).
- **Kolejność diagnozy, gdy SDIO nie działa:** (1) **wylutować obecne diody TVS D6–D11 (ESD5Z5.0T1G)** z linii SD – 80 pF na linię łamie specyfikację SD (~40 pF łącznie na linię); test bez ochrony, potem wlutować zamiennik (niżej); (2) wylutować rezystor podciągający na SDIO_CLK; (3) na koniec sprawdzić, czy rezystory podciągające z PCB (R25–R29, R31, 10–47k) są potrzebne, czy wystarczą wewnętrzne STM32 (~40 kΩ – mieszczą się w 10–90 kΩ wymaganych przez SD, ale działają dopiero po konfiguracji pinów; rekomendacja: zewnętrzne na CMD/D0–D3 zostawić, CLK bez rezystora, w CubeMX bez wewnętrznych).
- **Diody TVS – obecnie ESD5Z5.0T1G (onsemi):** 80 pF, ograniczanie 18,6 V @ 9,4 A – za duża pojemność na linie danych, słaba ochrona pinów 3,3 V. Na VBUS może zostać.
  - Niezgodność w schemacie: symbol `Diode:ESD9B3.3ST5G` (dwukierunkowa 3,3 V, SOD-923) vs wartość / footprint ESD5Z5.0T1G (jednokierunkowa 5 V, SOD-523) → sprawdzić na PCB orientację (katoda na linii, anoda na GND).
  - **Zamiennik – jeden typ wszędzie: USBLC6-4SC6** (ST, SOT-23-6, 4 linie, ~3–4 pF, 5 V):
    - USB: 1 szt. – D+, D− (2 linie wolne), pin 5 (VBUS) → +5V gniazda, pin 2 → GND.
    - SD: 2 szt. – (CLK, CMD, D0, D1) + (D2, D3, ew. pin detekcji), pin 5 → **+3V3** (zasilanie karty, NIE +5V), pin 2 → GND.
    - Numery pinów podane z pamięci – sprawdzić w karcie katalogowej ST przed zmianą PCB.
  - Alternatywa SD: EMIF06-MSD02N16 (ST, 6 linii, filtr EMI + ESD, dedykowany microSD, QFN 3,5 × 1,2 mm – trudny do lutowania ręcznie, dostępność do sprawdzenia). Alternatywa USB: USBLC6-2SC6 (2 linie + VBUS).
- Zmiany w plikach KiCad – tylko przez użytkownika.
