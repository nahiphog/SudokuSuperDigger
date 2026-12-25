// Freestanding WebAssembly neighbourhood search for the additional Sudoku variants.
// VARIANT selects the rule set. The search runs until the host asks it to stop.
#include <stdint.h>

#ifndef VARIANT
#error "VARIANT must be defined"
#endif

typedef unsigned long size_t;
#define NULL ((void *)0)

void *memcpy(void *dst, const void *src, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    while (n--) *d++ = *s++;
    return dst;
}
void *memset(void *dst, int c, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    while (n--) *d++ = (unsigned char)c;
    return dst;
}
int memcmp(const void *a, const void *b, size_t n) {
    const unsigned char *x = (const unsigned char *)a;
    const unsigned char *y = (const unsigned char *)b;
    while (n--) {
        if (*x != *y) return (int)*x - (int)*y;
        x++; y++;
    }
    return 0;
}

__attribute__((import_module("env"), import_name("host_now_ms")))
double host_now_ms(void);
__attribute__((import_module("env"), import_name("host_should_stop")))
int host_should_stop(void);
__attribute__((import_module("env"), import_name("host_breakthrough")))
void host_breakthrough(int clues, int elapsed_ms);

static int FOUND_17 = 0;
static int GLOBAL_BEST = 81;

typedef struct { uint64_t s[4]; } Rng;
static uint64_t splitmix(uint64_t *x) {
    uint64_t z = (*x += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}
static void rng_seed(Rng *r, uint64_t seed, uint64_t stream) {
    uint64_t x = seed + stream * 0xD1B54A32D192ED03ULL;
    for (int i = 0; i < 4; i++) r->s[i] = splitmix(&x);
}
static inline uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
static inline uint64_t rnd64(Rng *r) {
    uint64_t *s = r->s;
    uint64_t res = rotl(s[1] * 5, 7) * 9, t = s[1] << 17;
    s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3];
    s[2] ^= t; s[3] = rotl(s[3], 45);
    return res;
}
static inline int rndn(Rng *r, int n) {
    return (int)(((rnd64(r) >> 32) * (uint64_t)n) >> 32);
}
static void shuffle(int *a, int n, Rng *r) {
    for (int i = n - 1; i > 0; i--) {
        int j = rndn(r, i + 1);
        int t = a[i]; a[i] = a[j]; a[j] = t;
    }
}

static uint64_t ZOBRIST[81][10];
static inline uint64_t hash_puzzle(const uint8_t *p) {
    uint64_t h = 0;
    for (int i = 0; i < 81; i++) if (p[i]) h ^= ZOBRIST[i][p[i]];
    return h ? h : 1;
}

// Models: a search uses one active peer/house table at a time.
#define MAX_MODELS 3
#define MAX_HOUSES 40
static uint8_t MODEL_PEERS[MAX_MODELS][81][64];
static uint8_t MODEL_NPEER[MAX_MODELS][81];
static uint8_t MODEL_HOUSE[MAX_MODELS][MAX_HOUSES][9];
static uint8_t MODEL_HOUSES[MAX_MODELS];
static uint8_t MODEL_KING[MAX_MODELS];
static uint8_t MODEL_KNIGHT[MAX_MODELS];
static uint8_t MODEL_NONCONSEC[MAX_MODELS];
static uint8_t MODEL_ENTROPY[MAX_MODELS];
static uint8_t MODEL_BATTEN[MAX_MODELS];
static uint8_t MODEL_ANTIW[MAX_MODELS];
static int8_t MODEL_ANTIDIAG[MAX_MODELS];
static int NMODELS = 1;
static int CUR = 0;

static uint8_t PEERS[81][64];
static uint8_t NPEER[81];

static const uint8_t DIAG[9] = {0, 10, 20, 30, 40, 50, 60, 70, 80};
static const uint8_t ANTI[9] = {8, 16, 24, 32, 40, 48, 56, 64, 72};
static const uint8_t DOUBLE_DIAG[4][8] = {
    {1, 11, 21, 31, 41, 51, 61, 71},
    {9, 19, 29, 39, 49, 59, 69, 79},
    {63, 55, 47, 39, 31, 23, 15, 7},
    {73, 65, 57, 49, 41, 33, 25, 17}
};
static const uint8_t HASHTAG[4][9] = {
    {18, 19, 20, 30, 31, 32, 42, 43, 44},
    {36, 37, 38, 48, 49, 50, 60, 61, 62},
    {4, 13, 22, 30, 39, 48, 56, 65, 74},
    {6, 15, 24, 32, 41, 50, 58, 67, 76}
};
static const uint8_t WINDOKU[9][9] = {
    {10, 11, 12, 19, 20, 21, 28, 29, 30},
    {14, 15, 16, 23, 24, 25, 32, 33, 34},
    {46, 47, 48, 55, 56, 57, 64, 65, 66},
    {50, 51, 52, 59, 60, 61, 68, 69, 70},
    {1, 2, 3, 37, 38, 39, 73, 74, 75},
    {5, 6, 7, 41, 42, 43, 77, 78, 79},
    {9, 13, 17, 18, 22, 26, 27, 31, 35},
    {45, 49, 53, 54, 58, 62, 63, 67, 71},
    {0, 4, 8, 36, 40, 44, 72, 76, 80}
};
static const uint8_t SHADED[4][9] = {
    {10, 11, 12, 19, 20, 21, 28, 29, 30},
    {14, 15, 16, 23, 24, 25, 32, 33, 34},
    {46, 47, 48, 55, 56, 57, 64, 65, 66},
    {50, 51, 52, 59, 60, 61, 68, 69, 70}
};

static uint8_t KING[81][4];
static uint8_t NKING[81];
static uint8_t KNIGHT[81][8];
static uint8_t NKNIGHT[81];
static uint8_t ORTH[81][4];
static uint8_t NORTHER[81];
static uint8_t WIN2[64][4];
static uint8_t WIN2_OF[81][4];
static uint8_t NWIN2[81];
static uint8_t SHADED_OF[81];

static void use_model(int model) {
    CUR = model;
    memcpy(PEERS, MODEL_PEERS[model], sizeof PEERS);
    memcpy(NPEER, MODEL_NPEER[model], sizeof NPEER);
}

static void add_peer(int model, int a, int b) {
    if (a == b) return;
    for (int k = 0; k < MODEL_NPEER[model][a]; k++) if (MODEL_PEERS[model][a][k] == b) return;
    MODEL_PEERS[model][a][MODEL_NPEER[model][a]++] = (uint8_t)b;
}
static void add_house_peers(int model, const uint8_t *cells, int n) {
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) add_peer(model, cells[i], cells[j]);
}
static void add_house(int model, const uint8_t *cells) {
    int h = MODEL_HOUSES[model]++;
    memcpy(MODEL_HOUSE[model][h], cells, 9);
    add_house_peers(model, cells, 9);
}

