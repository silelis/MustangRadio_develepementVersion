/*
 * device_audioFilesPlayer_aacLibraryTables.cpp
 *
 *  Created on: Dec 30, 2026
 *      Author: dbank
 *
 * Tablice dekodera AAC - osobno, bo jeden z nagłówków biblioteki deklaruje je
 * z innym typem. Reszta i opis: device_audioFilesPlayer_aacLibrary.cpp.
 */

#if __has_include("../../../AudioCodecs/pvaac/pvmp4audiodecoder_api.h")
#include "../../../AudioCodecs/pvaac/mdct_tables_fxp.cpp"
#endif
