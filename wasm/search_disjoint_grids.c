// Continuous minimal-clue search for 9x9 Disjoint Grids Sudoku.
// 162 cells: 0..80 Grid A, 81..161 Grid B. A[r,c] != B[r,c].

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

#define MAX_UAS 1024
#define MAX_SWAPS 256
#define NODE_CAP 12000

typedef struct { u64 w[3]; } Mask162;

typedef struct {
  u16 cand[162];
  u8 val[162];
  u64 dirty;
  int unplaced;
} State;

typedef struct {
  Mask162 mask;
  u8 d1, d2, size;
} SwapMove;

typedef struct {
  Mask162 uas[MAX_UAS];
  u8 sz[MAX_UAS];
  int n;
  SwapMove swaps[MAX_SWAPS];
  int nswaps;
  int ua4_count;
} UACache;

static int TWIN[162];
static int UNIT_CELLS[54][9];
static int CELL_UNITS[162][3];
static u64 CELL_UNIT_MASK[162];
static int PEERS[162][21];
static int INGRID_PEERS[162][20];

static u8 puzzle_out[162];
static u8 solution_out[162];
static u32 best_clues_value = 163;
static u8 seed_solution[162];
static u8 seed_puzzle[162];
static int seed_mode;
static u8 seed_best_sol[162];
static Mask162 seed_best_clues;
static int seed_have_best;
static u64 rng_state;
static u32 stop_cache;
static u32 stop_checks;
static double search_started;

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

static int popcnt16(u16 x) {
  int n = 0;
  while (x) { n++; x = (u16)(x & (u16)(x - 1)); }
  return n;
}
static int ctz16(u16 x) {
  int n = 0;
  while (x && (x & 1) == 0) { x >>= 1; n++; }
  return n;
}
static int ctz64(u64 x) {
  int n = 0;
  while (x && (x & 1) == 0) { x >>= 1; n++; }
  return n;
}
static int popcnt64(u64 x) {
  int n = 0;
  while (x) { n++; x &= x - 1; }
  return n;
}

static u64 rng_next(void) {
  u64 z = (rng_state += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31);
}
static int rng_int(int n) { return n ? (int)(rng_next() % (u64)n) : 0; }
static void shuffle_ints(int *a, int n) {
  for (int i = n - 1; i > 0; i--) {
    int j = rng_int(i + 1);
    int t = a[i]; a[i] = a[j]; a[j] = t;
  }
}

static int should_stop(void) {
  if (stop_cache) return 1;
  if ((++stop_checks & 255u) == 0 && host_should_stop()) stop_cache = 1;
  return (int)stop_cache;
}

static Mask162 m_zero(void) { Mask162 m; m.w[0] = m.w[1] = m.w[2] = 0; return m; }
static void m_set(Mask162 *m, int c) { m->w[c >> 6] |= 1ULL << (c & 63); }
static void m_clr(Mask162 *m, int c) { m->w[c >> 6] &= ~(1ULL << (c & 63)); }
static int m_get(const Mask162 *m, int c) { return (int)((m->w[c >> 6] >> (c & 63)) & 1ULL); }
static int m_is_zero(const Mask162 *m) { return (m->w[0] | m->w[1] | m->w[2]) == 0; }
static int m_intersects(const Mask162 *a, const Mask162 *b) {
  return ((a->w[0] & b->w[0]) | (a->w[1] & b->w[1]) | (a->w[2] & b->w[2])) != 0;
}
static int m_eq(const Mask162 *a, const Mask162 *b) {
  return a->w[0] == b->w[0] && a->w[1] == b->w[1] && a->w[2] == b->w[2];
}
static Mask162 m_and(const Mask162 *a, const Mask162 *b) {
  Mask162 r; r.w[0] = a->w[0] & b->w[0]; r.w[1] = a->w[1] & b->w[1]; r.w[2] = a->w[2] & b->w[2];
  return r;
}
static void m_and_eq(Mask162 *a, const Mask162 *b) {
  a->w[0] &= b->w[0]; a->w[1] &= b->w[1]; a->w[2] &= b->w[2];
}
static int m_popcount(const Mask162 *m) { return popcnt64(m->w[0]) + popcnt64(m->w[1]) + popcnt64(m->w[2]); }
static Mask162 m_all162(void) {
  Mask162 m; m.w[0] = ~0ULL; m.w[1] = ~0ULL; m.w[2] = (1ULL << 34) - 1ULL;
  return m;
}
static int m_to_list(const Mask162 *m, int *out) {
  int n = 0;
  for (int k = 0; k < 3; k++) {
    u64 x = m->w[k];
    int base = k << 6;
    while (x) {
      out[n++] = base + ctz64(x);
      x &= x - 1;
    }
  }
  return n;
}

