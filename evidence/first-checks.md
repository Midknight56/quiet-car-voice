# First checks, entry 4 (summary; full results in `first-checks/`)

| Check | Result | What it changes |
| --- | --- | --- |
| 4-C1 entry 5's driver plays a tone from C with libasound | waits for entry 5 test T2 | |
| 4-C2 two programs play at once through the software mixer | waits for entry 5 test T2 | |
| 4-C3 block timing in the guest under a CPU hog | running (l1-sol-e) | |
| 4-C4 small model writes a design file from words | PARTIAL. Host: Qwen2.5 0.5B Instruct Q4 (Apache 2.0, 491,400,032 bytes) with a GBNF grammar gave 6 of 6 valid files, 6.31 to 7.68 s each, 6.50 s at low priority. Guest not run yet (no machine slot). `llama.cpp` is in the 8.0.3 extra repo, not in the 8.0.5 lists. Full: `first-checks/4-C4.md`. Guest part running (l1-sol-a). | The plan's fallback (model on the host) already works. The design format needs a grammar so output always parses. |
