#include "i2cbb.h"
#include "clock.h"

#define HALF_US 20

static gpio_pin_e sda, scl;

void WaitUs(uint32_t us);

static void release(gpio_pin_e p) {
    hal_gpio_pin_init(p, GPIO_INPUT);
    hal_gpio_pull_set(p, GPIO_PULL_UP_S);
}

static void low(gpio_pin_e p) {
    hal_gpio_pin_init(p, GPIO_OUTPUT);
    hal_gpio_write(p, 0);
}

static void dly(void) { WaitUs(HALF_US); }

static void start(void) {
    release(sda); release(scl); dly();
    low(sda); dly();
    low(scl); dly();
}

static void stop(void) {
    low(sda); dly();
    release(scl); dly();
    release(sda); dly();
}

static int put(uint8 b) {
    for (int i = 7; i >= 0; i--) {
        if (b >> i & 1) release(sda); else low(sda);
        dly();
        release(scl); dly();
        low(scl);
    }
    release(sda); dly();
    release(scl); dly();
    int ack = !hal_gpio_read(sda);
    low(scl); dly();
    return ack;
}

static uint8 get(int ack) {
    uint8 b = 0;
    release(sda);
    for (int i = 0; i < 8; i++) {
        dly();
        release(scl); dly();
        b = b << 1 | (hal_gpio_read(sda) ? 1 : 0);
        low(scl);
    }
    if (ack) low(sda); else release(sda);
    dly();
    release(scl); dly();
    low(scl); dly();
    release(sda);
    return b;
}

int i2cbb_begin(gpio_pin_e d, gpio_pin_e c) {
    sda = d;
    scl = c;
    release(sda);
    release(scl);
    WaitUs(200);
    if (!hal_gpio_read(scl))
        return 0;
    for (int i = 0; i < 9 && !hal_gpio_read(sda); i++) {   // device stuck mid-byte
        low(scl); dly();
        release(scl); dly();
    }
    stop();
    return hal_gpio_read(sda) && hal_gpio_read(scl);
}

void i2cbb_end(void) {
    hal_gpio_pin_init(sda, GPIO_INPUT);
    hal_gpio_pull_set(sda, GPIO_FLOATING);
    hal_gpio_pin_init(scl, GPIO_INPUT);
    hal_gpio_pull_set(scl, GPIO_FLOATING);
}

int i2cbb_probe(uint8 addr) {
    start();
    int ack = put(addr << 1);
    stop();
    return ack;
}

int i2cbb_read(uint8 addr, uint8 reg, uint8 *buf, int n) {
    start();
    int ok = put(addr << 1) && put(reg);
    if (ok) {
        start();
        ok = put(addr << 1 | 1);
        for (int i = 0; ok && i < n; i++)
            buf[i] = get(i < n - 1);
    }
    stop();
    return ok;
}

int i2cbb_write(uint8 addr, uint8 reg, uint8 val) {
    start();
    int ok = put(addr << 1) && put(reg) && put(val);
    stop();
    return ok;
}
