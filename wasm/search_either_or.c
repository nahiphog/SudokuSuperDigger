// Continuous minimal border-clue search for Either Or Sudoku.
// 144 borders, 288 clue bits, digits stored as 0..8 internally.

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

__attribute__((import_module("env"), import_name("host_now_ms")))
double host_now_ms(void);
__attribute__((import_module("env"), import_name("host_should_stop")))
int host_should_stop(void);
__attribute__((import_module("env"), import_name("host_breakthrough")))
void host_breakthrough(int clues, int elapsed_ms);

#define MAX_UA 2048

typedef struct {
  int a, b;
  int is_intra;
  int common_peers[14];
  int common_cnt;
} BorderDef;

typedef struct {
  u64 w[5];
} Mask288;

typedef struct {
  u16 cand[81];
  u8 val[81];
  int assigned;
} State;

typedef struct {
  int a, b;
  u16 mask;
} ActiveBorder;

static BorderDef BORDERS[144];
static int PEERS[81][20];
static int UNITS[27][9];
static int CELL_BOX[81];
static int IS_PEER[81][81];

static u8 puzzle_out[144];
static u8 solution_out[81];
static u32 best_clues_value = 145;
static u8 seed_solution[81];
static u8 seed_puzzle[144];
static int seed_mode;
static u8 seed_best_sol[81];
static u8 seed_best_puz[144];
static int seed_have_best;
static int seed_gens;

static u64 rng_state;
static u32 stop_cache;
static u32 stop_checks;

static Mask288 ua_hits[MAX_UA];
static int ua_count;
static int ua_next;

static u8 popcnt16(u16 x) {
  u8 n = 0;
  while (x) {
    n++;
    x = (u16)(x & (u16)(x - 1));
  }
  return n;
}

static u8 ctz16(u16 x) {
  u8 n = 0;
  while (x && (x & 1) == 0) {
    x >>= 1;
    n++;
  }
  return n;
}

void *memcpy(void *dst, const void *src, unsigned long n) {
  u8 *d = (u8 *)dst;
  const u8 *s = (const u8 *)src;
  for (unsigned long i = 0; i < n; i++) d[i] = s[i];
  return dst;
}

void *memset(void *dst, int value, unsigned long n) {
  u8 *d = (u8 *)dst;
  for (unsigned long i = 0; i < n; i++) d[i] = (u8)value;
  return dst;
}

static void copy_bytes(u8 *dst, const u8 *src, int n) {
  for (int i = 0; i < n; i++) dst[i] = src[i];
}

static int same_bytes(const u8 *a, const u8 *b, int n) {
  for (int i = 0; i < n; i++) if (a[i] != b[i]) return 0;
  return 1;
}

static u64 rng_next(void) {
  u64 z = (rng_state += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31);
}

static int rng_int(int n) { return n ? (int)(rng_next() % (u64)n) : 0; }

static int should_stop(void) {
  if (stop_cache) return 1;
  if ((++stop_checks & 255u) == 0 && host_should_stop()) stop_cache = 1;
  return (int)stop_cache;
}

static Mask288 m288_zero(void) {
  Mask288 m;
  m.w[0] = m.w[1] = m.w[2] = m.w[3] = m.w[4] = 0;
  return m;
}

static Mask288 m288_all(void) {
  Mask288 m;
  m.w[0] = m.w[1] = m.w[2] = m.w[3] = ~0ULL;
  m.w[4] = (1ULL << 32) - 1ULL;
  return m;
}

static void m288_set(Mask288 *m, int bit) { m->w[bit >> 6] |= 1ULL << (bit & 63); }
static void m288_clr(Mask288 *m, int bit) { m->w[bit >> 6] &= ~(1ULL << (bit & 63)); }
static int m288_test(const Mask288 *m, int bit) { return (int)((m->w[bit >> 6] >> (bit & 63)) & 1ULL); }

static int m288_intersects(const Mask288 *a, const Mask288 *b) {
  return ((a->w[0] & b->w[0]) | (a->w[1] & b->w[1]) | (a->w[2] & b->w[2]) | (a->w[3] & b->w[3]) | (a->w[4] & b->w[4])) != 0;
}

static int m288_is_zero(const Mask288 *a) {
  return (a->w[0] | a->w[1] | a->w[2] | a->w[3] | a->w[4]) == 0;
}

static void m288_and_eq(Mask288 *a, const Mask288 *b) {
  a->w[0] &= b->w[0];
  a->w[1] &= b->w[1];
  a->w[2] &= b->w[2];
  a->w[3] &= b->w[3];
  a->w[4] &= b->w[4];
}

static int m288_popcnt(const Mask288 *a) {
  int n = 0;
  for (int i = 0; i < 5; i++) {
    u64 x = a->w[i];
    while (x) {
      n++;
      x &= x - 1;
    }
  }
  return n;
}

