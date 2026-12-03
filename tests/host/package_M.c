#include <errno.h>
#include <string.h>
#include "test.h"
#include "runmask.h"
#include "block_report.h"

static uint64_t applied;

static int set_mask(uint64_t mask)
{
    applied = mask;
    if (mask == 2) { errno = EBUSY; return -1; }
    return 0;
}

int package_M(void)
{
    CHECK(avas_set_runmask(NULL, set_mask) == 0 && applied == 0);
    const char *invalid[] = { "", "0", "0x0", "-1", "+1", " 1", "1 ", "0x", "1x", "0x10000000000000000" };
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i)
        CHECK(avas_set_runmask(invalid[i], set_mask) == -1 && errno == EINVAL && applied == 0);
    CHECK(avas_set_runmask("0x1", set_mask) == 0 && applied == 1);
    CHECK(avas_set_runmask("14", set_mask) == 0 && applied == 14);
    CHECK(avas_set_runmask("0xffffffffffffffff", set_mask) == 0 && applied == UINT64_MAX);
    CHECK(avas_set_runmask("2", set_mask) == -1 && errno == EBUSY && applied == 2);

    struct avas_late_block late[] = {
        avas_block_record(2, 3, 140, 100, 151, 150),
        avas_block_record(3, 0, 140, 150, 207, 200)
    };
    FILE *report = tmpfile();
    CHECK(report);
    int written = avas_write_late_blocks(report, late, 2);
    rewind(report);
    char output[128] = {0};
    size_t count = fread(output, 1, sizeof output - 1, report);
    fclose(report);
    CHECK(written == 0 && count > 0);
    CHECK(strcmp(output, "2 3 40 1\n3 0 0 7\n") == 0);
    return 0;
}
