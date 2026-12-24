// A name for a reference is that reference: it is given back as one, and never the address of a copy of a function that has ended.
struct P { a: i64, s: String }
struct Q { x: P, y: P, o: Option<String>, v: Vec<i64> }
fn first(v: &Vec<String>) -> &String { let b = &v[0]; b }
fn longest(v: &Vec<String>) -> &String { let mut b = &v[0]; for s in v { if s.len() > b.len() { b = s; } } b }
fn largest(v: &Vec<i64>) -> &i64 { let mut b = &v[0]; for n in v { let k = n; if *k > *b { b = k; } } b }
fn renamed(q: &Q) -> &String { match &q.o { Some(s) => { let b = s; return b; } None => {} } &q.x.s }
fn number(o: &Option<i64>) -> &i64 { match o { Some(n) => { let k = n; k } None => panic!("none") } }
fn either(q: &Q) -> &String { let b = if q.x.a > 5 { &q.x.s } else { match &q.o { Some(s) => s, None => &q.y.s } }; b }
fn left(q: &Q) -> &String { let b = 'a: { if q.x.a > 5 { break 'a &q.x.s; } match &q.o { Some(s) => s, None => &q.y.s } }; b }
fn looped(q: &Q) -> &String { let b = loop { if let Some(s) = &q.o { break s; } break &q.x.s; }; let c = b; c }
fn found(q: &Q) -> &i64 { let b = 'a: { for n in &q.v { if *n == 2 { break 'a n; } } &q.y.a }; b }
fn whichever((Ok(n) | Err(n)): Result<i64, i64>) -> i64 { n }
fn main() {
    let v = vec![String::from("a"), String::from("long"), String::from("bcd")];
    println!("{} {} {}", first(&v), longest(&v), largest(&vec![4, 7, 3]));
    let q = Q { x: P { a: 1, s: String::from("x") }, y: P { a: 2, s: String::from("y") }, o: Some(String::from("o")), v: vec![1, 2] };
    let some = Some(4);
    println!("{} {} {} {} {} {}", renamed(&q), number(&some), either(&q), left(&q), looped(&q), found(&q));
    let (Ok(a) | Err(a)) = Err::<i64, i64>(3);
    let Some(mut b) = some else { return; };
    b += a;
    println!("{} {}", b, whichever(Ok(1)) + whichever(Err(2)));
}