static void build_model(int model, int kind) {
    MODEL_HOUSES[model] = 0;
    MODEL_KING[model] = 0;
    MODEL_KNIGHT[model] = 0;
    MODEL_NONCONSEC[model] = 0;
    MODEL_ENTROPY[model] = 0;
    MODEL_BATTEN[model] = 0;
    MODEL_ANTIW[model] = 0;
    MODEL_ANTIDIAG[model] = -1;
    memset(MODEL_NPEER[model], 0, 81);
    uint8_t cells[9];
    for (int u = 0; u < 9; u++) {
        for (int k = 0; k < 9; k++) cells[k] = (uint8_t)(u * 9 + k);
        add_house(model, cells);
        for (int k = 0; k < 9; k++) cells[k] = (uint8_t)(k * 9 + u);
        add_house(model, cells);
        for (int k = 0; k < 9; k++)
            cells[k] = (uint8_t)((u / 3) * 27 + (u % 3) * 3 + (k / 3) * 9 + (k % 3));
        add_house(model, cells);
    }
    if (kind == 2) {
        for (int L = 0; L < 4; L++) add_house_peers(model, DOUBLE_DIAG[L], 8);
    } else if (kind == 3) {
        for (int L = 0; L < 4; L++) add_house(model, HASHTAG[L]);
    } else if (kind == 10) {
        for (int L = 0; L < 9; L++) add_house(model, WINDOKU[L]);
    } else if (kind == 13) {
        for (int i = 0; i < 9; i++) {
            for (int a = 0; a < 9; a++)
                cells[a] = (uint8_t)(((a / 3) * 3 + (i / 3)) * 9 + (a % 3) * 3 + (i % 3));
            add_house(model, cells);
        }
    } else if (kind == 4 || kind == 6) {
        MODEL_KING[model] = 1;
        for (int i = 0; i < 81; i++) for (int k = 0; k < NKING[i]; k++) add_peer(model, i, KING[i][k]);
    } else if (kind == 5) {
        MODEL_KNIGHT[model] = 1;
        for (int i = 0; i < 81; i++) for (int k = 0; k < NKNIGHT[i]; k++) add_peer(model, i, KNIGHT[i][k]);
    }
    if (kind == 6) {
        MODEL_KNIGHT[model] = 1;
        for (int i = 0; i < 81; i++) for (int k = 0; k < NKNIGHT[i]; k++) add_peer(model, i, KNIGHT[i][k]);
    }
    if (kind == 12) MODEL_NONCONSEC[model] = 1;
    if (kind == 8) MODEL_ENTROPY[model] = 1;
    if (kind == 9) MODEL_BATTEN[model] = 1;
    if (kind == 11) MODEL_ANTIW[model] = 1;
    if (kind == 101) {
        add_house(model, DIAG);
        MODEL_ANTIDIAG[model] = 1;
    } else if (kind == 102) {
        add_house(model, ANTI);
        MODEL_ANTIDIAG[model] = 0;
    }
}

static void init_tables(void) {
    for (int i = 0; i < 81; i++) {
        int r = i / 9, c = i % 9;
        NKING[i] = 0;
        if (r > 0 && c > 0) KING[i][NKING[i]++] = (uint8_t)(i - 10);
        if (r > 0 && c < 8) KING[i][NKING[i]++] = (uint8_t)(i - 8);
        if (r < 8 && c > 0) KING[i][NKING[i]++] = (uint8_t)(i + 8);
        if (r < 8 && c < 8) KING[i][NKING[i]++] = (uint8_t)(i + 10);
        NKNIGHT[i] = 0;
        const int kd[8][2] = {{-2,-1},{-2,1},{-1,-2},{-1,2},{1,-2},{1,2},{2,-1},{2,1}};
        for (int k = 0; k < 8; k++) {
            int rr = r + kd[k][0], cc = c + kd[k][1];
            if (rr >= 0 && rr < 9 && cc >= 0 && cc < 9) KNIGHT[i][NKNIGHT[i]++] = (uint8_t)(rr * 9 + cc);
        }
        NORTHER[i] = 0;
        if (r > 0) ORTH[i][NORTHER[i]++] = (uint8_t)(i - 9);
        if (r < 8) ORTH[i][NORTHER[i]++] = (uint8_t)(i + 9);
        if (c > 0) ORTH[i][NORTHER[i]++] = (uint8_t)(i - 1);
        if (c < 8) ORTH[i][NORTHER[i]++] = (uint8_t)(i + 1);
        NWIN2[i] = 0;
        SHADED_OF[i] = 255;
    }
    int w = 0;
    for (int r = 0; r < 8; r++) {
        for (int c = 0; c < 8; c++) {
            int i = r * 9 + c;
            WIN2[w][0] = (uint8_t)i;
            WIN2[w][1] = (uint8_t)(i + 1);
            WIN2[w][2] = (uint8_t)(i + 9);
            WIN2[w][3] = (uint8_t)(i + 10);
            for (int k = 0; k < 4; k++) WIN2_OF[WIN2[w][k]][NWIN2[WIN2[w][k]]++] = (uint8_t)w;
            w++;
        }
    }
    for (int s = 0; s < 4; s++) for (int k = 0; k < 9; k++) SHADED_OF[SHADED[s][k]] = (uint8_t)s;

    if (VARIANT == 1) {
        NMODELS = 2;
        build_model(0, 101);
        build_model(1, 102);
    } else if (VARIANT == 7) {
        NMODELS = 2;
        build_model(0, 4);
        build_model(1, 5);
    } else {
        NMODELS = 1;
        build_model(0, VARIANT);
    }
    use_model(0);

    uint64_t zseed = 0x123456789ABCDEF0ULL;
    for (int i = 0; i < 81; i++)
        for (int d = 0; d < 10; d++)
            ZOBRIST[i][d] = splitmix(&zseed);
}

typedef struct {
    uint16_t cand[81];
    uint8_t val[81];
    uint8_t solved;
} State;

static int assign_cell(State *s, int i, uint16_t bit);

static int narrow(State *s, int cell, uint16_t mask) {
    if (s->val[cell]) return (mask & (uint16_t)(1u << (s->val[cell] - 1))) != 0;
    uint16_t m = (uint16_t)(s->cand[cell] & mask);
    if (!m) return 0;
    if (m == s->cand[cell]) return 1;
    if (!(m & (m - 1))) return assign_cell(s, cell, m);
    s->cand[cell] = m;
    return 1;
}

static int assign_cell(State *s, int i, uint16_t bit) {
    if (s->val[i]) return s->cand[i] == bit;
    if (!(s->cand[i] & bit)) return 0;
    uint8_t q[81];
    int qh = 0, qt = 0;
    s->cand[i] = bit;
    s->val[i] = (uint8_t)(__builtin_ctz(bit) + 1);
    s->solved++;
    q[qt++] = (uint8_t)i;
    while (qh < qt) {
        int c = q[qh++];
        uint16_t b = s->cand[c];
        uint16_t nb = (uint16_t)(~b);
        for (int k = 0; k < NPEER[c]; k++) {
            int p = PEERS[c][k];
            uint16_t m = s->cand[p];
            if (m & b) {
                m &= nb;
                if (!m) return 0;
                s->cand[p] = m;
                if (!(m & (m - 1)) && !s->val[p]) {
                    s->val[p] = (uint8_t)(__builtin_ctz(m) + 1);
                    s->solved++;
                    q[qt++] = (uint8_t)p;
                }
            }
        }
    }
    return 1;
}

