// Software I2C for finding and reading the sensors (heart rate, accelerometer). Open drain: a
// line is pulled low or released to the internal pull-up, never driven high. About 25 kHz.
#ifndef I2CBB_H
#define I2CBB_H

#include "types.h"
#include "gpio.h"

// Takes the two pins; 0 if a line stays low (not a bus, or a device stuck: tried to clock it out)
int i2cbb_begin(gpio_pin_e sda, gpio_pin_e scl);
void i2cbb_end(void);                       // both pins back to floating inputs
int i2cbb_probe(uint8 addr);                // 1 = acknowledged
int i2cbb_read(uint8 addr, uint8 reg, uint8 *buf, int n);   // 1 = ok
int i2cbb_write(uint8 addr, uint8 reg, uint8 val);

#endif
