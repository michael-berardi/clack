// What a match, an `if` or a block over a `&` gives under a name is a reference, also once the names inside it have ended.
#[derive(Debug)] struct P { a: i64, s: String }
#[derive(Debug)] struct Q { x: P, y: P, o: Option<String> }
fn main() {
    let q = Q { x: P { a: 1, s: String::from("x") }, y: P { a: 2, s: String::from("y") }, o: None };
    let a = { let n = match &q.x { k => k }; 'l: { if q.x.a > 5 { break 'l n; } n } };
    let b = if q.x.a > 5 { &q.y } else { let n = match &q.x { k => k }; n };
    let c = loop { let n = match &q.y { k => k }; if q.x.a > 5 { break &q.x; } break n; };
    let d = { let n = match &q.x { k => k }; &n.s };
    let r = &q.y;
    let e = match &q.o { Some(s) => s, None => match r { P { s, .. } => s } };
    let f = match q.x.a { 5 => &q.y.s, _ => { let n = match &q.o { Some(s) => s, None => &q.x.s }; n } };
    println!("{:?} {:?} {:?} {} {} {}", a, b, c, d, e, f);
}