static int anti_prop(State *s, const uint8_t *D) {
    uint16_t placed = 0;
    for (int k = 0; k < 9; k++) if (s->val[D[k]]) placed |= s->cand[D[k]];
    int np = __builtin_popcount(placed);
    if (np > 3) return 0;
    if (np == 3) {
        for (int k = 0; k < 9; k++) if (!narrow(s, D[k], placed)) return 0;
    }
    for (int bit_i = 0; bit_i < 9; bit_i++) {
        uint16_t b = (uint16_t)(1u << bit_i);
        if (!(placed & b)) continue;
        for (int t = 0; t < 3; t++) {
            int present = 0, where = -1, nw = 0;
            for (int k = 0; k < 3; k++) {
                int c = D[3 * t + k];
                if (s->val[c]) { if (s->cand[c] == b) present = 1; }
                else if (s->cand[c] & b) { nw++; where = c; }
            }
            if (present) continue;
            if (nw == 0) return 0;
            if (nw == 1 && !assign_cell(s, where, b)) return 0;
        }
    }
    return 1;
}

static uint16_t neighbor_mask(State *s, int cell, int consec) {
    uint16_t mask = 0x1FF;
    int n = consec ? NORTHER[cell] : 0;
    const uint8_t *list = consec ? ORTH[cell] : NULL;
    if (!consec && MODEL_KING[CUR]) {
        for (int k = 0; k < NKING[cell]; k++) {
            int other = KING[cell][k];
            if (s->val[other]) mask = (uint16_t)(mask & ~(1u << (s->val[other] - 1)));
        }
    }
    if (!consec && MODEL_KNIGHT[CUR]) {
        for (int k = 0; k < NKNIGHT[cell]; k++) {
            int other = KNIGHT[cell][k];
            if (s->val[other]) mask = (uint16_t)(mask & ~(1u << (s->val[other] - 1)));
        }
    }
    if (consec) {
        for (int k = 0; k < n; k++) {
            int other = list[k];
            if (!s->val[other]) continue;
            int d = s->val[other];
            if (d > 1) mask = (uint16_t)(mask & ~(1u << (d - 2)));
            if (d < 9) mask = (uint16_t)(mask & ~(1u << d));
        }
    }
    return mask;
}

static uint16_t entropy_mask(State *s, int cell) {
    uint16_t mask = 0x1FF;
    const uint16_t band[3] = {0x007, 0x038, 0x1C0};
    for (int w = 0; w < NWIN2[cell]; w++) {
        const uint8_t *win = WIN2[WIN2_OF[cell][w]];
        uint16_t bands = 0;
        int empty = 0;
        for (int k = 0; k < 4; k++) {
            int other = win[k];
            if (other == cell) continue;
            if (s->val[other]) bands |= band[(s->val[other] - 1) / 3];
            else empty++;
        }
        for (int p = 0; p < 3; p++) {
            int missing = 0;
            for (int z = 0; z < 3; z++) if (z != p && !(bands & band[z])) missing++;
            if (missing > empty) mask = (uint16_t)(mask & ~band[p]);
        }
    }
    return mask;
}

static uint16_t batten_mask(State *s, int cell) {
    uint16_t mask = 0x1FF;
    for (int w = 0; w < NWIN2[cell]; w++) {
        const uint8_t *win = WIN2[WIN2_OF[cell][w]];
        int diag[2][2] = {{win[0], win[3]}, {win[1], win[2]}};
        for (int side = 0; side < 2; side++) {
            int *own = diag[side];
            int *other = diag[1 - side];
            if (own[0] != cell && own[1] != cell) continue;
            int mate = own[0] == cell ? own[1] : own[0];
            if (!s->val[mate]) continue;
            int parity = s->val[mate] & 1 ? 0 : 1;
            int forced = 1;
            for (int k = 0; k < 2; k++) {
                if (!s->val[other[k]] || ((s->val[other[k]] & 1 ? 0 : 1) != 1 - parity)) forced = 0;
            }
            if (forced) mask = (uint16_t)(mask & ~(parity == 0 ? 0x155 : 0x0AA));
        }
    }
    return mask;
}

static uint16_t antiw_mask(State *s, int cell) {
    uint16_t mask = 0x1FF;
    int region = SHADED_OF[cell];
    if (region == 255) return mask;
    uint16_t placed = 0;
    int empty = 0;
    for (int k = 0; k < 9; k++) {
        int other = SHADED[region][k];
        if (s->val[other]) placed |= (uint16_t)(1u << (s->val[other] - 1));
        else empty++;
    }
    int distinct = __builtin_popcount(placed);
    if (distinct > 4) return 0;
    if (distinct == 4) mask &= placed;
    else if (distinct + empty == 4) mask = (uint16_t)(mask & ~placed);
    return mask;
}

static int constraint_pass(State *s) {
    if (MODEL_ANTIDIAG[CUR] >= 0 && !anti_prop(s, MODEL_ANTIDIAG[CUR] ? ANTI : DIAG)) return 0;
    for (int i = 0; i < 81; i++) {
        uint16_t mask = 0x1FF;
        if (MODEL_KING[CUR] || MODEL_KNIGHT[CUR]) mask &= neighbor_mask(s, i, 0);
        if (MODEL_NONCONSEC[CUR]) mask &= neighbor_mask(s, i, 1);
        if (MODEL_ENTROPY[CUR]) mask &= entropy_mask(s, i);
        if (MODEL_BATTEN[CUR]) mask &= batten_mask(s, i);
        if (MODEL_ANTIW[CUR] && !s->val[i]) mask &= antiw_mask(s, i);
        if (mask != 0x1FF && !narrow(s, i, mask)) return 0;
    }
    return 1;
}

static int hidden_singles(State *s) {
    int houses = MODEL_HOUSES[CUR];
    for (int u = 0; u < houses; u++) {
        uint16_t once = 0, twice = 0, done = 0;
        const uint8_t *uc = MODEL_HOUSE[CUR][u];
        for (int k = 0; k < 9; k++) {
            int c = uc[k];
            uint16_t m = s->cand[c];
            if (s->val[c]) done |= m;
            else { twice |= once & m; once |= m; }
        }
        if (((done | once) & 0x1FF) != 0x1FF) return 0;
        uint16_t singles = once & (uint16_t)(~twice) & (uint16_t)(~done);
        while (singles) {
            uint16_t low = singles & (uint16_t)(-singles);
            singles &= (uint16_t)(singles - 1);
            for (int k = 0; k < 9; k++) {
                int c = uc[k];
                if (!s->val[c] && (s->cand[c] & low)) {
                    if (!assign_cell(s, c, low)) return 0;
                    break;
                }
            }
        }
    }
    return 1;
}

static int propagate_hidden(State *s) {
    for (;;) {
        uint16_t snap[81];
        int snap_solved = s->solved;
        memcpy(snap, s->cand, sizeof snap);
        if (!constraint_pass(s)) return 0;
        if (!hidden_singles(s)) return 0;
        if (s->solved == snap_solved && memcmp(snap, s->cand, sizeof snap) == 0) return 1;
    }
}

static int givens_ok(State *s) {
    if (!MODEL_ANTIW[CUR]) return 1;
    for (int i = 0; i < 81; i++) {
        if (!s->val[i]) continue;
        if ((antiw_mask(s, i) & (uint16_t)(1u << (s->val[i] - 1))) == 0) return 0;
    }
    return 1;
}

static int complete_ok(State *s) {
    if (!MODEL_ANTIW[CUR]) return 1;
    for (int r = 0; r < 4; r++) {
        uint16_t placed = 0;
        for (int k = 0; k < 9; k++) placed |= (uint16_t)(1u << (s->val[SHADED[r][k]] - 1));
        if (__builtin_popcount(placed) != 4) return 0;
    }
    return 1;
}

