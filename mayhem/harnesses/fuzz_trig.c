/* Fuzz harness: libfixmath transcendental functions (fix16_trig.c, fix16_sqrt.c, fix16_exp.c).
 *
 * Input: a stream of 9-byte records [op][x: 4 bytes][y: 4 bytes] (raw fix16_t). Each record applies
 * the function `op` selects to x (atan2 to (y, x)); several records per input exercise the
 * sin/atan/exp caches with varied indices. One function per record, so a defect in one function
 * does not stop the fuzzer from exploring the others.
 *
 * Kept state: the library's static result caches (_fix16_sin_cache_*, _fix16_exp_cache_*, ...)
 * persist across inputs. They memoize a pure function of the argument, so each input's results
 * do not depend on earlier inputs.
 */
#include <stdint.h>
#include <string.h>
#include <libfixmath/fixmath.h>

static volatile fix16_t g_sink;

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 9)
        return -1;
    for (size_t off = 0; off + 9 <= size; off += 9) {
        uint8_t op = data[off];
        uint32_t ux, uy;
        memcpy(&ux, data + off + 1, 4);
        memcpy(&uy, data + off + 5, 4);
        fix16_t x = (fix16_t)ux, y = (fix16_t)uy;
        switch (op % 13) {
        case 0:  g_sink = fix16_sin(x); break;
        case 1:  g_sink = fix16_cos(x); break;
        case 2:  g_sink = fix16_tan(x); break;
        case 3:  g_sink = fix16_sin_parabola(x); break;
        case 4:  g_sink = fix16_asin(x); break;
        case 5:  g_sink = fix16_acos(x); break;
        case 6:  g_sink = fix16_atan(x); break;
        case 7:  g_sink = fix16_atan2(y, x); break;
        case 8:  g_sink = fix16_sqrt(x); break;
        case 9:  g_sink = fix16_exp(x); break;
        case 10: g_sink = fix16_log(x); break;
        case 11: g_sink = fix16_log2(x); break;
        default: g_sink = fix16_slog2(x); break;
        }
    }
    return 0;
}
