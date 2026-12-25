mod a { #![cfg(target_os = "nope")] pub struct X { a: gone_t } fn q() { { } } extern "C" { #[axiom] pub fn g(x: gone_t); } }
mod b { #![cfg(not(target_os = "nope"))] pub fn h() -> i32 { 7 } }
fn main() { println!("{}", b::h()); }