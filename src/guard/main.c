#include <errno.h>
#include <inttypes.h>
#include <sched.h>
#include <stdio.h>
#include <time.h>
#include <sys/dispatch.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>
#include "avas_msgs.h"

struct session {
    int owner;
    uint32_t pulses, errors;
    uint64_t last_ns, worst_gap_ns;
};

static int record_block(struct session *session, uint32_t value)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == -1) return -1;
    uint64_t now = (uint64_t)ts.tv_sec * 1000000000u + ts.tv_nsec;
    if (session->last_ns && now - session->last_ns > session->worst_gap_ns)
        session->worst_gap_ns = now - session->last_ns;
    session->last_ns = now;
    if (avas_block_seq(value) != (session->pulses & AVAS_SEQ_MASK)) ++session->errors;
    ++session->pulses;
    return 0;
}

static int heartbeat(struct session *session, const avas_heartbeat *beat, int owner)
{
    if (beat->version != AVAS_PROTOCOL) return EPROTO;
    if (beat->type == AVAS_BEGIN) {
        if (session->owner != -1) return EBUSY;
        if (beat->blocks != 0) return EINVAL;
        *session = (struct session){ .owner = owner };
        return 0;
    }
    if (owner != session->owner) return EINVAL;
    if (beat->type == AVAS_STATUS) return 0;
    if (beat->type != AVAS_END) return ENOSYS;
    if (beat->blocks != session->pulses) ++session->errors;
    printf("guard pulses=%" PRIu32 " worst_gap_ns=%" PRIu64 " sequence_errors=%" PRIu32 "\n",
           session->pulses, session->worst_gap_ns, session->errors);
    fflush(stdout);
    session->owner = -1;
    return session->errors ? EPROTO : 0;
}

int main(void)
{
    struct sched_param param = { .sched_priority = AVAS_GUARD_PRIORITY };
    if (sched_setscheduler(0, SCHED_FIFO, &param) == -1) { perror("guard priority"); return 1; }
    name_attach_t *name = name_attach(NULL, AVAS_GUARD_NAME, 0);
    if (!name) { perror("attach guard"); return 1; }
    puts("guard ready");
    fflush(stdout);
    struct session session = { .owner = -1 };
    for (;;) {
        union { uint16_t type; struct _pulse pulse; avas_heartbeat beat; } msg;
        struct _msg_info info;
        rcvid_t id = MsgReceive(name->chid, &msg, sizeof msg, &info);
        if (id == -1) {
            if (errno == EINTR) continue;
            perror("guard receive"); break;
        }
        if (id == 0) {
            if (msg.pulse.code == _PULSE_CODE_DISCONNECT) {
                if (msg.pulse.scoid == session.owner) session.owner = -1;
                ConnectDetach(msg.pulse.scoid);
            } else if (msg.pulse.code == AVAS_BLOCK_PULSE && msg.pulse.scoid == session.owner) {
                if (record_block(&session, msg.pulse.value.sival_int) == -1) break;
            }
            continue;
        }
        int rc = ENOSYS;
        if (msg.type == _IO_CONNECT) rc = 0;
        else if (info.msglen == sizeof msg.beat && info.srcmsglen == sizeof msg.beat)
            rc = heartbeat(&session, &msg.beat, info.scoid);
        if (rc) MsgError(id, rc);
        else MsgReply(id, 0, NULL, 0);
    }
    name_detach(name, 0);
    return 1;
}
