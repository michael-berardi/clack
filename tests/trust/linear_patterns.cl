// Patterns, labels, `break value`, `let`-`else`, chains and closures that use each linear value exactly once.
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
struct Named {
    s: Option<S>,
    name: String,
}
enum E {
    Has(S),
    Both { a: S, b: S },
    No,
    Never,
}
fn one(h: i64) -> S { S { h: h } }
fn close(s: S) {
    println!("closed {}", s.h);
    drop(s);
}
fn structs() {
    let W { s, n } = W { s: one(1), n: 7 };
    println!("{}", n);
    close(s);
    let Two { a: x, b: y } = Two { a: one(2), b: one(3) };
    close(y);
    close(x);
    let S { h } = one(4);
    println!("taken apart {}", h);
    match Some((one(5), W { s: one(6), n: 1 })) {
        Some((a, W { s, .. })) => { close(a); close(s); }
        None => {}
    }
}
fn cases(e: E) {
    match e {
        E::Has(s) => close(s),
        E::Both { a, b } => { close(b); close(a); }
        E::No | E::Never => println!("nothing"),
    }
}
fn at() {
    let o = Some(one(10));
    match o { all @ Some(_) => close(all.unwrap()), None => {} }
}
fn guards(want: i64) {
    let o = Some(one(20));
    match o {
        Some(s) if s.h == want => { println!("wanted"); close(s); }
        Some(s) => close(s),
        None => {}
    }
    let p = one(21);
    match p { s if s.h > want => close(s), s => { println!("other"); close(s); } }
    let q = Some(one(22));
    println!("{} {}", matches!(q, Some(_)), matches!(q, Some(ref s) if s.h > 100));
    match q { Some(s) => close(s), None => {} }
}
fn seen(w: &Named) {
    match &w.s { Some(s) => println!("sees {} {}", w.name, s.h), None => println!("sees none") }
    if let Some(s) = &w.s { println!("again {}", s.h); }
}
fn fields() {
    let w = Named { s: Some(one(30)), name: String::from("w") };
    seen(&w);
    match w.s { Some(s) => close(s), None => {} }
}
fn labels(c: bool) {
    let s = 'a: loop {
        loop { if c { break 'a one(40); } break; }
        break one(41);
    };
    close(s);
    let t = 'b: { if c { break 'b one(42); } one(43) };
    close(t);
    'out: for i in 0..3 {
        let u = one(50 + i);
        for j in 0..3 {
            if j == i { close(u); continue 'out; }
            if j > 5 { close(u); break 'out; }
        }
        close(u);
    }
}
fn otherwise(o: Option<S>) -> i64 {
    let Some(s) = o else { println!("no value"); return 0; };
    let h = s.h;
    close(s);
    h
}
fn made(c: bool) -> Option<S> { if c { Some(one(61)) } else { None } }
fn chain(c: bool, d: bool) {
    if c && let Some(a) = made(d) { close(a); } else { println!("not both"); }
}
fn chain_first(c: bool) {
    let mut v = vec![one(70), one(71)];
    while c && let Some(s) = v.pop() { close(s); }
    drop(v);
}
fn closures() {
    let s = one(80);
    let look = || s.h + 1;
    println!("{} {}", look(), look());
    close(s);
    let t = one(81);
    let done = move || close(t);
    done();
    Some(one(82)).map(|x| close(x));
    vec![one(83), one(84)].into_iter().for_each(|x| close(x));
    let hs: Vec<i64> = vec![one(85)].into_iter().map(|x| { let h = x.h; close(x); h }).collect();
    println!("{:?}", hs);
    let v = vec![one(86), one(87)];
    println!("{}", v.iter().map(|x| x.h).sum::<i64>());
    for x in v { close(x); }
}
fn main() {
    structs();
    cases(E::Has(one(7)));
    cases(E::Both { a: one(8), b: one(9) });
    cases(E::No);
    cases(E::Never);
    at();
    guards(20);
    guards(1);
    guards(30);
    fields();
    labels(true);
    labels(false);
    println!("{}", otherwise(Some(one(60))));
    println!("{}", otherwise(None));
    chain(true, true);
    chain(true, false);
    chain(false, true);
    chain_first(true);
    closures();
}
