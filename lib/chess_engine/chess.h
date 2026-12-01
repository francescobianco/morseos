/*
 * MorseOS chess engine: 0x88 board, legal move generation, alpha-beta search with captures in
 * quiescence, bounded by time and nodes. No drawing, no hardware: portable to every port.
 */
#ifndef CHESS_H
#define CHESS_H

#include "tl_common.h"

enum { CH_EMPTY, CH_P, CH_N, CH_B, CH_R, CH_Q, CH_K };
#define CH_BLACK    8               /* colour bit of a piece, and chess_t.side for black */
#define CH_TYPE(p)  ((p) & 7)
#define CH_COLOR(p) ((p) & 8)
#define CH_SQ(file, rank) ((rank) * 16 + (file))  /* file, rank 0..7 (a1 = 0, h8 = 0x77) */
#define CH_FILE(sq) ((sq) & 7)
#define CH_RANK(sq) ((sq) >> 4)
#define CH_NONE     0x80            /* no square (en passant) */

#define CHF_CAPTURE 1
#define CHF_EP      2
#define CHF_CASTLE  4
#define CHF_DOUBLE  8

typedef struct {
    u8 from, to;
    u8 promo;  /* CH_N..CH_Q, 0 = none */
    u8 flags;  /* CHF_* */
} ch_move_t;

typedef struct {
    u8 board[128];
    u8 side;    /* 0 = white to move, CH_BLACK = black */
    u8 castle;  /* 1 white O-O, 2 white O-O-O, 4 black O-O, 8 black O-O-O */
    u8 ep;      /* square behind a pawn that just moved two, CH_NONE otherwise */
    u8 king[2]; /* white, black */
    u16 halfmove, fullmove;
} chess_t;

#define CH_MAX_MOVES 128

void chess_init(chess_t *c);                      /* the starting position */
int  chess_fen(chess_t *c, const char *fen);      /* 0 = loaded, -1 = not understood */
int  chess_legal(chess_t *c, ch_move_t *list, int max);  /* legal moves of the side to move */
void chess_play(chess_t *c, ch_move_t m);         /* play a legal move */
int  chess_in_check(const chess_t *c);            /* the side to move is in check */
/* Best move for the side to move: iterative deepening until time_ms or max_nodes runs out,
 * the move of the last complete depth. Returns 0 when there is no legal move. depth and
 * nodes (may be 0) get what was reached. */
int  chess_think(chess_t *c, u32 time_ms, u32 max_nodes, ch_move_t *best, int *depth, u32 *nodes);
u32  chess_perft(chess_t *c, int depth);          /* leaf count, to test the move generator */

#endif
