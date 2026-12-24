use std::collections::HashMap;
#[derive(Debug, Clone, Default, PartialEq, PartialOrd, Eq, Ord, Hash)]
struct R { a: Option<String>, b: Option<Option<String>>, c: Vec<Option<String>> }
fn find(v: &[&str], k: &str) -> Option<String> { for x in v { if x.starts_with(k) { return Some(x.to_string()); } } None }
fn len(o: Option<&str>) -> usize { o.map(|s| s.len()).unwrap_or(99) }
static LAST: Option<&str> = Some("st");
fn main() {
    println!("{}", std::mem::size_of::<Option<String>>());
    let e: Option<String> = Some(String::new()); let n: Option<String> = None;
    println!("{:?} {:?} {} {} {}", e, n, e.is_some(), e == n, e.is_some() as i64 + n.is_none() as i64);
    println!("{:?} {:?}", e.cmp(&n), n.partial_cmp(&e));
    let bytes: Vec<u8> = Vec::new(); let u = String::from_utf8(bytes).ok(); println!("{:?} {}", u, u.is_some());
    let u2 = std::str::from_utf8(&[]).ok().map(|s| s.to_string()); println!("{:?}", u2);
    let mut o = Some(String::from("abc")); if let Some(s) = &mut o { *s = String::new(); } println!("{:?}", o);
    if let Some(s) = o.as_mut() { s.push('x'); } println!("{:?} {:?}", o.take(), o); 
    let mut r = Some(String::from("q")); let old = r.replace(String::new()); println!("{:?} {:?}", old, r);
    let t = std::mem::take(r.as_mut().unwrap()); println!("{:?} {:?}", t, r);
    println!("{:?} {:?} {} {}", find(&["ab", "cd"], "c"), find(&["ab"], "z"), len(e.as_deref()), len(n.as_deref()));
    println!("{:?} {:?}", o.get_or_insert_with(|| String::new()), LAST);
    let x = R { a: Some("a".into()), b: Some(None), c: vec![None, Some(String::new()), Some("z".into())] }; let y = x.clone();
    println!("{:?} {} {}", x, x == y, x > R::default());
    let mut m: HashMap<String, Option<String>> = HashMap::new(); m.insert("k".into(), None); m.insert("l".into(), Some(String::new()));
    println!("{:?} {:?} {:?}", m.get("k"), m.get("l"), m.get("m"));
    let v: Option<Vec<String>> = vec![Some("a".to_string()), Some(String::new())].into_iter().collect(); println!("{:?}", v);
    match x.b { Some(Some(s)) => println!("ss {}", s), Some(None) => println!("sn"), None => println!("n") }
    let mut st = vec![String::new()]; println!("{:?} {:?}", st.pop(), st.pop());
    let (tx, rx) = std::sync::mpsc::channel::<String>(); tx.send(String::new()).unwrap(); drop(tx); println!("{:?} {:?}", rx.recv().ok(), rx.recv().ok());
    println!("{:?} {:?}", std::env::var("NOT_THERE_X").ok(), " a ".trim().split(' ').next().map(String::from));
    let w = e.or(Some("w".into())).filter(|s| s.is_empty()).unwrap_or("none".into()); println!("{:?}", w);
    let z = n.xor(Some(String::new())); println!("{:?} {:?}", z, z.iter().count());
    let mut it = "a\n\nb".lines(); while let Some(l) = it.next() { print!("[{}]", l); } println!();
}
