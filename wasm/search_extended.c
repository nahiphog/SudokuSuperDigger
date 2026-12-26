// Continuous minimal-clue search for Extended Sudoku, Version 2 default layout.
// 108 active cells, 36 nine-cell units, 144-character board strings.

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

#define NCELLS 108
#define NUNITS 36
#define ALL_DIGITS 0x1FFu
#define MAX_UAS 2048
#define MAX_SWAPS 256

typedef struct {
  u64 lo;
  u64 hi;
} Mask108;

typedef struct {
  u16 cand[NCELLS];
  u8 val[NCELLS];
  u64 dirty_units;
  int unassigned;
  int differs;
} State;

typedef struct {
  Mask108 uas[MAX_UAS];
  u8 sz[MAX_UAS];
  int count;
  int ua4_count;
  Mask108 swaps[MAX_SWAPS];
  u8 swap_d1[MAX_SWAPS];
  u8 swap_d2[MAX_SWAPS];
  int swap_cnt;
} UACache;

static int active_to_board[NCELLS];
static int board_to_active[144];
static int cell_row[NCELLS];
static int cell_col[NCELLS];
static int cell_box[NCELLS];
static u64 cell_unit_mask[NCELLS];
static int unit_cells[NUNITS][9];
static int peers[NCELLS][20];
static int peer_count[NCELLS];
static Mask108 peer_mask[NCELLS];

static u8 puzzle_out[144];
static u8 solution_out[144];
static u32 best_clues_value = 109;
static u8 seed_solution[144];
static u8 seed_puzzle[144];
static int seed_mode;
static u8 seed_best_sol[NCELLS];
static Mask108 seed_best_clues;
static int seed_have_best;
static int seed_gens;

static u64 rng_state;
static u32 stop_cache;
static u32 stop_checks;
static int solve_stopped;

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

static Mask108 m_zero(void) {
  Mask108 m;
  m.lo = 0;
  m.hi = 0;
  return m;
}
static Mask108 m_all(void) {
  Mask108 m;
  m.lo = ~0ULL;
  m.hi = (1ULL << 44) - 1ULL;
  return m;
}
static int m_empty(Mask108 m) { return (m.lo | m.hi) == 0; }
static int m_test(Mask108 m, int c) { return c < 64 ? (int)((m.lo >> c) & 1ULL) : (int)((m.hi >> (c - 64)) & 1ULL); }
static void m_set(Mask108 *m, int c) {
  if (c < 64) m->lo |= 1ULL << c;
  else m->hi |= 1ULL << (c - 64);
}
static void m_clr(Mask108 *m, int c) {
  if (c < 64) m->lo &= ~(1ULL << c);
  else m->hi &= ~(1ULL << (c - 64));
}
static Mask108 m_and(Mask108 a, Mask108 b) {
  Mask108 r;
  r.lo = a.lo & b.lo;
  r.hi = a.hi & b.hi;
  return r;
}
static Mask108 m_andnot(Mask108 a, Mask108 b) {
  Mask108 r;
  r.lo = a.lo & ~b.lo;
  r.hi = a.hi & ~b.hi;
  return r;
}
static int m_intersects(Mask108 a, Mask108 b) { return ((a.lo & b.lo) | (a.hi & b.hi)) != 0; }
static int m_eq(Mask108 a, Mask108 b) { return a.lo == b.lo && a.hi == b.hi; }
static int m_popcount(Mask108 m) {
  int n = 0;
  u64 x = m.lo;
  while (x) {
    n++;
    x &= x - 1;
  }
  x = m.hi;
  while (x) {
    n++;
    x &= x - 1;
  }
  return n;
}
static int m_lsb(Mask108 *m) {
  if (m->lo) {
    int c = 0;
    u64 x = m->lo;
    while ((x & 1ULL) == 0) {
      x >>= 1;
      c++;
    }
    m->lo &= m->lo - 1;
    return c;
  }
  if (m->hi) {
    int c = 0;
    u64 x = m->hi;
    while ((x & 1ULL) == 0) {
      x >>= 1;
      c++;
    }
    m->hi &= m->hi - 1;
    return 64 + c;
  }
  return -1;
}

static int is_black_rc(int r, int c) {
  int br = r / 3, bc = c / 3;
  return (br == 0 && bc == 3) || (br == 1 && bc == 1) || (br == 2 && bc == 2) || (br == 3 && bc == 0);
}

