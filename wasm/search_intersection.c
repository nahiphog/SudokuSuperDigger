// Continuous minimal-clue search for Intersection Sums, Products, and Pencilmarks.
// mode 0 = sum, 1 = product, 2 = pencilmark. Clues sit in cells and constrain
// only the orthogonally adjacent neighbours.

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

#define MAX_UAS 768
#define MAX_SWAPS 192
#define MAX_TUP 4800
#define NODE_CAP 8000
#define ELITE 8

typedef struct { u64 w[2]; } Mask81;

typedef struct {
  u16 cand[81];
  u8 val[81];
  u32 dirty_units;
  u64 dirty_lo;
  u32 dirty_hi;
  int unplaced;
} State;

typedef struct {
  Mask81 mask;
  u8 d1, d2, size;
} SwapMove;

typedef struct {
  Mask81 uas[MAX_UAS];
  u8 sz[MAX_UAS];
  int n;
  SwapMove swaps[MAX_SWAPS];
  int nswaps;
} UACache;

typedef struct {
  u8 S[81];
  Mask81 clues;
  int k;
} Elite;

static int UNIT_CELLS[27][9];
static int CELL_UNITS[81][3];
static u32 CELL_UNIT_MASK[81];
static int PEERS[81][20];
static int NBR[81][4];
static int NN[81];
static int NBR_OF[81][4];
static int NNBR_OF[81];
static u8 SEE_N[81][4][4];
static u16 TUP[81][MAX_TUP];
static u16 NTUP[81];
static int CLUE_DEG[81];

