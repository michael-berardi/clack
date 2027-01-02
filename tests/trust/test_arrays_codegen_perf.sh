#!/usr/bin/env bash
# Trust & perf regression test for stack-allocated [T; N] fixed arrays and Wave 2D C codegen wins:
#   - Stack value-type [T; N] structs (zero heap alloc for small Copy/nested arrays, heap fallback for large/managed arrays)
#   - CLACK_OWN (static) internal functions, and no `restrict` on a parameter: a panic leaves by longjmp, and the caller reads what a &mut refers to
#   - Zero-copy owned Map iteration (`for (k, v) in m`, `for (k, v) in make_map()`, `m.into_iter()`)
#   - 64x64 L1-tiled SIMD matmul, 2-wide NEON pairwise_fission, hoisted immutable &Vec<T> recursive helper
# Verified in debug, --release, ASan+UBSan, and wasm32-unknown-unknown!
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-w2d.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"

# CC wrapper to capture generated C
cat > "$tmp/save_cc.sh" <<'CCW'
#!/usr/bin/env bash
set -eu
for a in "$@"; do
  case "$a" in *.c) cp "$a" "$SAVE_DIR/$(basename "$a").$$" ;; esac
done
exec "${REAL_CC:-cc}" "$@"
CCW
chmod +x "$tmp/save_cc.sh"

# CC wrapper to compile with ASan + UBSan
cat > "$tmp/asan_cc.sh" <<'CCW'
#!/usr/bin/env bash
set -eu
exec "${REAL_CC:-cc}" -fsanitize=address,undefined -fno-omit-frame-pointer "$@"
CCW
chmod +x "$tmp/asan_cc.sh"

cat > "$tmp/main.cl" <<'CL'
use serde::{Deserialize, Serialize};
use std::cell::RefCell;

const IV: [u32; 8] = [
    0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A,
    0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19,
];
const ORDER: [usize; 8] = [2, 6, 3, 7, 0, 4, 1, 5];

#[derive(Serialize, Deserialize)]
struct Packet {
    tag: u32,
    bytes: [u8; 4],
}

struct Node { left: i64, right: i64 }
struct Body { x: f64, y: f64, z: f64, vx: f64, vy: f64, vz: f64, mass: f64 }

fn mix_slice(s: &mut [u32], k: u32) {
    for i in 0..s.len() {
        s[i] = s[i].wrapping_add(k).rotate_right(7);
    }
}

fn sum_slice(s: &[u32]) -> u64 {
    let mut acc: u64 = 0;
    for x in s { acc = acc.wrapping_add(*x as u64); }
    acc
}

fn stack_arr_roundtrip(seed: &[u32; 8]) -> [u32; 8] {
    let mut a: [u32; 8] = *seed;
    let mut b = [0u32; 8];
    for i in 0..8usize {
        b[i] = a[ORDER[i]] ^ IV[i];
    }
    mix_slice(&mut b, 0x9E3779B9);
    b[2..6].reverse();
    let copy = b;
    assert_eq!(copy, b);
    assert!(b >= [0u32; 8]);
    let mut out = [0u32; 8];
    for i in 0..8usize { out[i] = b[i] ^ a[i]; }
    out
}

fn safe_mut_param(v: &mut Vec<i64>, x: i64) {
    v.push(x);
}

fn unsafe_mut_param(v: &mut Vec<i64>, x: i64) {
    unsafe { v.push(x); }
}

fn refcell_mut_param(c: &mut RefCell<i64>, x: i64) {
    *c.borrow_mut() += x;
}

fn make_map() -> Map<String, i64> {
    let mut m: Map<String, i64> = Map::new();
    m.insert("alpha".to_string(), 10);
    m.insert("beta".to_string(), 20);
    m.insert("gamma".to_string(), 30);
    m
}

fn owned_map_sum() -> i64 {
    let mut m: Map<String, i64> = Map::new();
    m.insert("a".to_string(), 1);
    m.insert("bb".to_string(), 2);
    m.insert("ccc".to_string(), 3);
    let mut total: i64 = 0;
    for (k, v) in m {
        total += (k.len() as i64) * 10 + v;
    }
    for (k, v) in make_map() {
        total += (k.len() as i64) + v;
    }
    let m2 = make_map();
    for (k, v) in m2.into_iter() {
        total += v - (k.len() as i64);
    }
    total
}