static void init_topology(void) {
  for (int i = 0; i < 162; i++) TWIN[i] = (i < 81) ? (i + 81) : (i - 81);
  for (int s = 0; s < 2; s++) {
    int cbase = s * 81, ubase = s * 27;
    for (int r = 0; r < 9; r++)
      for (int c = 0; c < 9; c++) UNIT_CELLS[ubase + r][c] = cbase + r * 9 + c;
    for (int c = 0; c < 9; c++)
      for (int r = 0; r < 9; r++) UNIT_CELLS[ubase + 9 + c][r] = cbase + r * 9 + c;
    for (int b = 0; b < 9; b++) {
      int br = (b / 3) * 3, bc = (b % 3) * 3, k = 0;
      for (int dr = 0; dr < 3; dr++)
        for (int dc = 0; dc < 3; dc++)
          UNIT_CELLS[ubase + 18 + b][k++] = cbase + (br + dr) * 9 + (bc + dc);
    }
  }
  for (int i = 0; i < 162; i++) {
    int s = i / 81, rem = i % 81, r = rem / 9, c = rem % 9;
    int b = (r / 3) * 3 + (c / 3);
    int ubase = s * 27;
    CELL_UNITS[i][0] = ubase + r;
    CELL_UNITS[i][1] = ubase + 9 + c;
    CELL_UNITS[i][2] = ubase + 18 + b;
    CELL_UNIT_MASK[i] = (1ULL << CELL_UNITS[i][0]) | (1ULL << CELL_UNITS[i][1]) | (1ULL << CELL_UNITS[i][2]);
    int np = 0;
    u8 seen[162];
    for (int k = 0; k < 162; k++) seen[k] = 0;
    seen[i] = 1;
    for (int ui = 0; ui < 3; ui++) {
      int u = CELL_UNITS[i][ui];
      for (int k = 0; k < 9; k++) {
        int p = UNIT_CELLS[u][k];
        if (!seen[p]) {
          seen[p] = 1;
          INGRID_PEERS[i][np] = p;
          PEERS[i][np] = p;
          np++;
        }
      }
    }
    PEERS[i][20] = TWIN[i];
  }
}

static int assign_cell(State *st, int c, int d, int *q, int *qt) {
  u16 bit = (u16)(1u << (d - 1));
  if (!(st->cand[c] & bit)) return 0;
  if (st->val[c]) return st->val[c] == d;
  st->val[c] = (u8)d;
  st->cand[c] = bit;
  st->unplaced--;
  st->dirty |= CELL_UNIT_MASK[c];
  for (int k = 0; k < 21; k++) {
    int p = PEERS[c][k];
    if (st->cand[p] & bit) {
      u16 nm = (u16)(st->cand[p] & (u16)~bit);
      if (!nm) return 0;
      st->cand[p] = nm;
      st->dirty |= CELL_UNIT_MASK[p];
      if (!st->val[p] && (nm & (u16)(nm - 1)) == 0) q[(*qt)++] = p;
    }
  }
  return 1;
}

static int propagate(State *st, int *q, int *qh, int *qt) {
  for (;;) {
    if (should_stop()) return 0;
    while (*qh < *qt) {
      int c = q[(*qh)++];
      if (!st->val[c]) {
        u16 m = st->cand[c];
        if (!m) return 0;
        if ((m & (u16)(m - 1)) == 0) {
          if (!assign_cell(st, c, ctz16(m) + 1, q, qt)) return 0;
        }
      }
    }
    if (!st->dirty) return 1;
    int u = ctz64(st->dirty);
    st->dirty &= st->dirty - 1;
    u16 seen = 0, multi = 0, placed = 0;
    const int *uc = UNIT_CELLS[u];
    for (int k = 0; k < 9; k++) {
      int c = uc[k];
      u16 m = st->cand[c];
      multi = (u16)(multi | (seen & m));
      seen = (u16)(seen | m);
      if (st->val[c]) placed = (u16)(placed | m);
    }
    if (seen != 0x1FFu) return 0;
    u16 hiddens = (u16)((seen & (u16)~multi) & (u16)~placed);
    if (hiddens) {
      for (int k = 0; k < 9; k++) {
        int c = uc[k];
        if (!st->val[c] && (st->cand[c] & hiddens)) {
          u16 h = (u16)(st->cand[c] & hiddens);
          if (h & (u16)(h - 1)) return 0;
          if (!assign_cell(st, c, ctz16(h) + 1, q, qt)) return 0;
        }
      }
    }
  }
}

static int same_bytes(const u8 *a, const u8 *b, int n) {
  for (int i = 0; i < n; i++) if (a[i] != b[i]) return 0;
  return 1;
}

