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
