// Continuous least-clue search for Classic 16x16 Sudoku.
// 256 cells, values 1..16, 16-bit candidate masks.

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

#define N 256
#define ALL 0xFFFFu
#define HOUSES 48
#define UA_CAP 128
#define DIG_NODES 250000

static u8 puzzle_out[N];
static u8 solution_out[N];
static u32 best_clues_value = 257;
static u8 seed_best[N];
static int seed_have_best = 0;

static u8 house_cell[HOUSES][16];
static u8 peers[N][40];
static u8 peer_count[N];

static u64 rng_state;
static u32 stop_cache;
static u32 stop_checks;

static u8 sol[N];
static u8 puzzle[N];

static u64 ua_bits[UA_CAP][4];
static u32 ua_head;
static u32 ua_count;

static u8 stack_val[260][N];
static u16 stack_cand[260][N];
static u16 stack_cell[260];
static u8 stack_digits[260][16];
static u8 stack_dn[260];
static u8 stack_di[260];

static u8 seed_solution[N];
static u8 seed_puzzle[N];
static int seed_mode = 0;
static int seed_gens = 0;
static int seed_puzzle_done = 0;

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
  while ((x & 1u) == 0) {
    x = (u16)(x >> 1);
    n++;
  }
  return n;
}

static u64 rng_next(void) {
  u64 z = (rng_state += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31);
}

static u32 rng_bounded(u32 n) { return n ? (u32)(rng_next() % n) : 0; }

static int should_stop(void) {
  if ((stop_checks++ & 63u) == 0) stop_cache = host_should_stop();
  return stop_cache != 0;
}

static void shuffle_u8(u8 *a, int n) {
  for (int i = n - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = a[i];
    a[i] = a[j];
    a[j] = t;
  }
}

static void add_peer(int a, int b) {
  if (a == b) return;
  for (int i = 0; i < peer_count[a]; i++) if (peers[a][i] == b) return;
  if (peer_count[a] < 40) peers[a][peer_count[a]++] = (u8)b;
}

static void init_geometry(void) {
  for (int i = 0; i < N; i++) peer_count[i] = 0;
  int h = 0;
  for (int r = 0; r < 16; r++) {
    for (int c = 0; c < 16; c++) house_cell[h][c] = (u8)(r * 16 + c);
    h++;
  }
  for (int c = 0; c < 16; c++) {
    for (int r = 0; r < 16; r++) house_cell[h][r] = (u8)(r * 16 + c);
    h++;
  }
  for (int br = 0; br < 4; br++) {
    for (int bc = 0; bc < 4; bc++) {
      int p = 0;
      for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) house_cell[h][p++] = (u8)((br * 4 + r) * 16 + bc * 4 + c);
      }
      h++;
    }
  }
  for (int house = 0; house < HOUSES; house++) {
    for (int i = 0; i < 16; i++) {
      for (int j = 0; j < 16; j++) add_peer(house_cell[house][i], house_cell[house][j]);
    }
  }
}

static int propagate(u8 *val, u16 *cand) {
  int changed = 1;
  while (changed) {
    changed = 0;
    for (int i = 0; i < N; i++) {
      if (val[i]) continue;
      u16 mask = cand[i];
      for (int p = 0; p < peer_count[i]; p++) {
        u8 d = val[peers[i][p]];
        if (d) mask = (u16)(mask & (u16)~(1u << (d - 1)));
      }
      if (!mask) return 0;
      if (mask != cand[i]) {
        cand[i] = mask;
        changed = 1;
      }
      if (popcnt16(mask) == 1) {
        val[i] = (u8)(ctz16(mask) + 1);
        changed = 1;
      }
    }
    for (int h = 0; h < HOUSES; h++) {
      for (int digit = 1; digit <= 16; digit++) {
        u16 bit = (u16)(1u << (digit - 1));
        int place = -1;
        int count = 0;
        int present = 0;
        for (int k = 0; k < 16; k++) {
          int cell = house_cell[h][k];
          if (val[cell] == digit) {
            present = 1;
            break;
          }
          if (!val[cell] && (cand[cell] & bit)) {
            count++;
            place = cell;
          }
        }
        if (present) continue;
        if (count == 0) return 0;
        if (count == 1 && !val[place]) {
          val[place] = (u8)digit;
          cand[place] = bit;
          changed = 1;
        }
      }
    }
  }
  return 1;
}

