// Continuous least-clue search for Classic 16x16 Sudoku (v3 Joint-(P,S) 3-Stage Gated Logic-Basin Super Digger).
// 256 cells, values 1..16, 16-bit candidate masks.
// 100% freestanding WASM ABI compatible with wasm/search_classic16.c.
// Compile native CLI with: gcc -O3 -DNATIVE_CLI -pthread -o search_classic16_v3 search_classic16_v3.c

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
#include <pthread.h>
static double host_now_ms(void);
static int host_should_stop(void);
static void host_breakthrough(int clues, int elapsed_ms);
#endif

#define N 256
#define ALL 0xFFFFu
#define HOUSES 48
#define ELITE_CAP 24
#define MAX_KEMPE 256

#ifdef __wasm__
#define TLS
#else
#define TLS _Thread_local
#endif

// Exported / shared buffers (WASM ABI)
static u8 puzzle_out[N];
static u8 solution_out[N];
static u32 best_clues_value = 257;
static u8 seed_solution[N];
static u8 seed_puzzle[N];
static int seed_mode = 0;
static int seed_puzzle_done = 0;

// Geometry (read-only after init)
static u8 house_cell[HOUSES][16];
static u8 cell_houses[N][3];
static u8 peers[N][39];
static int geom_ready = 0;

// Per-worker RNG & stop state
static TLS u64 rng_state;
static TLS u32 stop_cache;
static TLS u32 stop_checks;
static TLS double search_start_ms;
static TLS u32 local_best_clues = 257;

// Per-worker Kempe components
typedef struct {
  u8 cells[10];
  u8 len;
  u8 d1;
  u8 d2;
} KempeComp;
static TLS KempeComp kempe_list[MAX_KEMPE];
static TLS int kempe_count = 0;

// Per-worker Elite pool
typedef struct {
  u8 sol[N];
  u8 puz[N];
  int clues;
} EliteEntry;
static TLS EliteEntry elite_pool[ELITE_CAP];
static TLS int elite_count = 0;

// Per-worker Tabu memory
static TLS u32 tabu_stamp[N];
static TLS u32 tabu_clock = 1;
static TLS u8 R_list[N][17][12];
static TLS u8 R_cnt[N][17];

// Incremental Logic State
typedef struct {
  u16 cand[N];
  u8 val[N];
  u64 dirty_hs;
  u64 dirty_lc;
  u64 dirty_pair;
  u64 dirty_trip;
  u16 solved;
  u16 l0_solved;
  u16 l1_solved;
} LogicState;

// Grid-gen backtracking stack
typedef struct {
  u16 cand[N];
  u8 val[N];
  u16 solved;
} GenState;
static TLS GenState gen_stack[260];
static TLS int gen_nodes;

// Per-worker diagnostics
static TLS u64 stat_logic_calls = 0;
static TLS u64 stat_resumes = 0;
static TLS u64 stat_imp_21 = 0;
static TLS u64 stat_imp_11 = 0;
static TLS u64 stat_imp_over = 0;
static TLS u64 stat_imp_lns = 0;
static TLS u64 stat_side_11 = 0;
static TLS u64 stat_side_over = 0;
static TLS u64 stat_morphs = 0;
static TLS u64 stat_grids = 0;

#ifndef __wasm__
static pthread_mutex_t g_pub_mtx = PTHREAD_MUTEX_INITIALIZER;
static EliteEntry g_shared_elite[ELITE_CAP];
static int g_shared_elite_count = 0;
#endif

static inline u8 pop16(u16 x) { return (u8)__builtin_popcount((unsigned int)x); }
static inline u8 ctz16(u16 x) { return (u8)__builtin_ctz((unsigned int)x); }
static inline int ctz64(u64 x) { return __builtin_ctzll(x); }

static inline u64 rng_next(void) {
  u64 x = rng_state;
  x ^= x << 13;
  x ^= x >> 7;
  x ^= x << 17;
  rng_state = x;
  return x;
}

static inline u32 rng_bounded(u32 bound) {
  return bound ? (u32)(rng_next() % (u64)bound) : 0;
}

static inline int should_stop(void) {
  if (stop_cache) return 1;
  if ((++stop_checks & 255u) == 0u) {
    if (host_should_stop()) stop_cache = 1;
  }
  return (int)stop_cache;
}

static void init_geometry(void) {
  if (geom_ready) return;
  for (int r = 0; r < 16; r++)
    for (int c = 0; c < 16; c++)
      house_cell[r][c] = (u8)(r * 16 + c);
  for (int c = 0; c < 16; c++)
    for (int r = 0; r < 16; r++)
      house_cell[16 + c][r] = (u8)(r * 16 + c);
  for (int b = 0; b < 16; b++) {
    int br = (b / 4) * 4, bc = (b % 4) * 4, k = 0;
    for (int dr = 0; dr < 4; dr++)
      for (int dc = 0; dc < 4; dc++)
        house_cell[32 + b][k++] = (u8)((br + dr) * 16 + (bc + dc));
  }
  for (int i = 0; i < N; i++) {
    int r = i / 16, c = i % 16, b = (r / 4) * 4 + (c / 4);
    cell_houses[i][0] = (u8)r;
    cell_houses[i][1] = (u8)(16 + c);
    cell_houses[i][2] = (u8)(32 + b);
    int k = 0;
    for (int j = 0; j < N; j++) {
      if (j == i) continue;
      int rj = j / 16, cj = j % 16, bj = (rj / 4) * 4 + (cj / 4);
      if (rj == r || cj == c || bj == b) peers[i][k++] = (u8)j;
    }
  }
  geom_ready = 1;
}

static int grid_ok(const u8 *g) {
  for (int h = 0; h < HOUSES; h++) {
    u16 seen = 0;
    for (int k = 0; k < 16; k++) {
      u8 v = g[house_cell[h][k]];
      if (v < 1 || v > 16) return 0;
      u16 b = (u16)(1u << (v - 1));
      if (seen & b) return 0;
      seen |= b;
    }
    if (seen != ALL) return 0;
  }
  return 1;
}

static int clue_total(const u8 *puz) {
  int c = 0;
  for (int i = 0; i < N; i++) if (puz[i]) c++;
  return c;
}

static inline void mark_dirty(LogicState *st, int idx) {
  u64 m = (1ULL << cell_houses[idx][0]) | (1ULL << cell_houses[idx][1]) | (1ULL << cell_houses[idx][2]);
  st->dirty_hs |= m;
  st->dirty_lc |= m;
  st->dirty_pair |= m;
  st->dirty_trip |= m;
}

static int logic_assign(LogicState *st, int idx, u8 v) {
  u16 bit = (u16)(1u << (v - 1));
  if (!(st->cand[idx] & bit)) return 0;
  if (st->val[idx] == v) return 1;
  st->val[idx] = v;
  st->cand[idx] = bit;
  st->solved++;
  mark_dirty(st, idx);

  u8 q[256];
  int qh = 0, qt = 0;
  q[qt++] = (u8)idx;
  while (qh < qt) {
    int cur = q[qh++];
    u16 cb = st->cand[cur];
    const u8 *pr = peers[cur];
    for (int k = 0; k < 39; k++) {
      int p = pr[k];
      u16 m = st->cand[p];
      if (!(m & cb)) continue;
      m &= (u16)~cb;
      if (!m) return 0;
      st->cand[p] = m;
      mark_dirty(st, p);
      if (!st->val[p] && (m & (u16)(m - 1)) == 0) {
        st->val[p] = (u8)(ctz16(m) + 1);
        st->solved++;
        q[qt++] = (u8)p;
      }
    }
  }
  return 1;
}

static inline int logic_elim(LogicState *st, int idx, u16 mask, int *changed) {
  u16 m = st->cand[idx];
  u16 rem = (u16)(m & ~mask);
  if (rem == m) return 1;
  if (!rem) return 0;
  *changed = 1;
  st->cand[idx] = rem;
  mark_dirty(st, idx);
  if (!st->val[idx] && (rem & (u16)(rem - 1)) == 0) {
    return logic_assign(st, idx, (u8)(ctz16(rem) + 1));
  }
  return 1;
}

