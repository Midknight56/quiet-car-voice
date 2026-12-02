#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include "avas_msgs.h"

static avas_vehicle_signals signals = { .gear = AVAS_DRIVE, .ready = 1 };

static int read_vehicle(resmgr_context_t *ctp, io_read_t *msg, iofunc_ocb_t *ocb)
{
    int rc = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (rc != EOK) return rc;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    if (_IO_READ_GET_NBYTES(msg) < sizeof signals) return EMSGSIZE;
    _IO_SET_READ_NBYTES(ctp, sizeof signals);
    return _RESMGR_PTR(ctp, &signals, sizeof signals);
}

int main(int argc, char **argv)
{
    if (argc > 2) return 2;
    if (argc == 2) {
        char *end;
        errno = 0;
        long speed = strtol(argv[1], &end, 10);
        if (errno || end == argv[1] || *end || speed < 0 || speed > UINT32_MAX) return 2;
        signals.speed_milli_kmh = (uint32_t)speed;
    }
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == -1) return 1;
    signals.updated_ns = (uint64_t)ts.tv_sec * 1000000000u + ts.tv_nsec;

    dispatch_t *dispatch = dispatch_create();
    if (!dispatch) { perror("vehicle dispatch"); return 1; }
    resmgr_connect_funcs_t connect;
    resmgr_io_funcs_t io;
    iofunc_attr_t attr;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect, _RESMGR_IO_NFUNCS, &io);
    io.read = read_vehicle;
    iofunc_attr_init(&attr, S_IFCHR | 0444, NULL, NULL);
    if (resmgr_attach(dispatch, NULL, AVAS_VEHICLE_PATH, _FTYPE_ANY, 0, &connect, &io, &attr) == -1) {
        perror("attach vehicle"); return 1;
    }
    dispatch_context_t *ctx = dispatch_context_alloc(dispatch);
    while (ctx && (ctx = dispatch_block(ctx)) != NULL) dispatch_handler(ctx);
    perror("vehicle dispatch");
    return 1;
}
