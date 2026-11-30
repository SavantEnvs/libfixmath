/* Fuzz harness: libfixmath decimal string conversion.
 *
 * Parses the input as a decimal string with fix16_from_str(), formats the result back with
 * fix16_to_str() at an input-chosen precision, and re-parses that string (round trip). The first
 * four bytes are also taken as a raw fix16_t and pushed through fix16_to_str()/fix16_to_int()
 * so the INT32 endpoints (which fix16_from_str rejects) are reached too, e.g. the rounding in
 * fix16_to_int fixed upstream in ed9391c33a.
 *
 * Input: [decimals byte][string bytes...]
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <libfixmath/fixmath.h>

#define MAX_STR 64

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 1)
        return -1;
    int decimals = data[0] % 8;
    const uint8_t *s = data + 1;
    size_t n = size - 1;
    if (n > MAX_STR)
        n = MAX_STR;

    /* Exact-size heap copy, NUL-terminated (fix16_from_str takes a C string). */
    char *buf = malloc(n + 1);
    if (!buf)
        return 0;
    memcpy(buf, s, n);
    buf[n] = '\0';

    /* fix16.h: "Required buffer length for largest values is 13 bytes." */
    char out[13];
    fix16_t v = fix16_from_str(buf);
    /* fix16.h: fix16_from_str "Returns fix16_overflow if value is too large or there were
     * garbage characters" -- that is the error return, which a caller checks before using the
     * value. (The raw-value path below still formats every fix16_t, fix16_overflow included.) */
    if (v != fix16_overflow) {
        fix16_to_str(v, out, decimals);
        fix16_t back = fix16_from_str(out);
        volatile int iv = fix16_to_int(v);
        (void)iv;
        /* Printed with 5 decimals, a value must parse back to within one ulp (1/65536 > 1e-5). */
        if (decimals == 5 && back != fix16_overflow) {
            int64_t d = (int64_t)v - back;
            if (d > 1 || d < -1)
                __builtin_trap(); /* broken round trip: a functional bug, not a memory error */
        }
    }

    if (size >= 4) {
        fix16_t raw;
        memcpy(&raw, data, sizeof raw);
        char out2[13];
        fix16_to_str(raw, out2, decimals);
        (void)fix16_from_str(out2);
        volatile int r = fix16_to_int(raw);
        (void)r;
    }

    free(buf);
    return 0;
}
