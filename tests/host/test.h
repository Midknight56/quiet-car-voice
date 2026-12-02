#ifndef QCV_TEST_H
#define QCV_TEST_H
#include <stdio.h>
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "  expected %s\n", #expr); return 1; } } while (0)
#define TODO(name) do { fprintf(stderr, "  pending: %s\n", name); return 1; } while (0)
#endif
