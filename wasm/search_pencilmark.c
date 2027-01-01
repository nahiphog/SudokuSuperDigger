// Continuous minimal-mark search for Pencilmark 2 and Pencilmark 3.
// A marked cell stores a bitmask with exactly mark_size bits, including the solution digit.
// An unmarked cell stores 0 and may take any digit allowed by Sudoku.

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

static u16 puzzle_out[81];
static u8 solution_out[81];
static u8 seed_solution[81];
static u16 seed_puzzle[81];
static int seed_mode = 0;
static int mark_size = 2;
static u32 best_clues_value = 82;
static u64 rng_state = 1;
static int stop_checks = 0;
static int stop_cache = 0;
static double started_ms = 0;
static int peers[81][20];
static int peer_count[81];
static int ready = 0;

static u64 rng_next(void) {
  rng_state ^= rng_state << 13;
  rng_state ^= rng_state >> 7;
  rng_state ^= rng_state << 17;
  return rng_state;
}

static int rng_int(int n) {
  return n <= 1 ? 0 : (int)(rng_next() % (u32)n);
}

static int popcount16(u16 mask) {
  int n = 0;
  while (mask) {
    n++;
    mask = (u16)(mask & (u16)(mask - 1));
  }
  return n;
}

static void init_tables(void) {
  if (ready) return;
  for (int cell = 0; cell < 81; cell++) {
    int row = cell / 9;
    int col = cell % 9;
    int n = 0;
    for (int other = 0; other < 81; other++) {
      if (other == cell) continue;
      int r2 = other / 9;
      int c2 = other % 9;
      int same_box = (row / 3) == (r2 / 3) && (col / 3) == (c2 / 3);
      if (row == r2 || col == c2 || same_box) peers[cell][n++] = other;
    }
    peer_count[cell] = n;
  }
  ready = 1;
}

static int should_stop(void) {
  if (stop_cache) return 1;
  if ((++stop_checks & 31) != 0) return 0;
  if (host_should_stop()) stop_cache = 1;
  return stop_cache;
}

static int count_rec(u16 cand[81], u8 grid[81], int limit, int *solutions) {
  if (should_stop()) return 1;
  int best = -1;
  int best_count = 10;
  for (int i = 0; i < 81; i++) {
    if (grid[i]) continue;
    int count = popcount16(cand[i]);
    if (!count) return 0;
    if (count < best_count) {
      best_count = count;
      best = i;
      if (count == 1) break;
    }
  }
  if (best < 0) {
    (*solutions)++;
    return *solutions >= limit;
  }
  u16 bits = cand[best];
  while (bits) {
    u16 bit = (u16)(bits & (u16)(-(short)bits));
    bits = (u16)(bits ^ bit);
    int digit = 0;
    u16 probe = bit;
    while (probe > 1) {
      probe >>= 1;
      digit++;
    }
    u16 saved[20];
    u8 saved_grid = grid[best];
    u16 saved_cand = cand[best];
    grid[best] = (u8)(digit + 1);
    cand[best] = bit;
    int ok = 1;
    for (int p = 0; p < peer_count[best]; p++) {
      int other = peers[best][p];
      saved[p] = cand[other];
      if (grid[other] == digit + 1) ok = 0;
      cand[other] = (u16)(cand[other] & (u16)~bit);
      if (!cand[other] && !grid[other]) ok = 0;
    }
    if (ok && count_rec(cand, grid, limit, solutions)) {
      for (int p = 0; p < peer_count[best]; p++) cand[peers[best][p]] = saved[p];
      grid[best] = saved_grid;
      cand[best] = saved_cand;
      return 1;
    }
    for (int p = 0; p < peer_count[best]; p++) cand[peers[best][p]] = saved[p];
    grid[best] = saved_grid;
    cand[best] = saved_cand;
  }
  return 0;
}

static int solutions_of(const u16 given[81], int limit) {
  u16 cand[81];
  u8 grid[81];
  for (int i = 0; i < 81; i++) {
    cand[i] = given[i] ? given[i] : 0x1ff;
    grid[i] = 0;
  }
  int solutions = 0;
  count_rec(cand, grid, limit, &solutions);
  return solutions;
}

static int is_unique(const u16 given[81]) {
  return solutions_of(given, 2) == 1;
}

static int clue_count(const u16 given[81]) {
  int n = 0;
  for (int i = 0; i < 81; i++) if (given[i]) n++;
  return n;
}

static void shuffle(int order[81]) {
  for (int i = 0; i < 81; i++) order[i] = i;
  for (int i = 80; i > 0; i--) {
    int j = rng_int(i + 1);
    int tmp = order[i];
    order[i] = order[j];
    order[j] = tmp;
  }
}

