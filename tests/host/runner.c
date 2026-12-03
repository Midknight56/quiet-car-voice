#include <string.h>
#include "test.h"
#include "avas_msgs.h"
#include "dsp.h"
#include "sink.h"

static int foundation(void)
{
    int16_t samples[AVAS_BLOCK_SAMPLES];
    memset(samples, 0x55, sizeof samples);
    avas_silence(samples);
    for (size_t i = 0; i < AVAS_BLOCK_SAMPLES; ++i)
        CHECK(samples[i] == 0);
    CHECK(sizeof samples == 1024);
    CHECK(sizeof(avas_vehicle_signals) == 24);
    CHECK(avas_block_seq(avas_block_value(0x12345678, 1, 0)) == 0x345678);
    CHECK(avas_block_old(avas_block_value(1, 1, 0)));
    CHECK(!avas_block_audible(avas_block_value(1, 1, 0)));
    CHECK(avas_block_audible(avas_block_value(1, 0, 1)));
    return 0;
}

#define CASES(X) X(A) X(B) X(C) X(D) X(E) X(F) X(G) X(H) X(I) X(K) X(M) X(W)
#define DECLARE(id) int package_##id(void);
CASES(DECLARE)
#define ROW(id) {"4-" #id, package_##id},
static const struct { const char *id; int (*run)(void); } cases[] = {
    {"foundation", foundation}, CASES(ROW)
};

int main(int argc, char **argv)
{
    unsigned ran = 0, red = 0;
    if (argc > 2) return 2;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        if (argc == 2 && strcmp(argv[1], cases[i].id)) continue;
        int rc = cases[i].run();
        printf("%s %s\n", cases[i].id, rc ? "RED" : "PASS");
        red += rc != 0;
        ++ran;
    }
    printf("cases=%u red=%u\n", ran, red);
    return !ran || red != 0;
}
