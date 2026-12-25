// Six kernels for `wasm32-unknown-unknown`, each `(data, seed, rounds) -> u64`. The work and the checksums are those of the comparison that
// the Blood compiler has in bench/wasm (its Rust and Blood halves), so that all three modules can be run side by side: see README.md.
use serde::Deserialize;

const P: u64 = 0x100000001b3;
const FNV0: u64 = 0xcbf29ce484222325;
const REJECTED: u64 = 0xdead_beef_dead_beef;

fn mix(h: u64, v: u64) -> u64 { (h ^ v).wrapping_mul(P) }
fn fold(h0: u64, b: &[u8]) -> u64 { let mut h = h0; for x in b { h = (h ^ *x as u64).wrapping_mul(P); } h }
fn fold_digest(d: &[u8]) -> u64 { let mut h = FNV0; for i in 0..32usize { h = (h ^ d[i] as u64).wrapping_mul(mix(P, i as u64)); } h }

// ---- CSV: one walk (RFC 4180) for both kernels ----
trait Sink { fn field(&mut self, len: u64, kind: u64); fn row(&mut self, fields: u64); }
struct Nothing;
impl Sink for Nothing { fn field(&mut self, _len: u64, _kind: u64) {} fn row(&mut self, _fields: u64) {} }
struct Spans { hash: u64, rows: u64, fields: u64, bad: u64 }
impl Sink for Spans {
    fn field(&mut self, len: u64, kind: u64) { self.hash = mix(mix(self.hash, len), kind); self.fields += 1; }
    fn row(&mut self, fields: u64) { self.rows += 1; self.hash = mix(self.hash, fields); if fields != 5 { self.bad += 1; } }
}
fn plain_end(d: &[u8], from: usize) -> usize {
    let mut i = from;
    while i < d.len() && d[i] != b',' && d[i] != b'\n' && d[i] != b'\r' { i += 1; }
    i
}
fn walk<S: Sink>(d: &[u8], s: &mut S) -> (u64, u64) {
    let n = d.len();
    let mut i = 0usize; let mut rows = 0u64; let mut fields = 0u64; let mut here = 0u64;
    while i < n {
        if d[i] == b'\n' || d[i] == b'\r' {
            if d[i] == b'\r' && i + 1 < n && d[i + 1] == b'\n' { i += 1; }
            i += 1; rows += 1; fields += here; s.row(here); here = 0;
            continue;
        }
        if d[i] == b'"' {
            i += 1;
            let inner = i; let mut end = n; let mut escaped = false;
            while i < n {
                if d[i] == b'"' {
                    if i + 1 < n && d[i + 1] == b'"' { escaped = true; i += 2; continue; }
                    end = i; i += 1;
                    break;
                }
                i += 1;
            }
            s.field((end - inner) as u64, if escaped { 2 } else { 1 });
            i = plain_end(d, i);
        } else {
            let start = i;
            i = plain_end(d, i);
            s.field((i - start) as u64, 0);
        }
        here += 1;
        if i < n && d[i] == b',' { i += 1; continue; }
        if i < n && d[i] == b'\r' { i += 1; }
        if i < n && d[i] == b'\n' { i += 1; }
        rows += 1; fields += here; s.row(here); here = 0;
    }
    if here > 0 { rows += 1; fields += here; s.row(here); }
    (rows, fields)
}
fn csv_parse(d: &[u8]) -> u64 {
    let mut s = Spans { hash: FNV0, rows: 0, fields: 0, bad: 0 };
    walk(d, &mut s);
    mix(mix(mix(s.hash, s.rows), s.fields), s.bad)
}
fn csv_count(d: &[u8]) -> u64 { let (rows, fields) = walk(d, &mut Nothing); mix(rows * 1000003 + fields, rows) }

// ---- sixteen texts at once, the longest at each place: a table over the first two bytes says where one may begin ----
const NEEDLES: [&str; 16] = ["GET /api/v1/users", "POST /api/v1/orders", "401 Unauthorized", "500 Internal Server Error", "timeout after", "connection reset",
    "cache miss", "TLS handshake", "rate limit", "permission denied", "not found", "invalid token", "cold start", "queue depth", "heap grow", "checksum mismatch"];
fn search(d: &[u8]) -> u64 {
    let mut first = vec![0u16; 256]; let mut second = vec![0u16; 256];
    for i in 0..16usize { let b = NEEDLES[i].as_bytes(); first[b[0] as usize] |= 1u16 << i; second[b[1] as usize] |= 1u16 << i; }
    let mut h = FNV0; let mut count = 0u64; let mut at = 0usize; let n = d.len();
    while at + 1 < n {
        let mut may = first[d[at] as usize] & second[d[at + 1] as usize];
        if may == 0 { at += 1; continue; }
        let mut best = 0usize; let mut which = 0u64;
        while may != 0 {
            let k = may.trailing_zeros() as usize;
            let b = NEEDLES[k].as_bytes();
            if b.len() > best && at + b.len() <= n && d[at..at + b.len()] == *b { best = b.len(); which = k as u64; }
            may &= may - 1;
        }
        if best > 0 { h = mix(mix(mix(h, at as u64), best as u64), which); count += 1; at += best; } else { at += 1; }
    }
    mix(mix(h, count), n as u64)
}

