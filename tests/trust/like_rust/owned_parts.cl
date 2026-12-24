use std::collections::HashMap;
fn part(s: &str) -> &str { &s[1..3] }
fn main() {
    let mut src = String::from("abcdef");
    let a = part(&src).to_owned(); let b: String = part(&src).into(); let c = String::from(part(&src)); let d = src.split('c').next().map(|s| s.to_owned()); let e: Vec<String> = src.split('c').map(str::to_owned).collect(); let f = src.split('c').next().map(ToOwned::to_owned);
    let g: Option<String> = src.split('c').last().map(String::from); let h = { let p = part(&src); let q = p.clone(); q.to_string() };
    let mut m: HashMap<String, usize> = HashMap::new(); m.insert(part(&src).to_owned(), 1); let k = m.keys().next().cloned(); m.clear(); m.insert("__".into(), 2);
    src.clear(); src.push_str("zzzzzz");
    println!("{} {} {} {:?} {:?} {:?} {:?} {} {:?} {}", a, b, c, d, e, f, g, h, k, m.len());
}