// Pure deterministic logic propagation.
// level 0: Singles
// level 1: + Locked Candidates (Pointing & Claiming)
// level 2: + Naked Pairs + Hidden Pairs
// level 3: + Dirty-tracked Naked Triples + Hidden Triples
// level 4: + 1-Step Bivalue Nishio (Failed-Literal Probing on bivalue cells using Level-1 propagation!)
static int propagate_logic(LogicState *st, int level) {
  for (;;) {
    while (st->dirty_hs) {
      int h = ctz64(st->dirty_hs);
      st->dirty_hs &= st->dirty_hs - 1ULL;
      u16 seen1 = 0, seen2 = 0, solved_m = 0;
      const u8 *hc = house_cell[h];
      for (int k = 0; k < 16; k++) {
        int c = hc[k];
        if (st->val[c]) solved_m |= st->cand[c];
        else {
          u16 m = st->cand[c];
          seen2 |= (u16)(seen1 & m);
          seen1 |= m;
        }
      }
      if ((u16)(seen1 | solved_m) != ALL) return -1;
      u16 hs = (u16)(seen1 & ~seen2);
      while (hs) {
        u16 bit = (u16)(hs & (u16)-hs);
        hs ^= bit;
        u8 d = (u8)(ctz16(bit) + 1);
        for (int k = 0; k < 16; k++) {
          int c = hc[k];
          if (!st->val[c] && (st->cand[c] & bit)) {
            if (!logic_assign(st, c, d)) return -1;
            break;
          }
        }
      }
    }
    if (st->l0_solved == 0) st->l0_solved = st->solved;
    if (st->solved == N) {
      if (st->l1_solved == 0) st->l1_solved = N;
      return 1;
    }
    if (level < 1) return 0;

    int changed = 0;
    u64 dlc = st->dirty_lc;
    if (dlc) {
      u64 dbox = dlc >> 32;
      while (dbox) {
        int b = ctz64(dbox);
        dbox &= dbox - 1ULL;
        st->dirty_lc &= ~(1ULL << (32 + b));
        int br = (b / 4) * 4, bc = (b % 4) * 4;
        u16 rm[4] = {0, 0, 0, 0}, cm[4] = {0, 0, 0, 0};
        for (int dr = 0; dr < 4; dr++) {
          int rowbase = (br + dr) * 16 + bc;
          for (int dc = 0; dc < 4; dc++) {
            int c = rowbase + dc;
            if (!st->val[c]) {
              u16 m = st->cand[c];
              rm[dr] |= m;
              cm[dc] |= m;
            }
          }
        }
        for (int dr = 0; dr < 4; dr++) {
          u16 pt = (u16)(rm[dr] & ~(rm[(dr + 1) & 3] | rm[(dr + 2) & 3] | rm[(dr + 3) & 3]));
          if (pt) {
            int rb = (br + dr) * 16;
            for (int col = 0; col < 16; col++) {
              if (col >= bc && col < bc + 4) continue;
              if (!logic_elim(st, rb + col, pt, &changed)) return -1;
            }
          }
        }
        for (int dc = 0; dc < 4; dc++) {
          u16 pt = (u16)(cm[dc] & ~(cm[(dc + 1) & 3] | cm[(dc + 2) & 3] | cm[(dc + 3) & 3]));
          if (pt) {
            int col = bc + dc;
            for (int r = 0; r < 16; r++) {
              if (r >= br && r < br + 4) continue;
              if (!logic_elim(st, r * 16 + col, pt, &changed)) return -1;
            }
          }
        }
        if (st->dirty_hs) break;
      }
      if (changed || st->dirty_hs) continue;

      u64 drow = st->dirty_lc & 0xFFFFULL;
      while (drow) {
        int r = ctz64(drow);
        drow &= drow - 1ULL;
        st->dirty_lc &= ~(1ULL << r);
        u16 bm[4] = {0, 0, 0, 0};
        int rb = r * 16;
        for (int col = 0; col < 16; col++) {
          int c = rb + col;
          if (!st->val[c]) bm[col >> 2] |= st->cand[c];
        }
        for (int seg = 0; seg < 4; seg++) {
          u16 cl = (u16)(bm[seg] & ~(bm[(seg + 1) & 3] | bm[(seg + 2) & 3] | bm[(seg + 3) & 3]));
          if (cl) {
            int br = (r / 4) * 4, bc = seg * 4;
            for (int dr = 0; dr < 4; dr++) {
              if (br + dr == r) continue;
              int rb2 = (br + dr) * 16 + bc;
              for (int dc = 0; dc < 4; dc++)
                if (!logic_elim(st, rb2 + dc, cl, &changed)) return -1;
            }
          }
        }
        if (st->dirty_hs) break;
      }
      if (changed || st->dirty_hs) continue;

      u64 dcol = (st->dirty_lc >> 16) & 0xFFFFULL;
      while (dcol) {
        int col = ctz64(dcol);
        dcol &= dcol - 1ULL;
        st->dirty_lc &= ~(1ULL << (16 + col));
        u16 bm[4] = {0, 0, 0, 0};
        for (int r = 0; r < 16; r++) {
          int c = r * 16 + col;
          if (!st->val[c]) bm[r >> 2] |= st->cand[c];
        }
        for (int seg = 0; seg < 4; seg++) {
          u16 cl = (u16)(bm[seg] & ~(bm[(seg + 1) & 3] | bm[(seg + 2) & 3] | bm[(seg + 3) & 3]));
          if (cl) {
            int br = seg * 4, bc = (col / 4) * 4;
            for (int dc = 0; dc < 4; dc++) {
              if (bc + dc == col) continue;
              int c2 = bc + dc;
              for (int dr = 0; dr < 4; dr++)
                if (!logic_elim(st, (br + dr) * 16 + c2, cl, &changed)) return -1;
            }
          }
        }
        if (st->dirty_hs) break;
      }
      if (changed || st->dirty_hs) continue;
    }
    if (st->l1_solved == 0) st->l1_solved = st->solved;
    if (level < 2) return 0;

    u64 dp = st->dirty_pair;
    while (dp) {
      int h = ctz64(dp);
      dp &= dp - 1ULL;
      st->dirty_pair &= ~(1ULL << h);
      const u8 *hc = house_cell[h];
      u8 bi[16];
      int nb = 0;
      u16 pos[16];
      for (int d = 0; d < 16; d++) pos[d] = 0;
      for (int k = 0; k < 16; k++) {
        int c = hc[k];
        if (st->val[c]) continue;
        u16 m = st->cand[c];
        if (pop16(m) == 2) bi[nb++] = (u8)k;
        u16 mm = m;
        while (mm) {
          int d = ctz16(mm);
          mm &= (u16)(mm - 1);
          pos[d] |= (u16)(1u << k);
        }
      }
      for (int i = 0; i < nb; i++) {
        u16 m = st->cand[hc[bi[i]]];
        for (int j = i + 1; j < nb; j++) {
          if (st->cand[hc[bi[j]]] == m) {
            for (int k = 0; k < 16; k++) {
              if (k == bi[i] || k == bi[j] || st->val[hc[k]]) continue;
              if (!logic_elim(st, hc[k], m, &changed)) return -1;
            }
          }
        }
      }
      u8 d2[16];
      int nd2 = 0;
      for (int d = 0; d < 16; d++) {
        if (pop16(pos[d]) == 2) d2[nd2++] = (u8)d;
      }
      for (int i = 0; i < nd2; i++) {
        u16 p = pos[d2[i]];
        for (int j = i + 1; j < nd2; j++) {
          if (pos[d2[j]] == p) {
            u16 drop = (u16)~((1u << d2[i]) | (1u << d2[j]));
            int k1 = ctz16(p);
            int k2 = ctz16((u16)(p & (p - 1)));
            if (!logic_elim(st, hc[k1], drop, &changed)) return -1;
            if (!logic_elim(st, hc[k2], drop, &changed)) return -1;
          }
        }
      }
      if (changed || st->dirty_hs) break;
    }
    if (changed || st->dirty_hs || st->dirty_lc) continue;
    if (level < 3) return 0;

    // Tier 3: Dirty-tracked Naked Triples + Hidden Triples
    u64 dt = st->dirty_trip;
    while (dt) {
      int h = ctz64(dt);
      dt &= dt - 1ULL;
      st->dirty_trip &= ~(1ULL << h);
      const u8 *hc = house_cell[h];
      u8 t3[16];
      int nt3 = 0;
      u16 pos[16];
      for (int d = 0; d < 16; d++) pos[d] = 0;
      for (int k = 0; k < 16; k++) {
        int c = hc[k];
        if (st->val[c]) continue;
        u16 m = st->cand[c];
        int pc = pop16(m);
        if (pc == 2 || pc == 3) t3[nt3++] = (u8)k;
        u16 mm = m;
        while (mm) {
          int d = ctz16(mm);
          mm &= (u16)(mm - 1);
          pos[d] |= (u16)(1u << k);
        }
      }
      for (int i = 0; i < nt3; i++) {
        u16 mi = st->cand[hc[t3[i]]];
        for (int j = i + 1; j < nt3; j++) {
          u16 mij = (u16)(mi | st->cand[hc[t3[j]]]);
          if (pop16(mij) > 3) continue;
          for (int l = j + 1; l < nt3; l++) {
            u16 m = (u16)(mij | st->cand[hc[t3[l]]]);
            if (pop16(m) == 3) {
              for (int k = 0; k < 16; k++) {
                if (k == t3[i] || k == t3[j] || k == t3[l] || st->val[hc[k]]) continue;
                if (!logic_elim(st, hc[k], m, &changed)) return -1;
              }
            }
          }
        }
      }
      u8 d3[16];
      int nd3 = 0;
      for (int d = 0; d < 16; d++) {
        int pc = pop16(pos[d]);
        if (pc == 2 || pc == 3) d3[nd3++] = (u8)d;
      }
      for (int i = 0; i < nd3; i++) {
        u16 pi = pos[d3[i]];
        for (int j = i + 1; j < nd3; j++) {
          u16 pij = (u16)(pi | pos[d3[j]]);
          if (pop16(pij) > 3) continue;
          for (int l = j + 1; l < nd3; l++) {
            u16 p = (u16)(pij | pos[d3[l]]);
            if (pop16(p) == 3) {
              u16 drop = (u16)~((1u << d3[i]) | (1u << d3[j]) | (1u << d3[l]));
              u16 pm = p;
              while (pm) {
                int k = ctz16(pm);
                pm &= (u16)(pm - 1);
                if (!logic_elim(st, hc[k], drop, &changed)) return -1;
              }
            }
          }
        }
      }
      if (changed || st->dirty_hs) break;
    }
    if (changed || st->dirty_hs || st->dirty_lc || st->dirty_pair) continue;
    if (level < 4) return 0;

    // Tier 4: 1-Step Bivalue + Bilocal Nishio (Failed-Literal Probing with Level-1 propagation!)
    int max_p = (level >= 5) ? 44 : 18;
    int probed = 0;
    for (int i = 0; i < N && probed < max_p; i++) {
      if (st->val[i] || pop16(st->cand[i]) != 2) continue;
      probed++;
      u16 m = st->cand[i];
      u8 v1 = (u8)(ctz16(m) + 1);
      u8 v2 = (u8)(ctz16((u16)(m & (m - 1))) + 1);
      LogicState t1 = *st;
      int r1 = logic_assign(&t1, i, v1) ? propagate_logic(&t1, 1) : -1;
      if (r1 == -1) { if (!logic_assign(st, i, v2)) return -1; changed = 1; break; }
      LogicState t2 = *st;
      int r2 = logic_assign(&t2, i, v2) ? propagate_logic(&t2, 1) : -1;
      if (r2 == -1) { if (!logic_assign(st, i, v1)) return -1; changed = 1; break; }
      for (int j = 0; j < N; j++) {
        if (st->val[j]) continue;
        u16 uni = (u16)(t1.cand[j] | t2.cand[j]);
        u16 drop = (u16)(st->cand[j] & ~uni);
        if (drop) { if (!logic_elim(st, j, drop, &changed)) return -1; }
      }
      if (changed || st->dirty_hs) break;
    }
    if (!changed && !st->dirty_hs && probed < max_p) {
      for (int h = 0; h < HOUSES && probed < max_p && !changed; h++) {
        const u8 *hc = house_cell[h];
        u16 pos[16];
        for (int d = 0; d < 16; d++) pos[d] = 0;
        for (int k = 0; k < 16; k++) {
          int c = hc[k]; if (st->val[c]) continue;
          u16 mm = st->cand[c];
          while (mm) { int d = ctz16(mm); mm &= (u16)(mm - 1); pos[d] |= (u16)(1u << k); }
        }
        for (int d = 0; d < 16 && probed < max_p; d++) {
          if (pop16(pos[d]) != 2) continue;
          probed++;
          int c1 = hc[ctz16(pos[d])];
          int c2 = hc[ctz16((u16)(pos[d] & (pos[d] - 1)))];
          u8 v = (u8)(d + 1);
          LogicState t1 = *st;
          int r1 = logic_assign(&t1, c1, v) ? propagate_logic(&t1, 1) : -1;
          if (r1 == -1) { if (!logic_assign(st, c2, v)) return -1; changed = 1; break; }
          LogicState t2 = *st;
          int r2 = logic_assign(&t2, c2, v) ? propagate_logic(&t2, 1) : -1;
          if (r2 == -1) { if (!logic_assign(st, c1, v)) return -1; changed = 1; break; }
          for (int j = 0; j < N; j++) {
            if (st->val[j]) continue;
            u16 uni = (u16)(t1.cand[j] | t2.cand[j]);
            u16 drop = (u16)(st->cand[j] & ~uni);
            if (drop) { if (!logic_elim(st, j, drop, &changed)) return -1; }
          }
          if (changed || st->dirty_hs) break;
        }
      }
    }
    if (changed || st->dirty_hs || st->dirty_lc || st->dirty_pair || st->dirty_trip) continue;
    return 0;
  }
}