static int dfs_alt(const State *cur, const u8 S[162], u8 alt[162], int differed, int *budget) {
  if (should_stop()) return -1;
  if (cur->unplaced == 0) {
    if (!differed && same_bytes(cur->val, S, 162)) return 0;
    for (int i = 0; i < 162; i++) alt[i] = cur->val[i];
    return 1;
  }
  if (*budget <= 0) return -1;
  (*budget)--;
  int best_c = -1, best_cnt = 10;
  for (int i = 0; i < 162; i++) {
    if (!cur->val[i]) {
      int cnt = popcnt16(cur->cand[i]);
      if (cnt < best_cnt) {
        best_cnt = cnt;
        best_c = i;
        if (cnt == 2) break;
      }
    }
  }
  u16 m = cur->cand[best_c];
  u16 sbit = (u16)(1u << (S[best_c] - 1));
  u16 non_s = (u16)(m & (u16)~sbit);
  int q[256];
  while (non_s) {
    int d = ctz16(non_s) + 1;
    non_s = (u16)(non_s & (u16)(non_s - 1));
    State nxt = *cur;
    int qh = 0, qt = 0;
    if (assign_cell(&nxt, best_c, d, q, &qt) && propagate(&nxt, q, &qh, &qt)) {
      int r = dfs_alt(&nxt, S, alt, 1, budget);
      if (r != 0) return r;
    }
  }
  if (m & sbit) {
    State nxt = *cur;
    int qh = 0, qt = 0;
    if (assign_cell(&nxt, best_c, S[best_c], q, &qt) && propagate(&nxt, q, &qh, &qt)) {
      int r = dfs_alt(&nxt, S, alt, differed, budget);
      if (r != 0) return r;
    }
  }
  return 0;
}

static int find_alt_solution(const Mask162 *clues, const u8 S[162], u8 alt[162], int node_cap) {
  State st;
  for (int i = 0; i < 162; i++) { st.cand[i] = 0x1FFu; st.val[i] = 0; }
  st.dirty = 0;
  st.unplaced = 162;
  int q[256], qh = 0, qt = 0;
  int cells[162], n = m_to_list(clues, cells);
  for (int i = 0; i < n; i++) {
    if (!assign_cell(&st, cells[i], S[cells[i]], q, &qt)) return 0;
  }
  if (!propagate(&st, q, &qh, &qt)) return 0;
  int budget = node_cap;
  return dfs_alt(&st, S, alt, 0, &budget);
}

static int dfs_gen_single(u16 cand[81], u8 val[81], int unplaced) {
  if (should_stop()) return 0;
  if (unplaced == 0) return 1;
  int best_c = -1, best_cnt = 10;
  for (int i = 0; i < 81; i++) {
    if (!val[i]) {
      int cnt = popcnt16(cand[i]);
      if (cnt == 0) return 0;
      if (cnt < best_cnt) {
        best_cnt = cnt;
        best_c = i;
        if (cnt == 1) break;
      }
    }
  }
  int digs[9], nd = 0;
  u16 m = cand[best_c];
  while (m) { digs[nd++] = ctz16(m) + 1; m = (u16)(m & (u16)(m - 1)); }
  if (nd > 1) shuffle_ints(digs, nd);
  for (int k = 0; k < nd; k++) {
    int d = digs[k];
    u16 bit = (u16)(1u << (d - 1));
    u16 saved[20];
    int nsaved = 0, saved_idx[20];
    int ok = 1;
    val[best_c] = (u8)d;
    for (int pi = 0; pi < 20; pi++) {
      int p = INGRID_PEERS[best_c][pi];
      if (!val[p] && (cand[p] & bit)) {
        saved[nsaved] = cand[p];
        saved_idx[nsaved++] = p;
        cand[p] = (u16)(cand[p] & (u16)~bit);
        if (!cand[p]) { ok = 0; break; }
      }
    }
    if (ok && dfs_gen_single(cand, val, unplaced - 1)) return 1;
    val[best_c] = 0;
    for (int si = 0; si < nsaved; si++) cand[saved_idx[si]] = saved[si];
  }
  return 0;
}

static int generate_disjoint_pair(u8 S[162], int deranged_mode) {
  u16 cand[81];
  u8 val[81];
  for (int i = 0; i < 81; i++) { cand[i] = 0x1FFu; val[i] = 0; }
  int row0[9] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
  shuffle_ints(row0, 9);
  for (int c = 0; c < 9; c++) {
    int d = row0[c];
    u16 bit = (u16)(1u << (d - 1));
    val[c] = (u8)d;
    cand[c] = bit;
    for (int pi = 0; pi < 20; pi++) {
      int p = INGRID_PEERS[c][pi];
      if (!val[p]) cand[p] = (u16)(cand[p] & (u16)~bit);
    }
  }
  if (!dfs_gen_single(cand, val, 72)) return 0;
  for (int i = 0; i < 81; i++) S[i] = val[i];
  if (deranged_mode) {
    int cyc[9] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    shuffle_ints(cyc, 9);
    int perm[9];
    for (int i = 0; i < 9; i++) perm[cyc[i] - 1] = cyc[(i + 1) % 9];
    for (int i = 0; i < 81; i++) S[81 + i] = (u8)perm[S[i] - 1];
    return 1;
  }
  for (int attempt = 0; attempt < 40 && !should_stop(); attempt++) {
    for (int i = 0; i < 81; i++) {
      cand[i] = (u16)(0x1FFu & ~(1u << (S[i] - 1)));
      val[i] = 0;
    }
    if (dfs_gen_single(cand, val, 81)) {
      for (int i = 0; i < 81; i++) S[81 + i] = val[i];
      return 1;
    }
  }
  return 0;
}

