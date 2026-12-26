#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
clack="./build/clack"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
export CLACK_VERIFY_OPTS=1

# Helper: assert a program traps in BOTH debug and release with the same panic message!
check_trap_same() {
    local name="$1" file="$2"
    "$clack" build -o "$tmp/${name}_d" "$file" > /dev/null
    "$clack" build --release -o "$tmp/${name}_r" "$file" > /dev/null
    set +e
    local d_err r_err d_rc r_rc
    d_err="$("$tmp/${name}_d" 2>&1 >/dev/null)"; d_rc=$?
    r_err="$("$tmp/${name}_r" 2>&1 >/dev/null)"; r_rc=$?
    set -e
    if [ "$d_rc" -eq 0 ] || [ "$r_rc" -eq 0 ]; then
        echo "FAIL $name did not trap (debug rc=$d_rc, release rc=$r_rc)"; exit 1
    fi
    d_err="${d_err%%$'\n'*}"
    r_err="${r_err%%$'\n'*}"
    # Release strips the source root. Keep the file, line and full message.
    d_err="${d_err#"$tmp/"}"
    r_err="${r_err#"$tmp/"}"
    if [ "$d_rc" != "$r_rc" ] || [ "$d_err" != "$r_err" ] || ! [[ "$d_err" =~ :[0-9]+:\ panic:\  ]]; then
        echo "FAIL $name panic mismatch!"
        echo "  debug:   $d_err"
        echo "  release: $r_err"
        exit 1
    fi
    echo "ok   $name (debug == release trap)"
}

# 1. Verify bit-identical output between debug and release on opt_passes.cl AND assert all passes fired in generated C!
cat > "$tmp/save_cc.sh" << 'SH'
#!/usr/bin/env bash
set -eu
args=()
for a in "$@"; do
  case "$a" in *.c)
    # The backend may compile several translation units concurrently.
    dir=$(mktemp -d "$SAVE_C_DIR/unit.XXXXXX")
    if [ "${SCALAR:-0}" = 1 ]; then
      sed -e 's/^ *#if defined(__clang__) || defined(__GNUC__)$/#if 0/' \
          -e 's/^ *#if defined(__aarch64__) && defined(__ARM_NEON).*/#if 0/' "$a" > "$dir/unit.c"
      a="$dir/unit.c"
    else
      cp "$a" "$dir/unit.c"
    fi ;;
  esac
  args+=("$a")
done
exec "${REAL_CC:-cc}" "${args[@]}"
SH
chmod +x "$tmp/save_cc.sh"

"$clack" build -o "$tmp/opt_debug" tests/trust/opt_passes.cl > /dev/null
SAVE_C_DIR="$tmp" CC="$tmp/save_cc.sh" "$clack" build --no-cache --release -o "$tmp/opt_release" tests/trust/opt_passes.cl > /dev/null
cat "$tmp"/unit.*/unit.c > "$tmp/opt_release.c"
"$tmp/opt_debug" > "$tmp/out_debug"
"$tmp/opt_release" > "$tmp/out_release"
diff -u "$tmp/out_debug" "$tmp/out_release"
echo "ok   opt_passes.cl debug == release"

for marker in "CLACK_RESTRICT" "clack_put_i64" "cl_s7" "SIZE_MAX >> 1" "cl_bm_ok" "cl_ma" "ClackVec cl_sw" "cl_loc\[8\]" "cl_sr" \
              "cl_flip = cl_perm" "cl_duplicates |= cl_pos" "cl_dst\[cl_base +" "cl_dst\[cl_pos" "double cl_rs3"; do
    if ! grep -aq "$marker" "$tmp/opt_release.c"; then
        echo "FAIL optimization pass marker '$marker' did not fire in opt_passes.cl!"
        exit 1
    fi
