struct Key { n: String }
impl From<&str> for Key { fn from(s: &str) -> Key { Key { n: s.to_string() } } }
impl From<i32> for Key { fn from(s: i32) -> Key { Key { n: format!("{}", s) } } }
fn a(x: impl Into<String>) -> String { let s: String = x.into(); s + "!" }
fn b<K: Into<Key>>(k: K) -> usize { k.into().n.len() }
struct Msg { t: String, tag: Option<String> }
impl Msg { fn new(t: impl Into<String>) -> Self { Self { t: t.into(), tag: None } } fn tag(mut self, t: impl Into<String>) -> Self { self.tag = Some(t.into()); self } }
fn c<T>(m: impl Into<String>) -> Result<T, String> { Err(m.into()) }
fn main() { println!("{} {}", a("x"), a("y".to_string())); println!("{} {}", b("abc"), b(12)); let m = Msg::new("t").tag("u".to_string()); println!("{} {:?}", m.t, m.tag); let r: Result<i64, String> = c("bad"); println!("{:?}", r); println!("{:?}", c::<i64>(format!("{}", 3))); }
