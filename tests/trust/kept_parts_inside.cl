// The same (kept_parts.cl) for a `&str` in an option, a tuple, a list or a result, where one of `String` is kept.
fn o(s: &str) -> Option<&str> { s.strip_prefix("ab") }
fn t(s: &str) -> (&str, i32) { (&s[0..30], 7) }
fn v(s: &str) -> Vec<&str> { vec![&s[0..30], &s[1..31]] }
fn r(s: &str) -> Result<&str, i32> { Ok(&s[0..30]) }
struct K { a: Option<String>, v: Vec<String> }
fn made(n: usize) -> Option<String> { let t = "abcdefgh".repeat(n); let r = t.strip_prefix("ab"); r }
fn first() {
    let mut s = "abcdefgh".repeat(5);
    let a: Option<String> = s.strip_prefix("ab");
    let b: Option<String> = o(&s);
    let c: (String, i32) = t(&s);
    let d: Vec<String> = v(&s);
    let e: Result<String, i32> = r(&s);
    let f: Option<(String, String)> = s.split_once("d");
    let g: Option<String> = s.get(1..30);
    let h: (String, String) = s.split_at(20);
    let k = K { a: o(&s), v: v(&s) };
    let w: Vec<Option<String>> = vec![o(&s), s.get(2..30)];
    let mut x: Vec<String> = Vec::new(); x.extend(v(&s));
    let m = made(5);
    s.clear(); s = String::new();
    let z: Vec<String> = (0..50).map(|i| "Y".repeat(1 + i)).collect();
    println!("{:?}\n{:?}\n{:?}\n{:?}\n{:?}\n{:?}\n{:?}\n{:?}\n{:?} {:?}\n{:?}\n{:?}\n{:?}", a, b, c, d, e, f, g, h, k.a, k.v, w, x, m);
}

fn n(s: &str) -> Option<Vec<(&str, i32)>> { Some(vec![(&s[0..30], 1)]) }
trait Q { fn q(&self) -> Option<&str>; }
impl Q for String { fn q(&self) -> Option<&str> { self.get(0..30) } }
fn takes(x: Option<String>) -> String { x.unwrap_or_default() }
fn pick(s: &str, b: bool) -> Option<String> { if b { return o(s); } match b { true => None, false => o(s) } }
fn tail(k: usize) -> (String, usize) { let t = "xyz".repeat(k); let p = t.split_at(20); (p.0, p.1.len()) }
fn work(s: &str) -> usize { let a: Option<String> = o(s); let b: Vec<Option<String>> = vec![s.get(1..20)]; a.map(|x| x.len()).unwrap_or(0) + b.len() }
fn main() {
    first();
    let mut s = "abcdefgh".repeat(5);
    let c: Option<Vec<(String, i32)>> = n(&s);
    let d: Option<String> = s.q();
    let e = takes(s.q());
    let f = pick(&s, true); let g = pick(&s, false);
    let h: Option<String> = if s.len() > 3 { o(&s) } else { None };
    let i: Option<String> = loop { break s.get(2..30); };
    let cl = |x: &String| -> Option<String> { x.q() }; let j = cl(&s);
    let mut k: Option<String> = None; k = o(&s);
    let l: Box<Option<String>> = Box::new(o(&s));
    let q: [Option<String>; 2] = [o(&s), None];
    let t = tail(12);
    let u: Option<String> = s.lines().next(); let w: Option<String> = s.split('d').last();
    let mut mm: Vec<(String, String)> = Vec::new(); mm.push(s.split_once("de").unwrap());
    let same: Option<&str> = o("abliteral"); let y: Option<String> = same;
    s.clear(); s = String::new();
    let z: Vec<String> = (0..50).map(|i| "Y".repeat(1 + i)).collect();
    println!("{:?}\n{:?}\n{}\n{:?} {:?}\n{:?}\n{:?}\n{:?}\n{:?}\n{:?}\n{:?}\n{:?}\n{:?} {:?}\n{:?}\n{:?}", c, d, e, f, g, h, i, j, k, l, q, t, u, w, mm, y);
    let big = "abcdefgh".repeat(100); let mut n = 0; for _ in 0..200 { n += work(&big); } println!("{} {}", n, z.len());
}