static int m288_eq(const Mask288 *a, const Mask288 *b) {
  return a->w[0] == b->w[0] && a->w[1] == b->w[1] && a->w[2] == b->w[2] && a->w[3] == b->w[3] && a->w[4] == b->w[4];
}

static void init_tables(void) {
  for (int c = 0; c < 81; c++) {
    int r = c / 9, col = c % 9;
    CELL_BOX[c] = (r / 3) * 3 + (col / 3);
  }
  for (int i = 0; i < 9; i++) {
    for (int j = 0; j < 9; j++) {
      UNITS[i][j] = i * 9 + j;
      UNITS[9 + i][j] = j * 9 + i;
      int br = (i / 3) * 3, bc = (i % 3) * 3;
      UNITS[18 + i][j] = (br + j / 3) * 9 + (bc + j % 3);
    }
  }
  for (int c = 0; c < 81; c++) {
    for (int p = 0; p < 81; p++) IS_PEER[c][p] = 0;
    int r = c / 9, col = c % 9;
    int br = (r / 3) * 3, bc = (col / 3) * 3;
    int seen[81];
    for (int i = 0; i < 81; i++) seen[i] = 0;
    seen[c] = 1;
    int k = 0;
    for (int i = 0; i < 9; i++) {
      int p1 = r * 9 + i;
      if (!seen[p1]) {
        seen[p1] = 1;
        PEERS[c][k++] = p1;
        IS_PEER[c][p1] = 1;
      }
      int p2 = i * 9 + col;
      if (!seen[p2]) {
        seen[p2] = 1;
        PEERS[c][k++] = p2;
        IS_PEER[c][p2] = 1;
      }
    }
    for (int rr = br; rr < br + 3; rr++) {
      for (int cc = bc; cc < bc + 3; cc++) {
        int p = rr * 9 + cc;
        if (!seen[p]) {
          seen[p] = 1;
          PEERS[c][k++] = p;
          IS_PEER[c][p] = 1;
        }
      }
    }
  }
  int idx = 0;
  for (int r = 0; r < 9; r++) {
    for (int c = 0; c < 8; c++, idx++) {
      int a = r * 9 + c, b = a + 1;
      BORDERS[idx].a = a;
      BORDERS[idx].b = b;
      BORDERS[idx].is_intra = CELL_BOX[a] == CELL_BOX[b];
      int k = 0;
      for (int w = 0; w < 81; w++) {
        if (w != a && w != b && IS_PEER[w][a] && IS_PEER[w][b]) BORDERS[idx].common_peers[k++] = w;
      }
      BORDERS[idx].common_cnt = k;
    }
  }
  for (int c = 0; c < 9; c++) {
    for (int r = 0; r < 8; r++, idx++) {
      int a = r * 9 + c, b = (r + 1) * 9 + c;
      BORDERS[idx].a = a;
      BORDERS[idx].b = b;
      BORDERS[idx].is_intra = CELL_BOX[a] == CELL_BOX[b];
      int k = 0;
      for (int w = 0; w < 81; w++) {
        if (w != a && w != b && IS_PEER[w][a] && IS_PEER[w][b]) BORDERS[idx].common_peers[k++] = w;
      }
      BORDERS[idx].common_cnt = k;
    }
  }
}

static int assign_cell(State *st, int c, u16 m) {
  st->cand[c] = m;
  st->val[c] = ctz16(m);
  st->assigned++;
  u16 inv = (u16)(~m);
  for (int i = 0; i < 20; i++) {
    int q = PEERS[c][i];
    u16 cq = (u16)(st->cand[q] & inv);
    if (!cq) return 0;
    st->cand[q] = cq;
  }
  return 1;
}

static ActiveBorder active_borders[144];
static int active_count;
static const u8 *solve_S;
static u8 *solve_alt;
static u32 solve_nodes;
static int solve_stopped;

