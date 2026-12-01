/* Host test of lib/chess: perft counts of the standard test positions, and a timed search.
 * Built and run by `make chess-test` in ports/emulator. */
#include <stdio.h>
#include <time.h>
#include "chess.h"

u32 clock_time(void) {  /* microseconds, as on the Fit-Here */
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u32)(t.tv_sec * 1000000u + t.tv_nsec / 1000);
}
int clock_time_exceed(u32 ref, u32 us) { return clock_time() - ref > us; }

static const struct { const char *name, *fen; int depth; u32 want[5]; } cases[] = {
    {"start", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 4,
     {20, 400, 8902, 197281}},
    {"kiwipete", "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4,
     {48, 2039, 97862, 4085603}},
    {"pos3", "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, {14, 191, 2812, 43238, 674624}},
    {"pos4", "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4,
     {6, 264, 9467, 422333}},
    {"pos5", "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4,
     {44, 1486, 62379, 2103487}},
};

int main(void) {
    int fails = 0;
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        chess_t c;
        chess_fen(&c, cases[i].fen);
        for (int d = 1; d <= cases[i].depth; d++) {
            u32 n = chess_perft(&c, d);
            int ok = n == cases[i].want[d - 1];
            fails += !ok;
            printf("%-9s d%d %9u %s\n", cases[i].name, d, n, ok ? "ok" : "WRONG");
        }
    }
    /* mate in one: Qh5xf7# after 1.e4 e5 2.Bc4 Nc6 3.Qh5 Nf6?? */
    chess_t c;
    ch_move_t m;
    int depth;
    u32 nodes;
    chess_fen(&c, "r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4");
    chess_think(&c, 1500, 30000, &m, &depth, &nodes);
    int mate = m.from == CH_SQ(7, 4) && m.to == CH_SQ(5, 6);
    fails += !mate;
    printf("mate in 1: %c%d-%c%d depth %d nodes %u %s\n", 'a' + CH_FILE(m.from),
           CH_RANK(m.from) + 1, 'a' + CH_FILE(m.to), CH_RANK(m.to) + 1, depth, nodes,
           mate ? "ok" : "WRONG");
    chess_init(&c);
    u32 t = clock_time();
    chess_think(&c, 1500, 30000, &m, &depth, &nodes);
    printf("start: %c%d-%c%d depth %d nodes %u in %u ms (host)\n", 'a' + CH_FILE(m.from),
           CH_RANK(m.from) + 1, 'a' + CH_FILE(m.to), CH_RANK(m.to) + 1, depth, nodes,
           (clock_time() - t) / 1000);
    printf(fails ? "FAILED\n" : "all ok\n");
    return fails != 0;
}
