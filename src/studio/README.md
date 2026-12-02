# Quiet Car Voice studio

The studio serves a private designer page. Both presets use the project design reader and checker. A successful check replaces the approved design file. A refusal keeps the saved design. The engine reads that file when it starts.

## Run the page

Build from the worktree in WSL.

```bash
source ~/qnx800/qnxsdp-env.sh
bash scripts/build.sh
bash src/studio/build.sh
```

Put the studio program, page files, presets and market profiles in one guest folder. Start the vehicle service first. Start the studio from that folder.

```sh
./avas-studio 8080 . approved.design engine.pcm guard.pcm
```

Use `qvm info qcv-pkg-g` to read `port8080`. Open `http://127.0.0.1:PORT/`. Use the local port forward. The service has no sign in.

Start the engine with the approved design and matching profile. This example uses the Soft glass preset. Give the guard its own capture file. Use the file paths supplied to the studio. Restart the engine to use a newly saved design.

```sh
./avas-engine engine.pcm 120 approved.design un_r138_01.profile
```

## Read the page

The controls write one complete vehicle record. The page shows the record the service reads back. The page keeps the selection fresh while it holds the record.

The chart starts with a measured design preview. After a drive change, the studio checks a fresh window from the engine capture against the expected sound and the earlier capture. It reports the time from vehicle acceptance to observation of the matching window. The value includes the sample window and the status poll. A matching window needs a distinct change in pitch or digital level. The guard status follows writes to its backup file.

The sheet lists project rules, the measurement source and the spectrum. A physical test with a calibrated speaker is needed for an acoustic result.
