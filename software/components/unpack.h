/*
 * unpack.h
 *
 * Built-in binaries (C64 ROMs and programs) that the build stores packed.
 * A target Makefile lists them in SRCS_PACK instead of SRCS_BIN; the build
 * packs each with tools/pack_blob.py and links it as _<name>_pk_start ..
 * _<name>_pk_end. The packed form is the unpacked length (4 bytes,
 * little-endian) followed by raw deflate data (RFC 1951).
 */

#ifndef UNPACK_H
#define UNPACK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The length of the data once unpacked
uint32_t unpacked_size(const uint8_t *packed);

// Unpacks into dest, which holds dest_size bytes.
// Returns the unpacked length, or -1 if the data is damaged or doesn't fit.
int unpack(const uint8_t *packed, const uint8_t *packed_end, uint8_t *dest, uint32_t dest_size);

// unpack(), and a line in the log: the name, the size and the time it took,
// or the error
int unpack_rom(const char *name, const uint8_t *packed, const uint8_t *packed_end,
               uint8_t *dest, uint32_t dest_size);

#ifdef __cplusplus
}
#endif

#endif
