// MorseOS on the Fit-Here, step 5 of TODO_MORSEOS.md: the demo's safety net plus MorseOS, which
// does not start at boot. Advertises as FH-MOS at C0:00:A1:B1:02:64, the demo's address, so the
// tools keep working.
//
// Writes to the control characteristic 4c500002-3731-3500-b000-000000000000:
//   04             back to the PPlusOTA updater
//   20 pp lo hi    drive pin Ppp high for lo + hi*256 ms, max 500 (22: low)
//   21 vv          screen light on P34: 01 on, 00 off
//   23             measure: notifies on 4c500003 23, P14 mV lo, hi (ffff = failed), P15
//   25 01 / 25 00  emergency exit on the touch key on / off (on at boot)
//   50 01          start MorseOS (until the next reset). The touch key then feeds it.
//   51 t0 t1 t2 t3 set the clock: local time in seconds since 1970, little-endian
//   52 hh mm dd    alarm at hh:mm (binary), days dd: bit 0 Monday .. bit 6 Sunday, 7f every day,
//                  00 once; same time = change its days. Notifies 52 00, or 52 ee (full, bad)
//   53 hh mm       remove that alarm: notifies 53 00, or 53 ee (not found)
//   54             remove all alarms: notifies 54 00
//   55             list: notifies 55, hh mm dd for each alarm (by time), ff
//                  Alarms (at most 8) live in RAM: lost on reset, and they ring only once the
//                  clock is set. Ringing: SVEGLIA, a vibration every 1.5 s, a touch stops it.
//   60 dd cc       I2C scan, SDA Pdd, SCL Pcc: notifies 60, each address that answers, ff
//                  (60 ee ff: a line stays low, not a bus)
//   61 dd cc aa rr nn  read nn (1..16) registers from rr of device aa: notifies 61 then the
//                  bytes, or 61 ee on no answer
//   62 dd cc aa rr vv  write vv to register rr: notifies 62 00, or 62 ee
//                  I2C pins allowed: P11 P16 P17 P18 P20 P24 P26 P27 P32 P33
//   7f a5 / 7f 5a  hang / processor exception in the main loop, to test the watchdog
//   40..45         drawing, as in firmware/demo (40 init, 41 raw command, 42 fill, 43 window,
//                  44 pixels, 45 notifies 45 once drawn); MorseOS pauses while they run
//
// Safety, as in the demo: OTA mode armed first, then the watchdog (8 s), fed only here in
// app_update. The emergency exit on the key works with MorseOS running and takes over the screen.
// No flash writes. P07 (test mode) and P09/P10 (UART) can't be driven.
#include "app.h"
#include "ble/ble.h"
#include "ble/services.h"
#include "OSAL.h"
#include "watchdog.h"
#include "wallclock/wallclock.h"
#include "st7735.h"
#include "mos.h"
#include "rtc.h"
#include "battery.h"
#include "i2cbb.h"
#include "alarms.h"
#include "alarm.h"

#define OTA_MODE_REG (*(volatile uint32_t *)0x4000f034)
#define MS_TO_TICKS(ms) ((ms) * 8 / 5)   // hal_systick() counts 625 us slots
#define MAX_PULSE_MS 500
#define VIBRATOR_PIN 23   // P23, PWM channel 0 in the stock code

extern uint8 ownPublicAddr[6];

static const struct {
    uint8 number;
    gpio_pin_e pin;
} pins[] = {
    {0, GPIO_P00},   {1, GPIO_P01},   {2, GPIO_P02},   {3, GPIO_P03},   {11, GPIO_P11},
    {14, GPIO_P14},  {15, GPIO_P15},  {16, GPIO_P16},  {17, GPIO_P17},  {18, GPIO_P18},
    {20, GPIO_P20},  {23, GPIO_P23},  {24, GPIO_P24},  {25, GPIO_P25},  {26, GPIO_P26},
    {27, GPIO_P27},  {31, GPIO_P31},  {32, GPIO_P32},  {33, GPIO_P33},  {34, GPIO_P34},
};

