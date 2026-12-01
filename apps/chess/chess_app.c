/*
 * GIOCHI > SCACCHI: white against the engine (lib/chess_engine), moves typed in Morse.
 *
 * Type the arrival square (E4). If one move goes there it lights up green: a long press plays
 * it, a new letter starts again. If more pieces can go there they light up blue: type the
 * departure square, or only its file or rank. A piece letter first narrows it too (NF3:
 * N R Q K; B is always a file). Castling = the king's square (G1), promotion = queen.
 * ---- deletes the last letter, a long press with nothing to play clears what was typed.
 * When the game is over a long press starts a new one. Hold 3 s to leave: the game stays.
 */
#include "mos.h"
#include "font.h"
#include "morse.h"
#include "st7735.h"
#include "chess.h"
#include "drivers/5316/clock.h"

#define BOARD_Y   11
#define SQ        10
#define MOVES_Y   93
#define INPUT_Y   113
#define PATTERN_Y 131
#define HINT_Y    142   /* the key light is at the bottom, from 153 */

#define THINK_MS     1500   /* engine time per move (the watchdog allows 8 s) */
#define THINK_NODES  60000
#define THINK_WAIT   300    /* ms between the player's move on screen and the engine's search */

#define C_LIGHT  RGB565(200, 200, 170)
#define C_DARK   RGB565(110, 140, 80)
#define C_LIGHT_LAST RGB565(230, 220, 110)
#define C_DARK_LAST  RGB565(170, 165, 50)
#define C_SEL    RGB565(60, 200, 60)
#define C_CAND   RGB565(70, 130, 230)
#define C_OUTLINE_B RGB565(170, 170, 170)

enum { PLAY, THINK, OVER };

/* 8 x 8 pieces, MSB = left column; drawn with a one-pixel outline in a 10 x 10 square */
static const u8 sprites[6][8] = {
    {0x00, 0x18, 0x3C, 0x3C, 0x18, 0x3C, 0x7E, 0x00},  /* pawn */
    {0x10, 0x38, 0x7C, 0xDC, 0x1C, 0x3C, 0x7E, 0x00},  /* knight */
    {0x10, 0x38, 0x6C, 0x7C, 0x38, 0x10, 0x7C, 0x00},  /* bishop */
    {0xDB, 0xFF, 0x7E, 0x3C, 0x3C, 0x7E, 0xFF, 0x00},  /* rook */
    {0x18, 0x99, 0xDB, 0x7E, 0x3C, 0x3C, 0x7E, 0x00},  /* queen */
    {0x18, 0x7E, 0x18, 0x3C, 0x7E, 0x7E, 0xFF, 0x00},  /* king */
};

static chess_t game;
static int started, phase;
static ch_move_t legal[CH_MAX_MOVES];
static int nlegal;
static char buf[6];
static int nbuf;
static int pending = -1;          /* index in legal[] of the move shown green */
static u8 cand[CH_MAX_MOVES];     /* legal[i] matches what was typed */
static int ncand;
static ch_move_t last[2];         /* the last move of white, of black */
static u8 have_last[2];
static u32 t_phase;
static u8 shown_piece[64];        /* what each square shows, to redraw only the changes */
static u16 shown_bg[64];
static u8 board_valid;

/* ------------------------------------------------------------------ board */

static int idx64(int sq) { return CH_RANK(sq) * 8 + CH_FILE(sq); }

static u16 square_bg(int sq) {
    int dark = (CH_FILE(sq) + CH_RANK(sq)) % 2 == 0, i;
    int mover = game.side ? 0 : 1;  /* the last move made: by the side not to move */
    if (pending >= 0 && (legal[pending].from == sq || legal[pending].to == sq)) return C_SEL;
    if (pending < 0 && ncand > 1)
        for (i = 0; i < nlegal; i++)
            if (cand[i] && legal[i].from == sq) return C_CAND;
    if (have_last[mover] && (last[mover].from == sq || last[mover].to == sq))
        return dark ? C_DARK_LAST : C_LIGHT_LAST;
    return dark ? C_DARK : C_LIGHT;
}

static int sprite_bit(const u8 *s, int x, int y) {
    x--;
    y--;
    if (x < 0 || x > 7 || y < 0 || y > 7) return 0;
    return s[y] >> (7 - x) & 1;
}