static u16 puzzle_out[81];
static u8 solution_out[81];
static u32 best_clues_value = 82;
static u8 seed_solution[81];
static u16 seed_puzzle[81];
static int seed_mode;
static int clue_mode;
static u64 rng_state;
static u32 stop_cache;
static u32 stop_checks;
static double search_started;
static int tables_ready;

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
static int popcnt32(u32 x) {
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

static Mask81 m_zero(void) { Mask81 m; m.w[0] = m.w[1] = 0; return m; }
static void m_set(Mask81 *m, int c) { m->w[c >> 6] |= 1ULL << (c & 63); }
static void m_clr(Mask81 *m, int c) { m->w[c >> 6] &= ~(1ULL << (c & 63)); }
static int m_get(const Mask81 *m, int c) { return (int)((m->w[c >> 6] >> (c & 63)) & 1ULL); }
static int m_is_zero(const Mask81 *m) { return (m->w[0] | m->w[1]) == 0; }
static int m_intersects(const Mask81 *a, const Mask81 *b) {
  return ((a->w[0] & b->w[0]) | (a->w[1] & b->w[1])) != 0;
}
static Mask81 m_and(const Mask81 *a, const Mask81 *b) {
  Mask81 r; r.w[0] = a->w[0] & b->w[0]; r.w[1] = a->w[1] & b->w[1];
  return r;
}
static void m_and_eq(Mask81 *a, const Mask81 *b) { a->w[0] &= b->w[0]; a->w[1] &= b->w[1]; }
static int m_popcount(const Mask81 *m) { return popcnt64(m->w[0]) + popcnt64(m->w[1]); }
static Mask81 m_all(void) {
  Mask81 m; m.w[0] = ~0ULL; m.w[1] = (1ULL << 17) - 1ULL;
  return m;
}
static int m_to_list(const Mask81 *m, int *out) {
  int n = 0;
  for (int k = 0; k < 2; k++) {
    u64 x = m->w[k];
    int base = k << 6;
    while (x) {
      out[n++] = base + ctz64(x);
      x &= x - 1;
    }
  }
  return n;
}

static int sees(int a, int b) {
  if (a == b) return 0;
  int ra = a / 9, ca = a % 9, rb = b / 9, cb = b % 9;
  return ra == rb || ca == cb || (ra / 3 == rb / 3 && ca / 3 == cb / 3);
}

static void mark_clue(State *st, int c) {
  if (c < 64) st->dirty_lo |= 1ULL << c;
  else st->dirty_hi |= 1u << (c - 64);
}
static void mark_cell_clues(State *st, int cell) {
  for (int i = 0; i < NNBR_OF[cell]; i++) mark_clue(st, NBR_OF[cell][i]);
}

static u16 bitrev9(u16 m) {
  m &= 0x1FFu;
  u16 r = 0;
  for (int i = 0; i < 9; i++) if (m & (1u << i)) r |= (u16)(1u << (8 - i));
  return r;
}

static u16 pair_support(u16 a, u16 b, int target, int distinct) {
  if (target < 2 || target > 18) return 0;
  u16 rev = bitrev9(b);
  int shift = 10 - target;
  u16 aligned = shift >= 0 ? (u16)(rev >> shift) : (u16)(rev << (-shift));
  aligned &= 0x1FFu;
  u16 support = (u16)(a & aligned);
  if (distinct && (target & 1) == 0) {
    int half = target / 2;
    if (half >= 1 && half <= 9) support = (u16)(support & ~(1u << (half - 1)));
  }
  return support;
}

static u16 clue_of_digits(const int *d, int n) {
  if (clue_mode == 0) {
    int s = 0;
    for (int i = 0; i < n; i++) s += d[i];
    return (u16)s;
  }
  if (clue_mode == 1) {
    int p = 1;
    for (int i = 0; i < n; i++) p *= d[i];
    return (u16)p;
  }
  int s[4];
  for (int i = 0; i < n; i++) s[i] = d[i];
  for (int i = 0; i < n; i++)
    for (int j = i + 1; j < n; j++)
      if (s[j] < s[i]) { int t = s[i]; s[i] = s[j]; s[j] = t; }
  int v = 0;
  for (int i = 0; i < n; i++) v = v * 10 + s[i];
  return (u16)v;
}

static u16 clue_of(const u8 S[81], int c) {
  int d[4];
  for (int i = 0; i < NN[c]; i++) d[i] = S[NBR[c][i]];
  return clue_of_digits(d, NN[c]);
}

static int is_valid_sudoku(const u8 S[81]) {
  for (int i = 0; i < 81; i++) if (S[i] < 1 || S[i] > 9) return 0;
  for (int u = 0; u < 27; u++) {
    u16 seen = 0;
    for (int k = 0; k < 9; k++) {
      u8 d = S[UNIT_CELLS[u][k]];
      u16 bit = (u16)(1u << (d - 1));
      if (seen & bit) return 0;
      seen = (u16)(seen | bit);
    }
    if (seen != 0x1FFu) return 0;
  }
  return 1;
}

static void build_tuples(void) {
  for (int c = 0; c < 81; c++) {
    int n = NN[c];
    int count = 0;
    int d[4] = {0, 0, 0, 0};
    int idx = 0;
    d[0] = 1;
    while (idx >= 0) {
      if (d[idx] > 9) {
        idx--;
        if (idx >= 0) d[idx]++;
        continue;
      }
      int ok = 1;
      for (int j = 0; j < idx; j++) {
        if (SEE_N[c][j][idx] && d[j] == d[idx]) { ok = 0; break; }
      }
      if (!ok) { d[idx]++; continue; }
      if (idx + 1 == n) {
        if (count < MAX_TUP) {
          u16 pack = 0;
          for (int k = 0; k < n; k++) pack |= (u16)(d[k] << (k * 4));
          TUP[c][count++] = pack;
        }
        d[idx]++;
      } else {
        idx++;
        d[idx] = 1;
      }
    }
    NTUP[c] = (u16)count;
  }
}

static void init_tables(void) {
  if (tables_ready) return;
  for (int r = 0; r < 9; r++)
    for (int c = 0; c < 9; c++) UNIT_CELLS[r][c] = r * 9 + c;
  for (int c = 0; c < 9; c++)
    for (int r = 0; r < 9; r++) UNIT_CELLS[9 + c][r] = r * 9 + c;
  for (int b = 0; b < 9; b++) {
    int br = (b / 3) * 3, bc = (b % 3) * 3, k = 0;
    for (int dr = 0; dr < 3; dr++)
      for (int dc = 0; dc < 3; dc++)
        UNIT_CELLS[18 + b][k++] = (br + dr) * 9 + (bc + dc);
  }
  for (int i = 0; i < 81; i++) {
    int r = i / 9, c = i % 9, b = (r / 3) * 3 + c / 3;
    CELL_UNITS[i][0] = r;
    CELL_UNITS[i][1] = 9 + c;
    CELL_UNITS[i][2] = 18 + b;
    CELL_UNIT_MASK[i] = (1u << r) | (1u << (9 + c)) | (1u << (18 + b));
    int np = 0;
    u8 seen[81];
    for (int k = 0; k < 81; k++) seen[k] = 0;
    seen[i] = 1;
    for (int ui = 0; ui < 3; ui++) {
      int u = CELL_UNITS[i][ui];
      for (int k = 0; k < 9; k++) {
        int p = UNIT_CELLS[u][k];
        if (!seen[p]) { seen[p] = 1; PEERS[i][np++] = p; }
      }
    }
    int nn = 0;
    if (r > 0) NBR[i][nn++] = i - 9;
    if (c > 0) NBR[i][nn++] = i - 1;
    if (c < 8) NBR[i][nn++] = i + 1;
    if (r < 8) NBR[i][nn++] = i + 9;
    NN[i] = nn;
    for (int a = 0; a < nn; a++)
      for (int b2 = 0; b2 < nn; b2++)
        SEE_N[i][a][b2] = (u8)sees(NBR[i][a], NBR[i][b2]);
  }
  for (int i = 0; i < 81; i++) {
    int n = 0;
    for (int c = 0; c < 81; c++) {
      for (int k = 0; k < NN[c]; k++) if (NBR[c][k] == i) NBR_OF[i][n++] = c;
    }
    NNBR_OF[i] = n;
    CLUE_DEG[i] = n;
  }
  build_tuples();
  tables_ready = 1;
}

static int assign_cell(State *st, int c, int d, int *q, int *qt) {
  u16 bit = (u16)(1u << (d - 1));
  if (!(st->cand[c] & bit)) return 0;
  if (st->val[c]) return st->val[c] == d;
  st->val[c] = (u8)d;
  st->cand[c] = bit;
  st->unplaced--;
  st->dirty_units |= CELL_UNIT_MASK[c];
  mark_cell_clues(st, c);
  for (int k = 0; k < 20; k++) {
    int p = PEERS[c][k];
    if (st->cand[p] & bit) {
      u16 nm = (u16)(st->cand[p] & (u16)~bit);
      if (!nm) return 0;
      st->cand[p] = nm;
      st->dirty_units |= CELL_UNIT_MASK[p];
      mark_cell_clues(st, p);
      if (!st->val[p] && (nm & (u16)(nm - 1)) == 0 && *qt < 500) q[(*qt)++] = p;
    }
  }
  return 1;
}

static int restrict_cell(State *st, int c, u16 allowed, int *q, int *qt) {
  if (st->val[c]) return (allowed & st->cand[c]) != 0;
  u16 nm = (u16)(st->cand[c] & allowed);
  if (!nm) return 0;
  if (nm == st->cand[c]) return 1;
  st->cand[c] = nm;
  st->dirty_units |= CELL_UNIT_MASK[c];
  mark_cell_clues(st, c);
  if ((nm & (u16)(nm - 1)) == 0 && *qt < 500) q[(*qt)++] = c;
  return 1;
}

static u16 cell_mask(const State *st, int c) {
  return st->val[c] ? (u16)(1u << (st->val[c] - 1)) : st->cand[c];
}

static int tuple_matches(int c, u16 pack, u16 target) {
  int n = NN[c];
  int d[4];
  for (int i = 0; i < n; i++) d[i] = (pack >> (i * 4)) & 15;
  return clue_of_digits(d, n) == target;
}

static int gac_tuples(State *st, int c, u16 target, int *q, int *qt) {
  int n = NN[c];
  u16 support[4] = {0, 0, 0, 0};
  int any = 0;
  for (int t = 0; t < NTUP[c]; t++) {
    u16 pack = TUP[c][t];
    if (!tuple_matches(c, pack, target)) continue;
    int ok = 1;
    for (int i = 0; i < n; i++) {
      int d = (pack >> (i * 4)) & 15;
      if (!(cell_mask(st, NBR[c][i]) & (1u << (d - 1)))) { ok = 0; break; }
    }
    if (!ok) continue;
    any = 1;
    for (int i = 0; i < n; i++) {
      int d = (pack >> (i * 4)) & 15;
      support[i] = (u16)(support[i] | (1u << (d - 1)));
    }
  }
  if (!any) return 0;
  for (int i = 0; i < n; i++) {
    if (!restrict_cell(st, NBR[c][i], support[i], q, qt)) return 0;
  }
  return 1;
}

static int cross_ok(int c, const int *dig, int n) {
  for (int i = 0; i < n; i++)
    for (int j = i + 1; j < n; j++)
      if (SEE_N[c][i][j] && dig[i] == dig[j]) return 0;
  return 1;
}

static int gac_sum(State *st, int c, int target, int *q, int *qt) {
  int n = NN[c];
  u16 masks[4];
  int cells[4];
  for (int i = 0; i < n; i++) {
    cells[i] = NBR[c][i];
    masks[i] = cell_mask(st, cells[i]);
  }
  u16 support[4] = {0, 0, 0, 0};
  if (n == 2) {
    int distinct = SEE_N[c][0][1];
    support[0] = pair_support(masks[0], masks[1], target, distinct);
    support[1] = pair_support(masks[1], masks[0], target, distinct);
  } else if (n == 3) {
    for (int a = 1; a <= 9; a++) if (masks[0] & (1u << (a - 1))) {
      u16 s1 = pair_support(masks[1], masks[2], target - a, SEE_N[c][1][2]);
      if (!s1) continue;
      int dig[4] = {a, 0, 0, 0};
      u16 rest = s1;
      int used = 0;
      while (rest) {
        int b = ctz16(rest) + 1;
        rest = (u16)(rest & (rest - 1));
        int cc = target - a - b;
        if (cc < 1 || cc > 9) continue;
        if (!(masks[2] & (1u << (cc - 1)))) continue;
        dig[1] = b; dig[2] = cc;
        if (!cross_ok(c, dig, 3)) continue;
        support[0] = (u16)(support[0] | (1u << (a - 1)));
        support[1] = (u16)(support[1] | (1u << (b - 1)));
        support[2] = (u16)(support[2] | (1u << (cc - 1)));
        used = 1;
      }
      (void)used;
    }
  } else {
    // Interior: neighbours are U, L, R, D in GitHub order.
    int iu = -1, il = -1, ir = -1, id = -1;
    int row = c / 9, col = c % 9;
    for (int i = 0; i < 4; i++) {
      if (cells[i] == c - 9) iu = i;
      else if (cells[i] == c - 1) il = i;
      else if (cells[i] == c + 1) ir = i;
      else if (cells[i] == c + 9) id = i;
    }
    (void)row; (void)col;
    u16 mu = masks[iu], ml = masks[il], mr = masks[ir], md = masks[id];
    for (int sud = 2; sud <= 18; sud++) {
      int slr = target - sud;
      if (slr < 2 || slr > 18) continue;
      u16 us = pair_support(mu, md, sud, 1);
      u16 ds = pair_support(md, mu, sud, 1);
      u16 ls = pair_support(ml, mr, slr, 1);
      u16 rs = pair_support(mr, ml, slr, 1);
      if (!us || !ls) continue;
      u16 ub = us;
      while (ub) {
        int u = ctz16(ub) + 1; ub = (u16)(ub & (ub - 1));
        int d = sud - u;
        if (d < 1 || d > 9 || !(ds & (1u << (d - 1)))) continue;
        u16 lb = ls;
        while (lb) {
          int l = ctz16(lb) + 1; lb = (u16)(lb & (lb - 1));
          int r = slr - l;
          if (r < 1 || r > 9 || !(rs & (1u << (r - 1)))) continue;
          int dig[4];
          dig[iu] = u; dig[id] = d; dig[il] = l; dig[ir] = r;
          if (!cross_ok(c, dig, 4)) continue;
          support[iu] = (u16)(support[iu] | (1u << (u - 1)));
          support[id] = (u16)(support[id] | (1u << (d - 1)));
          support[il] = (u16)(support[il] | (1u << (l - 1)));
          support[ir] = (u16)(support[ir] | (1u << (r - 1)));
        }
      }
    }
  }
  if (!(support[0] | (n > 1 ? support[1] : 0) | (n > 2 ? support[2] : 0) | (n > 3 ? support[3] : 0))) return 0;
  for (int i = 0; i < n; i++) {
    if (!support[i]) return 0;
    if (!restrict_cell(st, cells[i], support[i], q, qt)) return 0;
  }
  return 1;
}

static int gac_clue(State *st, int c, const Mask81 *clues, const u16 *targets, int *q, int *qt) {
  if (!m_get(clues, c)) return 1;
  if (clue_mode == 0) return gac_sum(st, c, targets[c], q, qt);
  return gac_tuples(st, c, targets[c], q, qt);
}

static int next_dirty_clue(State *st) {
  if (st->dirty_lo) return ctz64(st->dirty_lo);
  if (st->dirty_hi) return 64 + ctz64(st->dirty_hi);
  return -1;
}
static void clear_dirty_clue(State *st, int c) {
  if (c < 64) st->dirty_lo &= ~(1ULL << c);
  else st->dirty_hi &= ~(1u << (c - 64));
}

static int propagate(State *st, const Mask81 *clues, const u16 *targets, int *q, int *qh, int *qt) {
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
    if (st->dirty_units) {
      int u = 0;
      u32 bits = st->dirty_units;
      while ((bits & 1u) == 0) { bits >>= 1; u++; }
      st->dirty_units &= ~(1u << u);
      u16 once = 0, twice = 0, placed = 0;
      const int *uc = UNIT_CELLS[u];
      for (int k = 0; k < 9; k++) {
        int cell = uc[k];
        u16 m = st->cand[cell];
        twice = (u16)(twice | (once & m));
        once = (u16)(once | m);
        if (st->val[cell]) placed = (u16)(placed | m);
      }
      if (once != 0x1FFu) return 0;
      u16 hiddens = (u16)((once & (u16)~twice) & (u16)~placed);
      if (hiddens) {
        for (int k = 0; k < 9; k++) {
          int cell = uc[k];
          if (!st->val[cell] && (st->cand[cell] & hiddens)) {
            u16 h = (u16)(st->cand[cell] & hiddens);
            if (h & (u16)(h - 1)) return 0;
            if (!assign_cell(st, cell, ctz16(h) + 1, q, qt)) return 0;
          }
        }
      }
      continue;
    }
    int clue = next_dirty_clue(st);
    if (clue < 0) return 1;
    clear_dirty_clue(st, clue);
    if (!gac_clue(st, clue, clues, targets, q, qt)) return 0;
  }
}