static volatile bool want_updater, want_hang, want_fault, want_power, want_mos, want_time;
static volatile uint8 want_emergency = 0xff;
static volatile bool want_pulse;
static volatile uint8 pulse_number, pulse_level;
static volatile uint16 pulse_ms;
static volatile uint32_t time_value;
static volatile uint8 i2c_cmd[6], i2c_len;   // pending 60..62 command, i2c_len 0 = none
static volatile uint8 alarm_cmd[4], alarm_len;   // pending 52..55 command, 0 = none

static bool pulsing;
static gpio_pin_e pulse_pin;
static uint32_t pulse_start, pulse_ticks;
static uint32_t last_second;

static bool mos_running, mos_dirty;   // dirty: redraw once the screen is ours again

// Drawing commands wait here: the panel is driven from the main loop, not from the BLE task.
#define CMD_SIZE 20
#define CMD_SLOTS 32
#define FILL_SLICE 132   // pixels per pass of the main loop, so the BLE task keeps running

static uint8 cmd_queue[CMD_SLOTS][CMD_SIZE];
static uint8 cmd_len[CMD_SLOTS];
static volatile uint8 cmd_head, cmd_tail;
static uint32_t fill_left;
static uint8 fill_hi, fill_lo;

__attribute__((noinline)) __ATTR_SECTION_SRAM__ static void cmd_push(const uint8 *data, uint8 len) {
    uint8 next = (cmd_head + 1) % CMD_SLOTS;
    if (next == cmd_tail || len > CMD_SIZE)
        return;
    for (uint8 i = 0; i < len; i++)
        cmd_queue[cmd_head][i] = data[i];
    cmd_len[cmd_head] = len;
    cmd_head = next;
}

__attribute__((noinline)) __ATTR_SECTION_SRAM__ static void on_command(const uint8 *data, uint8 len) {
    if (data[0] >= 0x40 && data[0] <= 0x45) {
        cmd_push(data, len);
    } else if (data[0] == 0x04) {
        want_updater = true;
    } else if (data[0] == 0x50 && len == 2 && data[1] == 0x01) {
        want_mos = true;
    } else if (data[0] == 0x51 && len == 5) {
        time_value = data[1] | data[2] << 8 | data[3] << 16 | (uint32_t)data[4] << 24;
        want_time = true;
    } else if (data[0] >= 0x52 && data[0] <= 0x55 && len <= 4 && !alarm_len) {
        for (uint8 i = 0; i < len; i++)
            alarm_cmd[i] = data[i];
        alarm_len = len;
    } else if (data[0] >= 0x60 && data[0] <= 0x62 && len <= 6 && !i2c_len) {
        for (uint8 i = 0; i < len; i++)
            i2c_cmd[i] = data[i];
        i2c_len = len;
    } else if (data[0] == 0x7f && len == 2 && data[1] == 0xa5) {
        want_hang = true;
    } else if (data[0] == 0x7f && len == 2 && data[1] == 0x5a) {
        want_fault = true;
    } else if (data[0] == 0x23 && len == 1) {
        want_power = true;
    } else if (data[0] == 0x25 && len == 2) {
        want_emergency = data[1] != 0;
    } else if (data[0] == 0x21 && len == 2) {
        hal_gpio_write(GPIO_P34, data[1] != 0);
    } else if ((data[0] == 0x20 || data[0] == 0x22) && len == 4 && !want_pulse) {
        pulse_level = data[0] == 0x20;
        pulse_number = data[1];
        pulse_ms = data[2] | data[3] << 8;
        want_pulse = true;
    }
}

static int pin_of(uint8 number) {
    for (uint32_t i = 0; i < sizeof(pins) / sizeof(pins[0]); i++)
        if (pins[i].number == number)
            return pins[i].pin;
    return -1;
}

// ---- drawing commands

