fn twice<F: Fn() -> usize + Clone>(f: F) -> usize { let g = f.clone(); g() + f() }
fn all<F: FnMut(i64) -> i64 + Clone>(f: F) -> Vec<i64> { let mut a = f.clone(); let mut b = f; vec![a(1), a(1), b(1)] }
fn both<F: Fn(i64) -> i64 + Copy>(f: F) -> i64 { let g = f; f(1) + g(2) }
struct Hold<F> { f: F }
impl<F: Fn(i64) -> i64 + Clone> Hold<F> { fn more(&self) -> Hold<F> { Hold { f: self.f.clone() } } fn go(&self) -> i64 { (self.f)(5) } }
#[derive(Clone)] struct Opt<F: Clone> { f: F, n: i64 }
fn main() {
    let s = "abc".to_string(); let t = vec!["x".to_string()];
    println!("{}", twice(|| s.len())); println!("{}", twice(move || t.len()));
    let mut n = 0; println!("{:?}", all(move |x| { n += x; n })); println!("{}", n);
    let k = 4; println!("{}", both(|x| x * k));
    let h = Hold { f: move |x| x + k }; let i = h.more(); println!("{} {}", h.go(), i.go());
    let o = Opt { f: |x: i64| x + 1, n: 2 }; let p = o.clone(); println!("{} {}", (p.f)(p.n), (o.f)(o.n));
}