// ---- a JSON value a line, into a struct ----
#[derive(Deserialize)]
struct Rec { id: u64, ts: u64, level: String, msg: String, lat: u64 }
fn level(s: &str) -> u64 { match s { "info" => 1, "warn" => 2, "error" => 3, "debug" => 4, _ => 5 } }
fn json(d: &[u8]) -> u64 {
    let mut h = FNV0; let mut records = 0u64; let mut ids = 0u64; let mut lats = 0u64; let mut levels = 0u64;
    for line in d.split(|b| *b == b'\n') {
        if line.is_empty() { continue; }
        let r: Rec = match serde_json::from_slice(line) { Ok(r) => r, Err(_) => return REJECTED };
        h = mix(fold(mix(h, r.id), r.msg.as_bytes()), mix(r.ts, r.lat));
        records += 1; ids = ids.wrapping_add(r.id); lats = lats.wrapping_add(r.lat); levels += level(&r.level);
    }
    mix(mix(mix(mix(h, records), ids), lats), levels)
}

// ---- hashes ----
fn sha256(d: &[u8]) -> u64 { let hex = std::crypto::sha256::hex(d); let mut all = vec![0u8; 32]; for i in 0..32usize { all[i] = u8::from_str_radix(&hex[i * 2..i * 2 + 2], 16).unwrap(); } fold_digest(&all) }

const IV: [u32; 8] = [0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A, 0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19];
const ORDER: [usize; 16] = [2, 6, 3, 10, 7, 0, 4, 13, 1, 11, 12, 5, 9, 14, 15, 8];
fn quarter(v: &mut [u32], a: usize, b: usize, c: usize, d: usize, x: u32, y: u32) {
    v[a] = v[a].wrapping_add(v[b]).wrapping_add(x); v[d] = (v[d] ^ v[a]).rotate_right(16);
    v[c] = v[c].wrapping_add(v[d]); v[b] = (v[b] ^ v[c]).rotate_right(12);
    v[a] = v[a].wrapping_add(v[b]).wrapping_add(y); v[d] = (v[d] ^ v[a]).rotate_right(8);
    v[c] = v[c].wrapping_add(v[d]); v[b] = (v[b] ^ v[c]).rotate_right(7);
}
fn compress(cv: &[u32; 8], block: &[u32; 16], counter: u64, len: u32, flags: u32) -> [u32; 8] {
    let mut v: [u32; 16] = [cv[0], cv[1], cv[2], cv[3], cv[4], cv[5], cv[6], cv[7], IV[0], IV[1], IV[2], IV[3], counter as u32, (counter >> 32) as u32, len, flags];
    let mut m: [u32; 16] = *block;
    for r in 0..7 {
        quarter(&mut v, 0, 4, 8, 12, m[0], m[1]); quarter(&mut v, 1, 5, 9, 13, m[2], m[3]); quarter(&mut v, 2, 6, 10, 14, m[4], m[5]); quarter(&mut v, 3, 7, 11, 15, m[6], m[7]);
        quarter(&mut v, 0, 5, 10, 15, m[8], m[9]); quarter(&mut v, 1, 6, 11, 12, m[10], m[11]); quarter(&mut v, 2, 7, 8, 13, m[12], m[13]); quarter(&mut v, 3, 4, 9, 14, m[14], m[15]);
        if r < 6 { let was: [u32; 16] = m; for i in 0..16usize { m[i] = was[ORDER[i]]; } }
    }
    let mut out = [0u32; 8];
    for i in 0..8usize { out[i] = v[i] ^ v[i + 8]; }
    out
}
fn words(d: &[u8], from: usize, to: usize) -> [u32; 16] { let mut w = [0u32; 16]; for i in from..to { let k = i - from; w[k / 4] |= (d[i] as u32) << (8 * (k as u32 % 4)); } w }
fn chunk(d: &[u8], from: usize, to: usize, counter: u64, root: u32) -> [u32; 8] {
    let mut cv = IV; let mut at = from; let mut flags = 1u32;
    loop {
        let end = if to - at > 64 { at + 64 } else { to };
        if end == to { flags |= 2 | root; }
        let w = words(d, at, end);
        cv = compress(&cv, &w, counter, (end - at) as u32, flags);
        flags = 0; at = end;
        if at == to { break; }
    }
    cv
}
fn parent(a: &[u32; 8], b: &[u32; 8], root: u32) -> [u32; 8] { let mut w = [0u32; 16]; for i in 0..8usize { w[i] = a[i]; w[i + 8] = b[i]; } compress(&IV, &w, 0, 64, 4 | root) }
fn tree(d: &[u8], from: usize, to: usize, counter: u64, root: u32) -> [u32; 8] {
    if to - from <= 1024 { return chunk(d, from, to, counter, root); }
    let mut left = 1024usize; while left * 2 < to - from { left *= 2; }
    let a = tree(d, from, from + left, counter, 0); let b = tree(d, from + left, to, counter + (left / 1024) as u64, 0);
    parent(&a, &b, root)
}
fn blake3(d: &[u8]) -> u64 { let cv = tree(d, 0, d.len(), 0, 8); let mut all = vec![0u8; 32]; for i in 0..32usize { all[i] = (cv[i / 4] >> (8 * (i as u32 % 4))) as u8; } fold_digest(&all) }

macro_rules! kernel { ($name:ident, $one:ident) => {
    #[no_mangle] pub extern "C" fn $name(data: &[u8], seed: u32, rounds: u32) -> u64 {
        let mut h = 0u64;
        for i in 0..rounds as u64 { h = h.wrapping_mul(P) ^ ($one(data) ^ seed as u64 ^ i); }
        h
    }
} }
kernel!(b_bench_csv_parse, csv_parse);
kernel!(b_bench_csv_count, csv_count);
kernel!(b_bench_regex_teddy, search);
kernel!(b_bench_json_ndjson, json);
kernel!(b_bench_blake3, blake3);
kernel!(b_bench_sha256, sha256);