static void state_clear(State *st) {
  for (int i = 0; i < 81; i++) { st->cand[i] = 0x1FF; st->val[i] = 0; }
  st->dirty_units = (1u << 27) - 1u;
  st->dirty_lo = ~0ULL;
  st->dirty_hi = (1u << 17) - 1u;
  st->unplaced = 81;
}

static void targets_from(const u8 S[81], const Mask81 *clues, u16 *targets) {
  for (int i = 0; i < 81; i++) targets[i] = m_get(clues, i) ? clue_of(S, i) : 0;
}

static int same_grid(const u8 *a, const u8 *b) {
  for (int i = 0; i < 81; i++) if (a[i] != b[i]) return 0;
  return 1;
}

static int dfs_alt(const State *cur, const u8 S[81], const Mask81 *clues, const u16 *targets, u8 alt[81], int differed, int *budget) {
  if (should_stop()) return -1;
  if (cur->unplaced == 0) {
    if (!differed && same_grid(cur->val, S)) return 0;
    for (int i = 0; i < 81; i++) alt[i] = cur->val[i];
    return 1;
  }
  if (*budget <= 0) return -1;
  (*budget)--;
  int best_c = -1, best_cnt = 10, best_deg = -1;
  for (int i = 0; i < 81; i++) {
    if (cur->val[i]) continue;
    int cnt = popcnt16(cur->cand[i]);
    int deg = CLUE_DEG[i];
    if (cnt < best_cnt || (cnt == best_cnt && deg > best_deg)) {
      best_cnt = cnt;
      best_deg = deg;
      best_c = i;
    }
  }
  u16 m = cur->cand[best_c];
  u16 sbit = (u16)(1u << (S[best_c] - 1));
  u16 order = (u16)(m & (u16)~sbit);
  int q[512];
  while (order) {
    int d = ctz16(order) + 1;
    order = (u16)(order & (u16)(order - 1));
    State nxt = *cur;
    int qh = 0, qt = 0;
    if (assign_cell(&nxt, best_c, d, q, &qt) && propagate(&nxt, clues, targets, q, &qh, &qt)) {
      int r = dfs_alt(&nxt, S, clues, targets, alt, 1, budget);
      if (r != 0) return r;
    } else if (should_stop()) return -1;
  }
  if (m & sbit) {
    State nxt = *cur;
    int qh = 0, qt = 0;
    if (assign_cell(&nxt, best_c, S[best_c], q, &qt) && propagate(&nxt, clues, targets, q, &qh, &qt)) {
      int r = dfs_alt(&nxt, S, clues, targets, alt, differed, budget);
      if (r != 0) return r;
    } else if (should_stop()) return -1;
  }
  if (should_stop()) return -1;
  return 0;
}

