/* MorseOS chess engine (see chess.h). */
#include "chess.h"
#include "drivers/5316/clock.h"

static const s8 knight_dirs[8] = {33, 31, 18, 14, -33, -31, -18, -14};
static const s8 king_dirs[8] = {1, -1, 16, -16, 17, 15, -17, -15};
#define OFF(sq) ((sq) & 0x88)

/* ------------------------------------------------------------------ position */

static void clear(chess_t *c) {
    int i;
    for (i = 0; i < 128; i++) c->board[i] = 0;
    c->side = 0;
    c->castle = 0;
    c->ep = CH_NONE;
    c->king[0] = c->king[1] = 0;
    c->halfmove = 0;
    c->fullmove = 1;
}

int chess_fen(chess_t *c, const char *f) {
    int file = 0, rank = 7;
    clear(c);
    for (; *f && *f != ' '; f++) {
        static const char names[] = "pnbrqk";
        int t = 0, black = 0, i;
        char ch = *f;
        if (ch == '/') {
            rank--;
            file = 0;
            continue;
        }
        if (ch >= '1' && ch <= '8') {
            file += ch - '0';
            continue;
        }
        if (ch >= 'a' && ch <= 'z') {
            black = CH_BLACK;
        } else {
            ch += 32;
        }
        for (i = 0; names[i]; i++)
            if (names[i] == ch) t = i + 1;
        if (!t || file > 7 || rank < 0) return -1;
        c->board[CH_SQ(file, rank)] = t | black;
        if (t == CH_K) c->king[black ? 1 : 0] = CH_SQ(file, rank);
        file++;
    }
    if (*f) f++;
    if (*f == 'b') c->side = CH_BLACK;
    while (*f && *f != ' ') f++;
    if (*f) f++;
    for (; *f && *f != ' '; f++) {
        if (*f == 'K') c->castle |= 1;
        if (*f == 'Q') c->castle |= 2;
        if (*f == 'k') c->castle |= 4;
        if (*f == 'q') c->castle |= 8;
    }
    if (*f) f++;
    if (*f >= 'a' && *f <= 'h' && f[1] >= '1' && f[1] <= '8') c->ep = CH_SQ(*f - 'a', f[1] - '1');
    return 0;
}