static int init_state(State *s, const uint8_t *p) {
    for (int i = 0; i < 81; i++) { s->cand[i] = 0x1FF; s->val[i] = 0; }
    s->solved = 0;
    for (int i = 0; i < 81; i++) {
        if (p[i] && !assign_cell(s, i, (uint16_t)(1u << (p[i] - 1)))) return 0;
    }
    return givens_ok(s);
}

static int count_rec(State *s, int limit) {
    if (!propagate_hidden(s)) return 0;
    if (s->solved == 81) return complete_ok(s) ? 1 : 0;
    int best = -1, bestn = 10;
    for (int i = 0; i < 81; i++) {
        if (!s->val[i]) {
            int n = __builtin_popcount(s->cand[i]);
            if (n < bestn) { bestn = n; best = i; if (n == 2) break; }
        }
    }
    uint16_t m = s->cand[best];
    int cnt = 0;
    while (m) {
        uint16_t bit = m & (uint16_t)(-m);
        m &= (uint16_t)(m - 1);
        State next = *s;
        if (assign_cell(&next, best, bit)) {
            cnt += count_rec(&next, limit - cnt);
            if (cnt >= limit) return cnt;
        }
    }
    return cnt;
}

static int count_model(const uint8_t *p, int model, int limit) {
    use_model(model);
    State s;
    if (!init_state(&s, p)) return 0;
    return count_rec(&s, limit);
}

static int same_grid(const uint8_t *a, const uint8_t *b) {
    return memcmp(a, b, 81) == 0;
}

typedef struct {
    int limit;
    int max_nodes;
    int nodes;
    int aborted;
    int n_sols;
    int cnt[81][9];
    uint8_t first_sol[81];
    uint8_t alt_sol[81];
    int has_alt;
    const uint8_t *orig_sol;
    uint32_t rand_state;
    uint8_t seen[8][81];
    int n_seen;
    int dedupe;
} EnumCtx;

static int already_seen(EnumCtx *ctx, const uint8_t *sol) {
    for (int i = 0; i < ctx->n_seen; i++) if (same_grid(ctx->seen[i], sol)) return 1;
    return 0;
}

static void record_sol(EnumCtx *ctx, const uint8_t *sol) {
    if (ctx->dedupe && already_seen(ctx, sol)) return;
    if (ctx->n_seen < 8) memcpy(ctx->seen[ctx->n_seen++], sol, 81);
    ctx->n_sols++;
    for (int i = 0; i < 81; i++) ctx->cnt[i][sol[i] - 1]++;
    if (ctx->n_sols == 1) memcpy(ctx->first_sol, sol, 81);
    if (ctx->orig_sol && memcmp(sol, ctx->orig_sol, 81) != 0) {
        ctx->has_alt++;
        ctx->rand_state = ctx->rand_state * 1664525u + 1013904223u;
        if (ctx->has_alt == 1 || (ctx->rand_state % (uint32_t)ctx->has_alt) == 0) {
            memcpy(ctx->alt_sol, sol, 81);
        }
    }
    if (ctx->n_sols >= ctx->limit) ctx->aborted = 1;
}

static void enum_rec(State *s, EnumCtx *ctx) {
    if (ctx->aborted) return;
    if (++ctx->nodes > ctx->max_nodes) { ctx->aborted = 1; return; }
    if (!propagate_hidden(s)) return;
    if (s->solved == 81) {
        if (complete_ok(s)) record_sol(ctx, s->val);
        return;
    }
    int best = -1, bestn = 10;
    for (int i = 0; i < 81; i++) {
        if (!s->val[i]) {
            int n = __builtin_popcount(s->cand[i]);
            if (n < bestn) { bestn = n; best = i; if (n == 2) break; }
        }
    }
    uint16_t m = s->cand[best];
    while (m) {
        uint16_t bit = m & (uint16_t)(-m);
        m &= (uint16_t)(m - 1);
        State next = *s;
        if (assign_cell(&next, best, bit)) {
            enum_rec(&next, ctx);
            if (ctx->aborted) return;
        }
    }
}

static void enum_model(const uint8_t *p, int model, EnumCtx *ctx) {
    use_model(model);
    State s;
    if (!init_state(&s, p)) return;
    enum_rec(&s, ctx);
}

static int collect_solutions(const uint8_t *p, int limit, int max_nodes, EnumCtx *ctx, const uint8_t *orig_sol, uint32_t rseed) {
    ctx->limit = limit;
    ctx->max_nodes = max_nodes;
    ctx->nodes = 0;
    ctx->aborted = 0;
    ctx->n_sols = 0;
    ctx->has_alt = 0;
    ctx->orig_sol = orig_sol;
    ctx->rand_state = rseed;
    ctx->n_seen = 0;
    ctx->dedupe = VARIANT == 7;
    memset(ctx->cnt, 0, sizeof(ctx->cnt));
    if (VARIANT == 1) {
        enum_model(p, 0, ctx);
        if (!ctx->aborted && ctx->n_sols < limit) enum_model(p, 1, ctx);
    } else if (VARIANT == 7) {
        enum_model(p, 0, ctx);
        if (!ctx->aborted && ctx->n_sols < limit) enum_model(p, 1, ctx);
    } else {
        enum_model(p, 0, ctx);
    }
    return ctx->n_sols;
}

static int count_solutions_rec(State *s, int limit, uint8_t seen[][81], int *n_seen, int dedupe) {
    if (!propagate_hidden(s)) return 0;
    if (s->solved == 81) {
        if (!complete_ok(s)) return 0;
        if (dedupe) {
            for (int i = 0; i < *n_seen; i++) if (same_grid(seen[i], s->val)) return 0;
            if (*n_seen < 4) memcpy(seen[(*n_seen)++], s->val, 81);
        }
        return 1;
    }
    int best = -1, bestn = 10;
    for (int i = 0; i < 81; i++) {
        if (!s->val[i]) {
            int n = __builtin_popcount(s->cand[i]);
            if (n < bestn) { bestn = n; best = i; if (n == 2) break; }
        }
    }
    uint16_t m = s->cand[best];
    int cnt = 0;
    while (m) {
        uint16_t bit = m & (uint16_t)(-m);
        m &= (uint16_t)(m - 1);
        State next = *s;
        if (assign_cell(&next, best, bit)) {
            cnt += count_solutions_rec(&next, limit - cnt, seen, n_seen, dedupe);
            if (cnt >= limit) return cnt;
        }
    }
    return cnt;
}

static int count_model_full(const uint8_t *p, int model, int limit, uint8_t seen[][81], int *n_seen, int dedupe) {
    use_model(model);
    State s;
    if (!init_state(&s, p)) return 0;
    return count_solutions_rec(&s, limit, seen, n_seen, dedupe);
}

static int solve_count(const uint8_t *p, int limit) {
    uint8_t seen[4][81];
    int n_seen = 0;
    if (VARIANT == 1) {
        int first = count_model_full(p, 0, limit, seen, &n_seen, 0);
        if (first >= limit) return first;
        return first + count_model_full(p, 1, limit - first, seen, &n_seen, 0);
    }
    if (VARIANT == 7) {
        int first = count_model_full(p, 0, limit, seen, &n_seen, 1);
        if (first >= limit) return first;
        return first + count_model_full(p, 1, limit - first, seen, &n_seen, 1);
    }
    return count_model(p, 0, limit);
}