done
[ "$(grep -ac 'typedef double cl_pair' "$tmp/opt_release.c")" -eq 3 ]
[ "$(grep -ac 'size_t cl_duplicates = 0' "$tmp/opt_release.c")" -eq 2 ]
SAVE_C_DIR="$tmp" SCALAR=1 CC="$tmp/save_cc.sh" "$clack" build --no-cache --release -o "$tmp/scalar" tests/trust/opt_passes.cl > /dev/null
"$tmp/scalar" > "$tmp/out_scalar"
diff -u "$tmp/out_debug" "$tmp/out_scalar"
echo "ok   all optimization passes verified active in generated C"

# Exercise the same accepted kernels on both sides of their runtime guards.
sed -n '/^fn coefficient(/,/^\/\/ End of shared kernels/p' tests/trust/opt_passes.cl > "$tmp/kernels"
kernel_trap() {
    local name="$1" code="$2" change="${3:-}"
    sed "$change" "$tmp/kernels" > "$tmp/$name.cl"
    printf 'fn main() { %s }\n' "$code" >> "$tmp/$name.cl"
    check_trap_same "$name" "$tmp/$name.cl"
}
fp='let v: Vec<f64> = vec![1.0; 8]; let mut a: Vec<f64> = vec![0.0; 8];'
kernel_trap rows-input "$fp rows(&v, &mut a, 1, 8, 0, 9);"
kernel_trap rows-output "$fp rows(&v, &mut a, 1, 9, 0, 8);"
kernel_trap rows-add "$fp affine_rows(&v, &mut a, 8, 18446744073709551615usize);"
kernel_trap rows-invariant "$fp rows(&v, &mut a, 0, 8, 0, 8);" 's/for j in from\.\.end {/for j in from..end invariant { j < 2 } {/'
kernel_trap rows-coefficient "$fp rows(&v, &mut a, 0, 8, 0, 8);" 's/let t = a + b;/let t = a + b + 2147483647usize;/;s/t \* (t + 1)/t * (t + 1) * 5/'
tile='let mut dst: Vec<u64> = vec![0; 4]; let mut pos: Vec<usize> = vec![8; 3]; let src: Vec<u64> = vec![0, 256, 512, 768];'
kernel_trap tile-key "$tile tile(&src, &mut dst, &mut pos, 1, 3, 0);"
kernel_trap tile-source "$tile tile(&src, &mut dst, &mut pos, 4, 1, 0);"
kernel_trap tile-destination "$tile tile(&src, &mut dst, &mut pos, 0, 3, 2);"
kernel_trap tile-end-overflow "$tile tile(&src, &mut dst, &mut pos, 18446744073709551615usize, 1, 0);"
kernel_trap tile-scan-overflow "$tile tile(&src, &mut dst, &mut pos, 0, 3, 18446744073709551615usize);"
kernel_trap tile-invariant "$tile tile(&src, &mut dst, &mut pos, 0, 3, 0);" 's/while i < buckets { let size/while i < buckets invariant { i < 1 } { let size/'
kernel_trap tile-changed-key "$tile tile(&src, &mut dst, &mut pos, 0, 3, 0);" 's/(x >> 8)/(x >> 7)/'
kernel_trap tile-side-effect "$tile tile(&src, &mut dst, &mut pos, 0, 3, 0);" 's/let key = ((x >> 8) \& 7) as usize;/let key = { assert!(i < 2); ((x >> 8) \& 7) as usize }; /'
kernel_trap flip-negative 'let mut a: Vec<i64> = vec![-1, 0]; reversals(&mut a, 0);'
kernel_trap flip-later-oob 'let mut a: Vec<i64> = vec![2, 0, 3]; reversals(&mut a, 0);'
kernel_trap flip-overflow 'let mut a: Vec<i64> = vec![3, 0, 1, 2]; reversals(&mut a, 9223372036854775806);'
kernel_trap flip-invariant 'let mut a: Vec<i64> = vec![3, 0, 1, 2]; reversals(&mut a, 0);' 's/while l < r {/while l < r invariant { l == 0 } {/'

