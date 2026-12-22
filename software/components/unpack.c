/*
 * unpack.c
 *
 * Unpacks the built-in binaries that the build stores packed (see unpack.h):
 * a raw deflate (RFC 1951) decoder. It decodes the Huffman codes one bit at a
 * time, in the way of Mark Adler's puff.c, so it needs no lookup tables and
 * no window, and the code stays small. That is slower than zlib, but these
 * binaries are a few kilobytes, unpacked once.
 *
 * The decoder (construct, decode, codes, stored, fixed, dynamic) is an
 * altered version of puff.c from zlib: reworked for this firmware (one state
 * struct on the heap, output length from the header, a log line), so it is
 * not the original. puff.c carries this notice:
 *
 *   Copyright (C) 2002-2013 Mark Adler, all rights reserved
 *   version 2.3, 21 Jan 2013
 *
 *   This software is provided 'as-is', without any express or implied
 *   warranty.  In no event will the author be held liable for any damages
 *   arising from the use of this software.
 *
 *   Permission is granted to anyone to use this software for any purpose,
 *   including commercial applications, and to alter it and redistribute it
 *   freely, subject to the following restrictions:
 *
 *   1. The origin of this software must not be misrepresented; you must not
 *      claim that you wrote the original software. If you use this software
 *      in a product, an acknowledgment in the product documentation would be
 *      appreciated but is not required.
 *   2. Altered source versions must be plainly marked as such, and must not be
 *      misrepresented as being the original software.
 *   3. This notice may not be removed or altered from any source distribution.
 *
 *   Mark Adler    madler@alumni.caltech.edu
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "unpack.h"

uint16_t getMsTimer(void); // itu.c

#define MAXBITS   15  // longest code
#define MAXLCODES 288 // literal/length codes
#define MAXDCODES 30  // distance codes
#define NCLCODES  19  // code length codes

typedef struct {
    uint16_t count[MAXBITS + 1];  // number of codes of each length
    uint16_t symbol[MAXLCODES];   // symbols, ordered by code
} huffman_t;

typedef struct {
    const uint8_t *in;
    const uint8_t *in_end;
    uint32_t bitbuf;              // bits not used yet, lowest first
    int bitcnt;
    uint8_t *out;
    uint32_t outpos;
    uint32_t outlen;
    int error;
    huffman_t lencode;
    huffman_t distcode;
    uint8_t lengths[MAXLCODES + MAXDCODES];
} inflate_t;

// Base length and extra bits of the length codes 257..285
static const uint16_t len_base[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const uint8_t len_extra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };

// Base distance and extra bits of the distance codes 0..29
static const uint16_t dist_base[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const uint8_t dist_extra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

// The order in which the code length code lengths are sent
static const uint8_t cl_order[NCLCODES] = {
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };

// The next 'need' bits of the stream (need <= 16); sets error past the end
static uint32_t get_bits(inflate_t *s, int need)
{
    uint32_t val = s->bitbuf;
    while (s->bitcnt < need) {
        if (s->in >= s->in_end) {
            s->error = 1;
            return 0;
        }
        val |= (uint32_t)(*s->in++) << s->bitcnt;
        s->bitcnt += 8;
    }
    s->bitbuf = val >> need;
    s->bitcnt -= need;
    return val & ((1UL << need) - 1);
}

// One symbol of the code h, read a bit at a time (canonical codes: the codes
// of each length are consecutive numbers, in symbol order)
static int decode(inflate_t *s, const huffman_t *h)
{
    int code = 0;   // the bits read so far
    int first = 0;  // the first code of the current length
    int index = 0;  // where the symbols of the current length start
    for (int len = 1; len <= MAXBITS; len++) {
        code |= get_bits(s, 1);
        int count = h->count[len];
        if (code - count < first) {
            return h->symbol[index + (code - first)];
        }
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    s->error = 1; // no code matches
    return 0;
}

// Builds the code h from the code lengths of n symbols.
// Returns 0 for a complete code, > 0 for an incomplete one, < 0 if the
// lengths ask for more codes than there are.
static int construct(huffman_t *h, const uint8_t *length, int n)
{
    uint16_t offs[MAXBITS + 1];
    int len, sym, left;

    memset(h->count, 0, sizeof(h->count));
    for (sym = 0; sym < n; sym++) {
        h->count[length[sym]]++;
    }
    if (h->count[0] == n) {
        return 0; // no codes at all
    }
    left = 1;
    for (len = 1; len <= MAXBITS; len++) {
        left <<= 1;
        left -= h->count[len];
        if (left < 0) {
            return left;
        }
    }
    offs[1] = 0;
    for (len = 1; len < MAXBITS; len++) {
        offs[len + 1] = offs[len] + h->count[len];
    }
    for (sym = 0; sym < n; sym++) {
        if (length[sym]) {
            h->symbol[offs[length[sym]]++] = sym;
        }
    }
    return left;
}

// The literals and copies of one block, up to its end code
static void codes(inflate_t *s)
{
    for (;;) {
        int sym = decode(s, &s->lencode);
        if (s->error) {
            return;
        }
        if (sym < 256) {
            if (s->outpos >= s->outlen) {
                s->error = 1;
                return;
            }
            s->out[s->outpos++] = (uint8_t)sym;
        } else if (sym == 256) {
            return; // end of block
        } else {
            sym -= 257;
            if (sym >= 29) {
                s->error = 1;
                return;
            }
            uint32_t len = len_base[sym] + get_bits(s, len_extra[sym]);
            int dsym = decode(s, &s->distcode);
            if (s->error || dsym >= 30) {
                s->error = 1;
                return;
            }
            uint32_t dist = dist_base[dsym] + get_bits(s, dist_extra[dsym]);
            if (s->error || dist > s->outpos || len > s->outlen - s->outpos) {
                s->error = 1;
                return;
            }
            // byte by byte: the copy may overlap what it writes
            uint8_t *p = s->out + s->outpos;
            s->outpos += len;
            while (len--) {
                *p = *(p - dist);
                p++;
            }
        }
    }
}

// A block stored as it is
static void stored(inflate_t *s)
{
    s->bitbuf = 0; // the rest of the current byte is padding
    s->bitcnt = 0;
    if (s->in_end - s->in < 4) {
        s->error = 1;
        return;
    }
    uint32_t len = s->in[0] | (s->in[1] << 8);
    uint32_t nlen = s->in[2] | (s->in[3] << 8);
    s->in += 4;
    if ((nlen != (~len & 0xFFFF)) || ((uint32_t)(s->in_end - s->in) < len) || (len > s->outlen - s->outpos)) {
        s->error = 1;
        return;
    }
    memcpy(s->out + s->outpos, s->in, len);
    s->in += len;
    s->outpos += len;
}

// A block with the fixed codes of RFC 1951
static void fixed(inflate_t *s)
{
    int sym;
    for (sym = 0; sym < 144; sym++) {
        s->lengths[sym] = 8;
    }
    for (; sym < 256; sym++) {
        s->lengths[sym] = 9;
    }
    for (; sym < 280; sym++) {
        s->lengths[sym] = 7;
    }
    for (; sym < MAXLCODES; sym++) {
        s->lengths[sym] = 8;
    }
    construct(&s->lencode, s->lengths, MAXLCODES);
    for (sym = 0; sym < MAXDCODES; sym++) {
        s->lengths[sym] = 5;
    }
    construct(&s->distcode, s->lengths, MAXDCODES);
    codes(s);
}

// A block with its own codes, sent before the data
static void dynamic(inflate_t *s)
{
    int nlen = get_bits(s, 5) + 257;
    int ndist = get_bits(s, 5) + 1;
    int ncode = get_bits(s, 4) + 4;
    int index, err;

    if (s->error || nlen > MAXLCODES || ndist > MAXDCODES) {
        s->error = 1;
        return;
    }
    // the code for the code lengths
    for (index = 0; index < ncode; index++) {
        s->lengths[cl_order[index]] = get_bits(s, 3);
    }
    for (; index < NCLCODES; index++) {
        s->lengths[cl_order[index]] = 0;
    }
    if (s->error || construct(&s->lencode, s->lengths, NCLCODES) != 0) {
        s->error = 1;
        return;
    }
    // the code lengths of the literal/length and distance codes
    index = 0;
    while (index < nlen + ndist) {
        int sym = decode(s, &s->lencode);
        if (s->error) {
            return;
        }
        if (sym < 16) {
            s->lengths[index++] = (uint8_t)sym;
        } else {
            uint8_t len = 0;
            int rep;
            if (sym == 16) {
                if (index == 0) {
                    s->error = 1;
                    return;
                }
                len = s->lengths[index - 1];
                rep = 3 + get_bits(s, 2);
            } else if (sym == 17) {
                rep = 3 + get_bits(s, 3);
            } else {
                rep = 11 + get_bits(s, 7);
            }
            if (s->error || index + rep > nlen + ndist) {
                s->error = 1;
                return;
            }
            while (rep--) {
                s->lengths[index++] = len;
            }
        }
    }
    if (s->lengths[256] == 0) {
        s->error = 1; // no end of block code
        return;
    }
    // an incomplete code is only allowed when it has a single symbol
    err = construct(&s->lencode, s->lengths, nlen);
    if (err < 0 || (err > 0 && nlen - s->lencode.count[0] != 1)) {
        s->error = 1;
        return;
    }
    err = construct(&s->distcode, s->lengths + nlen, ndist);
    if (err < 0 || (err > 0 && ndist - s->distcode.count[0] != 1)) {
        s->error = 1;
        return;
    }
    codes(s);
}

uint32_t unpacked_size(const uint8_t *packed)
{
    return (uint32_t)packed[0] | ((uint32_t)packed[1] << 8) | ((uint32_t)packed[2] << 16) | ((uint32_t)packed[3] << 24);
}

int unpack(const uint8_t *packed, const uint8_t *packed_end, uint8_t *dest, uint32_t dest_size)
{
    if (packed_end - packed < 4) {
        return -1;
    }
    uint32_t size = unpacked_size(packed);
    if (size > dest_size) {
        return -1;
    }
    // about 1.6 KB, so not on the caller's stack
    inflate_t *s = (inflate_t *)malloc(sizeof(inflate_t));
    if (!s) {
        return -1;
    }
    s->in = packed + 4;
    s->in_end = packed_end;
    s->bitbuf = 0;
    s->bitcnt = 0;
    s->out = dest;
    s->outpos = 0;
    s->outlen = size;
    s->error = 0;

    int last;
    do {
        last = get_bits(s, 1);
        switch (get_bits(s, 2)) {
            case 0: stored(s); break;
            case 1: fixed(s); break;
            case 2: dynamic(s); break;
            default: s->error = 1; break;
        }
    } while (!last && !s->error);

    int result = (s->error || s->outpos != size) ? -1 : (int)size;
    free(s);
    return result;
}

int unpack_rom(const char *name, const uint8_t *packed, const uint8_t *packed_end,
               uint8_t *dest, uint32_t dest_size)
{
    uint16_t start = getMsTimer();
    int result = unpack(packed, packed_end, dest, dest_size);
    uint16_t took = getMsTimer() - start;
    if (result < 0) {
        printf("ERROR: unpacking %s failed\n", name);
    } else {
        printf("Unpacked %s: %d bytes from %d in %d ms\n", name, result, (int)(packed_end - packed), took);
    }
    return result;
}
