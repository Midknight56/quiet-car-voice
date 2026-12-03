# UN R138, 01 series

Soft glass uses version 0.1. The meter reads samples from a file.
Its levels are digital. A calibrated physical test is needed for acoustic levels.

| Scenario | Engine capture |
| --- | --- |
| Reverse at 5 km/h | Sound at 440 Hz |
| Ready in drive at standstill | Silence |
| Park with an injected speed of 5 km/h | Silence |
| Drive at 20 km/h | Sound at 506 Hz |
| Drive above 20 km/h | Silence. T6 checks the backup file separately. |
| Drive at 25 km/h while the studio selects the US profile | The current capture stays silent. The next capture uses the new profile. |

| Item | Status |
| --- | --- |
| Project band check | Checked at design approval |
| Pitch rise and low band | Checked from the design |
| Lower and upper speed bounds | Configured in the profile |
| Pause | Profile says prohibited. Vehicle behaviour is unchecked. |
| Standstill permission, acoustic minima and band table values | Open: needs source check |
| Actual forward and reverse acoustic levels | Open: needs source check. A physical test is needed. |

The engine and backup results for the latest run are in the T6 output.
