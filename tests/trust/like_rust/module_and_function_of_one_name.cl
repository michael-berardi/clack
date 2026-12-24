// A module and a function, a constant or a variable of one name: a module has its name among the types.
mod deep { pub const V: i32 = 3; pub fn v() -> i32 { V + 1 } pub struct S { pub n: i32 } impl S { pub fn new() -> S { S { n: super::deep() } } } pub mod low { pub fn low() -> i32 { 9 } } }
fn deep() -> i32 { deep::V + deep::v() }
mod outer { pub fn low() -> i32 { super::deep::low::low() } pub mod low { pub fn go() -> i32 { super::low() + 1 } } }
mod size { pub const MAX: i32 = 8; }
#[allow(non_upper_case_globals)]
const size: i32 = size::MAX * 2;
fn main() {
    println!("{} {} {}", deep(), deep::v(), deep::S::new().n);
    println!("{} {} {}", outer::low(), outer::low::go(), deep::low::low());
    let f = deep; println!("{} {}", f(), size); { use deep::low; println!("{}", low::low()); }
}
