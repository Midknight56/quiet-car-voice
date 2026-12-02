# Sound design file, version 0.1

A text file describes one sound for one market. Use UTF8 text, one key and value per line, with an equals sign between them. A line starting with `#` is a comment. Ignore blank lines and outer spaces. Use a period for decimals. Readers must reject unknown keys, missing fields, duplicate scalar fields, nonfinite numbers and extra tokens. Key order is free. Layer order is significant.

```text
version=0.1
name=Soft glass
market=un_r138_01
layer=tone,220,220,-18
layer=tone,880,880,-24
layer=noise,1000,2000,-36
pitch_pct_per_kmh=1.0
level_db_per_kmh=0.1
peak_limit_dbfs=-3
```

| Key | Meaning |
| --- | --- |
| `name` | 1 to 63 UTF8 bytes after trimming. No control characters. |
| `market` | Selects `un_r138_01` or `us_fmvss_141`. The matching profile supplies the market limits. |
| `layer` | Repeat 1 to 8 times. Fields are kind, lower Hz, upper Hz and digital level at 5 km/h. A tone uses equal frequencies. Noise uses a strictly increasing band. Both edges must be positive and below 24000 Hz. Level is at most 0 dB relative to digital full scale. |
| `pitch_pct_per_kmh` | Percent of the reference frequency added per km/h. Use a linear law. At speed v, multiply the reference frequency by `1 + slope * (v - 5) / 100`. Apply to both edges. |
| `level_db_per_kmh` | Add `slope * (v - 5)` to each layer level. Convert to linear gain as `10^(level / 20)`. |
| `peak_limit_dbfs` | Maximum absolute output sample level relative to full scale, at most 0 dB. This is the designer's digital ceiling for the selected market. |

Use speed magnitude in km/h for both laws. Gear identifies reverse. Check that the resulting frequencies and levels stay in range over the chosen profile. The example sets synthesis parameters. It has no acoustic test result.

## Market profile file

Open `profiles/<market>.profile` using the market identifier. It uses the same scalar syntax. Required keys are `version`, `market` and `speed_max_kmh`, which is inclusive. When present, `speed_min_exclusive_kmh` gives an open lower limit. The other numeric keys have the names and units in `avas_profile`. `pause_prohibited` takes `true` or `false`. An absent number is unknown. An absent switch is unknown. Unknown rules must be shown as unchecked on a sheet.

The active numbers come from checked rows in the entry fact sheet, section F A. Notes marked `HELPER ONLY` never enter the checker. The UN file describes UN R138, 01 series. The US file describes US FMVSS 141. A measured digital level needs speaker calibration and a physical test before anyone can report an acoustic level at the car.

## Text designer input

The first host probe produced a short five line draft. Package `4-H` translates those fields into this format with an explicit market, level law and ceiling. The reader and checker must accept the complete design before the engine can use it. A parsed draft alone is insufficient.
