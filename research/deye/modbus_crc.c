/* Independently authored reconstruction of the Modbus RTU frame check used by
 * the Deye SG12KLP3 main controller's register read/write protocol.
 *
 * The routine at word address 0x09AB38 in the V200x-1175 image computes a
 * CRC-16 over a byte buffer: initial value 0xFFFF, reflected polynomial
 * 0xA001, no final inversion — the standard Modbus RTU CRC. Every holding-
 * register read (function 0x03) and write (0x06 / 0x10) frame is validated
 * with it; a frame is accepted when the CRC taken over the whole frame,
 * including its two appended CRC bytes (low byte first), is zero.
 *
 * This is the one piece of the register-write path that is pure and fully
 * verifiable; the downstream address routing, per-group field writers and the
 * EEPROM/I2C storage driver are stateful and are described, not reproduced, in
 * research/deye/README.md. This program only computes and checks; it performs
 * no I/O to any device.
 *
 *   modbus_crc --vectors   self-test on standard and synthetic vectors
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

uint16_t modbus_crc(const unsigned char *data, size_t n) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < n; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
    }
    return crc;
}

/* A received frame is intact when the CRC over the frame plus its two
 * trailing CRC bytes (low, then high) comes out zero. */
int frame_ok(const unsigned char *frame, size_t n) {
    return n >= 2 && modbus_crc(frame, n) == 0;
}

static int vectors(void) {
    int failures = 0;

    /* The canonical Modbus RTU CRC check value for "123456789". */
    if (modbus_crc((const unsigned char *)"123456789", 9) != 0x4B37) {
        puts("standard check value failed");
        failures++;
    }

    /* Round trip: append the CRC low byte then high byte and the frame
     * validates to zero; flipping any byte breaks it. */
    unsigned char frame[8] = {0x01, 0x03, 0x02, 0x12, 0x34};
    uint16_t c = modbus_crc(frame, 5);
    frame[5] = (unsigned char)(c & 0xFF);
    frame[6] = (unsigned char)(c >> 8);
    if (!frame_ok(frame, 7)) { puts("appended-CRC frame did not validate"); failures++; }
    frame[2] ^= 0x01;
    if (frame_ok(frame, 7)) { puts("corrupted frame still validated"); failures++; }

    /* A few request frames, printed for inspection. */
    const struct { unsigned char b[8]; size_t n; } samples[] = {
        {{0x01, 0x03, 0x00, 0x00, 0x00, 0x01}, 6},
        {{0x11, 0x06, 0x00, 0x6B, 0x00, 0x03}, 6},
    };
    for (unsigned i = 0; i < sizeof samples / sizeof samples[0]; i++)
        printf("crc(%zu bytes) = 0x%04X\n", samples[i].n,
               modbus_crc(samples[i].b, samples[i].n));

    fprintf(stderr, "Modbus RTU CRC self-test: %s\n", failures ? "FAIL" : "ok");
    return failures ? 1 : 0;
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--vectors") == 0) return vectors();
    fprintf(stderr, "usage: %s --vectors\n", argv[0]);
    return 2;
}