static int solve_enum(const uint8_t *p, int limit, int max_nodes, EnumCtx *ctx, const uint8_t *orig_sol, uint32_t rseed) {
    return collect_solutions(p, limit, max_nodes, ctx, orig_sol, rseed);
}

static int solve_one(const uint8_t *p, uint8_t *sol) {
    EnumCtx ctx;
    int n = solve_enum(p, 1, 1000000, &ctx, NULL, 1);
    if (n >= 1 && sol) memcpy(sol, ctx.first_sol, 81);
    return n >= 1;
}

static int gen_full_rec(State *s, Rng *r) {
    if (!propagate_hidden(s)) return 0;
    if (s->solved == 81) return complete_ok(s);
    int best = -1, bestn = 10;
    for (int i = 0; i < 81; i++) {
        if (!s->val[i]) {
            int n = __builtin_popcount(s->cand[i]);
            if (n < bestn) { bestn = n; best = i; if (n == 2) break; }
        }
    }
    int ds[9], nd = 0;
    for (uint16_t m = s->cand[best]; m; m &= (uint16_t)(m - 1))
        ds[nd++] = __builtin_ctz(m);
    shuffle(ds, nd, r);
    for (int k = 0; k < nd; k++) {
        State next = *s;
        if (assign_cell(&next, best, (uint16_t)(1u << ds[k]))) {
            if (gen_full_rec(&next, r)) { *s = next; return 1; }
        }
    }
    return 0;
}

static int seed_fill(uint8_t *out, Rng *r);
static int seed_take_puzzle(uint8_t *out);

static void gen_full_grid(uint8_t *out, Rng *r) {
    if (seed_fill(out, r)) return;
    int model = 0;
    if (NMODELS > 1) model = rndn(r, NMODELS);
    for (int attempt = 0; attempt < 10000; attempt++) {
        use_model(model);
        State s;
        for (int i = 0; i < 81; i++) { s.cand[i] = 0x1FF; s.val[i] = 0; }
        s.solved = 0;
        if (gen_full_rec(&s, r)) {
            memcpy(out, s.val, 81);
            return;
        }
        if (NMODELS > 1) model ^= 1;
    }
    memset(out, 0, 81);
}

static int dig_to_minimal(uint8_t *p, Rng *r) {
    int pos[81], n = 0;
    for (int i = 0; i < 81; i++) if (p[i]) pos[n++] = i;
    shuffle(pos, n, r);
    int clues = n;
    for (int k = 0; k < n; k++) {
        int i = pos[k];
        uint8_t saved = p[i];
        p[i] = 0;
        if (solve_count(p, 2) == 1) clues--;
        else p[i] = saved;
    }
    return clues;
}

// ---- Global shared state ----
static uint8_t WIN_PUZZLE[81];
static uint8_t WIN_SOL[81];
static double START_TIME;

// Global lock-free-ish visited set (4M entries = 32 MB)
#define GVIS_BITS 20
#define GVIS_SIZE (1u << GVIS_BITS)
#define GVIS_MASK (GVIS_SIZE - 1u)
static uint64_t GVIS[GVIS_SIZE];

static int gvis_add(uint64_t h) {
    uint32_t idx = (uint32_t)(h & GVIS_MASK);
    for (int probe = 0; probe < 12; probe++) {
        uint64_t cur = GVIS[idx];
        if (cur == h) return 0;
        if (cur == 0) {
            GVIS[idx] = h;
            return 1;
        }
        idx = (idx + 1) & GVIS_MASK;
    }
    GVIS[h & GVIS_MASK] = h;
    return 1;
}

// Shared 18-clue and 19-clue pools with tightness score (lower is tighter)
typedef struct {
    uint8_t p[81];
    int score;
} ScoredPuzzle;

#define POOL_LEVELS 82
#define GPOOL18_CAP 4096
#define GPOOL19_CAP 8192
static ScoredPuzzle GPOOL[POOL_LEVELS][GPOOL18_CAP];
static int GPOOLN[POOL_LEVELS];
static int POOL_LO = 8, POOL_HI = 9;
static int TARGET_STOP = 0;
static int MODE_DIG = 0, DIG_TRIALS = 200;
static int clues_of(const uint8_t *p) { int n = 0; for (int i = 0; i < 81; i++) n += p[i] != 0; return n; }


static void pool_push(int lvl, const uint8_t *p, int score, Rng *r) {
    lvl = clues_of(p);
    if (lvl < 0 || lvl >= POOL_LEVELS) return;
    if (!gvis_add(hash_puzzle(p))) return;
    if (GPOOLN[lvl] < GPOOL18_CAP) {
        memcpy(GPOOL[lvl][GPOOLN[lvl]].p, p, 81);
        GPOOL[lvl][GPOOLN[lvl]].score = score;
        GPOOLN[lvl]++;
    } else {
        int idx = rndn(r, GPOOL18_CAP);
        if (score <= GPOOL[lvl][idx].score || rndn(r, 4) == 0) {
            memcpy(GPOOL[lvl][idx].p, p, 81);
            GPOOL[lvl][idx].score = score;
        }
    }
}
static int pool_pop(int lvl, uint8_t *out, Rng *r) {
    if (lvl < 0 || lvl >= POOL_LEVELS || GPOOLN[lvl] == 0) return 0;
    int best_i = rndn(r, GPOOLN[lvl]);
    int best_s = GPOOL[lvl][best_i].score;
    for (int t = 0; t < 3; t++) {
        int cand_i = rndn(r, GPOOLN[lvl]);
        if (GPOOL[lvl][cand_i].score < best_s) { best_s = GPOOL[lvl][cand_i].score; best_i = cand_i; }
    }
    memcpy(out, GPOOL[lvl][best_i].p, 81);
    GPOOL[lvl][best_i] = GPOOL[lvl][--GPOOLN[lvl]];
    return 1;
}
static void push_pool18(const uint8_t *p, int score, Rng *r) { pool_push(clues_of(p), p, score, r); }
static void push_pool19(const uint8_t *p, int score, Rng *r) { pool_push(clues_of(p), p, score, r); }

static double now_sec(void) {
    return host_now_ms() / 1000.0;
}

static void puzzle_to_str(const uint8_t *p, char *s) {
    for (int i = 0; i < 81; i++) s[i] = p[i] ? (char)('0' + p[i]) : '.';
    s[81] = 0;
}

static void royle_pool(const uint8_t *p, int clues, Rng *r);
static void royle_remember(const uint8_t *p, int clues);

static int clues_now(const uint8_t *p) {
    int n = 0;
    for (int i = 0; i < 81; i++) n += p[i] != 0;
    return n;
}


#define EMIT_CAP 192
static uint64_t EMIT_HASH[EMIT_CAP];
static int EMIT_N;
static int EMIT_AT;

static int emit_seen(uint64_t h) {
    for (int i = 0; i < EMIT_N; i++) if (EMIT_HASH[i] == h) return 1;
    return 0;
}
static void emit_remember(uint64_t h) {
    if (emit_seen(h)) return;
    if (EMIT_N < EMIT_CAP) EMIT_HASH[EMIT_N++] = h;
    else {
        EMIT_HASH[EMIT_AT] = h;
        EMIT_AT = (EMIT_AT + 1) % EMIT_CAP;
    }
}
static void emit_reset(void) {
    EMIT_N = 0;
    EMIT_AT = 0;
}

