/* lib/display for the emulator: same interface as st7735.c, the panel is a framebuffer. */
#include "st7735.h"
#include "drivers/5316/clock.h"
#include "emu.h"

lcd_cfg_t lcd = {26, 1, 80, 160, MADCTL_MY | MADCTL_MX | MADCTL_BGR, 1};
static const lcd_board_t board = {1, "EMULATORE"};
const lcd_board_t *lcd_board = &board;

void lcd_init(void) {
    sleep_us(645 * 1000);  /* the real init sequence takes this long */
    emu_panel_init(lcd.width, lcd.height);
}

void lcd_apply(void) {}
void lcd_backlight(int on) { emu_panel_backlight(on); }

void lcd_sleep(int sleep) {
    static int asleep;
    if (sleep == asleep) return;
    asleep = sleep;
    sleep_us((sleep ? 5 : 10) * 1000);
}

void lcd_fill(int x, int y, int w, int h, u16 color) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > lcd.width) w = lcd.width - x;
    if (y + h > lcd.height) h = lcd.height - y;
    if (w <= 0 || h <= 0) return;
    emu_panel_fill(x, y, w, h, color);
}

static u16 blend(u16 fg, u16 bg, int a) {  /* a = 0..15, as on the devices */
    int r = ((bg >> 11) * (15 - a) + (fg >> 11) * a) / 15;
    int g = (((bg >> 5) & 63) * (15 - a) + ((fg >> 5) & 63) * a) / 15;
    int b = ((bg & 31) * (15 - a) + (fg & 31) * a) / 15;
    return r << 11 | g << 5 | b;
}

/* 4-bit antialiased bitmap, run-length coded by tools/mkassets.py; whole bitmap on screen */
void lcd_blit_rle(int x, int y, int w, int h, const u8 *code, u16 fg, u16 bg) {
    u32 n = (u32)w * h, i = 0;
    if (x < 0 || y < 0 || x + w > lcd.width || y + h > lcd.height)
        return;
    while (i < n) {
        u8 b = *code++;
        u32 k = b < 0x80 ? (b & 0x3F) + 1 : (b & 7) + 1;
        u16 col = blend(fg, bg, b < 0x80 ? (b & 0x40 ? 15 : 0) : b >> 3 & 15);
        for (; k && i < n; k--, i++)
            emu_panel_fill(x + (int)(i % w), y + (int)(i / w), 1, 1, col);
    }
}
