# Quiet Car Voice

The foundation takes one speed reading per audio block. It writes silence to a file. A second process counts each completed block. All three processes run on the guest.

| Process | Foundation | Later work |
| --- | --- | --- |
| `avas-vehicle` | Serves a fixed speed, gear, pedal position, ready flag and sample time at `/dev/vehicle`. The optional start argument is speed in thousandths of km/h. | Accept writes from the drive cycle and page. Mark old input. |
| `avas-engine` | Reads one complete vehicle record at a time. Writes 256 stereo frames per block at 48000 Hz. Sends a pulse after each block. | Render approved designs, lock working memory and track late blocks. Hold the last legal state on old input. |
| `avas-guard` | Registers `avas_guard`. Receives a session start, numbered block pulses and a session end. Logs count, sequence errors and the longest gap between its own block receipts. | Keep a second stream open. Start a fixed two tone signal on timeout, engine death or unexpected silence while moving. |
| `avas-meter` | Builds as a command. Reports that measurement is pending. | Share signal analysis between the host page and the guest command. Report bands, relative level and pitch slope. |
| `avas-studio` | Planned. | Serve the designer page. Accept speed changes, show the spectrum, check designs and export the sheet. |
| Text designer | Planned. | Convert a prompt to a design. Pass it through the same checker before use. State where generation ran. |

## Process order and messages

Start the vehicle service and guard before the engine. The guard requests FIFO priority 62 [first ready thread at that priority runs first]. The engine requests FIFO priority 60. The vehicle service runs at normal priority. Keep the planned web and text services below the engine. CPU masks can reserve processor time during load tests. The foundation sets no CPU mask.

The engine uses the guest monotonic clock and absolute block deadlines. Each read of at least 24 bytes returns the latest complete vehicle record. A short buffer returns `EMSGSIZE`. The skeleton serves the initial sample with the old flag clear. Package `4-D` adds freshness and write handling.

The first synchronous message is `AVAS_BEGIN`. The final message is `AVAS_END`. Each message receives an empty reply or an error. The guard accepts one engine connection per session. The value of each block pulse carries a sequence number, an old flag and an audible flag. A disconnect releases the session. Package `4-F` adds the backup action for disconnect and its independent missing pulse timer. See `include/avas_msgs.h` for the wire layout.

## Sound path

Each stream opens its own sink [audio output]. It writes one block at a time, then closes the handle and checks for a final write error. The file sink writes signed 16 bit little endian samples, left then right, with no header. The sound sink returns `ENOSYS` until package `4-E` supplies it. See `src/engine/sink.h`.

The planned engine and guard each keep a stream open through the `io-snd` software mixer. This lets the guard start its own tone without reopening the device. The guard never loads a design and never serves the page. Entry 5 supplies the driver. Its mixer check is still required. Use file capture for all tests. Keep speakers silent.

The public interface for sound calculations is `src/dsp/dsp.h`. Design files and market limits are specified in `docs/DESIGN-FILE.md`. The meter can check a digital signal. Acoustic approval also requires a calibrated speaker and a physical test.

Build and test commands are in `docs/HANDOFF-foundation.md`.
