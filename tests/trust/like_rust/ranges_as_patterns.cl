// Ranges in patterns: open ends, constants, and what is left to match.
mod range1 {
const LOW: u16 = 10; const HIGH: u16 = 20; mod lim { pub const TOP: i64 = 99; }
fn a(x: u16) -> &'static str { match x { 0..LOW => "low", LOW..=HIGH => "mid", _ => "high" } }
fn b(x: i64) -> u8 { match x { i64::MIN..=-1 => 0, 0..=lim::TOP => 1, 100.. => 2 } }
fn c(x: (u8, Option<char>)) -> u8 { match x { (0, _) => 0, (1..=255, None) => 1, (_, Some('a'..='z' | 'A'..='Z')) => 2, (_, Some(_)) => 3 } }
fn d(r: Result<i8, u8>) -> i32 { match r { Ok(n @ ..=-1) => n as i32, Ok(n @ 0..) => n as i32 * 2, Err(0..=127) => 1000, Err(e) if e == 200 => 2000, Err(128..) => 3000 } }
pub fn main() { println!("{} {} {} {}", a(9), a(10), a(20), a(21)); println!("{}{}{}{}", b(-5), b(0), b(99), b(100)); println!("{}{}{}{}{}", c((0, None)), c((3, None)), c((3, Some('q'))), c((3, Some('é'))), c((255, Some('Z')))); println!("{} {} {} {} {}", d(Ok(-128)), d(Ok(127)), d(Err(127)), d(Err(200)), d(Err(255))); }
}
mod n8 {
use std::collections::HashMap; struct C { hits: HashMap<String, (u32, f32)>, last: Option<(u8, u8)> } fn mk() -> C { let mut hits = HashMap::new(); hits.insert("a".to_string(), (1, 0.5)); let last = Some((255, 1)); C { hits, last } } pub fn main() { let mut c = mk(); let e = c.hits.entry("a".into()).or_insert((0, 0.0)); e.0 += 1; e.1 *= 2.0; println!("{:?} {:?} {}", c.hits, c.last, c.last.map(|(a, b)| a.wrapping_add(b)).unwrap()); let xs: Vec<(usize, char)> = "ab".chars().enumerate().collect(); let mut ys = xs.clone(); ys.push((9, 'z')); println!("{:?}", ys); }
}
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
fn main() { range1::main(); n8::main(); }