# Only the two unused promises are unproved. Concrete copies can occur later in MIR.
cat > "$tmp/promises.cl" <<'CL'
fn first<T: Copy>(x: T) -> i64 ensures { result == 1 } { 1 }
fn used<T: Copy>(x: T) -> i64 ensures { result == 2 } { 2 }
fn last<T: Copy>(x: T) -> i64 ensures { result == 3 } { 3 }
fn main() { println!("{} {}", used(5), used(true)); }
CL
if "$clack" verify --strict "$tmp/promises.cl" > "$tmp/promise.log" 2>&1; then exit 1; fi
[ "$(grep -c 'error\[CL5010\]' "$tmp/promise.log")" -eq 2 ]
grep -q 'promises.cl:1:' "$tmp/promise.log"
grep -q 'promises.cl:3:' "$tmp/promise.log"
echo "ok   strict unused generic diagnostics"

# 2. Panic & soundness tests (all compare debug == release panic message and line!)
cat > "$tmp/p_scan.cl" << 'CL'
fn main() {
    let mut v: Vec<u64> = vec![1, 18446744073709551615, 2, 3, 4, 5, 6, 7, 8, 9];
    let mut i: usize = 0; let mut at: u64 = 0; let n = v.len();
    while i < n { let s = v[i]; v[i] = at; at += s; i += 1; }
    println!("{}", at);
}
CL
check_trap_same "8-wide-scan-overflow" "$tmp/p_scan.cl"

cat > "$tmp/p_mm.cl" << 'CL'
fn main() {
    let a: Vec<f64> = vec![1.0; 16];
    let b: Vec<f64> = vec![1.0; 16];
    let mut c: Vec<f64> = vec![0.0; 10];
    let n: usize = 4;
    for i in 0..n { for k in 0..n { let s = a[i * n + k]; for j in 0..n { c[i * n + j] += s * b[k * n + j]; } } }
    println!("{}", c[0]);
}
CL
check_trap_same "matmul-oob" "$tmp/p_mm.cl"

cat > "$tmp/p_ls.cl" << 'CL'
fn main() {
    let mut total: i64 = 9223372036854775805;
    for x in 0..8i64 {
        let mut i: i64 = 0;
        let mut s: i64 = x;
        while i < 10 && s < 100 { s += 1; i += 1; }
        total += 1;
    }
    println!("{}", total);
}
CL
check_trap_same "lockstep-suffix-overflow" "$tmp/p_ls.cl"

cat > "$tmp/p_hist.cl" << 'CL'
fn main() {
    let mut pos: Vec<u64> = vec![0, 18446744073709551615];
    let data: Vec<usize> = vec![1];
    let mut i: usize = 0;
    while i < 1 { pos[i] = 0; i += 1; }
    i = 0;
    while i < data.len() { let k = data[i]; pos[k] += 1; i += 1; }
    println!("{}", pos[1]);
}
CL
check_trap_same "partial-zero-histogram-overflow" "$tmp/p_hist.cl"

cat > "$tmp/p_map.cl" << 'CL'
fn side(c: &mut i64) -> String { *c += 1; "k".to_string() }
fn main() {
    let mut c: i64 = 0;
    let mut m: Map<String, i64> = Map::new();
    m.insert(format!("{}", side(&mut c)), 1);
    assert_eq!(c, 1);
}
CL
"$clack" build --release -o "$tmp/p_map" "$tmp/p_map.cl" > /dev/null
"$tmp/p_map"
echo "ok   stack_map_key no double-eval on non-int"

cat > "$tmp/p_bm.cl" << 'CL'
fn main() {
    let mut a: Vec<i64> = vec![0; 30];
    let mut t: Vec<i64> = Vec::new();
    for q in 0..20i64 { t.push(q); }
    for q in 0..20i64 { t.push(q); }
    let mut i: usize = 0; let mut j: usize = 20; let mut k: usize = 0;
    let mid: usize = 20; let hi: usize = 40;
    while i < mid && j < hi {
        if t[j] < t[i] { a[k] = t[j]; j += 1; } else { a[k] = t[i]; i += 1; }
        k += 1;
    }
    while i < mid { a[k] = t[i]; i += 1; k += 1; }
    while j < hi { a[k] = t[j]; j += 1; k += 1; }
    println!("{}", a[0]);
}
CL
check_trap_same "both-ends-merge-oob" "$tmp/p_bm.cl"

