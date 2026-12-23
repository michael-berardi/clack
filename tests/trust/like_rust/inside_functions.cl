struct C { host: String, port: i64, tags: Vec<String> }
struct P { n: i64 }
const N: i64 = 1;
fn base() -> C { C { host: format!("localhost{}", ""), port: 80, tags: vec!["a".to_string()] } }
fn help(n: i64) -> i64 { n * 1000 }
struct A { n: i64 }
impl A { fn go(&self) -> i64 { fn help(n: i64) -> i64 { n + 1 } help(self.n) } }
fn a() -> i64 { const N: i64 = 10; println!("{N} {{N}} {N:>4}"); N + 1 }
fn b() -> i64 { const N: i64 = 20; let v = vec!["{N}"]; println!("{} {}", v[0], "{N}"); N + 1 }
fn c() -> i64 { struct P { m: i64, n: i64 } impl P { fn sum(&self) -> i64 { self.m + self.n } } let p = P { m: 3, n: 4 }; p.sum() }
fn d() -> i64 { let r = later(3); fn later(n: i64) -> i64 { fn deeper(n: i64) -> i64 { n * N } if n == 0 { 0 } else { later(n - 1) + deeper(n) } } r }
fn k(n: i64) -> String { enum K { One, Two(i64) } let k = if n == 1 { K::One } else { K::Two(n) }; match k { K::One => "one".to_string(), K::Two(x) => format!("two {}", x) } }
fn main() {
    let c1 = C { port: 8080, ..base() };
    println!("[{}] {} {}", c1.host, c1.port, c1.tags.len());
    let c2 = C { host: "other".to_string(), ..c1.clone() };
    println!("{} {} {} {}", c2.host, c2.port, c2.tags[0], c1.host);
    let q = A { n: 2 };
    println!("{} {}", q.go(), help(2));
    println!("{} {} {}", a(), b(), N);
    println!("{} {}", c(), P { n: 5 }.n);
    println!("{} {} {}", d(), k(1), k(7));
    if N == 1 { const N: i64 = 99; println!("{}", N); }
    println!("{}", N);
}