static int propagate(State *st) {
  int changed = 1;
  while (changed) {
    if (should_stop()) {
      solve_stopped = 1;
      return 0;
    }
    changed = 0;
    for (int c = 0; c < 81; c++) {
      if (st->val[c] == 255) {
        u16 m = st->cand[c];
        if (!m) return 0;
        if ((m & (u16)(m - 1)) == 0) {
          if (!assign_cell(st, c, m)) return 0;
          changed = 1;
        }
      }
    }
    for (int i = 0; i < active_count; i++) {
      int a = active_borders[i].a, b = active_borders[i].b;
      u16 bm = active_borders[i].mask;
      u16 ca = st->cand[a], cb = st->cand[b];
      if (!(ca & bm)) {
        if (!(cb & bm)) return 0;
        if (cb != bm) {
          if (st->val[b] == 255) {
            if (!assign_cell(st, b, bm)) return 0;
            changed = 1;
          } else return 0;
        }
      } else if (!(cb & bm)) {
        if (ca != bm) {
          if (st->val[a] == 255) {
            if (!assign_cell(st, a, bm)) return 0;
            changed = 1;
          } else return 0;
        }
      }
    }
    if (changed) continue;
    for (int u = 0; u < 27; u++) {
      const int *cells = UNITS[u];
      u16 once = 0, twice = 0;
      for (int k = 0; k < 9; k++) {
        u16 m = st->cand[cells[k]];
        twice = (u16)(twice | (once & m));
        once = (u16)(once | m);
      }
      if (once != 0x1FF) return 0;
      u16 singles = (u16)(once & (u16)(~twice));
      if (!singles) continue;
      for (int k = 0; k < 9; k++) {
        int c = cells[k];
        if (st->val[c] == 255) {
          u16 f = (u16)(st->cand[c] & singles);
          if (f) {
            if (f & (u16)(f - 1)) return 0;
            if (!assign_cell(st, c, f)) return 0;
            changed = 1;
          }
        }
      }
    }
    if (changed) continue;
    for (int box = 0; box < 9; box++) {
      int br = (box / 3) * 3, bc = (box % 3) * 3;
      for (int d = 0; d < 9; d++) {
        u16 bit = (u16)(1u << d);
        int rows = 0, cols = 0, count = 0;
        for (int rr = 0; rr < 3; rr++) {
          for (int cc = 0; cc < 3; cc++) {
            int cell = (br + rr) * 9 + (bc + cc);
            if (st->cand[cell] & bit) {
              rows |= 1 << rr;
              cols |= 1 << cc;
              count++;
            }
          }
        }
        if (!count) continue;
        if (rows && (rows & (rows - 1)) == 0) {
          int row = br + ctz16((u16)rows);
          for (int c = 0; c < 9; c++) {
            int cell = row * 9 + c;
            if (c >= bc && c < bc + 3) continue;
            if (st->val[cell] == 255 && (st->cand[cell] & bit)) {
              st->cand[cell] = (u16)(st->cand[cell] & (u16)~bit);
              if (!st->cand[cell]) return 0;
              changed = 1;
            }
          }
        }
        if (cols && (cols & (cols - 1)) == 0) {
          int col = bc + ctz16((u16)cols);
          for (int r = 0; r < 9; r++) {
            int cell = r * 9 + col;
            if (r >= br && r < br + 3) continue;
            if (st->val[cell] == 255 && (st->cand[cell] & bit)) {
              st->cand[cell] = (u16)(st->cand[cell] & (u16)~bit);
              if (!st->cand[cell]) return 0;
              changed = 1;
            }
          }
        }
      }
    }
  }
  return 1;
}

static int dfs_alt(State *st) {
  solve_nodes++;
  if (should_stop()) {
    solve_stopped = 1;
    return 0;
  }
  if (!propagate(st)) return 0;
  if (st->assigned == 81) {
    for (int i = 0; i < active_count; i++) {
      int d = ctz16(active_borders[i].mask);
      if (st->val[active_borders[i].a] != d && st->val[active_borders[i].b] != d) return 0;
    }
    if (!same_bytes(st->val, solve_S, 81)) {
      if (solve_alt) copy_bytes(solve_alt, st->val, 81);
      return 1;
    }
    return 0;
  }
  int best_c = -1, best_cnt = 10;
  for (int c = 0; c < 81; c++) {
    if (st->val[c] == 255) {
      int cnt = popcnt16(st->cand[c]);
      if (cnt < best_cnt) {
        best_cnt = cnt;
        best_c = c;
        if (cnt == 2) break;
      }
    }
  }
  u16 m = st->cand[best_c];
  u16 s_bit = (u16)(1u << solve_S[best_c]);
  u16 others = (u16)(m & (u16)(~s_bit));
  while (others) {
    u16 bit = (u16)(others & (u16)(-(int)others));
    others = (u16)(others ^ bit);
    State next = *st;
    if (assign_cell(&next, best_c, bit) && dfs_alt(&next)) return 1;
    if (solve_stopped) return 0;
  }
  if (m & s_bit) {
    State next = *st;
    if (assign_cell(&next, best_c, s_bit) && dfs_alt(&next)) return 1;
  }
  return 0;
}

static int load_clues(const u8 S[81], const Mask288 *clues, State *st) {
  for (int i = 0; i < 81; i++) {
    st->cand[i] = 0x1FF;
    st->val[i] = 255;
  }
  st->assigned = 0;
  active_count = 0;
  for (int b = 0; b < 144; b++) {
    int c0 = m288_test(clues, 2 * b);
    int c1 = m288_test(clues, 2 * b + 1);
    if (!(c0 || c1)) continue;
    int a = BORDERS[b].a, bb = BORDERS[b].b;
    int d = c0 ? S[a] : S[bb];
    u16 dm = (u16)(1u << d);
    active_borders[active_count].a = a;
    active_borders[active_count].b = bb;
    active_borders[active_count].mask = dm;
    active_count++;
    u16 inv = (u16)(~dm);
    for (int k = 0; k < BORDERS[b].common_cnt; k++) st->cand[BORDERS[b].common_peers[k]] = (u16)(st->cand[BORDERS[b].common_peers[k]] & inv);
  }
  return 1;
}