static void ua_init(UACache *uc) { uc->n = 0; uc->nswaps = 0; uc->ua4_count = 0; }

static void ua_add(UACache *uc, const Mask162 *m) {
  int sz = m_popcount(m);
  if (sz == 0) return;
  for (int i = 0; i < uc->n; i++) if (m_eq(&uc->uas[i], m)) return;
  if (uc->n < MAX_UAS) {
    int pos = uc->n++;
    if (sz <= 12) {
      while (pos > 0 && uc->sz[pos - 1] > sz) {
        uc->uas[pos] = uc->uas[pos - 1];
        uc->sz[pos] = uc->sz[pos - 1];
        pos--;
      }
    }
    uc->uas[pos] = *m;
    uc->sz[pos] = (u8)sz;
  } else if (sz < uc->sz[MAX_UAS - 1]) {
    int pos = MAX_UAS - 1;
    while (pos > 0 && uc->sz[pos - 1] > sz) {
      uc->uas[pos] = uc->uas[pos - 1];
      uc->sz[pos] = uc->sz[pos - 1];
      pos--;
    }
    uc->uas[pos] = *m;
    uc->sz[pos] = (u8)sz;
  }
}

static int ua_check(const UACache *uc, const Mask162 *clues) {
  for (int i = 0; i < uc->n; i++) if (!m_intersects(&uc->uas[i], clues)) return 0;
  return 1;
}

static Mask162 ua_uncovered_intersection(const UACache *uc, const Mask162 *clues, int *had_uncovered) {
  Mask162 inter = m_all162();
  int hit = 0;
  for (int i = 0; i < uc->n; i++) {
    if (!m_intersects(&uc->uas[i], clues)) {
      hit = 1;
      m_and_eq(&inter, &uc->uas[i]);
      if (m_is_zero(&inter)) break;
    }
  }
  *had_uncovered = hit;
  return inter;
}

static void mine_2digit_uas(UACache *uc, const u8 S[162]) {
  ua_init(uc);
  for (int d1 = 1; d1 <= 8; d1++) {
    for (int d2 = d1 + 1; d2 <= 9; d2++) {
      for (int side = 0; side < 2; side++) {
        int base = side * 81;
        u8 vis[81];
        for (int i = 0; i < 81; i++) vis[i] = 0;
        for (int i = 0; i < 81; i++) {
          int c0 = base + i;
          if (vis[i] || (S[c0] != d1 && S[c0] != d2)) continue;
          int q[81], qh = 0, qt = 0;
          vis[i] = 1; q[qt++] = c0;
          int safe = 1;
          Mask162 comp = m_zero();
          while (qh < qt) {
            int c = q[qh++];
            m_set(&comp, c);
            u8 swapped = (S[c] == d1) ? (u8)d2 : (u8)d1;
            if (S[TWIN[c]] == swapped) safe = 0;
            for (int k = 0; k < 20; k++) {
              int p = INGRID_PEERS[c][k];
              int pi = p - base;
              if (!vis[pi] && (S[p] == d1 || S[p] == d2)) {
                vis[pi] = 1;
                q[qt++] = p;
              }
            }
          }
          if (safe && qt < 18) {
            ua_add(uc, &comp);
            if (qt == 4) uc->ua4_count++;
            if (qt <= 12 && uc->nswaps < MAX_SWAPS) {
              uc->swaps[uc->nswaps].mask = comp;
              uc->swaps[uc->nswaps].d1 = (u8)d1;
              uc->swaps[uc->nswaps].d2 = (u8)d2;
              uc->swaps[uc->nswaps].size = (u8)qt;
              uc->nswaps++;
            }
          }
        }
      }
      u8 vis2[162];
      for (int i = 0; i < 162; i++) vis2[i] = 0;
      for (int c0 = 0; c0 < 162; c0++) {
        if (vis2[c0] || (S[c0] != d1 && S[c0] != d2)) continue;
        int q[162], qh = 0, qt = 0;
        vis2[c0] = 1; q[qt++] = c0;
        int has_a = 0, has_b = 0;
        Mask162 comp = m_zero();
        while (qh < qt) {
          int c = q[qh++];
          m_set(&comp, c);
          if (c < 81) has_a = 1; else has_b = 1;
          for (int k = 0; k < 21; k++) {
            int p = PEERS[c][k];
            if (!vis2[p] && (S[p] == d1 || S[p] == d2)) {
              vis2[p] = 1;
              q[qt++] = p;
            }
          }
        }
        if (has_a && has_b && qt < 36) {
          ua_add(uc, &comp);
          if (qt <= 12 && uc->nswaps < MAX_SWAPS) {
            uc->swaps[uc->nswaps].mask = comp;
            uc->swaps[uc->nswaps].d1 = (u8)d1;
            uc->swaps[uc->nswaps].d2 = (u8)d2;
            uc->swaps[uc->nswaps].size = (u8)qt;
            uc->nswaps++;
          }
        }
      }
    }
  }
}

