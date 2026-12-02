# First checks, entry 4 (summary; full results in `first-checks/`)

| Check | Result | What it changes |
| --- | --- | --- |
| 4-C1 entry 5's driver plays a tone from C with libasound | waits for entry 5 test T2 | |
| 4-C2 two programs play at once through the software mixer | waits for entry 5 test T2 | |
| 4-C3 block timing in the guest under a CPU hog | running (l1-sol-e) | |
| 4-C4 small model writes a design file from words | PASS. Guest: `llama.cpp-0.0.9006-r1` and `llama.cpp-extras` from QNX's 8.0.3 extra repo (not in the 8.0.5 lists), Qwen2.5 0.5B Instruct Q4 (Apache 2.0) with a GBNF grammar: 6 of 6 valid files, 9.50 to 24.10 s, 11.04 s at priority 8. Host: 6 of 6, 6.31 to 7.68 s. The CPU back end needed the optional Vulkan plug in moved aside on the guest's own overlay. Full: `first-checks/4-C4.md`. | Run the AI designer on the guest (plan decision holds); the page says it runs on QNX. Under a minute each, so the page shows a wait. Use a grammar so output always parses. 4-H must set priority with `nice`/`on` checked by reading it back (the first try left it at 10). |
