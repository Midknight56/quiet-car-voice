# Guard profile and guest start

The studio replaces `approved.design` each time a design passes its checks. The start script copies the approved file to `active.design` before starting the engine. The engine and guard read that same copy and the same market profile. The guard loads the profile when the engine opens a session and keeps it through a lost engine. Saving a new design leaves the running session on its original profile.

Run `scripts/run.sh GUEST` on a booted guest. It starts vehicle signals, the guard, the engine, then the studio. It prints the studio address. The first run uses the glass preset. Later runs keep the saved design. After saving a design, run the same command again to use it. The guest script also has a `restart-engine` action when the guard and studio should keep running.

The default sends audio to files in the guest. With `--sound`, a build with device playback uses `pcm:pcmPreferredp` and needs a guest booted with sound directed to a WAV file. The earlier build prints that sound output is unavailable and uses capture files.

The host case checks both market profiles and checks that a failed read preserves the last valid profile. T10 saves the US design with Windows line endings while the UN engine runs. It checks silence at 25 km/h when the UN engine stops, and backup sound at 20 km/h after it stops. A new engine on the same guard uses the US profile. T10 checks silence at 31 km/h, backup sound as speed drops to 25 km/h, and backup sound when the US engine stops at 25 km/h.

The before and after logs are in this folder.
