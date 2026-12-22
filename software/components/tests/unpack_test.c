/*
 * unpack_test.c
 *
 * Host test for unpack.c: unpacks each packed file given on the command line
 * (tools/pack_blob.py output) and compares it with its original.
 *   unpack_test <original> <packed> [<original> <packed> ...]
 * Then checks that damaged and too-big input is refused.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "unpack.h"

uint16_t getMsTimer(void)
{
    return 0;
}

static uint8_t *read_file(const char *name, long *size)
{
    FILE *f = fopen(name, "rb");
    if (!f) {
        printf("FAIL: can't open %s\n", name);
        exit(1);
    }
    fseek(f, 0, SEEK_END);
    *size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = (uint8_t *)malloc(*size ? *size : 1);
    if (fread(buf, 1, *size, f) != (size_t)*size) {
        printf("FAIL: can't read %s\n", name);
        exit(1);
    }
    fclose(f);
    return buf;
}

int main(int argc, char **argv)
{
    int failures = 0;
    int files = 0;

    for (int i = 1; i + 1 < argc; i += 2) {
        long orig_size, packed_size;
        uint8_t *orig = read_file(argv[i], &orig_size);
        uint8_t *packed = read_file(argv[i + 1], &packed_size);
        uint8_t *out = (uint8_t *)malloc(orig_size + 1);
        files++;

        int n = unpack_rom(argv[i], packed, packed + packed_size, out, orig_size);
        if (n != orig_size || memcmp(out, orig, orig_size) != 0) {
            printf("FAIL: %s unpacks to %d bytes, not its %ld\n", argv[i], n, orig_size);
            failures++;
        }
        // one byte too little room
        if (orig_size > 0 && unpack(packed, packed + packed_size, out, orig_size - 1) != -1) {
            printf("FAIL: %s unpacked into too small a buffer\n", argv[i]);
            failures++;
        }
        // cut short
        if (packed_size > 5 && unpack(packed, packed + packed_size - 2, out, orig_size) != -1) {
            printf("FAIL: %s unpacked with its end missing\n", argv[i]);
            failures++;
        }
        // damaged bytes: must not crash or write past the buffer (ASan checks that)
        for (long pos = 4; pos < packed_size; pos += 7) {
            uint8_t keep = packed[pos];
            packed[pos] ^= 0x5A;
            unpack(packed, packed + packed_size, out, orig_size);
            packed[pos] = keep;
        }
        free(orig);
        free(packed);
        free(out);
    }
    if (files == 0) {
        printf("FAIL: no files given\n");
        return 1;
    }
    printf("%d file(s), %d failure(s)\n", files, failures);
    return failures ? 1 : 0;
}
