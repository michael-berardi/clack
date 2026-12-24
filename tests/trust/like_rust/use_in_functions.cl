// What a `use` in a function brings in is known in that block only, and two functions may give one name to different things.
use std::collections::HashMap;
mod a { pub fn port() -> i32 { 1 } #[derive(Debug, Clone, Copy, PartialEq)] pub enum Way { Up, Down(i32), None } pub mod deep { pub use super::Way::*; } }
mod b { pub fn port() -> i32 { 2 } #[derive(Debug, Clone, Copy, PartialEq)] pub enum Way { Down { by: i32 }, Up } pub const LIMIT: i32 = 7; }
#[derive(Debug, Clone, Copy, PartialEq)] enum Mode { Up, Off }
#[derive(Debug)] struct Host { port: i32 }
fn one() -> i32 { use a::port; port() }
fn two() -> i32 { use b::port; let port = port(); let h = Host { port }; let Host { port } = h; println!("{port} {}", { use a::port; port() }); port }
fn turn(w: a::Way) -> a::Way { use a::Way::*; match w { Up => Down(1), Down(n) if n > 3 => None, Down(n) => Down(n + 1), None => Up } }
fn back(w: b::Way) -> b::Way { use b::{Way::{self, Down, Up}, LIMIT}; match w { Way::Up => Down { by: LIMIT }, Down { by } if by > 5 => Down { by: by - 1 }, Down { .. } => Up } }
fn mode(on: bool) -> Mode { use Mode::*; if on { Up } else { Off } }
fn alias(n: i32) -> a::Way { use a::Way::{Down as Under, Up as Over}; if n > 0 { Over } else { Under(n) } }
fn deep(n: i32) -> a::Way { use a::deep::*; if n > 0 { Up } else { Down(n) } }
fn made() -> Vec<a::Way> { use a::Way::Down; [1, 2].iter().copied().map(Down).collect() }
fn text() -> String { use std::fmt::Write; let mut s = String::new(); write!(s, "{}", 4).unwrap(); s }
fn bytes() -> Vec<u8> { use std::io::Write; let mut v = Vec::new(); v.write_all(b"ab").unwrap(); v }
fn order(a: i32, b: i32) -> i32 { use std::cmp::Ordering; match a.cmp(&b) { Ordering::Less => -1, Ordering::Equal => 0, Ordering::Greater => 1 } }
fn count() -> usize { use std::sync::atomic::{AtomicUsize, Ordering}; static N: AtomicUsize = AtomicUsize::new(3); N.fetch_add(1, Ordering::SeqCst); N.load(Ordering::SeqCst) }
fn main() {
    println!("{} {}", one(), two());
    println!("{:?} {:?} {:?} {:?}", turn(a::Way::Up), turn(a::Way::Down(2)), turn(a::Way::Down(9)), turn(a::Way::None));
    println!("{:?} {:?} {:?}", back(b::Way::Up), back(b::Way::Down { by: 7 }), back(b::Way::Down { by: 2 }));
    println!("{:?} {:?} {:?} {:?} {:?} {:?}", mode(true), mode(false), alias(1), alias(-1), deep(1), deep(0));
    println!("{:?} {} {:?} {} {}", made(), text(), bytes(), order(1, 2), count());
    let mut m: HashMap<&str, Mode> = HashMap::new(); { use Mode::Off; m.insert("a", Off); } println!("{:?}", m.get("a"));
}
