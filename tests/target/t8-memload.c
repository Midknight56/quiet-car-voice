/* Memory copy load for T8 case F: no model, no file, no new mappings after start. */
#define _QNX_SOURCE 1
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define LOAD_BYTES (64u << 20)

static void *copy_forever(void *unused)
{
    (void)unused;
    unsigned char *a = malloc(LOAD_BYTES), *b = malloc(LOAD_BYTES);
    if (!a || !b) exit(1);
    memset(a, 1, LOAD_BYTES);
    memset(b, 2, LOAD_BYTES);
    for (;;) {
        memcpy(b, a, LOAD_BYTES);
        memcpy(a, b, LOAD_BYTES);
    }
    return NULL;
}

int main(int argc, char **argv)
{
    int threads = argc == 2 ? atoi(argv[1]) : 0;
    if (threads < 1 || threads > 8) return 2;
    for (int i = 1; i < threads; ++i) {
        pthread_t id;
        if (pthread_create(&id, NULL, copy_forever, NULL)) return 1;
    }
    copy_forever(NULL);
    return 0;
}
