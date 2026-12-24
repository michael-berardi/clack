// A text that is a part in one branch and a whole one in another: a view in both.
mod o1 {
fn get(s: &String) -> &str { let t = match s.as_str() { "" => return "e", x if x.starts_with('#') => &x[1..], x => x }; t.trim() } pub fn main() { println!("{} {} {}", get(&"#a ".to_string()), get(&"b".to_string()), get(&String::new())); }
}
mod q2 {
pub fn main() { let o = Some((1, 2)); let q = match &o { Some(v) => Some({ let (a, _) = v; let r: &i32 = a; r }), None => None }; println!("{:?}", q); }
}
mod q3 {
pub fn main() { let o = Some((1, 2)); let q = match &o { Some(v) => Some({ let (a, _): &(i32, i32) = v; let r: &i32 = a; r }), None => None }; println!("{:?}", q); }
}
mod q5 {
pub fn main() { let o = Some((1, 2)); let p = &o; let q = p.as_ref().map(|(a, _)| a); println!("{:?}", q); }
}
mod q6 {
fn f(o: &Option<(i32, String)>) -> Option<&i32> { o.as_ref().map(|(a, _)| a) } fn g(o: &Option<(i32, String)>) -> Option<(&String, &i32)> { o.as_ref().map(|(a, b)| (b, a)) } pub fn main() { let o = Some((1, "x".to_string())); println!("{:?} {:?}", f(&o), g(&o)); }
}
mod u61 {
fn get(s: &String) -> usize { let w = if s.len() > 9 { s.as_str() } else { &s[1..] }; w.len() } pub fn main() { println!("{}", get(&"#a ".to_string())); }
}
mod u62 {
fn get(s: &String) -> usize { let u = s.as_str(); let t = if u.len() > 9 { u } else { &u[1..] }; t.len() } pub fn main() { println!("{}", get(&"#a ".to_string())); }
}
mod u63 {
fn get(s: &String) -> usize { let w = if s.len() > 9 { s } else { s.trim() }; w.len() } pub fn main() { println!("{}", get(&"#a ".to_string())); }
}
mod u64 {
fn get(s: &String, o: Option<&str>) -> String { let w = match o { Some(x) => x, None => s.as_str() }; let v = o.unwrap_or(s.as_str()); let y = o.map_or(s.as_str(), |x| &x[1..]); format!("{}{}{}", w, v, y) } pub fn main() { println!("{} {}", get(&"#a ".to_string(), None), get(&"b".to_string(), Some("xyz"))); }
}
mod u65 {
fn get(s: &String) -> String { let mut w = s.as_str(); if w.len() > 2 { w = &w[1..]; } while let Some(x) = w.strip_prefix('a') { w = x; } let mut k = s.as_str(); loop { if k.is_empty() { break; } k = &k[1..]; } format!("{}|{}", w, k) } pub fn main() { println!("{}", get(&"#aab ".to_string())); }
}
mod u66 {
fn get(s: &String, c: u8) -> Option<&str> { let o = match c { 0 => Some(s.as_str()), 1 => Some(&s[1..]), 2 => Some("lit"), _ => None }; let p = if c > 1 { Some(s) } else { None }; println!("{:?} {:?}", o, p); o } pub fn main() { let s = "abc".to_string(); for c in 0..4 { println!("{:?}", get(&s, c)); } println!("{}", (if s.len() > 5 { s.as_str() } else { &s[1..] }).len()); let t = (if s.len() > 5 { &s } else { "x" }, 1); println!("{:?}", t); }
}
mod u67 {
struct A { n: String, o: Option<String> } impl A { fn label(&self) -> &str { let base = if let Some(o) = &self.o { o } else { &self.n }; let cut = match base.rfind('/') { Some(i) => &base[i + 1..], None => base }; if cut.is_empty() { &self.n } else { cut } } } pub fn main() { for (n, o) in [("a/b", None), ("a", Some("x/yz")), ("q", Some("x/"))] { println!("{}", A { n: n.into(), o: o.map(String::from) }.label()); } }
}
mod u68 {
pub fn main() { let v = vec!["ab".to_string(), "c".to_string()]; let mut best = v[0].as_str(); for x in &v { best = if x.len() < best.len() { x } else { best }; } let l: Vec<&str> = v.iter().map(|x| if x.len() > 1 { &x[1..] } else { x.as_str() }).collect(); let m: Vec<&str> = v.iter().map(|x| if x.len() > 1 { x.as_str() } else { "one" }).collect(); println!("{} {:?} {:?}", best, l, m); let n = v.get(5).map_or("none", |s| s.as_str()); let q = v.first().map(|s| match s.find('b') { Some(i) => &s[..i], None => s }).unwrap_or("-"); println!("{} {}", n, q); }
}
mod ls1 {
fn get(v: &Vec<i32>, c: bool) -> usize { let w = if c { v } else { &v[1..] }; w.len() } pub fn main() { println!("{}", get(&vec![1, 2, 3], true)); }
}
mod ls2 {
fn get(v: &Vec<i32>, c: bool) -> i32 { let w = if c { v.as_slice() } else { &v[1..] }; let x = match c { true => &v[..], false => &v[1..2] }; w[0] + x[0] } pub fn main() { let v = vec![1, 2, 3]; println!("{} {}", get(&v, true), get(&v, false)); }
}
mod ls3 {
fn get(v: &[String], c: u8) -> &[String] { let w = match c { 0 => v, 1 => &v[1..], 2 => &[], _ => { let (a, b) = v.split_at(1); if a.is_empty() { a } else { b } } }; println!("{}", w.len()); w } pub fn main() { let v = vec!["a".to_string(), "b".to_string(), "c".to_string()]; for c in 0..4 { println!("{:?}", get(&v, c)); } }
}
mod ls4 {
struct S { v: Vec<u8> } impl S { fn body(&self, skip: bool) -> &[u8] { let d = if skip { &self.v[2..] } else { &self.v }; let e = if d.len() > 1 { &d[..1] } else { d }; e } } pub fn main() { let s = S { v: vec![1, 2, 3, 4] }; println!("{:?} {:?}", s.body(true), s.body(false)); let (h, t) = s.v.split_at(2); let l = if h[0] > 3 { h } else { t }; println!("{:?}", l); let mut r = &s.v[..]; while r.len() > 1 { r = &r[1..]; } println!("{:?}", r); }
}
mod ls5 {
fn pick<'a>(a: &'a [i32], b: &'a [i32]) -> &'a [i32] { if a.len() > b.len() { a } else { b } } pub fn main() { let v = vec![1, 2, 3]; let o = v.get(1..).map(|s| if s.len() > 5 { &s[..1] } else { s }).unwrap_or(&[]); println!("{:?} {:?}", o, pick(&v[..1], &v[1..])); let d = v.first().map_or(&v[..0], |_| &v[2..]); println!("{:?}", d); }
}
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
fn main() { o1::main(); q2::main(); q3::main(); q5::main(); q6::main(); u61::main(); u62::main(); u63::main(); u64::main(); u65::main(); u66::main(); u67::main(); u68::main(); ls1::main(); ls2::main(); ls3::main(); ls4::main(); ls5::main(); }