static int solve_logic(const u8 *puz, int level, LogicState *out_st) {
  stat_logic_calls++;
  LogicState local;
  LogicState *st = out_st ? out_st : &local;
  for (int i = 0; i < N; i++) { st->cand[i] = ALL; st->val[i] = 0; }
  u64 all_h = (1ULL << HOUSES) - 1ULL;
  st->dirty_hs = all_h;
  st->dirty_lc = all_h;
  st->dirty_pair = all_h;
  st->dirty_trip = all_h;
  st->solved = 0; st->l0_solved = 0; st->l1_solved = 0;
  for (int i = 0; i < N; i++) {
    if (puz[i] && !logic_assign(st, i, puz[i])) return -1;
  }
  return propagate_logic(st, level);
}


static int solve_logic_gated(const u8 *puz, int gate_lvl, LogicState *out_st) {
  LogicState local;
  LogicState *st = out_st ? out_st : &local;
  int r = solve_logic(puz, 2, st);
  if (r == 0 && gate_lvl >= 1 && st->solved >= 155) {
    r = propagate_logic(st, 3);
  }
  if (r == 0 && gate_lvl >= 2 && st->solved >= 180) {
    r = propagate_logic(st, 4);
  }
  return r;
}

static inline int resume_logic_gated(const LogicState *base, int add_cell, u8 v, int gate_lvl, LogicState *out_st) {
  stat_resumes++;
  *out_st = *base;
  out_st->l0_solved = 0;
  out_st->l1_solved = 0;
  if (!logic_assign(out_st, add_cell, v)) return -1;
  int r = propagate_logic(out_st, 2);
  if (r == 0 && gate_lvl >= 1 && out_st->solved >= 155) {
    r = propagate_logic(out_st, 3);
  }
  if (r == 0 && gate_lvl >= 2 && out_st->solved >= 185) {
    r = propagate_logic(out_st, 4);
  }
  return r;
}

static inline int resume_logic(const LogicState *base, int add_cell, u8 v, int level, LogicState *out_st) {
  stat_resumes++;
  *out_st = *base;
  out_st->l0_solved = 0;
  out_st->l1_solved = 0;
  if (!logic_assign(out_st, add_cell, v)) return -1;
  return propagate_logic(out_st, level);
}

// ============================================================
// Random 16x16 Solution Grid Generator (Low-UA4 screened)
// ============================================================
static int gen_assign(GenState *st, int idx, u8 v) {
  u16 bit = (u16)(1u << (v - 1));
  if (!(st->cand[idx] & bit)) return 0;
  if (st->val[idx] == v) return 1;
  st->val[idx] = v;
  st->cand[idx] = bit;
  st->solved++;
  u8 q[256];
  int qh = 0, qt = 0;
  q[qt++] = (u8)idx;
  while (qh < qt) {
    int cur = q[qh++];
    u16 cb = st->cand[cur];
    const u8 *pr = peers[cur];
    for (int k = 0; k < 39; k++) {
      int p = pr[k];
      u16 m = st->cand[p];
      if (!(m & cb)) continue;
      m &= (u16)~cb;
      if (!m) return 0;
      st->cand[p] = m;
      if (!st->val[p] && (m & (u16)(m - 1)) == 0) {
        st->val[p] = (u8)(ctz16(m) + 1);
        st->solved++;
        q[qt++] = (u8)p;
      }
    }
  }
  return 1;
}

static int gen_dfs(int depth) {
  GenState *st = &gen_stack[depth];
  if (st->solved == N) return 1;
  if (++gen_nodes > 50000) return 0;
  int best = -1, best_c = 17;
  for (int i = 0; i < N; i++) {
    if (st->val[i]) continue;
    int pc = pop16(st->cand[i]);
    if (pc < best_c) { best_c = pc; best = i; if (pc <= 2) break; }
  }
  if (best < 0 || best_c == 0) return 0;
  u8 vals[16];
  int nv = 0;
  u16 m = st->cand[best];
  while (m) { vals[nv++] = (u8)(ctz16(m) + 1); m &= (u16)(m - 1); }
  for (int i = nv - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = vals[i]; vals[i] = vals[j]; vals[j] = t;
  }
  for (int k = 0; k < nv; k++) {
    gen_stack[depth + 1] = *st;
    if (gen_assign(&gen_stack[depth + 1], best, vals[k]) && gen_dfs(depth + 1)) return 1;
  }
  return 0;
}

static int fill_random_one(u8 *sol) {
  for (int att = 0; att < 12; att++) {
    GenState *st = &gen_stack[0];
    for (int i = 0; i < N; i++) { st->cand[i] = ALL; st->val[i] = 0; }
    st->solved = 0;
    u8 perm[16];
    for (int i = 0; i < 16; i++) perm[i] = (u8)(i + 1);
    for (int i = 15; i > 0; i--) {
      int j = (int)rng_bounded((u32)(i + 1));
      u8 t = perm[i]; perm[i] = perm[j]; perm[j] = t;
    }
    int ok = 1;
    for (int k = 0; k < 16; k++) if (!gen_assign(st, house_cell[32][k], perm[k])) { ok = 0; break; }
    if (!ok) continue;
    gen_nodes = 0;
    if (gen_dfs(0)) {
      int d = 0;
      while (gen_stack[d].solved < N) d++;
      for (int i = 0; i < N; i++) sol[i] = gen_stack[d].val[i];
      stat_grids++;
      return 1;
    }
  }
  return 0;
}

static int count_ua4(const u8 *sol) {
  int cnt = 0;
  for (int r1 = 0; r1 < 16; r1++) {
    for (int r2 = r1 + 1; r2 < 16; r2++) {
      int same_band = (r1 / 4 == r2 / 4);
      for (int c1 = 0; c1 < 16; c1++) {
        u8 a = sol[r1 * 16 + c1], b = sol[r2 * 16 + c1];
        for (int c2 = c1 + 1; c2 < 16; c2++) {
          if (sol[r1 * 16 + c2] == b && sol[r2 * 16 + c2] == a) {
            if (same_band || (c1 / 4 == c2 / 4)) cnt++;
          }
        }
      }
    }
  }
  return cnt;
}


static int minimize_logic(u8 *puz, int cur_c, int level);

static int sym_gen_dfs(int depth) {
  GenState *st = &gen_stack[depth];
  if (st->solved == N) return 1;
  if (++gen_nodes > 50000) return 0;
  int best = -1, best_c = 17;
  for (int i = 0; i < 128; i++) {
    if (st->val[i]) continue;
    int pc = pop16(st->cand[i]);
    if (pc < best_c) { best_c = pc; best = i; if (pc <= 2) break; }
  }
  if (best < 0 || best_c == 0) return 0;
  u8 vals[16]; int nv = 0; u16 m = st->cand[best];
  while (m) { vals[nv++] = (u8)(ctz16(m) + 1); m &= (u16)(m - 1); }
  for (int i = nv - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = vals[i]; vals[i] = vals[j]; vals[j] = t;
  }
  for (int k = 0; k < nv; k++) {
    gen_stack[depth + 1] = *st;
    u8 v = vals[k], v2 = (u8)(17 - v);
    if (gen_assign(&gen_stack[depth + 1], best, v) &&
        gen_assign(&gen_stack[depth + 1], 255 - best, v2) &&
        sym_gen_dfs(depth + 1)) return 1;
  }
  return 0;
}

static int fill_sym180_one(u8 *sol) {
  for (int att = 0; att < 16; att++) {
    GenState *st = &gen_stack[0];
    for (int i = 0; i < N; i++) { st->cand[i] = ALL; st->val[i] = 0; }
    st->solved = 0;
    u8 perm[16];
    for (int i = 0; i < 16; i++) perm[i] = (u8)(i + 1);
    for (int i = 15; i > 0; i--) {
      int j = (int)rng_bounded((u32)(i + 1));
      u8 t = perm[i]; perm[i] = perm[j]; perm[j] = t;
    }
    int ok = 1;
    for (int k = 0; k < 16; k++) {
      int c = house_cell[32][k];
      if (!gen_assign(st, c, perm[k]) || !gen_assign(st, 255 - c, (u8)(17 - perm[k]))) { ok = 0; break; }
    }
    if (!ok) continue;
    gen_nodes = 0;
    if (sym_gen_dfs(0)) {
      int d = 0;
      while (gen_stack[d].solved < N) d++;
      for (int i = 0; i < N; i++) sol[i] = gen_stack[d].val[i];
      stat_grids++;
      return 1;
    }
  }
  return 0;
}