static void report_puzzle(int tid, int clues, const uint8_t *p, uint64_t steps) {
    (void)tid;
    (void)steps;
    clues = clues_now(p);
    if (solve_count(p, 2) != 1) return;
    if (clues > GLOBAL_BEST) return;
    uint64_t emit_hash = hash_puzzle(p);
    if (clues == GLOBAL_BEST && emit_seen(emit_hash)) {
        royle_remember(p, clues);
        return;
    }
    if (clues < GLOBAL_BEST) GLOBAL_BEST = clues;
    uint8_t sol[81];
    if (!solve_one(p, sol)) return;
    memcpy(WIN_PUZZLE, p, 81);
    memcpy(WIN_SOL, sol, 81);
    emit_remember(emit_hash);
    host_breakthrough(clues, (int)((now_sec() - START_TIME) * 1000.0));
    royle_remember(p, clues);
}

static uint64_t TOTAL_18_CHECKED = 0;
static uint64_t TOTAL_19_CHECKED = 0;
static uint64_t TOTAL_PAIRS_TESTED = 0;
static uint64_t TOTAL_PAIRS_EXACT = 0;


static void royle_pool(const uint8_t *p, int clues, Rng *r) {
    pool_push(clues, p, 400, r);
}


// ---- Royle-style perturbations ----
// These start only from puzzles this search has already found. There is no catalogue.
// A result is kept only after a complete uniqueness count. An early enumeration stop
// is treated as incomplete and is not used as a uniqueness claim.
static void royle_remember(const uint8_t *p, int clues);

#define ROYLE_SEEN 64
static uint8_t ROYLE_P[ROYLE_SEEN][81];
static int ROYLE_K[ROYLE_SEEN];
static int ROYLE_N = 0;
static int ROYLE_AT = 0;

static void royle_reset(void) {
    ROYLE_N = 0;
    ROYLE_AT = 0;
}

static void royle_remember(const uint8_t *p, int clues) {
    if (GLOBAL_BEST >= 81 || clues < 1 || clues > GLOBAL_BEST + 1) return;
    for (int i = 0; i < ROYLE_N; i++) {
        if (memcmp(ROYLE_P[i], p, 81) == 0) return;
    }
    int slot;
    if (ROYLE_N < ROYLE_SEEN) slot = ROYLE_N++;
    else {
        slot = ROYLE_AT;
        ROYLE_AT = (ROYLE_AT + 1) % ROYLE_SEEN;
    }
    memcpy(ROYLE_P[slot], p, 81);
    ROYLE_K[slot] = clues;
}

static int royle_repair(uint8_t *p, Rng *r) {
    int n = solve_count(p, 2);
    if (n == 1) return 1;
    if (n == 0) return 0;
    uint8_t sol[81];
    if (!solve_one(p, sol)) return 0;
    int emp[81], ne = 0;
    for (int i = 0; i < 81; i++) if (!p[i]) emp[ne++] = i;
    shuffle(emp, ne, r);
    for (int k = 0; k < ne && solve_count(p, 2) != 1; k++) p[emp[k]] = sol[emp[k]];
    return solve_count(p, 2) == 1;
}

static void royle_keep(uint8_t *p, Rng *r) {
    if (!royle_repair(p, r)) return;
    int k = dig_to_minimal(p, r);
    if (solve_count(p, 2) != 1) return;
    if (k <= GLOBAL_BEST) report_puzzle(0, k, p, 0);
    if (GLOBAL_BEST < 81 && k <= GLOBAL_BEST + 1) {
        royle_pool(p, k, r);
        royle_remember(p, k);
    }
}

static void royle_swap_digits(const uint8_t *src, uint8_t *out, Rng *r) {
    int a = 1 + rndn(r, 9);
    int b = 1 + rndn(r, 8);
    if (b >= a) b++;
    memcpy(out, src, 81);
    for (int i = 0; i < 81; i++) {
        if (out[i] == a) out[i] = (uint8_t)b;
        else if (out[i] == b) out[i] = (uint8_t)a;
    }
}

static int royle_move_clue(const uint8_t *src, uint8_t *out, Rng *r) {
    uint8_t sol[81];
    if (!solve_one(src, sol)) return 0;
    int clues[81], nc = 0, empty[81], ne = 0;
    for (int i = 0; i < 81; i++) {
        if (src[i]) clues[nc++] = i;
        else empty[ne++] = i;
    }
    if (!nc || !ne) return 0;
    memcpy(out, src, 81);
    out[clues[rndn(r, nc)]] = 0;
    int to = empty[rndn(r, ne)];
    out[to] = sol[to];
    return 1;
}

static int royle_change_digit(const uint8_t *src, uint8_t *out, Rng *r) {
    int clues[81], nc = 0;
    for (int i = 0; i < 81; i++) if (src[i]) clues[nc++] = i;
    if (!nc) return 0;
    memcpy(out, src, 81);
    int cell = clues[rndn(r, nc)];
    int d = 1 + rndn(r, 8);
    if (d >= src[cell]) d++;
    out[cell] = (uint8_t)d;
    return 1;
}

static int royle_relabel(const uint8_t *src, uint8_t *out, Rng *r) {
    int perm[10];
    for (int d = 1; d <= 9; d++) perm[d] = d;
    for (int d = 9; d > 1; d--) {
        int j = 1 + rndn(r, d);
        int t = perm[d]; perm[d] = perm[j]; perm[j] = t;
    }
    memcpy(out, src, 81);
    for (int i = 0; i < 81; i++) if (out[i]) out[i] = (uint8_t)perm[out[i]];
    return 1;
}

static void royle_batch(Rng *r) {
    if (ROYLE_N == 0 || GLOBAL_BEST >= 81 || host_should_stop()) return;
    int pick = -1;
    for (int t = 0; t < 10; t++) {
        int i = rndn(r, ROYLE_N);
        if (ROYLE_K[i] == GLOBAL_BEST || ROYLE_K[i] == GLOBAL_BEST + 1) { pick = i; break; }
    }
    if (pick < 0) return;
    uint8_t src[81];
    memcpy(src, ROYLE_P[pick], 81);
    uint8_t cand[81];
    for (int t = 0; t < 4; t++) {
        if (host_should_stop()) return;
        int kind = rndn(r, 4);
        int ok = 1;
        if (kind == 0) royle_swap_digits(src, cand, r);
        else if (kind == 1) ok = royle_move_clue(src, cand, r);
        else if (kind == 2) ok = royle_change_digit(src, cand, r);
        else ok = royle_relabel(src, cand, r);
        if (ok) royle_keep(cand, r);
    }
}

