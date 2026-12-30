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
#define ELITE_CAP 32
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
static int search_started = 0;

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

// ============================================================
// v4 Configuration & ExactL2 / LAHC State
// ============================================================
static int cfg_gate_all = 1;
static int cfg_exact_budget = 64;
static int cfg_exact_thresh = 71;
static int cfg_exact_min_sol = 140;
static int cfg_lahc_len = 40;
static int cfg_drop_digit = 1;
static int cfg_morph_hop = 1;
static int cfg_islands = 1;
static int cfg_ton_ep = 60;
static int cfg_t64 = 1;
static int cfg_ua_samples = 8;
static int cfg_hybrid_ton = 1;
static int cfg_nthreads = 1;
#ifndef __wasm__
static const char *cfg_save_best = NULL;
#endif

static TLS LogicState exact_stk[24];
static TLS u64 stat_exact_calls = 0;
static TLS u64 stat_exact_rescues = 0;
static TLS u64 stat_exact_timeouts = 0;
static TLS u64 stat_imp_drop = 0;
static TLS u64 stat_imp_mhop = 0;
static TLS u64 stat_side_drop = 0;
static TLS u64 stat_imp_ep = 0;
static TLS u64 stat_ep_gens = 0;

#define EP_POP 24
typedef struct {
  u8 puz[N];
  u32 fit;
  u16 solved;
} EpIndiv;
static TLS EpIndiv ep_pop[EP_POP];
static TLS u8 cur_tmpl[N];
static const u8 T64_PAIR[3][2] = { {0x3, 0xC}, {0x5, 0xA}, {0x9, 0x6} };
static const u8 T64_SIX[6] = { 0x3, 0x5, 0x6, 0x9, 0xA, 0xC };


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
  int min_ham = cfg_hybrid_ton ? 20 : 10;
  for (int i = 0; i < elite_count; i++) {
    if (puz_hamming(elite_pool[i].puz, puz) < min_ham) {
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
  if (clues <= (int)best_clues_value + (cfg_hybrid_ton ? 4 : 3)) {
    pthread_mutex_lock(&g_pub_mtx);
    int dup = 0;
    int g_min_ham = cfg_hybrid_ton ? 20 : 10;
    for (int i = 0; i < g_shared_elite_count; i++) {
      if (puz_hamming(g_shared_elite[i].puz, puz) < g_min_ham) {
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

// ============================================================
// Bounded ExactL2 Uniqueness Fallback (WASM-safe static stack)
// ============================================================
typedef struct {
  int found;
  int nodes;
  int budget;
  int aborted;
  const u8 *bias_sol;
  u8 sol_out[N];
} ExactCtx;

static void exact_dfs(int dep, ExactCtx *ctx) {
  if (ctx->found >= 2 || ctx->aborted) return;
  LogicState *st = &exact_stk[dep];
  int r = propagate_logic(st, 2);
  if (r == -1) return;
  if (r == 1) {
    if (ctx->found == 0) {
      for (int i = 0; i < N; i++) ctx->sol_out[i] = st->val[i];
    }
    ctx->found++;
    return;
  }
  if (dep >= 20) { ctx->aborted = 1; return; }
  int best = -1, bn = 17;
  for (int i = 0; i < N; i++) {
    if (!st->val[i]) {
      int pc = pop16(st->cand[i]);
      if (pc < bn) { bn = pc; best = i; if (pc == 2) break; }
    }
  }
  if (best < 0) return;

  u16 m = st->cand[best];
  u8 order[16]; int no = 0;
  u8 bv = (ctx->bias_sol) ? ctx->bias_sol[best] : 0;
  while (m) {
    u16 b = (u16)(m & -m); m &= (u16)(m - 1);
    u8 d = (u8)(ctz16(b) + 1);
    if (d != bv) order[no++] = d;
  }
  if (bv && (st->cand[best] & (1u << (bv - 1)))) order[no++] = bv;

  for (int k = 0; k < no; k++) {
    if (ctx->found >= 2 || ctx->aborted) return;
    if (ctx->nodes >= ctx->budget) { ctx->aborted = 1; return; }
    ctx->nodes++;
    exact_stk[dep + 1] = *st;
    if (logic_assign(&exact_stk[dep + 1], best, order[k])) {
      exact_dfs(dep + 1, ctx);
    }
  }
}

// Returns: 1 = PROVEN UNIQUE (sol_out filled), 0 = MULTIPLE, -1 = UNSAT, -2 = BUDGET/DEPTH EXCEEDED
static int solve_exact_from_state(const LogicState *base, int budget, const u8 *bias_sol, u8 *sol_out) {
  if (budget <= 0) return -2;
  stat_exact_calls++;
  ExactCtx ctx;
  ctx.found = 0;
  ctx.nodes = 0;
  ctx.budget = budget;
  ctx.aborted = 0;
  ctx.bias_sol = bias_sol;
  exact_stk[0] = *base;
  exact_dfs(0, &ctx);
  if (ctx.found >= 2) return 0;
  if (ctx.aborted) { stat_exact_timeouts++; return -2; }
  if (ctx.found == 1) {
    stat_exact_rescues++;
    if (sol_out) { for (int i = 0; i < N; i++) sol_out[i] = ctx.sol_out[i]; }
    return 1;
  }
  return -1;
}

static inline int gate_for_clues(int cur_c) {
  if (!cfg_gate_all) return 0;
  if (cur_c <= 71) return 2;
  if (cur_c <= 75) return 1;
  return 0;
}

// Unified solver: logic (gated when cfg_gate_all) + optional bounded ExactL2 fallback when cur_c <= cfg_exact_thresh
static int solve_v4(const u8 *puz, int cur_c, const u8 *bias_sol, LogicState *out_st, u8 *out_sol, int exact_mult) {
  LogicState local;
  LogicState *st = out_st ? out_st : &local;
  int gate = gate_for_clues(cur_c);
  int r = (gate > 0) ? solve_logic_gated(puz, gate, st) : solve_logic(puz, 2, st);
  if (r == 1) {
    if (out_sol) { for (int i = 0; i < N; i++) out_sol[i] = st->val[i]; }
    return 1;
  }
  if (r == 0 && cfg_exact_budget > 0 && exact_mult > 0 && cur_c <= cfg_exact_thresh && st->solved >= cfg_exact_min_sol) {
    int re = solve_exact_from_state(st, cfg_exact_budget * exact_mult, bias_sol, out_sol);
    if (re == 1) return 1;
    if (re == -1) return -1;
  }
  return r;
}

static int resume_v4(const LogicState *base, int add_cell, u8 v, int cur_c, const u8 *bias_sol, LogicState *out_st, u8 *out_sol, int exact_mult) {
  int gate = gate_for_clues(cur_c);
  int r = resume_logic_gated(base, add_cell, v, gate, out_st);
  if (r == 1) {
    if (out_sol) { for (int i = 0; i < N; i++) out_sol[i] = out_st->val[i]; }
    return 1;
  }
  if (r == 0 && cfg_exact_budget > 0 && exact_mult > 0 && cur_c <= cfg_exact_thresh && out_st->solved >= cfg_exact_min_sol + 30) {
    int b = (cfg_exact_budget * exact_mult) >> 1;
    if (b < 16) b = 16;
    int re = solve_exact_from_state(out_st, b, bias_sol, out_sol);
    if (re == 1) return 1;
    if (re == -1) return -1;
  }
  return r;
}

// ============================================================
// Composite Energy for LAHC & Digit-Dropping Objective
// ============================================================
static int calc_energy(const u8 *puz, int clues, int headroom) {
  if (!cfg_drop_digit) {
    return clues * 1000 - (headroom >> 2);
  }
  int dcnt[17];
  for (int d = 0; d <= 16; d++) dcnt[d] = 0;
  for (int i = 0; i < N; i++) if (puz[i]) dcnt[puz[i]]++;
  int nz = 0, d1 = 0, sum_sq = 0;
  for (int d = 1; d <= 16; d++) {
    if (dcnt[d] > 0) nz++;
    if (dcnt[d] == 1) d1++;
    sum_sq += dcnt[d] * dcnt[d];
  }
  // Primary: clues * 1000; Secondary (bounded within +/-400):
  // Reward fewer distinct digits (0-clue digit!), skewed distribution (higher sum_sq), 1-clue target, and headroom.
  return clues * 1000 + nz * 45 - (sum_sq >> 1) - d1 * 12 - (headroom >> 2);
}

static int eval_headroom(const u8 *puz, int cur_c) {
  LogicState st;
  int r = solve_v4(puz, cur_c, 0, &st, 0, 0);
  return (r == 1) ? (int)(st.l0_solved + st.l1_solved) : (int)st.solved;
}

// ============================================================
// Logic + Exact-Fallback Search Operators (v4)
// ============================================================

static int find_local_redundant(u8 *puz, const u8 *sol, int d, u8 vd, int cur_c) {
  int r = d / 16, col = d % 16, b = (r / 4) * 4 + (col / 4);
  u8 cand[N]; int nc = 0;
  for (int i = 0; i < N; i++) {
    if (!puz[i] || i == d) continue;
    int ri = i / 16, ci = i % 16, bi = (ri / 4) * 4 + (ci / 4);
    if (ri == r || ci == col || bi == b || puz[i] == vd) cand[nc++] = (u8)i;
  }
  for (int i = nc - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = cand[i]; cand[i] = cand[j]; cand[j] = t;
  }
  for (int k = 0; k < nc && !should_stop(); k++) {
    int c = cand[k]; u8 v = puz[c]; puz[c] = 0;
    if (solve_v4(puz, cur_c - 1, sol, 0, 0, 1) == 1) { puz[c] = v; return c; }
    puz[c] = v;
  }
  return -1;
}

static int minimize_logic(u8 *puz, int cur_c, int level) {
  // Kept for compatibility with dig_sym180_warmstart / v3 callers (uses level directly or gated if cfg_gate_all)
  u8 cl[N]; int nc = 0;
  for (int i = 0; i < N; i++) if (puz[i]) cl[nc++] = (u8)i;
  for (int i = nc - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = cl[i]; cl[i] = cl[j]; cl[j] = t;
  }
  for (int k = 0; k < nc && !should_stop(); k++) {
    int c = cl[k]; u8 v = puz[c]; puz[c] = 0;
    int ok = (level >= 4) ? (solve_logic(puz, level, 0) == 1) : (solve_v4(puz, cur_c - 1, 0, 0, 0, 1) == 1);
    if (ok) cur_c--;
    else puz[c] = v;
  }
  return cur_c;
}

static int minimize_v4(u8 *puz, const u8 *sol, int cur_c, int exact_mult) {
  u8 cl[N]; int nc = 0;
  int dcnt[17]; for (int d = 0; d <= 16; d++) dcnt[d] = 0;
  for (int i = 0; i < N; i++) if (puz[i]) { cl[nc++] = (u8)i; dcnt[puz[i]]++; }
  for (int i = nc - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = cl[i]; cl[i] = cl[j]; cl[j] = t;
  }
  // If drop_digit enabled, try dropping 1-clue digits first!
  if (cfg_drop_digit) {
    int front = 0;
    for (int i = 0; i < nc; i++) {
      if (dcnt[puz[cl[i]]] == 1) { u8 t = cl[front]; cl[front] = cl[i]; cl[i] = t; front++; }
    }
  }
  for (int k = 0; k < nc && !should_stop(); k++) {
    int c = cl[k]; u8 v = puz[c]; puz[c] = 0;
    if (solve_v4(puz, cur_c - 1, sol, 0, 0, exact_mult) == 1) cur_c--;
    else puz[c] = v;
  }
  return cur_c;
}

static int minimize_biased_v4(u8 *puz, const u8 *is_new, const u8 *sol, int cur_c, int exact_mult) {
  u8 old_cl[N], new_cl[N]; int no = 0, nn = 0;
  int dcnt[17]; for (int d = 0; d <= 16; d++) dcnt[d] = 0;
  for (int i = 0; i < N; i++) {
    if (puz[i]) {
      dcnt[puz[i]]++;
      if (is_new[i]) new_cl[nn++] = (u8)i;
      else old_cl[no++] = (u8)i;
    }
  }
  for (int i = no - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = old_cl[i]; old_cl[i] = old_cl[j]; old_cl[j] = t;
  }
  if (cfg_drop_digit) {
    int front = 0;
    for (int i = 0; i < no; i++) {
      if (dcnt[puz[old_cl[i]]] <= 2) { u8 t = old_cl[front]; old_cl[front] = old_cl[i]; old_cl[i] = t; front++; }
    }
  }
  for (int i = nn - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = new_cl[i]; new_cl[i] = new_cl[j]; new_cl[j] = t;
  }
  for (int k = 0; k < no && !should_stop(); k++) {
    int c = old_cl[k]; u8 v = puz[c]; puz[c] = 0;
    if (solve_v4(puz, cur_c - 1, sol, 0, 0, exact_mult) == 1) cur_c--;
    else puz[c] = v;
  }
  for (int k = 0; k < nn && !should_stop(); k++) {
    int c = new_cl[k]; u8 v = puz[c]; puz[c] = 0;
    if (solve_v4(puz, cur_c - 1, sol, 0, 0, exact_mult) == 1) cur_c--;
    else puz[c] = v;
  }
  return cur_c;
}

// Digit-by-digit initial dig (from v3, proven -5.1 clues better!)
static int dig_initial_logic(u8 *puz, const u8 *sol, int drop_digit, int level) {
  for (int i = 0; i < N; i++) puz[i] = sol[i];
  int cur_c = N;
  u8 dord[16];
  for (int i = 0; i < 16; i++) dord[i] = (u8)(i + 1);
  for (int i = 15; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = dord[i]; dord[i] = dord[j]; dord[j] = t;
  }
  if (drop_digit >= 1 && drop_digit <= 16) {
    for (int i = 0; i < 16; i++) if (dord[i] == drop_digit) { u8 t = dord[0]; dord[0] = dord[i]; dord[i] = t; break; }
  }
  for (int di = 0; di < 16 && !should_stop(); di++) {
    u8 d = dord[di];
    u8 cl[16]; int nc = 0;
    for (int i = 0; i < N; i++) if (puz[i] == d) cl[nc++] = (u8)i;
    for (int i = nc - 1; i > 0; i--) {
      int j = (int)rng_bounded((u32)(i + 1));
      u8 t = cl[i]; cl[i] = cl[j]; cl[j] = t;
    }
    for (int k = 0; k < nc && !should_stop(); k++) {
      int c = cl[k]; puz[c] = 0;
      if (solve_logic(puz, level, 0) == 1) cur_c--;
      else puz[c] = d;
    }
  }
  return cur_c;
}

static int construct_bottom_up(u8 *puz, const u8 *sol, int drop_digit, int level) {
  for (int i = 0; i < N; i++) puz[i] = 0;
  int cur_c = 0;
  LogicState st, tmp;
  int r = solve_logic(puz, level, &st);
  while (r == 0 && !should_stop()) {
    u8 uns[N]; int nu = 0;
    for (int i = 0; i < N; i++) {
      if (!st.val[i] && (!drop_digit || sol[i] != drop_digit)) uns[nu++] = (u8)i;
    }
    if (nu == 0) {
      for (int i = 0; i < N; i++) if (!st.val[i]) uns[nu++] = (u8)i;
    }
    int samp = (nu <= 24) ? nu : 24;
    for (int i = 0; i < samp; i++) {
      int j = i + (int)rng_bounded((u32)(nu - i));
      u8 t = uns[i]; uns[i] = uns[j]; uns[j] = t;
    }
    int best_c = -1, best_sc = -1;
    LogicState best_st;
    for (int i = 0; i < samp; i++) {
      int c = uns[i];
      int rr = resume_logic(&st, c, sol[c], level, &tmp);
      int sc = (rr == 1) ? 10000 : (int)tmp.solved;
      if (sc > best_sc) { best_sc = sc; best_c = c; best_st = tmp; if (rr == 1) break; }
    }
    if (best_c < 0) break;
    puz[best_c] = sol[best_c];
    cur_c++;
    st = best_st;
    r = (st.solved == N) ? 1 : 0;
  }
  return minimize_v4(puz, sol, cur_c, 0);
}

// Op 1: Logic + ExactL2 {-1, +1} with headroom gradient, tabu, digit-drop bias, and solution morphing!
static int logic_1out1in(u8 *puz, u8 *sol, int cur_c, int max_tries) {
  u8 cl[N]; int nc = 0;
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
      if (dcnt[puz[c]] == 1 || dcnt[puz[c]] >= 6 ||
          hcnt[cell_houses[c][0]] >= 6 || hcnt[cell_houses[c][1]] >= 6 || hcnt[cell_houses[c][2]] >= 6) {
        u8 t = cl[front]; cl[front] = cl[i]; cl[i] = t; front++;
      }
    }
  }

  LogicState st_base, tmp;
  u8 new_sol[N];
  for (int t = 0; t < nc && t < max_tries && !should_stop(); t++) {
    int c1 = cl[t];
    if (tabu_clock - tabu_stamp[c1] < 10 && (rng_next() & 3u) != 0u) continue;
    u8 v1 = puz[c1];
    puz[c1] = 0;
    int r = solve_v4(puz, cur_c - 1, sol, &st_base, new_sol, 1);
    if (r == 1) {
      stat_imp_11++;
      int nc2 = minimize_v4(puz, sol, cur_c - 1, 1);
      publish(puz, sol, nc2);
      return nc2;
    }
    if (r == 0) {
      u8 valid_d[512], valid_v[512];
      u16 valid_hr[512];
      int nv = 0;
      for (int i = 0; i < N && nv < 512; i++) {
        if (st_base.val[i]) continue;
        u16 cm = st_base.cand[i];
        int pc = pop16(cm);
        u16 try_mask = (u16)(cm & (u16)(1u << (sol[i] - 1)));
        if (!seed_mode && pc <= ((cur_c <= 71) ? 5 : 4)) try_mask = cm;
        while (try_mask && nv < 512) {
          int bit = ctz16(try_mask);
          try_mask &= (u16)(try_mask - 1);
          u8 v = (u8)(bit + 1);
          if (i == c1 && v == v1) continue;
          const u8 *bsol = (v == sol[i]) ? sol : 0;
          if (resume_v4(&st_base, i, v, cur_c, bsol, &tmp, 0, 1) == 1) {
            valid_d[nv] = (u8)i;
            valid_v[nv] = v;
            valid_hr[nv] = (u16)(tmp.l0_solved + tmp.l1_solved);
            nv++;
          }
        }
      }
      if (nv > 0) {
        int sc_arr[512];
        int pick_idx = -1, best_sc = -999999;
        for (int k = 0; k < nv; k++) {
          int d = valid_d[k];
          u8 v = valid_v[k];
          int warm = (cur_c <= 72 && ((tabu_clock >> 4) & 1u)) ? 1 : 0;
          int sc = warm ? ((int)(valid_hr[k] >> 3) + (int)(rng_next() & 127u)) : ((int)valid_hr[k] + (int)(rng_next() & 63u));
          if (tabu_clock - tabu_stamp[d] < 24) sc -= 220;
          if (dcnt[v] == 0) sc -= (cfg_drop_digit ? 180 : 90);
          else if (dcnt[v] == 1) sc -= (cfg_drop_digit ? 55 : 35);
          else if (dcnt[v] >= 6) sc -= 45;
          if (cfg_drop_digit && dcnt[v1] == 1 && v != v1) sc += 95; // BIG bonus for dropping a 1-clue digit to 0!
          int minh = hcnt[cell_houses[d][0]];
          if (hcnt[cell_houses[d][1]] < minh) minh = hcnt[cell_houses[d][1]];
          if (hcnt[cell_houses[d][2]] < minh) minh = hcnt[cell_houses[d][2]];
          int maxh = hcnt[cell_houses[d][0]];
          if (hcnt[cell_houses[d][1]] > maxh) maxh = hcnt[cell_houses[d][1]];
          if (hcnt[cell_houses[d][2]] > maxh) maxh = hcnt[cell_houses[d][2]];
          if (minh == 0) sc -= 40;
          if (maxh >= 6) sc -= 35;
          if (!seed_mode && v != sol[d]) sc += 40;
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
          const u8 *bsol = (v == sol[d]) ? sol : 0;
          int nc2 = cur_c;
          if (k == 0) {
            nc2 = minimize_v4(puz, bsol, cur_c, 1);
          } else {
            int red = find_local_redundant(puz, bsol, d, v, cur_c);
            if (red >= 0) {
              puz[red] = 0;
              nc2 = minimize_v4(puz, bsol, cur_c - 1, 1);
            }
          }
          if (nc2 < cur_c) {
            if (v != sol[d]) {
              solve_v4(puz, nc2, 0, &tmp, new_sol, 2);
              for (int q = 0; q < N; q++) sol[q] = new_sol[q];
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
          resume_v4(&st_base, d, v, cur_c, 0, &tmp, new_sol, 2);
          for (int q = 0; q < N; q++) sol[q] = new_sol[q];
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

// Op 2: Exact R[d,v] Exhaustive {-2, +1} Sweep (with ExactL2 fallback + free morphing {-1,+1} reuse!)
static int op_exact_21(u8 *puz, u8 *sol, int cur_c) {
  for (int d = 0; d < N; d++)
    for (int v = 0; v <= 16; v++) R_cnt[d][v] = 0;
  u8 cl[N]; int nc = 0;
  for (int i = 0; i < N; i++) if (puz[i]) cl[nc++] = (u8)i;
  LogicState st_c, tmp;
  u8 new_sol[N];
  for (int ci = 0; ci < nc && !should_stop(); ci++) {
    int c = cl[ci]; u8 vc = puz[c]; puz[c] = 0;
    int r = solve_v4(puz, cur_c - 1, sol, &st_c, new_sol, 2);
    if (r == 1) {
      int nc2 = minimize_v4(puz, sol, cur_c - 1, 2);
      solve_v4(puz, nc2, sol, &tmp, new_sol, 2);
      for (int q = 0; q < N; q++) sol[q] = new_sol[q];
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
        if (!seed_mode && pop16(cm) <= 5) try_m = cm;
        while (try_m) {
          int bit = ctz16(try_m); try_m &= (u16)(try_m - 1);
          u8 v = (u8)(bit + 1);
          if (d == c && v == vc) continue;
          const u8 *bsol = (v == sol[d]) ? sol : 0;
          if (resume_v4(&st_c, d, v, cur_c, bsol, &tmp, 0, 1) == 1) {
            if (R_cnt[d][v] < 12) R_list[d][v][R_cnt[d][v]++] = (u8)c;
          }
        }
      }
    }
    puz[c] = vc;
  }

  // Test all pairs in R_list[d][v] for {-2, +1}
  for (int d = 0; d < N && !should_stop(); d++) {
    if (puz[d]) continue;
    for (int v = 1; v <= 16; v++) {
      int cnt = R_cnt[d][v];
      if (cnt < 2) continue;
      puz[d] = (u8)v;
      const u8 *bsol = (v == sol[d]) ? sol : 0;
      for (int i = 0; i < cnt; i++) {
        int c1 = R_list[d][v][i]; u8 v1 = puz[c1]; puz[c1] = 0;
        for (int j = i + 1; j < cnt; j++) {
          int c2 = R_list[d][v][j]; u8 v2 = puz[c2]; puz[c2] = 0;
          if (solve_v4(puz, cur_c - 1, bsol, &tmp, new_sol, 2) == 1) {
            int nc2 = minimize_v4(puz, bsol, cur_c - 1, 2);
            if (v != sol[d]) {
              solve_v4(puz, nc2, 0, &tmp, new_sol, 2);
              for (int q = 0; q < N; q++) sol[q] = new_sol[q];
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

  // Zero-cost bonus: if morph_hop enabled and no {-2,+1} hit, take a random morphing {-1,+1} from R_list!
  if (cfg_morph_hop && !seed_mode) {
    u8 md[256], mv[256], mc[256]; int nm = 0;
    for (int d = 0; d < N && nm < 256; d++) {
      if (puz[d]) continue;
      for (int v = 1; v <= 16 && nm < 256; v++) {
        if (v == sol[d] || R_cnt[d][v] == 0) continue;
        md[nm] = (u8)d; mv[nm] = (u8)v; mc[nm] = R_list[d][v][rng_bounded((u32)R_cnt[d][v])];
        nm++;
      }
    }
    if (nm > 0) {
      int k = (int)rng_bounded((u32)nm);
      puz[mc[k]] = 0; puz[md[k]] = mv[k];
      if (solve_v4(puz, cur_c, 0, &tmp, new_sol, 2) == 1) {
        for (int q = 0; q < N; q++) sol[q] = new_sol[q];
        mine_2digit_kempe(sol);
        stat_morphs++;
        tabu_stamp[mc[k]] = ++tabu_clock;
        tabu_stamp[md[k]] = tabu_clock;
        return cur_c;
      }
    }
  }
  return cur_c;
}

// Op 3: Targeted Digit-Dropping Operator (drives lowest non-zero digit to 0 clues, with free morphing!)
static int op_drop_digit(u8 *puz, u8 *sol, int cur_c, int max_accept_c) {
  int dcnt[17]; for (int d = 0; d <= 16; d++) dcnt[d] = 0;
  for (int i = 0; i < N; i++) if (puz[i]) dcnt[puz[i]]++;
  // Find smallest non-zero digit count <= 3
  int best_d = 0, best_cnt = 99;
  int start_d = 1 + (int)rng_bounded(16);
  for (int k = 0; k < 16; k++) {
    int d = 1 + ((start_d - 1 + k) & 15);
    if (dcnt[d] > 0 && dcnt[d] < best_cnt) { best_cnt = dcnt[d]; best_d = d; }
  }
  if (!best_d || best_cnt > 3) return cur_c;

  u8 work[N], is_new[N], wsol[N];
  for (int i = 0; i < N; i++) {
    work[i] = (puz[i] == best_d) ? 0 : puz[i];
    is_new[i] = 0;
    wsol[i] = sol[i];
  }

  LogicState st, tmp;
  int r = solve_v4(work, cur_c - best_cnt, 0, &st, wsol, 1);
  int added = 0, max_add = best_cnt + 4;
  while (r == 0 && added < max_add && !should_stop()) {
    u8 uns[N]; int nu = 0;
    for (int i = 0; i < N; i++) if (!st.val[i]) uns[nu++] = (u8)i;
    if (nu == 0) break;
    int samp = (nu <= 36) ? nu : 36;
    for (int i = 0; i < samp; i++) {
      int j = i + (int)rng_bounded((u32)(nu - i));
      u8 t = uns[i]; uns[i] = uns[j]; uns[j] = t;
    }
    int bd = -1, bsc = -1; u8 bv = 0; LogicState bst;
    for (int i = 0; i < samp; i++) {
      int c = uns[i];
      u16 cm = st.cand[c];
      // FORBID adding best_d! Also avoid adding 0-count digits!
      u16 mask = (u16)(cm & ~(u16)(1u << (best_d - 1)));
      if (!mask) continue;
      u16 tm = (u16)(mask & (u16)(1u << (wsol[c] - 1)));
      if (!seed_mode && pop16(cm) <= 5) tm = mask;
      if (!tm) tm = mask;
      while (tm) {
        int bit = ctz16(tm); tm &= (u16)(tm - 1);
        u8 v = (u8)(bit + 1);
        if (dcnt[v] == 0 && (rng_next() & 3u)) continue;
        int rr = resume_v4(&st, c, v, cur_c, (v == wsol[c]) ? wsol : 0, &tmp, 0, 0);
        if (rr == -1) continue;
        int sc = (rr == 1) ? 10000 : (int)tmp.solved;
        if (v != wsol[c]) sc += 4;
        if (sc > bsc) { bsc = sc; bd = c; bv = v; bst = tmp; if (rr == 1) break; }
      }
      if (bsc >= 10000) break;
    }
    if (bd < 0) break;
    work[bd] = bv; is_new[bd] = 1; added++;
    st = bst;
    r = (st.solved == N) ? 1 : 0;
  }
  if (r != 1) {
    if (solve_v4(work, cur_c - best_cnt + added, 0, &st, wsol, 1) != 1) return cur_c;
  } else {
    for (int i = 0; i < N; i++) wsol[i] = st.val[i];
  }

  int nc2 = minimize_biased_v4(work, is_new, wsol, cur_c - best_cnt + added, 1);
  if (nc2 <= max_accept_c) {
    int morphed = 0;
    for (int i = 0; i < N; i++) {
      if (wsol[i] != sol[i]) morphed = 1;
      puz[i] = work[i]; sol[i] = wsol[i];
    }
    if (morphed) { mine_2digit_kempe(sol); stat_morphs++; }
    if (nc2 < cur_c) { stat_imp_drop++; publish(puz, sol, nc2); } else { stat_side_drop++; }
    return nc2;
  }
  return cur_c;
}

// Op 4: Free-Morphing Basin Hopper (deletes k clues, forces a v != sol[c] morph, repairs, biased-minimizes!)
static int op_morph_hop(u8 *puz, u8 *sol, int cur_c, int max_accept_c) {
  if (seed_mode) return cur_c;
  u8 work[N], is_new[N], wsol[N];
  for (int i = 0; i < N; i++) { work[i] = puz[i]; is_new[i] = 0; wsol[i] = sol[i]; }
  u8 cl[N]; int nc = 0;
  for (int i = 0; i < N; i++) if (work[i]) cl[nc++] = (u8)i;
  int k = 3 + (int)rng_bounded(5);
  if (k > nc / 4) k = nc / 4;
  for (int i = 0; i < k && nc > 0; i++) {
    int j = (int)rng_bounded((u32)nc);
    work[cl[j]] = 0; cl[j] = cl[--nc];
  }

  LogicState st, tmp;
  int r = solve_v4(work, cur_c - k, 0, &st, wsol, 0);
  if (r != 0) return cur_c;

  // Step 1: Force at least ONE morphing clue v != sol[c] on an unsolved cell!
  u8 uns[N]; int nu = 0;
  for (int i = 0; i < N; i++) if (!st.val[i] && pop16(st.cand[i]) >= 2 && pop16(st.cand[i]) <= 6) uns[nu++] = (u8)i;
  if (nu == 0) return cur_c;
  int samp = (nu <= 28) ? nu : 28;
  for (int i = 0; i < samp; i++) {
    int j = i + (int)rng_bounded((u32)(nu - i));
    u8 t = uns[i]; uns[i] = uns[j]; uns[j] = t;
  }
  int bd = -1, bsc = -1; u8 bv = 0; LogicState bst;
  for (int i = 0; i < samp; i++) {
    int c = uns[i];
    u16 cm = (u16)(st.cand[c] & ~(u16)(1u << (sol[c] - 1)));
    while (cm) {
      int bit = ctz16(cm); cm &= (u16)(cm - 1);
      u8 v = (u8)(bit + 1);
      int rr = resume_v4(&st, c, v, cur_c, 0, &tmp, 0, 0);
      if (rr == -1) continue;
      int sc = (rr == 1) ? 10000 : (int)tmp.solved;
      if (sc > bsc) { bsc = sc; bd = c; bv = v; bst = tmp; if (rr == 1) break; }
    }
    if (bsc >= 10000) break;
  }
  if (bd < 0) return cur_c;
  work[bd] = bv; is_new[bd] = 1;
  int added = 1;
  st = bst;
  r = (st.solved == N) ? 1 : 0;

  // Step 2: Finish repair greedily with free morphing
  int max_add = k + 4;
  while (r == 0 && added < max_add && !should_stop()) {
    nu = 0;
    for (int i = 0; i < N; i++) if (!st.val[i]) uns[nu++] = (u8)i;
    if (nu == 0) break;
    samp = (nu <= 28) ? nu : 28;
    for (int i = 0; i < samp; i++) {
      int j = i + (int)rng_bounded((u32)(nu - i));
      u8 t = uns[i]; uns[i] = uns[j]; uns[j] = t;
    }
    bd = -1; bsc = -1; bv = 0;
    for (int i = 0; i < samp; i++) {
      int c = uns[i];
      u16 cm = st.cand[c];
      while (cm) {
        int bit = ctz16(cm); cm &= (u16)(cm - 1);
        u8 v = (u8)(bit + 1);
        int rr = resume_v4(&st, c, v, cur_c, 0, &tmp, 0, 0);
        if (rr == -1) continue;
        int sc = (rr == 1) ? 10000 : (int)tmp.solved;
        if (sc > bsc) { bsc = sc; bd = c; bv = v; bst = tmp; if (rr == 1) break; }
      }
      if (bsc >= 10000) break;
    }
    if (bd < 0) break;
    work[bd] = bv; is_new[bd] = 1; added++;
    st = bst;
    r = (st.solved == N) ? 1 : 0;
  }
  if (r != 1) {
    if (solve_v4(work, cur_c - k + added, 0, &st, wsol, 1) != 1) return cur_c;
  } else {
    for (int i = 0; i < N; i++) wsol[i] = st.val[i];
  }

  int nc2 = minimize_biased_v4(work, is_new, wsol, cur_c - k + added, 1);
  if (nc2 <= max_accept_c) {
    for (int i = 0; i < N; i++) { puz[i] = work[i]; sol[i] = wsol[i]; }
    mine_2digit_kempe(sol);
    stat_morphs++;
    if (nc2 < cur_c) { stat_imp_mhop++; publish(puz, sol, nc2); }
    return nc2;
  }
  return cur_c;
}

// Op 5: Biased-Order Over-Repair (upgraded with solve_v4 / minimize_biased_v4)
static int op_over_repair(u8 *puz, u8 *sol, int cur_c, int max_accept_c) {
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
  int nc2 = minimize_biased_v4(work, is_new, sol, cur_c + added, 1);
  if (nc2 <= max_accept_c) {
    for (int i = 0; i < N; i++) puz[i] = work[i];
    if (nc2 < cur_c) { stat_imp_over++; publish(puz, sol, nc2); }
    else if (nc2 == cur_c) stat_side_over++;
    return nc2;
  }
  return cur_c;
}

// Op 6: Joint-(P,S) Ruin-and-Recreate LNS (upgraded with solve_v4)
static int logic_lns_ruin(u8 *puz, u8 *sol, int cur_c, int max_accept_c) {
  u8 work[N], is_new[N], wsol[N];
  for (int i = 0; i < N; i++) { work[i] = puz[i]; is_new[i] = 0; wsol[i] = sol[i]; }
  int mode = (int)rng_bounded(3);
  int removed = 0;
  if (mode == 0) {
    int k = 5 + (int)rng_bounded(8);
    if (k > cur_c / 4) k = cur_c / 4;
    u8 cl[N]; int nc = 0;
    for (int i = 0; i < N; i++) if (work[i]) cl[nc++] = (u8)i;
    for (int i = 0; i < k && nc > 0; i++) {
      int j = (int)rng_bounded((u32)nc);
      work[cl[j]] = 0; cl[j] = cl[--nc]; removed++;
    }
  } else if (mode == 1) {
    int nh = 1 + (int)rng_bounded(2);
    for (int t = 0; t < nh; t++) {
      int h = (int)rng_bounded(HOUSES);
      for (int k = 0; k < 16; k++) {
        int c = house_cell[h][k];
        if (work[c]) { work[c] = 0; removed++; }
      }
    }
  } else {
    u8 d = (u8)(1 + rng_bounded(16));
    for (int i = 0; i < N; i++) if (work[i] == d) { work[i] = 0; removed++; }
  }
  if (removed < 2) return cur_c;

  LogicState st, tmp;
  int r = solve_v4(work, cur_c - removed, 0, &st, wsol, 0);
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
      int c = uns[i];
      u16 cm = st.cand[c];
      u16 tm = (u16)(cm & (u16)(1u << (wsol[c] - 1)));
      if (!seed_mode && pop16(cm) <= 4) tm = cm;
      if (!tm) tm = cm;
      while (tm) {
        int bit = ctz16(tm); tm &= (u16)(tm - 1);
        u8 v = (u8)(bit + 1);
        int rr = resume_v4(&st, c, v, cur_c, (v == wsol[c]) ? wsol : 0, &tmp, 0, 0);
        if (rr == -1) continue;
        int sc = (rr == 1) ? 10000 : (int)tmp.solved;
        if (sc > bsc) { bsc = sc; bd = c; bv = v; bst = tmp; if (rr == 1) break; }
      }
      if (bsc >= 10000) break;
    }
    if (bd < 0) break;
    work[bd] = bv; is_new[bd] = 1; added++;
    st = bst;
    r = (st.solved == N) ? 1 : 0;
  }
  if (r != 1) {
    if (solve_v4(work, cur_c - removed + added, 0, &st, wsol, 1) != 1) return cur_c;
  } else {
    for (int i = 0; i < N; i++) wsol[i] = st.val[i];
  }
  int nc2 = minimize_biased_v4(work, is_new, wsol, cur_c - removed + added, 1);
  if (nc2 <= max_accept_c) {
    int morphed = 0;
    for (int i = 0; i < N; i++) { if (wsol[i] != sol[i]) morphed = 1; puz[i] = work[i]; sol[i] = wsol[i]; }
    if (morphed) { mine_2digit_kempe(sol); stat_morphs++; }
    if (nc2 < cur_c) { stat_imp_lns++; publish(puz, sol, nc2); }
    return nc2;
  }
  return cur_c;
}

// Op 7: Reheat-and-Quench Basin Hopper (upgraded with solve_v4 + LAHC acceptance)
static int op_reheat_quench(u8 *puz, u8 *sol, int cur_c, int reheat_k, int max_accept_c) {
  u8 work[N], wsol[N], is_new[N];
  for (int i = 0; i < N; i++) { work[i] = puz[i]; wsol[i] = sol[i]; is_new[i] = 0; }
  int dcnt[17];
  for (int d = 0; d <= 16; d++) dcnt[d] = 0;
  for (int i = 0; i < N; i++) if (work[i]) dcnt[work[i]]++;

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
  // Walk FIRST at the elevated clue count (wide-open plateau + solution morphing!) BEFORE quenching!
  int walk_steps = (cur_c <= 69) ? 22 : 14;
  for (int s = 0; s < walk_steps && !should_stop(); s++) {
    int prev = wc;
    wc = logic_1out1in(work, wsol, wc, 10);
    if (wc < prev) {
      // Dropped during walk — keep walking if still above cur_c
      if (wc < cur_c) break;
    }
  }
  // NOW quench with biased old-first minimization!
  wc = minimize_biased_v4(work, is_new, wsol, wc, 1);
  // If we landed at cur_c or cur_c+1 near the frontier, run one exact {-2,+1} sweep to try to break through!
  if (wc <= cur_c + 1 && wc <= 73 && !should_stop()) {
    int pc = op_exact_21(work, wsol, wc);
    if (pc < wc) wc = pc;
  }
  if (wc <= max_accept_c) {
    for (int i = 0; i < N; i++) { puz[i] = work[i]; sol[i] = wsol[i]; }
    mine_2digit_kempe(sol);
    if (wc < cur_c) { stat_imp_over++; publish(puz, sol, wc); }
    else if (wc == cur_c) stat_side_over++;
    return wc;
  }
  return cur_c;
}

static int royle_swap_logic(u8 *sol, u8 *puz, int cur_c) {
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
    if (solve_v4(npuz, cur_c, nsol, 0, 0, 1) == 1) {
      for (int i = 0; i < N; i++) { sol[i] = nsol[i]; puz[i] = npuz[i]; }
      mine_2digit_kempe(sol);
      stat_morphs++;
      int nc2 = minimize_v4(puz, sol, cur_c, 1);
      publish(puz, sol, nc2);
      return nc2;
    }
  }
  return cur_c;
}


// ============================================================
// T_64 2x2-per-Box Checkerboard Template Initializer (Structure Stream)
// ============================================================
static void init_random_tmpl(void) {
  u8 brm[4][4], bcm[4][4];
  for (int br = 0; br < 4; br++) {
    int p = (int)rng_bounded(3), a = T64_SIX[rng_bounded(6)];
    for (int bc = 0; bc < 4; bc++) brm[br][bc] = T64_PAIR[p][(a >> bc) & 1];
  }
  for (int bc = 0; bc < 4; bc++) {
    int p = (int)rng_bounded(3), a = T64_SIX[rng_bounded(6)];
    for (int br = 0; br < 4; br++) bcm[br][bc] = T64_PAIR[p][(a >> br) & 1];
  }
  for (int i = 0; i < N; i++) cur_tmpl[i] = 0;
  for (int br = 0; br < 4; br++) for (int bc = 0; bc < 4; bc++)
    for (int dr = 0; dr < 4; dr++) if (brm[br][bc] & (1 << dr))
      for (int dc = 0; dc < 4; dc++) if (bcm[br][bc] & (1 << dc))
        cur_tmpl[(br * 4 + dr) * 16 + bc * 4 + dc] = 1;
}

static int construct_template_first(u8 *puz, const u8 *sol, int drop_digit, int level) {
  init_random_tmpl();
  for (int i = 0; i < N; i++) puz[i] = (cur_tmpl[i] && sol[i] != drop_digit) ? sol[i] : 0;
  LogicState st, tmp;
  int added = clue_total(puz);
  int rr0 = solve_logic(puz, level, &st);
  while (rr0 == 0 && added < 140 && !should_stop()) {
    u8 uns[N]; int nu = 0;
    for (int i = 0; i < N; i++) if (!st.val[i] && sol[i] != drop_digit) uns[nu++] = (u8)i;
    if (nu == 0) { for (int i = 0; i < N; i++) if (!st.val[i]) uns[nu++] = (u8)i; }
    int samp = (nu <= 28) ? nu : 28;
    for (int i = 0; i < samp; i++) { int j = i + (int)rng_bounded((u32)(nu - i)); u8 t = uns[i]; uns[i] = uns[j]; uns[j] = t; }
    int best_d = -1, best_sc = -1; LogicState best_st;
    for (int i = 0; i < samp; i++) {
      int d = uns[i];
      int rr = resume_logic(&st, d, sol[d], level, &tmp);
      if (rr == 1) { best_d = d; best_st = tmp; break; }
      if (rr == 0) {
        int sc = (int)tmp.solved * 8 + (cur_tmpl[d] ? 24 : 0) + (int)(rng_next() & 7u);
        if (sc > best_sc) { best_sc = sc; best_d = d; best_st = tmp; }
      }
    }
    if (best_d < 0) break;
    puz[best_d] = sol[best_d]; st = best_st; added++;
    rr0 = (st.solved == N) ? 1 : 0;
  }
  if (st.solved != N) return dig_initial_logic(puz, sol, drop_digit, level);
  return minimize_biased_v4(puz, cur_tmpl, sol, added, 0);
}

// ============================================================
// Hayakawa (ton) Sum-of-Squares Candidate Fitness + Solution-Free Clue-Mutation EP
// Persistent population per target_c + Add-to-Unsolved-Then-Remove mutation + ExactL2 snap
// ============================================================
static TLS int ep_pop_n = 0;
static TLS int ep_pop_target_c = 0;

static inline u32 calc_sum_sq_cands(const LogicState *st) {
  u32 s = 0;
  for (int i = 0; i < N; i++) {
    u32 c = (u32)pop16(st->cand[i]);
    s += c * c;
  }
  return s;
}

static inline u8 pick_rand_bit_val(u16 mask) {
  int cnt = (int)pop16(mask);
  int k = (int)rng_bounded((u32)cnt);
  u16 m = mask;
  while (k-- > 0) m &= (u16)(m - 1);
  return (u8)(ctz16(m) + 1);
}

static int ep_try_insert(const u8 *cand_puz, u32 f, u16 solved, int *pop_n) {
  int n = *pop_n;
  int close_i = -1, close_ham = 999;
  int worst_i = 0;
  for (int i = 0; i < n; i++) {
    int h = puz_hamming(ep_pop[i].puz, cand_puz);
    if (h == 0) return 0;
    if (h <= 4 && h < close_ham) { close_ham = h; close_i = i; }
    if (ep_pop[i].fit > ep_pop[worst_i].fit) worst_i = i;
  }
  if (n < EP_POP) {
    for (int j = 0; j < N; j++) ep_pop[n].puz[j] = cand_puz[j];
    ep_pop[n].fit = f;
    ep_pop[n].solved = solved;
    *pop_n = n + 1;
    return 1;
  }
  if (close_i >= 0) {
    if (f < ep_pop[close_i].fit) {
      for (int j = 0; j < N; j++) ep_pop[close_i].puz[j] = cand_puz[j];
      ep_pop[close_i].fit = f;
      ep_pop[close_i].solved = solved;
      return 1;
    }
    return 0;
  }
  if (f < ep_pop[worst_i].fit) {
    for (int j = 0; j < N; j++) ep_pop[worst_i].puz[j] = cand_puz[j];
    ep_pop[worst_i].fit = f;
    ep_pop[worst_i].solved = solved;
    return 1;
  }
  return 0;
}

static int op_ton_ep(u8 *puz, u8 *sol, int cur_c, int max_gens) {
  if (max_gens <= 0 || cur_c <= 40) return cur_c;
  int target_c = cur_c - 1;
  int gate_ep = (cfg_gate_all && target_c <= 72) ? 1 : 0;
  LogicState st, base, tmp;
  u8 work[N], new_sol[N];

  // Reset persistent population only when target_c changes
  if (ep_pop_target_c != target_c) {
    ep_pop_n = 0;
    ep_pop_target_c = target_c;
  }

  // Stage 1: Inject best single-clue removals from current puzzle into persistent population
  for (int i = 0; i < N; i++) work[i] = puz[i];
  // Sample all cur_c removals if population is empty, else 20 random removals to refresh diversity
  u8 cl0[N]; int nc0 = 0;
  for (int i = 0; i < N; i++) if (work[i]) cl0[nc0++] = (u8)i;
  int lim0 = (ep_pop_n < EP_POP) ? nc0 : ((nc0 < 20) ? nc0 : 20);
  for (int k = 0; k < lim0 && !should_stop(); k++) {
    int pick = k + (int)rng_bounded((u32)(nc0 - k));
    u8 t = cl0[k]; cl0[k] = cl0[pick]; cl0[pick] = t;
    int idx = cl0[k]; u8 oldv = work[idx]; work[idx] = 0;
    int r = (gate_ep > 0) ? solve_logic_gated(work, gate_ep, &st) : solve_logic(work, 2, &st);
    if (r == 1) {
      for (int j = 0; j < N; j++) { puz[j] = work[j]; sol[j] = st.val[j]; }
      mine_2digit_kempe(sol);
      stat_imp_ep++;
      ep_pop_n = 0;
      int nc2 = minimize_v4(puz, sol, target_c, 1);
      publish(puz, sol, nc2);
      return nc2;
    }
    if (r == 0) {
      u32 f = calc_sum_sq_cands(&st);
      if (cfg_exact_budget > 0 && target_c <= cfg_exact_thresh && st.solved >= 185 && f <= 700) {
        if (solve_exact_from_state(&st, cfg_exact_budget, sol, new_sol) == 1) {
          for (int j = 0; j < N; j++) { puz[j] = work[j]; sol[j] = new_sol[j]; }
          mine_2digit_kempe(sol);
          stat_imp_ep++;
          ep_pop_n = 0;
          int nc2 = minimize_v4(puz, sol, target_c, 1);
          publish(puz, sol, nc2);
          return nc2;
        }
      }
      ep_try_insert(work, f, st.solved, &ep_pop_n);
    }
    work[idx] = oldv;
  }

#ifndef __wasm__
  if (g_shared_elite_count > 1 && !should_stop()) {
    u8 alt_puz[N]; int have_alt = 0;
    pthread_mutex_lock(&g_pub_mtx);
    for (int e = 0; e < g_shared_elite_count; e++) {
      if (g_shared_elite[e].clues == cur_c && puz_hamming(g_shared_elite[e].puz, puz) >= 6) {
        for (int j = 0; j < N; j++) alt_puz[j] = g_shared_elite[e].puz[j];
        have_alt = 1;
        break;
      }
    }
    pthread_mutex_unlock(&g_pub_mtx);
    if (have_alt) {
      u8 cl_a[N]; int nca = 0;
      for (int j = 0; j < N; j++) if (alt_puz[j]) cl_a[nca++] = (u8)j;
      int lima = (nca < 10) ? nca : 10;
      for (int k = 0; k < lima && !should_stop(); k++) {
        int pick = k + (int)rng_bounded((u32)(nca - k));
        u8 t = cl_a[k]; cl_a[k] = cl_a[pick]; cl_a[pick] = t;
        int idx = cl_a[k]; u8 oldv = alt_puz[idx]; alt_puz[idx] = 0;
        int r = (gate_ep > 0) ? solve_logic_gated(alt_puz, gate_ep, &st) : solve_logic(alt_puz, 2, &st);
        if (r == 1) {
          for (int j = 0; j < N; j++) { puz[j] = alt_puz[j]; sol[j] = st.val[j]; }
          mine_2digit_kempe(sol);
          stat_morphs++; stat_imp_ep++; ep_pop_n = 0;
          int nc2 = minimize_v4(puz, sol, target_c, 1);
          publish(puz, sol, nc2);
          return nc2;
        }
        if (r == 0) ep_try_insert(alt_puz, calc_sum_sq_cands(&st), st.solved, &ep_pop_n);
        alt_puz[idx] = oldv;
      }
    }
  }
#endif
  if (ep_pop_n == 0) return cur_c;

  u32 best_f = ep_pop[0].fit;
  for (int i = 1; i < ep_pop_n; i++) if (ep_pop[i].fit < best_f) best_f = ep_pop[i].fit;
  int stag = 0;

  // Stage 2: Add-to-Unsolved-Then-Remove Evolutionary Programming at fixed clue count target_c!
  // Keeps the logic cascade intact (~200+ solved cells) and walks smoothly down sum|C_i|^2 -> 256.
  for (int g = 0; g < max_gens && !should_stop(); g++) {
    stat_ep_gens++;
    int stag_lim = (max_gens >= 200) ? 90 : 35;
    if (stag >= stag_lim && g >= stag_lim) break;

    // Binary tournament parent selection
    int p1 = (int)rng_bounded((u32)ep_pop_n);
    int p2 = (int)rng_bounded((u32)ep_pop_n);
    int pi = (ep_pop[p2].fit < ep_pop[p1].fit) ? p2 : p1;
    for (int j = 0; j < N; j++) work[j] = ep_pop[pi].puz[j];

    // Solve parent once to get its unsolved bottleneck cells
    int pr = (gate_ep > 0) ? solve_logic_gated(work, gate_ep, &base) : solve_logic(work, 2, &base);
    if (pr == 1) {
      for (int j = 0; j < N; j++) { puz[j] = work[j]; sol[j] = base.val[j]; }
      mine_2digit_kempe(sol);
      stat_morphs++; stat_imp_ep++; ep_pop_n = 0;
      int nc2 = minimize_v4(puz, sol, target_c, 1);
      publish(puz, sol, nc2);
      return nc2;
    }
    if (pr != 0) { stag++; continue; }

    // Gather unsolved cells (prioritize small candidate sets: high leverage!)
    u8 uns[N]; int nu = 0;
    for (int j = 0; j < N; j++) if (!base.val[j]) uns[nu++] = (u8)j;
    if (nu == 0) { stag++; continue; }

    // Try up to 6 (d, v) additions in the unsolved core; pick the one that drops F the most (or hits F=256!)
    int best_add_d = -1; u8 best_add_v = 0; u32 best_add_f = 0xFFFFFFFFu;
    int add_tries = (nu < 8) ? nu : 8;
    for (int s = 0; s < add_tries; s++) {
      int d = uns[rng_bounded((u32)nu)];
      u16 cm = base.cand[d];
      if (!cm) continue;
      u8 v = pick_rand_bit_val(cm);
      int rr = resume_logic_gated(&base, d, v, gate_ep, &tmp);
      if (rr == 1) {
        best_add_d = d; best_add_v = v; best_add_f = 256;
        break;
      }
      if (rr == 0) {
        u32 cf = calc_sum_sq_cands(&tmp);
        if (cf < best_add_f) { best_add_f = cf; best_add_d = d; best_add_v = v; }
      }
    }
    if (best_add_d < 0) { stag++; continue; }

    // Now work has target_c + 1 clues (with low F, often 256!).
    work[best_add_d] = best_add_v;
    int dr = best_add_d / 16, dc = best_add_d % 16, db = (dr / 4) * 4 + (dc / 4);

    // Collect clues != best_add_d: local (same row/col/box/digit) first, then random!
    u8 loc_cl[N], oth_cl[N]; int nloc = 0, noth = 0;
    for (int j = 0; j < N; j++) {
      if (!work[j] || j == best_add_d) continue;
      int rj = j / 16, cj = j % 16, bj = (rj / 4) * 4 + (cj / 4);
      if (rj == dr || cj == dc || bj == db || work[j] == best_add_v) loc_cl[nloc++] = (u8)j;
      else oth_cl[noth++] = (u8)j;
    }

    // Test up to 16 removals (up to 10 local + 6 random; if best_add_f == 256, test up to 24!)
    int max_rem = (best_add_f == 256) ? 24 : 14;
    int n_try_loc = (nloc < (max_rem * 2) / 3) ? nloc : (max_rem * 2) / 3;
    int n_try_oth = max_rem - n_try_loc;
    if (n_try_oth > noth) n_try_oth = noth;

    int best_rm = -1; u32 best_rm_f = 0xFFFFFFFFu; u16 best_rm_s = 0;
    for (int k = 0; k < n_try_loc + n_try_oth && !should_stop(); k++) {
      int rm;
      if (k < n_try_loc) {
        int pick = k + (int)rng_bounded((u32)(nloc - k));
        u8 t = loc_cl[k]; loc_cl[k] = loc_cl[pick]; loc_cl[pick] = t;
        rm = loc_cl[k];
      } else {
        int kk = k - n_try_loc;
        int pick = kk + (int)rng_bounded((u32)(noth - kk));
        u8 t = oth_cl[kk]; oth_cl[kk] = oth_cl[pick]; oth_cl[pick] = t;
        rm = oth_cl[kk];
      }
      u8 oldv = work[rm];
      work[rm] = 0;
      int r2 = (gate_ep > 0) ? solve_logic_gated(work, gate_ep, &tmp) : solve_logic(work, 2, &tmp);
      if (r2 == 1) {
        // BREAKTHROUGH: valid target_c-clue puzzle!!
        for (int j = 0; j < N; j++) { puz[j] = work[j]; sol[j] = tmp.val[j]; }
        mine_2digit_kempe(sol);
        stat_morphs++; stat_imp_ep++; ep_pop_n = 0;
        int nc2 = minimize_v4(puz, sol, target_c, 1);
        publish(puz, sol, nc2);
        return nc2;
      }
      if (r2 == 0) {
        u32 cf = calc_sum_sq_cands(&tmp);
        if (cfg_exact_budget > 0 && target_c <= cfg_exact_thresh && tmp.solved >= 185 && cf <= 700) {
          if (solve_exact_from_state(&tmp, cfg_exact_budget, 0, new_sol) == 1) {
            for (int j = 0; j < N; j++) { puz[j] = work[j]; sol[j] = new_sol[j]; }
            mine_2digit_kempe(sol);
            stat_morphs++; stat_imp_ep++; ep_pop_n = 0;
            int nc2 = minimize_v4(puz, sol, target_c, 1);
            publish(puz, sol, nc2);
            return nc2;
          }
        }
        if (cf < best_rm_f) { best_rm_f = cf; best_rm = rm; best_rm_s = tmp.solved; }
      }
      work[rm] = oldv;
    }

    if (best_rm >= 0) {
      work[best_rm] = 0;
      ep_try_insert(work, best_rm_f, best_rm_s, &ep_pop_n);
      if (best_rm_f < best_f) { best_f = best_rm_f; stag = 0; }
      else stag++;
    } else {
      stag++;
    }
  }
  return cur_c;
}

// ============================================================
// 180-Degree Point-Symmetric Deep Search (Exact {-4,+2} R_sym Sweep!)
// Inspired by T_Shirakawa (62 sym -> 56 asym). Runs on 128 pairs p=(i, 255-i).
// ============================================================

// ============================================================
// v5 Persistent Staged Sum|C|^2 Evolutionary Engine + Exact Rescue
// Combines ton_struct16's blazing-fast Sum|C|^2 population stripping
// with v4's gated Level-3/4/5 logic, ExactL2 backtracking rescue,
// Exact R[d,v] {-2,+1} sweep, and multi-island elite sharing!
// ============================================================
typedef struct {
  u8 puz[N];
  u32 fit;
  u16 solved;
  u16 stall;
  u32 temp;
} TonIndiv;

static TLS TonIndiv ton_pop[EP_POP];
static TLS int ton_pop_n = 0;

static void ton_align_tmpl(const u8 *puz) {
  init_random_tmpl();
  // Keep T64 checkerboard template aligned to current best puzzle's boxes where helpful
  for (int b = 0; b < 16; b++) {
    int br = (b >> 2) * 4, bc = (b & 3) * 4;
    int best_p = 0, best_ov = -1;
    for (int p = 0; p < 6; p++) {
      u8 m1 = T64_SIX[p], m2 = (u8)(0xFu ^ m1);
      int ov = 0;
      for (int r = 0; r < 4; r++) {
        u8 rm = (r & 1) ? m2 : m1;
        for (int c = 0; c < 4; c++) {
          if (((rm >> c) & 1) && puz[(br + r) * 16 + (bc + c)]) ov++;
        }
      }
      if (ov > best_ov) { best_ov = ov; best_p = p; }
    }
    u8 m1 = T64_SIX[best_p], m2 = (u8)(0xFu ^ m1);
    for (int r = 0; r < 4; r++) {
      u8 rm = (r & 1) ? m2 : m1;
      for (int c = 0; c < 4; c++) cur_tmpl[(br + r) * 16 + (bc + c)] = (u8)((rm >> c) & 1);
    }
  }
}

static void ton_pop_insert(const u8 *p, u32 f, u16 s, u32 base_temp) {
  for (int i = 0; i < ton_pop_n; i++) {
    if (puz_hamming(ton_pop[i].puz, p) < 4) {
      if (f < ton_pop[i].fit) {
        for (int k = 0; k < N; k++) ton_pop[i].puz[k] = p[k];
        ton_pop[i].fit = f; ton_pop[i].solved = s; ton_pop[i].stall = 0; ton_pop[i].temp = base_temp;
      }
      return;
    }
  }
  int slot = -1;
  if (ton_pop_n < EP_POP) slot = ton_pop_n++;
  else {
    int w = 0;
    for (int i = 1; i < EP_POP; i++) if (ton_pop[i].fit > ton_pop[w].fit) w = i;
    if (f < ton_pop[w].fit) slot = w;
  }
  if (slot >= 0) {
    for (int k = 0; k < N; k++) ton_pop[slot].puz[k] = p[k];
    ton_pop[slot].fit = f; ton_pop[slot].solved = s; ton_pop[slot].stall = 0; ton_pop[slot].temp = base_temp;
  }
}

// Strip 1 clue (or more) from src_puz down to target_c; returns 1 if directly valid (found_sol filled), 0 if near-miss, -1 fail
static int ton_strip_one(const u8 *src_puz, int src_c, int target_c, int gate_lvl, u8 *out_puz, u32 *out_fit, u16 *out_solv, u8 *found_sol) {
  u8 w[N];
  for (int i = 0; i < N; i++) w[i] = src_puz[i];
  int cur = src_c;
  LogicState st;
  while (cur > target_c) {
    u8 cl[N]; int nc = 0;
    for (int i = 0; i < N; i++) if (w[i]) cl[nc++] = (u8)i;
    int samp = (nc <= 24) ? nc : 24;
    int best_c = -1; u32 best_f = 0xFFFFFFFFu; u16 best_s = 0;
    for (int k = 0; k < samp && !should_stop(); k++) {
      int j = k + (int)rng_bounded((u32)(nc - k));
      u8 t = cl[k]; cl[k] = cl[j]; cl[j] = t;
      int idx = cl[k]; u8 ov = w[idx]; w[idx] = 0;
      int r = (gate_lvl > 0) ? solve_logic_gated(w, gate_lvl, &st) : solve_logic(w, 2, &st);
      if (r == 1) {
        if (cur - 1 <= target_c) {
          for (int i = 0; i < N; i++) { out_puz[i] = w[i]; found_sol[i] = st.val[i]; }
          return 1;
        }
        best_c = idx; best_f = 256; best_s = N;
        w[idx] = ov;
        break;
      }
      if (r == 0) {
        u32 f = calc_sum_sq_cands(&st);
        if (cur - 1 == target_c && cfg_exact_budget > 0 && target_c <= cfg_exact_thresh && st.solved >= 180 && f <= 950) {
          if (solve_exact_from_state(&st, cfg_exact_budget, 0, found_sol) == 1) {
            for (int i = 0; i < N; i++) out_puz[i] = w[i];
            return 1;
          }
        }
        if (f < best_f) { best_f = f; best_c = idx; best_s = st.solved; }
      }
      w[idx] = ov;
    }
    if (best_c < 0) return -1;
    w[best_c] = 0;
    cur--;
    if (cur == target_c) {
      for (int i = 0; i < N; i++) out_puz[i] = w[i];
      *out_fit = best_f; *out_solv = best_s;
      return 0;
    }
  }
  return -1;
}

static void run_ton_exact_hybrid(int use_t64_local, u32 base_temp, int ex_mult_local) {
  u8 best_p[N], best_s[N], work[N], cand_p[N], found_sol[N];
  int best_c = 257;

  if (best_clues_value > 0 && best_clues_value < 257) {
    best_c = (int)best_clues_value;
    for (int i = 0; i < N; i++) { best_p[i] = puzzle_out[i]; best_s[i] = solution_out[i]; }
  }

  // Step 1: Initial best-of-4 low-UA4 grid dig (takes <0.15s)
  for (int tries = 0; best_c >= 257 && tries < 4 && !should_stop(); tries++) {
    u8 g[N], p[N];
    if (!fill_random_screened(g, cfg_ua_samples)) continue;
    stat_grids++;
    int dd = 1 + (int)rng_bounded(16);
    int c = (use_t64_local && (tries & 1)) ? construct_template_first(p, g, dd, 2) : dig_initial_logic(p, g, dd, 2);
    if (c < best_c) {
      best_c = c;
      for (int i = 0; i < N; i++) { best_p[i] = p[i]; best_s[i] = g[i]; }
    }
  }
  if (best_c >= 257 || should_stop()) return;
  mine_2digit_kempe(best_s);
  elite_add(best_s, best_p, best_c);
  if (use_t64_local) ton_align_tmpl(best_p);

  int cur_target = best_c - 1;
  ton_pop_n = 0;
  int gens_at_target = 0;
  LogicState base, tmp;

  while (!should_stop()) {
#ifndef __wasm__
    // Check if another island found a strictly better puzzle!
    if ((int)best_clues_value < best_c) {
      pthread_mutex_lock(&g_pub_mtx);
      if ((int)best_clues_value < best_c) {
        best_c = (int)best_clues_value;
        for (int i = 0; i < N; i++) { best_p[i] = puzzle_out[i]; best_s[i] = solution_out[i]; }
      }
      pthread_mutex_unlock(&g_pub_mtx);
      mine_2digit_kempe(best_s);
      if (use_t64_local) ton_align_tmpl(best_p);
      cur_target = best_c - 1;
      ton_pop_n = 0;
      gens_at_target = 0;
    }
#endif

    int gate_lvl = (cfg_gate_all && cur_target <= 73) ? 1 : 0;

    // Seed population if empty
    if (ton_pop_n == 0) {
      int direct_win = 0;
      // 1a. Seed from best_p (try all single-clue removals up to 24)
      u8 cl0[N]; int nc0 = 0;
      for (int i = 0; i < N; i++) if (best_p[i]) cl0[nc0++] = (u8)i;
      for (int i = 0; i < N; i++) work[i] = best_p[i];
      int lim0 = (nc0 < 28) ? nc0 : 28;
      for (int k = 0; k < lim0 && !should_stop(); k++) {
        int j = k + (int)rng_bounded((u32)(nc0 - k));
        u8 t = cl0[k]; cl0[k] = cl0[j]; cl0[j] = t;
        int idx = cl0[k]; u8 ov = work[idx]; work[idx] = 0;
        int r = (gate_lvl > 0) ? solve_logic_gated(work, gate_lvl, &tmp) : solve_logic(work, 2, &tmp);
        if (r == 1) {
          for (int i = 0; i < N; i++) { best_p[i] = work[i]; best_s[i] = tmp.val[i]; }
          best_c = minimize_v4(best_p, best_s, cur_target, 2);
          if (best_c <= 74) best_c = op_exact_21(best_p, best_s, best_c);
          stat_imp_ep++;
          elite_add(best_s, best_p, best_c);
          if (use_t64_local) ton_align_tmpl(best_p);
          cur_target = best_c - 1; ton_pop_n = 0; gens_at_target = 0;
          direct_win = 1;
          break;
        }
        if (r == 0) {
          u32 f = calc_sum_sq_cands(&tmp);
          if (cfg_exact_budget > 0 && cur_target <= cfg_exact_thresh && tmp.solved >= 180 && f <= 950) {
            if (solve_exact_from_state(&tmp, cfg_exact_budget * ex_mult_local, best_s, found_sol) == 1) {
              for (int i = 0; i < N; i++) { best_p[i] = work[i]; best_s[i] = found_sol[i]; }
              best_c = minimize_v4(best_p, best_s, cur_target, 2);
              if (best_c <= 74) best_c = op_exact_21(best_p, best_s, best_c);
              stat_imp_ep++;
              elite_add(best_s, best_p, best_c);
              if (use_t64_local) ton_align_tmpl(best_p);
              cur_target = best_c - 1; ton_pop_n = 0; gens_at_target = 0;
              direct_win = 1;
              break;
            }
          }
          ton_pop_insert(work, f, tmp.solved, base_temp);
        }
        work[idx] = ov;
      }
      if (direct_win) continue;

#ifndef __wasm__
      // 1b. Also seed from diverse shared elites!
      EliteEntry snap[ELITE_CAP];
      int nsnap = 0;
      pthread_mutex_lock(&g_pub_mtx);
      nsnap = g_shared_elite_count;
      for (int i = 0; i < nsnap; i++) snap[i] = g_shared_elite[i];
      pthread_mutex_unlock(&g_pub_mtx);
      for (int e = 0; e < nsnap && !should_stop(); e++) {
        if (snap[e].clues > cur_target + 3) continue;
        u32 f = 0; u16 sv = 0;
        int r = ton_strip_one(snap[e].puz, snap[e].clues, cur_target, gate_lvl, cand_p, &f, &sv, found_sol);
        if (r == 1) {
          for (int i = 0; i < N; i++) { best_p[i] = cand_p[i]; best_s[i] = found_sol[i]; }
          best_c = minimize_v4(best_p, best_s, cur_target, 2);
          if (best_c <= 74) best_c = op_exact_21(best_p, best_s, best_c);
          stat_imp_ep++;
          elite_add(best_s, best_p, best_c);
          if (use_t64_local) ton_align_tmpl(best_p);
          cur_target = best_c - 1; ton_pop_n = 0; gens_at_target = 0;
          direct_win = 1;
          break;
        } else if (r == 0) {
          ton_pop_insert(cand_p, f, sv, base_temp);
        }
      }
      if (direct_win) continue;
#endif
      if (ton_pop_n == 0) break;
    }

    // Periodic maintenance when stuck at cur_target
    gens_at_target++;
    stat_ep_gens++;
    if (gens_at_target % 250 == 0 && !should_stop()) {
      // Try drop-digit (every 1000 gens) or morph-hop + exact {-2,+1} sweep to inject fresh diversity!
      u8 mp[N], ms[N];
      for (int i = 0; i < N; i++) { mp[i] = best_p[i]; ms[i] = best_s[i]; }
      int mc = (cfg_drop_digit && best_c <= 72 && (gens_at_target % 1000 == 0))
               ? op_drop_digit(mp, ms, best_c, best_c + 1)
               : op_morph_hop(mp, ms, best_c, best_c + 1);
      if (mc < best_c) {
        for (int i = 0; i < N; i++) { best_p[i] = mp[i]; best_s[i] = ms[i]; }
        best_c = mc;
        elite_add(best_s, best_p, best_c);
        if (use_t64_local) ton_align_tmpl(best_p);
        cur_target = best_c - 1; ton_pop_n = 0; gens_at_target = 0;
        continue;
      }
      if (mc <= best_c + 1 && puz_hamming(mp, best_p) >= 6) {
        if (mc <= 74) {
          int rc = op_exact_21(mp, ms, mc);
          if (rc < best_c) {
            for (int i = 0; i < N; i++) { best_p[i] = mp[i]; best_s[i] = ms[i]; }
            best_c = rc;
            elite_add(best_s, best_p, best_c);
            if (use_t64_local) ton_align_tmpl(best_p);
            cur_target = best_c - 1; ton_pop_n = 0; gens_at_target = 0;
            continue;
          }
          mc = rc;
        }
        elite_add(ms, mp, mc);
        u32 f = 0; u16 sv = 0;
        int r = ton_strip_one(mp, mc, cur_target, gate_lvl, cand_p, &f, &sv, found_sol);
        if (r == 1) {
          for (int i = 0; i < N; i++) { best_p[i] = cand_p[i]; best_s[i] = found_sol[i]; }
          best_c = minimize_v4(best_p, best_s, cur_target, 2);
          stat_imp_ep++;
          elite_add(best_s, best_p, best_c);
          if (use_t64_local) ton_align_tmpl(best_p);
          cur_target = best_c - 1; ton_pop_n = 0; gens_at_target = 0;
          continue;
        } else if (r == 0) {
          ton_pop_insert(cand_p, f, sv, base_temp);
        }
      }
    }

    // Select an individual from ton_pop (2-way tournament, occasional random)
    int p1 = (int)rng_bounded((u32)ton_pop_n);
    int p2 = (int)rng_bounded((u32)ton_pop_n);
    int idx_p = (ton_pop[p1].fit <= ton_pop[p2].fit) ? p1 : p2;
    if ((gens_at_target & 7) == 0) idx_p = (int)rng_bounded((u32)ton_pop_n);
    TonIndiv *ind = &ton_pop[idx_p];

    for (int i = 0; i < N; i++) work[i] = ind->puz[i];
    u8 cl[N]; int nc = 0;
    int dcnt[17]; for (int d = 0; d <= 16; d++) dcnt[d] = 0;
    for (int i = 0; i < N; i++) if (work[i]) { cl[nc++] = (u8)i; dcnt[work[i]]++; }
    if (nc <= 1) continue;

    // Choose 1 clue to remove: 30% bias toward removing singleton/rare digit (encourages 15-digit puzzles!) or non-template clue
    int rem = cl[rng_bounded((u32)nc)];
    if ((rng_next() & 3) == 0) {
      int best_rem_sc = -1;
      for (int t = 0; t < 6; t++) {
        int c0 = cl[rng_bounded((u32)nc)];
        int sc0 = (dcnt[work[c0]] == 1 ? 6 : (dcnt[work[c0]] == 2 ? 3 : 0)) + (use_t64_local && !cur_tmpl[c0] ? 3 : 0);
        if (sc0 > best_rem_sc) { best_rem_sc = sc0; rem = c0; }
      }
    }
    work[rem] = 0;

    int br = (gate_lvl > 0) ? solve_logic_gated(work, gate_lvl, &base) : solve_logic(work, 2, &base);
    if (br == -1) continue;
    if (br == 1) {
      for (int i = 0; i < N; i++) { best_p[i] = work[i]; best_s[i] = base.val[i]; }
      best_c = minimize_v4(best_p, best_s, nc - 1, 2);
      if (best_c <= 74) best_c = op_exact_21(best_p, best_s, best_c);
      stat_imp_ep++;
      elite_add(best_s, best_p, best_c);
      if (use_t64_local) ton_align_tmpl(best_p);
      cur_target = best_c - 1; ton_pop_n = 0; gens_at_target = 0;
      continue;
    }

    // Collect unsolved cells
    u8 uns[N]; int nu = 0;
    for (int i = 0; i < N; i++) if (!base.val[i] && i != rem && pop16(base.cand[i]) >= 2) uns[nu++] = (u8)i;
    if (nu == 0) continue;

    // Sample 16 candidate replacements via fast incremental resume_logic!
    int best_cell = -1; u8 best_val = 0; u32 best_f = 0xFFFFFFFFu; u16 best_s_cnt = 0;
    int win = 0;
    int samp = (nu < 16) ? nu : 16;
    for (int k = 0; k < samp && !should_stop(); k++) {
      int j = k + (int)rng_bounded((u32)(nu - k));
      u8 t = uns[k]; uns[k] = uns[j]; uns[j] = t;
      int cell = uns[k];
      // Slight preference for template cells when use_t64_local
      if (use_t64_local && !cur_tmpl[cell] && (k + 1 < nu) && (rng_next() & 3) == 0) {
        int j2 = k + 1 + (int)rng_bounded((u32)(nu - k - 1));
        if (cur_tmpl[uns[j2]]) { cell = uns[j2]; uns[j2] = uns[k]; uns[k] = (u8)cell; }
      }
      u16 cm = base.cand[cell];
      u8 v = pick_rand_bit_val(cm);
      if (!v) continue;
      int rr = (gate_lvl > 0) ? resume_logic_gated(&base, cell, v, gate_lvl, &tmp)
                              : resume_logic(&base, cell, v, 2, &tmp);
      if (rr == -1) continue;
      if (rr == 1) {
        work[cell] = v;
        for (int i = 0; i < N; i++) { best_p[i] = work[i]; best_s[i] = tmp.val[i]; }
        best_c = minimize_v4(best_p, best_s, cur_target, 2);
        if (best_c <= 74) best_c = op_exact_21(best_p, best_s, best_c);
        stat_imp_ep++;
        elite_add(best_s, best_p, best_c);
        if (use_t64_local) ton_align_tmpl(best_p);
        cur_target = best_c - 1; ton_pop_n = 0; gens_at_target = 0;
        win = 1;
        break;
      }
      u32 f = calc_sum_sq_cands(&tmp);
      // THE SECRET WEAPON: Exact backtracking rescue for promising near-misses!
      u32 ex_fmax = (cur_target <= 66) ? 1150u : 950u;
      u16 ex_smin = (cur_target <= 66) ? 170u : 180u;
      if (cfg_exact_budget > 0 && cur_target <= cfg_exact_thresh && tmp.solved >= ex_smin && f <= ex_fmax) {
        if (solve_exact_from_state(&tmp, cfg_exact_budget * ex_mult_local, 0, found_sol) == 1) {
          work[cell] = v;
          for (int i = 0; i < N; i++) { best_p[i] = work[i]; best_s[i] = found_sol[i]; }
          best_c = minimize_v4(best_p, best_s, cur_target, 2);
          if (best_c <= 74) best_c = op_exact_21(best_p, best_s, best_c);
          stat_imp_ep++;
          elite_add(best_s, best_p, best_c);
          if (use_t64_local) ton_align_tmpl(best_p);
          cur_target = best_c - 1; ton_pop_n = 0; gens_at_target = 0;
          win = 1;
          break;
        }
      }
      if (f < best_f) { best_f = f; best_cell = cell; best_val = v; best_s_cnt = tmp.solved; }
    }
    if (win) continue;
    if (best_cell >= 0) {
      int accept = (best_f <= ind->fit) || (best_f <= ind->fit + ind->temp);
      if (accept) {
        work[best_cell] = best_val;
        if (best_f < ind->fit) { ind->stall = 0; ind->temp = base_temp; }
        else { ind->stall++; if (ind->stall > 18 && ind->temp < base_temp * 8) ind->temp += base_temp / 2; }
        for (int i = 0; i < N; i++) ind->puz[i] = work[i];
        ind->fit = best_f; ind->solved = best_s_cnt;
      } else {
        ind->stall++;
        if (ind->stall > 18 && ind->temp < base_temp * 10) ind->temp += base_temp / 2;
      }
    }
  }
}

static int min_sym180_v4(u8 *puz, const u8 *sol, int cur_c) {
  u8 pairs[128]; int np = 0;
  for (int i = 0; i < 128; i++) if (puz[i]) pairs[np++] = (u8)i;
  for (int i = np - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = pairs[i]; pairs[i] = pairs[j]; pairs[j] = t;
  }
  for (int k = 0; k < np && !should_stop(); k++) {
    int p = pairs[k], q = 255 - p;
    u8 vp = puz[p], vq = puz[q];
    puz[p] = 0; puz[q] = 0;
    if (solve_v4(puz, cur_c - 2, sol, 0, 0, 1) == 1) cur_c -= 2;
    else { puz[p] = vp; puz[q] = vq; }
  }
  return cur_c;
}

static int min_sym180_biased(u8 *puz, const u8 *is_new, const u8 *sol, int cur_c) {
  u8 old_p[128], new_p[128]; int no = 0, nn = 0;
  for (int i = 0; i < 128; i++) if (puz[i]) {
    if (is_new[i]) new_p[nn++] = (u8)i; else old_p[no++] = (u8)i;
  }
  for (int i = no - 1; i > 0; i--) { int j = (int)rng_bounded((u32)(i + 1)); u8 t = old_p[i]; old_p[i] = old_p[j]; old_p[j] = t; }
  for (int i = nn - 1; i > 0; i--) { int j = (int)rng_bounded((u32)(i + 1)); u8 t = new_p[i]; new_p[i] = new_p[j]; new_p[j] = t; }
  for (int k = 0; k < no && !should_stop(); k++) {
    int p = old_p[k], q = 255 - p; u8 vp = puz[p], vq = puz[q];
    puz[p] = 0; puz[q] = 0;
    if (solve_v4(puz, cur_c - 2, sol, 0, 0, 1) == 1) cur_c -= 2;
    else { puz[p] = vp; puz[q] = vq; }
  }
  for (int k = 0; k < nn && !should_stop(); k++) {
    int p = new_p[k], q = 255 - p; u8 vp = puz[p], vq = puz[q];
    puz[p] = 0; puz[q] = 0;
    if (solve_v4(puz, cur_c - 2, sol, 0, 0, 1) == 1) cur_c -= 2;
    else { puz[p] = vp; puz[q] = vq; }
  }
  return cur_c;
}

static int resume_sym180(const LogicState *base, int d, u8 v, int cur_c, const u8 *bsol, LogicState *out_st, u8 *out_sol) {
  stat_resumes++;
  *out_st = *base;
  out_st->l0_solved = 0; out_st->l1_solved = 0;
  u8 v2 = (u8)(17 - v);
  if (!logic_assign(out_st, d, v)) return -1;
  if (!logic_assign(out_st, 255 - d, v2)) return -1;
  int gate = (cur_c <= 74) ? ((cur_c <= 70) ? 2 : 1) : 0;
  int r = propagate_logic(out_st, 2);
  if (r == 0 && gate >= 1 && out_st->solved >= 155) r = propagate_logic(out_st, 3);
  if (r == 0 && gate >= 2 && out_st->solved >= 185) r = propagate_logic(out_st, 4);
  if (r == 1) {
    if (out_sol) { for (int i = 0; i < N; i++) out_sol[i] = out_st->val[i]; }
    return 1;
  }
  if (r == 0 && cfg_exact_budget > 0 && cur_c <= cfg_exact_thresh && out_st->solved >= cfg_exact_min_sol + 30) {
    int b = cfg_exact_budget >> 1; if (b < 16) b = 16;
    int re = solve_exact_from_state(out_st, b, bsol, out_sol);
    if (re == 1) return 1;
    if (re == -1) return -1;
  }
  return r;
}

static int sym180_1out1in(u8 *puz, u8 *sol, int cur_c, int max_tries) {
  u8 cl[128]; int nc = 0;
  int dcnt[17]; for (int d = 0; d <= 16; d++) dcnt[d] = 0;
  for (int i = 0; i < 128; i++) if (puz[i]) { cl[nc++] = (u8)i; dcnt[puz[i]]++; dcnt[puz[255 - i]]++; }
  for (int i = nc - 1; i > 0; i--) { int j = (int)rng_bounded((u32)(i + 1)); u8 t = cl[i]; cl[i] = cl[j]; cl[j] = t; }
  LogicState st_base, tmp; u8 new_sol[N];
  for (int t = 0; t < nc && t < max_tries && !should_stop(); t++) {
    int p = cl[t], q = 255 - p;
    if (tabu_clock - tabu_stamp[p] < 8 && (rng_next() & 3u) != 0u) continue;
    u8 vp = puz[p], vq = puz[q];
    puz[p] = 0; puz[q] = 0;
    int r = solve_v4(puz, cur_c - 2, sol, &st_base, new_sol, 1);
    if (r == 1) {
      int nc2 = min_sym180_v4(puz, sol, cur_c - 2);
      publish(puz, sol, nc2);
      return nc2;
    }
    if (r == 0) {
      u8 vd[256], vv[256]; u16 vhr[256]; int nv = 0;
      for (int d = 0; d < 128 && nv < 256; d++) {
        if (st_base.val[d] || st_base.val[255 - d]) continue;
        u16 cm = st_base.cand[d];
        u16 tm = (u16)(cm & (u16)(1u << (sol[d] - 1)));
        if (pop16(cm) <= 5) tm = cm;
        while (tm && nv < 256) {
          int bit = ctz16(tm); tm &= (u16)(tm - 1);
          u8 v = (u8)(bit + 1), v2 = (u8)(17 - v);
          if (d == p && v == vp) continue;
          if (!(st_base.cand[255 - d] & (u16)(1u << (v2 - 1)))) continue;
          if (resume_sym180(&st_base, d, v, cur_c, (v == sol[d]) ? sol : 0, &tmp, 0) == 1) {
            vd[nv] = (u8)d; vv[nv] = v; vhr[nv] = (u16)(tmp.l0_solved + tmp.l1_solved); nv++;
          }
        }
      }
      if (nv > 0) {
        int pick = 0, bsc = -999999;
        for (int k = 0; k < nv; k++) {
          int d = vd[k]; u8 v = vv[k];
          int sc = (int)vhr[k] + (int)(rng_next() & 63u);
          if (tabu_clock - tabu_stamp[d] < 20) sc -= 200;
          if (dcnt[v] == 0) sc -= 140;
          else if (dcnt[v] >= 6) sc -= 40;
          if (v != sol[d]) sc += 45;
          if (sc > bsc) { bsc = sc; pick = k; }
        }
        int d = vd[pick]; u8 v = vv[pick], v2 = (u8)(17 - v);
        puz[d] = v; puz[255 - d] = v2;
        if (v != sol[d]) {
          resume_sym180(&st_base, d, v, cur_c, 0, &tmp, new_sol);
          int sym_ok = 1;
          for (int i = 0; i < 128; i++) if (new_sol[i] + new_sol[255 - i] != 17) { sym_ok = 0; break; }
          if (sym_ok) { for (int i = 0; i < N; i++) sol[i] = new_sol[i]; stat_morphs++; }
          else { puz[d] = 0; puz[255 - d] = 0; puz[p] = vp; puz[q] = vq; continue; }
        }
        int nc2 = min_sym180_v4(puz, sol, cur_c);
        tabu_stamp[p] = ++tabu_clock; tabu_stamp[d] = tabu_clock;
        if (nc2 < cur_c) { stat_imp_11++; publish(puz, sol, nc2); }
        else stat_side_11++;
        return nc2;
      }
    }
    puz[p] = vp; puz[q] = vq;
  }
  return cur_c;
}

static int sym180_exact_21(u8 *puz, u8 *sol, int cur_c) {
  for (int d = 0; d < 128; d++)
    for (int v = 0; v <= 16; v++) R_cnt[d][v] = 0;
  u8 cl[128]; int nc = 0;
  for (int i = 0; i < 128; i++) if (puz[i]) cl[nc++] = (u8)i;
  LogicState st_p, tmp; u8 new_sol[N];
  for (int ci = 0; ci < nc && !should_stop(); ci++) {
    int p = cl[ci], q = 255 - p; u8 vp = puz[p], vq = puz[q];
    puz[p] = 0; puz[q] = 0;
    int r = solve_v4(puz, cur_c - 2, sol, &st_p, new_sol, 1);
    if (r == 1) {
      int nc2 = min_sym180_v4(puz, sol, cur_c - 2);
      stat_imp_21++; publish(puz, sol, nc2);
      return nc2;
    }
    if (r == 0) {
      for (int d = 0; d < 128; d++) {
        if (st_p.val[d] || st_p.val[255 - d]) continue;
        u16 cm = st_p.cand[d];
        u16 tm = (u16)(cm & (u16)(1u << (sol[d] - 1)));
        if (pop16(cm) <= 5) tm = cm;
        while (tm) {
          int bit = ctz16(tm); tm &= (u16)(tm - 1);
          u8 v = (u8)(bit + 1), v2 = (u8)(17 - v);
          if (d == p && v == vp) continue;
          if (!(st_p.cand[255 - d] & (u16)(1u << (v2 - 1)))) continue;
          if (resume_sym180(&st_p, d, v, cur_c, (v == sol[d]) ? sol : 0, &tmp, 0) == 1) {
            if (R_cnt[d][v] < 12) R_list[d][v][R_cnt[d][v]++] = (u8)p;
          }
        }
      }
    }
    puz[p] = vp; puz[q] = vq;
  }
  for (int d = 0; d < 128 && !should_stop(); d++) {
    if (puz[d]) continue;
    for (int v = 1; v <= 16; v++) {
      int cnt = R_cnt[d][v];
      if (cnt < 2) continue;
      u8 v2 = (u8)(17 - v);
      puz[d] = (u8)v; puz[255 - d] = v2;
      const u8 *bsol = (v == sol[d]) ? sol : 0;
      for (int i = 0; i < cnt; i++) {
        int p1 = R_list[d][v][i], q1 = 255 - p1; u8 vp1 = puz[p1], vq1 = puz[q1];
        puz[p1] = 0; puz[q1] = 0;
        for (int j = i + 1; j < cnt; j++) {
          int p2 = R_list[d][v][j], q2 = 255 - p2; u8 vp2 = puz[p2], vq2 = puz[q2];
          puz[p2] = 0; puz[q2] = 0;
          if (solve_v4(puz, cur_c - 2, bsol, &tmp, new_sol, 2) == 1) {
            int sym_ok = 1;
            if (v != sol[d]) {
              for (int k = 0; k < 128; k++) if (new_sol[k] + new_sol[255 - k] != 17) { sym_ok = 0; break; }
            }
            if (sym_ok) {
              if (v != sol[d]) { for (int k = 0; k < N; k++) sol[k] = new_sol[k]; stat_morphs++; }
              int nc2 = min_sym180_v4(puz, sol, cur_c - 2);
              stat_imp_21++; publish(puz, sol, nc2);
              return nc2;
            }
          }
          puz[p2] = vp2; puz[q2] = vq2;
        }
        puz[p1] = vp1; puz[q1] = vq1;
      }
      puz[d] = 0; puz[255 - d] = 0;
    }
  }
  return cur_c;
}

static int sym180_over_repair(u8 *puz, const u8 *sol, int cur_c) {
  u8 work[N], is_new[N];
  for (int i = 0; i < N; i++) { work[i] = puz[i]; is_new[i] = 0; }
  u8 empty[128]; int ne = 0;
  for (int i = 0; i < 128; i++) if (!work[i]) empty[ne++] = (u8)i;
  int r = 2 + (int)rng_bounded(4);
  int added = 0;
  for (int k = 0; k < r && ne > 0; k++) {
    int j = (int)rng_bounded((u32)ne); int p = empty[j]; empty[j] = empty[--ne];
    work[p] = sol[p]; work[255 - p] = sol[255 - p];
    is_new[p] = 1; is_new[255 - p] = 1; added += 2;
  }
  int nc2 = min_sym180_biased(work, is_new, sol, cur_c + added);
  if (nc2 <= cur_c) {
    for (int i = 0; i < N; i++) puz[i] = work[i];
    if (nc2 < cur_c) { stat_imp_over++; publish(puz, sol, nc2); }
    return nc2;
  }
  return cur_c;
}

static int dig_sym180_deep(u8 *puz, u8 *sol) {
  for (int i = 0; i < N; i++) puz[i] = sol[i];
  int cur_c = N;
  u8 dp[8] = {1,2,3,4,5,6,7,8};
  for (int i = 7; i > 0; i--) { int j = (int)rng_bounded((u32)(i + 1)); u8 t = dp[i]; dp[i] = dp[j]; dp[j] = t; }
  for (int di = 0; di < 8 && !should_stop(); di++) {
    u8 d1 = dp[di], d2 = (u8)(17 - d1);
    u8 pairs[16]; int np = 0;
    for (int i = 0; i < 128; i++) if (puz[i] == d1 || puz[i] == d2) pairs[np++] = (u8)i;
    for (int i = np - 1; i > 0; i--) { int j = (int)rng_bounded((u32)(i + 1)); u8 t = pairs[i]; pairs[i] = pairs[j]; pairs[j] = t; }
    for (int k = 0; k < np && !should_stop(); k++) {
      int p = pairs[k], q = 255 - p; u8 vp = puz[p], vq = puz[q];
      puz[p] = 0; puz[q] = 0;
      if (solve_logic(puz, 2, 0) == 1) cur_c -= 2;
      else { puz[p] = vp; puz[q] = vq; }
    }
  }
  publish(puz, sol, cur_c);

  int stall = 0, best_c = cur_c;
  for (int it = 0; it < 900 && !should_stop(); it++) {
    int max_st = (best_c <= 70) ? 140 : ((best_c <= 74) ? 90 : 48);
    if (stall >= max_st) break;
    int nc = cur_c;
    if ((it % 3) != 2) nc = sym180_1out1in(puz, sol, cur_c, 10);
    else nc = sym180_over_repair(puz, sol, cur_c);
    if (nc <= 78 && stall > 0 && (stall % 10 == 0) && !should_stop()) {
      for (int rep = 0; rep < 3 && !should_stop(); rep++) {
        int pc = sym180_exact_21(puz, sol, nc);
        if (pc < nc) nc = pc; else break;
      }
    }
    if (nc < best_c) { best_c = nc; stall = 0; }
    else stall++;
    cur_c = nc;
  }
  cur_c = minimize_v4(puz, sol, cur_c, 1);
  publish(puz, sol, cur_c);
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
__attribute__((export_name("reset_search_state")))
#endif
void reset_search_state(void) {
  best_clues_value = 257;
  local_best_clues = 257;
  elite_count = 0;
  search_started = 0;
  seed_puzzle_done = 0;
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
  int resume = search_started && best_clues_value > 0 && best_clues_value < 257;
#ifdef __wasm__
  if (!resume) best_clues_value = 257;
#endif
  if (!resume) {
    local_best_clues = 257;
    elite_count = 0;
    tabu_clock = 1;
    for (int i = 0; i < N; i++) tabu_stamp[i] = 0;
  }
  stop_cache = 0;
  stop_checks = 0;
  search_start_ms = host_now_ms();
  search_started = 1;

  u8 sol[N], puz[N];
  int have_seeded = 0, seeded_c = 256;

  if (!resume && seed_mode == 2 && !seed_puzzle_done) {
    seed_puzzle_done = 1;
    int ok = 1;
    for (int i = 0; i < N; i++) {
      if (seed_solution[i] < 1 || seed_solution[i] > 16) ok = 0;
      sol[i] = seed_solution[i];
      puz[i] = (seed_puzzle[i] >= 1 && seed_puzzle[i] <= 16) ? seed_puzzle[i] : 0;
    }
    if (ok && grid_ok(sol)) {
      int sc = clue_total(puz);
      if (sc > 0 && solve_v4(puz, sc, sol, 0, 0, 4) == 1) {
        mine_2digit_kempe(sol);
        seeded_c = minimize_v4(puz, sol, sc, 4);
        publish(puz, sol, seeded_c);
        elite_add(sol, puz, seeded_c);
        have_seeded = 1;
      }
    }
  } else if (!resume && seed_mode == 1) {
    for (int i = 0; i < N; i++) sol[i] = seed_solution[i];
    if (grid_ok(sol)) {
      mine_2digit_kempe(sol);
      int dd = 1 + (int)rng_bounded(16);
      seeded_c = dig_initial_logic(puz, sol, dd, 2);
      publish(puz, sol, seeded_c);
      elite_add(sol, puz, seeded_c);
      have_seeded = 1;
    }
  }
  if (have_seeded) resume = 1;

  // Island role (v5 hybrid: 0 = Ton+Exact T64, 1 = Ton+Exact Hot Unbiased, 2 = v4 Deep Local-Search Intensifier)
  int island = cfg_islands ? (int)((tid - 1) % 3) : 0;
  if (cfg_hybrid_ton && (seed_mode == 0 || best_clues_value < 257)) {
    if (cfg_nthreads == 1 || island == 0) {
      run_ton_exact_hybrid(cfg_t64, 18, 1);
      return;
    } else if (island == 1) {
      run_ton_exact_hybrid(0, 32, 2);
      return;
    }
  }

  int lahc_hist[128];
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
    } else if ((elite_count >= 2 || (g_shared_elite_count > 0 && (island != 2 || outer % 3 != 1))) &&
               ((island == 2) ? (outer % 3 != 1) : (outer == 1 ? (g_shared_elite_count > 0) : (outer % 9 != 1)))) {
#else
    } else if (elite_count >= 2 && (outer % 5 != 1)) {
#endif
      int loaded_shared = 0;
#ifndef __wasm__
      if (g_shared_elite_count > 0 && ((island != 2) || ((outer & 1) == 0))) {
        pthread_mutex_lock(&g_pub_mtx);
        if (g_shared_elite_count > 0) {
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
      if ((outer & 1) == 0) c = royle_swap_logic(sol, puz, c);
    } else {
      if (((outer & 1) == 0 || island == 2) && fill_sym180_one(sol)) {
        mine_2digit_kempe(sol);
        c = dig_sym180_deep(puz, sol);
        mine_2digit_kempe(sol);
      } else {
        if (!fill_random_screened(sol, cfg_ua_samples)) continue;
        stat_grids++;
        mine_2digit_kempe(sol);
        int dd = 1 + (int)rng_bounded(16);
        if (cfg_t64 && (outer & 1)) c = construct_template_first(puz, sol, dd, 2);
        else c = (outer & 1) ? construct_bottom_up(puz, sol, dd, 2) : dig_initial_logic(puz, sol, dd, 2);
      }
      elite_add(sol, puz, c);
    }

    // Initialize LAHC history for this trajectory
    int L = cfg_lahc_len;
    if (L > 128) L = 128;
    if (cfg_islands && L > 0) {
      if (island == 0) L = (L * 2) / 3;
      else if (island == 1) L = (L * 3) / 2;
      if (L < 10) L = 10;
      if (L > 128) L = 128;
    }
    int cur_E = calc_energy(puz, c, eval_headroom(puz, c));
    for (int i = 0; i < L; i++) lahc_hist[i] = cur_E + 1000; // allow initial +1 basin hop!

    int stall = 0;
    int local_best = c;
    u8 best_puz[N], best_sol[N];
    for (int i = 0; i < N; i++) { best_puz[i] = puz[i]; best_sol[i] = sol[i]; }

    for (int it = 0; it < 4000 && !should_stop(); it++) {
      int max_stall = (local_best <= 66) ? 500 : ((local_best <= 69) ? 320 : ((local_best <= 71) ? 180 : 110));
      if (stall >= max_stall) break;

      u8 save_puz[N], save_sol[N];
      for (int i = 0; i < N; i++) { save_puz[i] = puz[i]; save_sol[i] = sol[i]; }

      // Determine ceiling for uphill proposals (LAHC allows up to local_best+2; greedy allows +1 only on deep stall)
      int max_up = (L > 0) ? (local_best + ((stall >= 40) ? 2 : 1)) : (c + ((stall >= 25 && c <= local_best + 1) ? 1 : 0));
      int nc = c;
      int phase = it % 8;

      if (phase == 0 || phase == 2 || phase == 5) {
        nc = logic_1out1in(puz, sol, c, 12);
      } else if (phase == 1) {
        nc = op_over_repair(puz, sol, c, max_up);
      } else if (phase == 3) {
        if (cfg_morph_hop && (island == 1 || (it % 16 == 3))) {
          nc = op_morph_hop(puz, sol, c, max_up);
        } else {
          nc = logic_lns_ruin(puz, sol, c, max_up);
        }
      } else if (phase == 4) {
        if (cfg_drop_digit && (c <= 74)) {
          nc = op_drop_digit(puz, sol, c, max_up);
        } else {
          nc = logic_1out1in(puz, sol, c, 12);
        }
      } else if (phase == 6) {
        int rk = 2 + (int)rng_bounded(3);
        nc = op_reheat_quench(puz, sol, c, rk, max_up);
      } else {
        // phase 7: morph_hop or LNS
        nc = cfg_morph_hop ? op_morph_hop(puz, sol, c, max_up) : logic_lns_ruin(puz, sol, c, max_up);
      }

      // LAHC acceptance check (when L > 0 and move changed state and didn't strictly improve clues)
      if (L > 0 && nc != c && nc > local_best) {
        int new_E = calc_energy(puz, nc, eval_headroom(puz, nc));
        int v_idx = it % L;
        if (new_E <= lahc_hist[v_idx] || new_E <= cur_E) {
          cur_E = new_E;
        } else {
          // Reject uphill move
          for (int i = 0; i < N; i++) { puz[i] = save_puz[i]; sol[i] = save_sol[i]; }
          nc = c;
        }
        if (cur_E < lahc_hist[v_idx]) lahc_hist[v_idx] = cur_E;
      } else if (L > 0) {
        int new_E = calc_energy(puz, nc, eval_headroom(puz, nc));
        int v_idx = it % L;
        cur_E = new_E;
        if (cur_E < lahc_hist[v_idx]) lahc_hist[v_idx] = cur_E;
      }

      // Stall-triggered Exact R[d,v] {-2,+1} + Ton Sum|C|^2 EP + Deep L5 Nishio + ExactL2(4x budget) polish!
      int sweep_mod = (island == 0) ? ((nc <= 69) ? 10 : 18) : ((nc <= 69) ? 15 : 24);
      if (nc <= 74 && stall > 0 && (stall % sweep_mod == 0) && !should_stop()) {
        for (int rep = 0; rep < 3 && !should_stop(); rep++) {
          int pc = op_exact_21(puz, sol, nc);
          if (pc < nc) nc = pc; else break;
        }
        if (cfg_ton_ep > 0 && !should_stop()) {
          int ep_g = (cfg_islands && island == 2 && nc <= 70) ? (cfg_ton_ep * 4) : cfg_ton_ep;
          for (int rep = 0; rep < 3 && !should_stop(); rep++) {
            int pc = op_ton_ep(puz, sol, nc, ep_g);
            if (pc < nc) nc = pc; else break;
          }
        }
        int pc2 = minimize_logic(puz, nc, 5);
        if (pc2 < nc) { nc = pc2; publish(puz, sol, nc); }
        if (cfg_exact_budget > 0 && nc <= cfg_exact_thresh) {
          int pc3 = minimize_v4(puz, sol, nc, 4);
          if (pc3 < nc) { nc = pc3; publish(puz, sol, nc); }
        }
      }

      if (nc < local_best) {
        local_best = nc;
        stall = 0;
        for (int i = 0; i < N; i++) { best_puz[i] = puz[i]; best_sol[i] = sol[i]; }
        elite_add(sol, puz, nc);
        if (L > 0) {
          cur_E = calc_energy(puz, nc, eval_headroom(puz, nc));
          for (int i = 0; i < L; i++) if (lahc_hist[i] > cur_E + 1000) lahc_hist[i] = cur_E + 1000;
        }
      } else {
        stall++;
      }
      c = nc;

      if (!seed_mode && stall > 0 && (stall % 30 == 0)) {
        int rc = royle_swap_logic(sol, puz, c);
        if (rc < local_best) {
          local_best = rc; stall = 0;
          for (int i = 0; i < N; i++) { best_puz[i] = puz[i]; best_sol[i] = sol[i]; }
          elite_add(sol, puz, rc);
        }
        c = rc;
      }
    }
    elite_add(best_sol, best_puz, local_best);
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
  return (host_now_ms() - cli_t0) >= cli_limit_ms;
}
static void host_breakthrough(int clues, int elapsed_ms) {
  int dcnt[17]; for (int d = 0; d <= 16; d++) dcnt[d] = 0;
  for (int i = 0; i < N; i++) if (puzzle_out[i]) dcnt[puzzle_out[i]]++;
  int nz = 0; for (int d = 1; d <= 16; d++) if (dcnt[d] > 0) nz++;
  printf("  [t=%7.2fs] NEW BEST: %d clues (digits=%d, logic=%llu, resumes=%llu, ex_res=%llu, imp11=%llu, imp21=%llu, impDrop=%llu, impMhop=%llu, impEP=%llu, morphs=%llu)\n",
         elapsed_ms / 1000.0, clues, nz,
         (unsigned long long)stat_logic_calls, (unsigned long long)stat_resumes,
         (unsigned long long)stat_exact_rescues,
         (unsigned long long)stat_imp_11, (unsigned long long)stat_imp_21,
         (unsigned long long)stat_imp_drop, (unsigned long long)stat_imp_mhop,
         (unsigned long long)stat_imp_ep,
         (unsigned long long)stat_morphs);
  fflush(stdout);
  if (cfg_save_best) {
    FILE *fp = fopen(cfg_save_best, "a");
    if (fp) {
      fprintf(fp, "CLUES: %d (t=%.2fs)\nPUZ: ", clues, elapsed_ms / 1000.0);
      for (int i = 0; i < N; i++) {
        u8 v = puzzle_out[i];
        fputc(v == 0 ? '.' : (v <= 9 ? ('0' + v) : ('A' + v - 10)), fp);
      }
      fprintf(fp, "\nSOL: ");
      for (int i = 0; i < N; i++) {
        u8 v = solution_out[i];
        fputc(v <= 9 ? ('0' + v) : ('A' + v - 10), fp);
      }
      fprintf(fp, "\n\n");
      fflush(fp);
      fclose(fp);
    }
  }
}

typedef struct { u32 seed_lo, seed_hi, tid; } WorkerArg;
static u64 g_tot_logic=0, g_tot_res=0, g_tot_i11=0, g_tot_i21=0, g_tot_io=0, g_tot_il=0, g_tot_idrop=0, g_tot_imhop=0, g_tot_morph=0, g_tot_grids=0;
static u64 g_tot_ex_calls=0, g_tot_ex_res=0, g_tot_ex_to=0, g_tot_sdrop=0;
static u64 g_tot_iep=0, g_tot_epg=0;

static void *worker_main(void *arg) {
  WorkerArg *wa = (WorkerArg *)arg;
  run_search(wa->seed_lo, wa->seed_hi, wa->tid);
  pthread_mutex_lock(&g_pub_mtx);
  g_tot_logic += stat_logic_calls; g_tot_res += stat_resumes;
  g_tot_i11 += stat_imp_11; g_tot_i21 += stat_imp_21;
  g_tot_io += stat_imp_over; g_tot_il += stat_imp_lns;
  g_tot_idrop += stat_imp_drop; g_tot_sdrop += stat_side_drop; g_tot_imhop += stat_imp_mhop;
  g_tot_morph += stat_morphs; g_tot_grids += stat_grids;
  g_tot_ex_calls += stat_exact_calls; g_tot_ex_res += stat_exact_rescues; g_tot_ex_to += stat_exact_timeouts;
  g_tot_iep += stat_imp_ep; g_tot_epg += stat_ep_gens;
  pthread_mutex_unlock(&g_pub_mtx);
  return NULL;
}

static int parse_ch(char c) {
  if (c >= '1' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'G') return c - 'A' + 10;
  return 0;
}

int main(int argc, char **argv) {
  double secs = (argc >= 2) ? atof(argv[1]) : 30.0;
  u64 seed = (argc >= 3) ? strtoull(argv[2], NULL, 10) : 42ULL;
  int nthreads = (argc >= 4) ? atoi(argv[3]) : 1;
  if (nthreads < 1) nthreads = 1;
  if (nthreads > 32) nthreads = 32;
  cfg_nthreads = nthreads;

  for (int a = 4; a < argc; a++) {
    if (strcmp(argv[a], "--no-gate-all") == 0) cfg_gate_all = 0;
    else if (strcmp(argv[a], "--gate-all") == 0) cfg_gate_all = 1;
    else if (strcmp(argv[a], "--exact") == 0 && a + 1 < argc) cfg_exact_budget = atoi(argv[++a]);
    else if (strcmp(argv[a], "--exact-thresh") == 0 && a + 1 < argc) cfg_exact_thresh = atoi(argv[++a]);
    else if (strcmp(argv[a], "--exact-min-sol") == 0 && a + 1 < argc) cfg_exact_min_sol = atoi(argv[++a]);
    else if (strcmp(argv[a], "--lahc") == 0 && a + 1 < argc) cfg_lahc_len = atoi(argv[++a]);
    else if (strcmp(argv[a], "--no-drop-digit") == 0) cfg_drop_digit = 0;
    else if (strcmp(argv[a], "--drop-digit") == 0) cfg_drop_digit = 1;
    else if (strcmp(argv[a], "--no-morph-hop") == 0) cfg_morph_hop = 0;
    else if (strcmp(argv[a], "--morph-hop") == 0) cfg_morph_hop = 1;
    else if (strcmp(argv[a], "--no-islands") == 0) cfg_islands = 0;
    else if (strcmp(argv[a], "--islands") == 0) cfg_islands = 1;
    else if (strcmp(argv[a], "--ton-ep") == 0 && a + 1 < argc) cfg_ton_ep = atoi(argv[++a]);
    else if (strcmp(argv[a], "--t64") == 0) cfg_t64 = 1;
    else if (strcmp(argv[a], "--no-t64") == 0) cfg_t64 = 0;
    else if (strcmp(argv[a], "--ua-samples") == 0 && a + 1 < argc) cfg_ua_samples = atoi(argv[++a]);
    else if (strcmp(argv[a], "--hybrid-ton") == 0) cfg_hybrid_ton = 1;
    else if (strcmp(argv[a], "--no-hybrid-ton") == 0) cfg_hybrid_ton = 0;
    else if (strcmp(argv[a], "--save-best") == 0 && a + 1 < argc) cfg_save_best = argv[++a];
    else if (strcmp(argv[a], "--free-seed") == 0 && a + 2 < argc) {
      const char *ps = argv[++a], *ss = argv[++a];
      u8 sp[N], ssol[N]; int sc = 0;
      for (int i = 0; i < N; i++) {
        sp[i] = (u8)parse_ch(ps[i]); ssol[i] = (u8)parse_ch(ss[i]);
        if (sp[i]) sc++;
      }
      init_geometry();
      if (grid_ok(ssol) && sc > 0) {
        best_clues_value = (u32)sc;
        for (int i = 0; i < N; i++) { puzzle_out[i] = sp[i]; solution_out[i] = ssol[i]; }
        g_shared_elite_count = 1;
        for (int i = 0; i < N; i++) { g_shared_elite[0].puz[i] = sp[i]; g_shared_elite[0].sol[i] = ssol[i]; }
        g_shared_elite[0].clues = sc;
        printf("Loaded FREE-MORPH warm-start seed: %d clues\n", sc);
      }
    }
  }

  cli_t0 = host_now_ms();
  cli_limit_ms = secs * 1000.0;
  printf("=== search_classic16_v5 (%d threads, %.0fs, seed=%llu | gate=%d exact=%d(<=%d) lahc=%d drop=%d mhop=%d ua=%d hyb=%d isl=%d ep=%d t64=%d) ===\n",
         nthreads, secs, (unsigned long long)seed, cfg_gate_all, cfg_exact_budget, cfg_exact_thresh,
         cfg_lahc_len, cfg_drop_digit, cfg_morph_hop, cfg_ua_samples, cfg_hybrid_ton, cfg_islands, cfg_ton_ep, cfg_t64);
  fflush(stdout);

  pthread_t th[32]; WorkerArg args[32];
  for (int t = 0; t < nthreads; t++) {
    args[t].seed_lo = (u32)(seed & 0xFFFFFFFFULL);
    args[t].seed_hi = (u32)(seed >> 32);
    args[t].tid = (u32)(t + 1);
    pthread_create(&th[t], NULL, worker_main, &args[t]);
  }
  for (int t = 0; t < nthreads; t++) pthread_join(th[t], NULL);

  double el = (host_now_ms() - cli_t0) / 1000.0;
  printf("DONE %.2fs | best=%u clues | grids=%llu | logic=%llu (%.0f/s) | resumes=%llu (%.0f/s) | exact=%llu(res=%llu,to=%llu) | imp11=%llu imp21=%llu impOver=%llu impLNS=%llu impDrop=%llu(side=%llu) impMhop=%llu impEP=%llu(gens=%llu) morphs=%llu\n",
         el, best_clues_value, (unsigned long long)g_tot_grids,
         (unsigned long long)g_tot_logic, g_tot_logic / (el > 0.001 ? el : 0.001),
         (unsigned long long)g_tot_res, g_tot_res / (el > 0.001 ? el : 0.001),
         (unsigned long long)g_tot_ex_calls, (unsigned long long)g_tot_ex_res, (unsigned long long)g_tot_ex_to,
         (unsigned long long)g_tot_i11, (unsigned long long)g_tot_i21,
         (unsigned long long)g_tot_io, (unsigned long long)g_tot_il,
         (unsigned long long)g_tot_idrop, (unsigned long long)g_tot_sdrop, (unsigned long long)g_tot_imhop,
         (unsigned long long)g_tot_iep, (unsigned long long)g_tot_epg,
         (unsigned long long)g_tot_morph);
  if (best_clues_value < 257) {
    printf("PUZ: ");
    for (int i = 0; i < N; i++) {
      u8 v = puzzle_out[i];
      putchar(v == 0 ? '.' : (v <= 9 ? ('0' + v) : ('A' + v - 10)));
    }
    printf("\nSOL: ");
    for (int i = 0; i < N; i++) {
      u8 v = solution_out[i];
      putchar(v <= 9 ? ('0' + v) : ('A' + v - 10));
    }
    printf("\n");
  }
  return 0;
}
#endif
