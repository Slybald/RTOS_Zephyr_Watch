/*
 * Backlight control for the Adafruit TFT shield.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef BACKLIGHT_H
#define BACKLIGHT_H

#include <stdbool.h>

int backlight_init(void);
void backlight_set_enabled(bool enabled);
bool backlight_is_available(void);

#endif /* BACKLIGHT_H */