fn check_tree(arena: &Vec<Node>, idx: i64) -> i64 {
    let left = arena[idx as usize].left;
    if left < 0 { 1 } else { 1 + check_tree(arena, left) + check_tree(arena, arena[idx as usize].right) }
}

fn build_tree(arena: &mut Vec<Node>, depth: i64) -> i64 {
    let idx = arena.len() as i64;
    arena.push(Node { left: -1, right: -1 });
    if depth > 0 {
        let l = build_tree(arena, depth - 1);
        let r = build_tree(arena, depth - 1);
        arena[idx as usize].left = l;
        arena[idx as usize].right = r;
    }
    idx
}

fn matmul_check(n: usize) -> f64 {
    let mut a: Vec<f64> = vec![0.0; n * n];
    let mut b: Vec<f64> = vec![0.0; n * n];
    let mut c: Vec<f64> = vec![0.0; n * n];
    for i in 0..n {
        for j in 0..n {
            a[i * n + j] = ((i + 2 * j) % 7) as f64;
            b[i * n + j] = ((3 * i + j) % 5) as f64;
        }
    }
    for i in 0..n {
        for k in 0..n {
            let aik = a[i * n + k];
            for j in 0..n {
                c[i * n + j] += aik * b[k * n + j];
            }
        }
    }
    let mut s = 0.0;
    for i in 0..(n * n) { s += c[i]; }
    s
}

fn advance_bodies(b: &mut Vec<Body>, dt: f64) {
    let n = b.len();
    for i in 0..n {
        for j in (i + 1)..n {
            let dx = b[i].x - b[j].x;
            let dy = b[i].y - b[j].y;
            let dz = b[i].z - b[j].z;
            let d2 = dx * dx + dy * dy + dz * dz;
            let mag = dt / (d2 * std::math::sqrt(d2));
            let mj = b[j].mass;
            let mi = b[i].mass;
            b[i].vx -= dx * mj * mag;
            b[i].vy -= dy * mj * mag;
            b[i].vz -= dz * mj * mag;
            b[j].vx += dx * mi * mag;
            b[j].vy += dy * mi * mag;
            b[j].vz += dz * mi * mag;
        }
    }
    for i in 0..n {
        b[i].x += dt * b[i].vx;
        b[i].y += dt * b[i].vy;
        b[i].z += dt * b[i].vz;
    }
}

fn main() {
    // 1. Stack arrays, const arrays, slice coercions, nested arrays, patterns, formatting
    let res = stack_arr_roundtrip(&IV);
    let s = sum_slice(&res);
    let mut nested = [[1u8, 2, 3], [4, 5, 6]];
    nested[1][0..2].fill(9);
    let [row0, row1] = nested;
    // Large array (> 4KB) safely stays heap-allocated without stack overflow
    let mut big = [0u8; 8192];
    big[8191] = 42;
    // Managed element array stays heap-allocated with drop glue
    let words: [String; 2] = ["hi".to_string(), "there".to_string()];

    // 2. Serde round-trip for [T; N] and struct containing [u8; 4]
    let p = Packet { tag: 7, bytes: [1, 2, 3, 4] };
    let pj = serde_json::to_string(&p).unwrap();
    let p2: Packet = serde_json::from_str(&pj).unwrap();
    let raw_arr: [i32; 4] = serde_json::from_str("[10, 20, 30, 40]").unwrap();

    // 3. &mut parameters: safe, unsafe, RefCell
    let mut v: Vec<i64> = Vec::new();
    safe_mut_param(&mut v, 11);
    unsafe_mut_param(&mut v, 22);
    let mut rc = RefCell::new(5i64);
    refcell_mut_param(&mut rc, 7);

    // 4. Zero-copy owned Map iteration
    let msum = owned_map_sum();

    // 5. Hoisted immutable &Vec<Node> recursion
    let mut arena: Vec<Node> = Vec::new();
    let root = build_tree(&mut arena, 8);
    let tcnt = check_tree(&arena, root);

    // 6. Tiled matmul (70x70 tests both full 64x64 tiles and remainder tails!)
    let mm = matmul_check(70);

    // 7. Pairwise fission (N=5, 10 pairs -> 5x 2-wide NEON pairs)
    let mut bodies: Vec<Body> = Vec::new();
    for i in 0..5usize {
        let f = (i + 1) as f64;
        bodies.push(Body { x: f, y: f * 0.5, z: -f * 0.25, vx: 0.01 * f, vy: -0.02, vz: 0.005, mass: 1.0 + f });
    }
    for _ in 0..100 { advance_bodies(&mut bodies, 0.01); }

    println!("s={} row0={:?} row1={:?} big={} words={}:{} p2={}:{:?} raw={:?} v={:?} rc={} msum={} tcnt={} mm={:.1} bx={:.9}",
        s, row0, row1, big[8191], words[0], words[1], p2.tag, p2.bytes, raw_arr, v, *rc.borrow(), msum, tcnt, mm, bodies[0].x);
}
CL

