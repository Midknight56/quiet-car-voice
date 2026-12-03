# US FMVSS 141

City hum uses version 0.1. The meter reads samples from a file.
Its levels are digital. A calibrated physical test is needed for acoustic levels.

| Scenario | Engine capture |
| --- | --- |
| Reverse at 5 km/h | Sound at 330 Hz |
| Ready in drive at standstill | Sound at 310.2 Hz |
| Park with an injected speed of 5 km/h | Silence |
| Drive at 25 km/h after the profile change | Sound at 409.2 Hz |
| Drive at 30 km/h | Sound at 429 Hz |
| Drive above 30 km/h | Silence. T6 checks the backup file separately. |

| Item | Status |
| --- | --- |
| Project band check | Checked at design approval |
| Upper speed bound | Configured in the profile |
| Lower speed bound, pitch rise, low band and pause | Open: needs source check |
| Standstill requirement and acoustic band table options | Open: needs source check |
| Acoustic limit and actual acoustic levels | Open: needs source check |

The engine and backup results for the latest run are in the T6 output.
