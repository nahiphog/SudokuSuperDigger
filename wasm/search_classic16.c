// Continuous least-clue search for Classic 16x16 Sudoku (v2 Super Digger).
// 256 cells, values 1..16, 16-bit candidate masks.
// 100% freestanding WASM ABI compatible with wasm/search_classic16.c.
// Compile native CLI with: gcc -O3 -DNATIVE_CLI -pthread -o search_classic16_v2 search_classic16_v2.c

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

#ifdef __wasm__
__attribute__((import_module("env"), import_name("host_now_ms")))
double host_now_ms(void);
__attribute__((import_module("env"), import_name("host_should_stop")))
int host_should_stop(void);
__attribute__((import_module("env"), import_name("host_breakthrough")))
void host_breakthrough(int clues, int elapsed_ms);

__attribute__((export_name("memcpy")))
void *memcpy(void *dst, const void *src, unsigned long n) {
  u8 *d = (u8 *)dst;
  const u8 *s = (const u8 *)src;
  for (unsigned long i = 0; i < n; i++) d[i] = s[i];
  return dst;
}

__attribute__((export_name("memset")))
void *memset(void *dst, int c, unsigned long n) {
  u8 *d = (u8 *)dst;
  for (unsigned long i = 0; i < n; i++) d[i] = (u8)c;
  return dst;
}
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static double host_now_ms(void);
static int host_should_stop(void);
static void host_breakthrough(int clues, int elapsed_ms);
#endif

#define N 256
#define ALL 0xFFFFu
#define HOUSES 48
#define UA_CAP 2048
#define ELITE_CAP 24

// Exported / shared buffers (WASM ABI)
static u8 puzzle_out[N];
static u8 solution_out[N];
static u32 best_clues_value = 257;
static u8 seed_solution[N];
static u8 seed_puzzle[N];
static int seed_mode = 0;
static int seed_gens = 0;
static int seed_puzzle_done = 0;
static u8 seed_best[N];
static int seed_have_best = 0;

// Geometry
static u8 house_cell[HOUSES][16];
static u8 cell_houses[N][3];
static u8 peers[N][39];
static u8 peer_count[N];
static int geom_ready = 0;

// RNG & stop state
static u64 rng_state;
static u32 stop_cache;
static u32 stop_checks;
static double search_start_ms;

// UA cache (256-bit bitmasks, small UAs <= 32 cells)
typedef struct {
  u64 w[4];
  u16 size;
} Mask256;

static Mask256 ua_list[UA_CAP];
static u32 ua_count = 0;
static u32 ua_head = 0;
static u16 cell_ua_deg[N];

// 2-digit Kempe components for Royle swaps (size 4..10)
#define MAX_KEMPE 256
typedef struct {
  u8 cells[10];
  u8 len;
  u8 d1;
  u8 d2;
} KempeComp;
static KempeComp kempe_list[MAX_KEMPE];
static int kempe_count = 0;

// Elite pool
typedef struct {
  u8 sol[N];
  u8 puz[N];
  int clues;
} EliteEntry;
static EliteEntry elite_pool[ELITE_CAP];
static int elite_count = 0;

// Solver state
typedef struct {
  u16 cand[N];
  u8 val[N];
  u64 dirty;
  u16 solved;
} State;

static State f_stack[260];
static int f_nodes;
static int f_cap;
static int f_found;
static int f_stopped;
static int f_timeout;
static int f_use_lc;
static int f_use_ec;
static int f_rand_order;
static const u8 *f_known;
static u8 *f_alt;

// Diagnostics counters (used in CLI)
static u64 stat_solves = 0;
static u64 stat_nodes_total = 0;
static u64 stat_timeouts = 0;
static u64 stat_ua_blocks = 0;
static u64 stat_lns_tries = 0;
static u64 stat_lns_imp = 0;
static u64 stat_lns_side = 0;
static u64 stat_royle_imp = 0;
static u64 stat_grids = 0;

static inline u8 popcnt16(u16 x) { return (u8)__builtin_popcount((unsigned int)x); }
static inline u8 ctz16(u16 x) { return (u8)__builtin_ctz((unsigned int)x); }
static inline int ctz64(u64 x) { return __builtin_ctzll(x); }
static inline int popcnt64(u64 x) { return __builtin_popcountll(x); }

static inline u64 rng_next(void) {
  u64 z = (rng_state += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31);
}

static inline u32 rng_bounded(u32 n) { return n ? (u32)(rng_next() % n) : 0; }

static inline int should_stop(void) {
  if ((stop_checks++ & 255u) == 0) stop_cache = (u32)host_should_stop();
  return stop_cache != 0;
}

static void shuffle_u8(u8 *a, int n) {
  for (int i = n - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = a[i]; a[i] = a[j]; a[j] = t;
  }
}

static void add_peer(int a, int b) {
  if (a == b) return;
  for (int i = 0; i < peer_count[a]; i++) if (peers[a][i] == b) return;
  if (peer_count[a] < 39) peers[a][peer_count[a]++] = (u8)b;
}

static void init_geometry(void) {
  if (geom_ready) return;
  for (int i = 0; i < N; i++) peer_count[i] = 0;
  int h = 0;
  for (int r = 0; r < 16; r++) {
    for (int c = 0; c < 16; c++) {
      int cell = r * 16 + c;
      house_cell[h][c] = (u8)cell;
      cell_houses[cell][0] = (u8)h;
    }
    h++;
  }
  for (int c = 0; c < 16; c++) {
    for (int r = 0; r < 16; r++) {
      int cell = r * 16 + c;
      house_cell[h][r] = (u8)cell;
      cell_houses[cell][1] = (u8)h;
    }
    h++;
  }
  for (int br = 0; br < 4; br++) {
    for (int bc = 0; bc < 4; bc++) {
      int p = 0;
      for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
          int cell = (br * 4 + r) * 16 + bc * 4 + c;
          house_cell[h][p++] = (u8)cell;
          cell_houses[cell][2] = (u8)h;
        }
      }
      h++;
    }
  }
  for (int house = 0; house < HOUSES; house++) {
    for (int i = 0; i < 16; i++) {
      for (int j = 0; j < 16; j++) add_peer(house_cell[house][i], house_cell[house][j]);
    }
  }
  geom_ready = 1;
}

static int grid_ok(const u8 *grid) {
  for (int h = 0; h < HOUSES; h++) {
    u16 seen = 0;
    for (int k = 0; k < 16; k++) {
      u8 d = grid[house_cell[h][k]];
      if (d < 1 || d > 16) return 0;
      u16 bit = (u16)(1u << (d - 1));
      if (seen & bit) return 0;
      seen |= bit;
    }
  }
  return 1;
}

static int clue_total(const u8 *g) {
  int n = 0;
  for (int i = 0; i < N; i++) if (g[i]) n++;
  return n;
}

// ==================== FAST INCREMENTAL SOLVER (LC + EC-MRV) ====================
static inline int assign_cell(State *s, int cell, u8 d) {
  if (s->val[cell]) return s->val[cell] == d;
  u16 bit = (u16)(1u << (d - 1));
  if (!(s->cand[cell] & bit)) return 0;
  u8 q[256];
  int qh = 0, qt = 0;
  s->val[cell] = d;
  s->cand[cell] = bit;
  s->solved++;
  q[qt++] = (u8)cell;
  while (qh < qt) {
    int c = q[qh++];
    u16 cb = (u16)(1u << (s->val[c] - 1));
    s->dirty |= (1ULL << cell_houses[c][0]) | (1ULL << cell_houses[c][1]) | (1ULL << cell_houses[c][2]);
    const u8 *ps = peers[c];
    for (int i = 0; i < 39; i++) {
      int p = ps[i];
      u16 m = s->cand[p];
      if (m & cb) {
        m &= (u16)~cb;
        if (!m) return 0;
        s->cand[p] = m;
        s->dirty |= (1ULL << cell_houses[p][0]) | (1ULL << cell_houses[p][1]) | (1ULL << cell_houses[p][2]);
        if ((m & (m - 1)) == 0 && !s->val[p]) {
          s->val[p] = (u8)(ctz16(m) + 1);
          s->solved++;
          q[qt++] = (u8)p;
        }
      }
    }
  }
  return 1;
}