static u16 pixel(const u8 *s, int x, int y, u16 fg, u16 ol, u16 bg) {
    if (sprite_bit(s, x, y)) return fg;
    if (sprite_bit(s, x - 1, y) || sprite_bit(s, x + 1, y) || sprite_bit(s, x, y - 1) ||
        sprite_bit(s, x, y + 1))
        return ol;
    return bg;
}

static void draw_square(int sq, int p, u16 bg) {
    int x = CH_FILE(sq) * SQ, y = BOARD_Y + (7 - CH_RANK(sq)) * SQ, row;
    const u8 *s;
    u16 fg, ol;
    if (!p) {
        lcd_fill(x, y, SQ, SQ, bg);
        return;
    }
    s = sprites[CH_TYPE(p) - 1];
    fg = CH_COLOR(p) ? C_BLACK : C_WHITE;
    ol = CH_COLOR(p) ? C_OUTLINE_B : C_BLACK;
    for (row = 0; row < SQ; row++) {
        int col = 0;
        while (col < SQ) {  /* runs of one colour: a fill each */
            u16 c = pixel(s, col, row, fg, ol, bg);
            int end = col + 1;
            while (end < SQ && pixel(s, end, row, fg, ol, bg) == c) end++;
            lcd_fill(x + col, y + row, end - col, 1, c);
            col = end;
        }
    }
}

static void draw_board(void) {
    int sq;
    for (sq = 0; sq < 128; sq++) {
        int i, p;
        u16 bg;
        if (sq & 0x88) {
            sq += 7;
            continue;
        }
        i = idx64(sq);
        p = game.board[sq];
        bg = square_bg(sq);
        if (board_valid && shown_piece[i] == p && shown_bg[i] == bg) continue;
        draw_square(sq, p, bg);
        shown_piece[i] = p;
        shown_bg[i] = bg;
    }
    board_valid = 1;
}

/* ------------------------------------------------------------------ text */

static char *square_name(char *p, int sq) {
    *p++ = 'A' + CH_FILE(sq);
    *p++ = '1' + CH_RANK(sq);
    return p;
}

static void move_text(char *p, ch_move_t m) {
    if (m.flags & CHF_CASTLE) {
        const char *s = m.to > m.from ? "O-O" : "O-O-O";
        while (*s) *p++ = *s++;
    } else {
        p = square_name(p, m.from);
        *p++ = m.flags & CHF_CAPTURE ? 'X' : '-';
        p = square_name(p, m.to);
    }
    *p = 0;
}

static void line(int y, const char *s, u16 col) {
    lcd_fill(0, y, lcd.width, 8, C_BLACK);
    if (s) mos_center_text(y, s, 1, col);
}

static void draw_status(void) {
    const char *s = "TOCCA A TE";
    u16 col = C_WHITE;
    if (phase == THINK) {
        s = "PENSO...";
        col = C_YELLOW;
    } else if (phase == OVER) {
        col = C_YELLOW;
        if (!chess_in_check(&game)) s = "PATTA";
        else s = game.side ? "MATTO: VINCI" : "MATTO: PERDI";
    } else if (chess_in_check(&game)) {
        s = "SCACCO!";
        col = C_RED;
    }
    line(1, s, col);
}

static void draw_moves(void) {
    int i;
    for (i = 0; i < 2; i++) {
        char t[16] = "TU ", *p = t + 3;
        if (i) t[0] = 'I', t[1] = 'O';
        if (have_last[i]) move_text(p, last[i]);
        else t[0] = 0;
        line(MOVES_Y + i * 10, t, i ? C_YELLOW : C_WHITE);
    }
}

static void draw_input(void) {
    lcd_fill(0, INPUT_Y, lcd.width, 16, C_BLACK);
    if (nbuf) mos_center_text(INPUT_Y, buf, 2, pending >= 0 ? C_GREEN : C_WHITE);
}

static void draw_hint(void) {
    const char *s = "SCRIVI CASA";
    if (phase == OVER) s = "TIENI: ANCORA";
    else if (phase == THINK) s = "";
    else if (pending >= 0) s = "TIENI: GIOCA";
    else if (ncand > 1) s = "DA DOVE?";
    line(HINT_Y, s, C_GREY);
}

static void draw_all_text(void) {
    draw_status();
    draw_moves();
    draw_input();
    draw_hint();
}

/* ------------------------------------------------------------------ game */

static void refresh_legal(void) {
    nlegal = chess_legal(&game, legal, CH_MAX_MOVES);
}

static void clear_input(void) {
    int i;
    nbuf = 0;
    buf[0] = 0;
    pending = -1;
    ncand = 0;
    for (i = 0; i < CH_MAX_MOVES; i++) cand[i] = 0;
}

