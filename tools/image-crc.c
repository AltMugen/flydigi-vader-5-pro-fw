/* Set the B80 image check type and append the little-endian CRC32 (no final inversion). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    uint8_t data[65536];
    if (argc != 3) {
        fprintf(stderr, "Usage: image-crc input.raw output.bin\n");
        return 1;
    }
    FILE *input = fopen(argv[1], "rb");
    if (!input) {
        perror(argv[1]);
        return 1;
    }
    size_t n = fread(data, 1, sizeof data, input);
    int failed = ferror(input);
    fclose(input);
    if (failed || n < 32 || n > sizeof data - 4 || n % 16 ||
        data[6] != 0 || data[7] != 0 ||
        data[8] != 'K' || data[9] != 'N' || data[10] != 'L' || data[11] != 'T') {
        fprintf(stderr, "Invalid length or boot header\n");
        return 1;
    }
    /* Same header fields written by the SDK's tl_check_fw2 after objcopy. */
    data[6] = 0x5d;
    data[7] = 2;
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < n; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? UINT32_C(0xedb88320) : 0);
    }
    for (int i = 0; i < 4; ++i) {
        if (data[24 + i] != (uint8_t)((n + 4) >> (8 * i))) {
            fprintf(stderr, "Length field disagrees with linker output\n");
            return 1;
        }
        data[n + i] = (uint8_t)(crc >> (8 * i));
    }
    FILE *fp = fopen(argv[2], "wb");
    if (!fp) {
        perror(argv[2]);
        return 1;
    }
    size_t wrote = fwrite(data, 1, n + 4, fp);
    if (fclose(fp) || wrote != n + 4) {
        fprintf(stderr, "Could not write %s\n", argv[2]);
        return 1;
    }
    printf("%s  %lu bytes  CRC %08lx\n", argv[2], (unsigned long)n+4, (unsigned long)crc);
    return 0;
}
