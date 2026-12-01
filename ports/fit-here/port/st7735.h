/* The st7735.h interface MorseOS draws through, on the Fit-Here panel (port/lcd_phy.c).
 * Coordinates are on the 80x160 glass; lcd.colstart/rowstart place it in panel memory. */
#ifndef ST7735_H
#define ST7735_H

#include "tl_common.h"

typedef struct {
    u8 colstart, rowstart, width, height, madctl, invert;
} lcd_cfg_t;
extern lcd_cfg_t lcd;

typedef struct {
    u8 band;
    const char *name;
} lcd_board_t;
extern const lcd_board_t *lcd_board;   /* always set on this port, for INFO */

#define RGB565(r, g, b) ((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
#define C_BLACK  0x0000
#define C_WHITE  0xFFFF
#define C_RED    0xF800
#define C_GREEN  0x07E0
#define C_BLUE   0x001F
#define C_YELLOW 0xFFE0
#define C_GREY   0x4208

void lcd_init(void);
void lcd_backlight(int on);
void lcd_sleep(int sleep);
void lcd_fill(int x, int y, int w, int h, u16 color);
void lcd_blit_rle(int x, int y, int w, int h, const u8 *code, u16 fg, u16 bg);

/* raw access for main.c (BLE drawing commands, emergency screen), panel memory coordinates */
void lcd_hw_command(u8 cmd, const u8 *args, int count);
void lcd_hw_window(u8 x, u8 y, u8 w, u8 h);   /* leaves the controller in memory write */
void lcd_hw_repeat(u8 hi, u8 lo, u32 count);

#endif