// Combined 1-swap expansion + monotonicity-pruned 2-to-1 reduction!
// Returns 1 if reduced to clues-1 (written to drop_out), 0 otherwise.
static int analyze_and_reduce(const uint8_t *p, int clues, int sol_lim1, int node_lim1,
                              int sol_lim2, int node_lim2,
                              uint8_t *drop_out, int push_neighbors, Rng *r, EnumCtx *ctx) {
    int pos[81], n = 0;
    for (int i = 0; i < 81; i++) if (p[i]) pos[n++] = i;
    shuffle(pos, n, r);

    uint8_t work[81];
    memcpy(work, p, 81);

    int ns1[81];
    int tight_list[81], nt = 0;
    int score = 0;

    // Step 1: all n single-clue removals -> gives exact 1-swaps AND monotonicity bounds for pairs!
    for (int a = 0; a < n; a++) {
        if (FOUND_17) return 0;
        int ia = pos[a];
        uint8_t va = work[ia];
        work[ia] = 0;
        int ns = solve_enum(work, sol_lim1, node_lim1, ctx, NULL, (uint32_t)rnd64(r));
        if (!ctx->aborted) {
            ns1[a] = ns;
            score += ns;
            if (ns < sol_lim2) tight_list[nt++] = a;
            if (push_neighbors && ns > 1) {
                // Collect 1-swap neighbors!
                int n_pushed = 0;
                for (int i = 0; i < 81; i++) {
                    if (work[i]) continue;
                    for (int d = 0; d < 9; d++) {
                        if (i == ia && d + 1 == va) continue;
                        if (ctx->cnt[i][d] == 1) {
                            uint8_t q[81];
                            memcpy(q, work, 81);
                            q[i] = (uint8_t)(d + 1);
                            if (GLOBAL_BEST < 81 && (clues == GLOBAL_BEST || clues == GLOBAL_BEST + 1)) pool_push(clues, q, ns * 10 + n_pushed, r);
                            n_pushed++;
                        }
                    }
                }
            }
        } else {
            ns1[a] = sol_lim1 + 1000;
            score += sol_lim1;
        }
        work[ia] = va;
    }

    // Step 2: ONLY test pairs (a, b) where BOTH ns1[a] < sol_lim2 AND ns1[b] < sol_lim2!
    // Sort tight_list by ns1 ascending so we test the tightest pairs first.
    for (int i = 1; i < nt; i++) {
        int key = tight_list[i], j = i - 1;
        while (j >= 0 && ns1[tight_list[j]] > ns1[key]) {
            tight_list[j + 1] = tight_list[j]; j--;
        }
        tight_list[j + 1] = key;
    }

    for (int ii = 0; ii < nt; ii++) {
        int a = tight_list[ii];
        int ia = pos[a];
        uint8_t va = work[ia];
        work[ia] = 0;
        for (int jj = ii + 1; jj < nt; jj++) {
            if (FOUND_17) { work[ia] = va; return 0; }
            int b = tight_list[jj];
            // Heuristic prune: if product of single-removal counts is huge, unlikely to be < sol_lim2
            if (ns1[a] * ns1[b] > sol_lim2 * 6) continue;
            int ib = pos[b];
            uint8_t vb = work[ib];
            work[ib] = 0;

            TOTAL_PAIRS_TESTED++;
            int ns = solve_enum(work, sol_lim2, node_lim2, ctx, NULL, (uint32_t)rnd64(r));
            if (!ctx->aborted && ns > 0) {
                TOTAL_PAIRS_EXACT++;
                for (int i = 0; i < 81; i++) {
                    if (work[i]) continue;
                    for (int d = 0; d < 9; d++) {
                        if (ctx->cnt[i][d] == 1) {
                            memcpy(drop_out, work, 81);
                            drop_out[i] = (uint8_t)(d + 1);
                            if (solve_count(drop_out, 2) == 1) {
                                work[ib] = vb; work[ia] = va;
                                return 1;
                            }
                        }
                    }
                }
            }
            work[ib] = vb;
        }
        work[ia] = va;
    }
    return 0;
}

static int perturb_alt_sol(const uint8_t *p, uint8_t *out, int k_rem, Rng *r, EnumCtx *ctx) {
    uint8_t orig_sol[81];
    solve_one(p, orig_sol);
    memcpy(out, p, 81);
    int pos[81], n = 0;
    for (int i = 0; i < 81; i++) if (out[i]) pos[n++] = i;
    shuffle(pos, n, r);
    if (k_rem > n) k_rem = n;
    for (int k = 0; k < k_rem; k++) out[pos[k]] = 0;

    int ns = solve_enum(out, 120, 8000, ctx, orig_sol, (uint32_t)rnd64(r));
    if (ns == 1 && !ctx->aborted) return dig_to_minimal(out, r);

    uint8_t target[81];
    if (ctx->has_alt > 0) memcpy(target, ctx->alt_sol, 81);
    else if (ns >= 1) memcpy(target, ctx->first_sol, 81);
    else memcpy(target, orig_sol, 81);

    for (int iter = 0; iter < 12; iter++) {
        int cands[81], nc = 0;
        int best_c = -1, best_cnt = 1000000;
        for (int i = 0; i < 81; i++) {
            if (out[i]) continue;
            int c = ctx->cnt[i][target[i] - 1];
            if (c < ns) {
                cands[nc++] = i;
                if (c < best_cnt) { best_cnt = c; best_c = i; }
            }
        }
        if (nc == 0) break;
        int pick = (rndn(r, 10) < 7 && best_c >= 0) ? best_c : cands[rndn(r, nc)];
        out[pick] = target[pick];
        ns = solve_enum(out, 120, 4000, ctx, target, (uint32_t)rnd64(r));
        if (ns == 1 && !ctx->aborted) break;
    }
    if (solve_count(out, 2) != 1) {
        int emp[81], ne = 0;
        for (int i = 0; i < 81; i++) if (!out[i]) emp[ne++] = i;
        shuffle(emp, ne, r);
        for (int k = 0; k < ne && solve_count(out, 2) != 1; k++) out[emp[k]] = target[emp[k]];
    }
    return dig_to_minimal(out, r);
}

typedef struct { int tid; uint64_t seed; int max_sec; } ThreadArg;

static void worker(void *arg) {
    ThreadArg *ta = (ThreadArg *)arg;
    Rng rng;
    rng_seed(&rng, ta->seed, (uint64_t)ta->tid + 1);
    EnumCtx ctx;
    uint64_t steps = 0;

    while (!FOUND_17) {
        if (host_should_stop()) break;

        uint8_t cur[81];
        int cur_k;

        // Thread 0 does 30% fresh-grid exploration to keep feeding diverse 18-clue seeds;
        // other threads prioritize the shared 18-clue pool!
        int force_fresh = (ta->tid == 0 && rndn(&rng, 10) < 3);
        int gb = GLOBAL_BEST; int lo = (gb < 81) ? gb : POOL_LO; if (lo < 8) lo = 8; int hi = lo + 1;
        if (seed_take_puzzle(cur)) {
            cur_k = dig_to_minimal(cur, &rng);
        } else if (!force_fresh && pool_pop(lo, cur, &rng)) {
            cur_k = clues_of(cur);
        } else if (!force_fresh && pool_pop(hi, cur, &rng)) {
            cur_k = clues_of(cur);
        } else {
            uint8_t full[81];
            gen_full_grid(full, &rng);
            memcpy(cur, full, 81);
            cur_k = dig_to_minimal(cur, &rng);
        }
        if (cur_k <= GLOBAL_BEST + 1) royle_remember(cur, cur_k);
        if ((steps & 3u) == 0) royle_batch(&rng);

        int stale = 0;
        while (!FOUND_17 && stale < 20) {
            if (host_should_stop()) break;
            steps++;
            report_puzzle(ta->tid, cur_k, cur, steps);

            if (cur_k == lo) {
                TOTAL_18_CHECKED++;
                uint8_t next[81];
                if (analyze_and_reduce(cur, cur_k, 250, 4000, 300, 5000, next, 1, &rng, &ctx)) {
                    int nk = dig_to_minimal(next, &rng);
                    report_puzzle(ta->tid, nk, next, steps);
                    if (nk < cur_k) break;
                }
                // 2 alt-sol perturbations to jump across 1-swap components
                for (int t = 0; t < 2 && !FOUND_17; t++) {
                    uint8_t cand[81];
                    int ck = perturb_alt_sol(cur, cand, 2 + (t & 1), &rng, &ctx);
                    if (ck < cur_k) { report_puzzle(ta->tid, ck, cand, steps); break; }
                    else if (ck == cur_k) push_pool18(cand, 500, &rng);
                    else if (ck == cur_k + 1) push_pool19(cand, 500, &rng);
                }
                break;
            } else if (cur_k == hi) {
                TOTAL_19_CHECKED++;
                uint8_t next[81];
                if (analyze_and_reduce(cur, cur_k, 150, 2500, 150, 2500, next, 1, &rng, &ctx)) {
                    int nk = dig_to_minimal(next, &rng);
                    memcpy(cur, next, 81);
                    cur_k = nk;
                    stale = 0;
                    continue;
                }
                int improved = 0;
                for (int t = 0; t < 2; t++) {
                    uint8_t cand[81];
                    int ck = perturb_alt_sol(cur, cand, 2 + rndn(&rng, 2), &rng, &ctx);
                    if (ck < cur_k) {
                        memcpy(cur, cand, 81);
                        cur_k = ck; stale = 0; improved = 1;
                        break;
                    } else if (ck == cur_k) push_pool19(cand, 500, &rng);
                }
                if (!improved) break;
            } else {
                uint8_t next[81];
                if (cur_k <= hi + 3 && analyze_and_reduce(cur, cur_k, 100, 1500, 100, 1500, next, 0, &rng, &ctx)) {
                    int nk = dig_to_minimal(next, &rng);
                    memcpy(cur, next, 81);
                    cur_k = nk; stale = 0;
                    continue;
                }
                int k_rem = (cur_k >= 23) ? (2 + rndn(&rng, 3)) : (2 + rndn(&rng, 2));
                int ck = perturb_alt_sol(cur, next, k_rem, &rng, &ctx);
                if (ck < cur_k) { memcpy(cur, next, 81); cur_k = ck; stale = 0; }
                else if (ck == cur_k && rndn(&rng, 3) == 0) { memcpy(cur, next, 81); stale++; }
                else stale++;
            }
        }
    }
}


