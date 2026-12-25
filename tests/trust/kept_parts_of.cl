// The same (kept_parts.cl) through generic functions, `dyn`, boxes, options, tuples, arrays, maps, closures and iterators.
use std::collections::HashMap;
trait P { fn p(&self) -> &str; fn o(&self) -> Option<&str> { Some(self.p()) } fn r(&self) -> Result<&str, i32> { Ok(self.p()) } }
impl P for String { fn p(&self) -> &str { &self[0..5] } }
impl P for Vec<String> { fn p(&self) -> &str { &self[0][0..5] } }
impl P for Option<String> { fn p(&self) -> &str { match self { Some(s) => &s[0..5], None => "none" } } }
impl P for (String, i32) { fn p(&self) -> &str { &self.0[0..5] } }
impl P for [String; 2] { fn p(&self) -> &str { &self[1][0..5] } }
struct S { t: String, v: Vec<String> }
impl P for S { fn p(&self) -> &str { &self.t[0..5] } }
impl<T: P> P for Box<T> { fn p(&self) -> &str { (**self).p() } }
fn text() -> String { format!("hello {}", "there, you with a long name") }
fn gen<T: P>(t: &T) -> String { t.p() }
fn dy(t: &dyn P) -> String { t.p() }
fn im(t: &impl P) -> String { let x: String = t.p(); x }
fn opt(s: &String) -> String { s.o().unwrap() }
fn res(s: &String) -> String { match s.r() { Ok(x) => x, Err(_) => "e" } }
fn q(s: &String) -> Option<String> { let x: String = s.o()?; Some(x) }
fn path(s: &String) -> String { P::p(s) }
fn path2(s: &String) -> String { <String as P>::p(s) }
fn main() {
    let mut s = text(); let mut v = vec![text(), text()]; let mut o = Some(text()); let mut t = (text(), 1); let mut a = [text(), text()];
    let mut k = S { t: text(), v: vec![text()] }; let mut b: Box<dyn P> = Box::new(text()); let mut bs = Box::new(text()); let mut m: HashMap<String, String> = HashMap::new(); m.insert("a".to_string(), text());
    let mut out: Vec<String> = Vec::new();
    let x: String = v.p(); out.push(x); let x: String = o.p(); out.push(x); let x: String = t.p(); out.push(x); let x: String = a.p(); out.push(x); let x: String = k.p(); out.push(x);
    let x: String = b.p(); out.push(x); let x: String = bs.p(); out.push(x); let x: String = v[1].p(); out.push(x); let x: String = k.v[0].p(); out.push(x);
    let x: String = m["a"].p(); out.push(x); let x: String = m.get("a").unwrap().p(); out.push(x); let x: String = o.as_ref().unwrap().p(); out.push(x);
    out.push(gen(&s)); out.push(gen(&v)); out.push(dy(&s)); out.push(im(&s)); out.push(opt(&s)); out.push(res(&s)); out.push(q(&s).unwrap()); out.push(path(&s)); out.push(path2(&s));
    let f = |z: &String| -> String { z.p() }; out.push(f(&s)); let c: Vec<String> = v.iter().map(|z| -> String { z.p() }).collect(); out.push(c[0].clone());
    let x: String = s.p().trim(); out.push(x); let x: String = s.trim().p(); out.push(x); let x: String = s.p().trim_ascii(); out.push(x); let x: String = s.strip_prefix("h").unwrap(); out.push(x);
    let x: String = s.split_once(' ').unwrap().0; out.push(x); let (x, y): (String, String) = (s.p(), v.p()); out.push(x); out.push(y); let mut w = [s.trim_ascii_end(), "b"]; let x: String = w[0]; out.push(x);
    let x: String = s.lines().next().unwrap(); out.push(x); let x: String = s.split(' ').last().unwrap(); out.push(x); let x: String = s.trim_start_matches('h'); out.push(x); let x: String = s.get(1..4).unwrap(); out.push(x);
    let x: &str = s.p(); let y: String = x; out.push(y); let mut z = String::new(); z += s.p(); out.push(z); let x: String = s.as_str(); out.push(x); let x: String = &s; out.push(x); let x: String = unsafe { s.p() }; out.push(x); let x: String = loop { break s.p(); }; out.push(x);
    s = String::new(); v.clear(); o = None; t = (String::new(), 0); a = [String::new(), String::new()]; k = S { t: String::new(), v: Vec::new() }; b = Box::new(String::from("XXXXXXXX")); bs = Box::new(String::from("YYYYYYYYY")); m.clear();
    let mut fill: Vec<String> = Vec::new(); for i in 0..60 { fill.push(format!("ZZZZZ{}ZZZZZZZZZZZZZZZZZZZZZZZZZZZZ", i)); }
    for (i, x) in out.iter().enumerate() { println!("{} {}", i, x); }
}
