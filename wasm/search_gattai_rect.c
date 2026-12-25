// Continuous least-clue search for Gattai rectangle.
// 108 cells fit in one __uint128_t clue or unavoidable-set mask.

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef unsigned __int128 u128;

__attribute__((import_module("env"), import_name("host_now_ms")))
double host_now_ms(void);
__attribute__((import_module("env"), import_name("host_should_stop")))
int host_should_stop(void);
__attribute__((import_module("env"), import_name("host_breakthrough")))
void host_breakthrough(int clues, int elapsed_ms);

#define ALL 0x1ff
#define N 108
#define UA_CAP 256

static u8 puzzle_out[108];
static u8 solution_out[108];
static u32 best_clues_value = 109;
static u8 seed_best[N];
static int seed_have_best = 0;

static u8 house_cell[42][9];
static int house_count;
static u8 peers[N][40];
static u8 peer_count[N];
static u8 overlap[N];

static u64 rng_state;
static u32 stop_cache;
static u32 stop_checks;

static u8 sol[N];
static u8 puzzle[N];

static u128 ua_delta[UA_CAP];
static u64 ua_sol[UA_CAP];
static u32 ua_head;
static u32 ua_count;
static u64 current_sol_hash;

static u8 stack_val[128][N];
static u16 stack_cand[128][N];
static u8 stack_cell[128];
static u8 stack_digits[128][9];
static u8 stack_dn[128];
static u8 stack_di[128];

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
  while ((x & 1) == 0) {
    x >>= 1;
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
  if ((stop_checks++ & 127u) == 0) stop_cache = host_should_stop();
  return stop_cache != 0;
}

static u64 hash_solution(const u8 *grid) {
  u64 h = 1469598103934665603ULL;
  for (int i = 0; i < N; i++) {
    h ^= grid[i];
    h *= 1099511628211ULL;
  }
  return h;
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
  for (int i = 0; i < peer_count[a]; i++) {
    if (peers[a][i] == b) return;
  }
  if (peer_count[a] < 40) peers[a][peer_count[a]++] = (u8)b;
}