static void after_move(void) {
    refresh_legal();
    clear_input();
    if (!nlegal) phase = OVER;
}

static void new_game(void) {
    chess_init(&game);
    have_last[0] = have_last[1] = 0;
    phase = PLAY;
    started = 1;
    after_move();
}

static void play(ch_move_t m) {
    int who = game.side ? 1 : 0;
    chess_play(&game, m);
    last[who] = m;
    have_last[who] = 1;
    after_move();
}

static void refuse(void) {
    mos_buzz(200);
    line(HINT_Y, "NO", C_RED);
    nbuf = 0;
    buf[0] = 0;
    pending = -1;
    ncand = 0;
}

/* what was typed against the legal moves: candidates, the move to play, or a refusal */
static void evaluate(void) {
    const char *r = buf;
    int piece = 0, i, n = 0, to, last_i = -1;
    if (*r == 'N' || *r == 'R' || *r == 'Q' || *r == 'K') {
        piece = *r == 'N' ? CH_N : *r == 'R' ? CH_R : *r == 'Q' ? CH_Q : CH_K;
        r++;
    }
    pending = -1;
    ncand = 0;
    for (i = 0; i < nlegal; i++) cand[i] = 0;
    if (!r[0]) return;
    if (r[0] < 'A' || r[0] > 'H') goto no;
    if (!r[1]) return;
    if (r[1] < '1' || r[1] > '8') goto no;
    to = CH_SQ(r[0] - 'A', r[1] - '1');
    for (i = 0; i < nlegal; i++) {
        ch_move_t m = legal[i];
        int f = CH_FILE(m.from), k = CH_RANK(m.from);
        if (m.to != to || (m.promo && m.promo != CH_Q)) continue;
        if (piece && CH_TYPE(game.board[m.from]) != piece) continue;
        if (r[2] && !(r[2] >= 'A' && r[2] <= 'H' ? f == r[2] - 'A' : k == r[2] - '1')) continue;
        if (r[2] && r[3] && k != r[3] - '1') continue;
        cand[i] = 1;
        n++;
        last_i = i;
    }
    ncand = n;
    if (!n) goto no;
    if (n == 1) pending = last_i;
    return;
no:
    refuse();
}

/* ------------------------------------------------------------------ app */

static void enter(void) {
    if (!started) new_game();
    clear_input();
    board_valid = 0;
}

static void draw(void) {
    lcd_fill(0, 0, lcd.width, lcd.height, C_BLACK);
    board_valid = 0;
    draw_board();
    draw_all_text();
}

static void tick(void) {
    if (phase != THINK || mos_press_ms() || mos_ms_since(t_phase) < THINK_WAIT) return;
    {
        ch_move_t m;
        int depth;
        u32 nodes;
        if (chess_think(&game, THINK_MS, THINK_NODES, &m, &depth, &nodes)) {
            play(m);
            if (phase != OVER) phase = PLAY;
        } else {
            phase = OVER;
        }
        mos_buzz(40);
        draw_board();
        draw_all_text();
    }
}

static void letter(char c) {
    if (phase != PLAY) return;
    if (c == MORSE_BACKSPACE) {
        if (nbuf) buf[--nbuf] = 0;
    } else if (c < '0' || c > 'Z') {
        return;
    } else {
        if (pending >= 0 || nbuf >= (int)sizeof(buf) - 1) clear_input();
        buf[nbuf++] = c;
        buf[nbuf] = 0;
    }
    evaluate();
    draw_board();
    draw_input();
    if (nbuf || pending >= 0) draw_hint();
}

static void pattern(const char *pat) { mos_pattern_at(PATTERN_Y, pat, C_YELLOW, 1); }

/* long press: play the green move, start a new game when it is over, else clear the input */
static void reset(int held) {
    if (!held) return;
    if (phase == OVER) {
        new_game();
        mos_buzz(40);
    } else if (phase == PLAY && pending >= 0) {
        play(legal[pending]);
        mos_buzz(40);
        if (phase != OVER) {
            phase = THINK;
            t_phase = clock_time();
        }
    } else if (phase == PLAY) {
        clear_input();
    }
    draw_board();
    draw_all_text();
}

const mos_app_t app_chess = {
    "chess", MOS_F_MORSE | MOS_F_HOLD_EXIT, 60, enter, draw, tick, 0, letter, pattern, 0, 0,
    reset,
};