cat > "$tmp/p_nh.cl" << 'CL'
fn bad_ins(a: &mut Vec<i64>, lo: usize, hi: usize) -> i64 {
    let mut i = lo + 1;
    let mut s: i64 = 0;
    while i < hi {
        let x = a[i];
        let mut j = i;
        while j > lo && a[j - 1] > x { a[j] = a[j - 1]; j -= 1; }
        a[j] = x;
        s += a[j - 1];
        i += 1;
    }
    s
}
fn main() {
    let mut a: Vec<i64> = vec![5, 1, 3];
    println!("{}", bad_ins(&mut a, 0, 3));
}
CL
check_trap_same "nested-while-post-inner-underflow" "$tmp/p_nh.cl"

# Opus #1: outer j used before `let mut j = i`
cat > "$tmp/p_o1.cl" << 'CL'
fn f(v: &mut Vec<i64>, hi: usize, j: usize) {
    let mut i: usize = 1;
    while i < hi {
        let x = v[i];
        v[j] = 1;
        let mut j = i;
        while j > 0 && v[j - 1] > x { v[j] = v[j - 1]; j -= 1; }
        v[j] = x;
        i += 1;
    }
}
fn main() {
    let mut v: Vec<i64> = vec![5, 4, 3, 2, 1];
    f(&mut v, 5, 12);
}
CL
check_trap_same "opus1-nested-while-outer-j-oob" "$tmp/p_o1.cl"

# Opus #2: post-split `let i = 1000` shadowing in pairwise_fission
cat > "$tmp/p_o2.cl" << 'CL'
struct P { x: f64, v: f64 }
fn step(b: &mut Vec<P>, dt: f64) {
    let n = b.len();
    for i in 0..n {
        for j in (i + 1)..n {
            let dx = b[i].x - b[j].x;
            let d2 = dx * dx + 1.0;
            let mag = dt / (d2 * d2.sqrt());
            let i: usize = 1000;
            b[i].v += dx * mag;
        }
    }
}
fn main() {
    let mut b: Vec<P> = vec![P { x: 0.0, v: 0.0 }, P { x: 1.0, v: 0.0 }, P { x: 2.0, v: 0.0 }];
    step(&mut b, 0.01);
}
CL
check_trap_same "opus2-pairwise-post-split-shadow" "$tmp/p_o2.cl"

# Opus #4b: copy_swap_loop with prev.clear()
cat > "$tmp/p_o4.cl" << 'CL'
fn main() {
    let mut prev: Vec<i64> = vec![1, 2, 3, 4];
    let mut cur: Vec<i64> = vec![0, 0, 0, 0];
    for i in 0..2usize {
        cur[0] = i as i64;
        for j in 1..4usize {
            let v = prev[j] + cur[j - 1];
            if j == 2 { prev.clear(); }
            cur[j] = v;
        }
        for j in 0..4usize { prev[j] = cur[j]; }
    }
    println!("{}", prev[0]);
}
CL
check_trap_same "opus4-copy-swap-clear" "$tmp/p_o4.cl"

# Opus #7: stale zero_vec across uncounted while loop
cat > "$tmp/p_o7.cl" << 'CL'
fn main() {
    let mut pos: Vec<u64> = vec![0, 0];
    let data: Vec<usize> = vec![1];
    let mut i: usize = 0;
    while i < 2 { pos[i] = 0; i += 1; }
    let mut k: usize = 0;
    while k != 1 { pos[1] = 18446744073709551615; k += 1; }
    i = 0;
    while i < data.len() { let b = data[i]; pos[b] += 1; i += 1; }
    println!("{}", pos[1]);
}
CL
check_trap_same "opus7-stale-zero-vec" "$tmp/p_o7.cl"

# Opus #8: histogram shadowing `let mut pos`
cat > "$tmp/p_o8.cl" << 'CL'
fn main() {
    let mut pos: Vec<u64> = vec![0, 0];
    let data: Vec<usize> = vec![0];
    let mut i: usize = 0;
    while i < 2 { pos[i] = 0; i += 1; }
    i = 0;
    while i < data.len() {
        let mut pos: Vec<u64> = vec![18446744073709551615];
        let b = data[i];
        pos[b] += 1;
        i += 1;
    }
}
CL
check_trap_same "opus8-hist-shadow" "$tmp/p_o8.cl"

