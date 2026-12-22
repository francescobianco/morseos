/*
 * MorseOS framework for [options] ui = watch: the watch face alone, for the longest battery
 * life. No Morse, no menus, no key events: a touch lights the screen, which goes dark again
 * WATCH_TIMEOUT seconds after the release. Nothing is drawn in the dark: the face is redrawn
 * on wake-up, before the backlight, so the port can sleep for as long as mos_screen_on() is 0
 * and only has to wake on the touch key. The emergency exit to the updater stays in the port,
 * as with the full interface, and shows the same red screen here.
 */
#include "mos.h"
#include "font.h"
#include "st7735.h"
#include "drivers/5316/clock.h"

#define WATCH_TIMEOUT 5   /* seconds, when the home app has no timeout_s */

static void (*buzz_cb)(int ms);
static void (*notify_cb)(const u8 *pkt, int len);
static const mos_app_t *home_app;
static int screen_on, pressed, emergency, connected, rssi_dbm = -127, vibration = 1;
static char peer[4];
static u32 t_press, t_activity;

u32  mos_ms_since(u32 t) { return (clock_time() - t) / (sys_tick_per_us * 1000); }
void mos_set_vibration(int on) { vibration = on ? 1 : 0; }
int  mos_vibration(void) { return vibration; }
void mos_buzz(int ms) { if (buzz_cb && vibration) buzz_cb(ms); }
void mos_buzz_always(int ms) { if (buzz_cb) buzz_cb(ms); }
void mos_notify(const u8 *pkt, int len) { if (notify_cb) notify_cb(pkt, len); }
int  mos_connected(void) { return connected; }
const char *mos_peer(void) { return peer; }
void mos_set_rssi(int dbm) { rssi_dbm = dbm; }
int  mos_rssi(void) { return rssi_dbm; }
u32  mos_press_ms(void) { return pressed ? mos_ms_since(t_press) : 0; }
int  mos_screen_on(void) { return screen_on; }
int  mos_active(const mos_app_t *a) { return a == home_app; }

void mos_set_connected(int on) {
    connected = on;
    if (!on) peer[0] = 0;
}

void mos_set_peer(const char *name) {
    int n = 0;
    for (; name && *name && n < 3; name++) {
        char c = *name;
        if (c >= 'a' && c <= 'z') c -= 32;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) peer[n++] = c;
    }
    peer[n] = 0;
}

int mos_signal_bars(void) {
    if (!connected) return 0;
    if (rssi_dbm >= -60) return 4;
    if (rssi_dbm >= -70) return 3;
    if (rssi_dbm >= -80) return 2;
    if (rssi_dbm >= -90) return 1;
    return 0;
}

char *mos_num(char *p, u32 v, int width) {
    char t[10];
    int n = 0;
    do t[n++] = '0' + v % 10, v /= 10; while (v);
    while (n < width) t[n++] = '0';
    while (n) *p++ = t[--n];
    *p = 0;
    return p;
}

void mos_center_text(int y, const char *s, int scale, u16 fg) {
    font_text((lcd.width - font_width(s, scale)) / 2, y, s, scale, fg, C_BLACK);
}

/* ------------------------------------------------------------------ screen */

void mos_redraw(void) {
    if (screen_on && !emergency && home_app && home_app->draw) home_app->draw();
}

/* dark -> lit: panel awake, the face drawn with the time of now, then the backlight */
void mos_wake(void) {
    if (!screen_on) {
        lcd_sleep(0);
        screen_on = 1;
        mos_redraw();
        lcd_backlight(1);
    }
    t_activity = clock_time();
}

static void sleep_screen(void) {
    screen_on = 0;
    lcd_backlight(0);
    lcd_sleep(1);
}

/* there is nowhere else to go: every way leads to the watch face */
void mos_home(void) { mos_redraw(); }
void mos_open(const mos_app_t *app) { (void)app; mos_redraw(); }
void mos_menu(const char *name) { (void)name; mos_redraw(); }
void mos_back(void) { mos_redraw(); }

static void red_line(int y, const char *s, u16 col) {
    font_text((lcd.width - font_width(s, 1)) / 2, y, s, 1, col, C_RED);
}

/* stage 0 = gone (redraw), 1 = key still held, 2 = released: taps counted so far */
void mos_emergency_warning(int stage, int taps) {
    emergency = stage;
    if (!stage) {
        mos_wake();
        mos_redraw();
        return;
    }
    if (stage == 1) {
        if (!screen_on) lcd_sleep(0);
        lcd_fill(0, 0, lcd.width, lcd.height, C_RED);
        red_line(40, "AGGIORNAMENTO", C_WHITE);
        red_line(64, "RILASCIA", C_YELLOW);
        red_line(76, "E TOCCA", C_YELLOW);
        red_line(88, "3 VOLTE", C_YELLOW);
        red_line(120, "ALTRO:", C_WHITE);
        red_line(132, "ANNULLA", C_WHITE);
        screen_on = 1;
        lcd_backlight(1);
        t_activity = clock_time();
    } else {
        int i;
        lcd_fill(0, 100, lcd.width, 12, C_RED);
        for (i = 0; i < 3; i++)
            lcd_fill(16 + i * 18, 102, 12, 8, i < taps ? C_WHITE : C_GREY);
    }
}

/* ------------------------------------------------------------------ init / poll */

void mos_init(void (*buzz)(int ms), void (*notify)(const u8 *pkt, int len)) {
    int i;
    buzz_cb = buzz;
    notify_cb = notify;
    for (i = 0; i < mos_entry_count; i++)
        if (mos_entries[i].app->flags & MOS_F_HOME) home_app = mos_entries[i].app;
    if (home_app && home_app->enter) home_app->enter();
    screen_on = 0;
    mos_wake();
}

void mos_poll(int touched) {
    if (touched != pressed) {
        pressed = touched;
        if (touched) {
            t_press = clock_time();
            mos_wake();
        }
        t_activity = clock_time();
    }
    if (!screen_on || emergency) return;
    if (home_app && home_app->tick) home_app->tick();
    if (!pressed && mos_ms_since(t_activity) >
                    1000 * (u32)(home_app && home_app->timeout_s ? home_app->timeout_s
                                                                 : WATCH_TIMEOUT))
        sleep_screen();
}