static int min_sym180(u8 *puz, int cur_c) {
  u8 ord[128]; int nc = 0;
  for (int i = 0; i < 128; i++) if (puz[i]) ord[nc++] = (u8)i;
  for (int i = nc - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = ord[i]; ord[i] = ord[j]; ord[j] = t;
  }
  for (int k = 0; k < nc && !should_stop(); k++) {
    int c = ord[k]; u8 v1 = puz[c], v2 = puz[255 - c];
    puz[c] = 0; puz[255 - c] = 0;
    if (solve_logic(puz, 2, 0) == 1) cur_c -= 2;
    else { puz[c] = v1; puz[255 - c] = v2; }
  }
  return cur_c;
}

// Fast 180-deg symmetric warm-start: digs symmetrically + 18 symmetric {-1 pair, +1 pair} steps,
// then breaks symmetry via minimize_logic!
static int dig_sym180_warmstart(u8 *puz, u8 *sol) {
  for (int i = 0; i < N; i++) puz[i] = sol[i];
  int c = min_sym180(puz, N);
  LogicState sb, tmp;
  for (int step = 0; step < 18 && !should_stop(); step++) {
    u8 cl[128]; int nc = 0;
    for (int i = 0; i < 128; i++) if (puz[i]) cl[nc++] = (u8)i;
    for (int i = nc - 1; i > 0; i--) {
      int j = (int)rng_bounded((u32)(i + 1));
      u8 t = cl[i]; cl[i] = cl[j]; cl[j] = t;
    }
    for (int t = 0; t < nc && t < 6 && !should_stop(); t++) {
      int c1 = cl[t]; u8 v1 = puz[c1], v2 = puz[255 - c1];
      puz[c1] = 0; puz[255 - c1] = 0;
      int r = solve_logic(puz, 2, &sb);
      if (r == 1) { c = min_sym180(puz, c - 2); break; }
      if (r == 0) {
        u8 vd[128], vv[128]; int nv = 0;
        for (int i = 0; i < 128 && nv < 128; i++) {
          if (sb.val[i]) continue;
          u16 cm = sb.cand[i];
          u16 tm = (u16)(cm & (u16)(1u << (sol[i] - 1)));
          if (pop16(cm) <= 3) tm = cm;
          while (tm && nv < 128) {
            int bit = ctz16(tm); tm &= (u16)(tm - 1); u8 v = (u8)(bit + 1);
            if (i == c1 && v == v1) continue;
            tmp = sb; tmp.l0_solved = 0; tmp.l1_solved = 0;
            if (logic_assign(&tmp, i, v) && logic_assign(&tmp, 255 - i, (u8)(17 - v)) && propagate_logic(&tmp, 2) == 1) {
              vd[nv] = (u8)i; vv[nv] = v; nv++;
            }
          }
        }
        if (nv > 0) {
          int pick = (int)rng_bounded((u32)nv);
          int d = vd[pick]; u8 v = vv[pick];
          puz[d] = v; puz[255 - d] = (u8)(17 - v);
          if (v != sol[d]) { solve_logic(puz, 2, &tmp); for (int q = 0; q < N; q++) sol[q] = tmp.val[q]; }
          c = min_sym180(puz, c);
          break;
        }
      }
      puz[c1] = v1; puz[255 - c1] = v2;
    }
  }
  return minimize_logic(puz, c, 2);
}

static int fill_random_screened(u8 *sol, int samples) {
  u8 best_g[N], cur[N];
  int best_u = 999999, have = 0;
  for (int s = 0; s < samples && !should_stop(); s++) {
    if (!fill_random_one(cur)) continue;
    int u = count_ua4(cur);
    if (!have || u < best_u) {
      best_u = u; have = 1;
      for (int i = 0; i < N; i++) best_g[i] = cur[i];
    }
  }
  if (!have) return 0;
  for (int i = 0; i < N; i++) sol[i] = best_g[i];
  return 1;
}

static void mine_2digit_kempe(const u8 *sol) {
  kempe_count = 0;
  u8 pos_d[17][16];
  u8 pos_cnt[17];
  for (int d = 1; d <= 16; d++) pos_cnt[d] = 0;
  for (int i = 0; i < N; i++) { u8 d = sol[i]; pos_d[d][pos_cnt[d]++] = (u8)i; }

  for (int d1 = 1; d1 <= 16 && kempe_count < MAX_KEMPE; d1++) {
    for (int d2 = d1 + 1; d2 <= 16 && kempe_count < MAX_KEMPE; d2++) {
      u8 nodes[32];
      for (int k = 0; k < 16; k++) { nodes[k] = pos_d[d1][k]; nodes[16 + k] = pos_d[d2][k]; }
      u32 vis = 0;
      for (int s = 0; s < 32 && kempe_count < MAX_KEMPE; s++) {
        if (vis & (1u << s)) continue;
        u8 q[32]; int qh = 0, qt = 0;
        q[qt++] = (u8)s; vis |= (1u << s);
        while (qh < qt) {
          int u = q[qh++];
          int cu = nodes[u];
          int ru = cu / 16, colu = cu % 16, bu = (ru / 4) * 4 + (colu / 4);
          int base = (u < 16) ? 16 : 0;
          for (int j = 0; j < 16; j++) {
            int v = base + j;
            if (vis & (1u << v)) continue;
            int cv = nodes[v];
            int rv = cv / 16, colv = cv % 16, bv = (rv / 4) * 4 + (colv / 4);
            if (rv == ru || colv == colu || bv == bu) { vis |= (1u << v); q[qt++] = (u8)v; }
          }
        }
        if (qt >= 4 && qt <= 10) {
          KempeComp *kc = &kempe_list[kempe_count++];
          kc->len = (u8)qt; kc->d1 = (u8)d1; kc->d2 = (u8)d2;
          for (int k = 0; k < qt; k++) kc->cells[k] = nodes[q[k]];
        }
      }
    }
  }
}

// ============================================================
// Publish & Elite Pool (thread-safe in NATIVE_CLI, direct in WASM)
// ============================================================
static void publish(const u8 *puz, const u8 *sol, int clues) {
  if (clues <= 0 || clues >= 256) return;
  if ((u32)clues < local_best_clues) local_best_clues = (u32)clues;
#ifndef __wasm__
  pthread_mutex_lock(&g_pub_mtx);
#endif
  if ((u32)clues < best_clues_value) {
    best_clues_value = (u32)clues;
    for (int i = 0; i < N; i++) { puzzle_out[i] = puz[i]; solution_out[i] = sol[i]; }
    int elapsed = (int)(host_now_ms() - search_start_ms);
    if (elapsed < 0) elapsed = 0;
    host_breakthrough(clues, elapsed);
  }
#ifndef __wasm__
  pthread_mutex_unlock(&g_pub_mtx);
#endif
}

static int puz_hamming(const u8 *a, const u8 *b) {
  int d = 0;
  for (int i = 0; i < N; i++) if (a[i] != b[i]) d++;
  return d;
}

static void elite_add(const u8 *sol, const u8 *puz, int clues) {
  publish(puz, sol, clues);
  for (int i = 0; i < elite_count; i++) {
    if (puz_hamming(elite_pool[i].puz, puz) < 10) {
      if (clues < elite_pool[i].clues) {
        for (int k = 0; k < N; k++) { elite_pool[i].sol[k] = sol[k]; elite_pool[i].puz[k] = puz[k]; }
        elite_pool[i].clues = clues;
      }
      return;
    }
  }
  int slot = -1;
  if (elite_count < ELITE_CAP) {
    slot = elite_count++;
  } else {
    int worst = 0;
    for (int i = 1; i < ELITE_CAP; i++) if (elite_pool[i].clues > elite_pool[worst].clues) worst = i;
    if (clues <= elite_pool[worst].clues) slot = worst;
  }
  if (slot >= 0) {
    for (int i = 0; i < N; i++) { elite_pool[slot].sol[i] = sol[i]; elite_pool[slot].puz[i] = puz[i]; }
    elite_pool[slot].clues = clues;
  }
#ifndef __wasm__
  // Also share top elites across threads!
  if (clues <= (int)best_clues_value + 3) {
    pthread_mutex_lock(&g_pub_mtx);
    int dup = 0;
    for (int i = 0; i < g_shared_elite_count; i++) {
      if (puz_hamming(g_shared_elite[i].puz, puz) < 10) {
        if (clues < g_shared_elite[i].clues) {
          for (int k = 0; k < N; k++) { g_shared_elite[i].sol[k] = sol[k]; g_shared_elite[i].puz[k] = puz[k]; }
          g_shared_elite[i].clues = clues;
        }
        dup = 1; break;
      }
    }
    if (!dup) {
      int gs = -1;
      if (g_shared_elite_count < ELITE_CAP) gs = g_shared_elite_count++;
      else {
        int w = 0;
        for (int i = 1; i < ELITE_CAP; i++) if (g_shared_elite[i].clues > g_shared_elite[w].clues) w = i;
        if (clues <= g_shared_elite[w].clues) gs = w;
      }
      if (gs >= 0) {
        for (int i = 0; i < N; i++) { g_shared_elite[gs].sol[i] = sol[i]; g_shared_elite[gs].puz[i] = puz[i]; }
        g_shared_elite[gs].clues = clues;
      }
    }
    pthread_mutex_unlock(&g_pub_mtx);
  }
#endif
}

// ============================================================
// Logic-Basin Search Operators (v3d)
// ============================================================