# Opus #11: copy_swap_loop empty Vec with n - 1 bound MUST panic with identical error/line!
cat > "$tmp/p_o11.cl" << 'CL'
fn main() {
    let mut prev: Vec<i64> = Vec::new();
    let mut cur: Vec<i64> = Vec::new();
    let n: usize = 0;
    for i in 0..2usize {
        cur[0] = i as i64;
        for j in 1..(n - 1) { cur[j] = prev[j] + cur[j - 1]; }
        for j in 0..(n - 1) { prev[j] = cur[j]; }
    }
}
CL
check_trap_same "opus11-copy-swap-empty-panic" "$tmp/p_o11.cl"

# Sieve OOB & overflow traps
cat > "$tmp/p_sv1.cl" << 'CL'
fn main() {
    let n: usize = 300000;
    let mut is_prime: Vec<bool> = vec![true; n];
    let mut i: usize = 2;
    while i * i <= n {
        if is_prime[i] { let mut j = i * i; while j <= n { is_prime[j] = false; j += i; } }
        i += 1;
    }
}
CL
check_trap_same "sieve-oob" "$tmp/p_sv1.cl"

cat > "$tmp/p_sv2.cl" << 'CL'
fn main() {
    let n: usize = 300000;
    let mut is_prime: Vec<bool> = vec![true; n + 1];
    let mut i: usize = 5000000000;
    while i * i <= n {
        if is_prime[i] { let mut j = i * i; while j <= n { is_prime[j] = false; j += i; } }
        i += 1;
    }
}
CL
check_trap_same "sieve-mul-overflow" "$tmp/p_sv2.cl"

# Opus Round 2 counterexamples (shadowing, invariants, if/else bounded)
cat > "$tmp/r2-a01_hoist_let_j_after.cl" << 'CL'
fn f(v: &mut Vec<i64>, hi: usize) {
    let mut i: usize = 1;
    while i < hi {
        let x = v[i];
        let mut j = i;
        while j > 0 && v[j - 1] > x { v[j] = v[j - 1]; j -= 1; }
        let j: usize = 1000;
        v[j] = x;
        i += 1;
    }
}
fn main() { let mut v: Vec<i64> = vec![5, 4, 3, 2, 1]; f(&mut v, 5); println!("{}", v[0]); }
CL
check_trap_same "r2-a01_hoist_let_j_after" "$tmp/r2-a01_hoist_let_j_after.cl"

cat > "$tmp/r2-a03_pair_trailing_block_let_i.cl" << 'CL'
struct P { x: f64, v: f64 }
fn step(b: &mut Vec<P>, dt: f64) {
    let n = b.len();
    for i in 0..n {
        for j in (i + 1)..n {
            let dx = b[i].x - b[j].x;
            let d2 = dx * dx + 1.0;
            let mag = dt / (d2 * std::math::sqrt(d2));
            b[i].v += dx * mag;
            b[j].v -= dx * mag;
        }
    }
    for i in 0..n { b[i].x += dt * { let i: usize = 1000; b[i].v }; }
}
fn main() {
    let mut b: Vec<P> = vec![P { x: 0.0, v: 0.0 }, P { x: 1.0, v: 0.0 }, P { x: 2.0, v: 0.0 }];
    step(&mut b, 0.01); println!("{}", b[0].v);
}
CL
check_trap_same "r2-a03_pair_trailing_block_let_i" "$tmp/r2-a03_pair_trailing_block_let_i.cl"