static int find_alt(const Mask81 *clues, const u8 S[81], u8 alt[81], int node_cap) {
  u16 targets[81];
  targets_from(S, clues, targets);
  State st;
  state_clear(&st);
  int q[512], qh = 0, qt = 0;
  if (should_stop()) return -1;
  if (!propagate(&st, clues, targets, q, &qh, &qt)) return should_stop() ? -1 : 0;
  int budget = node_cap;
  int r = dfs_alt(&st, S, clues, targets, alt, 0, &budget);
  if (r == 0 && should_stop()) return -1;
  return r;
}

static void ua_from_alt(const u8 S[81], const u8 alt[81], Mask81 *ua) {
  *ua = m_zero();
  for (int c = 0; c < 81; c++) if (clue_of(S, c) != clue_of(alt, c)) m_set(ua, c);
}

static int ua_dominated(const UACache *uc, const Mask81 *ua) {
  for (int i = 0; i < uc->n; i++) {
    Mask81 both = m_and(&uc->uas[i], ua);
    if (both.w[0] == uc->uas[i].w[0] && both.w[1] == uc->uas[i].w[1]) return 1;
  }
  return 0;
}

static void ua_add(UACache *uc, const Mask81 *ua) {
  if (m_is_zero(ua) || ua_dominated(uc, ua)) return;
  int w = 0;
  for (int i = 0; i < uc->n; i++) {
    Mask81 both = m_and(&uc->uas[i], ua);
    if (both.w[0] == ua->w[0] && both.w[1] == ua->w[1]) continue;
    uc->uas[w] = uc->uas[i];
    uc->sz[w] = uc->sz[i];
    w++;
  }
  uc->n = w;
  if (uc->n >= MAX_UAS) return;
  uc->uas[uc->n] = *ua;
  uc->sz[uc->n] = (u8)m_popcount(ua);
  uc->n++;
}

