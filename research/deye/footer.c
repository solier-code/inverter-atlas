/* Deye update footer check, independently authored for Inverter Atlas.
 *
 * Observed layout (research/deye/README.md): the last 11 bytes of most
 * images in the surveyed collection are three descriptor bytes, a 32-bit
 * big-endian length L and a 32-bit big-endian CRC-32 (reflected polynomial
 * 0xEDB88320, initial value and final XOR 0xFFFFFFFF) over bytes [0, L).
 *
 * This program only reports. It never writes or repairs an image, and a
 * matching CRC is an integrity check, not publisher authentication.
 *
 *   footer --vectors   synthetic self-test, no vendor files needed
 *   footer FILE...     report the footer of local files
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FOOTER = 11 };
enum status { MATCH, TOO_SHORT, LENGTH_PAST_END, CRC_MISMATCH };
static const char *names[] = {"match", "too-short", "length-past-end", "crc-mismatch"};

static uint32_t crc32_update(uint32_t crc, const unsigned char *p, size_t n)
{
    while (n--) {
        crc ^= *p++;
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc;
}

static uint32_t crc32(const unsigned char *p, size_t n)
{
    return crc32_update(0xFFFFFFFFu, p, n) ^ 0xFFFFFFFFu;
}

static uint32_t be32(const unsigned char *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

struct report { enum status status; uint32_t length, stored, computed; int tail; };

/* tail: 1 when L equals size - 11, 0 when L stops earlier (padding between). */
static struct report inspect(const unsigned char *image, size_t size)
{
    struct report r = {TOO_SHORT, 0, 0, 0, 0};
    if (size < FOOTER) return r;
    const unsigned char *f = image + size - FOOTER;
    r.length = be32(f + 3);
    r.stored = be32(f + 7);
    if (r.length > size - FOOTER) { r.status = LENGTH_PAST_END; return r; }
    r.tail = r.length == size - FOOTER;
    r.computed = crc32(image, r.length);
    r.status = r.computed == r.stored ? MATCH : CRC_MISMATCH;
    return r;
}

/* Synthetic image: deterministic body, optional 0xFF padding, then a footer. */
static size_t synth(unsigned char *buf, size_t body, size_t pad, uint32_t seed)
{
    for (size_t i = 0; i < body; i++) {
        seed = seed * 1103515245u + 12345u;
        buf[i] = (unsigned char)(seed >> 16);
    }
    memset(buf + body, 0xFF, pad);
    size_t n = body + pad;
    uint32_t c = crc32(buf, body);
    unsigned char *f = buf + n;
    f[0] = 0xFF; f[1] = 0xFF; f[2] = 0x05;
    for (int i = 0; i < 4; i++) {
        f[3 + i] = (unsigned char)(body >> (24 - 8 * i));
        f[7 + i] = (unsigned char)(c >> (24 - 8 * i));
    }
    return n + FOOTER;
}

static int vectors(void)
{
    static unsigned char buf[4096 + 64];
    int failures = 0, cases = 0;
    /* Standard CRC-32 check value. */
    if (crc32((const unsigned char *)"123456789", 9) != 0xCBF43926u) {
        puts("crc32 check value failed");
        failures++;
    }
    for (size_t body = 0; body <= 4096; body += 128) {
        for (size_t pad = 0; pad <= 32; pad += 16) {
            for (int mutate = 0; mutate < 4; mutate++) {
                size_t n = synth(buf, body, pad, (uint32_t)(body * 31 + pad));
                enum status want = MATCH;
                if (mutate == 1 && body) { buf[body / 2] ^= 0x01; want = CRC_MISMATCH; }
                if (mutate == 2) { buf[n - 8] = 0x7F; want = LENGTH_PAST_END; }
                if (mutate == 3) { n = FOOTER - 1; want = TOO_SHORT; }
                struct report r = inspect(buf, n);
                cases++;
                printf("%zu,%zu,%d,%s,%d\n", body, pad, mutate, names[r.status], r.tail);
                if (r.status != want || (want == MATCH && r.tail != (pad == 0))) failures++;
            }
        }
    }
    fprintf(stderr, "%d synthetic footer cases, %d failures\n", cases, failures);
    return failures ? 1 : 0;
}

static int file(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) { perror(path); return 1; }
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return 1; }
    long size = ftell(fp);
    rewind(fp);
    if (size < 0) { fclose(fp); return 1; }
    unsigned char *image = malloc(size ? (size_t)size : 1);
    if (!image || fread(image, 1, (size_t)size, fp) != (size_t)size) {
        fclose(fp); free(image); fprintf(stderr, "%s: read failed\n", path); return 1;
    }
    fclose(fp);
    struct report r = inspect(image, (size_t)size);
    free(image);
    printf("%s\t%ld\t%s\tlength=%lu\t%s\n", path, size, names[r.status],
           (unsigned long)r.length, r.status == MATCH ? (r.tail ? "ends-at-footer" : "padding-before-footer") : "-");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--vectors") == 0) return vectors();
    if (argc < 2) {
        fprintf(stderr, "usage: %s --vectors | FILE...\n", argv[0]);
        return 2;
    }
    int rc = 0;
    for (int i = 1; i < argc; i++) rc |= file(argv[i]);
    return rc;
}
