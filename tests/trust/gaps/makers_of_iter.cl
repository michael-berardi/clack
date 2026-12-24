use std::iter::once;
use std::iter::{empty, repeat};
fn main() {
    let v = vec![4, 5];
    for a in once(1).chain(v.iter().copied()) { println!("{a}"); }
    let all: Vec<i32> = once(0).chain(v.iter().map(|a| a * 2)).rev().collect(); println!("{all:?}");
    let more: Vec<i32> = v.iter().copied().chain(empty()).chain(once(9)).collect(); println!("{more:?}");
    let s: String = repeat("ab").take(3).collect(); println!("{s}");
    for (a, b) in once(1).chain(v.iter().map(|a| a + 1)).zip(v.iter().copied().chain(once(100))) { println!("{a} {b}"); }
}