// 1 = alternate found, 0 = unique, -1 = stopped
static int find_alt_solution(const u8 S[81], const Mask288 *clues, u8 out_alt[81]) {
  State st;
  load_clues(S, clues, &st);
  solve_S = S;
  solve_alt = out_alt;
  solve_nodes = 0;
  solve_stopped = 0;
  int res = dfs_alt(&st);
  if (solve_stopped) return -1;
  return res;
}

static Mask288 compute_hit_mask(const u8 S[81], const u8 alt[81]) {
  Mask288 h = m288_zero();
  for (int b = 0; b < 144; b++) {
    int a = BORDERS[b].a, bb = BORDERS[b].b;
    u8 sa = S[a], sb = S[bb];
    u8 aa = alt[a], ab = alt[bb];
    if (aa != sa && ab != sa) m288_set(&h, 2 * b);
    if (aa != sb && ab != sb) m288_set(&h, 2 * b + 1);
  }
  return h;
}

static void ua_init(void) {
  ua_count = 0;
  ua_next = 0;
}

static void ua_add(const Mask288 *h) {
  int start = ua_count > 64 ? ua_count - 64 : 0;
  for (int i = start; i < ua_count; i++) if (m288_eq(&ua_hits[i], h)) return;
  if (ua_count < MAX_UA) ua_hits[ua_count++] = *h;
  else {
    ua_hits[ua_next] = *h;
    ua_next = (ua_next + 1) % MAX_UA;
  }
}

static void ua_seed_rectangles(const u8 S[81]) {
  u8 alt[81];
  for (int r1 = 0; r1 < 9; r1++) {
    for (int r2 = r1 + 1; r2 < 9; r2++) {
      for (int c1 = 0; c1 < 9; c1++) {
        u8 d1 = S[r1 * 9 + c1], d2 = S[r2 * 9 + c1];
        for (int c2 = c1 + 1; c2 < 9; c2++) {
          if (S[r1 * 9 + c2] == d2 && S[r2 * 9 + c2] == d1 && ((r1 / 3 == r2 / 3) || (c1 / 3 == c2 / 3))) {
            copy_bytes(alt, S, 81);
            alt[r1 * 9 + c1] = d2;
            alt[r2 * 9 + c1] = d1;
            alt[r1 * 9 + c2] = d1;
            alt[r2 * 9 + c2] = d2;
            Mask288 h = compute_hit_mask(S, alt);
            ua_add(&h);
          }
        }
      }
    }
  }
}

static int ua_all_hit(const Mask288 *clues) {
  for (int i = 0; i < ua_count; i++) if (!m288_intersects(clues, &ua_hits[i])) return 0;
  return 1;
}

static int is_unique_cached(const u8 S[81], const Mask288 *clues) {
  if (!ua_all_hit(clues)) return 0;
  u8 alt[81];
  int r = find_alt_solution(S, clues, alt);
  if (r != 0) {
    if (r == 1) {
      Mask288 h = compute_hit_mask(S, alt);
      ua_add(&h);
    }
    return 0;
  }
  return 1;
}

static int solve_random_fill(u8 grid[81], u16 cand[81], int filled) {
  if (filled == 81) return 1;
  if (should_stop()) return 0;
  int best_c = -1, best_cnt = 10;
  for (int c = 0; c < 81; c++) {
    if (grid[c] == 255) {
      int cnt = popcnt16(cand[c]);
      if (cnt == 0) return 0;
      if (cnt < best_cnt) {
        best_cnt = cnt;
        best_c = c;
        if (cnt == 1) break;
      }
    }
  }
  u8 digits[9];
  int nd = 0;
  for (int d = 0; d < 9; d++) if (cand[best_c] & (1u << d)) digits[nd++] = (u8)d;
  for (int i = nd - 1; i > 0; i--) {
    int j = rng_int(i + 1);
    u8 t = digits[i];
    digits[i] = digits[j];
    digits[j] = t;
  }
  for (int i = 0; i < nd; i++) {
    u8 d = digits[i];
    u16 inv = (u16)(~(1u << d));
    u16 next_cand[81];
    for (int k = 0; k < 81; k++) next_cand[k] = cand[k];
    grid[best_c] = d;
    next_cand[best_c] = (u16)(1u << d);
    int ok = 1;
    for (int k = 0; k < 20; k++) {
      int p = PEERS[best_c][k];
      next_cand[p] = (u16)(next_cand[p] & inv);
      if (!next_cand[p]) {
        ok = 0;
        break;
      }
    }
    if (ok && solve_random_fill(grid, next_cand, filled + 1)) return 1;
    grid[best_c] = 255;
  }
  return 0;
}

