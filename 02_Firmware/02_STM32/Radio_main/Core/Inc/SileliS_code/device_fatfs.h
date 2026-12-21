/*
 * device_fatfs.h
 *
 * Obsługa systemu plików FatFs na STM32 - nośniki USB (pendrive, USB Host MSC)
 * i karta SD (SDMMC). Konfiguracja FatFs / USB Host / SDMMC z CubeMX:
 * FATFS/App/fatfs.h (SDPath, USBHPath, SDFatFS, USBHFatFS), USB_HOST/App/usb_host.h.
 */
#ifndef INC_SILELIS_CODE_DEVICE_FATFS_H_
#define INC_SILELIS_CODE_DEVICE_FATFS_H_

#include "fatfs.h"		//ff.h, ff_gen_drv.h, sd_diskio.h, usbh_diskio.h + ścieżki/obiekty dysków SD i USB (CubeMX)
#include "usb_host.h"	//ApplicationTypeDef / Appli_state - stan hosta USB (pendrive gotowy do zamontowania)

typedef enum {
    MEDIA_USB = 0,
	MEDIA_SD,
	MEDIA_COUNT // Automatycznie daje 2
} MediaSource_t;

typedef enum {
	MEDIA_STATE_NO_MEDIA = 0,	//brak nośnika
	MEDIA_STATE_INSERTED,		//nośnik wykryty (USB podłączone / karta włożona), jeszcze niezamontowany
	MEDIA_STATE_MOUNTED,		//f_mount OK, katalogi jeszcze nieprzeskanowane
	MEDIA_STATE_SCANNED,		//totalAudioDirs policzone - można wybierać katalogi po indeksie
	MEDIA_STATE_REMOVED,		//wyjęty bez odmontowania - do sprzątnięcia (zatrzymać odtwarzanie, f_mount(NULL)), pozycja i serialNumber zachowane do wznowienia
	MEDIA_STATE_ERROR			//błąd FatFs - szczegóły w lastError
} mediaState_t;

struct storageMedia {
    FATFS fs;
	TCHAR path[4];
    char label[34];

    DWORD serialNumber;
    mediaState_t state = MEDIA_STATE_NO_MEDIA;
    FRESULT lastError = FR_OK;	//ostatni błąd FatFs (diagnostyka / wyświetlenie)

    //skanowanie po indekcie (metoda leniwego przeszukiwania katalogów zawierjących jakiś plik
    //kolejność fizyczna na nośniku (f_readdir), bez sortowania - indeks stały dopóki nośnik się nie zmieni
    static const uint8_t maxScanDepth = 8;	//maksymalne zagłębienie katalogów przy skanowaniu (rekurencja - stos taska)
    uint16_t totalAudioDirs=0;    // Całkowita liczba katalogów (obliczona raz przy starcie)
    uint16_t currentDirIndex=0;   // Aktualnie wybrany indeks (0 .. totalAudioDirs - 1)
    char currentDirPath[256];     // Pełna ścieżka wybranego katalogu, np. "0:/Muzyka/Rock" (_FS_RPATH 0 - brak f_chdir)

    //skanowanie po indeksie wewnątrz wybranego katalogu
    uint16_t totalFilesInDir=0;   // Liczba obsługiwanych plików w currentDirPath
    uint16_t currentFileIndex=0;  // Aktualny plik (0 .. totalFilesInDir - 1)
};

#endif /* INC_SILELIS_CODE_DEVICE_FATFS_H_ */
