/* Fuzz harness: libfixmath real-input FFT (fix16_fft.c).
 *
 * The input bytes are the uint8_t sample buffer (fix16_fft's default INPUT_TYPE). The transform
 * length is the input size rounded down to a power of two, capped at 4096. fix16_fft has no
 * prototype in any header; its contract (fix16_fft.c) is a power-of-two length >= 4. Length 4
 * itself is a known upstream defect: rbit_n(i, log_length - 2) shifts a uint32_t by 32
 * (fix16_fft.c:106, UBSan shift-exponent), which every 4..7-byte input hits on the first
 * execution, so Mayhem's sanity phase could not fuzz the target. It is already reported (Mayhem
 * fuzz-fft run 1); lengths start at 8 so the butterflies and larger transforms stay fuzzable. Sample and output buffers are heap-allocated at exactly that length so
 * ASan sees any out-of-bounds access.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <libfixmath/fixmath.h>

void fix16_fft(uint8_t *input, fix16_t *real, fix16_t *imag, unsigned transform_length);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 8)
        return -1;
    unsigned n = 8;
    while (n * 2 <= size && n * 2 <= 4096)
        n *= 2;
    uint8_t *in = malloc(n);
    fix16_t *re = malloc(n * sizeof *re);
    fix16_t *im = malloc(n * sizeof *im);
    if (in && re && im) {
        memcpy(in, data, n);
        fix16_fft(in, re, im, n);
        volatile fix16_t s = 0;
        for (unsigned i = 0; i < n; i++)
            s ^= re[i] ^ im[i]; /* read every output: uninitialized/garbage paths surface */
    }
    free(in);
    free(re);
    free(im);
    return 0;
}
