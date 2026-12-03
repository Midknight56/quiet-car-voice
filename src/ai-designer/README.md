# Text designer

Build from the project root in Ubuntu. Source the installed kit before building the guest command.

```bash
mkdir -p build/host build/x86_64
bash src/ai-designer/build.sh host build/host/avas-designer
source ~/qnx800/qnxsdp-env.sh
bash src/ai-designer/build.sh qnx build/x86_64/avas-designer
```

Pass the five lines of a completed model draft. The draft can use Unix or Windows line endings. The caller supplies `host` when the model ran on the host and `guest` when it ran on the guest. Pass the profile for the selected market.

```sh
avas-designer guest draft.txt profiles/un_r138_01.profile active.design
```

The command translates the tones and noise to layers. It treats the levels in the draft as digital levels at 5 km/h. It adds a level rise of 0.1 dB per km/h and a peak ceiling of minus 3 dB relative to digital full scale. Both values come from the project design example.

The project reader and checker validate the staged file. A successful check replaces the active file in one step. A refusal gives a reason and leaves the active file in place. The engine can read the accepted file on its next session. This check is digital. Acoustic levels still require a calibrated speaker and a physical test.

The first line is `# proposal_source=host` or `# proposal_source=guest`. The page can read that line to show **Model on host** or **Model on guest**. Use the same file for the label and the design so they refer to the same proposal.

Use the request entry point when a generator is available.

```sh
sh src/ai-designer/retry.sh ./avas-designer guest profiles/un_r138_01.profile active.design "A warm hum" ./generate
```

The generator receives the request and the refusal reason as its last two arguments. The reason is empty on the first call. The generator writes only the five draft lines to its output. If the checker refuses the first draft, the generator gets one more call with the reason. The checker reviews the new draft before it can replace the active design.

The request check can refuse a brief before generation. It looks for phrases that ask for silence, exclude other sounds, require a fixed pitch, or ask for a shopping list. The draft checker applies on both attempts. The request entry point returns 0 for acceptance, 1 for refusal, and 2 for a generator or command error.