void chess_init(chess_t *c) {
    chess_fen(c, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

/* is sq attacked by the pieces of colour by (0 or CH_BLACK)? */
static int attacked(const chess_t *c, int sq, int by) {
    const u8 *b = c->board;
    int i, s;
    if (by) {
        s = sq + 15;
        if (!OFF(s) && b[s] == (CH_P | CH_BLACK)) return 1;
        s = sq + 17;
        if (!OFF(s) && b[s] == (CH_P | CH_BLACK)) return 1;
    } else {
        s = sq - 15;
        if (!OFF(s) && b[s] == CH_P) return 1;
        s = sq - 17;
        if (!OFF(s) && b[s] == CH_P) return 1;
    }
    for (i = 0; i < 8; i++) {
        s = sq + knight_dirs[i];
        if (!OFF(s) && b[s] == (CH_N | by)) return 1;
        s = sq + king_dirs[i];
        if (!OFF(s) && b[s] == (CH_K | by)) return 1;
    }
    for (i = 0; i < 8; i++) {  /* king_dirs: 4 straight, then 4 diagonal */
        int d = king_dirs[i];
        for (s = sq + d; !OFF(s); s += d) {
            int p = b[s];
            if (!p) continue;
            if (CH_COLOR(p) == by &&
                (CH_TYPE(p) == CH_Q || CH_TYPE(p) == (i < 4 ? CH_R : CH_B)))
                return 1;
            break;
        }
    }
    return 0;
}

int chess_in_check(const chess_t *c) {
    return attacked(c, c->king[c->side ? 1 : 0], c->side ^ CH_BLACK);
}

/* ------------------------------------------------------------------ moves */

typedef struct {
    ch_move_t *m;
    int n, max;
} list_t;

static void add(list_t *l, int from, int to, int promo, int flags) {
    if (l->n < l->max) {
        ch_move_t *m = &l->m[l->n++];
        m->from = from;
        m->to = to;
        m->promo = promo;
        m->flags = flags;
    }
}

static void add_pawn(list_t *l, int from, int to, int flags, int last_rank) {
    if (CH_RANK(to) == last_rank) {
        add(l, from, to, CH_Q, flags);
        add(l, from, to, CH_N, flags);
        add(l, from, to, CH_R, flags);
        add(l, from, to, CH_B, flags);
    } else {
        add(l, from, to, 0, flags);
    }
}

/* pseudo-legal moves (the king may be left in check); captures_only: captures and
 * promotions, for the quiescence search */
static int generate(const chess_t *c, ch_move_t *out, int max, int captures_only) {
    const u8 *b = c->board;
    int us = c->side, them = us ^ CH_BLACK, sq;
    list_t l = {out, 0, max};
    for (sq = 0; sq < 128; sq++) {
        int p, t, i, s;
        if (OFF(sq)) {
            sq += 7;
            continue;
        }
        p = b[sq];
        if (!p || CH_COLOR(p) != us) continue;
        t = CH_TYPE(p);
        if (t == CH_P) {
            int dir = us ? -16 : 16, last = us ? 0 : 7, start = us ? 6 : 1;
            s = sq + dir;
            if (!OFF(s) && !b[s]) {
                if (!captures_only || CH_RANK(s) == last) add_pawn(&l, sq, s, 0, last);
                if (!captures_only && CH_RANK(sq) == start && !b[s + dir])
                    add(&l, sq, s + dir, 0, CHF_DOUBLE);
            }
            for (i = -1; i <= 1; i += 2) {
                s = sq + dir + i;
                if (OFF(s)) continue;
                if (b[s] && CH_COLOR(b[s]) == them)
                    add_pawn(&l, sq, s, CHF_CAPTURE, last);
                else if (s == c->ep)
                    add(&l, sq, s, 0, CHF_CAPTURE | CHF_EP);
            }
        } else if (t == CH_N || t == CH_K) {
            const s8 *dirs = t == CH_N ? knight_dirs : king_dirs;
            for (i = 0; i < 8; i++) {
                s = sq + dirs[i];
                if (OFF(s)) continue;
                if (!b[s]) {
                    if (!captures_only) add(&l, sq, s, 0, 0);
                } else if (CH_COLOR(b[s]) == them) {
                    add(&l, sq, s, 0, CHF_CAPTURE);
                }
            }
        } else {
            int first = t == CH_B ? 4 : 0, last = t == CH_R ? 4 : 8;
            for (i = first; i < last; i++) {
                int d = king_dirs[i];
                for (s = sq + d; !OFF(s); s += d) {
                    if (!b[s]) {
                        if (!captures_only) add(&l, sq, s, 0, 0);
                        continue;
                    }
                    if (CH_COLOR(b[s]) == them) add(&l, sq, s, 0, CHF_CAPTURE);
                    break;
                }
            }
        }
    }
    if (!captures_only) {
        int k = us ? 0x74 : 0x04, rights = us ? c->castle >> 2 : c->castle;
        if (b[k] == (CH_K | us) && (rights & 3) && !attacked(c, k, them)) {
            if ((rights & 1) && !b[k + 1] && !b[k + 2] && b[k + 3] == (CH_R | us) &&
                !attacked(c, k + 1, them) && !attacked(c, k + 2, them))
                add(&l, k, k + 2, 0, CHF_CASTLE);
            if ((rights & 2) && !b[k - 1] && !b[k - 2] && !b[k - 3] && b[k - 4] == (CH_R | us) &&
                !attacked(c, k - 1, them) && !attacked(c, k - 2, them))
                add(&l, k, k - 2, 0, CHF_CASTLE);
        }
    }
    return l.n;
}

typedef struct {
    u8 captured, castle, ep;
    u16 halfmove;
} undo_t;

/* castling rights that survive a move from or to each corner/king square */
static u8 castle_keep(int sq) {
    switch (sq) {
    case 0x00: return (u8)~2;
    case 0x04: return (u8)~3;
    case 0x07: return (u8)~1;
    case 0x70: return (u8)~8;
    case 0x74: return (u8)~12;
    case 0x77: return (u8)~4;
    }
    return 0xff;
}

static void make(chess_t *c, ch_move_t m, undo_t *u) {
    u8 *b = c->board;
    int p = b[m.from], us = c->side;
    u->captured = b[m.to];
    u->castle = c->castle;
    u->ep = c->ep;
    u->halfmove = c->halfmove;
    b[m.to] = m.promo ? m.promo | us : p;
    b[m.from] = 0;
    if (m.flags & CHF_EP) {
        int s = m.to + (us ? 16 : -16);
        u->captured = b[s];
        b[s] = 0;
    }
    if (CH_TYPE(p) == CH_K) {
        c->king[us ? 1 : 0] = m.to;
        if (m.flags & CHF_CASTLE) {
            if (m.to > m.from) {
                b[m.from + 1] = b[m.from + 3];
                b[m.from + 3] = 0;
            } else {
                b[m.from - 1] = b[m.from - 4];
                b[m.from - 4] = 0;
            }
        }
    }
    c->castle &= castle_keep(m.from) & castle_keep(m.to);
    c->ep = m.flags & CHF_DOUBLE ? (m.from + m.to) / 2 : CH_NONE;
    c->halfmove = CH_TYPE(p) == CH_P || u->captured ? 0 : c->halfmove + 1;
    c->side ^= CH_BLACK;
}

static void unmake(chess_t *c, ch_move_t m, const undo_t *u) {
    u8 *b = c->board;
    int us, p;
    c->side ^= CH_BLACK;
    us = c->side;
    p = m.promo ? CH_P | us : b[m.to];
    b[m.from] = p;
    if (m.flags & CHF_EP) {
        b[m.to] = 0;
        b[m.to + (us ? 16 : -16)] = u->captured;
    } else {
        b[m.to] = u->captured;
    }
    if (CH_TYPE(p) == CH_K) {
        c->king[us ? 1 : 0] = m.from;
        if (m.flags & CHF_CASTLE) {
            if (m.to > m.from) {
                b[m.from + 3] = b[m.from + 1];
                b[m.from + 1] = 0;
            } else {
                b[m.from - 4] = b[m.from - 1];
                b[m.from - 1] = 0;
            }
        }
    }
    c->castle = u->castle;
    c->ep = u->ep;
    c->halfmove = u->halfmove;
}

/* after make(): did the side that moved leave its king in check? */
static int left_in_check(const chess_t *c) {
    int mover = c->side ^ CH_BLACK;
    return attacked(c, c->king[mover ? 1 : 0], c->side);
}

int chess_legal(chess_t *c, ch_move_t *list, int max) {
    ch_move_t m[CH_MAX_MOVES];
    int n = generate(c, m, CH_MAX_MOVES, 0), i, k = 0;
    for (i = 0; i < n && k < max; i++) {
        undo_t u;
        make(c, m[i], &u);
        if (!left_in_check(c)) list[k++] = m[i];
        unmake(c, m[i], &u);
    }
    return k;
}

void chess_play(chess_t *c, ch_move_t m) {
    undo_t u;
    if (c->side) c->fullmove++;
    make(c, m, &u);
}

u32 chess_perft(chess_t *c, int depth) {
    ch_move_t m[CH_MAX_MOVES];
    int n = generate(c, m, CH_MAX_MOVES, 0), i;
    u32 total = 0;
    for (i = 0; i < n; i++) {
        undo_t u;
        make(c, m[i], &u);
        if (!left_in_check(c)) total += depth > 1 ? chess_perft(c, depth - 1) : 1;
        unmake(c, m[i], &u);
    }
    return total;
}

/* ------------------------------------------------------------------ evaluation */

static const s16 value[7] = {0, 100, 320, 330, 500, 900, 0};

/* piece-square tables, white's view, a8 first (the simplified evaluation function) */
static const s8 pst[4][64] = {
    {  0,  0,  0,  0,  0,  0,  0,  0,  50, 50, 50, 50, 50, 50, 50, 50,
      10, 10, 20, 30, 30, 20, 10, 10,   5,  5, 10, 25, 25, 10,  5,  5,
       0,  0,  0, 20, 20,  0,  0,  0,   5, -5,-10,  0,  0,-10, -5,  5,
       5, 10, 10,-20,-20, 10, 10,  5,   0,  0,  0,  0,  0,  0,  0,  0 },  /* pawn */
    {-50,-40,-30,-30,-30,-30,-40,-50, -40,-20,  0,  0,  0,  0,-20,-40,
     -30,  0, 10, 15, 15, 10,  0,-30, -30,  5, 15, 20, 20, 15,  5,-30,
     -30,  0, 15, 20, 20, 15,  0,-30, -30,  5, 10, 15, 15, 10,  5,-30,
     -40,-20,  0,  5,  5,  0,-20,-40, -50,-40,-30,-30,-30,-30,-40,-50 },  /* knight */
    {-20,-10,-10,-10,-10,-10,-10,-20, -10,  0,  0,  0,  0,  0,  0,-10,
     -10,  0,  5, 10, 10,  5,  0,-10, -10,  5,  5, 10, 10,  5,  5,-10,
     -10,  0, 10, 10, 10, 10,  0,-10, -10, 10, 10, 10, 10, 10, 10,-10,
     -10,  5,  0,  0,  0,  0,  5,-10, -20,-10,-10,-10,-10,-10,-10,-20 },  /* bishop */
    {-30,-40,-40,-50,-50,-40,-40,-30, -30,-40,-40,-50,-50,-40,-40,-30,
     -30,-40,-40,-50,-50,-40,-40,-30, -30,-40,-40,-50,-50,-40,-40,-30,
     -20,-30,-30,-40,-40,-30,-30,-20, -10,-20,-20,-20,-20,-20,-20,-10,
      20, 20,  0,  0,  0,  0, 20, 20,  20, 30, 10,  0,  0, 10, 30, 20 },  /* king */
};
static const s8 pst_of[7] = {-1, 0, 1, 2, -1, -1, 3};

/* from the side to move's view */
static int evaluate(const chess_t *c) {
    int sq, score = 0;
    for (sq = 0; sq < 128; sq++) {
        int p, t, v, idx;
        if (OFF(sq)) {
            sq += 7;
            continue;
        }
        p = c->board[sq];
        if (!p) continue;
        t = CH_TYPE(p);
        idx = CH_COLOR(p) ? CH_RANK(sq) * 8 + CH_FILE(sq) : (7 - CH_RANK(sq)) * 8 + CH_FILE(sq);
        v = value[t] + (pst_of[t] >= 0 ? pst[(int)pst_of[t]][idx] : 0);
        score += CH_COLOR(p) ? -v : v;
    }
    return c->side ? -score : score;
}

/* ------------------------------------------------------------------ search */

#define INF       32000
#define MATE      30000
#define MAX_DEPTH 6
#define QS_DEPTH  6
#define QS_MOVES  48

static chess_t *pos;
static u32 nodes, node_limit, t_start, time_us;
static int stopped;
static ch_move_t root_best, pv_move;

static int out_of_time(void) {
    if (!stopped && (nodes & 127) == 0 &&
        (nodes >= node_limit || clock_time_exceed(t_start, time_us)))
        stopped = 1;
    return stopped;
}

static int same(ch_move_t a, ch_move_t b) {
    return a.from == b.from && a.to == b.to && a.promo == b.promo;
}

/* captures first, most valuable victim by least valuable attacker; the best move of the
 * previous depth first of all at the root */
static int order_key(ch_move_t m, int root) {
    int k = 0;
    if (root && same(m, pv_move)) return 10000;
    if (m.flags & CHF_CAPTURE)
        k = 100 + 10 * CH_TYPE(pos->board[m.to]) - CH_TYPE(pos->board[m.from]);
    if (m.promo) k += value[m.promo] / 10;
    return k;
}

static void pick(ch_move_t *m, int n, int i, int root) {
    int j, best = i, bk = order_key(m[i], root);
    for (j = i + 1; j < n; j++) {
        int k = order_key(m[j], root);
        if (k > bk) {
            bk = k;
            best = j;
        }
    }
    if (best != i) {
        ch_move_t t = m[i];
        m[i] = m[best];
        m[best] = t;
    }
}

static int quiesce(int alpha, int beta, int depth) {
    ch_move_t m[QS_MOVES];
    int n, i, stand;
    nodes++;
    if (out_of_time()) return 0;
    stand = evaluate(pos);
    if (stand >= beta) return beta;
    if (stand > alpha) alpha = stand;
    if (!depth) return alpha;
    n = generate(pos, m, QS_MOVES, 1);
    for (i = 0; i < n; i++) {
        undo_t u;
        int score;
        pick(m, n, i, 0);
        make(pos, m[i], &u);
        if (left_in_check(pos)) {
            unmake(pos, m[i], &u);
            continue;
        }
        score = -quiesce(-beta, -alpha, depth - 1);
        unmake(pos, m[i], &u);
        if (stopped) return 0;
        if (score >= beta) return beta;
        if (score > alpha) alpha = score;
    }
    return alpha;
}

static int search(int depth, int alpha, int beta, int ply) {
    ch_move_t m[CH_MAX_MOVES];
    int n, i, legal = 0;
    if (depth <= 0) return quiesce(alpha, beta, QS_DEPTH);
    nodes++;
    if (out_of_time()) return 0;
    n = generate(pos, m, CH_MAX_MOVES, 0);
    for (i = 0; i < n; i++) {
        undo_t u;
        int score;
        pick(m, n, i, ply == 0);
        make(pos, m[i], &u);
        if (left_in_check(pos)) {
            unmake(pos, m[i], &u);
            continue;
        }
        legal++;
        score = -search(depth - 1, -beta, -alpha, ply + 1);
        unmake(pos, m[i], &u);
        if (stopped) return 0;
        if (score > alpha) {
            alpha = score;
            if (!ply) root_best = m[i];
            if (score >= beta) return beta;
        }
    }
    if (!legal) return chess_in_check(pos) ? -MATE + ply : 0;
    if (pos->halfmove >= 100) return 0;
    return alpha;
}

int chess_think(chess_t *c, u32 time_ms, u32 max_nodes, ch_move_t *best, int *depth, u32 *nodes_out) {
    ch_move_t legal[CH_MAX_MOVES];
    int n = chess_legal(c, legal, CH_MAX_MOVES), d;
    if (depth) *depth = 0;
    if (nodes_out) *nodes_out = 0;
    if (!n) return 0;
    *best = legal[0];
    if (n == 1) return 1;
    pos = c;
    nodes = 0;
    stopped = 0;
    node_limit = max_nodes;
    t_start = clock_time();
    time_us = time_ms * 1000;
    pv_move = legal[0];
    for (d = 1; d <= MAX_DEPTH; d++) {
        int score;
        root_best = pv_move;
        score = search(d, -INF, INF, 0);
        if (stopped) break;
        *best = pv_move = root_best;
        if (depth) *depth = d;
        if (score > MATE - 100 || score < -MATE + 100) break;  /* a mate found: no deeper */
    }
    if (nodes_out) *nodes_out = nodes;
    return 1;
}
