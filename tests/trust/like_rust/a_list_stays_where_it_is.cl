const W: usize = 2;
fn g(v: &Vec<String>) -> &[String] { println!("g"); &v[..] }
fn n(k: usize) -> usize { println!("n"); k }
fn own() -> Vec<String> { println!("own"); vec!["x".into(), "y".into(), "z".into()] }
struct F { l: Vec<String> }
fn f(v: &Vec<String>, s: &F) {
    let a: Vec<&String> = v.iter().rev().take(W).collect(); let b: Vec<&String> = v.iter().rev().take(n(2)).collect(); let c: Vec<&String> = g(v).iter().rev().skip(n(1)).collect();
    let d: Vec<&str> = s.l.iter().rev().map(|x| x.as_str()).take(n(1)).collect(); let e: Vec<&String> = g(&s.l).iter().step_by(n(2)).collect(); let h: Vec<String> = own().iter().rev().take(n(2)).cloned().collect(); let i: Vec<String> = own().into_iter().rev().skip(n(1)).collect();
    println!("{:?} {:?} {:?} {:?} {:?} {:?} {:?}", a, b, c, d, e, h, i);
    for (i, r) in g(v).iter().rev().take(W).enumerate() { println!("{} {}", i, r); }
}
fn main() { f(&vec!["a".into(), "b".into(), "c".into()], &F { l: vec!["k".into(), "l".into(), "m".into()] }); }
