// A match by value takes only what gets a name: with a number out of it, the value is still there afterwards (it was gone, and its drop ran early).
#[derive(Debug)]
struct A { s: String }
impl Drop for A { fn drop(&mut self) { println!("drop {}", self.s); } }
fn a(s: &str) -> A { A { s: s.to_string() } }
enum E { P(A, i32), Q(A, A), N }
fn case_0() { let o = Some((a("p"), 3)); match o { Some((_, n)) => println!("n {}", n), None => {} } println!("after {}", o.is_some()); if let Some((x, _)) = &o { println!("{}", x.s); } }
fn case_1() { let o = E::P(a("p"), 3); match o { E::P(_, n) => println!("n {}", n), _ => {} } println!("after"); if let E::P(x, _) = &o { println!("{}", x.s); } }
fn case_2() { let o = E::Q(a("p"), a("q")); match o { E::Q(x, _) => println!("n {}", x.s), _ => {} } println!("after"); }
fn case_3() { let o = Some((a("p"), 3)); if let Some((_, n)) = o { println!("n {}", n); } println!("after {}", o.unwrap().0.s); }
fn case_4() { fn f(o: Option<(A, i32)>) { match o { Some((x, n)) if n > 3 => println!("big {}", x.s), Some((_, n)) if n > 2 => println!("three"), Some((x, _)) => println!("{}", x.s), None => println!("none") } println!("after"); } f(Some((a("p"), 4))); f(Some((a("p"), 3))); f(Some((a("p"), 1))); f(None); }
fn case_5() { let mut o = E::Q(a("p"), a("q")); match o { E::Q(x, _) => { o = E::N; println!("n {}", x.s) } _ => {} } println!("after {}", matches!(o, E::N)); }
fn case_6() { let mut o = Some(a("p")); let mut i = 0; while let Some(x) = o { println!("{}", x.s); i += 1; o = if i < 3 { Some(a(&i.to_string())) } else { None }; } println!("after"); }
fn case_7() { fn pick(e: E) -> A { match e { E::P(x, _) => x, E::Q(_, y) => y, E::N => a("none") } } println!("{:?}", pick(E::P(a("p"), 1))); println!("{:?}", pick(E::Q(a("q"), a("r")))); println!("{:?}", pick(E::N)); }
fn case_8() { let o = Some((a("p"), "t".to_string(), 3)); match o { Some((_, t, n)) => println!("{} {}", t, n), None => {} } println!("after"); }
struct S { e: E, k: String }
fn case_9() { let s = S { e: E::Q(a("p"), a("q")), k: "k".into() }; let r = match s.e { E::Q(x, _) => x, _ => return }; println!("{} {}", r.s, s.k); }
fn main() {
    println!("- 0"); case_0();
    println!("- 1"); case_1();
    println!("- 2"); case_2();
    println!("- 3"); case_3();
    println!("- 4"); case_4();
    println!("- 5"); case_5();
    println!("- 6"); case_6();
    println!("- 7"); case_7();
    println!("- 8"); case_8();
    println!("- 9"); case_9();
}
