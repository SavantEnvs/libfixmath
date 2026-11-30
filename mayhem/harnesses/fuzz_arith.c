/* Fuzz harness: libfixmath arithmetic API (fix16.c, fract32.c, uint32.c, fix16.h inlines).
 *
 * Input: a stream of 9-byte records [op][a: 4 bytes][b: 4 bytes]; each record applies one
 * operation to two raw fix16_t operands (optionally the previous result, so chains of operations
 * are explored); op 23 is a fix16_to_str/fix16_from_str round trip.
 *
 * Built twice by mayhem/build.sh: with the default configuration (fuzz_arith) and with
 * FIXMATH_NO_64BIT + FIXMATH_NO_HARD_DIVISION (fuzz_arith_no64), which swaps in the 32-bit
 * multiply and the software division/modulo in fix16.c.
 */
#include <stdint.h>
#include <string.h>
#include <libfixmath/fixmath.h>

static fix16_t rd32(const uint8_t *p)
{
    uint32_t u;
    memcpy(&u, p, 4);
    return (fix16_t)u;
}

static void sink(fix16_t v)
{
    volatile int i = fix16_to_int(v);
    (void)i;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 9)
        return -1;
    fix16_t acc = 0;
    for (size_t off = 0; off + 9 <= size; off += 9) {
        uint8_t op = data[off];
        fix16_t a = rd32(data + off + 1);
        fix16_t b = rd32(data + off + 5);
        if (op & 0x80)
            a = acc; /* chain from the previous result */
        fix16_t r = 0;
        switch ((op & 0x7f) % 24) {
        case 0:  r = fix16_add(a, b); break;
        case 1:  r = fix16_sub(a, b); break;
        case 2:  r = fix16_sadd(a, b); break;
        case 3:  r = fix16_ssub(a, b); break;
        case 4:  r = fix16_mul(a, b); break;
        case 5:  r = fix16_smul(a, b); break;
        case 6:  r = fix16_div(a, b); break;   /* b == 0 is handled: returns fix16_minimum */
        case 7:  r = fix16_sdiv(a, b); break;
        case 8:
            /* fix16_mod is documented as the modulo operator (x % y): y == 0 is outside its
             * contract (division by zero; the FIXMATH_NO_HARD_DIVISION loop never ends). */
            if (b == 0)
                continue;
            r = fix16_mod(a, b);
            break;
        case 9:  r = fix16_lerp8(a, b, (uint8_t)op); break;
        case 10: r = fix16_lerp16(a, b, (uint16_t)b); break;
        case 11: r = fix16_lerp32(a, b, (uint32_t)b); break;
        case 12: r = fix16_abs(a); break;
        case 13: r = fix16_floor(a); break;
        case 14: r = fix16_ceil(a); break;
        case 15: r = fix16_clamp(a, fix16_min(b, acc), fix16_max(b, acc)); break;
        case 16: r = fix16_sq(a); break;
        case 17: r = fix16_rad_to_deg(a); break;
        case 18: r = fix16_deg_to_rad(a); break;
        case 19: r = fix16_from_int(fix16_to_int(a) / 2); break;
        case 20: {
            fract32_t f = fract32_create((uint32_t)a, (uint32_t)b);
#ifndef FIXMATH_NO_64BIT /* fract32_usmul/smul exist only in 64-bit builds (fract32.c) */
            r = (fix16_t)fract32_usmul((uint32_t)a, f);
            r ^= fract32_smul(b, fract32_invert(f));
#else
            r = (fix16_t)fract32_invert(f);
#endif
            break;
        }
        case 21: r = (fix16_t)uint32_log2((uint32_t)a); break;
        case 22: r = (fix16_t)fix_abs(a); break;
        case 23: {
            /* string round trip (fix16_str.c uses fix16_mul/fix16_div of this build) */
            char out[13]; /* fix16.h: largest values need 13 bytes */
            fix16_to_str(a, out, (int)(b & 7));
            r = fix16_from_str(out);
            break;
        }
        }
        sink(r);
        acc = r;
    }
    return 0;
}
