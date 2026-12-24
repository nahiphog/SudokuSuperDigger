// xoshiro128** seeded by splitmix64, matching the earlier C search.

export class Rng {
  constructor(seed, stream = 0) {
    this.s = new Uint32Array(4);
    this.seed(seed, stream);
  }

  seed(seed, stream = 0) {
    const x = (BigInt(seed) + BigInt(stream) * 0xd1b54a32d192ed03n) & 0xffffffffffffffffn;
    const state = { x };
    for (let i = 0; i < 4; i++) {
      const z = splitmixNext(state);
      this.s[i] = Number(z & 0xffffffffn);
      // xoshiro wants 64-bit words; fold the high half in so the stream stays wide.
      this.s[i] ^= Number((z >> 32n) & 0xffffffffn);
    }
    if ((this.s[0] | this.s[1] | this.s[2] | this.s[3]) === 0) this.s[0] = 1;
  }

  next() {
    const s = this.s;
    const res = Math.imul(rotl(Math.imul(s[1], 5), 7), 9) >>> 0;
    const t = (s[1] << 17) >>> 0;
    s[2] ^= s[0];
    s[3] ^= s[1];
    s[1] ^= s[2];
    s[0] ^= s[3];
    s[2] ^= t;
    s[3] = rotl(s[3], 13);
    return res;
  }

  // Uniform integer in [0, n).
  int(n) {
    return Math.floor((this.next() / 0x100000000) * n);
  }

  shuffle(a, n = a.length) {
    for (let i = n - 1; i > 0; i--) {
      const j = this.int(i + 1);
      const t = a[i];
      a[i] = a[j];
      a[j] = t;
    }
  }
}

function rotl(x, k) {
  return ((x << k) | (x >>> (32 - k))) >>> 0;
}

function splitmixNext(state) {
  state.x = (state.x + 0x9e3779b97f4a7c15n) & 0xffffffffffffffffn;
  let z = state.x;
  z = ((z ^ (z >> 30n)) * 0xbf58476d1ce4e5b9n) & 0xffffffffffffffffn;
  z = ((z ^ (z >> 27n)) * 0x94d049bb133111ebn) & 0xffffffffffffffffn;
  return z ^ (z >> 31n);
}

export function randomSeed() {
  if (typeof crypto !== "undefined" && crypto.getRandomValues) {
    const buf = new Uint32Array(2);
    crypto.getRandomValues(buf);
    return (BigInt(buf[0]) << 32n) | BigInt(buf[1]);
  }
  return BigInt(Date.now()) ^ (BigInt(Math.floor(Math.random() * 0x100000000)) << 16n);
}