static int propagate_fast(State *s, int use_lc) {
  while (s->dirty) {
    u64 dmask = s->dirty;
    s->dirty = 0;
    while (dmask) {
      int h = ctz64(dmask);
      dmask &= dmask - 1;
      u16 once = 0, twice = 0, placed = 0;
      const u8 *hc = house_cell[h];
      for (int k = 0; k < 16; k++) {
        int c = hc[k];
        u16 m = s->cand[c];
        if (s->val[c]) placed |= m;
        else {
          twice |= (once & m);
          once |= m;
        }
      }
      if ((placed | once) != ALL) return 0;
      u16 singles = once & (u16)~twice & (u16)~placed;
      while (singles) {
        u16 bit = (u16)(singles & (u16)(-(int)singles));
        singles &= (u16)~bit;
        u8 dig = (u8)(ctz16(bit) + 1);
        for (int k = 0; k < 16; k++) {
          int c = hc[k];
          if (!s->val[c] && (s->cand[c] & bit)) {
            if (!assign_cell(s, c, dig)) return 0;
            break;
          }
        }
      }
    }
    if (!s->dirty && use_lc) {
      int elim = 0;
      // Pointing (box -> row/col)
      for (int b = 0; b < 16; b++) {
        int br = (b >> 2) * 4, bc = (b & 3) * 4;
        u16 rm[4] = {0,0,0,0}, cm[4] = {0,0,0,0}, pl = 0;
        for (int dr = 0; dr < 4; dr++) {
          for (int dc = 0; dc < 4; dc++) {
            int c = (br + dr) * 16 + (bc + dc);
            if (s->val[c]) pl |= s->cand[c];
            else { rm[dr] |= s->cand[c]; cm[dc] |= s->cand[c]; }
          }
        }
        u16 ro = 0, rt = 0, co = 0, ct = 0;
        for (int i = 0; i < 4; i++) {
          rt |= (ro & rm[i]); ro |= rm[i];
          ct |= (co & cm[i]); co |= cm[i];
        }
        u16 ru = ro & (u16)~rt & (u16)~pl;
        if (ru) {
          for (int dr = 0; dr < 4; dr++) {
            u16 bits = ru & rm[dr];
            if (!bits) continue;
            int row = br + dr;
            for (int col = 0; col < 16; col++) {
              if (col >= bc && col < bc + 4) continue;
              int cell = row * 16 + col;
              if (!s->val[cell] && (s->cand[cell] & bits)) {
                u16 nm = s->cand[cell] & (u16)~bits;
                if (!nm) return 0;
                s->cand[cell] = nm;
                s->dirty |= (1ULL << cell_houses[cell][0]) | (1ULL << cell_houses[cell][1]) | (1ULL << cell_houses[cell][2]);
                elim = 1;
                if ((nm & (nm - 1)) == 0) {
                  if (!assign_cell(s, cell, (u8)(ctz16(nm) + 1))) return 0;
                }
              }
            }
          }
        }
        u16 cu = co & (u16)~ct & (u16)~pl;
        if (cu) {
          for (int dc = 0; dc < 4; dc++) {
            u16 bits = cu & cm[dc];
            if (!bits) continue;
            int col = bc + dc;
            for (int row = 0; row < 16; row++) {
              if (row >= br && row < br + 4) continue;
              int cell = row * 16 + col;
              if (!s->val[cell] && (s->cand[cell] & bits)) {
                u16 nm = s->cand[cell] & (u16)~bits;
                if (!nm) return 0;
                s->cand[cell] = nm;
                s->dirty |= (1ULL << cell_houses[cell][0]) | (1ULL << cell_houses[cell][1]) | (1ULL << cell_houses[cell][2]);
                elim = 1;
                if ((nm & (nm - 1)) == 0) {
                  if (!assign_cell(s, cell, (u8)(ctz16(nm) + 1))) return 0;
                }
              }
            }
          }
        }
      }
      // Claiming (row/col -> box) at shallow/wide states where branching is expensive
      if (!elim && s->solved < 160) {
        for (int r = 0; r < 16; r++) {
          u16 sm[4] = {0,0,0,0}, pl = 0;
          for (int c = 0; c < 16; c++) {
            int cell = r * 16 + c;
            if (s->val[cell]) pl |= s->cand[cell];
            else sm[c >> 2] |= s->cand[cell];
          }
          u16 o = 0, tw = 0;
          for (int s4 = 0; s4 < 4; s4++) { tw |= (o & sm[s4]); o |= sm[s4]; }
          u16 uq = o & (u16)~tw & (u16)~pl;
          if (uq) {
            for (int s4 = 0; s4 < 4; s4++) {
              u16 bits = uq & sm[s4];
              if (!bits) continue;
              int br = (r >> 2) * 4, bc = s4 * 4;
              for (int dr = 0; dr < 4; dr++) {
                if (br + dr == r) continue;
                for (int dc = 0; dc < 4; dc++) {
                  int cell = (br + dr) * 16 + (bc + dc);
                  if (!s->val[cell] && (s->cand[cell] & bits)) {
                    u16 nm = s->cand[cell] & (u16)~bits;
                    if (!nm) return 0;
                    s->cand[cell] = nm;
                    s->dirty |= (1ULL << cell_houses[cell][0]) | (1ULL << cell_houses[cell][1]) | (1ULL << cell_houses[cell][2]);
                    if ((nm & (nm - 1)) == 0) {
                      if (!assign_cell(s, cell, (u8)(ctz16(nm) + 1))) return 0;
                    }
                  }
                }
              }
            }
          }
        }
        for (int c = 0; c < 16; c++) {
          u16 sm[4] = {0,0,0,0}, pl = 0;
          for (int r = 0; r < 16; r++) {
            int cell = r * 16 + c;
            if (s->val[cell]) pl |= s->cand[cell];
            else sm[r >> 2] |= s->cand[cell];
          }
          u16 o = 0, tw = 0;
          for (int s4 = 0; s4 < 4; s4++) { tw |= (o & sm[s4]); o |= sm[s4]; }
          u16 uq = o & (u16)~tw & (u16)~pl;
          if (uq) {
            for (int s4 = 0; s4 < 4; s4++) {
              u16 bits = uq & sm[s4];
              if (!bits) continue;
              int br = s4 * 4, bc = (c >> 2) * 4;
              for (int dc = 0; dc < 4; dc++) {
                if (bc + dc == c) continue;
                for (int dr = 0; dr < 4; dr++) {
                  int cell = (br + dr) * 16 + (bc + dc);
                  if (!s->val[cell] && (s->cand[cell] & bits)) {
                    u16 nm = s->cand[cell] & (u16)~bits;
                    if (!nm) return 0;
                    s->cand[cell] = nm;
                    s->dirty |= (1ULL << cell_houses[cell][0]) | (1ULL << cell_houses[cell][1]) | (1ULL << cell_houses[cell][2]);
                    if ((nm & (nm - 1)) == 0) {
                      if (!assign_cell(s, cell, (u8)(ctz16(nm) + 1))) return 0;
                    }
                  }
                }
              }
            }
          }
        }
      }
    }
  }
  return 1;
}

static void dfs_fast(int depth) {
  if (f_found >= 2 || f_timeout || f_stopped) return;
  if (should_stop()) { f_stopped = 1; return; }
  if (f_cap > 0 && f_nodes >= f_cap) { f_timeout = 1; return; }
  State *s = &f_stack[depth];
  if (!propagate_fast(s, f_use_lc)) return;
  if (s->solved == N) {
    f_found++;
    if (f_alt) {
      int diff = (f_known == 0);
      if (f_known) {
        for (int i = 0; i < N; i++) if (s->val[i] != f_known[i]) { diff = 1; break; }
      }
      if (diff || f_found == 1) {
        for (int i = 0; i < N; i++) f_alt[i] = s->val[i];
      }
    }
    return;
  }

  int best_type = 0, best_n = 17, best_cell = -1, best_h = -1, best_d = -1;
  int start = f_rand_order ? (int)rng_bounded(N) : 0;
  for (int t = 0; t < N; t++) {
    int i = (start + t) & 255;
    if (s->val[i]) continue;
    int n = popcnt16(s->cand[i]);
    if (n < best_n) {
      best_n = n; best_cell = i;
      if (n == 2) break;
    }
  }

  if (f_use_ec && best_n > 2) {
    int hstart = f_rand_order ? (int)rng_bounded(HOUSES) : 0;
    for (int ht = 0; ht < HOUSES; ht++) {
      int h = (hstart + ht) % HOUSES;
      const u8 *hc = house_cell[h];
      u8 cnt[16];
      for (int d = 0; d < 16; d++) cnt[d] = 0;
      u16 placed = 0;
      for (int k = 0; k < 16; k++) {
        int c = hc[k];
        if (s->val[c]) placed |= s->cand[c];
        else {
          u16 m = s->cand[c];
          while (m) {
            u16 b = (u16)(m & (u16)(-(int)m));
            m &= (u16)~b;
            cnt[ctz16(b)]++;
          }
        }
      }
      for (int d = 0; d < 16; d++) {
        if (placed & (1u << d)) continue;
        if (cnt[d] < best_n) {
          best_n = cnt[d]; best_type = 1; best_h = h; best_d = d + 1;
          if (best_n == 2) goto chosen;
        }
      }
    }
  }
chosen:
  if (depth + 1 >= 260) { f_timeout = 1; return; }
  if (best_type == 0) {
    u16 mask = s->cand[best_cell];
    u8 digs[16];
    int dn = 0;
    if (f_known) {
      u16 w = (u16)(mask & (u16)~(1u << (f_known[best_cell] - 1)));
      while (w) {
        u16 b = (u16)(w & (u16)(-(int)w));
        w &= (u16)~b;
        digs[dn++] = (u8)(ctz16(b) + 1);
      }
      if (f_rand_order && dn > 1) shuffle_u8(digs, dn);
      if (mask & (u16)(1u << (f_known[best_cell] - 1))) digs[dn++] = f_known[best_cell];
    } else {
      while (mask) {
        u16 b = (u16)(mask & (u16)(-(int)mask));
        mask &= (u16)~b;
        digs[dn++] = (u8)(ctz16(b) + 1);
      }
      if (f_rand_order && dn > 1) shuffle_u8(digs, dn);
    }
    for (int i = 0; i < dn; i++) {
      f_nodes++;
      f_stack[depth + 1] = *s;
      if (assign_cell(&f_stack[depth + 1], best_cell, digs[i])) dfs_fast(depth + 1);
      if (f_found >= 2 || f_timeout || f_stopped) return;
    }
  } else {
    const u8 *hc = house_cell[best_h];
    u16 bit = (u16)(1u << (best_d - 1));
    u8 cells[16];
    int cn = 0, known_c = -1;
    for (int k = 0; k < 16; k++) {
      int c = hc[k];
      if (!s->val[c] && (s->cand[c] & bit)) {
        if (f_known && f_known[c] == best_d) known_c = c;
        else cells[cn++] = (u8)c;
      }
    }
    if (f_rand_order && cn > 1) shuffle_u8(cells, cn);
    if (known_c >= 0) cells[cn++] = (u8)known_c;
    for (int i = 0; i < cn; i++) {
      f_nodes++;
      f_stack[depth + 1] = *s;
      if (assign_cell(&f_stack[depth + 1], cells[i], (u8)best_d)) dfs_fast(depth + 1);
      if (f_found >= 2 || f_timeout || f_stopped) return;
    }
  }
}

