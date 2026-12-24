const NAMES: &[&str] = &["a", "b", "c"]; const RAW: &[u8] = b"PNG"; static TABLE: &[&[u8]] = &[b"ab", b"c"]; const PAIRS: &[(&str, &[u8])] = &[("x", &[1, 2]), ("y", &[])];
fn rest() -> &'static [&'static str] { &NAMES[1..] }
fn find(k: &str) -> Option<&'static [u8]> { for (n, v) in PAIRS { if *n == k { return Some(v); } } None }
fn magic(b: &[u8]) -> &'static [u8] { if b.starts_with(RAW) { RAW } else { TABLE[0] } }
struct S<const N: usize> { v: [u8; N] } impl<const N: usize> S<N> { fn part(&self) -> &[u8] { &self.v[..N / 2] } }
fn quick(v: &[i32]) -> Vec<i32> { match v { [] => vec![], [p, r @ ..] => { let (a, b): (Vec<i32>, Vec<i32>) = r.iter().partition(|x| *x < p); let mut o = quick(&a); o.push(*p); o.extend(quick(&b)); o } } }
fn search(v: &[i32], x: i32) -> bool { if v.is_empty() { return false; } let m = v.len() / 2; if v[m] == x { true } else if v[m] < x { search(&v[m + 1..], x) } else { search(&v[..m], x) } }
fn join(p: impl AsRef<[u8]>) -> usize { p.as_ref().len() }
fn main() {
    println!("{:?} {:?} {:?} {:?} {:?}", rest(), find("x"), find("z"), magic(b"PNG1"), magic(b"")); println!("{:?}", S { v: [1, 2, 3, 4] }.part().to_vec());
    println!("{:?} {} {}", quick(&[3, 1, 2, 5, 4]), search(&[1, 3, 5, 7], 5), search(&[1, 3, 5, 7], 4)); println!("{} {}", join(vec![1u8]), join(&RAW[1..]));
    let h = std::thread::spawn(|| rest().len() + TABLE[1].len()); println!("{}", h.join().unwrap());
    let s = String::from("k1=v1;k2=v2"); let b = s.as_bytes(); let kv: Vec<(&[u8], &[u8])> = b.split(|c| *c == b';').map(|p| { let i = p.iter().position(|c| *c == b'=').unwrap(); (&p[..i], &p[i + 1..]) }).collect(); println!("{:?} {}", kv, std::str::from_utf8(kv[1].1).unwrap());
    let words = vec!["x y".to_string(), "z".to_string()]; let all: Vec<&str> = words.iter().flat_map(|w| w.split(' ')).collect(); let mid = &all[1..]; println!("{:?} {}", mid, mid.join("+"));
    let mut left: &[&str] = &all; let mut n = 0; while let [f, r @ ..] = left { n += f.len(); left = r; } println!("{}", n);
    let mut st = vec![&all[..]]; while let Some(p) = st.pop() { if p.len() > 1 { let (a, b) = p.split_at(p.len() / 2); st.push(b); st.push(a); } else { print!("{:?}", p); } } println!();
}