static void gen_random_grid(u8 S[81]) {
  u16 cand[81];
  for (int i = 0; i < 81; i++) {
    S[i] = 255;
    cand[i] = 0x1FF;
  }
  solve_random_fill(S, cand, 0);
}

static int mutate_kempe_small(const u8 S[81], u8 S_out[81]) {
  copy_bytes(S_out, S, 81);
  int best_sz = 99, best_cells[81], found_any = 0;
  for (int tries = 0; tries < 18; tries++) {
    u8 d1 = (u8)rng_int(9);
    u8 d2 = (u8)rng_int(8);
    if (d2 >= d1) d2++;
    int comp[81];
    for (int c = 0; c < 81; c++) comp[c] = -1;
    int num_comp = 0, sizes[18];
    for (int c = 0; c < 81; c++) {
      if ((S[c] == d1 || S[c] == d2) && comp[c] == -1) {
        int q[81], qh = 0, qt = 0;
        q[qt++] = c;
        comp[c] = num_comp;
        while (qh < qt) {
          int u = q[qh++];
          for (int k = 0; k < 20; k++) {
            int p = PEERS[u][k];
            if ((S[p] == d1 || S[p] == d2) && comp[p] == -1) {
              comp[p] = num_comp;
              q[qt++] = p;
            }
          }
        }
        sizes[num_comp] = qt;
        num_comp++;
      }
    }
    if (num_comp >= 2) {
      int pick = rng_int(num_comp);
      for (int i = 0; i < num_comp; i++) {
        if (sizes[i] < sizes[pick] && rng_int(3) != 0) pick = i;
      }
      if (sizes[pick] < best_sz) {
        best_sz = sizes[pick];
        int k = 0;
        for (int c = 0; c < 81; c++) if (comp[c] == pick) best_cells[k++] = c;
        found_any = 1;
        if (best_sz <= 6) break;
      }
    }
  }
  if (!found_any) return 0;
  u8 d1 = S[best_cells[0]], d2 = 255;
  for (int i = 1; i < best_sz; i++) if (S[best_cells[i]] != d1) {
    d2 = S[best_cells[i]];
    break;
  }
  for (int i = 0; i < best_sz; i++) {
    int c = best_cells[i];
    S_out[c] = S[c] == d1 ? d2 : d1;
  }
  return 1;
}

static int mutate_patch(const u8 S[81], u8 S_out[81]) {
  copy_bytes(S_out, S, 81);
  int is_row = rng_int(2);
  int i1 = rng_int(9), i2 = rng_int(8);
  if (i2 >= i1) i2++;
  for (int k = 0; k < 9; k++) {
    int c1 = is_row ? (i1 * 9 + k) : (k * 9 + i1);
    int c2 = is_row ? (i2 * 9 + k) : (k * 9 + i2);
    S_out[c1] = 255;
    S_out[c2] = 255;
  }
  u16 cand[81];
  for (int i = 0; i < 81; i++) cand[i] = 0x1FF;
  for (int i = 0; i < 81; i++) {
    if (S_out[i] != 255) {
      cand[i] = (u16)(1u << S_out[i]);
      u16 inv = (u16)(~cand[i]);
      for (int k = 0; k < 20; k++) cand[PEERS[i][k]] = (u16)(cand[PEERS[i][k]] & inv);
    }
  }
  if (solve_random_fill(S_out, cand, 63)) return !same_bytes(S_out, S, 81);
  return 0;
}

static void encode_puzzle(const u8 S[81], const Mask288 *clues, u8 out[144]) {
  for (int b = 0; b < 144; b++) {
    if (m288_test(clues, 2 * b)) out[b] = (u8)(1 + S[BORDERS[b].a]);
    else if (m288_test(clues, 2 * b + 1)) out[b] = (u8)(1 + S[BORDERS[b].b]);
    else out[b] = 0;
  }
}

static Mask288 occupied_border_forbid_mask(const Mask288 *clues) {
  Mask288 avail = m288_all();
  for (int b = 0; b < 144; b++) {
    if (m288_test(clues, 2 * b) || m288_test(clues, 2 * b + 1)) {
      m288_clr(&avail, 2 * b);
      m288_clr(&avail, 2 * b + 1);
    }
  }
  return avail;
}

static void publish(const u8 S[81], const Mask288 *clues) {
  int clues_n = m288_popcnt(clues);
  encode_puzzle(S, clues, puzzle_out);
  for (int i = 0; i < 81; i++) solution_out[i] = (u8)(S[i] + 1);
  copy_bytes(seed_best_sol, S, 81);
  copy_bytes(seed_best_puz, puzzle_out, 144);
  seed_have_best = 1;
  if ((u32)clues_n < best_clues_value) best_clues_value = (u32)clues_n;
  host_breakthrough(clues_n, 0);
}

