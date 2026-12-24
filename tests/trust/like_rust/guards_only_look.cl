// A guard only looks at what its pattern names: when it says no, nothing has been moved or dropped.
mod gu1 {
struct D(i32); impl Drop for D { fn drop(&mut self) { println!("drop {}", self.0); } } fn f(o: Option<D>) -> i32 { match o { Some(d) if d.0 > 5 => { println!("big"); d.0 } Some(d) if d.0 == 4 => return 44, Some(d) => { println!("small {}", d.0); let e = d; e.0 } None => 0 } } pub fn main() { for i in 3..8 { println!("= {}", f(Some(D(i)))); } println!("{}", f(None)); }
}
mod gu2 {
fn f(o: Option<String>) -> String { match o { Some(s) if s.to_uppercase().starts_with("AB") => s + "!", Some(s) if s.is_empty() || format!("{}{}", s, s).len() > 6 => format!("<{}>", s), Some(s) => s, None => "-".into() } } pub fn main() { println!("{} {} {} {} {}", f(Some("abc".into())), f(Some("".into())), f(Some("long".into())), f(Some("x".into())), f(None)); }
}
mod gu3 {
enum M { Put { k: String, v: Vec<String> }, Del(String), Two(Box<M>, String) } fn f(m: M) -> String { match m { M::Put { k, v } if v.is_empty() => format!("e{}", k), M::Put { k, v } if k.len() == v.len() => v.concat() + &k, M::Put { v, .. } => v.join("+"), M::Del(k) if k == "a" => k, M::Two(m, s) if s.len() > 1 => f(*m) + &s, M::Two(m, _) => f(*m), M::Del(k) => k + "?" } } pub fn main() { let s = |x: &str| x.to_string(); println!("{} {} {}", f(M::Put { k: s("k"), v: vec![] }), f(M::Put { k: s("k"), v: vec![s("v")] }), f(M::Put { k: s("k"), v: vec![s("v"), s("w")] })); println!("{} {} {}", f(M::Del(s("a"))), f(M::Del(s("b"))), f(M::Two(Box::new(M::Del(s("z"))), s("yy")))); println!("{}", f(M::Two(Box::new(M::Del(s("z"))), s("y")))); }
}
mod gu4 {
pub fn main() { let mut v = vec![Some("a".to_string()), None, Some("bb".to_string())]; let mut o = vec![]; while let Some(x) = v.pop() { match x { Some(s) if o.len() > 0 => o.push(s), Some(s) if s.len() > 5 => println!("{}", s), t => { println!("{:?}", t); o.push(t.unwrap_or_default()); } } } println!("{:?}", o); let r: Result<Vec<i32>, String> = Ok(vec![1, 2]); let n = match r { Ok(v) if v.len() > 5 => v, Ok(mut v) => { v.push(3); v } Err(e) if e.is_empty() => vec![], Err(e) => vec![e.len() as i32] }; println!("{:?}", n); }
}
mod gu5 {
struct D(&'static str); impl Drop for D { fn drop(&mut self) { println!("drop {}", self.0); } } fn mk(s: &'static str) -> (D, Option<D>) { (D(s), Some(D("in"))) } pub fn main() { match mk("a") { (d, Some(e)) if d.0 == e.0 => println!("same"), (d, None) if d.0 == "x" => println!("x"), (d, Some(e)) if d.0 == "a" => println!("a {}", e.0), (_, e) => println!("rest {}", e.is_some()) } println!("--"); match mk("b") { (d, Some(e)) if d.0 == "a" => println!("{}", e.0), (_, e) => println!("rest {}", e.is_some()) } println!("--"); match mk("c").1 { Some(e) if e.0 == "q" => println!("q"), w => println!("{}", w.is_some()) } }
}
mod gg5 {
struct D(i32); impl Drop for D { fn drop(&mut self) { println!("drop {}", self.0); } } pub fn main() { let c; { let d = D(1); c = move || d.0; } println!("{}", c()); let o = Some(D(3)); if let Some(ref d) = o { println!("ref {}", d.0); } match o { Some(d) if d.0 > 5 => println!("big"), Some(d) => println!("small {}", d.0), None => {} } println!("after match"); let t = (D(4), D(5)); let (a, _) = t; println!("a {}", a.0); }
}
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
fn main() { gu1::main(); gu2::main(); gu3::main(); gu4::main(); gu5::main(); gg5::main(); }