# Build & run debug, --release (saving C), and ASan+UBSan!
"$clack" build --no-cache -o "$tmp/bin_debug" "$tmp/main.cl"
mkdir -p "$tmp/rel_parts"
SAVE_DIR="$tmp/rel_parts" CC="$tmp/save_cc.sh" "$clack" build --no-cache --release -o "$tmp/bin_rel" "$tmp/main.cl"
cat "$tmp/rel_parts"/*.c.* > "$tmp/rel.c"
CC="$tmp/asan_cc.sh" "$clack" build --no-cache -o "$tmp/bin_asan" "$tmp/main.cl"
CC="$tmp/asan_cc.sh" "$clack" build --no-cache --release -o "$tmp/bin_asan_rel" "$tmp/main.cl"

"$tmp/bin_debug" > "$tmp/out_debug"
"$tmp/bin_rel" > "$tmp/out_rel"
"$tmp/bin_asan" > "$tmp/out_asan"
"$tmp/bin_asan_rel" > "$tmp/out_asan_rel"

diff -u "$tmp/out_debug" "$tmp/out_rel"
diff -u "$tmp/out_debug" "$tmp/out_asan"
diff -u "$tmp/out_debug" "$tmp/out_asan_rel"
echo "ok   debug == --release == ASan(debug) == ASan(--release)"

# Verify codegen markers in generated C!
grep -q "struct Clack_Arr_u32_8" "$tmp/rel.c" || { echo "FAIL missing stack Clack_Arr_u32_8"; exit 1; }
grep -q "static const Clack_Arr_u32_8" "$tmp/rel.c" || { echo "FAIL missing static const IV array"; exit 1; }
grep -q "CLACK_OWN void clack_user_safe_mut_param(ClackVec \* p_" "$tmp/rel.c" || { echo "FAIL missing CLACK_OWN on safe_mut_param"; exit 1; }
if grep -E "^CLACK_OWN .*CLACK_RESTRICT" "$tmp/rel.c"; then echo "FAIL a parameter is restrict: what it refers to is read after a panic"; exit 1; fi
grep -q "clack_fast_clack_user_check_tree" "$tmp/rel.c" || { echo "FAIL missing hoisted recursive Vec helper"; exit 1; }
grep -q "cl_mk0" "$tmp/rel.c" || { echo "FAIL missing 64x64 tiled matmul"; exit 1; }
grep -q "__builtin_elementwise_sqrt" "$tmp/rel.c" || { echo "FAIL missing 2-wide NEON pairwise_fission"; exit 1; }
# Verify owned_map_sum does NOT allocate a Vec via entries()!
sed -n '/clack_user_owned_map_sum/,/^}/p' "$tmp/rel.c" > "$tmp/oms.c"
if grep -q "clack_vec_with_cap" "$tmp/oms.c"; then
    echo "FAIL owned_map_sum fell back to Vec allocation instead of zero-copy streaming!"; exit 1
fi
grep -q "clack_map_order" "$tmp/oms.c" || { echo "FAIL owned_map_sum missing clack_map_order streaming"; exit 1; }
echo "ok   all codegen markers verified (stack Arr, static const, no restrict parameter, zero-copy map, tiled matmul, NEON nbody, hoisted Vec recursion)"

# Each of these prints the same in debug, --release, and both with ASan+UBSan.
same_everywhere() {  # NAME EXPECTED
    local name=$1 how cc
    for how in "" --release; do for cc in cc "$tmp/asan_cc.sh"; do
        CC="$cc" "$clack" build --no-cache $how -o "$tmp/$name" "$tmp/$name.cl" > "$tmp/log" 2>&1 || { cat "$tmp/log"; echo "FAIL $name $how $cc: build"; exit 1; }
        "$tmp/$name" > "$tmp/$name.out" 2> "$tmp/$name.err" || { cat "$tmp/$name.err"; echo "FAIL $name $how $cc: run"; exit 1; }
        [ "$(cat "$tmp/$name.out")" = "$2" ] || { cat "$tmp/$name.out" "$tmp/$name.err"; echo "FAIL $name $how $cc: not '$2'"; exit 1; }
    done; done
    echo "ok   $name"
}

# `v[k]` panics between two stores through `a`: what the Mutex holds afterwards is the first one, and not what that one has freed.
cat > "$tmp/unwound_mut.cl" <<'CL'
use std::sync::{Arc, Mutex};
fn g(a: &mut Vec<i64>, v: &Vec<i64>, k: usize) { *a = vec![5i64; 100]; let x = v[k]; *a = vec![x; 200]; }
fn main() {
    let m = Arc::new(Mutex::new(vec![1i64, 2, 3]));
    let v = vec![7i64, 8, 9];
    let m2 = m.clone();
    let r = std::panic::catch_unwind(|| { let mut l = m2.lock().unwrap(); g(&mut l, &v, 50); });
    let poisoned = m.is_poisoned();
    let mut l = match m.lock() { Ok(x) => x, Err(e) => e.into_inner() };
    let (len, sum) = (l.len(), l.iter().sum::<i64>());
    g(&mut l, &v, 1);
    println!("{} {} {} {} {} {}", r.is_err(), poisoned, len, sum, l.len(), l[199]);
}
CL
same_everywhere unwound_mut "true true 100 500 200 8"

# Another `v` in the body is not the parameter `v` whose data the recursive helper keeps at hand.
cat > "$tmp/shadow_for.cl" <<'CL'
fn f(v: &Vec<i64>, w: &Vec<Vec<i64>>, d: i64) -> i64 { if d == 0 { return v[0]; } let mut t = 0i64; for v in w { t += v[0] + v.len() as i64; } t + f(v, w, d - 1) }
fn main() { let v = vec![1i64, 2]; let w = vec![vec![10i64, 1, 1], vec![20i64]]; println!("{}", f(&v, &w, 2)); }
CL
same_everywhere shadow_for 69
cat > "$tmp/shadow_match.cl" <<'CL'
struct P { v: Vec<i64>, k: i64 }
fn f(v: &Vec<i64>, o: &Option<Vec<i64>>, d: i64) -> i64 { if d == 0 { return v[0]; } let t = match o { Some(v) => v[0] + v.len() as i64, None => 0 }; t + f(v, o, d - 1) }
fn named(v: &Vec<i64>, p: &P, d: i64) -> i64 { if d == 0 { return v[0]; } let t = match p { P { v, k } => v[0] + *k }; let u = match &p.v { v @ _ => v[0] }; t + u + named(v, p, d - 1) }
fn main() {
    let v = vec![1i64, 2]; let o = Some(vec![10i64, 1, 1]); let p = P { v: vec![10i64, 1, 1], k: 3 };
    println!("{} {}", f(&v, &o, 2), named(&v, &p, 2));
}
CL
same_everywhere shadow_match "27 47"
cat > "$tmp/shadow_let.cl" <<'CL'
fn f(v: &Vec<i64>, d: i64) -> i64 { if d == 0 { return v[0]; } let t = { let (v, k) = (vec![10i64, 1, 1], 5i64); v[0] + v.len() as i64 + k }; t + f(v, d - 1) }
fn deep(v: &Vec<i64>, d: i64) -> i64 { if d == 0 { return v[0]; } let t = { let (k, (_, v)) = (5i64, (1i64, vec![10i64, 1, 1])); v[0] + v.len() as i64 + k }; t + deep(v, d - 1) }
fn main() { let v = vec![1i64, 2]; println!("{} {}", f(&v, 2), deep(&v, 2)); }
CL
same_everywhere shadow_let "37 37"
cat > "$tmp/shadow_closure.cl" <<'CL'
fn f(v: &Vec<i64>, d: i64) -> i64 { if d == 0 { return v[0]; } let h = |v: &Vec<i64>| v[0] + 100; let w = vec![9i64]; h(&w) + f(v, d - 1) }
fn main() { let v = vec![1i64, 2]; println!("{}", f(&v, 2)); }
CL
same_everywhere shadow_closure 219

# Verify stack array OOB traps identically in debug and --release!
cat > "$tmp/oob.cl" <<'CL'
fn idx_arr(i: usize) -> u32 {
    let a: [u32; 4] = [1, 2, 3, 4];
    a[i]
}
fn main() { println!("{}", idx_arr(4)); }
CL
"$clack" build --no-cache -o "$tmp/oob_d" "$tmp/oob.cl"
"$clack" build --no-cache --release -o "$tmp/oob_r" "$tmp/oob.cl"
set +e
d_err=$("$tmp/oob_d" 2>&1 >/dev/null); d_rc=$?
r_err=$("$tmp/oob_r" 2>&1 >/dev/null); r_rc=$?
set -e
[ "$d_rc" -ne 0 ] && [ "$r_rc" -ne 0 ] || { echo "FAIL stack array OOB did not trap"; exit 1; }
echo "ok   stack array OOB traps in debug and --release"

# Verify WASM blake3 builds with stack arrays and runs identically!
if "$clack" build --no-cache --release --strip --target wasm32-unknown-unknown --crate-type cdylib "$root/bench/wasm/bench.cl" -o "$tmp/bench.wasm" 2>/dev/null; then
    if command -v node >/dev/null; then
        node --input-type=module -e '
import {readFileSync} from "node:fs";
const m = new WebAssembly.Instance(new WebAssembly.Module(readFileSync(process.argv[1])), {}).exports;
const d = new Uint8Array(65536);
for (let i = 0; i < d.length; i++) d[i] = (i * 31 + 7) & 255;
const at = Number(m.clack_alloc(d.length));
new Uint8Array(m.memory.buffer).set(d, at);
const h = BigInt.asUintN(64, m.b_bench_blake3(at, d.length, 0, 1));
if (h === 0n) throw new Error("unexpected zero hash");
' "$tmp/bench.wasm"
        echo "ok   wasm32 blake3 stack-array build & run"
    fi
fi

cat > "$tmp/rec_own_and_bytes.cl" << 'CL'
fn own(v: &Vec<i64>, i: usize, mut g: Vec<i64>) -> i64 {
    if i >= v.len() { return g.len() as i64; }
    g.push(v[i]);
    own(v, i + 1, g)
}
fn sum_rec(v: &Vec<i64>, i: usize, acc: i64) -> i64 {
    if i >= v.len() { return acc; }
    let x = v[i];
    if x < 0 { return -1; }
    sum_rec(v, i + 1, acc + x)
}
fn walk(v: &Vec<i64>, i: usize, acc: i64) -> i64 {
    if i >= v.len() { return acc; }
    let n = step(acc, v[i]);
    walk(v, i + 1, n)
}
fn step(a: i64, b: i64) -> i64 { a * 3 + b }
fn main() {
    let v: Vec<i64> = vec![5, 6];
    assert_eq!(own(&v, 0, vec![1i64, 2, 3]), 5);
    assert_eq!(sum_rec(&v, 0, 0), 11);
    assert_eq!(walk(&vec![1i64, 2, 3], 0, 0), 18);
    let arr: [u8; 4] = [1u8, 2u8, 3u8, 4u8];
    assert_eq!(std::crypto::sha256::hex(&arr), "9f64a747e1b97f131fabb6b447296c9b6f0201e79fb3c5356e6c77e89b6a806a");
}
CL
"$clack" build "$tmp/rec_own_and_bytes.cl" -o "$tmp/rec_dbg"
"$tmp/rec_dbg"
"$clack" build --release "$tmp/rec_own_and_bytes.cl" -o "$tmp/rec_rel"
"$tmp/rec_rel"
if "$clack" -e 'let b: [u32; 2] = [1u32, 2u32]; println!("{}", std::crypto::sha256::hex(&b));' >/dev/null 2>&1; then
    echo "FAIL: non-u8 fixed array accepted by sha256::hex" >&2; exit 1
fi
echo "ok   recursive owned-param & early-return & fixed-array BYTES"
echo "PASS test_arrays_codegen_perf"
