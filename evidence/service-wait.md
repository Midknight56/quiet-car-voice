# Programs wait for their services (lead note 5)

Engine waits for `/dev/vehicle` and the guard name; the replay writer waits for `/dev/vehicle` (50 ms steps, 8 s limit, `include/avas_wait.h`). Host case 4-W: a missing path fails after its deadline (not at once), a path made 0.3 s later opens.

Guest, engine started 1 s before vehicle signals and guard (11 guests up):
```text
engine started before vehicle and guard: exit=0 bytes=384000
engine blocks=375 speed_milli_kmh=13750 elapsed_ns=2000776439 late_blocks=0 worst_late_ns=0
```

Then S0 PASS (11 guests) and T4 PASS (10 guests), fresh guests.