cat > "$tmp/r2-a04_bounded_other_arm.cl" << 'CL'
fn f(data: &Vec<usize>, pos: &mut Vec<usize>, out: &mut Vec<usize>) {
    let mut i: usize = 0;
    let n = data.len();
    while i < n {
        let k = data[i];
        let a = pos[k];
        if i > 5 { out[pos[k]] = 1; } else { pos[k] += 1; }
        out[0] = a / 2;
        i += 1;
    }
}
fn main() {
    let data: Vec<usize> = vec![1, 0];
    let mut pos: Vec<usize> = vec![0, 18446744073709551615];
    let mut out: Vec<usize> = vec![0; 4];
    f(&data, &mut pos, &mut out);
    println!("{} {}", pos[0], pos[1]);
}
CL
check_trap_same "r2-a04_bounded_other_arm" "$tmp/r2-a04_bounded_other_arm.cl"

cat > "$tmp/r2-c05_merge_invariant.cl" << 'CL'
fn main() {
    let mut a: Vec<i64> = vec![0; 40]; let mut t: Vec<i64> = Vec::new();
    for q in 0..20i64 { t.push(q); } for q in 0..20i64 { t.push(q); }
    let mut i: usize = 0; let mut j: usize = 20; let mut k: usize = 0; let mid: usize = 20; let hi: usize = 40;
    while i < mid && j < hi invariant { a[0] + (k as i64) < 10 } {
        if t[j] < t[i] { a[k] = t[j]; j += 1; } else { a[k] = t[i]; i += 1; }
        k += 1;
    }
    while i < mid { a[k] = t[i]; i += 1; k += 1; }
    while j < hi { a[k] = t[j]; j += 1; k += 1; }
    println!("{}", a[39]);
}
CL
check_trap_same "r2-c05_merge_invariant" "$tmp/r2-c05_merge_invariant.cl"

cat > "$tmp/r2-c06_sieve_invariant.cl" << 'CL'
fn main() {
    let n: usize = 300000;
    let mut p: Vec<bool> = vec![true; n + 1];
    let mut i: usize = 2;
    while i * i <= n invariant { p[4] } {
        if p[i] { let mut j = i * i; while j <= n { p[j] = false; j += i; } }
        i += 1;
    }
    println!("{}", i);
}
CL
check_trap_same "r2-c06_sieve_invariant" "$tmp/r2-c06_sieve_invariant.cl"

cat > "$tmp/r2-c07_sieve_inner_invariant.cl" << 'CL'
fn main() {
    let n: usize = 300000;
    let mut p: Vec<bool> = vec![true; n + 1];
    let mut i: usize = 2;
    while i * i <= n {
        if p[i] { let mut j = i * i; while j <= n invariant { j < 1000 } { p[j] = false; j += i; } }
        i += 1;
    }
    println!("{}", i);
}
CL
check_trap_same "r2-c07_sieve_inner_invariant" "$tmp/r2-c07_sieve_inner_invariant.cl"

cat > "$tmp/r2-c08_matmul_invariant.cl" << 'CL'
fn main() {
    let n: usize = 4;
    let a: Vec<f64> = vec![1.0; 16]; let b: Vec<f64> = vec![1.0; 16]; let mut c: Vec<f64> = vec![0.0; 16];
    for i in 0..n { for k in 0..n invariant { c[0] < 2.0 } { let s = a[i * n + k]; for j in 0..n { c[i * n + j] += s * b[k * n + j]; } } }
    println!("{}", c[0]);
}
CL
check_trap_same "r2-c08_matmul_invariant" "$tmp/r2-c08_matmul_invariant.cl"

cat > "$tmp/r2-c09_copyswap_invariant.cl" << 'CL'
fn main() {
    let mut prev: Vec<i64> = vec![1, 2, 3, 4]; let mut cur: Vec<i64> = vec![0, 0, 0, 0];
    for i in 0..3usize {
        cur[0] = i as i64;
        for j in 1..4usize { cur[j] = prev[j] + cur[j - 1]; }
        for j in 0..4usize invariant { prev[0] < 1 } { prev[j] = cur[j]; }
    }
    println!("{}", prev[3]);
}
CL
check_trap_same "r2-c09_copyswap_invariant" "$tmp/r2-c09_copyswap_invariant.cl"