static void init_geometry(void) {
  house_count = 0;
  for (int row = 0; row < 12; row++) {
    for (int c = 0; c < 9; c++) house_cell[house_count][c] = (u8)(row * 9 + c);
    house_count++;
  }
  for (int g = 0; g < 2; g++) {
    int row0 = g * 3;
    for (int c = 0; c < 9; c++) {
      for (int r = 0; r < 9; r++) house_cell[house_count][r] = (u8)((row0 + r) * 9 + c);
      house_count++;
    }
  }
  for (int band = 0; band < 4; band++) {
    for (int bc = 0; bc < 3; bc++) {
      int p = 0;
      for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) house_cell[house_count][p++] = (u8)((band * 3 + r) * 9 + bc * 3 + c);
      }
      house_count++;
    }
  }
  for (int i = 0; i < N; i++) {
    peer_count[i] = 0;
    overlap[i] = (u8)((i / 9) >= 3 && (i / 9) <= 8);
  }
  for (int h = 0; h < house_count; h++) {
    for (int i = 0; i < 9; i++) {
      for (int j = 0; j < 9; j++) add_peer(house_cell[h][i], house_cell[h][j]);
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
    for (int h = 0; h < house_count; h++) {
      for (int d = 1; d <= 9; d++) {
        u16 bit = (u16)(1u << (d - 1));
        int place = -1;
        int count = 0;
        int present = 0;
        for (int i = 0; i < 9; i++) {
          int cell = house_cell[h][i];
          if (val[cell] == d) {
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
        if (count == 1) {
          val[place] = (u8)d;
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
  int best_n = 10;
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

static int count_solutions(const u8 *givens, int limit, const u8 *known, u8 *alt) {
  if (!load_puzzle(givens, stack_val[0], stack_cand[0])) return 0;
  int depth = 0;
  int found = 0;
  int fresh = 1;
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
            for (int i = 0; i < N; i++) {
              if (stack_val[depth][i] != known[i]) differs = 1;
            }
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
        if (mask & (1u << (known[best] - 1))) stack_digits[depth][dn++] = known[best];
      } else {
        while (mask) {
          u16 bit = (u16)(mask & (u16)(-(int)mask));
          mask = (u16)(mask & (u16)~bit);
          stack_digits[depth][dn++] = (u8)(ctz16(bit) + 1);
        }
      }
      stack_cell[depth] = (u8)best;
      stack_dn[depth] = (u8)dn;
      stack_di[depth] = 0;
      fresh = 0;
    }
    if (stack_di[depth] >= stack_dn[depth]) {
      depth--;
      fresh = 0;
      continue;
    }
    int cell = stack_cell[depth];
    u8 digit = stack_digits[depth][stack_di[depth]++];
    if (depth + 1 >= 128) return found;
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

static int fill_search(u8 *grid, const u8 *seed, int randomize) {
  if (!load_puzzle(seed, stack_val[0], stack_cand[0])) return 0;
  int depth = 0;
  int fresh = 1;
  while (depth >= 0) {
    if (should_stop()) return 0;
    if (fresh) {
      if (!propagate(stack_val[depth], stack_cand[depth])) {
        depth--;
        fresh = 0;
        continue;
      }
      int best = -1;
      int best_n = 10;
      for (int i = 0; i < N; i++) {
        if (stack_val[depth][i]) continue;
        int n = popcnt16(stack_cand[depth][i]);
        if (n < best_n) {
          best_n = n;
          best = i;
        }
      }
      if (best < 0) {
        for (int i = 0; i < N; i++) grid[i] = stack_val[depth][i];
        return 1;
      }
      int dn = 0;
      u16 mask = stack_cand[depth][best];
      while (mask) {
        u16 bit = (u16)(mask & (u16)(-(int)mask));
        mask = (u16)(mask & (u16)~bit);
        stack_digits[depth][dn++] = (u8)(ctz16(bit) + 1);
      }
      if (randomize) {
        for (int i = dn - 1; i > 0; i--) {
          int j = (int)rng_bounded((u32)(i + 1));
          u8 t = stack_digits[depth][i];
          stack_digits[depth][i] = stack_digits[depth][j];
          stack_digits[depth][j] = t;
        }
      }
      stack_cell[depth] = (u8)best;
      stack_dn[depth] = (u8)dn;
      stack_di[depth] = 0;
      fresh = 0;
    }
    if (stack_di[depth] >= stack_dn[depth]) {
      depth--;
      fresh = 0;
      continue;
    }
    int cell = stack_cell[depth];
    u8 digit = stack_digits[depth][stack_di[depth]++];
    if (depth + 1 >= 128) return 0;
    for (int i = 0; i < N; i++) {
      stack_val[depth + 1][i] = stack_val[depth][i];
      stack_cand[depth + 1][i] = stack_cand[depth][i];
    }
    stack_val[depth + 1][cell] = digit;
    stack_cand[depth + 1][cell] = (u16)(1u << (digit - 1));
    depth++;
    fresh = 1;
  }
  return 0;
}

static u16 classic_mask(const u8 *val, int cell) {
  u16 mask = ALL;
  int r = cell / 9;
  int c = cell % 9;
  for (int k = 0; k < 9; k++) {
    if (val[r * 9 + k]) mask = (u16)(mask & (u16)~(1u << (val[r * 9 + k] - 1)));
    if (val[k * 9 + c]) mask = (u16)(mask & (u16)~(1u << (val[k * 9 + c] - 1)));
  }
  int br = (r / 3) * 3;
  int bc = (c / 3) * 3;
  for (int rr = 0; rr < 3; rr++) {
    for (int cc = 0; cc < 3; cc++) {
      u8 d = val[(br + rr) * 9 + bc + cc];
      if (d) mask = (u16)(mask & (u16)~(1u << (d - 1)));
    }
  }
  return mask;
}

static int fill_classic_search(u8 *val, u8 *grid9) {
  if (should_stop()) return 0;
  int best = -1;
  int best_n = 10;
  u16 best_mask = 0;
  for (int i = 0; i < 81; i++) {
    if (val[i]) continue;
    u16 mask = classic_mask(val, i);
    int n = popcnt16(mask);
    if (n == 0) return 0;
    if (n < best_n) {
      best_n = n;
      best = i;
      best_mask = mask;
    }
  }
  if (best < 0) {
    for (int i = 0; i < 81; i++) grid9[i] = val[i];
    return 1;
  }
  u8 digits[9];
  int dn = 0;
  while (best_mask) {
    u16 bit = (u16)(best_mask & (u16)(-(int)best_mask));
    best_mask = (u16)(best_mask & (u16)~bit);
    digits[dn++] = (u8)(ctz16(bit) + 1);
  }
  for (int i = dn - 1; i > 0; i--) {
    int j = (int)rng_bounded((u32)(i + 1));
    u8 t = digits[i];
    digits[i] = digits[j];
    digits[j] = t;
  }
  for (int k = 0; k < dn; k++) {
    val[best] = digits[k];
    if (fill_classic_search(val, grid9)) return 1;
    val[best] = 0;
  }
  return 0;
}

static int fill_classic(u8 *grid9) {
  u8 val[81];
  for (int i = 0; i < 81; i++) val[i] = 0;
  return fill_classic_search(val, grid9);
}

static int fill_bottom(u8 *grid) {
  u8 seed[N];
  for (int i = 0; i < N; i++) seed[i] = i < 81 ? grid[i] : 0;
  // Lock each bottom cell to the three digits already used in rows 0..2 of its column.
  u8 trial[N];
  if (!fill_search(trial, seed, 1)) return 0;
  for (int c = 0; c < 9; c++) {
    u16 top = 0;
    u16 bot = 0;
    for (int r = 0; r < 3; r++) top |= (u16)(1u << (trial[r * 9 + c] - 1));
    for (int r = 9; r < 12; r++) bot |= (u16)(1u << (trial[r * 9 + c] - 1));
    if (top != bot) return 0;
  }
  for (int i = 81; i < N; i++) grid[i] = trial[i];
  return 1;
}

static int fill_random(u8 *grid) {
  u8 top[81];
  if (!fill_classic(top)) return 0;
  for (int i = 0; i < 81; i++) grid[i] = top[i];
  for (int i = 81; i < N; i++) grid[i] = 0;
  return fill_bottom(grid);
}

static u128 bit_at(int i) {
  if (i < 64) return (u128)((u64)1 << i);
  return ((u128)((u64)1 << (i - 64))) << 64;
}

static u128 clue_mask(const u8 *givens) {
  u128 mask = 0;
  for (int i = 0; i < N; i++) {
    if (givens[i]) mask |= bit_at(i);
  }
  return mask;
}

static void remember_ua(const u8 *a, const u8 *b) {
  u128 delta = 0;
  for (int i = 0; i < N; i++) {
    if (a[i] != b[i]) delta |= bit_at(i);
  }
  if (!delta) return;
  ua_delta[ua_head] = delta;
  ua_sol[ua_head] = current_sol_hash;
  ua_head = (ua_head + 1) % UA_CAP;
  if (ua_count < UA_CAP) ua_count++;
}

static int ua_blocks(const u8 *givens) {
  u128 clues = clue_mask(givens);
  u32 n = ua_count;
  u32 start = ua_count < UA_CAP ? 0 : ua_head;
  for (u32 k = 0; k < n; k++) {
    u32 i = (start + k) % UA_CAP;
    if (ua_sol[i] != current_sol_hash) continue;
    if ((clues & ua_delta[i]) == 0) return 1;
  }
  return 0;
}

static int band_rows(const u8 *givens, int row0) {
  int n = 0;
  for (int r = 0; r < 3; r++) {
    int any = 0;
    for (int c = 0; c < 9; c++) {
      if (givens[(row0 + r) * 9 + c]) any = 1;
    }
    n += any;
  }
  return n;
}

static int bands_ok(const u8 *givens) {
  return band_rows(givens, 0) >= 2 && band_rows(givens, 9) >= 2;
}

static int unique_against(const u8 *givens, const u8 *known) {
  if (!bands_ok(givens)) return 0;
  if (ua_blocks(givens)) return 0;
  u8 other[N];
  int n = count_solutions(givens, 2, known, other);
  if (n < 0) return 0;
  if (n >= 2) {
    remember_ua(known, other);
    return 0;
  }
  return n == 1;
}

static int clue_total(const u8 *givens) {
  int n = 0;
  for (int i = 0; i < N; i++) {
    if (givens[i]) n++;
  }
  return n;
}

static void export_board(const u8 *givens, const u8 *solution) {
  for (int i = 0; i < N; i++) {
    puzzle_out[i] = givens[i];
    solution_out[i] = solution[i];
  }
}

static u8 last_pub[N];
static int last_pub_clues = 999;

static void publish(const u8 *givens, const u8 *solution, int clues) {
  int same = clues == last_pub_clues;
  if (same) {
    for (int i = 0; i < N; i++) {
      if (last_pub[i] != givens[i]) {
        same = 0;
        break;
      }
    }
  }
  if (same) return;
  for (int i = 0; i < N; i++) last_pub[i] = givens[i];
  last_pub_clues = clues;
  export_board(givens, solution);
  if ((u32)clues < best_clues_value) best_clues_value = (u32)clues;
  for (int i = 0; i < N; i++) seed_best[i] = solution[i];
  seed_have_best = 1;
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
      if (pass == 0 && overlap[cell]) continue;
      if (pass == 1 && !overlap[cell]) continue;
      if (!givens[cell]) continue;
      u8 saved = givens[cell];
      givens[cell] = 0;
      if (!bands_ok(givens) || !unique_against(givens, solution)) givens[cell] = saved;
    }
  }
}

static int same_puzzle(const u8 *a, const u8 *b) {
  for (int i = 0; i < N; i++) {
    if (a[i] != b[i]) return 0;
  }
  return 1;
}

static void try_candidate(u8 *givens, const u8 *solution, u8 *trial, int *clues) {
  int next = clue_total(trial);
  if (next > *clues) return;
  if (!unique_against(trial, solution)) return;
  if (same_puzzle(trial, givens)) return;
  for (int i = 0; i < N; i++) givens[i] = trial[i];
  *clues = next;
  if (next < (int)best_clues_value || next == (int)best_clues_value) publish(givens, solution, next);
}

static void neighbourhood(u8 *givens, const u8 *solution) {
  int clues = clue_total(givens);
  for (int attempt = 0; attempt < 28 && !should_stop(); attempt++) {
    int cell = (int)rng_bounded(N);
    if (!givens[cell]) continue;
    u8 trial[N];
    for (int i = 0; i < N; i++) trial[i] = givens[i];
    trial[cell] = 0;
    if (!bands_ok(trial) || ua_blocks(trial)) continue;
    u8 other[N];
    int n = count_solutions(trial, 2, solution, other);
    if (n < 1) continue;
    if (n == 1) {
      try_candidate(givens, solution, trial, &clues);
      continue;
    }
    remember_ua(solution, other);
    int choices[N];
    int cn = 0;
    for (int i = 0; i < N; i++) {
      if (!trial[i] && solution[i] != other[i]) choices[cn++] = i;
    }
    if (!cn) continue;
    int pick = choices[rng_bounded((u32)cn)];
    for (int i = 0; i < cn; i++) {
      if (overlap[choices[i]]) {
        pick = choices[i];
        break;
      }
    }
    trial[pick] = solution[pick];
    try_candidate(givens, solution, trial, &clues);
  }

  for (int attempt = 0; attempt < 14 && !should_stop(); attempt++) {
    int a = (int)rng_bounded(N);
    int b = (int)rng_bounded(N);
    if (a == b || !givens[a] || !givens[b]) continue;
    u8 trial[N];
    for (int i = 0; i < N; i++) trial[i] = givens[i];
    trial[a] = 0;
    trial[b] = 0;
    if (!bands_ok(trial) || ua_blocks(trial)) continue;
    u8 other[N];
    int n = count_solutions(trial, 2, solution, other);
    if (n < 1) continue;
    if (n == 1) {
      try_candidate(givens, solution, trial, &clues);
      continue;
    }
    remember_ua(solution, other);
    int choices[N];
    int cn = 0;
    for (int i = 0; i < N; i++) {
      if (!trial[i] && (solution[i] != other[i] || overlap[i])) choices[cn++] = i;
    }
    if (!cn) continue;
    int pick = choices[rng_bounded((u32)cn)];
    trial[pick] = solution[pick];
    try_candidate(givens, solution, trial, &clues);
  }
}

static int take_alternative(u8 *partial, u8 *solution) {
  u8 other[N];
  int n = count_solutions(partial, 2, solution, other);
  if (n < 2) return 0;
  int different = 0;
  for (int i = 0; i < N; i++) {
    if (other[i] != solution[i]) different = 1;
  }
  if (!different) return 0;
  for (int i = 0; i < N; i++) solution[i] = other[i];
  current_sol_hash = hash_solution(solution);
  return 1;
}

static int patch_solution(u8 *solution) {
  u8 trial[N];
  for (int i = 0; i < N; i++) trial[i] = solution[i];
  int erase = 12 + (int)rng_bounded(9);
  int mode = (int)rng_bounded(3);
  int removed = 0;
  u8 order[N];
  for (int i = 0; i < N; i++) order[i] = (u8)i;
  shuffle_u8(order, N);
  for (int k = 0; k < N && removed < erase; k++) {
    int cell = order[k];
    int r = cell / 9;
    int take = 0;
    if (mode == 0 && overlap[cell]) take = 1;
    else if (mode == 1 && r < 3) take = 1;
    else if (mode == 2 && r >= 9) take = 1;
    if (!take) continue;
    trial[cell] = 0;
    removed++;
  }
  if (removed < 8) return 0;
  return take_alternative(trial, solution);
}

static int resample_bottom(u8 *solution) {
  u8 next[N];
  for (int i = 0; i < N; i++) next[i] = i < 81 ? solution[i] : 0;
  for (int attempt = 0; attempt < 8 && !should_stop(); attempt++) {
    if (!fill_bottom(next)) continue;
    int different = 0;
    for (int i = 81; i < N; i++) {
      if (next[i] != solution[i]) different = 1;
    }
    if (!different) continue;
    for (int i = 0; i < N; i++) solution[i] = next[i];
    current_sol_hash = hash_solution(solution);
    return 1;
  }
  return 0;
}

static int resample_top(u8 *solution) {
  // Rows 0..2 must reuse the digit triples already fixed in rows 9..11.
  u8 seed[N];
  for (int i = 0; i < N; i++) seed[i] = i >= 27 ? solution[i] : 0;
  u8 next[N];
  for (int attempt = 0; attempt < 6 && !should_stop(); attempt++) {
    if (!fill_search(next, seed, 1)) return 0;
    int different = 0;
    for (int i = 0; i < 27; i++) {
      if (next[i] != solution[i]) different = 1;
    }
    if (!different) continue;
    for (int c = 0; c < 9; c++) {
      u16 top = 0;
      u16 bot = 0;
      for (int r = 0; r < 3; r++) top |= (u16)(1u << (next[r * 9 + c] - 1));
      for (int r = 9; r < 12; r++) bot |= (u16)(1u << (next[r * 9 + c] - 1));
      if (top != bot) different = 0;
    }
    if (!different) continue;
    for (int i = 0; i < N; i++) solution[i] = next[i];
    current_sol_hash = hash_solution(solution);
    return 1;
  }
  return 0;
}

static int alt_escape(u8 *givens, u8 *solution) {
  u8 trial[N];
  for (int i = 0; i < N; i++) trial[i] = givens[i];
  int drops = 2 + (int)rng_bounded(3);
  for (int d = 0; d < drops; d++) {
    int cell = (int)rng_bounded(N);
    if (overlap[cell] && (rng_next() & 3u)) cell = (int)rng_bounded(N);
    trial[cell] = 0;
  }
  return take_alternative(trial, solution);
}

static u8 seed_solution_board[108];
static u8 seed_puzzle_board[108];
static int seed_mode = 0;
static int seed_gens = 0;
static int seed_puzzle_done = 0;

__attribute__((export_name("seed_solution_ptr")))
u8 *seed_solution_ptr(void) { return seed_solution_board; }

__attribute__((export_name("seed_puzzle_ptr")))
u8 *seed_puzzle_ptr(void) { return seed_puzzle_board; }

__attribute__((export_name("set_seed_mode")))
void set_seed_mode(int mode) {
  seed_mode = mode;
  seed_gens = 0;
  seed_puzzle_done = 0;
  seed_have_best = 0;
}

static int seed_houses_ok(const u8 *grid) {
  for (int h = 0; h < house_count; h++) {
    u16 seen = 0;
    for (int k = 0; k < 9; k++) {
      u8 digit = grid[house_cell[h][k]];
      if (digit < 1 || digit > 9) return 0;
      u16 bit = (u16)(1u << (digit - 1));
      if (seen & bit) return 0;
      seen = (u16)(seen | bit);
    }
  }
  return 1;
}

static int seed_take_alt(u8 *partial, u8 *solution) {
  u8 other[N];
  int n = count_solutions(partial, 2, solution, other);
  if (n < 2) return 0;
  int different = 0;
  for (int i = 0; i < N; i++) if (other[i] != solution[i]) different = 1;
  if (!different) return 0;
  for (int i = 0; i < N; i++) solution[i] = other[i];
  return 1;
}

static void seed_mutate(u8 *grid) {
  int kind = (int)rng_bounded(4);
  if (kind == 0 || kind == 1) {
    u8 map[10];
    for (int d = 0; d <= 9; d++) map[d] = (u8)d;
    int a = 1 + (int)rng_bounded(9);
    int b = 1 + (int)rng_bounded(9);
    int c = 1 + (int)rng_bounded(9);
    if (kind == 0 && a != b) {
      map[a] = (u8)b;
      map[b] = (u8)a;
    } else if (kind == 1 && a != b && b != c && a != c) {
      map[a] = (u8)b;
      map[b] = (u8)c;
      map[c] = (u8)a;
    }
    u8 trial[N];
    for (int i = 0; i < N; i++) trial[i] = map[grid[i]];
    if (seed_houses_ok(trial)) {
      for (int i = 0; i < N; i++) grid[i] = trial[i];
      return;
    }
  }
  u8 partial[N];
  for (int i = 0; i < N; i++) partial[i] = grid[i];
  if (kind == 2) {
    int start = rng_bounded(2) ? 9 : 0;
    for (int r = start; r < start + 3; r++) {
      for (int c = 0; c < 9; c++) partial[r * 9 + c] = 0;
    }
  } else {
    int erase = 14 + (int)rng_bounded(12);
    u8 order[N];
    for (int i = 0; i < N; i++) order[i] = (u8)i;
    shuffle_u8(order, N);
    for (int k = 0; k < erase; k++) partial[order[k]] = 0;
  }
  seed_take_alt(partial, grid);
}

static int fill_seed_or_random(u8 *grid) {
  if (!seed_mode) return fill_random(grid);
  for (int i = 0; i < N; i++) {
    if (seed_solution_board[i] < 1 || seed_solution_board[i] > 9) return 0;
    grid[i] = seed_solution_board[i];
  }
  if (seed_have_best && (seed_gens & 1)) {
    for (int i = 0; i < N; i++) grid[i] = seed_best[i];
  }
  seed_gens++;
  if (seed_gens > 1) seed_mutate(grid);
  return seed_houses_ok(grid);
}

static void seed_minimize(u8 *givens, const u8 *solution) {
  u8 order[N];
  for (int i = 0; i < N; i++) order[i] = (u8)i;
  shuffle_u8(order, N);
  for (int k = 0; k < N; k++) {
    if (should_stop()) return;
    int cell = order[k];
    if (!givens[cell]) continue;
    u8 saved = givens[cell];
    givens[cell] = 0;
    if (!unique_against(givens, solution)) givens[cell] = saved;
  }
}

static int seed_load_puzzle(u8 *givens) {
  if (seed_mode != 2 || seed_puzzle_done) return 0;
  seed_puzzle_done = 1;
  for (int i = 0; i < N; i++) {
    u8 digit = seed_puzzle_board[i];
    givens[i] = (digit >= 1 && digit <= 9) ? digit : 0;
  }
  return 1;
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
  best_clues_value = 109;
  stop_cache = 0;
  stop_checks = 0;
  ua_head = 0;
  ua_count = 0;
  last_pub_clues = 999;

  if (seed_mode == 2) {
    int loaded = 1;
    for (int i = 0; i < N; i++) {
      if (seed_solution_board[i] < 1 || seed_solution_board[i] > 9) loaded = 0;
      sol[i] = seed_solution_board[i];
    }
    if (loaded && seed_load_puzzle(puzzle)) {
      current_sol_hash = hash_solution(sol);
      seed_minimize(puzzle, sol);
      int seed_clues = clue_total(puzzle);
      if (!should_stop() && unique_against(puzzle, sol)) publish(puzzle, sol, seed_clues);
    }
  }

  while (!host_should_stop()) {
    if (!fill_seed_or_random(sol)) break;
    current_sol_hash = hash_solution(sol);
    dig(puzzle, sol);
    int clues = clue_total(puzzle);
    if (!should_stop() && unique_against(puzzle, sol)) {
      if (clues < (int)best_clues_value || clues == (int)best_clues_value) publish(puzzle, sol, clues);
    }
    for (int round = 0; round < 5 && !should_stop(); round++) {
      neighbourhood(puzzle, sol);
      if (alt_escape(puzzle, sol)) {
        dig(puzzle, sol);
        clues = clue_total(puzzle);
        if (!should_stop() && unique_against(puzzle, sol) && clues <= (int)best_clues_value) {
          publish(puzzle, sol, clues);
        }
      }
      if (round & 1) {
        int changed = (round & 2) ? resample_top(sol) : resample_bottom(sol);
        if (!changed) changed = patch_solution(sol);
        if (changed) {
          dig(puzzle, sol);
          clues = clue_total(puzzle);
          if (!should_stop() && unique_against(puzzle, sol) && clues <= (int)best_clues_value) {
            publish(puzzle, sol, clues);
          }
        }
      }
    }
  }
}