// Returns: 0 (unsat), 1 (unique), 2 (non-unique, alt filled), -1 (stopped), -2 (node cap timeout)
static int solve_fast(const u8 *givens, const u8 *known, u8 *alt, int cap, int rand_order) {
  State *s = &f_stack[0];
  for (int i = 0; i < N; i++) { s->cand[i] = ALL; s->val[i] = 0; }
  s->dirty = (1ULL << HOUSES) - 1;
  s->solved = 0;
  for (int i = 0; i < N; i++) {
    if (givens[i]) {
      if (givens[i] > 16 || !assign_cell(s, i, givens[i])) return 0;
    }
  }
  f_nodes = 0; f_cap = cap; f_found = 0; f_stopped = 0; f_timeout = 0;
  f_use_lc = 1; f_use_ec = 1; f_rand_order = rand_order;
  f_known = known; f_alt = alt;
  dfs_fast(0);
  stat_solves++;
  stat_nodes_total += (u64)f_nodes;
  if (f_stopped) return -1;
  if (f_timeout) { stat_timeouts++; return -2; }
  return f_found;
}

// ==================== RANDOM 16x16 GRID GENERATOR (LOW-UA4 SCREENED) ====================
static int fill_random_one(u8 *grid) {
  for (int attempt = 0; attempt < 64; attempt++) {
    if (should_stop()) return 0;
    State *s = &f_stack[0];
    for (int i = 0; i < N; i++) { s->cand[i] = ALL; s->val[i] = 0; }
    s->dirty = (1ULL << HOUSES) - 1;
    s->solved = 0;
    int ok = 1;
    while (s->solved < N) {
      if (!propagate_fast(s, 0)) { ok = 0; break; }
      if (s->solved == N) break;
      int best = -1, bn = 17;
      int start = (int)rng_bounded(N);
      for (int t = 0; t < N; t++) {
        int i = (start + t) & 255;
        if (!s->val[i]) {
          int n = popcnt16(s->cand[i]);
          if (n < bn) { bn = n; best = i; if (n == 2) break; }
        }
      }
      u8 digs[16]; int dn = 0; u16 m = s->cand[best]; if (!m) { ok = 0; break; }
      while (m) { u16 b = (u16)(m & (u16)(-(int)m)); m &= (u16)~b; digs[dn++] = (u8)(ctz16(b) + 1); }
      u8 d = digs[rng_bounded((u32)dn)];
      if (!assign_cell(s, best, d)) { ok = 0; break; }
    }
    if (ok && grid_ok(s->val)) {
      for (int i = 0; i < N; i++) grid[i] = s->val[i];
      return 1;
    }
  }
  return 0;
}

static int count_ua4(const u8 *g) {
  int cnt = 0;
  for (int r1 = 0; r1 < 16; r1++) {
    for (int r2 = r1 + 1; r2 < 16; r2++) {
      for (int c1 = 0; c1 < 16; c1++) {
        u8 a = g[r1 * 16 + c1];
        u8 c = g[r2 * 16 + c1];
        for (int c2 = c1 + 1; c2 < 16; c2++) {
          if (g[r1 * 16 + c2] == c && g[r2 * 16 + c2] == a) cnt++;
        }
      }
    }
  }
  return cnt;
}

static int fill_random_screened(u8 *grid, int candidates) {
  u8 best_g[N], tmp[N];
  int best_ua4 = 100000;
  int got = 0;
  for (int t = 0; t < candidates; t++) {
    if (!fill_random_one(tmp)) continue;
    int u4 = count_ua4(tmp);
    if (!got || u4 < best_ua4) {
      best_ua4 = u4;
      for (int i = 0; i < N; i++) best_g[i] = tmp[i];
      got = 1;
    }
  }
  if (!got) return 0;
  for (int i = 0; i < N; i++) grid[i] = best_g[i];
  stat_grids++;
  return 1;
}

// ==================== CLEAN UA CACHE & 2-DIGIT KEMPE MINING ====================
static void ua_clear(void) {
  ua_count = 0;
  ua_head = 0;
  for (int i = 0; i < N; i++) cell_ua_deg[i] = 0;
}

static void ua_add(Mask256 m) {
  if (m.size == 0 || m.size > 32) return; // keep UA cache focused on small, high-leverage UAs!
  for (u32 i = 0; i < ua_count; i++) {
    if (ua_list[i].w[0] == m.w[0] && ua_list[i].w[1] == m.w[1] &&
        ua_list[i].w[2] == m.w[2] && ua_list[i].w[3] == m.w[3]) return;
  }
  ua_list[ua_head] = m;
  ua_head = (ua_head + 1) % UA_CAP;
  if (ua_count < UA_CAP) ua_count++;
}

static void ua_add_diff(const u8 *a, const u8 *b) {
  Mask256 m = {{0, 0, 0, 0}, 0};
  int sz = 0;
  for (int i = 0; i < N; i++) {
    if (a[i] != b[i]) { m.w[i >> 6] |= 1ULL << (i & 63); sz++; }
  }
  m.size = (u16)sz;
  ua_add(m);
}

static void mine_2digit_kempe(const u8 *g) {
  ua_clear();
  kempe_count = 0;
  for (int d1 = 1; d1 <= 16; d1++) {
    for (int d2 = d1 + 1; d2 <= 16; d2++) {
      u8 cells[32]; int cn = 0;
      for (int i = 0; i < N; i++) if (g[i] == d1 || g[i] == d2) cells[cn++] = (u8)i;
      u8 vis[32];
      for (int i = 0; i < cn; i++) vis[i] = 0;
      for (int s = 0; s < cn; s++) {
        if (vis[s]) continue;
        u8 q[32]; int qh = 0, qt = 0;
        q[qt++] = (u8)s; vis[s] = 1;
        while (qh < qt) {
          int cu = cells[q[qh++]];
          int ru = cu >> 4, colu = cu & 15, bu = (ru >> 2) * 4 + (colu >> 2);
          for (int v = 0; v < cn; v++) {
            if (vis[v]) continue;
            int cv = cells[v];
            int rv = cv >> 4, colv = cv & 15, bv = (rv >> 2) * 4 + (colv >> 2);
            if (ru == rv || colu == colv || bu == bv) { vis[v] = 1; q[qt++] = (u8)v; }
          }
        }
        if (qt <= 16) {
          Mask256 m = {{0, 0, 0, 0}, (u16)qt};
          for (int k = 0; k < qt; k++) {
            int c = cells[q[k]];
            m.w[c >> 6] |= 1ULL << (c & 63);
            if (qt <= 10) cell_ua_deg[c]++;
          }
          ua_add(m);
        }
        if (qt >= 4 && qt <= 10 && kempe_count < MAX_KEMPE) {
          KempeComp *kc = &kempe_list[kempe_count++];
          kc->len = (u8)qt; kc->d1 = (u8)d1; kc->d2 = (u8)d2;
          for (int k = 0; k < qt; k++) kc->cells[k] = cells[q[k]];
        }
      }
    }
  }
}

