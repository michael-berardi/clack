// Two modules of a program, one with a type of the library and one with its own of the same name.
mod part_c {
    mod a { use std::path::{Component, Path}; pub fn main() { for c in Path::new("/x/..").components() { match c { Component::RootDir => println!("root"), Component::Normal(s) => println!("{s:?}"), _ => println!("other") } } } }
    mod b { pub mod a { #[derive(Debug)] pub struct Part(pub i32); }
      #[derive(Debug)] enum Component { Root, Prefix(a::Part) }
      pub fn main() { for c in [Component::Root, Component::Prefix(a::Part(3))] { match c { Component::Root => println!("root"), Component::Prefix(p) => println!("{p:?}") } } } }
    pub fn main() { a::main(); b::main(); }
}
mod part_d {
    mod a { use std::path::Path; pub fn main() { println!("{}", Path::new("/x").components().count()); } }
    mod b { pub mod a { #[derive(Debug)] pub struct Part(pub i32); }
      #[derive(Debug)] enum Component { Root, Prefix(a::Part) }
      pub fn main() { for c in [Component::Root, Component::Prefix(a::Part(3))] { match c { Component::Root => println!("root"), Component::Prefix(p) => println!("{p:?}") } } } }
    pub fn main() { a::main(); b::main(); }
}
mod part_e {
    mod a { use std::cmp::Ordering; pub fn main() { println!("{:?}", 1.cmp(&2) == Ordering::Less); } }
    mod b { #[derive(Debug)] enum Ordering { Up, Less(i32) } pub fn main() { for c in [Ordering::Up, Ordering::Less(4)] { println!("{c:?}"); } } }
    pub fn main() { a::main(); b::main(); }
}
mod part_f {
    mod a { use std::time::Duration; pub fn main() { println!("{:?}", Duration::from_secs(2)); } }
    mod b { #[derive(Debug)] struct Duration { a: i32 } impl Duration { fn new(a: i32) -> Self { Duration { a } } } pub fn main() { println!("{:?}", Duration::new(3)); } }
    pub fn main() { a::main(); b::main(); }
}
mod part_i {
    mod a { use std::cmp::Ordering; pub fn main() { println!("{:?}", 1.cmp(&2) == Ordering::Less); } }
    mod b { #[derive(Debug)] enum Ordering { Up, Less } pub fn main() { for c in [Ordering::Up, Ordering::Less] { println!("{c:?}"); } } }
    pub fn main() { a::main(); b::main(); }
}
mod part_j {
    mod a { use std::cmp::Ordering; pub fn main() { println!("{:?}", Ordering::Less); } }
    mod b { #[derive(Debug)] enum Ordering { Up, Less(i32) } pub fn main() { for c in [Ordering::Up, Ordering::Less(4)] { println!("{c:?}"); } } }
    pub fn main() { a::main(); b::main(); }
}
mod part_k {
    mod a { use std::cmp::Ordering; pub fn main() { println!("{:?}", 1.cmp(&2) == Ordering::Less); } }
    mod b { #[derive(Debug)] enum Ordering { Up, Lots(i32) } pub fn main() { for c in [Ordering::Up, Ordering::Lots(4)] { println!("{c:?}"); } } }
    pub fn main() { a::main(); b::main(); }
}
mod part_g {
    mod a { use std::mem::swap; pub fn main() { let (mut a, mut b) = (1, 2); swap(&mut a, &mut b); println!("{a} {b}"); } }
    mod b { fn swap(a: i32) -> i32 { a + 1 } pub fn main() { println!("{}", swap(3)); } }
    mod c { use std::fmt::Display; pub fn f(a: &dyn Display) { println!("{a}"); } }
    mod d { pub trait Display { fn show(&self) -> i32; } impl Display for i32 { fn show(&self) -> i32 { *self } } pub fn f(a: &dyn Display) { println!("{}", a.show()); } }
    pub fn main() { a::main(); b::main(); c::f(&4); d::f(&5); }
}
mod a { pub fn main() { println!("{:?}", 1.cmp(&2) == std::cmp::Ordering::Less); println!("{:?}", 1.cmp(&2)); } }
#[derive(Debug, PartialEq)] enum Ordering { Up, Less }
fn main() {
    part_c::main(); part_d::main(); part_e::main(); part_f::main(); part_i::main(); part_j::main(); part_k::main(); part_g::main();
    a::main(); println!("{:?} {}", Ordering::Up, Ordering::Less == Ordering::Less); println!("{:?}", match 3.cmp(&2) { std::cmp::Ordering::Greater => Ordering::Up, _ => Ordering::Less }); }