static Mask162 diff_mask(const u8 A[162], const u8 B[162]) {
  Mask162 m = m_zero();
  for (int i = 0; i < 162; i++) if (A[i] != B[i]) m_set(&m, i);
  return m;
}

static int adaptive_cap(const Mask162 *clues, int base_cap) {
  int n = m_popcount(clues);
  if (n <= 32) return base_cap * 16;
  if (n <= 36) return base_cap * 6;
  if (n <= 39) return base_cap * 2;
  return base_cap;
}

static int check_unique(const Mask162 *clues, const u8 S[162], UACache *uc, int node_cap, Mask162 *ua_out) {
  if (!ua_check(uc, clues)) return 0;
  u8 alt[162];
  int r = find_alt_solution(clues, S, alt, adaptive_cap(clues, node_cap));
  if (r == 0) return 1;
  if (r == 1) {
    Mask162 ua = diff_mask(S, alt);
    ua_add(uc, &ua);
    if (ua_out) *ua_out = ua;
  }
  return 0;
}

static void dig_minimal(Mask162 *clues, const u8 S[162], UACache *uc, int node_cap) {
  int list[162];
  int n = m_to_list(clues, list);
  shuffle_ints(list, n);
  for (int i = 0; i < n; i++) {
    if (should_stop()) return;
    int c = list[i];
    m_clr(clues, c);
    if (!check_unique(clues, S, uc, node_cap, 0)) m_set(clues, c);
  }
}

static int repair_unique(Mask162 *clues, const u8 S[162], UACache *uc, int node_cap, int max_add) {
  int added = 0;
  while (added < max_add) {
    if (should_stop()) return 0;
    int found_unc = -1, best_sz = 999;
    for (int i = 0; i < uc->n; i++) {
      if (!m_intersects(&uc->uas[i], clues) && uc->sz[i] < best_sz) {
        best_sz = uc->sz[i];
        found_unc = i;
      }
    }
    if (found_unc >= 0) {
      int cells[162], nc = m_to_list(&uc->uas[found_unc], cells);
      shuffle_ints(cells, nc);
      int best_c = cells[0], best_hits = -1;
      for (int k = 0; k < nc; k++) {
        int c = cells[k], hits = 0;
        for (int i = 0; i < uc->n; i++) {
          if (!m_intersects(&uc->uas[i], clues) && m_get(&uc->uas[i], c)) hits++;
        }
        if (hits > best_hits) { best_hits = hits; best_c = c; }
      }
      m_set(clues, best_c);
      added++;
      continue;
    }
    Mask162 ua = m_zero();
    if (check_unique(clues, S, uc, node_cap, &ua)) return 1;
    if (m_is_zero(&ua)) return 0;
    int cells[162], nc = m_to_list(&ua, cells);
    m_set(clues, cells[rng_int(nc)]);
    added++;
  }
  return check_unique(clues, S, uc, node_cap, 0);
}

static void warmup_single_uas(const Mask162 *clues, const u8 S[162], UACache *uc, int node_cap) {
  int list[162], n = m_to_list(clues, list);
  Mask162 tmp = *clues;
  for (int i = 0; i < n; i++) {
    if (should_stop()) return;
    int c = list[i];
    m_clr(&tmp, c);
    if (ua_check(uc, &tmp)) check_unique(&tmp, S, uc, node_cap, 0);
    m_set(&tmp, c);
  }
}

static int sweep_2out_1in(Mask162 *clues, const u8 S[162], UACache *uc, int node_cap) {
  warmup_single_uas(clues, S, uc, node_cap);
  int list[162];
  int n = m_to_list(clues, list);
  shuffle_ints(list, n);
  for (int i = 0; i < n; i++) {
    if (should_stop()) return 0;
    int r1 = list[i];
    m_clr(clues, r1);
    for (int j = i + 1; j < n; j++) {
      int r2 = list[j];
      m_clr(clues, r2);
      int had_unc = 0;
      Mask162 inter = ua_uncovered_intersection(uc, clues, &had_unc);
      if (!had_unc) {
        Mask162 ua = m_zero();
        if (check_unique(clues, S, uc, node_cap, &ua)) {
          dig_minimal(clues, S, uc, node_cap);
          return 1;
        }
        if (m_is_zero(&ua)) { m_set(clues, r2); continue; }
        inter = ua;
      }
      m_clr(&inter, r1);
      m_clr(&inter, r2);
      inter.w[0] &= ~clues->w[0];
      inter.w[1] &= ~clues->w[1];
      inter.w[2] &= ~clues->w[2];
      if (!m_is_zero(&inter)) {
        int cands[162], nc = m_to_list(&inter, cands);
        shuffle_ints(cands, nc);
        int lim = nc < 16 ? nc : 16;
        for (int k = 0; k < lim; k++) {
          int a = cands[k];
          if (!m_get(&inter, a)) continue;
          m_set(clues, a);
          Mask162 ua = m_zero();
          if (check_unique(clues, S, uc, node_cap, &ua)) {
            dig_minimal(clues, S, uc, node_cap);
            return 1;
          }
          m_clr(clues, a);
          if (!m_is_zero(&ua)) {
            m_and_eq(&inter, &ua);
            if (m_is_zero(&inter)) break;
          }
        }
      }
      m_set(clues, r2);
    }
    m_set(clues, r1);
  }
  return 0;
}