static inline Mask256 make_mask(const u8 *p) {
  Mask256 m = {{0, 0, 0, 0}, 0};
  int c = 0;
  for (int i = 0; i < N; i++) if (p[i]) { m.w[i >> 6] |= 1ULL << (i & 63); c++; }
  m.size = (u16)c;
  return m;
}

static inline int ua_blocks(const Mask256 *pm) {
  for (u32 i = 0; i < ua_count; i++) {
    if (((ua_list[i].w[0] & pm->w[0]) | (ua_list[i].w[1] & pm->w[1]) |
         (ua_list[i].w[2] & pm->w[2]) | (ua_list[i].w[3] & pm->w[3])) == 0) {
      stat_ua_blocks++;
      return 1;
    }
  }
  return 0;
}

// ==================== PUBLISHING & ELITE POOL ====================
static void publish(const u8 *givens, const u8 *solution, int clues) {
  if (clues >= (int)best_clues_value) return;
  // Always do an independent high-cap uniqueness confirmation before publishing!
  int check = solve_fast(givens, solution, 0, 2000000, 0);
  if (check != 1) return;
  for (int i = 0; i < N; i++) {
    puzzle_out[i] = givens[i];
    solution_out[i] = solution[i];
    seed_best[i] = solution[i];
  }
  seed_have_best = 1;
  best_clues_value = (u32)clues;
  int elapsed = (int)(host_now_ms() - search_start_ms);
  if (elapsed < 0) elapsed = 0;
  host_breakthrough(clues, elapsed);
}

static void elite_add(const u8 *sol, const u8 *puz, int clues) {
  // Check duplicate puzzle
  for (int i = 0; i < elite_count; i++) {
    if (elite_pool[i].clues == clues) {
      int same = 1;
      for (int k = 0; k < N; k++) if (elite_pool[i].puz[k] != puz[k]) { same = 0; break; }
      if (same) return;
    }
  }
  if (elite_count < ELITE_CAP) {
    EliteEntry *e = &elite_pool[elite_count++];
    for (int k = 0; k < N; k++) { e->sol[k] = sol[k]; e->puz[k] = puz[k]; }
    e->clues = clues;
    return;
  }
  int worst = 0;
  for (int i = 1; i < elite_count; i++) if (elite_pool[i].clues > elite_pool[worst].clues) worst = i;
  if (clues <= elite_pool[worst].clues) {
    EliteEntry *e = &elite_pool[worst];
    for (int k = 0; k < N; k++) { e->sol[k] = sol[k]; e->puz[k] = puz[k]; }
    e->clues = clues;
  }
}

// Adaptive node cap: fast at high clues, generous at low clues!
static inline int node_cap_for(int clues) {
  if (clues >= 90) return 1000;
  if (clues >= 82) return 2000;
  if (clues >= 76) return 4500;
  if (clues >= 71) return 12000;
  if (clues >= 66) return 35000;
  return 100000;
}

// ==================== PRUNING & BIASED INITIAL DIG ====================
// If old_mask != NULL, test cells IN old_mask FIRST (forces basin escape after LNS repair!).
static int minimize_puzzle_biased(u8 *puz, const u8 *sol, int cur_clues, const u8 *old_puz) {
  Mask256 pm = make_mask(puz);
  u8 order[N];
  int cn = 0;
  if (old_puz) {
    u8 old_c[N], new_c[N];
    int on = 0, nn = 0;
    for (int i = 0; i < N; i++) {
      if (!puz[i]) continue;
      if (old_puz[i]) old_c[on++] = (u8)i;
      else new_c[nn++] = (u8)i;
    }
    shuffle_u8(old_c, on);
    shuffle_u8(new_c, nn);
    for (int i = 0; i < on; i++) order[cn++] = old_c[i];
    for (int i = 0; i < nn; i++) order[cn++] = new_c[i];
  } else {
    for (int i = 0; i < N; i++) if (puz[i]) order[cn++] = (u8)i;
    shuffle_u8(order, cn);
  }
  u8 alt[N];
  for (int k = 0; k < cn; k++) {
    if (should_stop()) return cur_clues;
    int c = order[k];
    if (!puz[c]) continue;
    u8 saved = puz[c];
    puz[c] = 0;
    pm.w[c >> 6] &= ~(1ULL << (c & 63));
    if (ua_blocks(&pm)) {
      puz[c] = saved;
      pm.w[c >> 6] |= 1ULL << (c & 63);
      continue;
    }
    int r = solve_fast(puz, sol, alt, node_cap_for(cur_clues - 1), 0);
    if (r == 1) {
      cur_clues--;
      if (cur_clues < (int)best_clues_value) publish(puz, sol, cur_clues);
    } else {
      if (r == 2) ua_add_diff(sol, alt);
      puz[c] = saved;
      pm.w[c >> 6] |= 1ULL << (c & 63);
    }
  }
  return cur_clues;
}

static int minimize_puzzle(u8 *puz, const u8 *sol, int cur_clues) {
  return minimize_puzzle_biased(puz, sol, cur_clues, 0);
}

static int dig_initial(u8 *puz, const u8 *sol, int drop_digit) {
  for (int i = 0; i < N; i++) puz[i] = sol[i];
  int clues = N;
  if (drop_digit >= 1 && drop_digit <= 16) {
    for (int i = 0; i < N; i++) {
      if (puz[i] == (u8)drop_digit) { puz[i] = 0; clues--; }
    }
  }
  u8 order[N]; int cn = 0;
  for (int i = 0; i < N; i++) if (puz[i]) order[cn++] = (u8)i;
  shuffle_u8(order, cn);
  u8 ordered[N]; int on = 0;
  for (int i = 0; i < cn; i++) if (cell_ua_deg[order[i]] == 0) ordered[on++] = order[i];
  for (int i = 0; i < cn; i++) if (cell_ua_deg[order[i]] == 1) ordered[on++] = order[i];
  for (int i = 0; i < cn; i++) if (cell_ua_deg[order[i]] >= 2) ordered[on++] = order[i];

  Mask256 pm = make_mask(puz);
  u8 alt[N];
  int k = 0;
  // Fast batch-remove 6 cells at a time while clues > 125
  while (k + 6 <= on && clues > 125) {
    if (should_stop()) return clues;
    u8 sv[6];
    for (int j = 0; j < 6; j++) { int c = ordered[k + j]; sv[j] = puz[c]; puz[c] = 0; pm.w[c >> 6] &= ~(1ULL << (c & 63)); }
    if (!ua_blocks(&pm) && solve_fast(puz, sol, 0, 500, 0) == 1) {
      clues -= 6;
      k += 6;
    } else {
      for (int j = 0; j < 6; j++) { int c = ordered[k + j]; puz[c] = sv[j]; pm.w[c >> 6] |= 1ULL << (c & 63); }
      break;
    }
  }
  for (; k < on; k++) {
    if (should_stop()) return clues;
    int c = ordered[k];
    u8 saved = puz[c];
    puz[c] = 0;
    pm.w[c >> 6] &= ~(1ULL << (c & 63));
    if (ua_blocks(&pm)) {
      puz[c] = saved;
      pm.w[c >> 6] |= 1ULL << (c & 63);
      continue;
    }
    int r = solve_fast(puz, sol, alt, node_cap_for(clues - 1), 0);
    if (r == 1) {
      clues--;
    } else {
      if (r == 2) ua_add_diff(sol, alt);
      puz[c] = saved;
      pm.w[c >> 6] |= 1ULL << (c & 63);
    }
  }
  clues = minimize_puzzle(puz, sol, clues);
  if (clues < (int)best_clues_value) publish(puz, sol, clues);
  return clues;
}

