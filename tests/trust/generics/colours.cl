use std::fmt::{self, Debug, Display};
use std::marker::PhantomData;
use std::str::FromStr;
#[derive(Debug, Clone, PartialEq)]
struct Rgb { r: i64, g: i64 }
#[derive(Debug, PartialEq)]
struct BadRgb;
impl FromStr for Rgb { type Err = BadRgb; fn from_str(s: &str) -> Result<Self, Self::Err> { if s == "red" { Ok(Rgb { r: 255, g: 0 }) } else { Err(BadRgb) } } }
struct Meters<T> { v: f64, kind: PhantomData<T> }
struct Tag;
impl<T> Meters<T> { fn new(v: f64) -> Self { Meters { v, kind: PhantomData } } }
#[derive(Debug, Clone, Default, PartialEq)]
struct Wrapper<T> { inner: T, tags: Vec<String> }
impl<T: Clone> Wrapper<T> { fn with(inner: T) -> Self { Self { inner, tags: vec![] } } fn tag(mut self, t: &str) -> Self { self.tags.push(t.to_string()); self } fn get(&self) -> &T { &self.inner } fn get_mut(&mut self) -> &mut T { &mut self.inner } }
impl<T: Display> Display for Wrapper<T> { fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result { write!(f, "W[{}", self.inner)?; for t in &self.tags { write!(f, " {}", t)?; } write!(f, "]") } }
impl<T> From<T> for Wrapper<T> { fn from(t: T) -> Self { Wrapper { inner: t, tags: Vec::new() } } }
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
enum Mode { #[default] Off, On }
fn dbg_all<T>(v: &[T]) -> String where T: Debug { let mut s = String::new(); for x in v { s += &format!("{:?};", x); } s }
fn largest<'a, T>(v: &'a [T]) -> Option<&'a T> where T: PartialOrd { if v.is_empty() { return None; } let mut b = &v[0]; for x in v { if x > b { b = x; } } Some(b) }
fn parse_or<T: FromStr>(s: &str, d: T) -> T { match s.parse::<T>() { Ok(v) => v, Err(_) => d } }
struct Stack<T> { v: Vec<T> }
impl<T> Stack<T> { fn new() -> Self { Self { v: vec![] } } fn push(&mut self, t: T) -> &mut Self { self.v.push(t); self } fn peek(&self) -> Option<&T> { self.v.last() } fn into_vec(self) -> Vec<T> { self.v } fn len(&self) -> usize { self.v.len() } }
impl<T: Clone> Stack<T> { fn dup(&mut self) { let t = self.v[self.v.len() - 1].clone(); self.v.push(t); } }
enum Msg<T> { Put(T), Take { n: i64, to: T }, Stop }
fn handle<T: Display>(m: Msg<T>) -> String { match m { Msg::Put(t) => format!("put {}", t), Msg::Take { n, to } => format!("take {} {}", n, to), Msg::Stop => "stop".to_string() } }
type Res<T> = Result<T, String>;
fn half(n: i64) -> Res<i64> { if n % 2 == 0 { Ok(n / 2) } else { Err(format!("odd {}", n)) } }
fn quarter(n: i64) -> Res<i64> { half(half(n)?) }
fn main() {
    println!("{:?} {:?}", "red".parse::<Rgb>(), Rgb::from_str("x")); let r: Result<Rgb, BadRgb> = "red".parse(); println!("{}", r.is_ok());
    let m: Meters<Tag> = Meters::new(2.5); println!("{}", m.v);
    let w = Wrapper::with(5).tag("a").tag("b"); println!("{} {:?}", w, w); let mut w2 = w.clone(); *w2.get_mut() += 4; println!("{} {}", w2.get(), w == w2);
    let d: Wrapper<String> = Default::default(); println!("{:?} {:?}", d, Mode::default()); let f: Wrapper<i64> = 9.into(); println!("{}", f);
    println!("{} {}", dbg_all(&["a", "b"]), dbg_all(&[Mode::On, Mode::Off]));
    println!("{:?} {:?}", largest(&[3, 9, 2]), largest(&vec!["b".to_string(), "c".to_string()])); println!("{} {}", parse_or("12", 1), parse_or("zz", 1));
    let mut s = Stack::new(); s.push("x".to_string()).push("y".to_string()); s.dup(); println!("{:?} {}", s.peek(), s.len()); println!("{:?}", s.into_vec());
    println!("{} {} {}", handle(Msg::Put(3)), handle(Msg::Take { n: 1, to: "me" }), handle::<i64>(Msg::Stop));
    println!("{:?} {:?} {:?}", quarter(12), quarter(6), quarter(3));
}
