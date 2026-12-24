fn f<const N: usize>(x: u8) -> Result<[u8; N], String> { let mut a = [0u8; N]; a[0] = x; Ok(a) }
fn size(b: &[u8; 4]) -> usize { b.len() }
const X: &[u8] = b"v1";
fn total(all: &[&[u8]]) -> usize { let mut n: usize = 0; for one in all { n += one.len(); } n }
fn both(label: &[u8]) -> usize { let info = [X, label]; total(&info) + total(&[label, X, b"abc"]) }
fn go() -> Result<usize, String> { let n = size(&f::<4>(1)?); let b = f::<4>(2)?; let m = size(&b); let mut c = f::<4>(1)?; c.fill(1); println!("{} {}", n + m - 4, c[3]); Ok(n) }
fn kind(all: &[u8], at: usize) -> &'static str { match &all[at..at + 4] { b"fmt " if all.len() > 4 => "fmt", b"data" => "data", _ => "other" } }
fn main() { let _ = go(); println!("{}", both(b"a")); println!("{} {} {}", kind(b"xfmt ", 1), kind(b"data", 0), kind(b"LIST", 0)); }
