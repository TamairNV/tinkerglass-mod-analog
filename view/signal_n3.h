/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* N3 signal meter: analog-n3's compute_rssi_dbm calibration for the CP's mean envelope peak.
 * peak is the FM8 frame's out_mean_abs (unbounded envelope mean, not the 12-bit G3 frame peak);
 * gain_db is the viewer's CH1 gain in dB (mapped to the RFIC table index);
 * ch0_att_db10 is the hook's learned CH0 AGC attenuation relative to idx 4, in 0.1 dB. */
#ifndef ANALOG_SIGNAL_N3_H
#define ANALOG_SIGNAL_N3_H

#include <math.h>
#include "../hook/n3gain.h"

static inline int n3_signal_dbm(int peak, int gain_db, int ch0_att_db10)
{
    const int idx = (int)n3gain_index_for_db(gain_db);
    const int ch1 = idx >= 13 ? -5 : (12 - idx) * 2;
    int dbm = -112 + (int)lrint(20.0 * log10((double)(peak < 1 ? 1 : peak) * 6.0 + 1.0)) - 10 + ch1
              + (ch0_att_db10 + (ch0_att_db10 >= 0 ? 5 : -5)) / 10;
    if (dbm < -115) dbm = -115;
    if (dbm > -20) dbm = -20;
    return dbm;
}

#endif /* ANALOG_SIGNAL_N3_H */