cat > "$tmp/r2-c10_merge_tail_invariant.cl" << 'CL'
fn main() {
    let mut a: Vec<i64> = vec![0; 40]; let mut t: Vec<i64> = Vec::new();
    for q in 0..20i64 { t.push(q); } for q in 0..20i64 { t.push(q); }
    let mut i: usize = 0; let mut j: usize = 20; let mut k: usize = 0; let mid: usize = 20; let hi: usize = 40;
    while i < mid && j < hi { if t[j] < t[i] { a[k] = t[j]; j += 1; } else { a[k] = t[i]; i += 1; } k += 1; }
    while i < mid { a[k] = t[i]; i += 1; k += 1; }
    while j < hi invariant { k < 5 } { a[k] = t[j]; j += 1; k += 1; }
    println!("{}", a[39]);
}
CL
check_trap_same "r2-c10_merge_tail_invariant" "$tmp/r2-c10_merge_tail_invariant.cl"

cat > "$tmp/r2-c11_lockstep_invariant.cl" << 'CL'
fn main() {
    let mut acc: i64 = 0;
    for x in 0..8i64 { let mut i: i64 = 0; let mut s: f64 = x as f64;
        while i < 10 && s < 100.0 invariant { s < 5.0 } { s = s + 1.0; i += 1; }
        if i == 10 { acc += 1; } }
    println!("{}", acc);
}
CL
check_trap_same "r2-c11_lockstep_invariant" "$tmp/r2-c11_lockstep_invariant.cl"

cat > "$tmp/r2-da02_pair_block_let_i.cl" << 'CL'
struct P { x: f64, v: f64 }
fn step(b: &mut Vec<P>, dt: f64) {
    let n = b.len();
    for i in 0..n {
        for j in (i + 1)..n {
            let dx = { let i: usize = 1000; b[i].x } - b[j].x;
            let d2 = dx * dx + 1.0;
            let mag = dt / (d2 * std::math::sqrt(d2));
            b[i].v += dx * mag;
            b[j].v -= dx * mag;
        }
    }
    for i in 0..n { b[i].x += dt * b[i].v; }
}
fn main() {
    let mut b: Vec<P> = vec![P { x: 0.0, v: 0.0 }, P { x: 1.0, v: 0.0 }, P { x: 2.0, v: 0.0 }];
    step(&mut b, 0.01); println!("{}", b[0].v);
}
CL
check_trap_same "r2-da02_pair_block_let_i" "$tmp/r2-da02_pair_block_let_i.cl"

cat > "$tmp/r2-db04_pair_post_let_block.cl" << 'CL'
struct P { x: f64, v: f64, m: f64 }
fn step(b: &mut Vec<P>, dt: f64) {
    let n = b.len();
    for i in 0..n {
        for j in (i + 1)..n {
            let dx = b[i].x - b[j].x;
            let d2 = dx * dx + 1.0;
            let mag = dt / (d2 * std::math::sqrt(d2));
            let q = { let i: usize = 1000; b[i].m };
            b[i].v += dx * mag * q;
            b[j].v -= dx * mag;
        }
    }
    for i in 0..n { b[i].x += dt * b[i].v; }
}
fn main() {
    let mut b: Vec<P> = vec![P { x: 0.0, v: 0.0, m: 1.0 }, P { x: 1.0, v: 0.0, m: 1.0 }, P { x: 2.0, v: 0.0, m: 1.0 }];
    step(&mut b, 0.01); println!("{}", b[0].v);
}
CL
check_trap_same "r2-db04_pair_post_let_block" "$tmp/r2-db04_pair_post_let_block.cl"

cat > "$tmp/r2-dc12_pair_invariant.cl" << 'CL'
struct P { x: f64, v: f64 }
fn step(b: &mut Vec<P>, dt: f64) {
    let n = b.len();
    for i in 0..n { for j in (i + 1)..n invariant { dt > 1.0 } { let dx = b[i].x - b[j].x; let d2 = dx * dx + 1.0; let mag = dt / (d2 * std::math::sqrt(d2)); b[i].v += dx * mag; b[j].v -= dx * mag; } }
    for i in 0..n { b[i].x += dt * b[i].v; }
}
fn main() { let mut b: Vec<P> = vec![P { x: 0.0, v: 0.0 }, P { x: 1.0, v: 0.0 }, P { x: 2.0, v: 0.0 }]; step(&mut b, 0.01); println!("{}", b[0].v); }
CL
check_trap_same "r2-dc12_pair_invariant" "$tmp/r2-dc12_pair_invariant.cl"

