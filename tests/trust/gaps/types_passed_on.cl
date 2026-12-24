mod net { pub use std::path::PathBuf; pub use std::cmp::max as larger; pub mod deep { pub use std::collections::BTreeMap; pub use std::time::Duration as Span; } }
mod other { pub fn f(p: &super::net::PathBuf) -> usize { p.components().count() } pub fn g() -> crate::net::deep::Span { crate::net::deep::Span::from_secs(2) } }
fn show(m: &net::deep::BTreeMap<i32, &str>) { for (k, v) in m { println!("{k} {v}"); } }
fn main() {
    let p = net::PathBuf::from("/a/b"); println!("{} {}", p.display(), other::f(&p));
    let mut m = net::deep::BTreeMap::new(); m.insert(2, "b"); m.insert(1, "a"); show(&m);
    let q: crate::net::PathBuf = crate::net::PathBuf::from("x"); println!("{q:?} {:?}", other::g());
    println!("{}", net::larger(3, 4));
}
