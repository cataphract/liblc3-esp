/* The integer forward MDCT of the fast encoder (Q4 output) against the float MDCT of liblc3, on 7.5 and 10 ms frames at
 * 16 to 48 kHz: SNR of the difference over 200 frames of a generated signal. Gate: >= MIN_SNR_DB everywhere. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "mdct.h"
#include "mdct_fx.h"
#include "tables.h"

#define MIN_SNR_DB 60.0

int main(void)
{
    int bad = 0;
    struct { enum lc3_srate sr; int hz; } cfg[] = {
        { LC3_SRATE_16K, 16000 }, { LC3_SRATE_24K, 24000 }, { LC3_SRATE_32K, 32000 }, { LC3_SRATE_48K, 48000 } };
    struct { enum lc3_dt dt; const char *name; } dts[] = { { LC3_DT_7M5, "7.5 ms" }, { LC3_DT_10M, "10 ms" } };

    for (int d = 0; d < 2; d++)
        for (int c = 0; c < 4; c++) {
            enum lc3_dt dt = dts[d].dt;
            enum lc3_srate sr = cfg[c].sr;
            int ns = lc3_ns(dt, sr);
            float xs[480], xd[480], y[480];
            int16_t xt[480], dq[480];
            int32_t yq[480];
            memset(xd, 0, sizeof xd);
            memset(dq, 0, sizeof dq);
            srand(5);
            double es = 0, en = 0;

            for (int f = 0; f < 200; f++) {
                for (int i = 0; i < ns; i++) {
                    double t = f * ns + i;
                    double v = 9000 * sin(t * 0.05) + 5000 * sin(t * 0.71) + 2500 * sin(t * 2.1) + (rand() % 3000 - 1500);
                    if (f % 40 == 39)
                        v *= 3;
                    v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
                    xt[i] = (int16_t)v;
                    xs[i] = xt[i];
                }
                lc3_mdct_forward(dt, sr, sr, xs, xd, y);
                if (lc3_mdct_forward_fx_q4(dt, sr, xt, 1, dq, yq)) {
                    printf("alloc fail\n");
                    return 1;
                }
                for (int i = 0; i < ns; i++) {
                    double e = y[i] - yq[i] / 16.0;
                    es += y[i] * (double)y[i];
                    en += e * e;
                }
            }
            double snr = 10 * log10(es / en);
            printf("%s %d Hz: MDCT int vs float SNR = %.1f dB  %s\n", dts[d].name, cfg[c].hz, snr,
                   snr >= MIN_SNR_DB ? "ok" : "FAIL");
            bad += snr < MIN_SNR_DB;
        }
    printf("MDCT ACCURACY GATE: %s\n", bad ? "FAIL" : "PASS");
    return bad ? 1 : 0;
}