// ==================== LARGE-NEIGHBORHOOD DESTROY & OVER-REPAIR + OLD-FIRST PRUNE ====================
static int lns_step(u8 *cur, const u8 *sol, int cur_clues, int k_destroy, int allow_sideways, int allow_up) {
  stat_lns_tries++;
  u8 work[N];
  for (int i = 0; i < N; i++) work[i] = cur[i];

  int mode = (int)rng_bounded(4);
  u8 cidx[N]; int cn = 0;
  for (int i = 0; i < N; i++) if (work[i]) cidx[cn++] = (u8)i;
  if (k_destroy >= cn - 20) k_destroy = cn / 3;
  if (k_destroy < 3) k_destroy = 3;
  int removed = 0;

  if (mode <= 1) {
    shuffle_u8(cidx, cn);
    for (int i = 0; i < k_destroy; i++) { work[cidx[i]] = 0; removed++; }
  } else if (mode == 2) {
    int kind = (int)rng_bounded(3);
    u8 region[N]; int rn = 0;
    if (kind == 0) {
      int band = (int)rng_bounded(4);
      for (int i = 0; i < cn; i++) if ((cidx[i] >> 6) == band) region[rn++] = cidx[i];
    } else if (kind == 1) {
      int stack = (int)rng_bounded(4);
      for (int i = 0; i < cn; i++) if (((cidx[i] & 15) >> 2) == stack) region[rn++] = cidx[i];
    } else {
      int b1 = (int)rng_bounded(16), b2 = (int)rng_bounded(16);
      for (int i = 0; i < cn; i++) {
        int b = ((cidx[i] >> 6) * 4) + ((cidx[i] & 15) >> 2);
        if (b == b1 || b == b2) region[rn++] = cidx[i];
      }
    }
    shuffle_u8(region, rn);
    for (int i = 0; i < rn && removed < k_destroy; i++) { work[region[i]] = 0; removed++; }
    shuffle_u8(cidx, cn);
    for (int i = 0; i < cn && removed < k_destroy; i++) {
      if (work[cidx[i]]) { work[cidx[i]] = 0; removed++; }
    }
  } else {
    int dcnt[17];
    for (int d = 0; d <= 16; d++) dcnt[d] = 0;
    for (int i = 0; i < cn; i++) dcnt[work[cidx[i]]]++;
    int target_d = 1 + (int)rng_bounded(16);
    for (int t = 0; t < 4; t++) {
      int cand_d = 1 + (int)rng_bounded(16);
      if (dcnt[cand_d] > 0 && (dcnt[target_d] == 0 || dcnt[cand_d] < dcnt[target_d])) target_d = cand_d;
    }
    for (int i = 0; i < cn && removed < k_destroy; i++) {
      if (work[cidx[i]] == (u8)target_d) { work[cidx[i]] = 0; removed++; }
    }
    shuffle_u8(cidx, cn);
    for (int i = 0; i < cn && removed < k_destroy; i++) {
      if (work[cidx[i]]) { work[cidx[i]] = 0; removed++; }
    }
  }

  int w_clues = cur_clues - removed;
  // CRITICAL: Allow over-repairing up to cur_clues + 18, THEN prune OLD clues first!
  int repair_limit = cur_clues + 12;
  if (repair_limit > 140) repair_limit = 140;
  Mask256 wm = make_mask(work);

  // Phase 1: Greedily hit all uncovered small UAs (preferring NEW cells not in cur!)
  while (w_clues < repair_limit) {
    u16 score[N];
    int uncov = 0;
    for (int i = 0; i < N; i++) score[i] = 0;
    for (u32 u = 0; u < ua_count; u++) {
      if (((ua_list[u].w[0] & wm.w[0]) | (ua_list[u].w[1] & wm.w[1]) |
           (ua_list[u].w[2] & wm.w[2]) | (ua_list[u].w[3] & wm.w[3])) == 0) {
        uncov++;
        for (int w = 0; w < 4; w++) {
          u64 bits = ua_list[u].w[w] & ~wm.w[w];
          while (bits) {
            int b = ctz64(bits); bits &= bits - 1;
            score[w * 64 + b]++;
          }
        }
      }
    }
    if (uncov == 0) break;
    int best_c = -1, best_sc = 0, ties = 0;
    for (int i = 0; i < N; i++) {
      if (!score[i]) continue;
      int sc = (int)score[i] * 4 + (cur[i] ? 0 : 2);
      if (sc > best_sc) { best_sc = sc; best_c = i; ties = 1; }
      else if (sc == best_sc) { ties++; if (rng_bounded((u32)ties) == 0) best_c = i; }
    }
    if (best_c < 0) return cur_clues;
    work[best_c] = sol[best_c];
    wm.w[best_c >> 6] |= 1ULL << (best_c & 63);
    w_clues++;
  }

  // Phase 2: Fast solver-guided repair until unique (small 4000-node cap during repair!)
  u8 alt[N];
  int made_unique = 0;
  while (w_clues <= repair_limit) {
    if (should_stop()) return cur_clues;
    int rcap = (w_clues >= cur_clues - 1) ? node_cap_for(w_clues) : 1500;
    int r = solve_fast(work, sol, alt, rcap, 1);
    if (r == 1) { made_unique = 1; break; }
    if (r == -1) return cur_clues;
    if (r == 0) return cur_clues;

    int best_c = -1;
    if (r == 2) {
      ua_add_diff(sol, alt);
      u8 alt2[N];
      u64 d1[4] = {0,0,0,0}, d2[4] = {0,0,0,0};
      for (int i = 0; i < N; i++) if (!work[i] && sol[i] != alt[i]) d1[i >> 6] |= 1ULL << (i & 63);
      int r2 = solve_fast(work, sol, alt2, rcap, 1);
      if (r2 == 2) {
        ua_add_diff(sol, alt2);
        for (int i = 0; i < N; i++) if (!work[i] && sol[i] != alt2[i]) d2[i >> 6] |= 1ULL << (i & 63);
        u64 both[4] = { d1[0]&d2[0], d1[1]&d2[1], d1[2]&d2[2], d1[3]&d2[3] };
        if (both[0]|both[1]|both[2]|both[3]) { for (int w=0;w<4;w++) d1[w] = both[w]; }
      }
      int best_sc = -999999, ties = 0;
      for (int w = 0; w < 4; w++) {
        u64 bits = d1[w];
        while (bits) {
          int b = ctz64(bits); bits &= bits - 1;
          int i = w * 64 + b;
          int sc = (cur[i] ? 0 : 8) + (int)cell_ua_deg[i] * 2;
          if (sc > best_sc) { best_sc = sc; best_c = i; ties = 1; }
          else if (sc == best_sc) { ties++; if (rng_bounded((u32)ties) == 0) best_c = i; }
        }
      }
    } else {
      // Timeout (-2): add a random NEW empty cell with highest cell_ua_deg to break search hardness fast
      int best_sc = -1, ties = 0;
      for (int i = 0; i < N; i++) {
        if (work[i]) continue;
        int sc = (cur[i] ? 0 : 4) + (int)cell_ua_deg[i];
        if (sc > best_sc) { best_sc = sc; best_c = i; ties = 1; }
        else if (sc == best_sc) { ties++; if (rng_bounded((u32)ties) == 0) best_c = i; }
      }
    }
    if (best_c < 0) return cur_clues;
    work[best_c] = sol[best_c];
    wm.w[best_c >> 6] |= 1ULL << (best_c & 63);
    w_clues++;
  }
  if (!made_unique) return cur_clues;

  // Phase 3: Prune OLD clues FIRST so new repair clues anchor a brand-new basin!
  int pruned = minimize_puzzle_biased(work, sol, w_clues, cur);
  if (pruned < cur_clues) {
    for (int i = 0; i < N; i++) cur[i] = work[i];
    stat_lns_imp++;
    if (pruned < (int)best_clues_value) publish(cur, sol, pruned);
    return pruned;
  }
  if (pruned == cur_clues && allow_sideways) {
    int diff = 0;
    for (int i = 0; i < N; i++) if ((cur[i] != 0) != (work[i] != 0)) diff++;
    if (diff >= 4) {
      for (int i = 0; i < N; i++) cur[i] = work[i];
      stat_lns_side++;
      return pruned;
    }
  }
  if (pruned <= cur_clues + allow_up && allow_up > 0) {
    for (int i = 0; i < N; i++) cur[i] = work[i];
    return pruned;
  }
  return cur_clues;
}