static void draw_command(const uint8 *d, uint8 len) {
    if (d[0] == 0x40 && len == 1) {
        lcd_init();
    } else if (d[0] == 0x41 && len >= 2) {
        lcd_hw_command(d[1], d + 2, len - 2);
    } else if (d[0] == 0x42 && len == 7) {
        lcd_hw_window(d[1], d[2], d[3], d[4]);
        fill_hi = d[5];
        fill_lo = d[6];
        fill_left = (uint32_t)d[3] * d[4];
    } else if (d[0] == 0x43 && len == 5) {
        lcd_hw_window(d[1], d[2], d[3], d[4]);
    } else if (d[0] == 0x44) {
        for (int i = 1; i + 2 < len; i += 3)
            lcd_hw_repeat(d[i + 1], d[i + 2], d[i]);
    } else if (d[0] == 0x45) {
        svc_event((svc_event_t)0x45);
    }
    mos_dirty = true;
}

// One step per pass: part of a fill, or the next queued command. 1 = the screen is busy.
static bool draw_step(void) {
    if (fill_left) {
        uint32_t n = fill_left > FILL_SLICE ? FILL_SLICE : fill_left;
        lcd_hw_repeat(fill_hi, fill_lo, n);
        fill_left -= n;
        return true;
    }
    if (cmd_tail != cmd_head) {
        draw_command(cmd_queue[cmd_tail], cmd_len[cmd_tail]);
        cmd_tail = (cmd_tail + 1) % CMD_SLOTS;
        return true;
    }
    return false;
}

// ---- replies: notified one byte per pass of the main loop, the link has few buffers

static uint8 out[128];
static uint8 out_len, out_next;

static void out_put(uint8 b) {
    if (out_len < sizeof(out))
        out[out_len++] = b;
}

static void measure_power(void) {
    battery_update();
    uint32_t pin_mv = battery_mv() ? battery_mv() * 10000 / 55454 : 0xffff;
    out_put(0x23);
    out_put(pin_mv);
    out_put(pin_mv >> 8);
    out_put(battery_charging());
}

// ---- I2C, commands 60..62

static int i2c_pin(uint8 number) {
    static const uint8 ok[] = {11, 16, 17, 18, 20, 24, 26, 27, 32, 33};
    for (uint32_t i = 0; i < sizeof(ok); i++)
        if (ok[i] == number)
            return pin_of(number);
    return -1;
}

static void i2c_run(const uint8 *c, uint8 len) {
    int sda = len >= 3 ? i2c_pin(c[1]) : -1, scl = len >= 3 ? i2c_pin(c[2]) : -1;
    out_put(c[0]);
    if (sda < 0 || scl < 0 || sda == scl) {
        out_put(0xee);
        out_put(0xfe);   // refused
        return;
    }
    if (!i2cbb_begin((gpio_pin_e)sda, (gpio_pin_e)scl)) {
        out_put(0xee);
        if (c[0] == 0x60)
            out_put(0xff);
    } else if (c[0] == 0x60 && len == 3) {
        for (uint8 a = 0x08; a < 0x78; a++)
            if (i2cbb_probe(a))
                out_put(a);
        out_put(0xff);
    } else if (c[0] == 0x61 && len == 6 && c[5] >= 1 && c[5] <= 16) {
        uint8 buf[16];
        if (i2cbb_read(c[3], c[4], buf, c[5]))
            for (uint8 i = 0; i < c[5]; i++)
                out_put(buf[i]);
        else
            out_put(0xee);
    } else if (c[0] == 0x62 && len == 6) {
        out_put(i2cbb_write(c[3], c[4], c[5]) ? 0x00 : 0xee);
    } else {
        out_put(0xee);
    }
    i2cbb_end();
}

// ---- alarms, commands 52..55 (run here, in the main loop, which also checks them)