// Fast local redundancy check: tests clues sharing a house or digit with newly added cell d.
static int find_local_redundant(u8 *puz, int d, u8 vd, int level) {
  int r = d / 16, col = d % 16, b = (r / 4) * 4 + (col / 4);
  u8 cand[N];
  int nc = 0;
  for (int i = 0; i < N; i++) {
    if (!puz[i] || i == d) continue;
    int ri = i / 16, ci = i % 16, bi = (ri / 4) * 4 + (ci / 4);
    if (ri == r || ci == col || bi == b || puz[i] == vd) cand[nc++] = (u8)i;
  }
  for (int k = 0; k < nc && !should_stop(); k++) {
    int idx = cand[k];
    u8 save = puz[idx];
    puz[idx] = 0;
    int rr = (level == 2) ? solve_logic_gated(puz, 1, 0) : solve_logic(puz, level, 0);
    if (rr == 1) {
      puz[idx] = save;
      return idx;
    }
    puz[idx] = save;
  }
  return -1;
}

static int minimize_logic(u8 *puz, int cur_c, int level) {
  u8 order[N];
  int nc = 0;
  for (int i = 0; i < N; i++) if (puz[i]) order[nc++] = (u8)i;
  for (int i = nc - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = order[i]; order[i] = order[j]; order[j] = t;
  }
  int c = cur_c;
  int use_l3 = (cur_c <= 72) ? 2 : ((cur_c <= 75) ? 1 : 0);
  for (int k = 0; k < nc && !should_stop(); k++) {
    int idx = order[k];
    u8 save = puz[idx];
    puz[idx] = 0;
    int rr = (level == 2) ? solve_logic_gated(puz, use_l3, 0) : solve_logic(puz, level, 0);
    if (rr == 1) c--;
    else puz[idx] = save;
  }
  return c;
}

static int minimize_biased(u8 *puz, const u8 *is_new, int cur_c, int level) {
  u8 old_cl[N], new_cl[N];
  int no = 0, nn = 0;
  for (int i = 0; i < N; i++) {
    if (!puz[i]) continue;
    if (is_new[i]) new_cl[nn++] = (u8)i;
    else old_cl[no++] = (u8)i;
  }
  for (int i = no - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = old_cl[i]; old_cl[i] = old_cl[j]; old_cl[j] = t;
  }
  for (int i = nn - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = new_cl[i]; new_cl[i] = new_cl[j]; new_cl[j] = t;
  }
  int c = cur_c;
  int use_l3 = (cur_c <= 72) ? 2 : ((cur_c <= 76) ? 1 : 0);
  for (int k = 0; k < no && !should_stop(); k++) {
    int idx = old_cl[k];
    u8 save = puz[idx];
    puz[idx] = 0;
    int rr = (level == 2) ? solve_logic_gated(puz, use_l3, 0) : solve_logic(puz, level, 0);
    if (rr == 1) c--;
    else puz[idx] = save;
  }
  for (int k = 0; k < nn && !should_stop(); k++) {
    int idx = new_cl[k];
    u8 save = puz[idx];
    puz[idx] = 0;
    int rr = (level == 2) ? solve_logic_gated(puz, use_l3, 0) : solve_logic(puz, level, 0);
    if (rr == 1) c--;
    else puz[idx] = save;
  }
  return c;
}

static int dig_initial_logic(u8 *puz, const u8 *sol, int drop_digit, int level) {
  for (int i = 0; i < N; i++) puz[i] = (sol[i] == drop_digit) ? 0 : sol[i];
  if (solve_logic(puz, level, 0) != 1) {
    for (int i = 0; i < N; i++) puz[i] = sol[i];
  }
  u8 dp[16];
  for (int d = 0; d < 16; d++) dp[d] = (u8)(d + 1);
  for (int i = 15; i > 0; i--) { int j = (int)rng_bounded((u32)(i + 1)); u8 t = dp[i]; dp[i] = dp[j]; dp[j] = t; }
  int c = clue_total(puz);
  for (int di = 0; di < 16 && !should_stop(); di++) {
    u8 d = dp[di];
    u8 cs[16]; int ncs = 0;
    for (int i = 0; i < N; i++) if (puz[i] == d) cs[ncs++] = (u8)i;
    for (int i = ncs - 1; i > 0; i--) { int j = (int)rng_bounded((u32)(i + 1)); u8 t = cs[i]; cs[i] = cs[j]; cs[j] = t; }
    for (int k = 0; k < ncs && !should_stop(); k++) {
      int idx = cs[k]; puz[idx] = 0;
      if (solve_logic(puz, level, 0) == 1) c--;
      else puz[idx] = d;
    }
  }
  return c;
}

static int construct_bottom_up(u8 *puz, const u8 *sol, int drop_digit, int level) {
  for (int i = 0; i < N; i++) puz[i] = 0;
  LogicState st, tmp;
  for (int i = 0; i < N; i++) { st.cand[i] = ALL; st.val[i] = 0; }
  st.dirty_hs = 0; st.dirty_lc = 0; st.dirty_pair = 0; st.dirty_trip = 0; st.solved = 0; st.l0_solved = 0; st.l1_solved = 0;
  int added = 0;
  while (st.solved < N && added < 140 && !should_stop()) {
    u8 uns[N]; int nu = 0;
    for (int i = 0; i < N; i++) {
      if (!st.val[i] && sol[i] != drop_digit) uns[nu++] = (u8)i;
    }
    if (nu == 0) {
      for (int i = 0; i < N; i++) if (!st.val[i]) uns[nu++] = (u8)i;
    }
    int samp = (nu <= 28) ? nu : 28;
    for (int i = 0; i < samp; i++) {
      int j = i + (int)rng_bounded((u32)(nu - i));
      u8 t = uns[i]; uns[i] = uns[j]; uns[j] = t;
    }
    int best_d = -1, best_sc = -1;
    LogicState best_st;
    for (int i = 0; i < samp; i++) {
      int d = uns[i];
      int rr = resume_logic(&st, d, sol[d], level, &tmp);
      if (rr == 1) { best_d = d; best_st = tmp; break; }
      if (rr == 0) {
        int sc = (int)tmp.solved * 8 + (int)(rng_next() & 7u);
        if (sc > best_sc) { best_sc = sc; best_d = d; best_st = tmp; }
      }
    }
    if (best_d < 0) break;
    puz[best_d] = sol[best_d];
    st = best_st;
    added++;
  }
  if (st.solved != N) return dig_initial_logic(puz, sol, drop_digit, level);
  return minimize_logic(puz, added, level);
}

// Op 1: Supercharged Joint-(P,S) {-1, +1} with Deep Redundancy Sweep + Sparsity Bias!
// Tests up to 10 valid (d, v) replacements for immediate redundancy (100x faster {-2,+1}!).
static int logic_1out1in(u8 *puz, u8 *sol, int cur_c, int level, int max_tries) {
  u8 cl[N];
  int nc = 0;
  int dcnt[17], hcnt[HOUSES];
  for (int d = 0; d <= 16; d++) dcnt[d] = 0;
  for (int h = 0; h < HOUSES; h++) hcnt[h] = 0;
  for (int i = 0; i < N; i++) {
    if (puz[i]) {
      cl[nc++] = (u8)i;
      dcnt[puz[i]]++;
      hcnt[cell_houses[i][0]]++;
      hcnt[cell_houses[i][1]]++;
      hcnt[cell_houses[i][2]]++;
    }
  }
  for (int i = nc - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = cl[i]; cl[i] = cl[j]; cl[j] = t;
  }
  if (rng_next() & 1u) {
    int front = 0;
    for (int i = 0; i < nc; i++) {
      int c = cl[i];
      if (dcnt[puz[c]] == 1 || dcnt[puz[c]] >= 6 || hcnt[cell_houses[c][0]] >= 6 || hcnt[cell_houses[c][1]] >= 6 || hcnt[cell_houses[c][2]] >= 6) {
        u8 t = cl[front]; cl[front] = cl[i]; cl[i] = t; front++;
      }
    }
  }

  LogicState st_base, tmp;
  for (int t = 0; t < nc && t < max_tries && !should_stop(); t++) {
    int c1 = cl[t];
    if (tabu_clock - tabu_stamp[c1] < 10 && (rng_next() & 3u) != 0u) continue;
    u8 v1 = puz[c1];
    puz[c1] = 0;
    int r = (level == 2 && cur_c <= 72) ? solve_logic_gated(puz, 2, &st_base) : solve_logic(puz, level, &st_base);
    if (r == 1) {
      stat_imp_11++;
      int nc2 = minimize_logic(puz, cur_c - 1, level);
      publish(puz, sol, nc2);
      return nc2;
    }
    if (r == 0) {
      u8 valid_d[512];
      u8 valid_v[512];
      u16 valid_hr[512];
      int nv = 0;
      int use_l3 = (cur_c <= 72) ? 2 : ((level >= 3 || cur_c <= 75) ? 1 : 0);
      for (int i = 0; i < N && nv < 512; i++) {
        if (st_base.val[i]) continue;
        u16 cm = st_base.cand[i];
        int pc = pop16(cm);
        // Always test sol[i] if valid; test alternative values v != sol[i] ONLY on tight cells (pc <= 4) when !seed_mode!
        u16 try_mask = (u16)(cm & (u16)(1u << (sol[i] - 1)));
        if (!seed_mode && pc <= ((cur_c <= 71) ? 5 : 4)) try_mask = cm;
        while (try_mask && nv < 512) {
          int bit = ctz16(try_mask);
          try_mask &= (u16)(try_mask - 1);
          u8 v = (u8)(bit + 1);
          if (i == c1 && v == v1) continue;
          if (resume_logic_gated(&st_base, i, v, use_l3, &tmp) == 1) {
            valid_d[nv] = (u8)i;
            valid_v[nv] = v;
            valid_hr[nv] = (u16)(tmp.l0_solved + tmp.l1_solved);
            nv++;
          }
        }
      }
      if (nv > 0) {
        // Score valid replacements using ZERO-COST HEADROOM GRADIENT + tabu + sparsity + grid morph!
        int sc_arr[512];
        int pick_idx = -1, best_sc = -999999;
        for (int k = 0; k < nv; k++) {
          int d = valid_d[k];
          u8 v = valid_v[k];
          int warm = (cur_c <= 72 && ((tabu_clock >> 4) & 1u)) ? 1 : 0;
          int sc = warm ? ((int)(valid_hr[k] >> 3) + (int)(rng_next() & 127u)) : ((int)valid_hr[k] + (int)(rng_next() & 63u));
          if (tabu_clock - tabu_stamp[d] < 24) sc -= 220;
          if (dcnt[v] == 0) sc -= 90;
          else if (dcnt[v] == 1) sc -= 35;
          else if (dcnt[v] >= 6) sc -= 45;
          int minh = hcnt[cell_houses[d][0]];
          if (hcnt[cell_houses[d][1]] < minh) minh = hcnt[cell_houses[d][1]];
          if (hcnt[cell_houses[d][2]] < minh) minh = hcnt[cell_houses[d][2]];
          int maxh = hcnt[cell_houses[d][0]];
          if (hcnt[cell_houses[d][1]] > maxh) maxh = hcnt[cell_houses[d][1]];
          if (hcnt[cell_houses[d][2]] > maxh) maxh = hcnt[cell_houses[d][2]];
          if (minh == 0) sc -= 40;
          if (maxh >= 6) sc -= 35;
          if (!seed_mode && v != sol[d]) sc += 32;
          sc_arr[k] = sc;
          if (sc > best_sc) { best_sc = sc; pick_idx = k; }
        }
        int check_n = (nv <= 12) ? nv : 12;
        u8 used_k[512];
        for (int k = 0; k < nv; k++) used_k[k] = 0;
        for (int k = 0; k < check_n && !should_stop(); k++) {
          int idx = (k == 0) ? pick_idx : -1;
          if (idx < 0) {
            int bs = -999999;
            for (int j = 0; j < nv; j++) if (!used_k[j] && sc_arr[j] > bs) { bs = sc_arr[j]; idx = j; }
          }
          if (idx < 0) break;
          used_k[idx] = 1;
          int d = valid_d[idx];
          u8 v = valid_v[idx];
          puz[d] = v;
          int nc2 = cur_c;
          if (k == 0) {
            nc2 = minimize_logic(puz, cur_c, level);
          } else {
            int red = find_local_redundant(puz, d, v, level);
            if (red >= 0) {
              puz[red] = 0;
              nc2 = minimize_logic(puz, cur_c - 1, level);
            }
          }
          if (nc2 < cur_c) {
            if (v != sol[d]) {
              solve_logic_gated(puz, (cur_c <= 72) ? 2 : 1, &tmp);
              for (int q = 0; q < N; q++) sol[q] = tmp.val[q];
              mine_2digit_kempe(sol);
              stat_morphs++;
            }
            tabu_stamp[c1] = ++tabu_clock;
            tabu_stamp[d] = tabu_clock;
            stat_imp_11++;
            publish(puz, sol, nc2);
            return nc2;
          }
          puz[d] = 0;
        }
        int d = valid_d[pick_idx];
        u8 v = valid_v[pick_idx];
        puz[d] = v;
        if (v != sol[d]) {
          resume_logic_gated(&st_base, d, v, use_l3, &tmp);
          for (int q = 0; q < N; q++) sol[q] = tmp.val[q];
          mine_2digit_kempe(sol);
          stat_morphs++;
        }
        tabu_stamp[c1] = ++tabu_clock;
        tabu_stamp[d] = tabu_clock;
        stat_side_11++;
        return cur_c;
      }
    }
    tabu_stamp[c1] = ++tabu_clock;
    puz[c1] = v1;
  }
  return cur_c;
}