static int load_puzzle(const u8 *givens, u8 *val, u16 *cand) {
  for (int i = 0; i < N; i++) {
    val[i] = 0;
    cand[i] = ALL;
  }
  for (int i = 0; i < N; i++) {
    if (!givens[i]) continue;
    if (givens[i] > 16) return 0;
    for (int p = 0; p < peer_count[i]; p++) {
      if (val[peers[i][p]] == givens[i]) return 0;
    }
    val[i] = givens[i];
    cand[i] = (u16)(1u << (givens[i] - 1));
  }
  return 1;
}

static int choose_cell(const u8 *val, const u16 *cand) {
  int best = -1;
  int best_n = 17;
  for (int i = 0; i < N; i++) {
    if (val[i]) continue;
    int n = popcnt16(cand[i]);
    if (n < best_n) {
      best_n = n;
      best = i;
      if (n == 2) break;
    }
  }
  return best;
}

// Returns solution count up to limit. -1 means stopped. -2 means the node cap was hit.
static int count_solutions(const u8 *givens, int limit, const u8 *known, u8 *alt, int node_cap) {
  if (!load_puzzle(givens, stack_val[0], stack_cand[0])) return 0;
  int depth = 0;
  int found = 0;
  int nodes = 0;
  int fresh = 1;
  stack_dn[0] = 0;
  stack_di[0] = 0;
  while (depth >= 0) {
    if (should_stop()) return -1;
    if (fresh) {
      if (!propagate(stack_val[depth], stack_cand[depth])) {
        depth--;
        fresh = 0;
        continue;
      }
      int best = choose_cell(stack_val[depth], stack_cand[depth]);
      if (best < 0) {
        found++;
        if (alt) {
          int differs = known == 0;
          if (known) {
            for (int i = 0; i < N; i++) if (stack_val[depth][i] != known[i]) differs = 1;
          }
          if (differs || found == 1) {
            for (int i = 0; i < N; i++) alt[i] = stack_val[depth][i];
          }
        }
        if (found >= limit) return found;
        depth--;
        fresh = 0;
        continue;
      }
      int dn = 0;
      u16 mask = stack_cand[depth][best];
      if (known) {
        u16 wrong = (u16)(mask & (u16)~(1u << (known[best] - 1)));
        while (wrong) {
          u16 bit = (u16)(wrong & (u16)(-(int)wrong));
          wrong = (u16)(wrong & (u16)~bit);
          stack_digits[depth][dn++] = (u8)(ctz16(bit) + 1);
        }
        if (mask & (u16)(1u << (known[best] - 1))) stack_digits[depth][dn++] = known[best];
      } else {
        while (mask) {
          u16 bit = (u16)(mask & (u16)(-(int)mask));
          mask = (u16)(mask & (u16)~bit);
          stack_digits[depth][dn++] = (u8)(ctz16(bit) + 1);
        }
      }
      stack_cell[depth] = (u16)best;
      stack_dn[depth] = (u8)dn;
      stack_di[depth] = 0;
      fresh = 0;
    }
    if (stack_di[depth] >= stack_dn[depth]) {
      depth--;
      fresh = 0;
      continue;
    }
    if (node_cap > 0 && ++nodes > node_cap) return -2;
    int cell = stack_cell[depth];
    u8 digit = stack_digits[depth][stack_di[depth]++];
    if (depth + 1 >= 260) return -2;
    for (int i = 0; i < N; i++) {
      stack_val[depth + 1][i] = stack_val[depth][i];
      stack_cand[depth + 1][i] = stack_cand[depth][i];
    }
    stack_val[depth + 1][cell] = digit;
    stack_cand[depth + 1][cell] = (u16)(1u << (digit - 1));
    depth++;
    fresh = 1;
  }
  return found;
}