static void ua_init(UACache *uc) { uc->n = 0; uc->nswaps = 0; }

static void add_swap(UACache *uc, const u8 S[81], const u8 alt[81], int d1, int d2) {
  Mask81 mask = m_zero();
  int size = 0;
  for (int i = 0; i < 81; i++) if (S[i] != alt[i]) { m_set(&mask, i); size++; }
  if (!size || uc->nswaps >= MAX_SWAPS) return;
  uc->swaps[uc->nswaps].mask = mask;
  uc->swaps[uc->nswaps].d1 = (u8)d1;
  uc->swaps[uc->nswaps].d2 = (u8)d2;
  uc->swaps[uc->nswaps].size = (u8)size;
  uc->nswaps++;
  Mask81 ua;
  ua_from_alt(S, alt, &ua);
  ua_add(uc, &ua);
}

static void mine_uas(UACache *uc, const u8 S[81]) {
  ua_init(uc);
  u8 mark[81];
  for (int a = 1; a <= 8; a++) {
    for (int b = a + 1; b <= 9; b++) {
      for (int i = 0; i < 81; i++) mark[i] = (S[i] == a || S[i] == b);
      u8 seen[81];
      for (int i = 0; i < 81; i++) seen[i] = 0;
      for (int start = 0; start < 81; start++) {
        if (!mark[start] || seen[start]) continue;
        int stack[81], sp = 0, comp[81], nc = 0;
        stack[sp++] = start;
        seen[start] = 1;
        while (sp) {
          int c = stack[--sp];
          comp[nc++] = c;
          for (int k = 0; k < 20; k++) {
            int p = PEERS[c][k];
            if (mark[p] && !seen[p]) { seen[p] = 1; stack[sp++] = p; }
          }
        }
        u8 alt[81];
        for (int i = 0; i < 81; i++) alt[i] = S[i];
        for (int i = 0; i < nc; i++) alt[comp[i]] = (u8)(S[comp[i]] == a ? b : a);
        add_swap(uc, S, alt, a, b);
      }
    }
  }
  for (int band = 0; band < 3; band++) {
    for (int r1 = 0; r1 < 3; r1++) for (int r2 = r1 + 1; r2 < 3; r2++) {
      u8 alt[81];
      for (int i = 0; i < 81; i++) alt[i] = S[i];
      int row1 = band * 3 + r1, row2 = band * 3 + r2;
      for (int c = 0; c < 9; c++) {
        u8 t = alt[row1 * 9 + c];
        alt[row1 * 9 + c] = alt[row2 * 9 + c];
        alt[row2 * 9 + c] = t;
      }
      Mask81 ua; ua_from_alt(S, alt, &ua); ua_add(uc, &ua);
    }
  }
  for (int stack = 0; stack < 3; stack++) {
    for (int c1 = 0; c1 < 3; c1++) for (int c2 = c1 + 1; c2 < 3; c2++) {
      u8 alt[81];
      for (int i = 0; i < 81; i++) alt[i] = S[i];
      int col1 = stack * 3 + c1, col2 = stack * 3 + c2;
      for (int r = 0; r < 9; r++) {
        u8 t = alt[r * 9 + col1];
        alt[r * 9 + col1] = alt[r * 9 + col2];
        alt[r * 9 + col2] = t;
      }
      Mask81 ua; ua_from_alt(S, alt, &ua); ua_add(uc, &ua);
    }
  }
  for (int b1 = 0; b1 < 3; b1++) for (int b2 = b1 + 1; b2 < 3; b2++) {
    u8 alt[81];
    for (int i = 0; i < 81; i++) alt[i] = S[i];
    for (int r = 0; r < 3; r++) for (int c = 0; c < 9; c++) {
      u8 t = alt[(b1 * 3 + r) * 9 + c];
      alt[(b1 * 3 + r) * 9 + c] = alt[(b2 * 3 + r) * 9 + c];
      alt[(b2 * 3 + r) * 9 + c] = t;
    }
    Mask81 ua; ua_from_alt(S, alt, &ua); ua_add(uc, &ua);
  }
  for (int s1 = 0; s1 < 3; s1++) for (int s2 = s1 + 1; s2 < 3; s2++) {
    u8 alt[81];
    for (int i = 0; i < 81; i++) alt[i] = S[i];
    for (int c = 0; c < 3; c++) for (int r = 0; r < 9; r++) {
      u8 t = alt[r * 9 + s1 * 3 + c];
      alt[r * 9 + s1 * 3 + c] = alt[r * 9 + s2 * 3 + c];
      alt[r * 9 + s2 * 3 + c] = t;
    }
    Mask81 ua; ua_from_alt(S, alt, &ua); ua_add(uc, &ua);
  }
  if (clue_mode == 0) {
    u8 alt[81];
    for (int i = 0; i < 81; i++) alt[i] = (u8)(10 - S[i]);
    Mask81 ua; ua_from_alt(S, alt, &ua); ua_add(uc, &ua);
  }
}

static int uncovered(const UACache *uc, const Mask81 *clues) {
  for (int i = 0; i < uc->n; i++) if (!m_intersects(&uc->uas[i], clues)) return 1;
  return 0;
}

