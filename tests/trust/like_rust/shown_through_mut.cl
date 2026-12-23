// Text only looks at what it shows, also through a `&mut` that is there twice.
struct P { n: i64, l: Vec<i64> }
fn f(s: &mut String) { println!("{s} {}", s); s.push('b'); println!("{s} {} {s:>5}", s.len()); }
fn g(k: &mut i64) { println!("{} {k}", *k + 1); println!("{} {}", k, k); *k += 1; let t = format!("{}{k}", k); println!("{t}"); assert!(*k > 0, "{k} {k}"); }
fn h(p: &mut P) { println!("{} {} {:?} {:?}", p.n, p.n, p.l, p.l); p.l.push(2); println!("{:?}", p.l); }
fn main() {
    let mut p = "a".to_string(); f(&mut p); println!("{p}");
    let mut k = 1; g(&mut k); println!("{k}");
    let mut q = P { n: 1, l: vec![1] }; h(&mut q); println!("{:?}", q.l);
    let mut l = vec![1, 2]; for x in l.iter_mut() { println!("{} {}", x, x); *x += 1; } println!("{:?}", l);
}
