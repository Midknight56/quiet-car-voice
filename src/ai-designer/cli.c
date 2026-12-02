#include <stdio.h>
#include "designer.h"

int main(int argc, char **argv)
{
    if (argc != 5) {
        fprintf(stderr, "usage: avas-designer SOURCE DRAFT PROFILE ACTIVE\n");
        return 2;
    }
    char why[256];
    if (avas_designer_apply(argv[1], argv[2], argv[3], argv[4], why, sizeof why)) {
        fprintf(stderr, "proposal refused: %s\n", why);
        return 1;
    }
    printf("proposal accepted source=%s\n", argv[1]);
    return 0;
}
