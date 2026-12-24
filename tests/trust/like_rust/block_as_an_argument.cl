// What is made in a block that is an argument lasts as long as the call, in an `unsafe` one too.
mod m0 {
    struct C { a: Vec<i32> } impl C { fn new() -> C { C { a: vec![] } } fn arg(&mut self, x: i32) -> &mut C { self.a.push(x); self } }
    fn show(c: &mut C) { println!("{:?}", c.a); }
    pub fn run() { show(C::new().arg(1).arg(2)); show(unsafe { C::new().arg(3) }); show({ C::new().arg(4).arg(5) }); }
}
mod m1 {
    struct G(&'static str); impl Drop for G { fn drop(&mut self) { println!("drop {}", self.0); } } impl G { fn me(&self) -> &G { self } fn n(&self) -> i32 { 3 } }
    fn f(g: &G, n: i32) { println!("f {} {}", g.0, n); }
    pub fn run() { f({ G("a").me() }, { G("b").n() }); println!("next"); let k = { G("c").n() }; println!("{}", k); f(&{ G("d") }, 1); println!("end"); }
}
mod m2 {
    struct G(String); impl Drop for G { fn drop(&mut self) { println!("drop {}", self.0); } } impl G { fn me(&self) -> &G { self } fn s(&self) -> &str { &self.0 } }
    fn g(s: &str) -> G { G(s.to_string()) } fn f(g: &G) { println!("f {}", g.0); } fn t(s: &str) { println!("t {}", s); }
    struct W; impl W { fn m(&self, g: &G, s: &str) -> usize { println!("m {} {}", g.0, s); s.len() } }
    pub fn run() { f(unsafe { g("a").me() }); f({ { g("b").me() } }); f(unsafe { { g("c").me() } }); t({ g("d").s() }); t(unsafe { g("e").s().trim() }); println!("{}", W.m(unsafe { g("h").me() }, { g("i").s() })); let x = { g("j").s().len() }; println!("{}", x); for i in 0..2 { if i == 1 { f(unsafe { g("k").me() }); continue; } } println!("end"); }
}
fn main() {
    println!("- 0"); m0::run();
    println!("- 1"); m1::run();
    println!("- 2"); m2::run();
}
