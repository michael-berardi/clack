use std::fmt;
mod one { pub fn n() -> i64 { 1 } include!("included/both.rs"); }
mod two { pub fn n() -> i64 { 2 } include!("included/both.rs"); }
struct Shown(i64);
impl fmt::Display for Shown { fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result { include!("included/show.rs") } }
fn main() { println!("{} {} {} {}", one::both(), two::both(), one::inner::x(), Shown(3)); include!("included/stmts.rs"); }
