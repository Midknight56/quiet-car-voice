#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/dispatch.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>
#include "../engine/runmask.h"
#include "../engine/sink.h"
#include "watch.h"

#define SECOND UINT64_C(1000000000)

struct session {
    int owner;
    uint32_t pulses, errors;
    uint64_t last_ns, worst_gap_ns;
};

struct profile_source {
    const char *active_design;
    avas_profile loaded;
};

int avas_guard_profile_read(const char *design_path, const char *profile_dir,
                            avas_profile *out, char *why, size_t capacity);

struct backup_output {
    avas_sink *sink;
    unsigned phase;
    uint64_t next_ns, blocks;
};

static int monotonic_ns(uint64_t *now)
{
    struct timespec ts;
    int rc = clock_gettime(CLOCK_MONOTONIC, &ts);
    if (rc == 0) *now = (uint64_t)ts.tv_sec * SECOND + ts.tv_nsec;
    return rc;
}

static void record_block(struct session *session, uint32_t value, uint64_t now)
{
    if (session->last_ns && now - session->last_ns > session->worst_gap_ns)
        session->worst_gap_ns = now - session->last_ns;
    session->last_ns = now;
    if (avas_block_seq(value) != (session->pulses & AVAS_SEQ_MASK)) ++session->errors;
    ++session->pulses;
}

static int heartbeat(struct session *session, avas_guard_watch *watch,
                     struct profile_source *profile, const avas_heartbeat *beat,
                     int owner, uint64_t now)
{
    if (beat->version != AVAS_PROTOCOL) return EPROTO;
    if (beat->type == AVAS_BEGIN) {
        if (session->owner != -1) return EBUSY;
        if (beat->blocks != 0) return EINVAL;
        if (profile->active_design) {
            char why[256];
            /* Never refuse the engine over a profile: that would stop the main sound. Without a profile the
             * guard falls back to the last block's "sound required" mark. */
            if (avas_guard_profile_read(profile->active_design, "profiles", &profile->loaded,
                                        why, sizeof why) != 0) {
                fprintf(stderr, "guard profile unreadable, following blocks only: %s\n", why);
                watch->profile = NULL;
            } else {
                watch->profile = &profile->loaded;
            }
            printf("guard session market=%s\n", !watch->profile ? "unknown" :
                   profile->loaded.market == AVAS_UN_01 ? "UN" : "US");
            fflush(stdout);
            if (monotonic_ns(&now) != 0) return EIO;
        }
        *session = (struct session){ .owner = owner };
        avas_guard_begin(watch, &beat->vehicle, now);
        if (watch->profile) {
            avas_guard_watch initial = { .profile = watch->profile };
            avas_vehicle_signals sample = beat->vehicle;
            sample.old = 0; /* BEGIN carries the last accepted controls. */
            avas_guard_poll(&initial, &sample, now);
            watch->required = initial.state == AVAS_BACKUP;
            if (!watch->required) watch->state = AVAS_TRACKING;
        }
        return 0;
    }
    if (owner != session->owner) return EINVAL;
    if (beat->type == AVAS_STATUS) {
        avas_guard_vehicle(watch, &beat->vehicle);
        return 0;
    }
    if (beat->type != AVAS_END) return ENOSYS;
    if (beat->blocks != session->pulses) ++session->errors;
    printf("guard pulses=%" PRIu32 " worst_gap_ns=%" PRIu64 " sequence_errors=%" PRIu32 "\n",
           session->pulses, session->worst_gap_ns, session->errors);
    fflush(stdout);
    session->owner = -1;
    avas_guard_end(watch);
    return session->errors ? EPROTO : 0;
}

static int play_backup(struct backup_output *output, enum avas_guard_reason reason, uint32_t pulses)
{
    static const char *const reasons[] = {
        [AVAS_GUARD_TIMEOUT] = "timeout", [AVAS_GUARD_DISCONNECT] = "disconnect",
        [AVAS_GUARD_SILENCE] = "silence", [AVAS_GUARD_STALE] = "stale"
    };
    int16_t block[AVAS_BLOCK_SAMPLES];
    avas_guard_render(&output->phase, block);
    if (output->sink->write(output->sink, block) == -1) { perror("write backup"); return -1; }
    uint64_t completed;
    if (monotonic_ns(&completed) != 0) { perror("guard clock"); return -1; }
    if (output->next_ns == 0) {
        printf("guard backup %s completed_ns=%" PRIu64 " block=%" PRIu64 " pulses=%" PRIu32 "\n",
               reasons[reason], completed, output->blocks, pulses);
        fflush(stdout);
    }
    ++output->blocks;
    output->next_ns += AVAS_GUARD_BLOCK_NS;
    if (output->next_ns <= completed) output->next_ns = completed + AVAS_GUARD_BLOCK_NS;
    return 0;
}

static int process_pulse(struct session *session, avas_guard_watch *watch,
                         const struct _pulse *pulse, uint64_t now)
{
    if (pulse->code == _PULSE_CODE_DISCONNECT) {
        const int owned = pulse->scoid == session->owner;
        if (owned) {
            session->owner = -1;
            avas_guard_disconnect(watch);
        }
        ConnectDetach(pulse->scoid);
        return owned;
    } else if (pulse->code == AVAS_BLOCK_PULSE && pulse->scoid == session->owner) {
        uint32_t value = pulse->value.sival_int;
        enum avas_guard_state previous = watch->state;
        record_block(session, value, now);
        avas_guard_block(watch, value, now);
        if (previous == AVAS_BACKUP && watch->state == AVAS_TRACKING) {
            puts("guard restored");
            fflush(stdout);
        }
    }
    return 0;
}

