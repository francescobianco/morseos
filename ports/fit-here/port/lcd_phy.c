// Fit-Here panel (80x160 TFT, 16-bit pixels), bit-banged on the pins found with
// tools/fh_display_search.py. Same driver as firmware/demo, plus the st7735.h interface MorseOS
// uses. Written straight to the port register, about ten times faster than hal_gpio_write.
#include "app.h"
#include "st7735.h"
#include "drivers/5316/clock.h"

#define TFT_RST   GPIO_P01
#define TFT_SCK   GPIO_P31
#define TFT_MOSI  GPIO_P25
#define TFT_DC    GPIO_P00
#define TFT_CS    GPIO_P02         // always selected: low
#define TFT_LIGHT GPIO_P34

// 0xc8 = MY + MX + BGR: rotated 180 degrees from the demo, so the top of the screen is away from
// the touch zone (2026-11-30). The glass is centred in the 132x162 memory: the offsets stay 26,1.
lcd_cfg_t lcd = {26, 1, 80, 160, 0xc8, 1};
static const lcd_board_t board = {1, "FIT-HERE"};
const lcd_board_t *lcd_board = &board;

__ATTR_SECTION_SRAM__ static void lcd_byte(u8 value) {
    volatile uint32_t *port = &AP_GPIO->swporta_dr;
    uint32_t idle = *port & ~(BIT(TFT_SCK) | BIT(TFT_MOSI));
    for (int bit = 7; bit >= 0; bit--) {
        uint32_t out = (value >> bit) & 1 ? idle | BIT(TFT_MOSI) : idle;
        *port = out;
        *port = out | BIT(TFT_SCK);
        *port = out;
    }
}

__ATTR_SECTION_SRAM__ static void lcd_dc(int data) {
    if (data)
        AP_GPIO->swporta_dr |= BIT(TFT_DC);
    else
        AP_GPIO->swporta_dr &= ~BIT(TFT_DC);
}

__ATTR_SECTION_SRAM__ void lcd_hw_command(u8 cmd, const u8 *args, int count) {
    lcd_dc(0);
    lcd_byte(cmd);
    lcd_dc(1);
    for (int i = 0; i < count; i++)
        lcd_byte(args[i]);
    lcd_dc(0);
}

__ATTR_SECTION_SRAM__ void lcd_hw_repeat(u8 hi, u8 lo, u32 count) {
    while (count--) {
        lcd_byte(hi);
        lcd_byte(lo);
    }
}

__attribute__((noinline)) __ATTR_SECTION_SRAM__ void lcd_hw_window(u8 x, u8 y, u8 w, u8 h) {
    u8 columns[4] = {0, x, 0, (u8)(x + w - 1)};
    u8 rows[4] = {0, y, 0, (u8)(y + h - 1)};
    lcd_hw_command(0x2a, columns, 4);
    lcd_hw_command(0x2b, rows, 4);
    lcd_hw_command(0x2c, 0, 0);
    lcd_dc(1);
}

// Colours came out inverted and with red and blue swapped without 21 and bit 3 of 36.
void lcd_init(void) {
    u8 colmod = 0x05, madctl = lcd.madctl;
    static const u8 gamma_pos[16] = {0x02, 0x1c, 0x07, 0x12, 0x37, 0x32, 0x29, 0x2d,
                                     0x29, 0x25, 0x2b, 0x39, 0x00, 0x01, 0x03, 0x10};
    static const u8 gamma_neg[16] = {0x03, 0x1d, 0x07, 0x06, 0x2e, 0x2c, 0x29, 0x2d,
                                     0x2e, 0x2e, 0x37, 0x3f, 0x00, 0x00, 0x02, 0x10};
    hal_gpio_write(TFT_CS, 0);
    hal_gpio_write(TFT_RST, 0);
    hal_gpio_write(TFT_SCK, 0);
    hal_gpio_write(TFT_MOSI, 0);
    hal_gpio_write(TFT_DC, 0);
    sleep_us(20000);
    hal_gpio_write(TFT_RST, 1);
    sleep_us(120000);
    lcd_hw_command(0x11, 0, 0);          // sleep out
    sleep_us(120000);
    lcd_hw_command(lcd.invert ? 0x21 : 0x20, 0, 0);
    lcd_hw_command(0x3a, &colmod, 1);    // 16 bit per pixel
    lcd_hw_command(0x36, &madctl, 1);    // BGR panel
    lcd_hw_command(0xe0, gamma_pos, 16); // without these, mid tones come out too dark
    lcd_hw_command(0xe1, gamma_neg, 16);
    lcd_hw_command(0x29, 0, 0);          // display on
    hal_gpio_write(TFT_LIGHT, 1);
}

void lcd_backlight(int on) { hal_gpio_write(TFT_LIGHT, on ? 1 : 0); }

void lcd_sleep(int sleep) {
    static int asleep;
    if (sleep == asleep)
        return;
    asleep = sleep;
    lcd_hw_command(sleep ? 0x10 : 0x11, 0, 0);   // SLPIN / SLPOUT: the panel keeps its image
    sleep_us((sleep ? 5 : 10) * 1000);
}

// clip to the glass and open the window; 0 = nothing to draw
static int window(int *px, int *py, int *pw, int *ph) {
    int x = *px, y = *py, w = *pw, h = *ph;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > lcd.width) w = lcd.width - x;
    if (y + h > lcd.height) h = lcd.height - y;
    if (w <= 0 || h <= 0)
        return 0;
    lcd_hw_window(x + lcd.colstart, y + lcd.rowstart, w, h);
    *px = x; *py = y; *pw = w; *ph = h;
    return 1;
}

void lcd_fill(int x, int y, int w, int h, u16 color) {
    if (window(&x, &y, &w, &h))
        lcd_hw_repeat(color >> 8, color, (u32)w * h);
}

static u16 blend(u16 fg, u16 bg, int a) {  // a = 0..15
    int r = ((bg >> 11) * (15 - a) + (fg >> 11) * a) / 15;
    int g = (((bg >> 5) & 63) * (15 - a) + ((fg >> 5) & 63) * a) / 15;
    int b = ((bg & 31) * (15 - a) + (fg & 31) * a) / 15;
    return r << 11 | g << 5 | b;
}

// 4-bit antialiased bitmap, run-length coded by lt716's tools/mkassets.py; whole bitmap on screen
void lcd_blit_rle(int x, int y, int w, int h, const u8 *code, u16 fg, u16 bg) {
    u16 pal[16];
    u32 n = (u32)w * h;
    if (x < 0 || y < 0 || x + w > lcd.width || y + h > lcd.height)
        return;
    if (!window(&x, &y, &w, &h))
        return;
    for (int i = 0; i < 16; i++)
        pal[i] = blend(fg, bg, i);
    while (n) {
        u8 b = *code++;
        u32 k = b < 0x80 ? (b & 0x3F) + 1 : (b & 7) + 1;
        u16 col = pal[b < 0x80 ? (b & 0x40 ? 15 : 0) : b >> 3 & 15];
        if (k > n)
            k = n;
        n -= k;
        lcd_hw_repeat(col >> 8, col, k);
    }
}