static int check_unique(const Mask81 *clues, const u8 S[81], UACache *uc, int node_cap, Mask81 *ua_out) {
  if (uncovered(uc, clues)) {
    if (ua_out) {
      *ua_out = m_zero();
      int best = 99;
      for (int i = 0; i < uc->n; i++) {
        if (!m_intersects(&uc->uas[i], clues) && uc->sz[i] < best) {
          best = uc->sz[i];
          *ua_out = uc->uas[i];
        }
      }
    }
    return 0;
  }
  u8 alt[81];
  int r = find_alt(clues, S, alt, node_cap);
  if (r == 1) {
    Mask81 ua;
    ua_from_alt(S, alt, &ua);
    ua_add(uc, &ua);
    if (ua_out) *ua_out = ua;
    return 0;
  }
  if (r < 0) return 0;
  return 1;
}

static void publish(const u8 S[81], const Mask81 *clues) {
  int k = m_popcount(clues);
  if (k > (int)best_clues_value) return;
  for (int i = 0; i < 81; i++) {
    solution_out[i] = S[i];
    puzzle_out[i] = m_get(clues, i) ? clue_of(S, i) : 0;
  }
  best_clues_value = (u32)k;
  int elapsed = (int)(host_now_ms() - search_started);
  host_breakthrough(k, elapsed);
}

static int gen_propagate(u8 S[81], u16 cand[81]) {
  int changed = 1;
  while (changed) {
    changed = 0;
    for (int c = 0; c < 81; c++) {
      if (S[c]) continue;
      u16 m = cand[c];
      if (!m) return 0;
      if ((m & (u16)(m - 1)) == 0) {
        int d = ctz16(m) + 1;
        S[c] = (u8)d;
        u16 bit = m;
        for (int k = 0; k < 20; k++) {
          int p = PEERS[c][k];
          if (!S[p] && (cand[p] & bit)) {
            cand[p] = (u16)(cand[p] & (u16)~bit);
            if (!cand[p]) return 0;
          }
        }
        changed = 1;
      }
    }
    for (int u = 0; u < 27; u++) {
      u16 once = 0, twice = 0;
      for (int k = 0; k < 9; k++) {
        int c = UNIT_CELLS[u][k];
        u16 m = S[c] ? (u16)(1u << (S[c] - 1)) : cand[c];
        twice = (u16)(twice | (once & m));
        once = (u16)(once | m);
      }
      if (once != 0x1FFu) return 0;
      u16 hid = (u16)(once & (u16)~twice);
      for (int k = 0; k < 9; k++) {
        int c = UNIT_CELLS[u][k];
        if (S[c]) continue;
        u16 h = (u16)(cand[c] & hid);
        if (!h) continue;
        if (h & (u16)(h - 1)) return 0;
        cand[c] = h;
        changed = 1;
      }
    }
  }
  return 1;
}

static int gen_dfs(u8 S[81], u16 cand[81]) {
  if (should_stop()) return 0;
  u8 Sb[81];
  u16 cb[81];
  for (int i = 0; i < 81; i++) { Sb[i] = S[i]; cb[i] = cand[i]; }
  if (!gen_propagate(S, cand)) {
    for (int i = 0; i < 81; i++) { S[i] = Sb[i]; cand[i] = cb[i]; }
    return 0;
  }
  int best = -1, bestn = 10;
  for (int i = 0; i < 81; i++) {
    if (S[i]) continue;
    int n = popcnt16(cand[i]);
    if (n < bestn) { bestn = n; best = i; }
  }
  if (best < 0) return is_valid_sudoku(S);
  int digits[9], nd = 0;
  u16 m = cand[best];
  while (m) { digits[nd++] = ctz16(m) + 1; m = (u16)(m & (m - 1)); }
  shuffle_ints(digits, nd);
  u8 saveS[81];
  u16 saveC[81];
  for (int i = 0; i < 81; i++) { saveS[i] = S[i]; saveC[i] = cand[i]; }
  for (int t = 0; t < nd; t++) {
    for (int i = 0; i < 81; i++) { S[i] = saveS[i]; cand[i] = saveC[i]; }
    int d = digits[t];
    S[best] = (u8)d;
    cand[best] = (u16)(1u << (d - 1));
    u16 bit = cand[best];
    int ok = 1;
    for (int k = 0; k < 20; k++) {
      int p = PEERS[best][k];
      if (!S[p] && (cand[p] & bit)) {
        cand[p] = (u16)(cand[p] & (u16)~bit);
        if (!cand[p]) { ok = 0; break; }
      }
    }
    if (ok && gen_dfs(S, cand)) return 1;
  }
  for (int i = 0; i < 81; i++) { S[i] = saveS[i]; cand[i] = saveC[i]; }
  return 0;
}

static int generate_grid(u8 S[81]) {
  for (int tries = 0; tries < 40 && !should_stop(); tries++) {
    u16 cand[81];
    for (int i = 0; i < 81; i++) { S[i] = 0; cand[i] = 0x1FF; }
    if (gen_dfs(S, cand) && is_valid_sudoku(S)) return 1;
  }
  return 0;
}

static void dig_minimal(Mask81 *clues, const u8 S[81], UACache *uc, int node_cap) {
  int list[81], n = m_to_list(clues, list);
  shuffle_ints(list, n);
  for (int i = 0; i < n; i++) {
    if (should_stop()) return;
    int c = list[i];
    if (!m_get(clues, c)) continue;
    m_clr(clues, c);
    Mask81 ua = m_zero();
    if (!check_unique(clues, S, uc, node_cap, &ua)) m_set(clues, c);
  }
}

static int repair_unique(Mask81 *clues, const u8 S[81], UACache *uc, int node_cap, int extra) {
  for (int guard = 0; guard < 81; guard++) {
    if (should_stop()) return 0;
    Mask81 ua = m_zero();
    if (check_unique(clues, S, uc, node_cap, &ua)) return 1;
    if (m_is_zero(&ua)) return 0;
    int list[81], n = m_to_list(&ua, list);
    int added = 0;
    shuffle_ints(list, n);
    for (int i = 0; i < n && added < extra; i++) {
      if (!m_get(clues, list[i])) { m_set(clues, list[i]); added++; }
    }
    if (!added) return 0;
  }
  return 0;
}