static void remember_ua(const u8 *a, const u8 *b) {
  u64 bits[4] = {0, 0, 0, 0};
  int any = 0;
  for (int i = 0; i < N; i++) {
    if (a[i] == b[i]) continue;
    bits[i >> 6] |= 1ULL << (i & 63);
    any = 1;
  }
  if (!any) return;
  for (int k = 0; k < 4; k++) ua_bits[ua_head][k] = bits[k];
  ua_head = (ua_head + 1) % UA_CAP;
  if (ua_count < UA_CAP) ua_count++;
}

static void remember_rectangles(const u8 *solution) {
  for (int r1 = 0; r1 < 16; r1++) {
    for (int r2 = r1 + 1; r2 < 16; r2++) {
      for (int c1 = 0; c1 < 16; c1++) {
        for (int c2 = c1 + 1; c2 < 16; c2++) {
          u8 a = solution[r1 * 16 + c1];
          u8 b = solution[r1 * 16 + c2];
          u8 c = solution[r2 * 16 + c1];
          u8 d = solution[r2 * 16 + c2];
          if (a == d && b == c && a != b) {
            u8 other[N];
            for (int i = 0; i < N; i++) other[i] = solution[i];
            other[r1 * 16 + c1] = b;
            other[r1 * 16 + c2] = a;
            other[r2 * 16 + c1] = a;
            other[r2 * 16 + c2] = b;
            remember_ua(solution, other);
          }
        }
      }
    }
  }
}

static int ua_blocks(const u8 *givens) {
  u32 n = ua_count;
  u32 start = ua_count < UA_CAP ? 0 : ua_head;
  for (u32 k = 0; k < n; k++) {
    u32 slot = (start + k) % UA_CAP;
    int hit = 0;
    for (int i = 0; i < N && !hit; i++) {
      if (!givens[i]) continue;
      if (ua_bits[slot][i >> 6] & (1ULL << (i & 63))) hit = 1;
    }
    if (!hit) return 1;
  }
  return 0;
}

static int clue_total(const u8 *givens) {
  int n = 0;
  for (int i = 0; i < N; i++) if (givens[i]) n++;
  return n;
}

static int unique_against(const u8 *givens, const u8 *known, int node_cap) {
  if (ua_blocks(givens)) return 0;
  u8 other[N];
  int n = count_solutions(givens, 2, known, other, node_cap);
  if (n < 0) return 0;
  if (n >= 2) {
    remember_ua(known, other);
    return 0;
  }
  return n == 1;
}

static void publish(const u8 *givens, const u8 *solution, int clues) {
  for (int i = 0; i < N; i++) {
    puzzle_out[i] = givens[i];
    solution_out[i] = solution[i];
    seed_best[i] = solution[i];
  }
  seed_have_best = 1;
  if ((u32)clues < best_clues_value) best_clues_value = (u32)clues;
  host_breakthrough(clues, 0);
}

static void dig(u8 *givens, const u8 *solution) {
  u8 order[N];
  for (int i = 0; i < N; i++) {
    givens[i] = solution[i];
    order[i] = (u8)i;
  }
  shuffle_u8(order, N);
  for (int pass = 0; pass < 2; pass++) {
    for (int k = 0; k < N; k++) {
      if (should_stop()) return;
      int cell = order[k];
      if (!givens[cell]) continue;
      u8 saved = givens[cell];
      givens[cell] = 0;
      if (!unique_against(givens, solution, DIG_NODES)) givens[cell] = saved;
      else {
        int clues = clue_total(givens);
        if (clues <= 180 && clues < (int)best_clues_value) publish(givens, solution, clues);
      }
    }
    shuffle_u8(order, N);
  }
}

static void minimize(u8 *givens, const u8 *solution) {
  u8 order[N];
  for (int i = 0; i < N; i++) order[i] = (u8)i;
  shuffle_u8(order, N);
  for (int k = 0; k < N; k++) {
    if (should_stop()) return;
    int cell = order[k];
    if (!givens[cell]) continue;
    u8 saved = givens[cell];
    givens[cell] = 0;
    if (!unique_against(givens, solution, DIG_NODES)) givens[cell] = saved;
  }
}

