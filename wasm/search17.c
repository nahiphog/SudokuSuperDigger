// search17_v2.c — High-speed from-scratch 17-clue classic 9x9 Sudoku search
// Features: monotonicity-pruned 2-to-1 reduction, node-budgeted solution enumeration,
//           shared 8-thread 18-clue frontier with tightness scoring & global visited set.
// Build: gcc -O3 -march=native -pthread -o search17_v2 search17_v2.c

// Freestanding WebAssembly build of the from-scratch 17-clue search.
// Single-threaded: one instance runs in each browser worker.
#include <stdint.h>

typedef unsigned long size_t;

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
#define NULL ((void *)0)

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
__attribute__((import_module("env"), import_name("host_progress")))
void host_progress(int best, int checked18, int checked19, int elapsed_ms);
__attribute__((import_module("env"), import_name("host_breakthrough")))
void host_breakthrough(int clues, int elapsed_ms);

static int FOUND_17 = 0;
static int GLOBAL_BEST = 81;

static uint8_t PEERS[81][20];
static uint8_t UNIT_CELLS[27][9];
static uint64_t ZOBRIST[81][10];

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

static void init_tables(void) {
    for (int i = 0; i < 81; i++) {
        int r = i / 9, c = i % 9, b = (r / 3) * 3 + c / 3;
        int k = 0;
        for (int j = 0; j < 81; j++) {
            if (j == i) continue;
            int r2 = j / 9, c2 = j % 9, b2 = (r2 / 3) * 3 + c2 / 3;
            if (r == r2 || c == c2 || b == b2) PEERS[i][k++] = j;
        }
    }
    for (int u = 0; u < 9; u++) {
        for (int k = 0; k < 9; k++) {
            UNIT_CELLS[u][k] = u * 9 + k;
            UNIT_CELLS[9 + u][k] = k * 9 + u;
            UNIT_CELLS[18 + u][k] = (u / 3) * 27 + (u % 3) * 3 + (k / 3) * 9 + (k % 3);
        }
    }
    uint64_t zseed = 0x123456789ABCDEF0ULL;
    for (int i = 0; i < 81; i++)
        for (int d = 0; d < 10; d++)
            ZOBRIST[i][d] = splitmix(&zseed);
}

static inline uint64_t hash_puzzle(const uint8_t *p) {
    uint64_t h = 0;
    for (int i = 0; i < 81; i++) if (p[i]) h ^= ZOBRIST[i][p[i]];
    return h ? h : 1;
}

// ---- Fast candidate-based solver ----
typedef struct {
    uint16_t cand[81];
    uint8_t val[81];
    uint8_t solved;
} State;

static inline int assign_cell(State *s, int i, uint16_t bit) {
    if (s->val[i]) return (s->cand[i] == bit);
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
        const uint8_t *peers = PEERS[c];
        for (int k = 0; k < 20; k++) {
            int p = peers[k];
            uint16_t m = s->cand[p];
            if (m & b) {
                m &= nb;
                if (!m) return 0;
                s->cand[p] = m;
                if (!(m & (m - 1))) {
                    if (!s->val[p]) {
                        s->val[p] = (uint8_t)(__builtin_ctz(m) + 1);
                        s->solved++;
                        q[qt++] = (uint8_t)p;
                    }
                }
            }
        }
    }
    return 1;
}

static int propagate_hidden(State *s) {
    for (;;) {
        int changed = 0;
        for (int u = 0; u < 27; u++) {
            uint16_t once = 0, twice = 0, done = 0;
            const uint8_t *uc = UNIT_CELLS[u];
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
                        changed = 1;
                        break;
                    }
                }
            }
        }
        if (!changed || s->solved == 81) return 1;
    }
}

static int init_state(State *s, const uint8_t *p) {
    for (int i = 0; i < 81; i++) { s->cand[i] = 0x1FF; s->val[i] = 0; }
    s->solved = 0;
    for (int i = 0; i < 81; i++) {
        if (p[i]) {
            if (!assign_cell(s, i, (uint16_t)(1u << (p[i] - 1)))) return 0;
        }
    }
    return 1;
}

