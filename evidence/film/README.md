# Quiet Car Voice film

| Cut | File | Length | Size | SHA256 |
| --- | --- | --- | --- | --- |
| Current | `quiet-car-voice-motion.mp4` | 64.21 seconds | 2,650,331 bytes | `64153aaf37fe7e8d14b70f6e88330af0cd261e8e86e6bce7a6165b3ca3ffcda8` |
| Previous cut, before the takeover label | `quiet-car-voice-motion-v2.mp4` | 64.21 seconds | 2,685,882 bytes | `bf6031a2921e682df5d9bce3a9c21ac64f1b429364d7be804879fffbbc200b8b` |
| Previous motion cut | `quiet-car-voice-motion-v1.mp4` | 64.21 seconds | 2,683,824 bytes | `4fb527e15aeba288a0927c5771f1d21166d90f4ea525c7b732918de7cf31fd3c` |
| Earlier words cut | `quiet-car-voice-words.mp4` | 69.67 seconds | 2,410,851 bytes | `56306b2e57aa8f5f33e8e8156d060612a4aef5297c046648e8e58378c0c54fea` |
| Earlier | `quiet-car-voice-words-v1.mp4` | | | |

The media folder is `/mnt/d/Projects/qnx-entries/_data/quiet-car-voice/film`.

[The first frame](00-opening.png) shows Soft glass at 5 km/h with the engine running. [At eight seconds](08-waveform.png), the waveform shows the recorded City hum tone. City hum rises from 330 Hz to 350 Hz as the speed reaches 10 km/h. The [startup still](01-startup.png) comes from the previous cut.

The results card says it was measured on a QEMU test machine. The guard takeover terminal now carries the same label beside its guest count, where the stop to backup time appears ([takeover still](03-backup.png)). The label is drawn by the renderer; the recorded terminal text is unchanged. The current cut was rebuilt from the saved takes for that label only, on 4 Dec 2026; the other stills and the captions came out the same. The [export checks](words-export.txt) cover captions, peak sound level, opening layout and visible text. They also check every frame for error status and check sound and waveform motion throughout the first two seconds. The [capture check](capture-check.txt) and [words scene check](words-check.txt) cover the tones and their timing. The [captions](captions.srt) follow the new cut. The new tests have results from [before](motion-test-before.txt) and [after](motion-test-after.txt) the edit.

## Rebuild from the saved takes

Run from the repository root in the Linux shell. Use a new export folder to keep the saved cuts. The saved studio and terminal take is `take-02`. The words take is `words-04`. Both contain the guest sound recording.

```bash
film_dir=/mnt/d/Projects/qnx-entries/_data/quiet-car-voice/film
work=$(mktemp -d "$film_dir/rebuild.XXXXXX")
mkdir "$work/base" "$work/finished"
python3 -B film/render.py "$film_dir/take-02" "$work/base" "$work/base.mp4"
python3 -B film/words_render.py "$work/base.mp4" "$film_dir/words-04" \
    "$work/finished" "$work/quiet-car-voice-motion.mp4" \
    --source-captions "$work/base/captions.srt"
python3 -B film/check.py "$work/quiet-car-voice-motion.mp4" --evidence "$work/finished"
QCV_TEST_FILM="$work/quiet-car-voice-motion.mp4" \
    python3 -B -m unittest discover -s film -p test_check.py -v
```

The [film guide](../../film/README.md) lists the export needs and how to capture a new take.
