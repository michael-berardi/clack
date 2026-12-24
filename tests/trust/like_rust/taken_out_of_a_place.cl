use std::mem;
struct S { a: Option<String>, v: Vec<i64> }
fn main() {
    let mut s = S { a: Some("x".to_string()), v: vec![1, 2] };
    let t = s.a.take();
    println!("{:?} {:?}", t, s.a);
    let v = mem::take(&mut s.v);
    println!("{} {}", v.len(), s.v.len());
    let old = mem::replace(&mut s.a, Some("y".to_string()));
    println!("{:?} {:?}", old, s.a);
    let mut p = vec![9]; mem::swap(&mut p, &mut s.v);
    println!("{} {}", p.len(), s.v.len());
}