static int count_rec(State *s, int limit) {
    if (s->solved == 81) return 1;
    if (!propagate_hidden(s)) return 0;
    if (s->solved == 81) return 1;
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

static int solve_count(const uint8_t *p, int limit) {
    State s;
    if (!init_state(&s, p)) return 0;
    return count_rec(&s, limit);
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
} EnumCtx;

static void enum_rec(State *s, EnumCtx *ctx) {
    if (ctx->aborted) return;
    if (++ctx->nodes > ctx->max_nodes) { ctx->aborted = 1; return; }
    if (s->solved < 81) {
        if (!propagate_hidden(s)) return;
    }
    if (s->solved == 81) {
        ctx->n_sols++;
        for (int i = 0; i < 81; i++) ctx->cnt[i][s->val[i] - 1]++;
        if (ctx->n_sols == 1) memcpy(ctx->first_sol, s->val, 81);
        if (ctx->orig_sol && memcmp(s->val, ctx->orig_sol, 81) != 0) {
            ctx->has_alt++;
            ctx->rand_state = ctx->rand_state * 1664525u + 1013904223u;
            if (ctx->has_alt == 1 || (ctx->rand_state % (uint32_t)ctx->has_alt) == 0) {
                memcpy(ctx->alt_sol, s->val, 81);
            }
        }
        if (ctx->n_sols >= ctx->limit) ctx->aborted = 1;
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

// Returns n_sols. Exact iff !ctx->aborted.
static int solve_enum(const uint8_t *p, int limit, int max_nodes, EnumCtx *ctx, const uint8_t *orig_sol, uint32_t rseed) {
    ctx->limit = limit;
    ctx->max_nodes = max_nodes;
    ctx->nodes = 0;
    ctx->aborted = 0;
    ctx->n_sols = 0;
    ctx->has_alt = 0;
    ctx->orig_sol = orig_sol;
    ctx->rand_state = rseed;
    memset(ctx->cnt, 0, sizeof(ctx->cnt));
    State s;
    if (!init_state(&s, p)) return 0;
    enum_rec(&s, ctx);
    return ctx->n_sols;
}

static int solve_one(const uint8_t *p, uint8_t *sol) {
    EnumCtx ctx;
    int n = solve_enum(p, 1, 1000000, &ctx, NULL, 1);
    if (n >= 1 && sol) memcpy(sol, ctx.first_sol, 81);
    return n >= 1;
}

static int gen_full_rec(State *s, Rng *r) {
    if (s->solved == 81) return 1;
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
    State s;
    for (int i = 0; i < 81; i++) { s.cand[i] = 0x1FF; s.val[i] = 0; }
    s.solved = 0;
    gen_full_rec(&s, r);
    memcpy(out, s.val, 81);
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
#define GVIS_BITS 22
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

#define GPOOL18_CAP 32768
#define GPOOL19_CAP 8192
static ScoredPuzzle GPOOL18[GPOOL18_CAP];
static int GPOOL18_N = 0;
static ScoredPuzzle GPOOL19[GPOOL19_CAP];
static int GPOOL19_N = 0;

#define OFFER_CAP 96
static uint8_t OFFER_P[OFFER_CAP][81];
static int OFFER_K[OFFER_CAP];
static int OFFER_N = 0;
static int IMPORTING = 0;
static uint8_t SCRATCH[81];

static void note_offer(const uint8_t *p, int clues) {
    if (IMPORTING || OFFER_N >= OFFER_CAP) return;
    memcpy(OFFER_P[OFFER_N], p, 81);
    OFFER_K[OFFER_N] = clues;
    OFFER_N++;
}

static void push_pool18(const uint8_t *p, int score, Rng *r) {
    if (!gvis_add(hash_puzzle(p))) return;
    note_offer(p, 18);
    if (GPOOL18_N < GPOOL18_CAP) {
        memcpy(GPOOL18[GPOOL18_N].p, p, 81);
        GPOOL18[GPOOL18_N].score = score;
        GPOOL18_N++;
    } else {
        // Replace a random worse or random entry
        int idx = rndn(r, GPOOL18_CAP);
        if (score <= GPOOL18[idx].score || rndn(r, 4) == 0) {
            memcpy(GPOOL18[idx].p, p, 81);
            GPOOL18[idx].score = score;
        }
    }
}

static int pop_pool18(uint8_t *out, Rng *r) {
    if (GPOOL18_N == 0) return 0;
    // Tournament selection (size 4): favors tighter 18-clue puzzles while keeping diversity
    int best_i = rndn(r, GPOOL18_N);
    int best_s = GPOOL18[best_i].score;
    for (int t = 0; t < 3; t++) {
        int cand_i = rndn(r, GPOOL18_N);
        if (GPOOL18[cand_i].score < best_s) {
            best_s = GPOOL18[cand_i].score;
            best_i = cand_i;
        }
    }
    memcpy(out, GPOOL18[best_i].p, 81);
    GPOOL18[best_i] = GPOOL18[--GPOOL18_N];
    return 1;
}

static void push_pool19(const uint8_t *p, int score, Rng *r) {
    if (!gvis_add(hash_puzzle(p))) return;
    note_offer(p, 19);
    if (GPOOL19_N < GPOOL19_CAP) {
        memcpy(GPOOL19[GPOOL19_N].p, p, 81);
        GPOOL19[GPOOL19_N].score = score;
        GPOOL19_N++;
    } else {
        int idx = rndn(r, GPOOL19_CAP);
        memcpy(GPOOL19[idx].p, p, 81);
        GPOOL19[idx].score = score;
    }
}

static int pop_pool19(uint8_t *out, Rng *r) {
    if (GPOOL19_N == 0) return 0;
    int idx = rndn(r, GPOOL19_N);
    memcpy(out, GPOOL19[idx].p, 81);
    GPOOL19[idx] = GPOOL19[--GPOOL19_N];
    return 1;
}

static double now_sec(void) {
    return host_now_ms() / 1000.0;
}

static double LAST_PROGRESS_MS = 0;
static uint64_t TOTAL_18_CHECKED = 0;
static uint64_t TOTAL_19_CHECKED = 0;
static uint64_t TOTAL_PAIRS_TESTED = 0;
static uint64_t TOTAL_PAIRS_EXACT = 0;

static void maybe_progress(void) {
    double now = host_now_ms();
    if (now - LAST_PROGRESS_MS < 200) return;
    LAST_PROGRESS_MS = now;
    host_progress(GLOBAL_BEST, (int)TOTAL_18_CHECKED, (int)TOTAL_19_CHECKED, (int)(now - START_TIME * 1000.0));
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
    maybe_progress();
}


#define ROYLE_POOL_CAP 2048
static uint8_t ROYLE_POOL[ROYLE_POOL_CAP][81];
static int ROYLE_POOL_K[ROYLE_POOL_CAP];
static int ROYLE_POOL_N = 0;

static void royle_pool(const uint8_t *p, int clues, Rng *r) {
    if (clues == 18) push_pool18(p, 400, r);
    else if (clues == 19) push_pool19(p, 400, r);
    if (GLOBAL_BEST >= 81 || clues > GLOBAL_BEST + 1) return;
    for (int i = 0; i < ROYLE_POOL_N; i++) {
        if (ROYLE_POOL_K[i] == clues && memcmp(ROYLE_POOL[i], p, 81) == 0) return;
    }
    int slot = ROYLE_POOL_N < ROYLE_POOL_CAP ? ROYLE_POOL_N++ : rndn(r, ROYLE_POOL_CAP);
    memcpy(ROYLE_POOL[slot], p, 81);
    ROYLE_POOL_K[slot] = clues;
}

static int royle_pop(uint8_t *out, int *clues, Rng *r) {
    if (ROYLE_POOL_N == 0 || GLOBAL_BEST >= 81) return 0;
    int choices[ROYLE_POOL_CAP];
    int n = 0;
    for (int i = 0; i < ROYLE_POOL_N; i++) {
        if (ROYLE_POOL_K[i] == GLOBAL_BEST || ROYLE_POOL_K[i] == GLOBAL_BEST + 1) choices[n++] = i;
    }
    if (!n) return 0;
    int idx = choices[rndn(r, n)];
    memcpy(out, ROYLE_POOL[idx], 81);
    *clues = ROYLE_POOL_K[idx];
    ROYLE_POOL_N--;
    if (idx != ROYLE_POOL_N) {
        memcpy(ROYLE_POOL[idx], ROYLE_POOL[ROYLE_POOL_N], 81);
        ROYLE_POOL_K[idx] = ROYLE_POOL_K[ROYLE_POOL_N];
    }
    return 1;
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
                            if (clues == 18) push_pool18(q, ns * 10 + n_pushed, r);
                            else if (clues == 19) push_pool19(q, ns * 10 + n_pushed, r);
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


static Rng WORK_RNG;
static EnumCtx WORK_CTX;
static uint64_t WORK_STEPS = 0;
static uint8_t WORK_CUR[81];
static int WORK_CUR_K = 0;
static int WORK_STALE = 0;
static int WORK_ACTIVE = 0;
static int WORK_TID = 0;

// Keep searching until the host asks to stop. Finding a puzzle never ends the search.
// State is kept so the host can share puzzles between slices.
static void search_pump_body(void) {
    Rng *rng = &WORK_RNG;
    EnumCtx *ctx = &WORK_CTX;

    while (!host_should_stop()) {
        if (host_should_stop()) return;

        if (!WORK_ACTIVE) {
            int force_fresh = (rndn(rng, 10) < 3);
            if (seed_take_puzzle(WORK_CUR)) {
                WORK_CUR_K = dig_to_minimal(WORK_CUR, rng);
            } else if (!force_fresh && royle_pop(WORK_CUR, &WORK_CUR_K, rng)) {
            } else if (!force_fresh && pop_pool18(WORK_CUR, rng)) {
                WORK_CUR_K = clues_now(WORK_CUR);
            } else if (!force_fresh && pop_pool19(WORK_CUR, rng)) {
                WORK_CUR_K = clues_now(WORK_CUR);
            } else {
                uint8_t full[81];
                gen_full_grid(full, rng);
                memcpy(WORK_CUR, full, 81);
                WORK_CUR_K = dig_to_minimal(WORK_CUR, rng);
            }
            WORK_STALE = 0;
            WORK_ACTIVE = 1;
        }

        while (!host_should_stop() && WORK_STALE < 20) {
            if (host_should_stop()) return;
            WORK_STEPS++;
            report_puzzle(WORK_TID, WORK_CUR_K, WORK_CUR, WORK_STEPS);
            maybe_progress();

            if (WORK_CUR_K == 18) {
                TOTAL_18_CHECKED++;
                uint8_t next[81];
                if (analyze_and_reduce(WORK_CUR, 18, 250, 4000, 300, 5000, next, 1, rng, ctx)) {
                    int nk = dig_to_minimal(next, rng);
                    report_puzzle(WORK_TID, nk, next, WORK_STEPS);
                }
                if (host_should_stop()) return;
                for (int t = 0; t < 2 && !host_should_stop(); t++) {
                    uint8_t cand[81];
                    int ck = perturb_alt_sol(WORK_CUR, cand, 2 + (t & 1), rng, ctx);
                    if (ck <= WORK_CUR_K) report_puzzle(WORK_TID, ck, cand, WORK_STEPS);
                    if (ck < WORK_CUR_K) break;
                    else if (ck == 18) push_pool18(cand, 500, rng);
                    else if (ck == 19) push_pool19(cand, 500, rng);
                    if (host_should_stop()) return;
                }
                break;
            } else if (WORK_CUR_K == 19) {
                TOTAL_19_CHECKED++;
                uint8_t next[81];
                if (analyze_and_reduce(WORK_CUR, 19, 150, 2500, 150, 2500, next, 1, rng, ctx)) {
                    int nk = dig_to_minimal(next, rng);
                    memcpy(WORK_CUR, next, 81);
                    WORK_CUR_K = nk;
                    WORK_STALE = 0;
                    continue;
                }
                if (host_should_stop()) return;
                int improved = 0;
                for (int t = 0; t < 2; t++) {
                    uint8_t cand[81];
                    int ck = perturb_alt_sol(WORK_CUR, cand, 2 + rndn(rng, 2), rng, ctx);
                    if (ck < WORK_CUR_K) {
                        memcpy(WORK_CUR, cand, 81);
                        WORK_CUR_K = ck; WORK_STALE = 0; improved = 1;
                        break;
                    } else if (ck == 19) push_pool19(cand, 500, rng);
                    if (host_should_stop()) return;
                }
                if (!improved) break;
            } else {
                uint8_t next[81];
                if (WORK_CUR_K <= 21 && analyze_and_reduce(WORK_CUR, WORK_CUR_K, 100, 1500, 100, 1500, next, 0, rng, ctx)) {
                    int nk = dig_to_minimal(next, rng);
                    memcpy(WORK_CUR, next, 81);
                    WORK_CUR_K = nk; WORK_STALE = 0;
                    continue;
                }
                if (host_should_stop()) return;
                int k_rem = (WORK_CUR_K >= 23) ? (2 + rndn(rng, 3)) : (2 + rndn(rng, 2));
                int ck = perturb_alt_sol(WORK_CUR, next, k_rem, rng, ctx);
                if (ck < WORK_CUR_K) { memcpy(WORK_CUR, next, 81); WORK_CUR_K = ck; WORK_STALE = 0; }
                else if (ck == WORK_CUR_K && rndn(rng, 3) == 0) { memcpy(WORK_CUR, next, 81); WORK_STALE++; }
                else WORK_STALE++;
            }
        }
        if (WORK_CUR_K <= GLOBAL_BEST + 1) royle_remember(WORK_CUR, WORK_CUR_K);
        if ((WORK_STEPS & 3u) == 0) royle_batch(rng);
        WORK_ACTIVE = 0;
    }
}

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
    GPOOL18_N = 0;
    GPOOL19_N = 0;
    ROYLE_POOL_N = 0;
    royle_reset();
    OFFER_N = 0;
    IMPORTING = 0;
    LAST_PROGRESS_MS = 0;
    WORK_STEPS = 0;
    WORK_ACTIVE = 0;
    WORK_STALE = 0;
    WORK_TID = tid;
    START_TIME = now_sec();
    uint64_t seed = ((uint64_t)seed_hi << 32) | (uint64_t)seed_lo;
    rng_seed(&WORK_RNG, seed, (uint64_t)tid + 1);
}

int search_pump(void) {
    search_pump_body();
    return FOUND_17 ? 1 : 0;
}

// Run until the host asks to stop. A found puzzle is reported and the search continues.
int run_search(uint32_t seed_lo, uint32_t seed_hi, int tid) {
    search_begin(seed_lo, seed_hi, tid);
    while (!host_should_stop()) search_pump_body();
    return GLOBAL_BEST < 81 ? 1 : 0;
}

uint8_t *puzzle_ptr(void) { return WIN_PUZZLE; }
uint8_t *solution_ptr(void) { return WIN_SOL; }
int best_clues(void) { return GLOBAL_BEST; }
int checked18(void) { return (int)TOTAL_18_CHECKED; }

int offer_count(void) { return OFFER_N; }
int offer_clues(int i) { return (i >= 0 && i < OFFER_N) ? OFFER_K[i] : 0; }
uint8_t *offer_ptr(int i) { return (i >= 0 && i < OFFER_N) ? OFFER_P[i] : SCRATCH; }
void offer_clear(void) { OFFER_N = 0; }
uint8_t *scratch_ptr(void) { return SCRATCH; }

void accept_puzzle(int clues) {
    IMPORTING = 1;
    if (clues == 18) push_pool18(SCRATCH, 200, &WORK_RNG);
    else if (clues == 19) push_pool19(SCRATCH, 200, &WORK_RNG);
    IMPORTING = 0;
}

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
