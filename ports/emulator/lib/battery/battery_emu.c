/* lib/battery for the emulator: same gauge as battery.c, the ADC is the GUI slider. */
#include "battery.h"
#include "drivers/5316/clock.h"
#include "emu.h"

static u32 pin_vbat_mv = 3900, pin_charger_mv;
static u32 vbat_mv = 4000, charger_mv;

void battery_emu_set(uint32_t mv, int charging) {
    pin_vbat_mv = mv;
    pin_charger_mv = charging ? 5000 : 0;
}

void battery_update(void) {
    vbat_mv = pin_vbat_mv;
    charger_mv = pin_charger_mv;
}

void battery_poll(void) {
    static u32 t_last;
    static int started;
    if (!started || clock_time_exceed(t_last, 30 * 1000 * 1000)) {
        started = 1;
        t_last = clock_time();
        battery_update();
    }
}

u32 battery_mv(void) { return vbat_mv; }

int battery_charging(void) { return charger_mv >= 4400 && charger_mv <= 6500; }
int battery_full(void) { return battery_charging() && vbat_mv >= 4150; }
int battery_level(void) { return battery_pct(vbat_mv, battery_charging(), battery_full()); }
u32 battery_adc_mv(u32 pin) { (void)pin; return 0; }

int battery_pct(u32 v, int is_charging, int is_full) {  /* same curve as the devices */
    static const u16 mv[] = {3500, 3600, 3700, 3800, 3900, 4000, 4100, 4200};
    static const u8 pct[] = {5, 15, 30, 50, 65, 80, 90, 100};
    if (is_charging) {
        if (is_full)
            return 100;
        v = v > 120 ? v - 120 : 0;
    }
    if (v < mv[0])
        return v > 3300 ? (int)((v - 3300) * 5 / 200) : 0;
    for (int i = 1; i < 8; i++)
        if (v < mv[i])
            return pct[i - 1] + (int)((v - mv[i - 1]) * (pct[i] - pct[i - 1]) / (mv[i] - mv[i - 1]));
    return is_charging ? 99 : 100;
}