static int grid_ok(const u8 *grid) {
  for (int h = 0; h < HOUSES; h++) {
    u16 seen = 0;
    for (int k = 0; k < 16; k++) {
      u8 d = grid[house_cell[h][k]];
      if (d < 1 || d > 16) return 0;
      u16 bit = (u16)(1u << (d - 1));
      if (seen & bit) return 0;
      seen = (u16)(seen | bit);
    }
  }
  return 1;
}

static void fill_canonical(u8 *grid) {
  u8 symbols[16];
  u8 rows[16];
  u8 cols[16];
  for (int i = 0; i < 16; i++) {
    symbols[i] = (u8)(i + 1);
    rows[i] = (u8)i;
    cols[i] = (u8)i;
  }
  shuffle_u8(symbols, 16);
  for (int band = 3; band > 0; band--) {
    int j = (int)rng_bounded((u32)(band + 1));
    for (int k = 0; k < 4; k++) {
      u8 t = rows[band * 4 + k];
      rows[band * 4 + k] = rows[j * 4 + k];
      rows[j * 4 + k] = t;
    }
  }
  for (int band = 0; band < 4; band++) {
    for (int i = 3; i > 0; i--) {
      int j = (int)rng_bounded((u32)(i + 1));
      u8 t = rows[band * 4 + i];
      rows[band * 4 + i] = rows[band * 4 + j];
      rows[band * 4 + j] = t;
    }
  }
  for (int stack = 3; stack > 0; stack--) {
    int j = (int)rng_bounded((u32)(stack + 1));
    for (int k = 0; k < 4; k++) {
      u8 t = cols[stack * 4 + k];
      cols[stack * 4 + k] = cols[j * 4 + k];
      cols[j * 4 + k] = t;
    }
  }
  for (int stack = 0; stack < 4; stack++) {
    for (int i = 3; i > 0; i--) {
      int j = (int)rng_bounded((u32)(i + 1));
      u8 t = cols[stack * 4 + i];
      cols[stack * 4 + i] = cols[stack * 4 + j];
      cols[stack * 4 + j] = t;
    }
  }
  for (int r = 0; r < 16; r++) {
    for (int c = 0; c < 16; c++) {
      int base = (rows[r] * 4 + rows[r] / 4 + cols[c]) & 15;
      grid[r * 16 + c] = symbols[base];
    }
  }
}

static int fill_mrv(u8 *grid) {
  u8 val[N];
  u16 cand[N];
  for (int i = 0; i < N; i++) {
    val[i] = 0;
    cand[i] = ALL;
    grid[i] = 0;
  }
  int guard = 0;
  while (guard++ < 4000) {
    if (should_stop()) return 0;
    if (!propagate(val, cand)) return 0;
    int best = choose_cell(val, cand);
    if (best < 0) {
      for (int i = 0; i < N; i++) grid[i] = val[i];
      return grid_ok(grid);
    }
    u8 digits[16];
    int dn = 0;
    u16 mask = cand[best];
    while (mask) {
      u16 bit = (u16)(mask & (u16)(-(int)mask));
      mask = (u16)(mask & (u16)~bit);
      digits[dn++] = (u8)(ctz16(bit) + 1);
    }
    for (int i = dn - 1; i > 0; i--) {
      int j = (int)rng_bounded((u32)(i + 1));
      u8 t = digits[i];
      digits[i] = digits[j];
      digits[j] = t;
    }
    val[best] = digits[0];
    cand[best] = (u16)(1u << (digits[0] - 1));
  }
  return 0;
}

static int fill_random(u8 *grid) {
  if ((rng_next() & 3u) == 0 && fill_mrv(grid)) return 1;
  fill_canonical(grid);
  return grid_ok(grid);
}

