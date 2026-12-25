// What a pattern takes apart through a `&mut` is changed where it is, and a name through a `&` in a tuple is a reference into that.
struct P { a: i64, s: String, v: Vec<i64> }
struct Q { x: P, y: P, o: Option<String> }
struct R<'a> { s: &'a String, v: &'a Vec<i64> }
fn p(a: i64) -> P { P { a, s: format!("s{}", a), v: vec![a] } }
fn q() -> Q { Q { x: p(1), y: p(2), o: Some(String::from("o")) } }
fn tuple(t: &mut (String, i64)) { let (a, b) = t; a.push('1'); *b += 2; }
fn apart(P { a, s, .. }: &mut P, (t, _): &mut (String, i64)) { s.push('2'); *a += 3; t.push('3'); }
fn part(q: &mut Q) -> &mut String { let Q { x: P { s, .. }, .. } = q; s }
fn either<'a>(a: &'a Option<String>, b: &'a Option<String>) -> &'a String { match (a, b) { (Some(x), _) => x, (_, Some(y)) => y, _ => panic!("none") } }
fn either_mut<'a>(a: &'a mut Option<String>, b: &'a mut Option<String>) -> &'a mut String { match (a, b) { (Some(x), _) => x, (_, Some(y)) => y, _ => panic!("none") } }
fn parts<'a>(q: &'a Q) -> R<'a> { let Q { x: P { s, .. }, y: P { v, .. }, .. } = q; R { s, v } }
fn main() {
    let mut t = (String::from("t"), 1);
    { let (a, b) = &mut t; a.push('0'); *b += 1; }
    { let (ref mut a, _) = t; a.push('r'); }
    tuple(&mut t);
    let mut x = p(5);
    apart(&mut x, &mut t);
    println!("{:?} {} {}", t, x.a, x.s);
    let mut n = q();
    { let Q { x: P { s, v, .. }, y, .. } = &mut n; s.push('k'); v.push(4); y.a = 9; y.v.clear(); }
    part(&mut n).push('m');
    println!("{} {:?} {} {:?}", n.x.s, n.x.v, n.y.a, n.y.v);
    let r = parts(&n);
    println!("{} {:?}", r.s, r.v);
    let mut list = vec![(1, p(1)), (2, p(2))];
    for (i, P { s, v, .. }) in &mut list { *i += 1; s.push('f'); v.clear(); }
    for (i, one) in &list { print!("{} {} {:?}; ", i, one.s, one.v); }
    println!("");
    let (mut a, mut b) = (Some(String::from("a")), Some(1));
    match (&mut a, &mut b) { (Some(x), Some(y)) => { x.push('b'); *y += 1; } _ => {} }
    let (Some(l), Some(m)) = (&mut a, &mut b) else { return; };
    l.push('c'); *m += 1;
    println!("{:?} {:?}", a, b);
    let mut one = p(7);
    if let Some(P { s, .. }) = Some(&mut one) { s.push('z'); }
    println!("{}", one.s);
    println!("{}", either(&None, &Some(String::from("second"))));
    let (mut none, mut some) = (None, Some(String::from("b")));
    either_mut(&mut none, &mut some).push('x');
    println!("{:?}", some);
}
