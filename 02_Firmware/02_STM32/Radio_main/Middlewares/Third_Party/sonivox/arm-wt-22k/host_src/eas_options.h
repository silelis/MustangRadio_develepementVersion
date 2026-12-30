/* Mustang Radio: ustawienia Sonivox - ten plik zwykle tworzy CMake z eas_options.cmake.
 * Tylko pliki .mid i wbudowane brzmienia: bez DLS, SF2, XMF, FM i MP3. */
#ifndef EAS_OPTIONS_CMAKE
#define EAS_OPTIONS_CMAKE

#define EAS_WT_SYNTH
#define NUM_OUTPUT_CHANNELS 2
#define MAX_SYNTH_VOICES 64
#define _FILTER_ENABLED
#define _REVERB_ENABLED
#define _CHORUS_ENABLED
#define _16_BIT_SAMPLES
#define _SAMPLE_RATE_44100

#endif
