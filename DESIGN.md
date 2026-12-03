# Quiet Car Voice

Quiet Car Voice plays the warning sound of a quiet electric car on QNX. A sound engine renders a checked design from
the car's speed and gear. A separate guard watches the engine and plays a fixed backup sound if the engine stops while
a warning is needed. A studio page lets a sound designer change the speed, hear and see the design, check it against a
market profile and export a sheet. A small language model on the guest can draft a design from words; the same checker
decides whether the draft may be used.

| Process | What it does |
| --- | --- |
| `avas-vehicle` | A resource manager at `/dev/vehicle`. Serves the latest complete record of speed, gear, pedal position, ready flag and sample time. Accepts writes from the drive replay and the studio, and marks a record old when no fresh write arrives. |
| `avas-engine` | Reads the vehicle record each block, renders the approved design at the current speed and writes 256 stereo frames per block at 48000 Hz to the sound device or a capture file. Locks its memory, runs at FIFO priority 60, counts late blocks and sends the guard one numbered pulse per block. Holds the last legal state on old input. |
| `avas-guard` | Registers `avas_guard` with `name_attach` and runs at FIFO priority 62, above the engine. Keeps its own stream open. Starts a fixed two tone backup (500 and 1000 Hz) on a missing pulse, an engine disconnect, unexpected silence while moving, or old vehicle input. Follows the market band of the active profile. |
| `avas-meter` | Measures a capture: bands, relative level and pitch at each speed. The host page and the guest command share the same analysis code, so the studio sheet and the test sheets agree. |
| `avas-studio` | Serves the designer page on guest port 8080. Sets the speed, shows the design's spectrum, checks a design against the selected market profile, saves an accepted design in one step and exports the sheet. Runs below the engine's priority. |
| `avas-designer` | Turns a five line model draft into a design file and passes it through the same checker as the studio. A refusal gives a reason and leaves the active design unchanged. The first line records whether the model ran on the host or the guest. |

## Process order and messages

The vehicle service and guard start before the engine. The guard requests FIFO priority 62 [the first ready thread at
that priority runs first]. The engine requests FIFO priority 60. The vehicle service, studio and model run at normal
priority, below the engine. CPU masks can reserve processor time during load tests; the shipped setup uses none.

The engine uses the guest monotonic clock and absolute block deadlines. Each read of at least 24 bytes from
`/dev/vehicle` returns the latest complete record; a short buffer returns `EMSGSIZE`.

The engine opens a session with the synchronous message `AVAS_BEGIN` and closes it with `AVAS_END`. Each message gets
an empty reply or an error. The guard accepts one engine connection per session. The value of each block pulse carries
a sequence number, an old flag and an audible flag. The guard keeps its own timer of one and a third block periods, so
a missing pulse starts the backup even if the engine hangs without disconnecting. A disconnect also ends the session
and starts the backup when a warning is needed. See `include/avas_msgs.h` for the wire layout.

## Sound path

The engine and guard each keep a playback stream open through the `io-snd` software mixer, on the virtio sound
driver from the companion driver project (fetched and built by `scripts/fetch-sound-driver.sh`). Because both streams
stay open, the guard starts its tone without reopening the device. The guard never loads a design and never serves the
page. Every test can also write each stream to a capture file (signed 16 bit little endian, left then right, no
header) so results are measured from the samples, with speakers silent.

The public interface for sound calculations is `src/dsp/dsp.h`. Design files and market limits are specified in
`docs/DESIGN-FILE.md`. The checker works on the digital signal. Acoustic approval also needs a calibrated speaker and a
physical test.

Build and test commands are in [Build and run](BUILD.md).
