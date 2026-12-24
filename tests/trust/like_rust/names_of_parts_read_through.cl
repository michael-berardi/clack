// `*u` of a `&&str` is the part itself, on every way through the function.
fn a(o: &Option<String>) -> &str { let t = o.as_deref().unwrap(); let u = &t; *u }
fn b<'a>(o: &'a Option<String>, z: &'a str) -> &'a str { [o.as_deref().unwrap()].iter().fold(z, |_, x| *x) }
fn c(o: &str) -> &str { let t = move || &o[1..]; let r = t(); let k = &r; *k }
fn d(o: &str) -> &str { let t = || o.trim(); let r = t(); let k = &r; if o.len() > 1 { *k } else { o } }
fn main() {
    let o = Some(format!("{} text long enough for the heap", 1)); let s = o.clone().unwrap();
    println!("{} {} {} {}", a(&o), b(&o, "z"), c(&s), d(&s));
    let l = vec!["x", "yy", "zzz"]; let long = { let t = l.iter().max().unwrap(); let k = &t; **k }; drop(l); println!("{}", long);
}
