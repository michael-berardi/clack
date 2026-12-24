#!/usr/bin/env bash
# A number that goes into a list, a map, an option or a variant keeps its value, or the program is refused. 0.5.1 stored 44 for a 300 in a
# Vec<u8>, 2 for a 2.5 in a Vec<i64>, without a word.
set -uo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
case "$clack" in /*) ;; *) clack="$PWD/$clack";; esac
tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-numbers.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
bad=0
refused() {  # what, program
  printf '%s\n' "$2" > "$tmp/p.cl"
  if "$clack" check "$tmp/p.cl" > "$tmp/log" 2>&1; then echo "FAIL $1: accepted"; bad=1
  elif grep -q CL3003 "$tmp/log"; then echo "ok   $1"; else echo "FAIL $1: $(head -1 "$tmp/log")"; bad=1; fi
}
prints() {  # what, output, program
  printf '%s\n' "$3" > "$tmp/p.cl"
  local got; got=$("$clack" run "$tmp/p.cl" 2>&1 | tr '\n' ' ')
  if [ "$got" = "$2 " ]; then echo "ok   $1"; else echo "FAIL $1: expected [$2], got [${got:0:300}]"; bad=1; fi
}

refused "a literal in vec!" 'fn main() { let v: Vec<u8> = vec![300]; println!("{}", v[0]); }'
refused "a repeated literal" 'fn main() { let v: Vec<u8> = vec![300; 4]; println!("{}", v[0]); }'
refused "a repeated list of a repeated literal" 'fn main() { let v: Vec<Vec<u8>> = vec![vec![300; 2]; 2]; println!("{}", v[0][0]); }'
refused "a literal given to an element" 'fn main() { let mut v: Vec<u8> = vec![1]; v[0] = 300; println!("{}", v[0]); }'
refused "a pushed literal" 'fn main() { let mut v: Vec<u8> = vec![1]; v.push(300); println!("{}", v[1]); }'
refused "a list whose type comes from the first push" 'fn main() { let mut v = Vec::new(); v.push(1u8); v.push(300); println!("{}", v[1]); }'
refused "a wider variable" 'fn main() { let mut v: Vec<u8> = vec![1]; let big = 5000; v.push(big); println!("{}", v[1]); }'
refused "a length in a Vec<i32>" 'fn main() { let mut v: Vec<i32> = Vec::new(); let s = String::from("abc"); v.push(s.len()); println!("{}", v[0]); }'
refused "a sum of literals" 'fn main() { let v: Vec<u8> = vec![200 + 100]; println!("{}", v[0]); }'
refused "a sum with a wider variable" 'fn main() { let n: i64 = 5000; let v: Vec<u8> = vec![n + 1]; println!("{}", v[0]); }'
refused "one arm of an if" 'fn main() { let c = true; let v: Vec<u8> = vec![if c { 1 } else { 300 }]; println!("{}", v[0]); }'
refused "a map" 'fn main() { let mut m: Map<String, u8> = Map::new(); m.set("a", 300); println!("{}", m.len()); }'
refused "an option" 'fn main() { let o: Option<u8> = Some(300); println!("{}", o.unwrap()); }'
refused "a list in an option" 'fn main() { let o: Option<Vec<u8>> = Some(vec![300]); println!("{}", o.unwrap().len()); }'
refused "a variant" 'enum E { A(u8), B } fn main() { let e = E::A(300); match e { E::A(x) => println!("{}", x), E::B => println!("b") } }'
refused "a negative number in an unsigned list" 'fn main() { let v: Vec<u64> = vec![-1]; println!("{}", v[0]); }'
refused "below the smallest i8" 'fn main() { let v: Vec<i8> = vec![-129]; println!("{}", v[0]); }'
refused "a literal larger than its own suffix" 'fn main() { let v: Vec<u8> = vec![300u8]; println!("{}", v[0]); }'
refused "past the largest i64" 'fn main() { let v: Vec<i64> = vec![0xffffffffffffffff]; println!("{}", v[0]); }'
refused "a fraction in a list of integers" 'fn main() { let mut v: Vec<i64> = Vec::new(); v.push(2.5); println!("{}", v[0]); }'
refused "an f64 in a list of f32" 'fn main() { let f: f64 = 0.1; let v: Vec<f32> = vec![f]; println!("{}", v[0]); }'
refused "an i8 in a list of u8" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<u8> = vec![a]; println!("{}", v[0]); }'
refused "a u8 in a list of i8" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<i8> = vec![b]; println!("{}", v[0]); }'
refused "a u16 in a list of i16" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<i16> = vec![h]; println!("{}", v[0]); }'
refused "an i16 in a list of u16" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<u16> = vec![i]; println!("{}", v[0]); }'
refused "a whole number an f32 cannot hold" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<f32> = vec![100000001]; println!("{}", v[0]); }'
refused "a whole number an f64 cannot hold" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<f64> = vec![9007199254740993]; println!("{}", v[0]); }'
refused "a sum with a literal past the middle of u64" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<i8> = vec![18446744073709551615 + 0]; println!("{}", v[0]); }'
refused "the same in a list of i64" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<i64> = vec![9223372036854775808 + 0]; println!("{}", v[0]); }'
refused "a sum of literals in one arm" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<u8> = vec![if c { 1 } else { 200 + 100 }]; println!("{}", v[0]); }'
refused "a block in an arm of a match" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<u8> = vec![match c { true => 1, _ => { 256 } }]; println!("{}", v[0]); }'
refused "a wider variable in one arm" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<u8> = vec![if c { b } else { h }]; println!("{}", v[0]); }'

prints "the ends of each type" "0 255 -128 127 -9223372036854775808 9223372036854775807" 'fn main() { let a: Vec<u8> = vec![0, 0xff]; let b: Vec<i8> = vec![-128, 127]; let c: Vec<i64> = vec![-9223372036854775807 - 1, 9223372036854775807]; println!("{} {} {} {} {} {}", a[0], a[1], b[0], b[1], c[0], c[1]); }'
prints "the upper half of u64" "14695981039346656037 18446744073709551615 14695981039346656037" 'fn main() { let mut v: Vec<u64> = vec![0xcbf29ce484222325, 18446744073709551615]; v.push(0xcbf29ce484222325u64); println!("{} {} {}", v[0], v[1], v[2]); }'
prints "sums that fit" "3 255 10 10" 'fn main() { let a: u8 = 9; let v: Vec<u8> = vec![1 + 2, 200 + 55, a + 1, 1 + a]; println!("{} {} {} {}", v[0], v[1], v[2], v[3]); }'
prints "a cast says it" "44" 'fn main() { let big = 300; let mut v: Vec<u8> = Vec::new(); v.push(big as u8); println!("{}", v[0]); }'
prints "a narrower number, and a length in a Vec<i64>" "7 3" 'fn main() { let mut v: Vec<i64> = Vec::new(); let n: i32 = 7; v.push(n); let s = String::from("abc"); v.push(s.len()); println!("{} {}", v[0], v[1]); }'
prints "repeated values" "7 1 0 0.5 a" 'fn main() { let v: Vec<u8> = vec![7; 3]; let w: Vec<Vec<u8>> = vec![vec![1; 2]; 2]; let z = vec![0; 4]; let q: Vec<f64> = vec![0.5; 2]; let s: Vec<String> = vec![String::from("a"); 2]; println!("{} {} {} {} {}", v[2], w[1][1], z[3], q[1], s[1]); }'
prints "bytes of a string, and floats" "104 0.5 1.5" 'fn main() { let s = String::from("hey"); let mut v: Vec<u8> = Vec::new(); for b in s.as_bytes() { v.push(b); } let f: Vec<f32> = vec![0.5, 1.5]; println!("{} {} {}", v[0], f[0], f[1]); }'
prints "sums of literals in every arm" "200 100 150" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<u8> = vec![if c { 1 } else { 100 + 100 }, match c { true => 3, _ => 50 + 50 }, { let t = 1; 100 + 50 }]; println!("{} {} {}", v[0], v[1], v[2]); }'
prints "whole numbers a float holds" "16777216 9007199254740992 -3" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<f32> = vec![1, 16777216, 1.5]; let w: Vec<f64> = vec![9007199254740992, -3]; println!("{} {} {}", v[1] as i64, w[0] as i64, w[1]); }'
prints "sums past the middle of u64" "18446744073709551614 9223372036854775809 -9223372036854775808" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let w: Vec<u64> = vec![18446744073709551615 - 1, 9223372036854775808 + 1]; let x: Vec<i64> = vec![-9223372036854775808]; println!("{} {} {}", w[0], w[1], x[0]); }'
prints "a u8 in a list of i16, a u16 in a list of i64" "200 40000" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<i16> = vec![b]; let x: Vec<i64> = vec![h]; println!("{} {}", v[0], x[0]); }'
prints "floats in every arm" "-1.5 2" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let v: Vec<f32> = vec![if c { 1.0 } else { -2.5 + 1.0 }, match c { true => 1.0, _ => 2.0 }]; println!("{} {}", v[0], v[1]); }'
prints "an arm that never ends" "9" 'fn main() { let c = false; let a: i8 = -5; let b: u8 = 200; let h: u16 = 40000; let i: i16 = -3; let o: Option<u8> = Some(if c { panic!("x") } else { 9 }); println!("{}", o.unwrap()); }'
prints "the library's abs and min keep the type" "5 7 9 3 -7" 'fn main() { let x: i32 = -5; let y: i32 = std::math::abs(x); let z: i8 = -7; let w: i16 = -9; let a: i8 = std::math::abs(z); let b: i16 = std::math::abs(w); let m: i8 = std::math::min(z, 3i8); println!("{} {} {} {} {}", y, a, b, std::math::abs(-3), m); }'
prints "an f32 has functions of its own: what differs from those of C" "[0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]" 'extern "C" {
    #[axiom] fn tanhf(x: f32) -> f32; #[axiom] fn sinhf(x: f32) -> f32; #[axiom] fn coshf(x: f32) -> f32; #[axiom] fn atanf(x: f32) -> f32; #[axiom] fn asinf(x: f32) -> f32; #[axiom] fn acosf(x: f32) -> f32; #[axiom] fn expm1f(x: f32) -> f32; #[axiom] fn log1pf(x: f32) -> f32; #[axiom] fn cbrtf(x: f32) -> f32; #[axiom] fn atan2f(x: f32, y: f32) -> f32; #[axiom] fn hypotf(x: f32, y: f32) -> f32; }
fn main() {
    let one = std::env::args().count() as f64; let mut n = [0; 13];
    for i in 0..20000 {
        let x = i as f32 * 0.00049 + 0.013 * one as f32; let s = x * 0.1;
        let pairs = unsafe { [(x.tanh(), tanhf(x)), (x.sinh(), sinhf(x)), (x.cosh(), coshf(x)), (x.atan(), atanf(x)), (s.asin(), asinf(s)), (s.acos(), acosf(s)), (x.exp_m1(), expm1f(x)), (x.ln_1p(), log1pf(x)), (x.cbrt(), cbrtf(x)), (x.atan2(1.7), atan2f(x, 1.7)), (x.hypot(0.9), hypotf(x, 0.9)), (x.powi(3), x * (x * x)), (x.to_degrees(), x * 57.2957795130823208767981548141051703_f32)] };
        for (k, (a, b)) in pairs.iter().enumerate() { if a.to_bits() != b.to_bits() { n[k] += 1; } }
    }
    println!("{:?}", n);
}'
exit $bad
