# Quiet Car Voice film

The film opens on a fresh QNX guest. It shows the terminal while the vehicle signals, guard and engine start. The title appears over the live session.

The studio runs on guest port 8080. The browser records the forwarded page without a window or speaker output. It sets 5 km/h, selects City hum and checks that the studio saved it. The engine loads the saved design live. The browser then sets 10, 15 and 20 km/h through the same slider and waits for the vehicle record after each change. The spectrum on the page is the design preview. The soundtrack comes from the guest sound device.

The terminal capture keeps the original output and the time of each update. The film renders these updates in order. It shows the guest prompt, the system version, service startup, the engine stop and the original guard log. The stop interval uses the time recorded by the stop command and the time of the first backup write. The guest count comes from the machine list taken before the stop.

The stereo recording uses the same guest and the same take. The edit aligns the recording with the five engine tones and the change to the two backup tones. The final table uses pitches measured on both recorded channels. The edit trims and pads with silence where needed. The export checks the actual peak and checks the tones again.

The words scene follows the guard takeover. A separate fresh QNX guest shows the description in a terminal and runs a small language model with the five line grammar. The recording keeps each piece of terminal output at its recorded pace. The edit cuts a silent wait before the draft and marks the cut on screen. The checker saves the accepted design. The engine plays it at 5 km/h. The same guest sound device supplies the audio for this scene. The checker refuses the draft with the noise band removed. A byte comparison confirms the active design stays the same.

The edit inserts this scene before the original table and preserves the original live picture. It aligns the new device recording with the engine cue and checks both pitches on both channels of the finished film. The final table keeps the measurements from the first take.

[Captions](../evidence/film/captions.srt) follow the words and times in the film. [Startup](../evidence/film/01-startup.png), [studio](../evidence/film/02-studio.png), [backup](../evidence/film/03-backup.png) and [words](../evidence/film/04-words.png) come from the finished live scenes. The [first capture check](../evidence/film/capture-check.txt), [words scene check](../evidence/film/words-check.txt) and [export check](../evidence/film/words-export.txt) give the measured values. The [word check](../evidence/film/word-check.txt) reads one frame every two seconds.

## Repeat

Run this in the Linux shell from the repository root. The saved words take used sound driver revision `55833d1`. The commands build that revision in a temporary folder. The capture needs the terminal recorder, image library, terminal renderer and terminal driver installed. The export needs the video encoder, media probe, text reader and DejaVu fonts. Use a fresh guest name and a fresh take folder on each run.

```bash
source ~/qnx800/qnxsdp-env.sh
sound_src=$(mktemp -d)
git -C /mnt/d/Projects/qnx-entries/qnx-virtio-snd archive 55833d1 | tar -x -C "$sound_src"
bash "$sound_src/scripts/build.sh"
export QCV_SOUND_DIR="$sound_src/build"
film_dir=/mnt/d/Projects/qnx-entries/_data/quiet-car-voice/film
bash film/capture-words.sh quiet-car-voice-g25 "$film_dir/words-next"
python3 -B film/words_render.py "$film_dir/quiet-car-voice.mp4" "$film_dir/words-next" \
    evidence/film "$film_dir/quiet-car-voice-words.mp4"
python3 -B film/check.py "$film_dir/quiet-car-voice-words.mp4" --evidence evidence/film
python3 -B -m unittest discover -s film -p test_check.py -v
```

The words capture checks the pinned model with the project fetch script. By default it keeps the checked model in the media folder. Set `QCV_FILM_MODEL_CACHE` to the folder of an existing copy to reuse it. The capture script stops its guest before the export. Keep raw takes and finished films in the media folder outside the repository.

To rebuild the original film, use the headless browser from the studio test or set `QCV_FILM_BROWSER` to a compatible browser binary. Run `film/capture.sh` with a fresh guest and take folder. Run `film/render.py` with that take, a separate evidence folder and a new original film path. Pass that folder's captions to `film/words_render.py` with `--source-captions`. The insert uses the start of the original final table as its cut point.