static int sweep_2out_1in(Mask81 *clues, const u8 S[81], UACache *uc, int node_cap) {
  int list[81], n = m_to_list(clues, list);
  if (n < 3) return 0;
  int improved = 0;
  for (int i = 0; i < n; i++) {
    for (int j = i + 1; j < n; j++) {
      if (should_stop()) return improved;
      int c1 = list[i], c2 = list[j];
      if (!m_get(clues, c1) || !m_get(clues, c2)) continue;
      m_clr(clues, c1); m_clr(clues, c2);
      int allowed = m_popcount(clues);
      Mask81 ua = m_zero();
      if (allowed > 10) {
        if (check_unique(clues, S, uc, node_cap, &ua)) {
          dig_minimal(clues, S, uc, node_cap);
          return 1;
        }
      } else if (check_unique(clues, S, uc, node_cap, &ua)) {
        dig_minimal(clues, S, uc, node_cap);
        return 1;
      }
      if (!m_is_zero(&ua)) {
        int adds[81], na = m_to_list(&ua, adds);
        shuffle_ints(adds, na);
        int tried = 0;
        for (int k = 0; k < na && tried < 8; k++) {
          int a = adds[k];
          if (a == c1 || a == c2 || m_get(clues, a)) continue;
          tried++;
          m_set(clues, a);
          Mask81 ua2 = m_zero();
          if (check_unique(clues, S, uc, node_cap, &ua2)) {
            dig_minimal(clues, S, uc, node_cap);
            return 1;
          }
          m_clr(clues, a);
        }
      }
      m_set(clues, c1); m_set(clues, c2);
    }
  }
  return improved;
}

static int plateau_1out_1in(Mask81 *clues, const u8 S[81], UACache *uc, int node_cap) {
  int list[81], n = m_to_list(clues, list);
  shuffle_ints(list, n);
  int before = n;
  for (int i = 0; i < n; i++) {
    if (should_stop()) return 0;
    int c = list[i];
    m_clr(clues, c);
    Mask81 ua = m_zero();
    if (check_unique(clues, S, uc, node_cap, &ua)) return 1;
    if (!m_is_zero(&ua)) {
      int adds[81], na = m_to_list(&ua, adds);
      shuffle_ints(adds, na);
      int tried = 0;
      for (int k = 0; k < na && tried < 8; k++) {
        int a = adds[k];
        if (a == c || m_get(clues, a)) continue;
        tried++;
        m_set(clues, a);
        if (check_unique(clues, S, uc, node_cap, 0) && m_popcount(clues) == before) return 1;
        m_clr(clues, a);
      }
    }
    m_set(clues, c);
  }
  return 0;
}

static void local_search(Mask81 *clues, const u8 S[81], UACache *uc, int node_cap, int intensity) {
  dig_minimal(clues, S, uc, node_cap);
  if (check_unique(clues, S, uc, node_cap, 0)) publish(S, clues);
  Mask81 best = *clues;
  int best_n = m_popcount(&best);
  int sweeps = 0;
  while (sweeps < 6 && sweep_2out_1in(clues, S, uc, node_cap)) {
    sweeps++;
    int cur = m_popcount(clues);
    if (cur < best_n) {
      best = *clues; best_n = cur;
      if (check_unique(clues, S, uc, node_cap, 0)) publish(S, clues);
    }
  }
  for (int r = 0; r < intensity && !should_stop(); r++) {
    if (r % 2 == 0) {
      for (int step = 0; step < 3; step++) if (!plateau_1out_1in(clues, S, uc, node_cap)) break;
      while (sweep_2out_1in(clues, S, uc, node_cap)) {}
    } else {
      Mask81 trial = best;
      int list[81], nl = m_to_list(&trial, list);
      shuffle_ints(list, nl);
      int drop = 3 + rng_int(2);
      if (drop > nl - 1) drop = nl - 1;
      for (int k = 0; k < drop; k++) m_clr(&trial, list[k]);
      if (repair_unique(&trial, S, uc, node_cap, drop + 2)) {
        dig_minimal(&trial, S, uc, node_cap);
        while (sweep_2out_1in(&trial, S, uc, node_cap)) {}
        if (m_popcount(&trial) <= m_popcount(clues)) *clues = trial;
      }
    }
    int cur = m_popcount(clues);
    if (cur < best_n) { best = *clues; best_n = cur; }
  }
  *clues = best;
}

static int kempe_mutate(u8 S_new[81], Mask81 *clues_new, const u8 S[81], const Mask81 *clues, const UACache *uc) {
  if (!uc->nswaps) return 0;
  int cand[MAX_SWAPS], nc = 0;
  for (int i = 0; i < uc->nswaps; i++) {
    Mask81 hit = m_and(&uc->swaps[i].mask, clues);
    if (m_popcount(&hit) <= 3) cand[nc++] = i;
  }
  if (!nc) {
    for (int i = 0; i < uc->nswaps; i++) cand[nc++] = i;
  }
  const SwapMove *sw = &uc->swaps[cand[rng_int(nc)]];
  for (int i = 0; i < 81; i++) {
    S_new[i] = S[i];
    if (m_get(&sw->mask, i)) S_new[i] = (u8)(S[i] == sw->d1 ? sw->d2 : sw->d1);
  }
  if (!is_valid_sudoku(S_new)) return 0;
  *clues_new = *clues;
  return 1;
}

