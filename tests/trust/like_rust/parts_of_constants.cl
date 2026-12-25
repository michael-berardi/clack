const K: &[u8] = b"abc";
const N: [i32; 4] = [1, 2, 3, 4];
static S: &[&str] = &["x", "y", "z"];
fn f() -> &'static [u8] { &K[1..] }
fn g(n: usize) -> &'static [i32] { if n > 3 { &N } else { &N[n..] } }
fn h() -> &'static [&'static str] { &S[..2] }
struct T { all: &'static [u8], part: &'static [u8] }
fn main() { println!("{:?} {:?} {:?}", f(), g(2), h()); let t = { let n = 1; T { all: K, part: &K[..n] } }; println!("{:?} {:?}", t.all, t.part); let v: Vec<&'static [u8]> = vec![&K[2..], &K[..], b"q"]; println!("{:?}", v); }
