#include "dsp.h"

double avas_pitch_hz(double base_hz, double slope_pct, double speed_kmh)
{
    return base_hz * (1.0 + slope_pct * (speed_kmh - 5.0) / 100.0);
}

double avas_level_dbfs(double base_dbfs, double slope_db, double speed_kmh)
{
    return base_dbfs + slope_db * (speed_kmh - 5.0);
}