static void poll_vehicle(avas_guard_watch *watch, int *device, uint64_t now)
{
    avas_vehicle_signals sample;
    if (*device == -1) *device = open(AVAS_VEHICLE_PATH, O_RDONLY);
    if (*device != -1) {
        if (read(*device, &sample, sizeof sample) == sizeof sample) {
            avas_guard_poll(watch, &sample, now);
            return;
        }
        close(*device);
        *device = -1;
    }
    avas_guard_poll(watch, NULL, now);
}

static void run_guard(int channel, avas_sink *sink, struct profile_source *profile,
                      bool fixed_profile)
{
    const uint64_t tolerance = 1;
    if (TimerTimeout(CLOCK_MONOTONIC, TIMER_TOLERANCE, NULL, &tolerance, NULL) == -1 && errno != EPERM) {
        perror("configure guard deadline");
        return;
    }
    struct session session = { .owner = -1 };
    avas_guard_watch watch = { .profile = fixed_profile ? &profile->loaded : NULL };
    struct backup_output output = { .sink = sink };
    int disconnected = 0, vehicle = -1;
    for (;;) {
        uint64_t now;
        if (monotonic_ns(&now) != 0) { perror("guard clock"); break; }
        avas_guard_expire(&watch, now);
        if (avas_guard_poll_due(&watch, now)) poll_vehicle(&watch, &vehicle, now);
        if (!watch.following_vehicle && vehicle != -1) {
            close(vehicle);
            vehicle = -1;
        }
        uint64_t deadline = watch.deadline;
        if (watch.state == AVAS_BACKUP) {
            if (now >= output.next_ns && play_backup(&output, watch.reason, session.pulses) == -1) break;
            if (!watch.following_vehicle || output.next_ns < deadline) deadline = output.next_ns;
        } else {
            output.next_ns = 0;
        }
        if (disconnected) {
            puts("guard disconnected");
            fflush(stdout);
            disconnected = 0;
        }

        union { uint16_t type; struct _pulse pulse; avas_heartbeat beat; } msg;
        struct _msg_info info;
        if (deadline && TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE | TIMER_ABSTIME,
                                     NULL, &deadline, NULL) == -1) {
            perror("arm guard deadline");
            break;
        }
        rcvid_t id = MsgReceive(channel, &msg, sizeof msg, &info);
        if (id == -1) {
            if (errno == EINTR || errno == ETIMEDOUT) continue;
            perror("guard receive");
            break;
        }
        if (monotonic_ns(&now) != 0) { perror("guard clock"); break; }
        if (id == 0) {
            disconnected = process_pulse(&session, &watch, &msg.pulse, now);
            continue;
        }
        int rc = ENOSYS;
        if (info.msglen >= (int)sizeof msg.type && msg.type == _IO_CONNECT) rc = 0;
        else if (info.msglen == sizeof msg.beat && info.srcmsglen == sizeof msg.beat)
            rc = heartbeat(&session, &watch, profile, &msg.beat, info.scoid, now);
        if (rc) MsgError(id, rc);
        else MsgReply(id, 0, NULL, 0);
    }
    if (vehicle != -1) close(vehicle);
}

static name_attach_t *attach_guard(void)
{
    int channel = ChannelCreate(_NTO_CHF_FIXED_PRIORITY | _NTO_CHF_DISCONNECT | _NTO_CHF_UNBLOCK);
    if (channel == -1) return NULL;
    dispatch_t *dispatch = dispatch_create_channel(channel, 0);
    if (!dispatch) {
        int error = errno;
        ChannelDestroy(channel);
        errno = error;
        return NULL;
    }
    name_attach_t *name = name_attach(dispatch, AVAS_GUARD_NAME, 0);
    if (!name) {
        int error = errno;
        dispatch_destroy(dispatch);
        errno = error;
    }
    return name;
}

int main(int argc, char **argv)
{
    if (argc > 4 || (argc == 4 && strcmp(argv[2], "--design")) ||
        (argc == 3 && !strcmp(argv[2], "--design"))) {
        fprintf(stderr, "usage: avas-guard [OUTPUT.pcm|pcm:DEVICE [PROFILE | --design ACTIVE_DESIGN]]\n"
                        "       AVAS_RUNMASK=MASK (decimal or 0x hex)\n");
        return 2;
    }
    struct profile_source profile = { .active_design = argc == 4 ? argv[3] : NULL };
    bool fixed_profile = argc == 3;
    if (fixed_profile) {
        char why[256];
        if (avas_profile_read(argv[2], &profile.loaded, why, sizeof why) != 0) {
            fprintf(stderr, "guard profile refused: %s\n", why);
            return 1;
        }
    }
    if (avas_set_runmask(getenv("AVAS_RUNMASK"), avas_apply_runmask) == -1) {
        perror("guard AVAS_RUNMASK"); return 1;
    }
    struct sched_param param = { .sched_priority = AVAS_GUARD_PRIORITY };
    if (sched_setscheduler(0, SCHED_FIFO, &param) == -1) { perror("guard priority"); return 1; }
    avas_sink *sink = avas_sink_open_output(argc >= 2 ? argv[1] : "avas-backup.pcm");
    if (!sink) { perror("open backup"); return 1; }
    name_attach_t *name = attach_guard();
    if (!name) {
        perror("attach guard");
        sink->close(sink);
        return 1;
    }
    puts("guard ready");
    fflush(stdout);
    run_guard(name->chid, sink, &profile, fixed_profile);
    name_detach(name, 0);
    if (sink->close(sink) == -1) perror("close backup");
    return 1;
}