static void prune_top_down(const u8 S[81], Mask288 *clues) {
  int list[144], n = 0;
  for (int c = 0; c < 288; c++) if (m288_test(clues, c)) list[n++] = c;
  for (int i = n - 1; i > 0; i--) {
    int j = rng_int(i + 1);
    int t = list[i];
    list[i] = list[j];
    list[j] = t;
  }
  for (int i = 0; i < n; i++) {
    if (should_stop()) return;
    int c = list[i];
    m288_clr(clues, c);
    if (!is_unique_cached(S, clues)) m288_set(clues, c);
    else {
      int k = m288_popcnt(clues);
      if (k < (int)best_clues_value) publish(S, clues);
    }
  }
}

static int repair_ua_hitting_set(const u8 S[81], Mask288 *clues, int max_add) {
  int added = 0;
  while (1) {
    if (should_stop()) return 0;
    int uncov[MAX_UA], uncov_cnt = 0;
    for (int i = 0; i < ua_count; i++) if (!m288_intersects(clues, &ua_hits[i])) uncov[uncov_cnt++] = i;
    if (uncov_cnt == 0) {
      u8 alt[81];
      int r = find_alt_solution(S, clues, alt);
      if (r == 0) return 1;
      if (r < 0) return 0;
      Mask288 h = compute_hit_mask(S, alt);
      ua_add(&h);
      uncov[uncov_cnt++] = ua_count - 1;
    }
    if (max_add > 0 && added >= max_add) return 0;
    Mask288 avail = occupied_border_forbid_mask(clues);
    int best_c = -1, best_score = -1;
    for (int c = 0; c < 288; c++) {
      if (!m288_test(&avail, c)) continue;
      int hits = 0;
      for (int k = 0; k < uncov_cnt; k++) if (m288_test(&ua_hits[uncov[k]], c)) hits++;
      if (!hits) continue;
      int score = hits * 16 + (BORDERS[c >> 1].is_intra ? 3 : 0) + rng_int(5);
      if (score > best_score) {
        best_score = score;
        best_c = c;
      }
    }
    if (best_c < 0) return 0;
    m288_set(clues, best_c);
    added++;
  }
}

static int neutral_1out_1in(const u8 S[81], Mask288 *clues) {
  int active[144], na = 0;
  for (int c = 0; c < 288; c++) if (m288_test(clues, c)) active[na++] = c;
  for (int i = na - 1; i > 0; i--) {
    int j = rng_int(i + 1);
    int t = active[i];
    active[i] = active[j];
    active[j] = t;
  }
  for (int i = 0; i < na; i++) {
    if (should_stop()) return 0;
    Mask288 base = *clues;
    m288_clr(&base, active[i]);
    Mask288 cand = occupied_border_forbid_mask(&base);
    m288_clr(&cand, active[i]);
    for (int u = 0; u < ua_count; u++) {
      if (!m288_intersects(&base, &ua_hits[u])) {
        m288_and_eq(&cand, &ua_hits[u]);
        if (m288_is_zero(&cand)) break;
      }
    }
    if (m288_is_zero(&cand)) continue;
    int clist[288], nc = 0;
    for (int c = 0; c < 288; c++) if (m288_test(&cand, c)) clist[nc++] = c;
    for (int k = nc - 1; k > 0; k--) {
      int j = rng_int(k + 1);
      int t = clist[k];
      clist[k] = clist[j];
      clist[j] = t;
    }
    int lim = nc < 12 ? nc : 12;
    for (int k = 0; k < lim; k++) {
      int add_c = clist[k];
      if (!m288_test(&cand, add_c)) continue;
      Mask288 trial = base;
      m288_set(&trial, add_c);
      u8 alt[81];
      int r = find_alt_solution(S, &trial, alt);
      if (r == 0) {
        *clues = trial;
        return 1;
      }
      if (r < 0) return 0;
      Mask288 h = compute_hit_mask(S, alt);
      ua_add(&h);
      m288_and_eq(&cand, &h);
      if (m288_is_zero(&cand)) break;
    }
  }
  return 0;
}