// ==================== CORRELATED {-2, +1} WITH MULTI-SAMPLE ALT INTERSECTION ====================
// Pick 2 clues that share a row, col, box, or digit (so their constraint footprints overlap!),
// sample up to 4 randomized alt solutions to intersect diff(sol, alt_i), and test the intersection!
static int surgical_2out1in(u8 *cur, const u8 *sol, int cur_clues, int trials) {
  u8 cidx[N]; int cn = 0;
  for (int i = 0; i < N; i++) if (cur[i]) cidx[cn++] = (u8)i;
  if (cn < 10) return cur_clues;
  u8 alt[N];
  int cap = node_cap_for(cur_clues - 1);
  int scap = cap / 5;
  if (scap < 500) scap = 500;
  if (scap > 1200) scap = 1200;

  for (int t = 0; t < trials && !should_stop(); t++) {
    int i1 = cidx[rng_bounded((u32)cn)];
    // Find a correlated 2nd clue (same row, col, box, or same digit) 80% of the time!
    int i2 = -1;
    if ((t & 3) != 0) {
      u8 corr[N]; int crn = 0;
      int r1 = i1 >> 4, c1 = i1 & 15, b1 = ((i1 >> 6) * 4) + (c1 >> 2);
      u8 d1 = cur[i1];
      for (int k = 0; k < cn; k++) {
        int j = cidx[k];
        if (j == i1) continue;
        int r2 = j >> 4, c2 = j & 15, b2 = ((j >> 6) * 4) + (c2 >> 2);
        if (r1 == r2 || c1 == c2 || b1 == b2 || cur[j] == d1) corr[crn++] = (u8)j;
      }
      if (crn > 0) i2 = corr[rng_bounded((u32)crn)];
    }
    if (i2 < 0) {
      i2 = cidx[rng_bounded((u32)cn)];
      if (i2 == i1) continue;
    }

    u8 s1 = cur[i1], s2 = cur[i2];
    cur[i1] = 0; cur[i2] = 0;
    Mask256 pm = make_mask(cur);

    // Filter via small-UA intersection first
    u64 inter[4] = { ~pm.w[0], ~pm.w[1], ~pm.w[2], ~pm.w[3] };
    inter[i1 >> 6] &= ~(1ULL << (i1 & 63));
    inter[i2 >> 6] &= ~(1ULL << (i2 & 63));
    for (u32 u = 0; u < ua_count; u++) {
      if (((ua_list[u].w[0] & pm.w[0]) | (ua_list[u].w[1] & pm.w[1]) |
           (ua_list[u].w[2] & pm.w[2]) | (ua_list[u].w[3] & pm.w[3])) == 0) {
        for (int w = 0; w < 4; w++) inter[w] &= ua_list[u].w[w];
        if ((inter[0] | inter[1] | inter[2] | inter[3]) == 0) break;
      }
    }
    if ((inter[0] | inter[1] | inter[2] | inter[3]) == 0) {
      cur[i1] = s1; cur[i2] = s2;
      continue;
    }

    // Sample up to 4 randomized alt solutions to shrink inter!
    int aborted = 0;
    for (int s = 0; s < 4; s++) {
      int r = solve_fast(cur, sol, alt, scap, 1);
      if (r == 1) {
        // Removing BOTH i1 and i2 is ALREADY unique! (-2 clues!)
        int nc = minimize_puzzle(cur, sol, cur_clues - 2);
        stat_lns_imp++;
        if (nc < (int)best_clues_value) publish(cur, sol, nc);
        return nc;
      }
      if (r != 2) { aborted = 1; break; }
      ua_add_diff(sol, alt);
      u64 dmask[4] = {0, 0, 0, 0};
      for (int i = 0; i < N; i++) if (sol[i] != alt[i]) dmask[i >> 6] |= 1ULL << (i & 63);
      for (int w = 0; w < 4; w++) inter[w] &= dmask[w];
      int cnt = popcnt64(inter[0]) + popcnt64(inter[1]) + popcnt64(inter[2]) + popcnt64(inter[3]);
      if (cnt == 0) { aborted = 1; break; }
      if (cnt <= 4) break;
    }
    if (aborted) {
      cur[i1] = s1; cur[i2] = s2;
      continue;
    }

    // Test up to 5 candidate +1 cells in inter!
    u8 cands[256]; int ncand = 0;
    for (int w = 0; w < 4; w++) {
      u64 bits = inter[w];
      while (bits) { int b = ctz64(bits); bits &= bits - 1; cands[ncand++] = (u8)(w * 64 + b); }
    }
    shuffle_u8(cands, ncand);
    int limit = ncand < 5 ? ncand : 5;
    for (int ci = 0; ci < limit; ci++) {
      int add = cands[ci];
      cur[add] = sol[add];
      int r = solve_fast(cur, sol, alt, cap, 0);
      if (r == 1) {
        int nc = minimize_puzzle(cur, sol, cur_clues - 1);
        stat_lns_imp++;
        if (nc < (int)best_clues_value) publish(cur, sol, nc);
        return nc;
      }
      if (r == 2) ua_add_diff(sol, alt);
      cur[add] = 0;
    }
    cur[i1] = s1; cur[i2] = s2;
  }
  return cur_clues;
}

// ==================== SURGICAL {-1, +1} PLATEAU WALK ====================
// Remove 1 clue, intersect up to 3 randomized alt solutions to find a DIFFERENT cell
// that restores uniqueness. Moves effortlessly across the plateau at 70-85 clues!
static int surgical_1out1in(u8 *cur, const u8 *sol, int cur_clues, int max_tries) {
  u8 cidx[N]; int cn = 0;
  for (int i = 0; i < N; i++) if (cur[i]) cidx[cn++] = (u8)i;
  if (cn < 10) return cur_clues;
  shuffle_u8(cidx, cn);
  u8 alt[N];
  int cap = node_cap_for(cur_clues);
  int scap = cap / 5;
  if (scap < 500) scap = 500;
  if (scap > 1200) scap = 1200;

  for (int t = 0; t < max_tries && t < cn && !should_stop(); t++) {
    int i1 = cidx[t];
    u8 s1 = cur[i1];
    cur[i1] = 0;
    Mask256 pm = make_mask(cur);

    u64 inter[4] = { ~pm.w[0], ~pm.w[1], ~pm.w[2], ~pm.w[3] };
    inter[i1 >> 6] &= ~(1ULL << (i1 & 63)); // must pick a DIFFERENT cell!
    for (u32 u = 0; u < ua_count; u++) {
      if (((ua_list[u].w[0] & pm.w[0]) | (ua_list[u].w[1] & pm.w[1]) |
           (ua_list[u].w[2] & pm.w[2]) | (ua_list[u].w[3] & pm.w[3])) == 0) {
        for (int w = 0; w < 4; w++) inter[w] &= ua_list[u].w[w];
        if ((inter[0] | inter[1] | inter[2] | inter[3]) == 0) break;
      }
    }
    if ((inter[0] | inter[1] | inter[2] | inter[3]) == 0) { cur[i1] = s1; continue; }

    int aborted = 0;
    for (int s = 0; s < 3; s++) {
      int r = solve_fast(cur, sol, alt, scap, 1);
      if (r == 1) {
        // Removing i1 alone was unique! (-1 clue!)
        int nc = minimize_puzzle(cur, sol, cur_clues - 1);
        stat_lns_imp++;
        if (nc < (int)best_clues_value) publish(cur, sol, nc);
        return nc;
      }
      if (r != 2) { aborted = 1; break; }
      ua_add_diff(sol, alt);
      u64 dmask[4] = {0,0,0,0};
      for (int i = 0; i < N; i++) if (sol[i] != alt[i]) dmask[i >> 6] |= 1ULL << (i & 63);
      for (int w = 0; w < 4; w++) inter[w] &= dmask[w];
      int cnt = popcnt64(inter[0]) + popcnt64(inter[1]) + popcnt64(inter[2]) + popcnt64(inter[3]);
      if (cnt == 0) { aborted = 1; break; }
      if (cnt <= 6) break;
    }
    if (aborted) { cur[i1] = s1; continue; }

    u8 cands[256]; int ncand = 0;
    for (int w = 0; w < 4; w++) {
      u64 bits = inter[w];
      while (bits) { int b = ctz64(bits); bits &= bits - 1; cands[ncand++] = (u8)(w * 64 + b); }
    }
    shuffle_u8(cands, ncand);
    int lim = ncand < 4 ? ncand : 4;
    for (int ci = 0; ci < lim; ci++) {
      int add = cands[ci];
      cur[add] = sol[add];
      int r = solve_fast(cur, sol, alt, cap, 0);
      if (r == 1) {
        stat_lns_side++;
        int nc = minimize_puzzle(cur, sol, cur_clues);
        if (nc < cur_clues) stat_lns_imp++;
        if (nc < (int)best_clues_value) publish(cur, sol, nc);
        return nc;
      }
      if (r == 2) ua_add_diff(sol, alt);
      cur[add] = 0;
    }
    cur[i1] = s1;
  }
  return cur_clues;
}