static void alarm_run(const uint8 *c, uint8 len) {
    int ok = 0;
    out_put(c[0]);
    if (c[0] == 0x52 && len == 4 && c[1] < 24 && c[2] < 60 && c[3] <= ALARMS_DAILY) {
        ok = alarms_set(c[1], c[2], c[3]) == 0;
    } else if (c[0] == 0x53 && len == 3) {
        ok = alarms_del(c[1], c[2]) == 0;
    } else if (c[0] == 0x54 && len == 1) {
        alarms_clear();
        ok = 1;
    } else if (c[0] == 0x55 && len == 1) {
        for (int i = 0; i < alarms_count(); i++) {
            const alarm_t *a = alarms_get(i);
            out_put(a->hour);
            out_put(a->min);
            out_put(a->days);
        }
        out_put(0xff);
        return;
    }
    out_put(ok ? 0x00 : 0xee);
    mos_dirty = mos_running;   // the bell on the watch face
}

// ---- vibrator and pin pulses

static void buzz(int ms) {
    if (want_pulse || ms <= 0)
        return;
    pulse_number = VIBRATOR_PIN;
    pulse_level = 1;
    pulse_ms = ms;
    want_pulse = true;
}

static void start_pulse(void) {
    int pin = pin_of(pulse_number);
    if (pin >= 0) {
        pulse_pin = (gpio_pin_e)pin;
        pulse_ticks = MS_TO_TICKS(pulse_ms > MAX_PULSE_MS ? MAX_PULSE_MS : pulse_ms);
        pulse_start = hal_systick();
        hal_gpio_write(pulse_pin, pulse_level);
        pulsing = true;
    }
}

static void pulse_poll(void) {
    if (pulsing && hal_systick() - pulse_start >= pulse_ticks) {
        hal_gpio_write(pulse_pin, 0);
        hal_gpio_pin_init(pulse_pin, GPIO_INPUT);
        hal_gpio_pull_set(pulse_pin, GPIO_FLOATING);
        pulsing = false;
    }
    if (want_pulse) {
        if (!pulsing)
            start_pulse();
        want_pulse = false;
    }
}

// ---- emergency exit to the updater, without BLE (same gesture as on the LT716): held 10 s =
// red screen; release, then 3 taps under 400 ms within 5 s of each other = updater

#define TOUCH_PIN GPIO_P03
#define EM_WARN_MS  10000
#define EM_STUCK_MS 30000
#define EM_TAP_MS   400
#define EM_TAPS_MS  5000

static enum { EM_OFF, EM_IDLE, EM_HELD, EM_COUNT } em_state;
static bool em_pressed, em_valid;
static uint32_t em_edge, em_armed;
static uint8 em_taps;

static void em_screen(uint8 hi, uint8 lo) {
    lcd_hw_window(lcd.colstart, lcd.rowstart, lcd.width, lcd.height);
    fill_hi = hi;
    fill_lo = lo;
    fill_left = (uint32_t)lcd.width * lcd.height;
}

static void em_marks(void) {
    for (int i = 0; i < 3; i++) {
        lcd_hw_window(lcd.colstart + 16 + i * 18, lcd.rowstart + 100, 12, 8);
        lcd_hw_repeat(i < em_taps ? 0xff : 0x42, i < em_taps ? 0xff : 0x08, 12 * 8);
    }
}

static void em_cancel(void) {
    em_valid = false;
    em_state = EM_IDLE;
    em_screen(0, 0);
    mos_dirty = true;
}

static void em_enable(bool on) {
    if (on && em_state == EM_OFF) {
        hal_gpio_pin_init(TOUCH_PIN, GPIO_INPUT);
        hal_gpio_pull_set(TOUCH_PIN, GPIO_PULL_DOWN);
        em_pressed = em_valid = false;
        em_state = EM_IDLE;
    } else if (!on) {
        em_state = EM_OFF;
    }
}

