// A chain over a field of what a method or a `Deref` gives a reference to: it goes through the list there, and takes no copy.
mod m0 {
    struct T { n: u64 } impl Drop for T { fn drop(&mut self) {} } struct F { v: Vec<T> } struct C { f: F } impl std::ops::Deref for C { type Target = F; fn deref(&self) -> &F { &self.f } }
    pub fn run() { let c = C { f: F { v: vec![T { n: 1 }] } }; let r = &c; println!("{}", r.v.iter().any(|t| t.n == 1)); }
}
mod m1 {
    struct T { n: u64 } impl Drop for T { fn drop(&mut self) {} } struct F { v: Vec<T> } struct C { f: F } impl std::ops::Deref for C { type Target = F; fn deref(&self) -> &F { &self.f } }
    pub fn run() { let mut e = vec![(1, C { f: F { v: vec![T { n: 1 }] } })]; for (_, c) in &mut e { println!("{}", c.v.iter().any(|t| t.n == 1)); } }
}
mod m2 {
    struct T { n: u64 } impl Drop for T { fn drop(&mut self) {} } struct F { v: Vec<T> } struct C { f: F } impl std::ops::Deref for C { type Target = F; fn deref(&self) -> &F { &self.f } }
    pub fn run() { let mut e = vec![(1, C { f: F { v: vec![T { n: 1 }] } })]; for (_, c) in &mut e { println!("{}", c.v.len()); let k = &c.v; println!("{}", k[0].n); for t in &c.v { println!("{}", t.n); } } }
}
mod m3 {
    struct T { n: u64 } impl Drop for T { fn drop(&mut self) {} } struct F { v: Vec<T> } struct C { f: F } impl std::ops::Deref for C { type Target = F; fn deref(&self) -> &F { &self.f } }
    pub fn run() { let mut e = vec![C { f: F { v: vec![T { n: 1 }] } }]; for c in e.iter_mut() { println!("{}", c.v.iter().map(|t| t.n).sum::<u64>()); } }
}
mod m4 {
    struct T { n: u64 } impl Drop for T { fn drop(&mut self) { println!("t{}", self.n); } } struct F { v: Vec<T>, s: Vec<String> } struct C { f: F } impl C { fn get(&self) -> &F { &self.f } fn own(self) -> F { self.f } }
    pub fn run() { let c = C { f: F { v: vec![T { n: 1 }, T { n: 2 }], s: vec!["a".into(), "b".into()] } }; println!("{}", c.get().v.iter().map(|t| t.n).sum::<u64>()); let long: Vec<&String> = c.get().s.iter().filter(|x| x.as_str() > "a").collect(); println!("{:?}", long); println!("{}", c.own().v.iter().any(|t| t.n == 2)); println!("end"); }
}
fn main() {
    println!("- 0"); m0::run();
    println!("- 1"); m1::run();
    println!("- 2"); m2::run();
    println!("- 3"); m3::run();
    println!("- 4"); m4::run();
}
