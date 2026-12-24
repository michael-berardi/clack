struct D { n: i32 }
impl Drop for D { fn drop(&mut self) { println!("drop {}", self.n); } }
struct P { d: D, e: D, s: String }
enum K { A(D), B }
struct Q { k: K, p: P, b: Box<P> }
fn p(n: i32) -> P { P { d: D { n }, e: D { n: n + 1 }, s: "s".repeat(20) } }
fn mk(n: i32) -> Box<P> { Box::new(p(n)) }
fn q(n: i32) -> Box<Q> { Box::new(Q { k: K::A(D { n }), p: p(n + 1), b: mk(n + 3) }) }
fn eat(d: D) { println!("eat {}", d.n); }
fn give(b: Box<P>) -> D { b.d }
fn both(b: Box<P>) -> (D, String, D) { (b.e, b.s, b.d) }
fn t0() { let b = mk(1); let d = b.d; drop(d); println!("after"); }
fn t1() { let b = mk(1); let d = b.d; eat(d); println!("after"); }
fn t2() { let b = mk(1); drop(b.d); println!("after"); }
fn t3() { let b = mk(1); let d: D = b.d; drop(d); println!("after {}", b.s); }
fn t4() { let b = mk(1); eat(b.d); eat(b.e); println!("after"); }
fn t5() { eat(give(mk(1))); println!("after"); }
fn t6() { let (a, s, c) = both(mk(1)); println!("{} {} {}", a.n, s, c.n); }
fn t7() { let b = q(1); let d = match b.k { K::A(d) => d, K::B => D { n: 0 } }; drop(d); println!("after"); }
fn t8() { let b = q(1); if let K::A(d) = b.k { eat(d); } println!("after"); }
fn t9() { let b = q(1); let d = b.p.d; drop(d); println!("after"); }
fn t10() { let b = q(1); let d = b.b.d; drop(d); println!("after"); }
fn t11() { let b = q(1); let i = b.b; eat(i.d); println!("after"); }
fn t12() { let b = mk(1); let v = vec![b.d]; println!("{}", v.len()); drop(v); println!("after"); }
fn t13() { let b = mk(1); let o = Some(b.d); drop(o); println!("after"); }
fn t14() { let b = mk(1); let P { d, e, s } = *b; drop(e); println!("{} {}", s, d.n); }
fn t15() { let b = mk(1); let x = P { d: b.d, e: b.e, s: b.s }; println!("x"); drop(x); println!("after"); }
fn t16() { let b = mk(1); if b.s.len() > 5 { let d = b.d; println!("in {}", d.n); } println!("after"); }
fn t17() { let mut b = mk(1); let d = b.d; b.d = D { n: 9 }; drop(d); println!("after"); }
fn t18() { let b = Box::new(K::A(D { n: 1 })); match *b { K::A(d) => eat(d), K::B => {} } println!("after"); }
fn t19() { let b = Box::new(K::A(D { n: 1 })); if let K::A(d) = *b { eat(d); } println!("after"); }
fn t20() { let b = q(1); match &*b { Q { k: K::A(d), p, .. } => println!("{} {}", d.n, p.s), _ => {} } println!("after {}", b.p.s); }
fn t21() { let b = Box::new((3, 4)); let (x, y) = *b; println!("{} {} {}", x, y, b.0); }
fn t22() { let b = mk(1); let P { ref d, .. } = *b; println!("{} {}", d.n, b.s); }
fn t23() { let b: Box<(String, D)> = Box::new(("t".to_string(), D { n: 1 })); let (s, d) = *b; println!("{}", s); drop(d); println!("after"); }
fn t24() { let b = q(1); let v = vec![b.b.d, b.p.e]; println!("{}", v[1].n); drop(v); println!("after"); }
fn main() {
    println!("-- 0"); t0();
    println!("-- 1"); t1();
    println!("-- 2"); t2();
    println!("-- 3"); t3();
    println!("-- 4"); t4();
    println!("-- 5"); t5();
    println!("-- 6"); t6();
    println!("-- 7"); t7();
    println!("-- 8"); t8();
    println!("-- 9"); t9();
    println!("-- 10"); t10();
    println!("-- 11"); t11();
    println!("-- 12"); t12();
    println!("-- 13"); t13();
    println!("-- 14"); t14();
    println!("-- 15"); t15();
    println!("-- 16"); t16();
    println!("-- 17"); t17();
    println!("-- 18"); t18();
    println!("-- 19"); t19();
    println!("-- 20"); t20();
    println!("-- 21"); t21();
    println!("-- 22"); t22();
    println!("-- 23"); t23();
    println!("-- 24"); t24();
}
