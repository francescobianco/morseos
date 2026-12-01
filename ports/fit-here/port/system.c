// MorseOS system services on the Fit-Here: time base, wall clock, battery.
#include "app.h"
#include "adc.h"
#include "wallclock/wallclock.h"
#include "drivers/5316/clock.h"
#include "rtc.h"
#include "battery.h"

// ---- time base: hal_systick() counts 625 us slots and keeps running through sleep

u32 clock_time(void) { return hal_systick() * 625u; }

int clock_time_exceed(u32 ref, u32 us) { return clock_time() - ref > us; }

void sleep_us(u32 us) {
    u32 start = clock_time();
    while (clock_time() - start < us)
        ;
}

// ---- wall clock (lib/wallclock), lost on reset like on the LT716

static u32 boot_tick;

static u32 days_from_civil(int y, int m, int d) {   // days since 1970-01-01
    y -= m <= 2;
    int era = y / 400;
    int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (u32)(era * 146097 + doe - 719468);
}

void rtc_poll(void) { (void)wallclock_now(); }   // keeps the tick counter from wrapping unseen

void rtc_set(int year, int month, int day, int hour, int min, int sec) {
    wallclock_set(days_from_civil(year, month, day) * 86400u + hour * 3600u + min * 60u + sec);
}

void rtc_get_ago(u32 ago_s, rtc_time_t *t) {
    wallclock_tm_t tm;
    wallclock_split(wallclock_now() - ago_s, &tm);
    t->year = tm.year;
    t->month = tm.month;
    t->day = tm.day;
    t->hour = tm.hour;
    t->min = tm.min;
    t->sec = tm.sec;
    t->wday = tm.wday;
}

void rtc_get(rtc_time_t *t) { rtc_get_ago(0, t); }

int rtc_is_set(void) { return wallclock_valid(); }

u32 rtc_uptime(void) {
    static u32 seconds, last;   // hal_systick() wraps every 31 days: count in steps
    u32 now = hal_systick();
    if (!boot_tick)
        boot_tick = last = now ? now : 1;
    seconds += (now - last) / 1600;
    last = now - (now - last) % 1600;
    return seconds;
}

// ---- battery: P14 through the stock divider (x 5.5454) into the ADC, charger on P15 (pull-down)

#define ADC_SAMPLES 32
#define ADC_TIMEOUT_US 100000
#define DIVIDER_X10000 55454u

static adc_Cfg_t adc_cfg = {
    .channel = ADC_BIT(ADC_CH2P_P14),
    .is_continue_mode = FALSE,
    .is_differential_mode = 0x00,
    .is_high_resolution = ADC_BIT(ADC_CH2P_P14),
};
static uint16_t adc_samples[ADC_SAMPLES];
static uint8 adc_count;
static volatile bool adc_done;
static bool ready;
static u32 vbat_mv, last_update;
static int charging;

static void adc_event(adc_Evt_t *ev) {
    if (ev->type != HAL_ADC_EVT_DATA || ev->ch != ADC_CH2P_P14)
        return;
    adc_count = ev->size > ADC_SAMPLES ? ADC_SAMPLES : ev->size;
    for (int i = 0; i < adc_count; i++)
        adc_samples[i] = ev->data[i];
    adc_done = true;
}

void battery_update(void) {
    if (!ready) {
        hal_gpio_pin_init(GPIO_P15, GPIO_INPUT);
        hal_gpio_pull_set(GPIO_P15, GPIO_PULL_DOWN);
        hal_adc_init();
        ready = true;
    }
    last_update = clock_time();
    charging = hal_gpio_read(GPIO_P15);
    adc_done = false;
    if (hal_adc_config_channel(adc_cfg, adc_event) != 0 || hal_adc_start() != 0)
        return;
    u32 start = clock_time();
    while (!adc_done && clock_time() - start < ADC_TIMEOUT_US)
        ;
    hal_adc_stop();
    if (adc_done)
        vbat_mv = (u32)hal_adc_value_cal(ADC_CH2P_P14, adc_samples, adc_count, 1, 0) *
                  DIVIDER_X10000 / 10000;
}

void battery_poll(void) {
    if (!ready || clock_time() - last_update > 30000000u)
        battery_update();
}

u32 battery_mv(void) { return vbat_mv; }
int battery_charging(void) { return charging; }
int battery_full(void) { return charging && vbat_mv >= 4150; }   // not measured to the end yet
int battery_level(void) { return battery_pct(vbat_mv, charging, battery_full()); }
u32 battery_adc_mv(u32 pin) { (void)pin; return 0; }

int battery_pct(u32 v, int is_charging, int is_full) {   // same curve as the LT716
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

// ---- the libc the portable sources use (the build links no C library)

#include <stddef.h>

void *memmove(void *dst, const void *src, size_t n) {
    unsigned char *d = dst;
    const unsigned char *s = src;
    if (d < s)
        while (n--)
            *d++ = *s++;
    else
        while (n--)
            d[n] = s[n];
    return dst;
}