static int op_exact_21(u8 *puz, u8 *sol, int cur_c, int level) {
  for (int d = 0; d < N; d++)
    for (int v = 0; v <= 16; v++) R_cnt[d][v] = 0;
  u8 cl[N]; int nc = 0;
  for (int i = 0; i < N; i++) if (puz[i]) cl[nc++] = (u8)i;
  int gate = (cur_c <= 72) ? 2 : 1;
  LogicState st_c, tmp;
  for (int ci = 0; ci < nc && !should_stop(); ci++) {
    int c = cl[ci]; u8 vc = puz[c]; puz[c] = 0;
    int r = solve_logic_gated(puz, gate, &st_c);
    if (r == 1) {
      int nc2 = minimize_logic(puz, cur_c - 1, level);
      solve_logic_gated(puz, gate, &tmp);
      for (int q = 0; q < N; q++) sol[q] = tmp.val[q];
      mine_2digit_kempe(sol);
      stat_imp_21++;
      publish(puz, sol, nc2);
      return nc2;
    }
    if (r == 0) {
      for (int d = 0; d < N; d++) {
        if (st_c.val[d]) continue;
        u16 cm = st_c.cand[d];
        u16 try_m = (u16)(cm & (u16)(1u << (sol[d] - 1)));
        if (!seed_mode && pop16(cm) <= 4) try_m = cm;
        while (try_m) {
          int bit = ctz16(try_m); try_m &= (u16)(try_m - 1);
          u8 v = (u8)(bit + 1);
          if (d == c && v == vc) continue;
          if (resume_logic_gated(&st_c, d, v, gate, &tmp) == 1) {
            if (R_cnt[d][v] < 12) R_list[d][v][R_cnt[d][v]++] = (u8)c;
          }
        }
      }
    }
    puz[c] = vc;
  }
  for (int d = 0; d < N && !should_stop(); d++) {
    if (puz[d]) continue;
    for (int v = 1; v <= 16; v++) {
      int cnt = R_cnt[d][v];
      if (cnt < 2) continue;
      puz[d] = (u8)v;
      for (int i = 0; i < cnt; i++) {
        int c1 = R_list[d][v][i]; u8 v1 = puz[c1]; puz[c1] = 0;
        for (int j = i + 1; j < cnt; j++) {
          int c2 = R_list[d][v][j]; u8 v2 = puz[c2]; puz[c2] = 0;
          if (solve_logic_gated(puz, gate, &tmp) == 1) {
            int nc2 = minimize_logic(puz, cur_c - 1, level);
            if (v != sol[d]) {
              solve_logic_gated(puz, gate, &tmp);
              for (int q = 0; q < N; q++) sol[q] = tmp.val[q];
              mine_2digit_kempe(sol);
              stat_morphs++;
            }
            tabu_stamp[c1] = ++tabu_clock;
            tabu_stamp[c2] = tabu_clock;
            tabu_stamp[d] = tabu_clock;
            stat_imp_21++;
            publish(puz, sol, nc2);
            return nc2;
          }
          puz[c2] = v2;
        }
        puz[c1] = v1;
      }
      puz[d] = 0;
    }
  }
  return cur_c;
}

// Op 2: Biased-Order Over-Repair (ADD r -> minimize OLD first!) with SA uphill escape!
static int op_over_repair(u8 *puz, u8 *sol, int cur_c, int level, int allow_sideways, int allow_up) {
  u8 work[N], is_new[N];
  for (int i = 0; i < N; i++) { work[i] = puz[i]; is_new[i] = 0; }
  int dcnt[17];
  for (int d = 0; d <= 16; d++) dcnt[d] = 0;
  for (int i = 0; i < N; i++) if (work[i]) dcnt[work[i]]++;

  int mode = (int)rng_bounded(10);
  int added = 0;
  if (mode < 5) {
    int r = 2 + (int)rng_bounded(8);
    u8 empty[N]; int ne = 0;
    for (int i = 0; i < N; i++) if (!work[i] && dcnt[sol[i]] > 0) empty[ne++] = (u8)i;
    if (ne < r) { ne = 0; for (int i = 0; i < N; i++) if (!work[i]) empty[ne++] = (u8)i; }
    for (int k = 0; k < r && ne > 0; k++) {
      int j = (int)rng_bounded((u32)ne);
      int c = empty[j]; empty[j] = empty[--ne];
      work[c] = sol[c]; is_new[c] = 1; added++;
    }
  } else if (mode < 8) {
    // coloin house-fill: add 3..8 empty cells in a random house
    int h = (int)rng_bounded(HOUSES);
    int r = 3 + (int)rng_bounded(6);
    u8 cand[16]; int nc = 0;
    for (int k = 0; k < 16; k++) {
      int c = house_cell[h][k];
      if (!work[c] && dcnt[sol[c]] > 0) cand[nc++] = (u8)c;
    }
    for (int k = 0; k < r && nc > 0; k++) {
      int j = (int)rng_bounded((u32)nc);
      int c = cand[j]; cand[j] = cand[--nc];
      work[c] = sol[c]; is_new[c] = 1; added++;
    }
  } else {
    // T_Shirakawa aligned-digit add
    u8 d = (u8)(1 + rng_bounded(16));
    if (dcnt[d] == 0) d = (u8)(1 + rng_bounded(16));
    int r = 2 + (int)rng_bounded(5);
    u8 cand[16]; int nc = 0;
    for (int i = 0; i < N; i++) if (!work[i] && sol[i] == d) cand[nc++] = (u8)i;
    for (int k = 0; k < r && nc > 0; k++) {
      int j = (int)rng_bounded((u32)nc);
      int c = cand[j]; cand[j] = cand[--nc];
      work[c] = sol[c]; is_new[c] = 1; added++;
    }
  }

  if (added == 0) return cur_c;
  int nc2 = minimize_biased(work, is_new, cur_c + added, level);
  if (nc2 < cur_c) {
    for (int i = 0; i < N; i++) puz[i] = work[i];
    stat_imp_over++;
    publish(puz, sol, nc2);
    return nc2;
  } else if (nc2 == cur_c && allow_sideways) {
    for (int i = 0; i < N; i++) puz[i] = work[i];
    stat_side_over++;
    return nc2;
  } else if (allow_up > 0 && nc2 <= cur_c + allow_up) {
    for (int i = 0; i < N; i++) puz[i] = work[i];
    return nc2;
  }
  return cur_c;
}


