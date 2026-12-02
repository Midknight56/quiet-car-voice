#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include "sample.h"
#include "avas_wait.h"

static avas_vehicle_signals signals = { .gear = AVAS_DRIVE, .ready = 1 };

static bool monotonic_ns(uint64_t *now)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == -1) return false;
    *now = (uint64_t)ts.tv_sec * UINT64_C(1000000000) + ts.tv_nsec;
    return true;
}

static int read_vehicle(resmgr_context_t *ctp, io_read_t *msg, iofunc_ocb_t *ocb)
{
    /* The single dispatch thread sends the reply after this handler returns. */
    static avas_vehicle_signals reply;
    int rc = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (rc != EOK) return rc;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    if (_IO_READ_GET_NBYTES(msg) < sizeof signals) return EMSGSIZE;
    uint64_t now;
    if (!monotonic_ns(&now)) return errno;
    reply = vehicle_snapshot(&signals, now);
    _IO_SET_READ_NBYTES(ctp, sizeof reply);
    return _RESMGR_PTR(ctp, &reply, sizeof reply);
}

static int write_vehicle(resmgr_context_t *ctp, io_write_t *msg, iofunc_ocb_t *ocb)
{
    int rc = iofunc_write_verify(ctp, msg, ocb, NULL);
    if (rc != EOK) return rc;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    avas_vehicle_signals input;
    if (_IO_WRITE_GET_NBYTES(msg) != sizeof input) return EMSGSIZE;
    if ((size_t)ctp->info.srcmsglen < (size_t)ctp->offset + sizeof msg->i + sizeof input)
        return EBADMSG;
    ssize_t bytes = resmgr_msgget(ctp, &input, sizeof input, sizeof msg->i);
    if (bytes == -1) return errno;
    if (bytes != sizeof input) return EBADMSG;
    uint64_t now;
    if (!monotonic_ns(&now)) return errno;
    if (!vehicle_accept(&signals, &input, now)) return EINVAL;

    ocb->attr->flags |= IOFUNC_ATTR_MTIME | IOFUNC_ATTR_CTIME;
    _IO_SET_WRITE_NBYTES(ctp, sizeof input);
    return _RESMGR_NPARTS(0);
}

static bool parse_number(const char *text, uint32_t max, uint32_t *out)
{
    if (text[0] < '0' || text[0] > '9') return false;
    char *end;
    errno = 0;
    unsigned long value = strtoul(text, &end, 10);
    if (errno || *end || value > max) return false;
    *out = (uint32_t)value;
    return true;
}

static bool parse_row(char *hold_text, char *rest, uint32_t *hold, avas_vehicle_signals *sample)
{
    static const char *const gear_names[] = {
        [AVAS_PARK] = "park", [AVAS_DRIVE] = "drive",
        [AVAS_REVERSE] = "reverse", [AVAS_NEUTRAL] = "neutral"
    };
    const char *space = " \t\r\n";
    char *speed = strtok_r(NULL, space, &rest);
    char *gear = strtok_r(NULL, space, &rest);
    char *pedal = strtok_r(NULL, space, &rest);
    char *ready = strtok_r(NULL, space, &rest);
    if (!ready || strtok_r(NULL, space, &rest)) return false;

    uint32_t speed_value, pedal_value, ready_value;
    if (!parse_number(hold_text, UINT32_MAX, hold) || *hold == 0 ||
        !parse_number(speed, UINT32_MAX, &speed_value) ||
        !parse_number(pedal, 1000, &pedal_value) ||
        !parse_number(ready, 1, &ready_value)) return false;
    for (uint8_t i = AVAS_PARK; i <= AVAS_NEUTRAL; ++i) {
        if (strcmp(gear, gear_names[i]) == 0) {
            *sample = (avas_vehicle_signals){
                .speed_milli_kmh = speed_value, .pedal_permille = (uint16_t)pedal_value,
                .gear = i, .ready = (uint8_t)ready_value
            };
            return true;
        }
    }
    return false;
}

static int play_rows(FILE *file, const char *path, int device)
{
    char *line = NULL;
    size_t capacity = 0, row = 0;
    int result = 0;
    ssize_t length;
    while ((length = getline(&line, &capacity, file)) >= 0) {
        ++row;
        const bool text = memchr(line, '\0', (size_t)length) == NULL;
        char *rest;
        char *hold_text = strtok_r(line, " \t\r\n", &rest);
        if (text && (!hold_text || hold_text[0] == '#')) continue;
        uint32_t hold;
        avas_vehicle_signals sample;
        if (!text || !parse_row(hold_text, rest, &hold, &sample)) {
            fprintf(stderr, "%s:%zu: invalid cycle row\n", path, row);
            result = 2;
            break;
        }
        ssize_t bytes;
        do bytes = write(device, &sample, sizeof sample); while (bytes == -1 && errno == EINTR);
        if (bytes != sizeof sample) {
            if (bytes >= 0) errno = EIO;
            perror("write vehicle sample");
            result = 1;
            break;
        }
        struct timespec delay = { .tv_sec = hold / 1000, .tv_nsec = (hold % 1000) * 1000000L };
        while (nanosleep(&delay, &delay) == -1) {
            if (errno == EINTR) continue;
            perror("hold vehicle sample");
            result = 1;
            break;
        }
        if (result) break;
    }
    if (!result && !feof(file)) {
        perror(path);
        result = 1;
    }
    free(line);
    return result;
}

static int replay(const char *path)
{
    FILE *file = fopen(path, "r");
    if (!file) { perror(path); return 1; }
    int device = avas_wait_open(AVAS_VEHICLE_PATH, O_WRONLY, AVAS_WAIT_MS);
    if (device == -1) { perror(AVAS_VEHICLE_PATH); fclose(file); return 1; }
    int result = play_rows(file, path, device);
    close(device);
    fclose(file);
    return result;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--replay") == 0) return replay(argv[2]);
    if (argc > 2) return 2;
    if (argc == 2) {
        char *end;
        errno = 0;
        long speed = strtol(argv[1], &end, 10);
        if (errno || end == argv[1] || *end || speed < 0 || speed > UINT32_MAX) return 2;
        signals.speed_milli_kmh = (uint32_t)speed;
    }
    if (!monotonic_ns(&signals.updated_ns)) { perror("stamp vehicle sample"); return 1; }

    dispatch_t *dispatch = dispatch_create();
    if (!dispatch) { perror("vehicle dispatch"); return 1; }
    resmgr_connect_funcs_t connect;
    resmgr_io_funcs_t io;
    iofunc_attr_t attr;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect, _RESMGR_IO_NFUNCS, &io);
    io.read = read_vehicle;
    io.write = write_vehicle;
    iofunc_attr_init(&attr, S_IFCHR | 0666, NULL, NULL);
    if (resmgr_attach(dispatch, NULL, AVAS_VEHICLE_PATH, _FTYPE_ANY, 0, &connect, &io, &attr) == -1) {
        perror("attach vehicle"); return 1;
    }
    dispatch_context_t *ctx = dispatch_context_alloc(dispatch);
    while (ctx && (ctx = dispatch_block(ctx)) != NULL) dispatch_handler(ctx);
    perror("vehicle dispatch");
    return 1;
}
