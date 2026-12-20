// SPDX-License-Identifier: MIT
#ifndef ANALOG_COLOUR_H
#define ANALOG_COLOUR_H

/* Zero initialisation restores the original picture. Gains are offsets from 100%. */
typedef struct {
    int preserve_hue, reduce_rainbows;
    int saturation, contrast, shadows, highlights;
    int shift;   /* horizontal displacement of colour in 640-wide pixels, positive right */
} cvbs_colour_t;

#endif