// Op 4: Joint-(P,S) Ruin-and-Recreate LNS (destroy m clues -> max-cascade recreate with free S morphing -> biased minimize!)
static int logic_lns_ruin(u8 *puz, u8 *sol, int cur_c, int level, int allow_sideways, int allow_up) {
  u8 work[N], is_new[N];
  for (int i = 0; i < N; i++) { work[i] = puz[i]; is_new[i] = 0; }
  int mode = (int)rng_bounded(3);
  int removed = 0;
  if (mode == 0) {
    // Destroy 5..12 random clues
    int k = 5 + (int)rng_bounded(8);
    if (k > cur_c / 4) k = cur_c / 4;
    u8 cl[N]; int nc = 0;
    for (int i = 0; i < N; i++) if (work[i]) cl[nc++] = (u8)i;
    for (int i = 0; i < k && nc > 0; i++) {
      int j = (int)rng_bounded((u32)nc);
      work[cl[j]] = 0; cl[j] = cl[--nc]; removed++;
    }
  } else if (mode == 1) {
    // Destroy all clues in 1 or 2 random houses (box/row/col) -> forces sparse/empty houses!
    int nh = 1 + (int)rng_bounded(2);
    for (int t = 0; t < nh; t++) {
      int h = (int)rng_bounded(HOUSES);
      for (int k = 0; k < 16; k++) {
        int c = house_cell[h][k];
        if (work[c]) { work[c] = 0; removed++; }
      }
    }
  } else {
    // Destroy all clues of 1 random digit
    u8 d = (u8)(1 + rng_bounded(16));
    for (int i = 0; i < N; i++) if (work[i] == d) { work[i] = 0; removed++; }
  }
  if (removed < 2) return cur_c;

  LogicState st, tmp;
  int r = solve_logic(work, level, &st);
  int added = 0, max_add = removed + 3;
  while (r == 0 && added < max_add && !should_stop()) {
    u8 uns[N]; int nu = 0;
    for (int i = 0; i < N; i++) if (!st.val[i]) uns[nu++] = (u8)i;
    if (nu == 0) break;
    int samp = (nu <= 32) ? nu : 32;
    for (int i = 0; i < samp; i++) {
      int j = i + (int)rng_bounded((u32)(nu - i));
      u8 t = uns[i]; uns[i] = uns[j]; uns[j] = t;
    }
    int bd = -1, bsc = -1; u8 bv = 0; LogicState bst;
    for (int i = 0; i < samp; i++) {
      int d = uns[i];
      u16 cm = st.cand[d];
      if (!cm) continue;
      u8 v = sol[d];
      if (!(cm & (u16)(1u << (v - 1))) || (!seed_mode && (rng_next() & 1u))) {
        int pc = pop16(cm);
        int pick = (int)rng_bounded((u32)pc);
        u16 cm2 = cm;
        while (pick-- > 0) cm2 &= (u16)(cm2 - 1);
        v = (u8)(ctz16(cm2) + 1);
      }
      int rr = resume_logic(&st, d, v, level, &tmp);
      if (rr == 1) { bd = d; bv = v; bst = tmp; break; }
      if (rr == 0) {
        int sc = (int)tmp.solved * 8 + (int)(rng_next() & 7u);
        if (sc > bsc) { bsc = sc; bd = d; bv = v; bst = tmp; }
      }
    }
    if (bd < 0) break;
    work[bd] = bv; is_new[bd] = 1; st = bst; added++;
    if (st.solved == N) { r = 1; break; }
  }
  if (r == 1) {
    int nc2 = minimize_biased(work, is_new, cur_c - removed + added, level);
    if (nc2 < cur_c) {
      for (int i = 0; i < N; i++) { puz[i] = work[i]; sol[i] = st.val[i]; }
      mine_2digit_kempe(sol);
      stat_imp_lns++;
      publish(puz, sol, nc2);
      return nc2;
    } else if (nc2 == cur_c && allow_sideways) {
      for (int i = 0; i < N; i++) { puz[i] = work[i]; sol[i] = st.val[i]; }
      mine_2digit_kempe(sol);
      stat_side_over++;
      return nc2;
    } else if (allow_up > 0 && nc2 <= cur_c + allow_up) {
      for (int i = 0; i < N; i++) { puz[i] = work[i]; sol[i] = st.val[i]; }
      mine_2digit_kempe(sol);
      return nc2;
    }
  }
  return cur_c;
}


// Reheat-and-Quench Basin Hopper: climbs +2..+4 clues, runs fast sideways {-1,+1} rewiring steps,
// then quenches back down with biased old-first minimize!
static int op_reheat_quench(u8 *puz, u8 *sol, int cur_c, int level, int reheat_k) {
  u8 work[N], wsol[N], is_new[N];
  for (int i = 0; i < N; i++) { work[i] = puz[i]; wsol[i] = sol[i]; is_new[i] = 0; }
  int dcnt[17];
  for (int d = 0; d <= 16; d++) dcnt[d] = 0;
  for (int i = 0; i < N; i++) if (work[i]) dcnt[work[i]]++;

  // Step 1: Add reheat_k new clues (preferring existing digits with count <= 4)
  u8 empty[N]; int ne = 0;
  for (int i = 0; i < N; i++) if (!work[i] && dcnt[wsol[i]] > 0 && dcnt[wsol[i]] <= 4) empty[ne++] = (u8)i;
  if (ne < reheat_k) { ne = 0; for (int i = 0; i < N; i++) if (!work[i]) empty[ne++] = (u8)i; }
  int added = 0;
  for (int k = 0; k < reheat_k && ne > 0; k++) {
    int j = (int)rng_bounded((u32)ne);
    int c = empty[j]; empty[j] = empty[--ne];
    work[c] = wsol[c]; is_new[c] = 1; added++;
  }
  int wc = cur_c + added;

  // Step 2: Biased drop of OLD clues first (shifts skeleton!)
  wc = minimize_biased(work, is_new, wc, level);

  // Step 3: Run 10 fast {-1,+1} plateau/descent steps on the rewired puzzle!
  for (int s = 0; s < 10 && !should_stop(); s++) {
    wc = logic_1out1in(work, wsol, wc, level, 8);
  }
  // Accept if <= cur_c (or strictly better -> breakthrough!)
  if (wc <= cur_c) {
    for (int i = 0; i < N; i++) { puz[i] = work[i]; sol[i] = wsol[i]; }
    mine_2digit_kempe(sol);
    if (wc < cur_c) {
      stat_imp_over++;
      publish(puz, sol, wc);
    } else {
      stat_side_over++;
    }
    return wc;
  }
  return cur_c;
}

static int royle_swap_logic(u8 *sol, u8 *puz, int cur_c, int level) {
  if (kempe_count == 0) return cur_c;
  for (int att = 0; att < 12 && !should_stop(); att++) {
    KempeComp *kc = &kempe_list[rng_bounded((u32)kempe_count)];
    int hit = 0;
    for (int k = 0; k < kc->len; k++) if (puz[kc->cells[k]]) hit++;
    if (hit == 0 || hit > 2) continue;

    u8 nsol[N], npuz[N];
    for (int i = 0; i < N; i++) { nsol[i] = sol[i]; npuz[i] = puz[i]; }
    for (int k = 0; k < kc->len; k++) {
      int c = kc->cells[k];
      u8 nv = (nsol[c] == kc->d1) ? kc->d2 : kc->d1;
      nsol[c] = nv;
      if (npuz[c]) npuz[c] = nv;
    }
    if (solve_logic(npuz, level, 0) == 1) {
      for (int i = 0; i < N; i++) { sol[i] = nsol[i]; puz[i] = npuz[i]; }
      mine_2digit_kempe(sol);
      stat_morphs++;
      int nc2 = minimize_logic(puz, cur_c, level);
      publish(puz, sol, nc2);
      return nc2;
    }
  }
  return cur_c;
}

// ============================================================
// WASM ABI Exports
// ============================================================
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
void set_seed_mode(int mode) { seed_mode = mode; seed_puzzle_done = 0; }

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
#ifdef __wasm__
  best_clues_value = 257;
