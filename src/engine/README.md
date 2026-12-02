# Engine capture

Start the vehicle service and guard before the engine. Run from a directory
that contains `profiles/` to use the default market profile. You can also
pass the path to a profile file.

```sh
./avas-engine capture.pcm 5 design.txt
./avas-engine capture.pcm 5 design.txt profiles/un_r138_01.profile
```

The engine checks the design and profile before opening the capture. The
original command with only the output path and seconds captures silence for
the smoke test. Each completed write sends one pulse. If input becomes old,
the engine renders from the last fresh sample and sets the old flag. With no
fresh sample, it writes silence.

The engine writes 256 stereo frames per block. The late count is the number
of writes that finish after their planned block deadline. The worst late
value is the longest such delay in nanoseconds.

The sound output open function returns `ENOTSUP` while the driver is pending.

Run `bash tests/target/t4.sh MACHINE` after deploying to a booted guest. The
test checks the four speed captures, market silence, old input, one failed
write, refusal of a mismatched profile and the pitch and band sheet.
The sheet requires the meter from package 4-C. The passing sheet in
`tests/target/t4-meter-after.txt` used the meter from `2ebcf60` in a
separate build.