static uint64_t SEARCH_SEED = 1;
static int SEARCH_TID = 0;

void search_begin(uint32_t seed_lo, uint32_t seed_hi, int tid) {
    init_tables();
    memset(GVIS, 0, sizeof(GVIS));
    FOUND_17 = 0;
    GLOBAL_BEST = 81;
    emit_reset();
    TOTAL_18_CHECKED = 0;
    TOTAL_19_CHECKED = 0;
    TOTAL_PAIRS_TESTED = 0;
    TOTAL_PAIRS_EXACT = 0;
    for (int i = 0; i < POOL_LEVELS; i++) GPOOLN[i] = 0;
    royle_reset();
    POOL_LO = 8;
    POOL_HI = 9;
    TARGET_STOP = 0;
    START_TIME = now_sec();
    SEARCH_SEED = ((uint64_t)seed_hi << 32) | (uint64_t)seed_lo;
    SEARCH_TID = tid;
}

int run_search(uint32_t seed_lo, uint32_t seed_hi, int tid) {
    search_begin(seed_lo, seed_hi, tid);
    ThreadArg ta;
    ta.tid = SEARCH_TID;
    ta.seed = SEARCH_SEED;
    ta.max_sec = 0;
    worker(&ta);
    return GLOBAL_BEST < 81 ? 1 : 0;
}

uint8_t *puzzle_ptr(void) { return WIN_PUZZLE; }
uint8_t *solution_ptr(void) { return WIN_SOL; }
int best_clues(void) { return GLOBAL_BEST; }

static uint8_t SEED_SOL[81];
static uint8_t SEED_PUZZLE[81];
static int SEED_MODE = 0;
static int SEED_GENS = 0;
static int SEED_PUZZLE_DONE = 0;

__attribute__((export_name("seed_solution_ptr")))
uint8_t *seed_solution_ptr(void) { return SEED_SOL; }

__attribute__((export_name("seed_puzzle_ptr")))
uint8_t *seed_puzzle_ptr(void) { return SEED_PUZZLE; }

__attribute__((export_name("set_seed_mode")))
void set_seed_mode(int mode) {
    SEED_MODE = mode;
    SEED_GENS = 0;
    SEED_PUZZLE_DONE = 0;
}

static int seed_take_puzzle(uint8_t *out) {
    if (SEED_MODE != 2 || SEED_PUZZLE_DONE) return 0;
    SEED_PUZZLE_DONE = 1;
    memcpy(out, SEED_PUZZLE, 81);
    return 1;
}

static int seed_grid_ok(const uint8_t *grid) {
    for (int i = 0; i < 81; i++) if (grid[i] < 1 || grid[i] > 9) return 0;
    return solve_count(grid, 1) == 1;
}

static void seed_apply_map(uint8_t *grid, const int *map) {
    for (int i = 0; i < 81; i++) grid[i] = (uint8_t)map[grid[i]];
}

static int seed_fill(uint8_t *out, Rng *r) {
    if (!SEED_MODE) return 0;
    const uint8_t *base = SEED_SOL;
    if (GLOBAL_BEST < 81 && (SEED_GENS & 1)) base = WIN_SOL;
    memcpy(out, base, 81);
    SEED_GENS++;
    if (SEED_GENS == 1) return 1;

    int map[10];
    for (int d = 0; d <= 9; d++) map[d] = d;
    int kind = rndn(r, 4);
    if (kind == 0) {
        int a = 1 + rndn(r, 9);
        int b = 1 + rndn(r, 9);
        if (a != b) { map[a] = b; map[b] = a; }
    } else if (kind == 1) {
        int a = 1 + rndn(r, 9);
        int b = 1 + rndn(r, 9);
        int c = 1 + rndn(r, 9);
        if (a != b && b != c && a != c) { map[a] = b; map[b] = c; map[c] = a; }
    }
    if (kind <= 1) {
        uint8_t trial[81];
        memcpy(trial, out, 81);
        seed_apply_map(trial, map);
        if (seed_grid_ok(trial)) {
            memcpy(out, trial, 81);
            return 1;
        }
    }

    if (kind == 2) {
        uint8_t trial[81];
        memcpy(trial, out, 81);
        int band = rndn(r, 3);
        int r1 = band * 3 + rndn(r, 3);
        int r2 = band * 3 + rndn(r, 3);
        if (r1 != r2) {
            for (int c = 0; c < 9; c++) {
                uint8_t t = trial[r1 * 9 + c];
                trial[r1 * 9 + c] = trial[r2 * 9 + c];
                trial[r2 * 9 + c] = t;
            }
            if (seed_grid_ok(trial)) {
                memcpy(out, trial, 81);
                return 1;
            }
        }
    }

    uint8_t partial[81];
    memcpy(partial, out, 81);
    int pos[81];
    for (int i = 0; i < 81; i++) pos[i] = i;
    shuffle(pos, 81, r);
    int drop = 16 + rndn(r, 18);
    if (drop > 40) drop = 40;
    for (int k = 0; k < drop; k++) partial[pos[k]] = 0;
    EnumCtx ctx;
    solve_enum(partial, 12, 30000, &ctx, out, (uint32_t)rnd64(r));
    if (ctx.has_alt > 0 && seed_grid_ok(ctx.alt_sol)) memcpy(out, ctx.alt_sol, 81);
    return 1;
}
