# Quiet Car Voice film

The film opens on a fresh QNX guest. It shows the terminal while the vehicle signals, guard and engine start. The title appears over the live session.

The studio runs on guest port 8080. The browser records the forwarded page without a window or speaker output. It sets 5 km/h, selects City hum and checks that the studio saved it. The engine loads the saved design live. The browser then sets 10, 15 and 20 km/h through the same slider and waits for the vehicle record after each change. The spectrum on the page is the design preview. The soundtrack comes from the guest sound device.

The terminal capture keeps the original output and the time of each update. The film renders these updates in order. It shows the guest prompt, the system version, service startup, the engine stop and the original guard log. The stop interval uses the time recorded by the stop command and the time of the first backup write. The guest count comes from the machine list taken before the stop.

The stereo recording uses the same guest and the same take. The edit aligns the recording with the five engine tones and the change to the two backup tones. The final table uses pitches measured on both recorded channels. The edit trims and pads with silence where needed. The export checks the actual peak and checks the tones again.

[Captions](../evidence/film/captions.srt) follow the words and times in the film. [Startup](../evidence/film/01-startup.png), [studio](../evidence/film/02-studio.png) and [backup](../evidence/film/03-backup.png) come from the finished live scenes. The [capture check](../evidence/film/capture-check.txt) gives the measured values. The [word check](../evidence/film/word-check.txt) reads one frame every two seconds.

## Repeat

Run this in the Linux shell from the repository root. Set the sound driver folder as described in [Build and run](../BUILD.md). Use the headless browser from the studio test or set `QCV_FILM_BROWSER` to a compatible browser binary. The capture needs the terminal recorder, image library, terminal renderer and terminal driver installed. The export needs the video encoder, media probe, text reader and DejaVu fonts. Use a fresh guest name and a fresh take folder on each run.

```bash
source ~/qnx800/qnxsdp-env.sh
export QCV_SOUND_DIR=/mnt/d/Projects/qnx-entries/qnx-virtio-snd/build
film_dir=/mnt/d/Projects/qnx-entries/_data/quiet-car-voice/film
bash film/capture.sh quiet-car-voice-g8 "$film_dir/take-03"
python3 -B film/render.py "$film_dir/take-03" evidence/film "$film_dir/quiet-car-voice.mp4"
python3 -B film/check.py "$film_dir/quiet-car-voice.mp4" --evidence evidence/film
python3 -B -m unittest discover -s film -p test_check.py -v
```

The capture script stops its guest before the export. Keep the raw take and film in the media folder outside the repository.
