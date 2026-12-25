use std::sync::atomic::{AtomicUsize, Ordering};
struct N { name: &'static str, n: &'static AtomicUsize }
static A: AtomicUsize = AtomicUsize::new(7);
fn st() -> &'static AtomicUsize { &A }
fn run<F: FnOnce() + Send + 'static>(f: F) { std::thread::spawn(f).join().unwrap(); }
fn main() {
    let list = vec![N { name: "a", n: &A }, N { name: "b", n: st() }];
    for x in &list { let (name, n) = (x.name, x.n); run(move || println!("{} {}", name, n.fetch_add(1, Ordering::SeqCst))); }
    let mut v = Vec::new(); v.push(st()); v.push(&A);
    for x in &list { v.push(x.n); }
    let one = Some(st());
    run(move || println!("{} {}", v.len(), v[3].load(Ordering::SeqCst)));
    run(move || println!("{}", one.unwrap().load(Ordering::SeqCst)));
    let mut m = st(); if list.len() > 5 { m = &A; }
    run(move || println!("{}", m.load(Ordering::SeqCst)));
}