// ==================== SURGICAL {-3, +2} WITH INTERSECTION REPAIR ====================
static int surgical_3out2in(u8 *cur, const u8 *sol, int cur_clues, int trials) {
  u8 cidx[N]; int cn = 0;
  for (int i = 0; i < N; i++) if (cur[i]) cidx[cn++] = (u8)i;
  if (cn < 15) return cur_clues;
  u8 alt[N];
  int cap = node_cap_for(cur_clues - 1);
  int scap = cap / 5;
  if (scap < 500) scap = 500;
  if (scap > 1200) scap = 1200;

  for (int t = 0; t < trials && !should_stop(); t++) {
    int i1 = cidx[rng_bounded((u32)cn)];
    // Pick i2, i3 correlated with i1 (same row/col/box/digit)
    u8 corr[N]; int crn = 0;
    int r1 = i1 >> 4, c1 = i1 & 15, b1 = ((i1 >> 6) * 4) + (c1 >> 2);
    u8 d1 = cur[i1];
    for (int k = 0; k < cn; k++) {
      int j = cidx[k];
      if (j == i1) continue;
      int r2 = j >> 4, c2 = j & 15, b2 = ((j >> 6) * 4) + (c2 >> 2);
      if (r1 == r2 || c1 == c2 || b1 == b2 || cur[j] == d1) corr[crn++] = (u8)j;
    }
    int i2, i3;
    if (crn >= 2) {
      shuffle_u8(corr, crn);
      i2 = corr[0]; i3 = corr[1];
    } else {
      i2 = cidx[rng_bounded((u32)cn)];
      i3 = cidx[rng_bounded((u32)cn)];
      if (i2 == i1 || i3 == i1 || i2 == i3) continue;
    }

    u8 s1 = cur[i1], s2 = cur[i2], s3 = cur[i3];
    cur[i1] = 0; cur[i2] = 0; cur[i3] = 0;

    // Step 1: Pick best 1st repair cell from frequency across 3 alt solutions (preferring non-old cells!)
    u8 freq[N];
    for (int i = 0; i < N; i++) freq[i] = 0;
    int ok1 = 1;
    for (int s = 0; s < 3; s++) {
      int r = solve_fast(cur, sol, alt, scap, 1);
      if (r == 1) {
        int nc = minimize_puzzle(cur, sol, cur_clues - 3);
        stat_lns_imp++;
        if (nc < (int)best_clues_value) publish(cur, sol, nc);
        return nc;
      }
      if (r != 2) { ok1 = 0; break; }
      ua_add_diff(sol, alt);
      for (int i = 0; i < N; i++) if (!cur[i] && sol[i] != alt[i]) freq[i]++;
    }
    if (!ok1) { cur[i1]=s1; cur[i2]=s2; cur[i3]=s3; continue; }
    freq[i1] = 0; freq[i2] = 0; freq[i3] = 0;
    int add1 = -1, best_f = 0, ties = 0;
    for (int i = 0; i < N; i++) {
      if (freq[i] > best_f) { best_f = freq[i]; add1 = i; ties = 1; }
      else if (freq[i] == best_f && best_f > 0) { ties++; if (rng_bounded((u32)ties) == 0) add1 = i; }
    }
    if (add1 < 0) { cur[i1]=s1; cur[i2]=s2; cur[i3]=s3; continue; }
    cur[add1] = sol[add1];

    // Step 2: Intersect up to 4 alt solutions to find a single 2nd cell that finishes uniqueness!
    Mask256 pm = make_mask(cur);
    u64 inter[4] = { ~pm.w[0], ~pm.w[1], ~pm.w[2], ~pm.w[3] };
    inter[i1 >> 6] &= ~(1ULL << (i1 & 63));
    inter[i2 >> 6] &= ~(1ULL << (i2 & 63));
    inter[i3 >> 6] &= ~(1ULL << (i3 & 63));
    for (u32 u = 0; u < ua_count; u++) {
      if (((ua_list[u].w[0] & pm.w[0]) | (ua_list[u].w[1] & pm.w[1]) |
           (ua_list[u].w[2] & pm.w[2]) | (ua_list[u].w[3] & pm.w[3])) == 0) {
        for (int w = 0; w < 4; w++) inter[w] &= ua_list[u].w[w];
        if ((inter[0]|inter[1]|inter[2]|inter[3]) == 0) break;
      }
    }
    int ok2 = (inter[0]|inter[1]|inter[2]|inter[3]) != 0;
    for (int s = 0; s < 4 && ok2; s++) {
      int r = solve_fast(cur, sol, alt, scap, 1);
      if (r == 1) {
        int nc = minimize_puzzle(cur, sol, cur_clues - 2);
        stat_lns_imp++;
        if (nc < (int)best_clues_value) publish(cur, sol, nc);
        return nc;
      }
      if (r != 2) { ok2 = 0; break; }
      ua_add_diff(sol, alt);
      u64 dm[4] = {0,0,0,0};
      for (int i = 0; i < N; i++) if (sol[i] != alt[i]) dm[i >> 6] |= 1ULL << (i & 63);
      for (int w = 0; w < 4; w++) inter[w] &= dm[w];
      int cnt = popcnt64(inter[0])+popcnt64(inter[1])+popcnt64(inter[2])+popcnt64(inter[3]);
      if (cnt == 0) { ok2 = 0; break; }
      if (cnt <= 4) break;
    }
    if (ok2) {
      u8 cands[256]; int ncand = 0;
      for (int w = 0; w < 4; w++) {
        u64 bits = inter[w];
        while (bits) { int b = ctz64(bits); bits &= bits - 1; cands[ncand++] = (u8)(w * 64 + b); }
      }
      shuffle_u8(cands, ncand);
      int lim = ncand < 4 ? ncand : 4;
      for (int ci = 0; ci < lim; ci++) {
        int add2 = cands[ci];
        cur[add2] = sol[add2];
        int r = solve_fast(cur, sol, alt, cap, 0);
        if (r == 1) {
          int nc = minimize_puzzle(cur, sol, cur_clues - 1);
          stat_lns_imp++;
          if (nc < (int)best_clues_value) publish(cur, sol, nc);
          return nc;
        }
        if (r == 2) ua_add_diff(sol, alt);
        cur[add2] = 0;
      }
    }
    cur[add1] = 0; cur[i1] = s1; cur[i2] = s2; cur[i3] = s3;
  }
  return cur_clues;
}

// ==================== ROYLE-STYLE LOCAL UA SWAP ====================
static int royle_swap(u8 *sol, u8 *puz, int cur_clues) {
  if (kempe_count == 0) return cur_clues;
  // Find a Kempe component of size 4..10 intersecting puz in 1..2 clues
  int order[MAX_KEMPE];
  for (int i = 0; i < kempe_count; i++) order[i] = i;
  for (int i = kempe_count - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    int t = order[i]; order[i] = order[j]; order[j] = t;
  }
  for (int t = 0; t < kempe_count && t < 32; t++) {
    KempeComp *kc = &kempe_list[order[t]];
    int hit = 0;
    for (int k = 0; k < kc->len; k++) if (puz[kc->cells[k]]) hit++;
    if (hit < 1 || hit > 2) continue;

    u8 new_sol[N], new_puz[N];
    for (int i = 0; i < N; i++) { new_sol[i] = sol[i]; new_puz[i] = puz[i]; }
    for (int k = 0; k < kc->len; k++) {
      int c = kc->cells[k];
      u8 nv = (new_sol[c] == kc->d1) ? kc->d2 : kc->d1;
      new_sol[c] = nv;
      if (new_puz[c]) new_puz[c] = nv;
    }
    if (!grid_ok(new_sol)) continue;
    // Check if carried puzzle is unique on new_sol (or repairable with +1 clue and pruned!)
    u8 alt[N];
    int r = solve_fast(new_puz, new_sol, alt, node_cap_for(cur_clues), 0);
    if (r == 1) {
      for (int i = 0; i < N; i++) { sol[i] = new_sol[i]; puz[i] = new_puz[i]; }
      mine_2digit_kempe(sol);
      int nc = minimize_puzzle(puz, sol, cur_clues);
      if (nc < cur_clues) stat_royle_imp++;
      return nc;
    } else if (r == 2) {
      // Pick 1 cell in diff(new_sol, alt) to repair, then prune back!
      int add = -1, ties = 0;
      for (int i = 0; i < N; i++) {
        if (!new_puz[i] && new_sol[i] != alt[i]) {
          ties++;
          if (rng_bounded((u32)ties) == 0) add = i;
        }
      }
      if (add >= 0) {
        new_puz[add] = new_sol[add];
        if (solve_fast(new_puz, new_sol, 0, node_cap_for(cur_clues + 1), 0) == 1) {
          int nc = minimize_puzzle(new_puz, new_sol, cur_clues + 1);
          if (nc <= cur_clues) {
            for (int i = 0; i < N; i++) { sol[i] = new_sol[i]; puz[i] = new_puz[i]; }
            mine_2digit_kempe(sol);
            if (nc < cur_clues) stat_royle_imp++;
            return nc;
          }
        }
      }
    }
  }
  return cur_clues;
}

// ==================== WASM EXPORTS ====================
#ifdef __wasm__
__attribute__((export_name("seed_solution_ptr")))
#endif
u8 *seed_solution_ptr(void) { return seed_solution; }

#ifdef __wasm__
__attribute__((export_name("seed_puzzle_ptr")))
#endif
u8 *seed_puzzle_ptr(void) { return seed_puzzle; }

#ifdef __wasm__
__attribute__((export_name("set_seed_mode")))
#endif
void set_seed_mode(int mode) {
  seed_mode = mode;
  seed_gens = 0;
  seed_puzzle_done = 0;
  seed_have_best = 0;
}

#ifdef __wasm__
__attribute__((export_name("puzzle_ptr")))
#endif
u8 *puzzle_ptr(void) { return puzzle_out; }

#ifdef __wasm__
__attribute__((export_name("solution_ptr")))
#endif
u8 *solution_ptr(void) { return solution_out; }

#ifdef __wasm__
__attribute__((export_name("best_clues")))
#endif
u32 best_clues(void) { return best_clues_value; }