static int plateau_1out_1in(Mask162 *clues, const u8 S[162], UACache *uc, int node_cap) {
  int list[162];
  int n = m_to_list(clues, list);
  shuffle_ints(list, n);
  int tries = n < 12 ? n : 12;
  for (int i = 0; i < tries; i++) {
    if (should_stop()) return 0;
    int r1 = list[i];
    m_clr(clues, r1);
    int had_unc = 0;
    Mask162 inter = ua_uncovered_intersection(uc, clues, &had_unc);
    if (!had_unc) {
      Mask162 ua = m_zero();
      if (check_unique(clues, S, uc, node_cap, &ua)) {
        dig_minimal(clues, S, uc, node_cap);
        return 1;
      }
      if (m_is_zero(&ua)) { m_set(clues, r1); continue; }
      inter = ua;
    }
    m_clr(&inter, r1);
    inter.w[0] &= ~clues->w[0];
    inter.w[1] &= ~clues->w[1];
    inter.w[2] &= ~clues->w[2];
    if (!m_is_zero(&inter)) {
      int cands[162], nc = m_to_list(&inter, cands);
      shuffle_ints(cands, nc);
      int limit = nc < 8 ? nc : 8;
      for (int k = 0; k < limit; k++) {
        int a = cands[k];
        if (!m_get(&inter, a)) continue;
        m_set(clues, a);
        Mask162 ua = m_zero();
        if (check_unique(clues, S, uc, node_cap, &ua)) {
          dig_minimal(clues, S, uc, node_cap);
          return 1;
        }
        m_clr(clues, a);
        if (!m_is_zero(&ua)) {
          m_and_eq(&inter, &ua);
          if (m_is_zero(&inter)) break;
        }
      }
    }
    m_set(clues, r1);
  }
  return 0;
}

static int sample_3out_2in(Mask162 *clues, const u8 S[162], UACache *uc, int node_cap, int max_triples) {
  int list[162];
  int n = m_to_list(clues, list);
  if (n < 4) return 0;
  for (int t = 0; t < max_triples; t++) {
    if (should_stop()) return 0;
    int i1 = rng_int(n);
    int i2 = rng_int(n - 1); if (i2 >= i1) i2++;
    int i3 = rng_int(n - 2);
    int a = i1 < i2 ? i1 : i2, b = i1 < i2 ? i2 : i1;
    if (i3 >= a) i3++;
    if (i3 >= b) i3++;
    int r1 = list[i1], r2 = list[i2], r3 = list[i3];
    m_clr(clues, r1); m_clr(clues, r2); m_clr(clues, r3);
    int best_ui = -1, best_sz = 999;
    for (int u = 0; u < uc->n; u++) {
      if (!m_intersects(&uc->uas[u], clues) && uc->sz[u] < best_sz) {
        best_sz = uc->sz[u];
        best_ui = u;
      }
    }
    Mask162 target_ua = m_zero();
    int target_sz = 999;
    if (best_ui >= 0) {
      target_ua = uc->uas[best_ui];
      target_sz = uc->sz[best_ui];
    } else {
      Mask162 ua = m_zero();
      if (check_unique(clues, S, uc, node_cap, &ua)) {
        dig_minimal(clues, S, uc, node_cap);
        return 1;
      }
      if (m_is_zero(&ua)) { m_set(clues, r1); m_set(clues, r2); m_set(clues, r3); continue; }
      target_ua = ua;
      target_sz = m_popcount(&ua);
    }
    if (target_sz <= 16) {
      int c1s[162], nc1 = m_to_list(&target_ua, c1s);
      shuffle_ints(c1s, nc1);
      int lim1 = nc1 < 6 ? nc1 : 6;
      for (int k1 = 0; k1 < lim1; k1++) {
        int a1 = c1s[k1];
        if (a1 == r1 || a1 == r2 || a1 == r3 || m_get(clues, a1)) continue;
        m_set(clues, a1);
        int had_unc = 0;
        Mask162 inter = ua_uncovered_intersection(uc, clues, &had_unc);
        if (!had_unc) {
          Mask162 ua = m_zero();
          if (check_unique(clues, S, uc, node_cap, &ua)) {
            dig_minimal(clues, S, uc, node_cap);
            return 1;
          }
          inter = ua;
        }
        m_clr(&inter, r1); m_clr(&inter, r2); m_clr(&inter, r3);
        inter.w[0] &= ~clues->w[0];
        inter.w[1] &= ~clues->w[1];
        inter.w[2] &= ~clues->w[2];
        if (!m_is_zero(&inter)) {
          int c2s[162], nc2 = m_to_list(&inter, c2s);
          shuffle_ints(c2s, nc2);
          int lim2 = nc2 < 6 ? nc2 : 6;
          for (int k2 = 0; k2 < lim2; k2++) {
            int a2 = c2s[k2];
            if (!m_get(&inter, a2)) continue;
            m_set(clues, a2);
            Mask162 ua = m_zero();
            if (check_unique(clues, S, uc, node_cap, &ua)) {
              dig_minimal(clues, S, uc, node_cap);
              return 1;
            }
            m_clr(clues, a2);
            if (!m_is_zero(&ua)) {
              m_and_eq(&inter, &ua);
              if (m_is_zero(&inter)) break;
            }
          }
        }
        m_clr(clues, a1);
      }
    }
    m_set(clues, r1); m_set(clues, r2); m_set(clues, r3);
  }
  return 0;
}