static void em_poll(void) {
    if (em_state == EM_OFF || fill_left)   // while a screen is being painted
        return;
    uint32_t now = hal_systick();
    bool touched = hal_gpio_read(TOUCH_PIN);
    bool released = false;
    uint32_t press_ticks = now - em_edge;
    if (touched != em_pressed) {
        em_pressed = touched;
        em_edge = now;
        released = !touched;
        if (touched) {
            em_valid = true;
            press_ticks = 0;
        }
    }
    if (em_state == EM_IDLE) {
        if (touched && em_valid && press_ticks >= MS_TO_TICKS(EM_WARN_MS)) {
            lcd_init();
            em_screen(0xf8, 0x00);
            buzz(400);
            em_state = EM_HELD;
        }
    } else if (em_state == EM_HELD) {
        if (touched && press_ticks >= MS_TO_TICKS(EM_STUCK_MS)) {
            em_cancel();
        } else if (released) {
            em_taps = 0;
            em_armed = now;
            em_marks();
            em_state = EM_COUNT;
        }
    } else if (released && press_ticks < MS_TO_TICKS(EM_TAP_MS)) {
        em_taps++;
        buzz(40);
        em_marks();
        em_armed = now;
        if (em_taps == 3)
            want_updater = true;
    } else if (released || (touched && press_ticks >= MS_TO_TICKS(EM_TAP_MS)) ||
               (!touched && now - em_armed >= MS_TO_TICKS(EM_TAPS_MS))) {
        em_cancel();
    }
}

// ---- MorseOS

static void mos_notify_none(const u8 *pkt, int len) {
    (void)pkt;
    (void)len;
}

static void mos_start(void) {
    if (mos_running)
        return;
    lcd_init();
    battery_update();
    mos_init(buzz, mos_notify_none);
    mos_running = true;
    mos_dirty = false;
}

static void mos_step(void) {
    mos_set_connected(ble_state() == BLE_CONNECTED);
    if (mos_dirty) {
        mos_dirty = false;
        mos_wake();
        mos_redraw();
    }
    if (alarms_due())
        alarm_ring();
    mos_poll(hal_gpio_read(TOUCH_PIN));
    battery_poll();
}

void app_init(void) {
    static const uint8 addr[6] = {0x64, 0x02, 0xb1, 0xa1, 0x00, 0xc0};

    OTA_MODE_REG = (OTA_MODE_REG & ~0xfu) | 2u;
    watchdog_config(WDG_8S);
    osal_memcpy(ownPublicAddr, addr, sizeof(addr));
    ble_set_name("FH-MOS");
    svc_init(on_command);
    em_enable(true);
}

void app_update(void) {
    hal_watchdog_feed();
    if (want_updater)
        hal_system_soft_reset();
    while (want_hang)
        ;
    if (want_fault)
        __asm volatile ("udf #0");
    if (want_time) {
        want_time = false;
        wallclock_set(time_value);
        mos_dirty = mos_running;
    }
    bool busy = draw_step();
    if (want_power) {
        want_power = false;
        measure_power();
    } else if (i2c_len) {
        uint8 c[6];
        for (uint8 i = 0; i < i2c_len; i++)
            c[i] = i2c_cmd[i];
        i2c_run(c, i2c_len);
        i2c_len = 0;
    } else if (alarm_len) {
        uint8 c[4];
        for (uint8 i = 0; i < alarm_len; i++)
            c[i] = alarm_cmd[i];
        alarm_run(c, alarm_len);
        alarm_len = 0;
    } else if (out_next < out_len) {
        svc_event((svc_event_t)out[out_next++]);
        if (out_next == out_len)
            out_next = out_len = 0;
    }
    if (want_emergency != 0xff) {
        em_enable(want_emergency);
        want_emergency = 0xff;
    }
    em_poll();
    if (want_mos) {
        want_mos = false;
        mos_start();
    }
    if (mos_running && !busy && !fill_left && (em_state == EM_IDLE || em_state == EM_OFF))
        mos_step();
    pulse_poll();
    if (hal_systick() - last_second >= 1600) {
        last_second = hal_systick();
        rtc_poll();
        svc_battery_set(battery_mv() ? battery_level() : 0);
    }
}