static int fill_grid(u8 grid[81], int cell) {
  if (should_stop()) return 0;
  if (cell == 81) return 1;
  int digits[9] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
  for (int i = 8; i > 0; i--) {
    int j = rng_int(i + 1);
    int tmp = digits[i];
    digits[i] = digits[j];
    digits[j] = tmp;
  }
  for (int n = 0; n < 9; n++) {
    int digit = digits[n];
    int ok = 1;
    for (int p = 0; p < peer_count[cell]; p++) {
      if (grid[peers[cell][p]] == digit) {
        ok = 0;
        break;
      }
    }
    if (!ok) continue;
    grid[cell] = (u8)digit;
    if (fill_grid(grid, cell + 1)) return 1;
    grid[cell] = 0;
  }
  return 0;
}

static u16 random_mark(int digit) {
  u16 mask = (u16)(1 << (digit - 1));
  while (popcount16(mask) < mark_size) {
    int extra = 1 + rng_int(9);
    mask = (u16)(mask | (u16)(1 << (extra - 1)));
  }
  return mask;
}

static void mark_all(const u8 grid[81], u16 given[81]) {
  for (int i = 0; i < 81; i++) given[i] = random_mark(grid[i]);
}

static int make_unique_marks(const u8 grid[81], u16 given[81]) {
  for (int attempt = 0; attempt < 48; attempt++) {
    if (should_stop()) return 0;
    mark_all(grid, given);
    if (is_unique(given)) return 1;
  }
  return 0;
}

static void dig(u16 given[81]) {
  int order[81];
  shuffle(order);
  for (int n = 0; n < 81; n++) {
    if (should_stop()) return;
    int cell = order[n];
    if (!given[cell]) continue;
    u16 old = given[cell];
    given[cell] = 0;
    if (!is_unique(given)) given[cell] = old;
  }
}

static void mutate_marks(const u8 grid[81], u16 given[81]) {
  for (int attempt = 0; attempt < 16; attempt++) {
    if (should_stop()) return;
    int cell = rng_int(81);
    if (!given[cell]) continue;
    u16 next = random_mark(grid[cell]);
    if (next == given[cell]) continue;
    u16 old = given[cell];
    given[cell] = next;
    if (!is_unique(given)) given[cell] = old;
  }
  dig(given);
}

static void publish(const u8 grid[81], const u16 given[81]) {
  int clues = clue_count(given);
  if (clues > (int)best_clues_value) return;
  best_clues_value = (u32)clues;
  for (int i = 0; i < 81; i++) {
    puzzle_out[i] = given[i];
    solution_out[i] = grid[i];
  }
  int elapsed = (int)(host_now_ms() - started_ms);
  host_breakthrough(clues, elapsed);
}

static int seed_ready(void) {
  for (int i = 0; i < 81; i++) if (seed_solution[i] < 1 || seed_solution[i] > 9) return 0;
  return 1;
}

static int marks_fit(const u8 grid[81], const u16 given[81]) {
  for (int i = 0; i < 81; i++) {
    if (!given[i]) continue;
    if (popcount16(given[i]) != mark_size) return 0;
    if (!(given[i] & (u16)(1 << (grid[i] - 1)))) return 0;
  }
  return 1;
}

__attribute__((export_name("seed_solution_ptr")))
u8 *seed_solution_ptr(void) { return seed_solution; }

__attribute__((export_name("seed_puzzle_ptr")))
u16 *seed_puzzle_ptr(void) { return seed_puzzle; }

__attribute__((export_name("set_seed_mode")))
void set_seed_mode(int mode) { seed_mode = mode; }

__attribute__((export_name("set_mark_size")))
void set_mark_size(int size) { mark_size = size == 3 ? 3 : 2; }

__attribute__((export_name("set_clue_mode")))
void set_clue_mode(int mode) { mark_size = mode == 3 ? 3 : 2; }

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
  stop_checks = 0;
  stop_cache = 0;
  started_ms = host_now_ms();

  if (seed_mode && seed_ready()) {
    u8 grid[81];
    u16 given[81];
    for (int i = 0; i < 81; i++) grid[i] = seed_solution[i];
    int ready_marks = 0;
    if (seed_mode == 2) {
      for (int i = 0; i < 81; i++) given[i] = seed_puzzle[i];
      ready_marks = marks_fit(grid, given) && is_unique(given);
    }
    if (!ready_marks) ready_marks = make_unique_marks(grid, given);
    if (ready_marks) {
      dig(given);
      mutate_marks(grid, given);
      if (is_unique(given)) publish(grid, given);
    }
  }

  while (!should_stop()) {
    u8 grid[81];
    u16 given[81];
    for (int i = 0; i < 81; i++) grid[i] = 0;
    if (seed_mode && seed_ready() && rng_int(3) != 0) {
      for (int i = 0; i < 81; i++) grid[i] = seed_solution[i];
    } else if (!fill_grid(grid, 0)) {
      continue;
    }
    if (!make_unique_marks(grid, given)) continue;
    dig(given);
    mutate_marks(grid, given);
    if (is_unique(given)) publish(grid, given);
  }
}