static int take_alternative(u8 *partial, u8 *solution) {
  u8 other[N];
  int n = count_solutions(partial, 2, solution, other, DIG_NODES);
  if (n < 2) return 0;
  int different = 0;
  for (int i = 0; i < N; i++) if (other[i] != solution[i]) different = 1;
  if (!different) return 0;
  for (int i = 0; i < N; i++) solution[i] = other[i];
  return grid_ok(solution);
}

static void mutate(u8 *grid) {
  int kind = (int)rng_bounded(4);
  if (kind <= 1) {
    u8 map[17];
    for (int d = 0; d <= 16; d++) map[d] = (u8)d;
    int a = 1 + (int)rng_bounded(16);
    int b = 1 + (int)rng_bounded(16);
    int c = 1 + (int)rng_bounded(16);
    if (kind == 0 && a != b) {
      map[a] = (u8)b;
      map[b] = (u8)a;
    } else if (a != b && b != c && a != c) {
      map[a] = (u8)b;
      map[b] = (u8)c;
      map[c] = (u8)a;
    }
    for (int i = 0; i < N; i++) grid[i] = map[grid[i]];
    return;
  }
  u8 partial[N];
  for (int i = 0; i < N; i++) partial[i] = grid[i];
  int erase = 24 + (int)rng_bounded(20);
  u8 order[N];
  for (int i = 0; i < N; i++) order[i] = (u8)i;
  shuffle_u8(order, N);
  for (int k = 0; k < erase; k++) partial[order[k]] = 0;
  take_alternative(partial, grid);
}

static int fill_seed_or_random(u8 *grid) {
  if (!seed_mode) return fill_random(grid);
  for (int i = 0; i < N; i++) {
    if (seed_solution[i] < 1 || seed_solution[i] > 16) return 0;
    grid[i] = seed_solution[i];
  }
  if (seed_have_best && (seed_gens & 1)) {
    for (int i = 0; i < N; i++) grid[i] = seed_best[i];
  }
  seed_gens++;
  if (seed_gens > 1) mutate(grid);
  return grid_ok(grid);
}

__attribute__((export_name("seed_solution_ptr")))
u8 *seed_solution_ptr(void) { return seed_solution; }

__attribute__((export_name("seed_puzzle_ptr")))
u8 *seed_puzzle_ptr(void) { return seed_puzzle; }

__attribute__((export_name("set_seed_mode")))
void set_seed_mode(int mode) {
  seed_mode = mode;
  seed_gens = 0;
  seed_puzzle_done = 0;
  seed_have_best = 0;
}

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
  best_clues_value = 257;
  stop_cache = 0;
  stop_checks = 0;
  ua_head = 0;
  ua_count = 0;

  if (seed_mode == 2 && !seed_puzzle_done) {
    seed_puzzle_done = 1;
    int loaded = 1;
    for (int i = 0; i < N; i++) {
      if (seed_solution[i] < 1 || seed_solution[i] > 16) loaded = 0;
      sol[i] = seed_solution[i];
      puzzle[i] = seed_puzzle[i] >= 1 && seed_puzzle[i] <= 16 ? seed_puzzle[i] : 0;
    }
    if (loaded && grid_ok(sol)) {
      minimize(puzzle, sol);
      int clues = clue_total(puzzle);
      if (!should_stop() && unique_against(puzzle, sol, 0)) publish(puzzle, sol, clues);
    }
  }

  while (!host_should_stop()) {
    if (!fill_seed_or_random(sol)) break;
    remember_rectangles(sol);
    dig(puzzle, sol);
    int clues = clue_total(puzzle);
    if (!should_stop() && unique_against(puzzle, sol, 0)) publish(puzzle, sol, clues);
    for (int round = 0; round < 4 && !should_stop(); round++) {
      mutate(sol);
      if (!grid_ok(sol)) break;
      remember_rectangles(sol);
      dig(puzzle, sol);
      clues = clue_total(puzzle);
      if (!should_stop() && unique_against(puzzle, sol, 0) && clues <= (int)best_clues_value) {
        publish(puzzle, sol, clues);
      }
    }
  }
}
