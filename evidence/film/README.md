# Quiet Car Voice film

| Item | Value |
| --- | --- |
| Export | `quiet-car-voice-words.mp4` |
| Length | 69.67 seconds |
| Size | 2,410,851 bytes |
| SHA256 | `56306b2e57aa8f5f33e8e8156d060612a4aef5297c046648e8e58378c0c54fea` |
| Media folder | `/mnt/d/Projects/qnx-entries/_data/quiet-car-voice/film` |
| Previous cut | `quiet-car-voice-words-v1.mp4` in the same folder |

[Opening at 3 seconds](00-opening.png) shows the studio and the guest terminal during startup. [Opening at 8 seconds](08-waveform.png) shows the waveform during the recorded Soft glass tone.

The [export checks](words-export.txt) cover captions, sound level, opening layout and visible text. The [capture check](capture-check.txt) and [words scene check](words-check.txt) cover the tones and their timing. The [comparison](opening-compare.txt) checks the finished film against the previous cut. The [captions](captions.srt) keep their original words and times.

## Rebuild from the saved takes

Run from the repository root in the Linux shell. Use a new export folder so the two finished cuts stay in place. The saved studio and terminal take is `take-02`. The words take is `words-04`. Both contain the guest sound recording.

```bash
film_dir=/mnt/d/Projects/qnx-entries/_data/quiet-car-voice/film
work=$(mktemp -d "$film_dir/rebuild.XXXXXX")
mkdir "$work/base" "$work/finished"
python3 -B film/render.py "$film_dir/take-02" "$work/base" "$work/base.mp4"
python3 -B film/words_render.py "$work/base.mp4" "$film_dir/words-04" \
    "$work/finished" "$work/quiet-car-voice-words.mp4" \
    --source-captions "$work/base/captions.srt"
python3 -B film/check.py "$work/quiet-car-voice-words.mp4" --evidence "$work/finished"
QCV_TEST_FILM="$work/quiet-car-voice-words.mp4" \
    python3 -B -m unittest discover -s film -p test_check.py -v
```

The [film guide](../../film/README.md) lists the export needs and how to capture a new take.