cat > "$tmp/r2-dd_trailing_invariant.cl" << 'CL'
struct P { x: f64, v: f64 }
fn step(b: &mut Vec<P>, dt: f64) {
    let n = b.len();
    for i in 0..n {
        for j in (i + 1)..n {
            let dx = b[i].x - b[j].x;
            let d2 = dx * dx + 1.0;
            let mag = dt / (d2 * std::math::sqrt(d2));
            b[i].v += dx * mag;
            b[j].v -= dx * mag;
        }
    }
    for i in 0..n invariant { dt > 1.0 } { b[i].x += dt * b[i].v; }
}
fn main() {
    let mut b: Vec<P> = vec![P { x: 0.0, v: 0.0 }, P { x: 1.0, v: 0.0 }, P { x: 2.0, v: 0.0 }];
    step(&mut b, 0.01); println!("{}", b[0].v);
}
CL
check_trap_same "r2-dd_trailing_invariant" "$tmp/r2-dd_trailing_invariant.cl"


# Opus Round 3 counterexamples (zero_vec cleared before non-while tail_expr)
cat > "$tmp/r3-z1_match_then_print.cl" << 'CL'
fn main() {
    let mut pos: Vec<usize> = vec![0, 0]; let data: Vec<usize> = vec![1, 1];
    { let mut i: usize = 0; while i < 2 { pos[i] = 0; i += 1; } i = 0;
      match { pos[1] = 18446744073709551615; i } { 0 => while i < data.len() { let k = data[i]; pos[k] += 1; i += 1; }, _ => {} } }
    println!("{}", pos[1]);
}
CL
check_trap_same "r3-z1_match_then_print" "$tmp/r3-z1_match_then_print.cl"

cat > "$tmp/r3-z2_resized.cl" << 'CL'
fn f(pos: &mut Vec<u64>, data: &Vec<usize>) {
    let mut i: usize = 0;
    while i < 2 { pos[i] = 0; i += 1; }
    i = 0;
    match { pos.clear(); pos.push(18446744073709551615); 1 } { _ => while i < data.len() { let k = data[i]; pos[k] += 1; i += 1; } }
}
fn main() { let mut p: Vec<u64> = vec![0, 0]; let d: Vec<usize> = vec![0]; f(&mut p, &d); println!("{}", p[0]); }
CL
check_trap_same "r3-z2_resized" "$tmp/r3-z2_resized.cl"

cat > "$tmp/r3-z3_guard.cl" << 'CL'
fn f(pos: &mut Vec<u64>, data: &Vec<usize>, q: i64) {
    let mut i: usize = 0;
    while i < 2 { pos[i] = 0; i += 1; }
    i = 0;
    match q { 1 if { pos[1] = 18446744073709551615; true } => while i < data.len() { let k = data[i]; pos[k] += 1; i += 1; }, _ => {} }
}
fn main() { let mut p: Vec<u64> = vec![0, 0]; let d: Vec<usize> = vec![1]; f(&mut p, &d, 1); println!("{}", p[1]); }
CL
check_trap_same "r3-z3_guard" "$tmp/r3-z3_guard.cl"

cat > "$tmp/r3-zero_match_tail.cl" << 'CL'
fn f(pos: &mut Vec<u64>, data: &Vec<usize>) {
    let mut i: usize = 0;
    while i < 2 { pos[i] = 0; i += 1; }
    i = 0;
    match { pos[1] = 18446744073709551615; 1 } { _ => while i < data.len() { let k = data[i]; pos[k] += 1; i += 1; } }
}
fn main() { let mut p: Vec<u64> = vec![0, 0]; let d: Vec<usize> = vec![1]; f(&mut p, &d); println!("{}", p[1]); }
CL
check_trap_same "r3-zero_match_tail" "$tmp/r3-zero_match_tail.cl"