static void local_search_clues(const u8 S[81], Mask288 *clues, int max_dr_rounds, int plateau_kicks) {
  Mask288 best_clues = *clues;
  int best_k = m288_popcnt(clues);
  int kicks_left = plateau_kicks;
  while (!should_stop()) {
    int improved = 0;
    int cur_k = m288_popcnt(clues);
    int active[144], na = 0;
    for (int c = 0; c < 288; c++) if (m288_test(clues, c)) active[na++] = c;

    for (int i = 0; i < na && !improved; i++) {
      int c = active[i], flipped = c ^ 1;
      Mask288 trial = *clues;
      m288_clr(&trial, c);
      m288_set(&trial, flipped);
      if (is_unique_cached(S, &trial)) {
        for (int j = 0; j < na; j++) {
          if (j == i) continue;
          m288_clr(&trial, active[j]);
          if (is_unique_cached(S, &trial)) {
            *clues = trial;
            prune_top_down(S, clues);
            improved = 1;
            break;
          }
          m288_set(&trial, active[j]);
        }
      }
    }
    if (improved) {
      int nk = m288_popcnt(clues);
      if (nk < best_k) {
        best_k = nk;
        best_clues = *clues;
      }
      if (nk < (int)best_clues_value) publish(S, clues);
      continue;
    }

    for (int i = na - 1; i > 0; i--) {
      int j = rng_int(i + 1);
      int t = active[i];
      active[i] = active[j];
      active[j] = t;
    }
    int pair_try_cap = cur_k <= 23 ? 64 : 24;
    for (int i = 0; i < na && !improved; i++) {
      for (int j = i + 1; j < na && !improved; j++) {
        if (should_stop()) break;
        Mask288 base = *clues;
        m288_clr(&base, active[i]);
        m288_clr(&base, active[j]);
        Mask288 cand = occupied_border_forbid_mask(&base);
        m288_clr(&cand, active[i]);
        m288_clr(&cand, active[j]);
        for (int u = 0; u < ua_count; u++) {
          if (!m288_intersects(&base, &ua_hits[u])) {
            m288_and_eq(&cand, &ua_hits[u]);
            if (m288_is_zero(&cand)) break;
          }
        }
        if (m288_is_zero(&cand)) continue;
        int tries = 0;
        for (int pass = 0; pass < 2 && !improved && tries < pair_try_cap; pass++) {
          int want_intra = pass == 0;
          for (int c3 = 0; c3 < 288 && tries < pair_try_cap; c3++) {
            if (!m288_test(&cand, c3)) continue;
            if (BORDERS[c3 >> 1].is_intra != want_intra) continue;
            tries++;
            Mask288 trial = base;
            m288_set(&trial, c3);
            u8 alt[81];
            int r = find_alt_solution(S, &trial, alt);
            if (r == 0) {
              *clues = trial;
              prune_top_down(S, clues);
              improved = 1;
              break;
            }
            if (r < 0) break;
            Mask288 h = compute_hit_mask(S, alt);
            ua_add(&h);
            m288_and_eq(&cand, &h);
            if (m288_is_zero(&cand)) break;
          }
        }
      }
    }
    if (improved) {
      int nk = m288_popcnt(clues);
      if (nk < best_k) {
        best_k = nk;
        best_clues = *clues;
      }
      if (nk < (int)best_clues_value) publish(S, clues);
      continue;
    }

    for (int round = 0; round < max_dr_rounds && !improved; round++) {
      if (should_stop()) break;
      int drop_r = (round % 3 == 0) ? 4 : 3;
      if (na <= drop_r) break;
      Mask288 trial = *clues;
      int picked[4];
      for (int d = 0; d < drop_r; d++) {
        int idx, dup;
        do {
          idx = rng_int(na);
          dup = 0;
          for (int p = 0; p < d; p++) if (picked[p] == idx) dup = 1;
        } while (dup);
        picked[d] = idx;
        m288_clr(&trial, active[idx]);
      }
      if (repair_ua_hitting_set(S, &trial, drop_r - 1)) {
        prune_top_down(S, &trial);
        if (m288_popcnt(&trial) < cur_k) {
          *clues = trial;
          improved = 1;
        }
      }
    }
    if (improved) {
      int nk = m288_popcnt(clues);
      if (nk < best_k) {
        best_k = nk;
        best_clues = *clues;
      }
      if (nk < (int)best_clues_value) publish(S, clues);
      continue;
    }

    if (kicks_left > 0) {
      kicks_left--;
      if (neutral_1out_1in(S, clues)) {
        prune_top_down(S, clues);
        int nk = m288_popcnt(clues);
        if (nk < best_k) {
          best_k = nk;
          best_clues = *clues;
        }
        if (nk < (int)best_clues_value) publish(S, clues);
        continue;
      }
    }
    break;
  }
  *clues = best_clues;
}

static void clues_from_seed(const u8 S[81], const u8 puzzle[144], Mask288 *clues) {
  *clues = m288_zero();
  for (int b = 0; b < 144; b++) {
    if (!puzzle[b]) continue;
    u8 d = (u8)(puzzle[b] - 1);
    if (S[BORDERS[b].a] == d) m288_set(clues, 2 * b);
    else if (S[BORDERS[b].b] == d) m288_set(clues, 2 * b + 1);
  }
}

static void carry_clues(const u8 base_S[81], const Mask288 *base, const u8 S[81], Mask288 *clues) {
  *clues = m288_zero();
  for (int b = 0; b < 144; b++) {
    int a = BORDERS[b].a, bb = BORDERS[b].b;
    u8 old_d = 255;
    if (m288_test(base, 2 * b)) old_d = base_S[a];
    else if (m288_test(base, 2 * b + 1)) old_d = base_S[bb];
    if (old_d == 255) continue;
    if (S[a] == old_d) m288_set(clues, 2 * b);
    else if (S[bb] == old_d) m288_set(clues, 2 * b + 1);
  }
}