static void init_geometry(void) {
  int idx = 0, box_map[16], bidx = 0;
  for (int br = 0; br < 4; br++)
    for (int bc = 0; bc < 4; bc++) box_map[br * 4 + bc] = is_black_rc(br * 3, bc * 3) ? -1 : bidx++;
  for (int b = 0; b < 144; b++) board_to_active[b] = -1;
  for (int r = 0; r < 12; r++) {
    for (int c = 0; c < 12; c++) {
      if (is_black_rc(r, c)) continue;
      int b = r * 12 + c;
      active_to_board[idx] = b;
      board_to_active[b] = idx;
      cell_row[idx] = r;
      cell_col[idx] = c;
      cell_box[idx] = box_map[(r / 3) * 4 + (c / 3)];
      idx++;
    }
  }
  int ucnt[NUNITS];
  for (int u = 0; u < NUNITS; u++) ucnt[u] = 0;
  for (int c = 0; c < NCELLS; c++) {
    int u0 = cell_row[c], u1 = 12 + cell_col[c], u2 = 24 + cell_box[c];
    cell_unit_mask[c] = (1ULL << u0) | (1ULL << u1) | (1ULL << u2);
    unit_cells[u0][ucnt[u0]++] = c;
    unit_cells[u1][ucnt[u1]++] = c;
    unit_cells[u2][ucnt[u2]++] = c;
  }
  for (int c = 0; c < NCELLS; c++) {
    int p = 0;
    peer_mask[c] = m_zero();
    for (int o = 0; o < NCELLS; o++) {
      if (o == c) continue;
      if (cell_row[o] == cell_row[c] || cell_col[o] == cell_col[c] || cell_box[o] == cell_box[c]) {
        peers[c][p++] = o;
        m_set(&peer_mask[c], o);
      }
    }
    peer_count[c] = p;
  }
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

static u8 popcnt16(u16 x) {
  u8 n = 0;
  while (x) {
    n++;
    x = (u16)(x & (u16)(x - 1));
  }
  return n;
}
static int ctz16(u16 x) {
  int n = 0;
  while (x && (x & 1) == 0) {
    x >>= 1;
    n++;
  }
  return n;
}

static int assign_and_propagate(State *st, int start_cell, int start_dig, const u8 *avoid_S) {
  int q_cell[NCELLS], q_dig[NCELLS], qh = 0, qt = 0;
  q_cell[qt] = start_cell;
  q_dig[qt] = start_dig;
  qt++;
  for (;;) {
    if (should_stop()) {
      solve_stopped = 1;
      return 0;
    }
    while (qh < qt) {
      int c = q_cell[qh], d = q_dig[qh];
      qh++;
      u16 bit = (u16)(1u << (d - 1));
      if (st->val[c]) {
        if (st->val[c] != d) return 0;
        continue;
      }
      if (!(st->cand[c] & bit)) return 0;
      st->val[c] = (u8)d;
      st->cand[c] = bit;
      st->unassigned--;
      if (avoid_S && d != avoid_S[c]) st->differs = 1;
      st->dirty_units |= cell_unit_mask[c];
      for (int i = 0; i < peer_count[c]; i++) {
        int o = peers[c][i];
        u16 m = st->cand[o];
        if (m & bit) {
          if (st->val[o]) return 0;
          m = (u16)(m & (u16)~bit);
          if (!m) return 0;
          st->cand[o] = m;
          st->dirty_units |= cell_unit_mask[o];
          if ((m & (u16)(m - 1)) == 0) {
            q_cell[qt] = o;
            q_dig[qt] = ctz16(m) + 1;
            qt++;
          }
        }
      }
    }
    if (st->unassigned == 0) return 1;
    u64 du = st->dirty_units;
    st->dirty_units = 0;
    while (du) {
      int u = 0;
      u64 bit = du;
      while ((bit & 1ULL) == 0) {
        bit >>= 1;
        u++;
      }
      du &= du - 1;
      u16 once = 0, twice = 0, assigned = 0;
      const int *uc = unit_cells[u];
      for (int i = 0; i < 9; i++) {
        int c = uc[i];
        if (st->val[c]) assigned = (u16)(assigned | (u16)(1u << (st->val[c] - 1)));
        else {
          u16 m = st->cand[c];
          twice = (u16)(twice | (once & m));
          once = (u16)(once | m);
        }
      }
      u16 missing = (u16)(ALL_DIGITS ^ assigned);
      if (missing & (u16)~once) return 0;
      u16 singles = (u16)(missing & once & (u16)~twice);
      if (!singles) continue;
      for (int i = 0; i < 9; i++) {
        int c = uc[i];
        if (!st->val[c]) {
          u16 hit = (u16)(st->cand[c] & singles);
          if (hit) {
            if (hit & (u16)(hit - 1)) return 0;
            q_cell[qt] = c;
            q_dig[qt] = ctz16(hit) + 1;
            qt++;
          }
        }
      }
    }
    if (qh == qt) break;
  }
  return 1;
}

static int dfs_alt(State *st, const u8 *S, u8 *alt_out) {
  if (should_stop()) {
    solve_stopped = 1;
    return -1;
  }
  if (st->unassigned == 0) {
    if (!st->differs) return 0;
    if (alt_out) memcpy(alt_out, st->val, NCELLS);
    return 1;
  }
  int best = -1, best_cnt = 10;
  for (int c = 0; c < NCELLS; c++) {
    if (!st->val[c]) {
      int cnt = popcnt16(st->cand[c]);
      if (cnt < best_cnt) {
        best_cnt = cnt;
        best = c;
        if (cnt == 2) break;
      }
    }
  }
  u16 m = st->cand[best];
  int s_dig = S[best];
  u16 s_bit = (u16)(1u << (s_dig - 1));
  u16 non_s = (u16)(m & (u16)~s_bit);
  while (non_s) {
    int d = ctz16(non_s) + 1;
    non_s = (u16)(non_s & (u16)(non_s - 1));
    State next = *st;
    if (assign_and_propagate(&next, best, d, S)) {
      int r = dfs_alt(&next, S, alt_out);
      if (r != 0) return r;
    } else if (solve_stopped) return -1;
  }
  if (m & s_bit) {
    State next = *st;
    if (assign_and_propagate(&next, best, s_dig, S)) {
      int r = dfs_alt(&next, S, alt_out);
      if (r != 0) return r;
    } else if (solve_stopped) return -1;
  }
  return 0;
}

static int find_alt_solution(Mask108 clues, const u8 *S, u8 *alt_out) {
  State st;
  for (int c = 0; c < NCELLS; c++) {
    st.cand[c] = ALL_DIGITS;
    st.val[c] = 0;
  }
  st.dirty_units = (1ULL << NUNITS) - 1ULL;
  st.unassigned = NCELLS;
  st.differs = 0;
  solve_stopped = 0;
  Mask108 tmp = clues;
  int c;
  while ((c = m_lsb(&tmp)) >= 0) {
    if (!assign_and_propagate(&st, c, S[c], S)) return solve_stopped ? -1 : 0;
  }
  return dfs_alt(&st, S, alt_out);
}

static int gen_dfs(State *st) {
  if (st->unassigned == 0) return 1;
  if (should_stop()) return 0;
  int best = -1, best_cnt = 10;
  for (int c = 0; c < NCELLS; c++) {
    if (!st->val[c]) {
      int cnt = popcnt16(st->cand[c]);
      if (cnt < best_cnt) {
        best_cnt = cnt;
        best = c;
        if (cnt == 1) break;
      }
    }
  }
  int digs[9], nd = 0;
  u16 m = st->cand[best];
  while (m) {
    digs[nd++] = ctz16(m) + 1;
    m = (u16)(m & (u16)(m - 1));
  }
  for (int i = nd - 1; i > 0; i--) {
    int j = rng_int(i + 1);
    int t = digs[i];
    digs[i] = digs[j];
    digs[j] = t;
  }
  for (int i = 0; i < nd; i++) {
    State next = *st;
    if (assign_and_propagate(&next, best, digs[i], 0) && gen_dfs(&next)) {
      *st = next;
      return 1;
    }
  }
  return 0;
}

static int generate_completed(u8 *S) {
  State st;
  for (int c = 0; c < NCELLS; c++) {
    st.cand[c] = ALL_DIGITS;
    st.val[c] = 0;
  }
  st.dirty_units = (1ULL << NUNITS) - 1ULL;
  st.unassigned = NCELLS;
  st.differs = 0;
  if (!gen_dfs(&st)) return 0;
  memcpy(S, st.val, NCELLS);
  return 1;
}

static void ua_add(UACache *uc, Mask108 m) {
  int s = m_popcount(m);
  if (s == 0) return;
  for (int i = 0; i < uc->count; i++) if (m_eq(uc->uas[i], m)) return;
  if (uc->count < MAX_UAS) {
    int pos = uc->count++;
    if (s <= 14) {
      while (pos > 0 && uc->sz[pos - 1] > s) {
        uc->uas[pos] = uc->uas[pos - 1];
        uc->sz[pos] = uc->sz[pos - 1];
        pos--;
      }
    }
    uc->uas[pos] = m;
    uc->sz[pos] = (u8)s;
  } else if (s < uc->sz[MAX_UAS - 1]) {
    int pos = MAX_UAS - 1;
    while (pos > 0 && uc->sz[pos - 1] > s) {
      uc->uas[pos] = uc->uas[pos - 1];
      uc->sz[pos] = uc->sz[pos - 1];
      pos--;
    }
    uc->uas[pos] = m;
    uc->sz[pos] = (u8)s;
  }
}

static void ua_init(UACache *uc, const u8 *S) {
  uc->count = 0;
  uc->ua4_count = 0;
  uc->swap_cnt = 0;
  int pos[10][12], pcnt[10];
  for (int d = 0; d < 10; d++) pcnt[d] = 0;
  for (int c = 0; c < NCELLS; c++) pos[S[c]][pcnt[S[c]]++] = c;
  for (int d1 = 1; d1 <= 8; d1++) {
    for (int d2 = d1 + 1; d2 <= 9; d2++) {
      int nodes[24];
      for (int i = 0; i < 12; i++) {
        nodes[i] = pos[d1][i];
        nodes[12 + i] = pos[d2][i];
      }
      u8 vis[24];
      for (int i = 0; i < 24; i++) vis[i] = 0;
      for (int i = 0; i < 24; i++) {
        if (vis[i]) continue;
        int q[24], qh = 0, qt = 0;
        q[qt++] = i;
        vis[i] = 1;
        Mask108 comp = m_zero();
        while (qh < qt) {
          int u = q[qh++];
          int cu = nodes[u];
          m_set(&comp, cu);
          int start = u < 12 ? 12 : 0;
          for (int v = start; v < start + 12; v++) {
            if (!vis[v] && m_test(peer_mask[cu], nodes[v])) {
              vis[v] = 1;
              q[qt++] = v;
            }
          }
        }
        int sz = m_popcount(comp);
        if (sz == 4) uc->ua4_count++;
        if (sz <= 10 && uc->swap_cnt < MAX_SWAPS) {
          uc->swaps[uc->swap_cnt] = comp;
          uc->swap_d1[uc->swap_cnt] = (u8)d1;
          uc->swap_d2[uc->swap_cnt] = (u8)d2;
          uc->swap_cnt++;
        }
        ua_add(uc, comp);
      }
    }
  }
}

static int ua_hits_all(const UACache *uc, Mask108 clues) {
  for (int i = 0; i < uc->count; i++) if (!m_intersects(clues, uc->uas[i])) return 0;
  return 1;
}

static Mask108 diff_mask(const u8 *S, const u8 *alt) {
  Mask108 d = m_zero();
  for (int c = 0; c < NCELLS; c++) if (S[c] != alt[c]) m_set(&d, c);
  return d;
}

static int is_unique_cached(Mask108 clues, const u8 *S, UACache *uc) {
  if (!ua_hits_all(uc, clues)) return 0;
  u8 alt[NCELLS];
  int r = find_alt_solution(clues, S, alt);
  if (r == 1) {
    ua_add(uc, diff_mask(S, alt));
    return 0;
  }
  return r == 0;
}

static void format_out(Mask108 clues, const u8 *S) {
  for (int b = 0; b < 144; b++) {
    int c = board_to_active[b];
    puzzle_out[b] = (c < 0 || !m_test(clues, c)) ? 0 : S[c];
    solution_out[b] = c < 0 ? 0 : S[c];
  }
}

static void publish(Mask108 clues, const u8 *S) {
  int k = m_popcount(clues);
  format_out(clues, S);
  memcpy(seed_best_sol, S, NCELLS);
  seed_best_clues = clues;
  seed_have_best = 1;
  if ((u32)k < best_clues_value) best_clues_value = (u32)k;
  host_breakthrough(k, 0);
}

static Mask108 redig_minimal(Mask108 clues, const u8 *S, UACache *uc) {
  int list[NCELLS], n = 0;
  Mask108 tmp = clues;
  int c;
  while ((c = m_lsb(&tmp)) >= 0) list[n++] = c;
  for (int i = n - 1; i > 0; i--) {
    int j = rng_int(i + 1);
    int t = list[i];
    list[i] = list[j];
    list[j] = t;
  }
  for (int i = 0; i < n; i++) {
    if (should_stop()) return clues;
    m_clr(&clues, list[i]);
    if (!is_unique_cached(clues, S, uc)) m_set(&clues, list[i]);
    else if (m_popcount(clues) < (int)best_clues_value) publish(clues, S);
  }
  return clues;
}

static int try_2out_1in(Mask108 *clues, const u8 *S, UACache *uc) {
  int list[NCELLS], n = 0;
  Mask108 tmp = *clues;
  int c;
  while ((c = m_lsb(&tmp)) >= 0) list[n++] = c;
  for (int i = n - 1; i > 0; i--) {
    int j = rng_int(i + 1);
    int t = list[i];
    list[i] = list[j];
    list[j] = t;
  }
  for (int i = 0; i < n; i++) {
    for (int j = i + 1; j < n; j++) {
      if (should_stop()) return 0;
      Mask108 base = *clues;
      m_clr(&base, list[i]);
      m_clr(&base, list[j]);
      Mask108 inter = m_andnot(m_all(), *clues);
      for (int u = 0; u < uc->count; u++) {
        if (!m_intersects(base, uc->uas[u])) {
          inter = m_and(inter, uc->uas[u]);
          if (m_empty(inter)) break;
        }
      }
      if (m_empty(inter)) continue;
      int x;
      while ((x = m_lsb(&inter)) >= 0) {
        Mask108 cand = base;
        m_set(&cand, x);
        u8 alt[NCELLS];
        int r = find_alt_solution(cand, S, alt);
        if (r == 0) {
          *clues = redig_minimal(cand, S, uc);
          return 1;
        }
        if (r < 0) return 0;
        Mask108 new_ua = diff_mask(S, alt);
        ua_add(uc, new_ua);
        inter = m_and(inter, new_ua);
      }
    }
  }
  return 0;
}

static int try_1out_1in(Mask108 *clues, const u8 *S, UACache *uc) {
  int list[NCELLS], n = 0;
  Mask108 tmp = *clues;
  int c;
  while ((c = m_lsb(&tmp)) >= 0) list[n++] = c;
  for (int i = n - 1; i > 0; i--) {
    int j = rng_int(i + 1);
    int t = list[i];
    list[i] = list[j];
    list[j] = t;
  }
  int tries = n < 14 ? n : 14;
  for (int i = 0; i < tries; i++) {
    if (should_stop()) return 0;
    Mask108 base = *clues;
    m_clr(&base, list[i]);
    Mask108 inter = m_andnot(m_all(), *clues);
    for (int u = 0; u < uc->count; u++) {
      if (!m_intersects(base, uc->uas[u])) {
        inter = m_and(inter, uc->uas[u]);
        if (m_empty(inter)) break;
      }
    }
    if (m_empty(inter)) continue;
    int cands[NCELLS], nc = 0, x;
    while ((x = m_lsb(&inter)) >= 0) cands[nc++] = x;
    for (int a = nc - 1; a > 0; a--) {
      int b = rng_int(a + 1);
      int t = cands[a];
      cands[a] = cands[b];
      cands[b] = t;
    }
    for (int a = 0; a < nc; a++) {
      Mask108 cand = base;
      m_set(&cand, cands[a]);
      if (is_unique_cached(cand, S, uc)) {
        *clues = redig_minimal(cand, S, uc);
        return 1;
      }
    }
  }
  return 0;
}

static int try_3out_2in(Mask108 *clues, const u8 *S, UACache *uc, int max_triples, int exhaustive) {
  int list[NCELLS], n = 0;
  Mask108 tmp = *clues;
  int c;
  while ((c = m_lsb(&tmp)) >= 0) list[n++] = c;
  if (n < 3) return 0;
  for (int i = n - 1; i > 0; i--) {
    int j = rng_int(i + 1);
    int t = list[i];
    list[i] = list[j];
    list[j] = t;
  }
  int tested = 0;
  int solve_cap = exhaustive ? 400 : 80;
  int total_iter = exhaustive ? (n * (n - 1) * (n - 2)) / 6 : max_triples;
  int ii = 0, jj = 1, kk = 2;
  for (int t = 0; t < total_iter; t++) {
    if (should_stop()) return 0;
    int i, j, k;
    if (exhaustive) {
      i = ii;
      j = jj;
      k = kk;
      if (++kk >= n) {
        if (++jj >= n - 1) {
          ii++;
          jj = ii + 1;
        }
        kk = jj + 1;
      }
    } else {
      i = rng_int(n);
      j = rng_int(n - 1);
      if (j >= i) j++;
      k = rng_int(n - 2);
      if (k >= (i < j ? i : j)) k++;
      if (k >= (i < j ? j : i)) k++;
    }
    Mask108 base = *clues;
    m_clr(&base, list[i]);
    m_clr(&base, list[j]);
    m_clr(&base, list[k]);
    int unhit[256], nu = 0, min_u = -1, min_sz = 999;
    for (int u = 0; u < uc->count && nu < 256; u++) {
      if (!m_intersects(base, uc->uas[u])) {
        unhit[nu++] = u;
        if (uc->sz[u] < min_sz) {
          min_sz = uc->sz[u];
          min_u = u;
        }
      }
    }
    if (nu == 0) continue;
    Mask108 avail = m_andnot(m_all(), *clues);
    Mask108 first_cands = m_and(uc->uas[min_u], avail);
    int x;
    while ((x = m_lsb(&first_cands)) >= 0) {
      Mask108 inter2 = avail;
      m_clr(&inter2, x);
      for (int idx = 0; idx < nu; idx++) {
        Mask108 um = uc->uas[unhit[idx]];
        if (!m_test(um, x)) {
          inter2 = m_and(inter2, um);
          if (m_empty(inter2)) break;
        }
      }
      if (m_empty(inter2)) continue;
      int y;
      while ((y = m_lsb(&inter2)) >= 0) {
        if (y <= x && m_test(uc->uas[min_u], y)) continue;
        Mask108 cand = base;
        m_set(&cand, x);
        m_set(&cand, y);
        tested++;
        u8 alt[NCELLS];
        int r = find_alt_solution(cand, S, alt);
        if (r == 0) {
          *clues = redig_minimal(cand, S, uc);
          return 1;
        }
        if (r < 0) return 0;
        Mask108 new_ua = diff_mask(S, alt);
        ua_add(uc, new_ua);
        if (!m_test(new_ua, x)) inter2 = m_and(inter2, new_ua);
        if (tested >= solve_cap) return 0;
      }
    }
  }
  return 0;
}

static Mask108 repair_and_redig(Mask108 partial, const u8 *S, UACache *uc) {
  Mask108 clues = partial;
  for (int iter = 0; iter < 40; iter++) {
    if (should_stop()) return clues;
    for (int g = 0; g < 30; g++) {
      int score[NCELLS], unhit_cnt = 0;
      for (int c = 0; c < NCELLS; c++) score[c] = 0;
      for (int u = 0; u < uc->count; u++) {
        if (!m_intersects(clues, uc->uas[u])) {
          unhit_cnt++;
          int w = uc->sz[u] <= 4 ? 20 : uc->sz[u] <= 8 ? 8 : 3;
          Mask108 m = uc->uas[u];
          int c;
          while ((c = m_lsb(&m)) >= 0) score[c] += w;
        }
      }
      if (unhit_cnt == 0) break;
      int best_c = -1, best_sc = -1;
      for (int c = 0; c < NCELLS; c++) {
        if (!m_test(clues, c) && score[c] > 0) {
          int sc = score[c] * 4 + rng_int(6);
          if (sc > best_sc) {
            best_sc = sc;
            best_c = c;
          }
        }
      }
      if (best_c < 0) break;
      m_set(&clues, best_c);
    }
    u8 alt[NCELLS];
    int r = find_alt_solution(clues, S, alt);
    if (r == 0) break;
    if (r < 0) return clues;
    Mask108 ua = diff_mask(S, alt);
    ua_add(uc, ua);
    int cands[NCELLS], nc = 0, c;
    Mask108 m = m_andnot(ua, clues);
    while ((c = m_lsb(&m)) >= 0) cands[nc++] = c;
    if (nc > 0) m_set(&clues, cands[rng_int(nc)]);
  }
  return redig_minimal(clues, S, uc);
}

static Mask108 clue_local_search(Mask108 clues, const u8 *S, UACache *uc, int plateau_steps, int triples_budget, int exhaustive_32_thresh) {
  Mask108 best = clues;
  int best_k = m_popcount(best);
  while (try_2out_1in(&clues, S, uc)) {
    int k = m_popcount(clues);
    if (k < best_k) {
      best = clues;
      best_k = k;
    }
    if (k < (int)best_clues_value) publish(clues, S);
  }
  for (int step = 0; step < plateau_steps && !should_stop(); step++) {
    if (!try_1out_1in(&clues, S, uc)) break;
    while (try_2out_1in(&clues, S, uc)) {
      int k = m_popcount(clues);
      if (k < best_k) {
        best = clues;
        best_k = k;
        step = 0;
      }
      if (k < (int)best_clues_value) publish(clues, S);
    }
    int cur_k = m_popcount(clues);
    int do_exh = cur_k <= exhaustive_32_thresh;
    if (triples_budget > 0 && (do_exh || step % 3 == 2)) {
      if (try_3out_2in(&clues, S, uc, triples_budget, do_exh)) {
        int k = m_popcount(clues);
        if (k < best_k) {
          best = clues;
          best_k = k;
          step = 0;
        }
        if (k < (int)best_clues_value) publish(clues, S);
        while (try_2out_1in(&clues, S, uc)) {
          k = m_popcount(clues);
          if (k < best_k) {
            best = clues;
            best_k = k;
          }
          if (k < (int)best_clues_value) publish(clues, S);
        }
      }
    }
  }
  return best;
}

static int royle_small_ua_swap(Mask108 clues, const u8 *S, Mask108 *out_clues, u8 *out_S, int plateau_steps, int triples_budget, int exh_thresh) {
  UACache uc0;
  ua_init(&uc0, S);
  if (uc0.swap_cnt == 0) return 0;
  int pick = -1;
  for (int t = 0; t < 16; t++) {
    int idx = rng_int(uc0.swap_cnt);
    if (m_popcount(m_and(clues, uc0.swaps[idx])) <= 2) {
      pick = idx;
      break;
    }
  }
  if (pick < 0) pick = rng_int(uc0.swap_cnt);
  u8 new_S[NCELLS];
  memcpy(new_S, S, NCELLS);
  u8 d1 = uc0.swap_d1[pick], d2 = uc0.swap_d2[pick];
  Mask108 sm = uc0.swaps[pick];
  int c;
  while ((c = m_lsb(&sm)) >= 0) new_S[c] = new_S[c] == d1 ? d2 : d1;
  Mask108 partial = clues;
  if (rng_int(2) == 0) partial = m_andnot(partial, uc0.swaps[pick]);
  UACache uc1;
  ua_init(&uc1, new_S);
  Mask108 rep = repair_and_redig(partial, new_S, &uc1);
  Mask108 imp = clue_local_search(rep, new_S, &uc1, plateau_steps, triples_budget, exh_thresh);
  *out_clues = imp;
  memcpy(out_S, new_S, NCELLS);
  return 1;
}

static int alt_solution_jump(Mask108 clues, const u8 *S, Mask108 *out_clues, u8 *out_S, int plateau_steps, int triples_budget, int exh_thresh) {
  int list[NCELLS], n = 0;
  Mask108 tmp = clues;
  int c;
  while ((c = m_lsb(&tmp)) >= 0) list[n++] = c;
  if (n < 4) return 0;
  int drop = 1 + rng_int(2);
  Mask108 partial = clues;
  for (int d = 0; d < drop; d++) m_clr(&partial, list[rng_int(n)]);
  u8 alt[NCELLS];
  if (find_alt_solution(partial, S, alt) != 1) return 0;
  UACache uc;
  ua_init(&uc, alt);
  Mask108 rep = repair_and_redig(partial, alt, &uc);
  Mask108 imp = clue_local_search(rep, alt, &uc, plateau_steps, triples_budget, exh_thresh);
  *out_clues = imp;
  memcpy(out_S, alt, NCELLS);
  return 1;
}

static void board_to_active_solution(const u8 board[144], u8 S[NCELLS]) {
  for (int c = 0; c < NCELLS; c++) S[c] = board[active_to_board[c]];
}

static Mask108 clues_from_board(const u8 board[144]) {
  Mask108 clues = m_zero();
  for (int b = 0; b < 144; b++) {
    int c = board_to_active[b];
    if (c >= 0 && board[b]) m_set(&clues, c);
  }
  return clues;
}

static int solution_ok(const u8 S[NCELLS]) {
  for (int c = 0; c < NCELLS; c++) if (S[c] < 1 || S[c] > 9) return 0;
  for (int u = 0; u < NUNITS; u++) {
    u16 seen = 0;
    for (int i = 0; i < 9; i++) {
      u8 d = S[unit_cells[u][i]];
      u16 bit = (u16)(1u << (d - 1));
      if (seen & bit) return 0;
      seen = (u16)(seen | bit);
    }
  }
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
  init_geometry();
  rng_state = ((u64)seed_hi << 32) | seed_lo;
  if (!rng_state) rng_state = 0x123456789abcdef0ULL;
  best_clues_value = 109;
  stop_cache = 0;
  stop_checks = 0;
  seed_have_best = 0;
  seed_gens = 0;

  u8 cur_S[NCELLS];
  Mask108 cur_clues = m_zero();
  int cur_k = 999;
  int have_cur = 0;

  if (seed_mode) {
    board_to_active_solution(seed_solution, cur_S);
    if (solution_ok(cur_S)) {
      UACache uc;
      ua_init(&uc, cur_S);
      Mask108 clues = seed_mode == 2 ? clues_from_board(seed_puzzle) : m_all();
      if (seed_mode != 2 || !is_unique_cached(clues, cur_S, &uc)) clues = m_all();
      clues = redig_minimal(clues, cur_S, &uc);
      if (!should_stop() && is_unique_cached(clues, cur_S, &uc)) {
        publish(clues, cur_S);
        clues = clue_local_search(clues, cur_S, &uc, 8, 40, 26);
        if (!should_stop() && is_unique_cached(clues, cur_S, &uc)) publish(clues, cur_S);
        cur_clues = clues;
        memcpy(cur_S, cur_S, NCELLS);
        cur_k = m_popcount(clues);
        have_cur = 1;
      }
    }
  }

  while (!should_stop()) {
    u8 S[NCELLS];
    Mask108 clues;
    int exh = cur_k < 900 ? cur_k + 1 : 26;
    if (!have_cur || rng_int(100) < 20) {
      if (seed_mode) {
        if (seed_have_best && (seed_gens & 1)) memcpy(S, seed_best_sol, NCELLS);
        else board_to_active_solution(seed_solution, S);
        seed_gens++;
      } else {
        u8 bestS[NCELLS];
        int best_ua4 = 9999;
        int made = 0;
        for (int s = 0; s < 6 && !should_stop(); s++) {
          u8 candS[NCELLS];
          if (!generate_completed(candS)) break;
          UACache tmp;
          ua_init(&tmp, candS);
          if (tmp.ua4_count < best_ua4) {
            best_ua4 = tmp.ua4_count;
            memcpy(bestS, candS, NCELLS);
            made = 1;
          }
        }
        if (!made) continue;
        memcpy(S, bestS, NCELLS);
      }
      if (!solution_ok(S)) continue;
      UACache uc;
      ua_init(&uc, S);
      clues = redig_minimal(m_all(), S, &uc);
      if (should_stop() || !is_unique_cached(clues, S, &uc)) continue;
      publish(clues, S);
      clues = clue_local_search(clues, S, &uc, 10, 60, exh);
    } else {
      int mode = rng_int(100);
      Mask108 jc;
      u8 jS[NCELLS];
      int ok = 0;
      if (mode < 45) ok = royle_small_ua_swap(cur_clues, cur_S, &jc, jS, 8, 50, exh);
      else if (mode < 85) ok = alt_solution_jump(cur_clues, cur_S, &jc, jS, 8, 50, exh);
      else {
        UACache uc;
        ua_init(&uc, cur_S);
        int list[NCELLS], n = 0, c;
        Mask108 tmp = cur_clues;
        while ((c = m_lsb(&tmp)) >= 0) list[n++] = c;
        Mask108 partial = cur_clues;
        for (int d = 0; d < 3 && n > 3; d++) m_clr(&partial, list[rng_int(n)]);
        Mask108 rep = repair_and_redig(partial, cur_S, &uc);
        jc = clue_local_search(rep, cur_S, &uc, 10, 60, exh);
        memcpy(jS, cur_S, NCELLS);
        ok = 1;
      }
      if (!ok) continue;
      clues = jc;
      memcpy(S, jS, NCELLS);
    }
    if (should_stop()) break;
    UACache check;
    ua_init(&check, S);
    if (!is_unique_cached(clues, S, &check)) continue;
    int k = m_popcount(clues);
    if (k <= (int)best_clues_value) publish(clues, S);
    if (!have_cur || k <= cur_k) {
      memcpy(cur_S, S, NCELLS);
      cur_clues = clues;
      cur_k = k;
      have_cur = 1;
    }
  }
}
