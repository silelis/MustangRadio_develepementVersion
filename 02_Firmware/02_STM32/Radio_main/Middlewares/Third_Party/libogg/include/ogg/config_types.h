/* Typy dla libogg - ten plik zwykle tworzy jej skrypt configure. */
#ifndef __CONFIG_TYPES_H__
#define __CONFIG_TYPES_H__

#include <stdint.h>

typedef int16_t ogg_int16_t;
typedef uint16_t ogg_uint16_t;
typedef int ogg_int32_t;				/* nie int32_t: na STM32 to long, a biblioteka podaje tu wskaźniki do int */
typedef unsigned int ogg_uint32_t;
typedef int64_t ogg_int64_t;
typedef uint64_t ogg_uint64_t;

#endif