static void clue_local_search(Mask162 *clues, const u8 S[162], UACache *uc, int node_cap, int intensity) {
  dig_minimal(clues, S, uc, node_cap);
  Mask162 best = *clues;
  int best_n = m_popcount(&best);
  while (sweep_2out_1in(clues, S, uc, node_cap)) {
    int cur_n = m_popcount(clues);
    if (cur_n < best_n) { best = *clues; best_n = cur_n; }
  }
  for (int r = 0; r < intensity; r++) {
    if (should_stop()) break;
    if (r % 2 == 0) {
      for (int step = 0; step < 3; step++) {
        if (!plateau_1out_1in(clues, S, uc, node_cap)) break;
      }
      while (sweep_2out_1in(clues, S, uc, node_cap)) {}
    } else {
      Mask162 trial = best;
      int list[162], nl = m_to_list(&trial, list);
      shuffle_ints(list, nl);
      int drop = 3 + rng_int(2);
      if (drop > nl - 1) drop = nl - 1;
      for (int k = 0; k < drop; k++) m_clr(&trial, list[k]);
      if (repair_unique(&trial, S, uc, node_cap, drop + 3)) {
        dig_minimal(&trial, S, uc, node_cap);
        while (sweep_2out_1in(&trial, S, uc, node_cap)) {}
        if (m_popcount(&trial) <= m_popcount(clues)) *clues = trial;
      }
    }
    int cur_n = m_popcount(clues);
    if (cur_n < best_n) {
      best = *clues; best_n = cur_n;
      if (sample_3out_2in(clues, S, uc, node_cap, 80)) {
        while (sweep_2out_1in(clues, S, uc, node_cap)) {}
        if (m_popcount(clues) < best_n) { best = *clues; best_n = m_popcount(clues); }
      }
    }
  }
  *clues = best;
}

static int mutate_grid_swap(u8 S_new[162], Mask162 *clues_new, const u8 S[162], const Mask162 *clues, const UACache *uc) {
  if (uc->nswaps == 0) return 0;
  int cand[MAX_SWAPS], nc = 0;
  for (int i = 0; i < uc->nswaps; i++) {
    Mask162 hit = m_and(&uc->swaps[i].mask, clues);
    if (m_popcount(&hit) <= 2) cand[nc++] = i;
  }
  if (nc == 0) return 0;
  const SwapMove *sw = &uc->swaps[cand[rng_int(nc)]];
  for (int i = 0; i < 162; i++) S_new[i] = S[i];
  *clues_new = *clues;
  int cells[162], n = m_to_list(&sw->mask, cells);
  for (int i = 0; i < n; i++) {
    int c = cells[i];
    S_new[c] = (S_new[c] == sw->d1) ? sw->d2 : sw->d1;
    m_clr(clues_new, c);
  }
  return 1;
}

static int mutate_alt_jump(u8 S_new[162], Mask162 *clues_new, const u8 S[162], const Mask162 *clues, int node_cap) {
  *clues_new = *clues;
  int list[162], n = m_to_list(clues_new, list);
  if (n < 5) return 0;
  shuffle_ints(list, n);
  int drop = 2 + rng_int(3);
  for (int i = 0; i < drop; i++) m_clr(clues_new, list[i]);
  return find_alt_solution(clues_new, S, S_new, node_cap) == 1;
}

static int pair_ok(const u8 S[162]) {
  for (int i = 0; i < 162; i++) if (S[i] < 1 || S[i] > 9) return 0;
  for (int u = 0; u < 54; u++) {
    u16 seen = 0;
    for (int k = 0; k < 9; k++) {
      u8 d = S[UNIT_CELLS[u][k]];
      u16 bit = (u16)(1u << (d - 1));
      if (seen & bit) return 0;
      seen = (u16)(seen | bit);
    }
  }
  for (int i = 0; i < 81; i++) if (S[i] == S[i + 81]) return 0;
  return 1;
}

