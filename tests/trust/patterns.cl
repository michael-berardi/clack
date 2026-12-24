struct P { a: i64, b: i64, s: String }
struct T(i64, String);
enum E { A(Option<(i64,i64)>), B { x: i64, y: i64 }, C(i64, i64, i64), D }
enum Col { R, G, B }
fn mk(a: i64) -> P { P { a, b: a + 1, s: String::from("s") } }
fn sp(P { a, b: x, .. }: P, (c, d): (i64, i64)) -> i64 { a + x + c + d }
fn nest(e: E) -> i64 {
    match e {
        E::A(Some((1 | 2, y))) => y,
        E::A(Some(_)) | E::A(None) => -1,
        E::B { x: n @ 1..=9, .. } => n,
        E::B { x, y } => x + y,
        E::C(first, .., last) => first * 10 + last,
        E::D => 0,
    }
}
fn sl(v: &Vec<i64>) -> String {
    match v.as_slice() {
        [] => String::from("empty"),
        [one] => format!("one {}", one),
        [first, second] if *first > *second => format!("down {} {}", first, second),
        [first, .., last] => format!("{}..{}", first, last),
    }
}
fn rest(v: &[i64]) -> i64 { match v { [_, tail @ ..] => 1 + rest(tail), [] => 0 } }
fn text(v: &Vec<String>) -> String { match &v[..] { [a, mid @ .., z] => format!("{}{}{}", a, mid.len(), z), _ => String::from("?") } }
fn col(c: Col, o: Option<Col>) -> i64 { match (c, o) { (Col::R | Col::G, None) => 1, (Col::B, _) => 2, (_, Some(Col::R)) => 3, (_, Some(Col::G | Col::B)) | (_, None) => 4 } }
fn main() {
    // a {:?} of a type first used where a function is written a second time
    let (k0, k1) = (vec![], 1);
    for v in [k0, vec![k1]] { print!("{} ", v.len()); }
    let shown = (3, 4);
    println!("{:?}", shown);
    let p = mk(1);
    let P { a, b: x, .. } = p;
    println!("{} {} {}", a, x, sp(mk(2), (1, 2)));
    match mk(4) { P { a: 4, s, .. } => println!("four {}", s), P { .. } => println!("no") }
    let T(n, name) = T(7, String::from("seven"));
    println!("{} {}", n, name);
    println!("{} {} {} {} {} {}", nest(E::A(Some((2, 5)))), nest(E::A(Some((3, 5)))), nest(E::B { x: 3, y: 4 }), nest(E::B { x: 30, y: 4 }), nest(E::C(1, 2, 3)), nest(E::D));
    for v in [vec![], vec![1], vec![2, 1], vec![1, 2], vec![5, 6, 7]] { print!("{}; ", sl(&v)); }
    println!("{} {}", rest(&[1, 2, 3]), text(&vec![String::from("a"), String::from("b"), String::from("c")]));
    println!("{} {} {}", col(Col::R, None), col(Col::G, Some(Col::R)), col(Col::R, Some(Col::B)));
    let o = Some(String::from("abcd"));
    match o { Some(n) if n.len() > 9 => println!("big {}", n), Some(n) => println!("{}", n), None => {} }
    let q = Some(String::from("keep"));
    println!("{} {} {}", matches!(q, Some(ref s) if s.len() > 3), matches!(q, None), q.unwrap());
    println!("{} {}", matches!(Col::B, Col::R | Col::G), matches!(5, 1..=3 | 5));
    match 5 { n @ 1..=9 => println!("at {}", n), _ => println!("no") }
    match Some(3) { x @ Some(_) => println!("{:?}", x), None => {} }
    let mut s = Some(String::from("a"));
    match s { Some(ref mut t) => t.push_str("b"), None => {} }
    if let Some(ref mut t) = s { t.push_str("c"); }
    match s { Some(ref t) => println!("{}", t), None => {} }
    println!("{:?}", s);
    let mut pair = (1, 2);
    match pair { (ref mut a, _) => *a += 5 }
    let mut arr = vec![1, 2, 3];
    match arr.as_mut_slice() { [first, .., last] => { *first += 10; *last += 20; } _ => {} }
    let ref r = 5;
    println!("{:?} {:?} {}", pair, arr, r);
    let v = vec![1, 2];
    for &x in &v { print!("{} ", x); }
    let ps = vec![mk(1), mk(2)];
    for P { a, b, .. } in &ps { print!("{}{} ", a, b); }
    let w = vec![(1, (2, 3))];
    for &(a, (b, c)) in w.iter() { print!("{}{}{}", a, b, c); }
    println!("");
    let Some((h, i)) = Some((1, 2)) else { return; };
    let (Ok(k) | Err(k)) = Err::<i64, i64>(3) else { return; };
    println!("{} {} {}", h, i, k);
    or_names();
    plain_consts();
}

enum Q { X(i64), Y(i64), Z }
fn deep(o: Option<(Q, i64)>) -> i64 {
    match o { Some((Q::X(n) | Q::Y(n), k @ (1 | 2))) if n > k => n + k, Some((Q::X(n) | Q::Y(n), _)) => -n, Some((Q::Z, _)) | None => 0 }
}
fn or_names() { println!("{} {} {} {}", deep(Some((Q::X(5), 1))), deep(Some((Q::Y(7), 3))), deep(Some((Q::Z, 1))), deep(None)); }
const WORDS: &[&str] = &["a", "b"];
static PAIRS: [(i64, &str); 2] = [(1, "one"), (2, "two")];
const NOTHING: Option<i64> = None;
const NESTED: (u8, (bool, char)) = (1, (false, 'z'));
fn plain_consts() { println!("{} {} {:?} {} {}", WORDS[1], PAIRS[1].1, NOTHING, NESTED.0, (NESTED.1).1); }