#endif
  local_best_clues = 257;
  stop_cache = 0;
  stop_checks = 0;
  elite_count = 0;
  tabu_clock = 1;
  for (int i = 0; i < N; i++) tabu_stamp[i] = 0;
  search_start_ms = host_now_ms();

  u8 sol[N], puz[N];
  int have_seeded = 0, seeded_c = 256;

  if (seed_mode == 2 && !seed_puzzle_done) {
    seed_puzzle_done = 1;
    int ok = 1;
    for (int i = 0; i < N; i++) {
      if (seed_solution[i] < 1 || seed_solution[i] > 16) ok = 0;
      sol[i] = seed_solution[i];
      puz[i] = (seed_puzzle[i] >= 1 && seed_puzzle[i] <= 16) ? seed_puzzle[i] : 0;
    }
    if (ok && grid_ok(sol)) {
      int sc = clue_total(puz);
      if (sc > 0 && solve_logic(puz, 3, 0) == 1) {
        mine_2digit_kempe(sol);
        seeded_c = minimize_logic(puz, sc, 3);
        publish(puz, sol, seeded_c);
        elite_add(sol, puz, seeded_c);
        have_seeded = 1;
      }
    }
  }

  int outer = 0;
  while (!should_stop()) {
    outer++;
    int c = 256;
    if (have_seeded) {
      have_seeded = 0;
      c = seeded_c;
      mine_2digit_kempe(sol);
    } else if (seed_mode != 0) {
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
        int dd = 1 + (int)rng_bounded(16);
        c = (outer & 1) ? construct_bottom_up(puz, sol, dd, 2) : dig_initial_logic(puz, sol, dd, 2);
        elite_add(sol, puz, c);
      }
    #ifndef __wasm__
    } else if ((elite_count >= 2 || (g_shared_elite_count > 0 && tid > 1)) && ((tid == 1) ? (outer % 3 != 1) : (outer % 8 != 1))) {
#else
    } else if (elite_count >= 2 && (outer % 5 != 1)) {
#endif
      // Intensify from best elite (or top shared elite in native multi-core!)
      int loaded_shared = 0;
#ifndef __wasm__
      if ((tid > 1) || ((outer & 1) == 0)) {
        pthread_mutex_lock(&g_pub_mtx);
        if (g_shared_elite_count > 0) {
          // 3-way tournament strongly biased toward the lowest-clue shared elites!
          int p1 = (int)rng_bounded((u32)g_shared_elite_count);
          int p2 = (int)rng_bounded((u32)g_shared_elite_count);
          int p3 = (int)rng_bounded((u32)g_shared_elite_count);
          if (g_shared_elite[p2].clues < g_shared_elite[p1].clues) p1 = p2;
          if (g_shared_elite[p3].clues < g_shared_elite[p1].clues) p1 = p3;
          for (int i = 0; i < N; i++) { sol[i] = g_shared_elite[p1].sol[i]; puz[i] = g_shared_elite[p1].puz[i]; }
          c = g_shared_elite[p1].clues;
          loaded_shared = 1;
        }
        pthread_mutex_unlock(&g_pub_mtx);
      }
#endif
      if (!loaded_shared) {
        int pick = (int)rng_bounded((u32)elite_count);
        int pick2 = (int)rng_bounded((u32)elite_count);
        if (elite_pool[pick2].clues < elite_pool[pick].clues) pick = pick2;
        for (int i = 0; i < N; i++) { sol[i] = elite_pool[pick].sol[i]; puz[i] = elite_pool[pick].puz[i]; }
        c = elite_pool[pick].clues;
      }
      mine_2digit_kempe(sol);
      if ((outer & 1) == 0) c = royle_swap_logic(sol, puz, c, 2);
    } else {
      if ((outer % 4) == 0 && fill_sym180_one(sol)) {
        mine_2digit_kempe(sol);
        c = dig_sym180_warmstart(puz, sol);
        mine_2digit_kempe(sol);
      } else {
        if (!fill_random_screened(sol, 4)) break;
        mine_2digit_kempe(sol);
        int dd = 1 + (int)rng_bounded(16);
        c = (outer & 1) ? construct_bottom_up(puz, sol, dd, 2) : dig_initial_logic(puz, sol, dd, 2);
      }
      elite_add(sol, puz, c);
    }

    int stall = 0;
    int local_best = c;
    for (int it = 0; it < 3500 && !should_stop(); it++) {
      int max_stall = (local_best <= 69) ? 320 : ((local_best <= 71) ? 200 : 100);
      if (stall >= max_stall) break;
      // Main inner loop uses fast Level-2 + 2-stage gated Level-3 (only when solved >= 160)!
      int lvl = 2;
      int nc = c;
      int phase = it % 6;
      if (phase == 0 || phase == 2 || phase == 4) {
        nc = logic_1out1in(puz, sol, c, lvl, 12);
      } else if (phase == 1) {
        int allow_up = (stall >= 20 && (it % 12 == 1) && c <= local_best + 1) ? 1 : 0;
        nc = op_over_repair(puz, sol, c, lvl, 1, allow_up);
      } else if (phase == 3) {
        nc = logic_lns_ruin(puz, sol, c, lvl, 1, (stall >= 35 && c <= local_best + 1) ? 2 : 0);
      } else {
        // Reheat-and-Quench Basin Hopper (+2..+4 clues -> rewire -> quench!)
        int rk = 2 + (int)rng_bounded(3);
        nc = op_reheat_quench(puz, sol, c, lvl, rk);
      }

      // Zero-overhead stall-triggered Exact R[d,v] {-2,+1} + Deep L5 Bivalue/Bilocal Nishio polish!
      if (nc <= 71 && stall > 0 && (stall % ((nc <= 68) ? 15 : 25) == 0) && !should_stop()) {
        int pc = op_exact_21(puz, sol, nc, lvl);
        if (pc < nc) nc = pc;
        int pc2 = minimize_logic(puz, nc, 5);
        if (pc2 < nc) {
          nc = pc2;
          publish(puz, sol, nc);
        }
      }

      if (nc < local_best) {
        local_best = nc;
        stall = 0;
        elite_add(sol, puz, nc);
      } else {
        stall++;
      }
      c = nc;

      if (!seed_mode && stall > 0 && (stall % 30 == 0)) {
        int rc = royle_swap_logic(sol, puz, c, lvl);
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

static double host_now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec * 1000.0 + ts.tv_nsec * 1e-6;
}
static int host_should_stop(void) {
  return (host_now_ms() - cli_t0) >= cli_limit_ms ? 1 : 0;
}
static void host_breakthrough(int clues, int elapsed_ms) {
  printf("  [t=%7.2fs] NEW BEST: %d clues (logic=%llu, resumes=%llu, imp11=%llu, imp21=%llu, impOver=%llu, impLNS=%llu, morphs=%llu)\n",
         elapsed_ms / 1000.0, clues,
         (unsigned long long)stat_logic_calls, (unsigned long long)stat_resumes,
         (unsigned long long)stat_imp_11, (unsigned long long)stat_imp_21,
         (unsigned long long)stat_imp_over, (unsigned long long)stat_imp_lns,
         (unsigned long long)stat_morphs);
  fflush(stdout);
}

typedef struct {
  u32 seed;
  u32 tid;
  u64 logic_calls;
  u64 resumes;
  u64 imp11, imp21, impOver, impLNS, morphs, grids;
} WorkerArg;

static void *worker_main(void *arg) {
  WorkerArg *wa = (WorkerArg *)arg;
  run_search(wa->seed, 0x9e3779b9u, wa->tid);
  wa->logic_calls = stat_logic_calls;
  wa->resumes = stat_resumes;
  wa->imp11 = stat_imp_11;
  wa->imp21 = stat_imp_21;
  wa->impOver = stat_imp_over;
  wa->impLNS = stat_imp_lns;
  wa->morphs = stat_morphs;
  wa->grids = stat_grids;
  return NULL;
}

int main(int argc, char **argv) {
  setbuf(stdout, NULL);
  double secs = (argc >= 2) ? atof(argv[1]) : 30.0;
  u32 seed = (argc >= 3) ? (u32)atoi(argv[2]) : 42;
  int nthreads = (argc >= 4) ? atoi(argv[3]) : 1;
  if (nthreads < 1) nthreads = 1;
  if (nthreads > 32) nthreads = 32;
  cli_limit_ms = secs * 1000.0;
  cli_t0 = host_now_ms();
  init_geometry();
  best_clues_value = 257;
  g_shared_elite_count = 0;

  if (argc >= 7 && strcmp(argv[4], "--free-seed") == 0 && strlen(argv[5]) == 256 && strlen(argv[6]) == 256) {
    set_seed_mode(0);
    u8 fp[N], fs[N];
    int fc = 0;
    for (int i = 0; i < N; i++) {
      char cp = argv[5][i], cs = argv[6][i];
      fp[i] = (cp >= '1' && cp <= '9') ? (u8)(cp - '0') : (cp >= 'A' && cp <= 'G' ? (u8)(cp - 'A' + 10) : 0);
      fs[i] = (cs >= '1' && cs <= '9') ? (u8)(cs - '0') : (cs >= 'A' && cs <= 'G' ? (u8)(cs - 'A' + 10) : 0);
      if (fp[i]) fc++;
    }
    best_clues_value = (u32)fc;
    for (int i = 0; i < N; i++) { puzzle_out[i] = fp[i]; solution_out[i] = fs[i]; g_shared_elite[0].puz[i] = fp[i]; g_shared_elite[0].sol[i] = fs[i]; }
    g_shared_elite[0].clues = fc;
    g_shared_elite_count = 1;
    printf("Loaded FREE-MORPH warm-start seed: %d clues\n", fc);
  } else if (argc >= 6 && strlen(argv[4]) == 256 && strlen(argv[5]) == 256) {
    set_seed_mode(2);
    for (int i = 0; i < N; i++) {
      char cp = argv[4][i], cs = argv[5][i];
      seed_puzzle[i] = (cp >= '1' && cp <= '9') ? (u8)(cp - '0') : (cp >= 'A' && cp <= 'G' ? (u8)(cp - 'A' + 10) : 0);
      seed_solution[i] = (cs >= '1' && cs <= '9') ? (u8)(cs - '0') : (cs >= 'A' && cs <= 'G' ? (u8)(cs - 'A' + 10) : 0);
    }
  } else {
    set_seed_mode(0);
  }

  printf("=== search_classic16_v3 (%d threads, %.0fs, seed=%u) ===\n", nthreads, secs, seed);
  pthread_t th[32];
  WorkerArg wa[32];
  for (int i = 0; i < nthreads; i++) {
    memset(&wa[i], 0, sizeof(wa[i]));
    wa[i].seed = seed + (u32)(i * 1009);
    wa[i].tid = (u32)(i + 1);
    if (nthreads == 1) worker_main(&wa[0]);
    else pthread_create(&th[i], NULL, worker_main, &wa[i]);
  }
  if (nthreads > 1) {
    for (int i = 0; i < nthreads; i++) pthread_join(th[i], NULL);
  }

  u64 tot_l = 0, tot_r = 0, t11 = 0, t21 = 0, tov = 0, tlns = 0, tm = 0, tg = 0;
  for (int i = 0; i < nthreads; i++) {
    tot_l += wa[i].logic_calls; tot_r += wa[i].resumes;
    t11 += wa[i].imp11; t21 += wa[i].imp21; tov += wa[i].impOver;
    tlns += wa[i].impLNS; tm += wa[i].morphs; tg += wa[i].grids;
  }
  double dt = (host_now_ms() - cli_t0) / 1000.0;
  printf("DONE %.2fs | best=%u clues | grids=%llu | logic=%llu (%.0f/s) | resumes=%llu (%.0f/s) | imp11=%llu imp21=%llu impOver=%llu impLNS=%llu morphs=%llu\n",
         dt, best_clues_value, (unsigned long long)tg,
         (unsigned long long)tot_l, tot_l / (dt + 1e-9),
         (unsigned long long)tot_r, tot_r / (dt + 1e-9),
         (unsigned long long)t11, (unsigned long long)t21, (unsigned long long)tov,
         (unsigned long long)tlns, (unsigned long long)tm);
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