static void generate_screened_pair(u8 S[162], UACache *uc, int deranged_mode, int tries) {
  u8 best_S[162];
  int best_score = 999999;
  int made = 0;
  for (int t = 0; t < tries && !should_stop(); t++) {
    u8 cand_S[162];
    if (!generate_disjoint_pair(cand_S, deranged_mode)) continue;
    mine_2digit_uas(uc, cand_S);
    int score = uc->ua4_count * 4 + uc->n;
    if (score < best_score) {
      best_score = score;
      for (int i = 0; i < 162; i++) best_S[i] = cand_S[i];
      made = 1;
    }
  }
  if (!made) {
    for (int i = 0; i < 162; i++) S[i] = 0;
    return;
  }
  for (int i = 0; i < 162; i++) S[i] = best_S[i];
  mine_2digit_uas(uc, S);
}

static void publish(const u8 S[162], const Mask162 *clues) {
  int clues_n = m_popcount(clues);
  for (int i = 0; i < 162; i++) {
    puzzle_out[i] = m_get(clues, i) ? S[i] : 0;
    solution_out[i] = S[i];
  }
  if (clues_n < (int)best_clues_value) best_clues_value = (u32)clues_n;
  for (int i = 0; i < 162; i++) seed_best_sol[i] = S[i];
  seed_best_clues = *clues;
  seed_have_best = 1;
  host_breakthrough(clues_n, (int)(host_now_ms() - search_started));
}

static Mask162 clues_from_puzzle(const u8 puzzle[162]) {
  Mask162 clues = m_zero();
  for (int i = 0; i < 162; i++) if (puzzle[i]) m_set(&clues, i);
  return clues;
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
  init_topology();
  rng_state = ((u64)seed_hi << 32) | seed_lo;
  if (!rng_state) rng_state = 0x123456789abcdef0ULL;
  best_clues_value = 163;
  stop_cache = 0;
  stop_checks = 0;
  seed_have_best = 0;
  search_started = host_now_ms();

  u8 cur_S[162];
  Mask162 cur_clues = m_zero();
  int cur_k = 999;
  int have_cur = 0;
  UACache uc;

  if (seed_mode && pair_ok(seed_solution)) {
    for (int i = 0; i < 162; i++) cur_S[i] = seed_solution[i];
    mine_2digit_uas(&uc, cur_S);
    cur_clues = seed_mode == 2 ? clues_from_puzzle(seed_puzzle) : m_all162();
    if (seed_mode != 2 || !check_unique(&cur_clues, cur_S, &uc, NODE_CAP, 0)) cur_clues = m_all162();
    clue_local_search(&cur_clues, cur_S, &uc, NODE_CAP, 6);
    if (!should_stop() && check_unique(&cur_clues, cur_S, &uc, NODE_CAP * 4, 0)) {
      publish(cur_S, &cur_clues);
      cur_k = m_popcount(&cur_clues);
      have_cur = 1;
    }
  }

  while (!should_stop()) {
    u8 S[162];
    Mask162 clues;
    if (!have_cur || rng_int(100) < 35) {
      if (seed_mode && pair_ok(seed_solution)) {
        if (seed_have_best && rng_int(2)) {
          for (int i = 0; i < 162; i++) S[i] = seed_best_sol[i];
        } else {
          for (int i = 0; i < 162; i++) S[i] = seed_solution[i];
        }
      } else {
        int deranged = rng_int(100) < 20;
        generate_screened_pair(S, &uc, deranged, deranged ? 6 : 10);
      }
      if (!pair_ok(S)) continue;
      mine_2digit_uas(&uc, S);
      clues = m_all162();
      clue_local_search(&clues, S, &uc, NODE_CAP, 6);
    } else {
      mine_2digit_uas(&uc, cur_S);
      int mode = rng_int(100);
      if (mode < 40) {
        for (int i = 0; i < 162; i++) S[i] = cur_S[i];
        clues = cur_clues;
        clue_local_search(&clues, S, &uc, NODE_CAP, 8);
      } else {
        u8 S2[162];
        Mask162 cl2;
        int ok = (mode < 70)
          ? mutate_grid_swap(S2, &cl2, cur_S, &cur_clues, &uc)
          : mutate_alt_jump(S2, &cl2, cur_S, &cur_clues, NODE_CAP);
        if (!ok || !pair_ok(S2)) continue;
        UACache uc2;
        mine_2digit_uas(&uc2, S2);
        if (!repair_unique(&cl2, S2, &uc2, NODE_CAP, 9)) continue;
        clue_local_search(&cl2, S2, &uc2, NODE_CAP, 5);
        for (int i = 0; i < 162; i++) S[i] = S2[i];
        clues = cl2;
        uc = uc2;
      }
    }
    if (should_stop()) break;
    if (!pair_ok(S) || !check_unique(&clues, S, &uc, NODE_CAP * 4, 0)) continue;
    int k = m_popcount(&clues);
    if (k <= (int)best_clues_value) publish(S, &clues);
    if (!have_cur || k <= cur_k) {
      for (int i = 0; i < 162; i++) cur_S[i] = S[i];
      cur_clues = clues;
      cur_k = k;
      have_cur = 1;
    }
  }
}