#ifdef __wasm__
__attribute__((export_name("run_search")))
#endif
void run_search(u32 seed_lo, u32 seed_hi, u32 tid) {
  init_geometry();
  rng_state = (((u64)seed_hi << 32) | (u64)seed_lo) ^ ((u64)tid * 0x9E3779B97F4A7C15ULL);
  if (!rng_state) rng_state = 0x123456789abcdef0ULL;
  best_clues_value = 257;
  stop_cache = 0;
  stop_checks = 0;
  elite_count = 0;
  search_start_ms = host_now_ms();

  u8 sol[N], puz[N];

  // Handle seed_mode == 2 (starting puzzle + solution): seed into elite pool & intensify immediately!
  int have_seeded_start = 0;
  int seeded_c = 256;
  if (seed_mode == 2 && !seed_puzzle_done) {
    seed_puzzle_done = 1;
    int loaded = 1;
    for (int i = 0; i < N; i++) {
      if (seed_solution[i] < 1 || seed_solution[i] > 16) loaded = 0;
      sol[i] = seed_solution[i];
      puz[i] = (seed_puzzle[i] >= 1 && seed_puzzle[i] <= 16) ? seed_puzzle[i] : 0;
    }
    if (loaded && grid_ok(sol)) {
      mine_2digit_kempe(sol);
      seeded_c = clue_total(puz);
      seeded_c = minimize_puzzle(puz, sol, seeded_c);
      publish(puz, sol, seeded_c);
      elite_add(sol, puz, seeded_c);
      have_seeded_start = 1;
    }
  }

  int outer = 0;
  while (!host_should_stop()) {
    outer++;
    int c = 256;
    if (have_seeded_start) {
      have_seeded_start = 0;
      c = seeded_c;
      mine_2digit_kempe(sol);
    } else if (seed_mode != 0) {
      // Seeded mode: alternate intensifying best elite entry and fresh dig on seed_solution
      if (elite_count > 0 && (outer & 1) == 0) {
        int pick = 0;
        for (int i = 1; i < elite_count; i++) if (elite_pool[i].clues < elite_pool[pick].clues) pick = i;
        for (int i = 0; i < N; i++) { sol[i] = elite_pool[pick].sol[i]; puz[i] = elite_pool[pick].puz[i]; }
        c = elite_pool[pick].clues;
        mine_2digit_kempe(sol);
      } else {
        for (int i = 0; i < N; i++) sol[i] = seed_solution[i];
        if (!grid_ok(sol)) break;
        mine_2digit_kempe(sol);
        int drop_d = 1 + (int)rng_bounded(16);
        c = dig_initial(puz, sol, drop_d);
        elite_add(sol, puz, c);
      }
    } else if (elite_count >= 4 && (outer % 3 != 1)) {
      // Intensify from elite pool (2/3 of outer iterations once pool is populated!)
      int pick = (int)rng_bounded((u32)elite_count);
      // Bias toward best half of elite pool
      int pick2 = (int)rng_bounded((u32)elite_count);
      if (elite_pool[pick2].clues < elite_pool[pick].clues) pick = pick2;
      for (int i = 0; i < N; i++) {
        sol[i] = elite_pool[pick].sol[i];
        puz[i] = elite_pool[pick].puz[i];
      }
      c = elite_pool[pick].clues;
      mine_2digit_kempe(sol);
      // Optional Royle swap on elite entry to escape grid local minimum
      if ((outer & 1) == 0) {
        c = royle_swap(sol, puz, c);
      }
    } else {
      // Fresh low-UA4 screened random 16x16 grid!
      if (!fill_random_screened(sol, 5)) break;
      mine_2digit_kempe(sol);
      int drop_d = 1 + (int)rng_bounded(16);
      c = dig_initial(puz, sol, drop_d);
      elite_add(sol, puz, c);
    }

    // Main hybrid intensification loop: {-2,+1} + {-3,+2} + {-1,+1} plateau walks + LNS + Royle swaps!
    int stall = 0;
    int local_best = c;
    for (int it = 0; it < 1200 && stall < 90 && !should_stop(); it++) {
      int nc = c;
      int phase = it % 6;
      if (phase == 0 || phase == 3) {
        nc = surgical_2out1in(puz, sol, c, 30);
      } else if (phase == 1 || phase == 4) {
        nc = surgical_3out2in(puz, sol, c, 15);
      } else if (phase == 2) {
        // Fast plateau walk: 3 consecutive {-1, +1} moves to shift the clue set!
        for (int w = 0; w < 3 && !should_stop(); w++) nc = surgical_1out1in(puz, sol, nc, 15);
      } else {
        // Occasional medium LNS jump when stuck
        int k = (stall < 40) ? (5 + (int)rng_bounded(6)) : (8 + (int)rng_bounded(10));
        nc = lns_step(puz, sol, c, k, 1, 0);
      }
      if (nc < local_best) {
        local_best = nc;
        stall = 0;
        elite_add(sol, puz, nc);
      } else if (nc < c) {
        stall = 0;
      } else {
        stall++;
      }
      c = nc;
      if (!seed_mode && stall > 0 && (stall % 20 == 0)) {
        int rc = royle_swap(sol, puz, c);
        if (rc < local_best) { local_best = rc; stall = 0; elite_add(sol, puz, rc); }
        c = rc;
      }
    }
    elite_add(sol, puz, c);
  }
}

#ifdef NATIVE_CLI
static double cli_t0 = 0;
static double cli_limit_ms = 30000.0;
static int cli_quiet = 0;

static double host_now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec * 1000.0 + ts.tv_nsec * 1e-6;
}
static int host_should_stop(void) {
  return (host_now_ms() - cli_t0) >= cli_limit_ms ? 1 : 0;
}
static void host_breakthrough(int clues, int elapsed_ms) {
  if (!cli_quiet) {
    printf("  [t=%6.2fs] NEW BEST: %d clues (solves=%llu, lns_imp=%llu, side=%llu, royle=%llu, grids=%llu)\n",
           elapsed_ms / 1000.0, clues,
           (unsigned long long)stat_solves, (unsigned long long)stat_lns_imp,
           (unsigned long long)stat_lns_side, (unsigned long long)stat_royle_imp,
           (unsigned long long)stat_grids);
    fflush(stdout);
  }
}

int main(int argc, char **argv) {
  setbuf(stdout, NULL);
  double secs = (argc >= 2) ? atof(argv[1]) : 30.0;
  u32 seed = (argc >= 3) ? (u32)atoi(argv[2]) : 42;
  cli_limit_ms = secs * 1000.0;
  cli_t0 = host_now_ms();
  printf("=== search_classic16_v2 SINGLE-CORE BENCHMARK (%.0fs, seed=%u) ===\n", secs, seed);
  if (argc >= 5 && strlen(argv[3]) == 256 && strlen(argv[4]) == 256) {
    set_seed_mode(2);
    for (int i = 0; i < N; i++) {
      char cp = argv[3][i], cs = argv[4][i];
      seed_puzzle[i] = (cp >= '1' && cp <= '9') ? (u8)(cp - '0') : (cp >= 'A' && cp <= 'G' ? (u8)(cp - 'A' + 10) : 0);
      seed_solution[i] = (cs >= '1' && cs <= '9') ? (u8)(cs - '0') : (cs >= 'A' && cs <= 'G' ? (u8)(cs - 'A' + 10) : 0);
    }
  } else {
    set_seed_mode(0);
  }
  run_search(seed, 0x9e3779b9u, seed);
  double dt = (host_now_ms() - cli_t0) / 1000.0;
  printf("DONE %.2fs | best=%u clues | grids=%llu | solves=%llu (%.0f/s) | nodes=%llu | timeouts=%llu | ua_blk=%llu | lns=%llu (imp=%llu, side=%llu) | royle_imp=%llu\n",
         dt, best_clues_value, (unsigned long long)stat_grids,
         (unsigned long long)stat_solves, stat_solves / (dt + 1e-9),
         (unsigned long long)stat_nodes_total, (unsigned long long)stat_timeouts,
         (unsigned long long)stat_ua_blocks, (unsigned long long)stat_lns_tries,
         (unsigned long long)stat_lns_imp, (unsigned long long)stat_lns_side,
         (unsigned long long)stat_royle_imp);
  // Print compact 256-char hex-16 string (1-9,A-G,.)
  printf("PUZ: ");
  for (int i = 0; i < N; i++) {
    u8 v = puzzle_out[i];
    if (v == 0) putchar('.');
    else if (v <= 9) putchar('0' + v);
    else putchar('A' + (v - 10));
  }
  printf("\nSOL: ");
  for (int i = 0; i < N; i++) {
    u8 v = solution_out[i];
    if (v <= 9) putchar('0' + v);
    else putchar('A' + (v - 10));
  }
  printf("\n");
  return 0;
}
#endif
