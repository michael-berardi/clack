use std::sync::Mutex; #[derive(Debug, PartialEq)] struct P { x: i64, n: String } struct R { p: Option<P>, v: Option<Vec<i64>>, i: Option<i64> } fn main() { let _m = Mutex::new(1); let r = R { p: Some(P { x: 1, n: "a".to_string() }), v: Some(vec![1, 2]), i: Some(4) }; let l = vec![P { x: 1, n: "a".to_string() }, P { x: 2, n: "b".to_string() }]; let k = vec![vec![1, 2]]; let c = vec![4, 5];
 assert_eq!(l.first(), r.p.as_ref()); assert_ne!(l.last(), r.p.as_ref()); assert_eq!(k.iter().map(|x| x).next(), r.v.as_ref()); assert_eq!(c.first(), r.i.as_ref()); println!("{} {} {}", l.first() == r.p.as_ref(), c.last() != r.i.as_ref(), l.iter().find(|p| p.x == 9) == r.p.as_ref()); println!("{:?}", r.p); more(); }
struct A { id: String }
struct Q { a: Option<String> }
#[allow(dead_code)]
fn more() {
    let q = Q { a: Some("a".to_string()) }; let g = Some(A { id: "a".to_string() });
    println!("{} {}", g.as_ref().map(|a| &a.id) == q.a.as_ref(), q.a.as_ref() == g.as_ref().map(|a| &a.id));
    assert_eq!(g.as_ref().map(|a| &a.id), q.a.as_ref());
}
