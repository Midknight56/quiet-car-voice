#ifndef AVAS_MSGS_H
#define AVAS_MSGS_H
#include <stdint.h>

#define AVAS_GUARD_NAME "avas_guard"
#define AVAS_VEHICLE_PATH "/dev/vehicle"
#define AVAS_PROTOCOL 1u
#define AVAS_ENGINE_PRIORITY 60
#define AVAS_GUARD_PRIORITY 62
#define AVAS_BLOCK_PULSE 1
#define AVAS_SEQ_MASK UINT32_C(0x00ffffff)

enum avas_gear { AVAS_PARK, AVAS_DRIVE, AVAS_REVERSE, AVAS_NEUTRAL };
enum avas_guard_state { AVAS_WAITING, AVAS_TRACKING, AVAS_BACKUP };
enum avas_message_type { AVAS_BEGIN = 0x510, AVAS_END, AVAS_STATUS };

/* 4-D serves one native record per read. Time is guest CLOCK_MONOTONIC.
 * Speed is magnitude in thousandths of km/h. Flags are exactly zero or one.
 * Writers supply speed, gear, pedal (0..1000) and ready. The server stamps
 * accepted updates, clears reserved bytes and calculates old on read. */
typedef struct {
    uint64_t updated_ns;
    uint32_t speed_milli_kmh;
    uint16_t pedal_permille;
    uint8_t gear, ready, old;
    uint8_t reserved[7];
} avas_vehicle_signals;

/* 4-E sends BEGIN before sequence zero, END after the final block, and
 * optionally STATUS between blocks. 4-F replies with empty success or errno.
 * blocks counts completed writes; sent_ns uses guest CLOCK_MONOTONIC. */
typedef struct {
    uint16_t type, version;
    uint32_t blocks;
    uint64_t sent_ns;
    avas_vehicle_signals vehicle;
} avas_heartbeat;

/* 4-E packs and 4-F unpacks the low 32 bits of the pulse value.
 * Bits 0..23 sequence modulo 2^24, 24 stale input, 25 nonzero audio.
 * Bit 26 sound required: the profile asks for sound at this vehicle state, so silence is a fault.
 * Bits 27..31 are zero. Exactly one pulse follows each successful write. */
static inline uint32_t avas_block_value(uint32_t seq, int old, int audible)
{
    return (seq & AVAS_SEQ_MASK) | ((uint32_t)!!old << 24) | ((uint32_t)!!audible << 25);
}
static inline uint32_t avas_block_seq(uint32_t value) { return value & AVAS_SEQ_MASK; }
static inline int avas_block_old(uint32_t value) { return (value >> 24) & 1u; }
static inline int avas_block_audible(uint32_t value) { return (value >> 25) & 1u; }
static inline uint32_t avas_block_with_required(uint32_t value) { return value | (UINT32_C(1) << 26); }
static inline int avas_block_required(uint32_t value) { return (value >> 26) & 1u; }

_Static_assert(sizeof(avas_vehicle_signals) == 24, "vehicle wire layout");
_Static_assert(sizeof(avas_heartbeat) == 40, "heartbeat wire layout");
#endif
