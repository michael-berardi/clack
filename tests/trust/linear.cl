// Every way here uses each linear value exactly once; test_linear.sh runs it and refuses the ways that do not.
#[linear]
struct S {
    h: i64,
}
struct W {
    s: S,
    n: i64,
}
struct Two {
    a: S,
    b: S,
}
enum E {
    Has(S),
    No,
}
fn one(h: i64) -> S { S { h: h } }
fn mk(h: i64) -> Result<S, String> { Ok(one(h)) }
fn close(s: S) {
    println!("closed {}", s.h);
    drop(s);
}
fn tried() -> Result<(), String> {
    let t = mk(1)?;
    close(t);
    let u = mk(2)?;
    close(u);
    Ok(())
}
fn matched() {
    match mk(3) { Ok(t) => close(t), Err(e) => println!("{}", e) }
    match mk(4) { Ok(t) => close(t), Err(_) => {} }
    let o = Some(one(5));
    match o { Some(t) => close(t), None => {} }
    if let Ok(t) = mk(6) { close(t); }
    let Ok(t) = mk(7) else { return; };
    close(t);
    let e = E::Has(one(8));
    match e { E::Has(x) => close(x), E::No => {} }
    let n: Option<S> = None;
    match n { Some(x) => close(x), None => {} }
}
fn parts(c: bool) {
    let (a, b) = (one(9), one(10));
    close(a);
    close(b);
    let p = (one(11), 1);
    let q = p.0;
    close(q);
    let w = W { s: one(12), n: 100 };
    println!("{}", w.s.h + w.n);
    close(w.s);
    let t = Two { a: one(13), b: one(14) };
    close(t.a);
    close(t.b);
    let x = if c { one(15) } else { one(16) };
    close(x);
}
fn lists() {
    let v = vec![one(17), one(18)];
    for x in &v { println!("seen {}", x.h); }
    println!("{} {}", v[0].h, v.len());
    for x in v { close(x); }
    let mut u = Vec::new();
    u.push(one(19));
    u.push(one(20));
    while let Some(x) = u.pop() { close(x); }
    drop(u);
    for i in 0..2 {
        let w = W { s: one(21 + i), n: 0 };
        close(w.s);
    }
}
fn main() {
    tried().unwrap();
    matched();
    parts(true);
    lists();
}