static int grid_ready(const u8 S[81]) {
  for (int i = 0; i < 81; i++) if (S[i] > 8) return 0;
  return 1;
}

__attribute__((export_name("seed_solution_ptr")))
u8 *seed_solution_ptr(void) { return seed_solution; }

__attribute__((export_name("seed_puzzle_ptr")))
u8 *seed_puzzle_ptr(void) { return seed_puzzle; }

__attribute__((export_name("set_seed_mode")))
void set_seed_mode(int mode) { seed_mode = mode; }

__attribute__((export_name("puzzle_ptr")))
u8 *puzzle_ptr(void) { return puzzle_out; }

__attribute__((export_name("solution_ptr")))
u8 *solution_ptr(void) { return solution_out; }

__attribute__((export_name("best_clues")))
u32 best_clues(void) { return best_clues_value; }

__attribute__((export_name("run_search")))
void run_search(u32 seed_lo, u32 seed_hi, u32 tid) {
  (void)tid;
  init_tables();
  rng_state = ((u64)seed_hi << 32) | seed_lo;
  if (!rng_state) rng_state = 0x123456789abcdef0ULL;
  best_clues_value = 145;
  stop_cache = 0;
  stop_checks = 0;
  seed_have_best = 0;
  seed_gens = 0;

  u8 cur_S[81];
  Mask288 cur_clues = m288_zero();
  int cur_k = 999;
  int stale = 0;
  int have_cur = 0;

  if (seed_mode) {
    for (int i = 0; i < 81; i++) cur_S[i] = (u8)(seed_solution[i] ? seed_solution[i] - 1 : 255);
    if (grid_ready(cur_S)) {
      ua_init();
      ua_seed_rectangles(cur_S);
      if (seed_mode == 2) clues_from_seed(cur_S, seed_puzzle, &cur_clues);
      else cur_clues = m288_zero();
      if (seed_mode != 2 || !is_unique_cached(cur_S, &cur_clues)) {
        cur_clues = m288_zero();
        repair_ua_hitting_set(cur_S, &cur_clues, 0);
      }
      prune_top_down(cur_S, &cur_clues);
      if (!should_stop() && is_unique_cached(cur_S, &cur_clues)) {
        publish(cur_S, &cur_clues);
        local_search_clues(cur_S, &cur_clues, 16, 4);
        if (!should_stop() && is_unique_cached(cur_S, &cur_clues)) publish(cur_S, &cur_clues);
        cur_k = m288_popcnt(&cur_clues);
        have_cur = 1;
      }
    }
  }

  while (!should_stop()) {
    u8 S[81];
    Mask288 clues;
    ua_init();
    int fresh = !have_cur || stale >= 12 || rng_int(6) == 0;
    if (fresh) {
      if (seed_mode && seed_have_best && (seed_gens & 1)) copy_bytes(S, seed_best_sol, 81);
      else if (seed_mode) {
        for (int i = 0; i < 81; i++) S[i] = (u8)(seed_solution[i] - 1);
        if (seed_gens > 0) {
          u8 next[81];
          if (!mutate_kempe_small(S, next)) mutate_patch(S, next);
          copy_bytes(S, next, 81);
        }
      } else gen_random_grid(S);
      seed_gens++;
      if (!grid_ready(S)) continue;
      ua_seed_rectangles(S);
      clues = m288_zero();
      if (!repair_ua_hitting_set(S, &clues, 0)) continue;
      prune_top_down(S, &clues);
    } else {
      u8 next[81];
      int ok = rng_int(3) != 0 ? mutate_kempe_small(cur_S, next) : 0;
      if (!ok) ok = mutate_patch(cur_S, next);
      if (!ok) continue;
      copy_bytes(S, next, 81);
      ua_seed_rectangles(S);
      carry_clues(cur_S, &cur_clues, S, &clues);
      if (!repair_ua_hitting_set(S, &clues, 0)) continue;
      prune_top_down(S, &clues);
    }
    if (should_stop()) break;
    if (!is_unique_cached(S, &clues)) continue;
    publish(S, &clues);
    int k_pre = m288_popcnt(&clues);
    int dr = k_pre <= (int)best_clues_value + 2 ? 28 : 12;
    int kicks = k_pre <= (int)best_clues_value + 2 ? 8 : 3;
    local_search_clues(S, &clues, dr, kicks);
    if (should_stop()) break;
    if (!is_unique_cached(S, &clues)) continue;
    int k = m288_popcnt(&clues);
    if (k <= (int)best_clues_value) publish(S, &clues);
    if (!have_cur || k <= cur_k || (k == cur_k + 1 && rng_int(4) == 0)) {
      stale = k < cur_k ? 0 : stale + 1;
      copy_bytes(cur_S, S, 81);
      cur_clues = clues;
      cur_k = k;
      have_cur = 1;
    } else stale++;
  }
}
