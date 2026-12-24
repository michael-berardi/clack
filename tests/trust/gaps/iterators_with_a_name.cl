use std::collections::HashMap;
trait Z { fn z(&self) -> i64 { 1 } }
struct P { n: i64 }
impl Z for P {}
fn pair(l: &str) -> Option<(String, i32)> { let mut p = l.split(' '); Some((p.next()?.to_string(), p.next()?.parse().ok()?)) }
fn main() {
    let t = String::from("a b\nc d\n\nbody\nmore");
    let mut it = t.lines(); println!("{:?} {:?}", it.next(), it.next()); println!("{:?}", it.collect::<Vec<_>>());
    println!("{:?} {:?}", pair("x 1"), pair("y"));
    let mut lines = t.lines(); let mut heads = Vec::new();
    for l in lines.by_ref() { if l.is_empty() { break; } heads.push(l.to_string()); }
    println!("{:?} {}", heads, lines.collect::<Vec<_>>().join("|"));
    let v = vec![P { n: 1 }, P { n: 2 }, P { n: 3 }];
    let mut big = v.iter().filter(|p| p.n > 1); println!("{:?} {:?}", big.next().map(|p| p.n), big.next().map(|p| p.z())); println!("{}", big.next().is_none());
    let words = t.split_whitespace(); let up: Vec<String> = words.map(|w| w.to_uppercase()).collect(); println!("{:?}", up);
    let mut parts = "k=v=w".splitn(2, '='); if let (Some(k), Some(v)) = (parts.next(), parts.next()) { println!("{k} {v}"); }
    let mut kv = "a=1;b=2".split(';').map(|p| { let mut q = p.split('='); (q.next().unwrap(), q.next().unwrap()) });
    let first = kv.next(); let m: HashMap<&str, &str> = kv.collect(); println!("{:?} {:?}", first, m);
    let mut w = "one two three".split(' ').peekable(); while let Some(x) = w.next() { print!("{x}{}", if w.peek().is_some() { "," } else { "\n" }); }
    let mut c = "ab".chars(); println!("{:?} {}", c.next(), c.as_str());
}