static int alt_jump(u8 S_new[81], Mask81 *clues_new, const u8 S[81], const Mask81 *clues, int node_cap) {
  *clues_new = *clues;
  int list[81], n = m_to_list(clues_new, list);
  if (n < 4) return 0;
  shuffle_ints(list, n);
  int drop = 2 + rng_int(3);
  for (int i = 0; i < drop; i++) m_clr(clues_new, list[i]);
  u8 alt[81];
  if (find_alt(clues_new, S, alt, node_cap) != 1) return 0;
  if (same_grid(alt, S) || !is_valid_sudoku(alt)) return 0;
  for (int i = 0; i < 81; i++) S_new[i] = alt[i];
  return 1;
}

static void clues_from_seed(const u8 S[81], Mask81 *clues) {
  *clues = m_zero();
  for (int i = 0; i < 81; i++) {
    if (!seed_puzzle[i]) continue;
    if (seed_puzzle[i] == clue_of(S, i)) m_set(clues, i);
  }
}

static void elite_add(Elite *pool, int *np, const u8 S[81], const Mask81 *clues) {
  int k = m_popcount(clues);
  if (*np < ELITE) {
    for (int i = 0; i < 81; i++) pool[*np].S[i] = S[i];
    pool[*np].clues = *clues;
    pool[*np].k = k;
    (*np)++;
    return;
  }
  int worst = 0;
  for (int i = 1; i < ELITE; i++) if (pool[i].k > pool[worst].k) worst = i;
  if (k < pool[worst].k) {
    for (int i = 0; i < 81; i++) pool[worst].S[i] = S[i];
    pool[worst].clues = *clues;
    pool[worst].k = k;
  }
}

__attribute__((export_name("set_clue_mode")))
void set_clue_mode(int mode) { clue_mode = mode < 0 ? 0 : (mode > 2 ? 2 : mode); }

__attribute__((export_name("seed_solution_ptr")))
u8 *seed_solution_ptr(void) { return seed_solution; }

__attribute__((export_name("seed_puzzle_ptr")))
u16 *seed_puzzle_ptr(void) { return seed_puzzle; }

__attribute__((export_name("set_seed_mode")))
void set_seed_mode(int mode) { seed_mode = mode; }

__attribute__((export_name("puzzle_ptr")))
u16 *puzzle_ptr(void) { return puzzle_out; }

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
  best_clues_value = 82;
  stop_cache = 0;
  stop_checks = 0;
  search_started = host_now_ms();

  u8 cur_S[81];
  Mask81 cur = m_zero();
  int have = 0;
  int stale = 0;
  Elite pool[ELITE];
  int npool = 0;
  UACache uc;

  if (seed_mode) {
    for (int i = 0; i < 81; i++) cur_S[i] = seed_solution[i];
    if (is_valid_sudoku(cur_S)) {
      mine_uas(&uc, cur_S);
      Mask81 all = m_all();
      if (check_unique(&all, cur_S, &uc, NODE_CAP * 2, 0)) {
        if (seed_mode == 2) clues_from_seed(cur_S, &cur);
        else cur = m_all();
        if (!check_unique(&cur, cur_S, &uc, NODE_CAP, 0)) {
          cur = m_all();
          repair_unique(&cur, cur_S, &uc, NODE_CAP, 4);
        }
        if (!should_stop() && check_unique(&cur, cur_S, &uc, NODE_CAP, 0)) {
          if (check_unique(&cur, cur_S, &uc, NODE_CAP, 0)) publish(cur_S, &cur);
          local_search(&cur, cur_S, &uc, NODE_CAP, 4);
          if (check_unique(&cur, cur_S, &uc, NODE_CAP, 0)) {
            publish(cur_S, &cur);
            elite_add(pool, &npool, cur_S, &cur);
            have = 1;
          }
        }
      }
    }
  }

  while (!should_stop()) {
    u8 S[81];
    Mask81 clues;
    int fresh = !have || stale >= 10 || rng_int(5) == 0;
    if (!fresh && npool && rng_int(3) == 0) {
      int pick = rng_int(npool);
      for (int i = 0; i < 81; i++) S[i] = pool[pick].S[i];
      clues = pool[pick].clues;
      mine_uas(&uc, S);
    } else if (!fresh && have && rng_int(2) == 0) {
      mine_uas(&uc, cur_S);
      if (!kempe_mutate(S, &clues, cur_S, &cur, &uc)) {
        if (!alt_jump(S, &clues, cur_S, &cur, NODE_CAP)) fresh = 1;
        else mine_uas(&uc, S);
      } else {
        mine_uas(&uc, S);
      }
    } else if (!fresh && have) {
      mine_uas(&uc, cur_S);
      if (!alt_jump(S, &clues, cur_S, &cur, NODE_CAP)) fresh = 1;
      else mine_uas(&uc, S);
    }
    if (fresh) {
      if (!generate_grid(S)) continue;
      mine_uas(&uc, S);
      clues = m_all();
      if (!check_unique(&clues, S, &uc, NODE_CAP * 2, 0)) continue;
    }
    if (!check_unique(&clues, S, &uc, NODE_CAP, 0)) {
      if (!repair_unique(&clues, S, &uc, NODE_CAP, 3)) { stale++; continue; }
    }
    if (check_unique(&clues, S, &uc, NODE_CAP, 0)) publish(S, &clues);
    local_search(&clues, S, &uc, NODE_CAP, 3);
    if (!check_unique(&clues, S, &uc, NODE_CAP * 2, 0)) { stale++; continue; }
    int k = m_popcount(&clues);
    if (k <= (int)best_clues_value) publish(S, &clues);
    if (should_stop()) break;
    elite_add(pool, &npool, S, &clues);
    if (!have || k < m_popcount(&cur)) {
      for (int i = 0; i < 81; i++) cur_S[i] = S[i];
      cur = clues;
      have = 1;
      stale = 0;
    } else {
      stale++;
    }
  }
}
