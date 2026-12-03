# Service launch order

The check reads a log kept in guest memory, so each boot starts with an empty log. The two order checks kept the same guest disk. Installing twice left one startup entry.

## Before installation

```text
Active guests before boot: 9
T12 FAIL: no service launch log from this boot
Test exit: 1
Active guests after check: 10
```

## Engine launched first

For this check, the engine launch line was moved above the vehicle launch line.

```text
Active guests before boot: 10
Boot log:
engine
vehicle
guard
T12 FAIL: expected vehicle, guard, engine in that order
Test exit: 1
Active guests after check: 11
```

## Vehicle launched first

The original script was restored before this boot. The vehicle was serving engine reads at priority 60. The test also found sound data in the engine file.

```text
Active guests before boot: 11
Boot log:
vehicle
guard
engine
vehicle priority 60
guard priority 62
engine priority 60
T12 PASS: service launch order and priorities
Test exit: 0
Active guests after check: 10
```

The guest was stopped after the check.
