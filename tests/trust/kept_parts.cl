// A method of a text or a list that gives a part of it, where a value of its own is asked for: a copy is made there, as for a function
// and a method of a struct. Up to 0.8.0 the part itself was kept, and read after the text was gone.
trait Part { fn part(&self) -> &str; fn maybe(&self) -> Option<&str>; fn whole(&self) -> &String; }
impl Part for String {
    fn part(&self) -> &str { &self[0..5] }
    fn maybe(&self) -> Option<&str> { Some(&self[0..5]) }
    fn whole(&self) -> &String { self }
}
trait Tail { fn tail(&self) -> &[u8]; fn firstof(&self) -> &String; }
impl Tail for Vec<u8> { fn tail(&self) -> &[u8] { &self[1..] } fn firstof(&self) -> &String { panic!("no") } }
trait Head { fn head(&self) -> &String; }
impl Head for Vec<String> { fn head(&self) -> &String { &self[0] } }
struct Held { text: String }
enum Kind { One(String) }
fn keep(text: String) -> String { text }
fn given(s: &String) -> String { s.part() }
fn early(s: &String, now: bool) -> String { if now { return s.trim_ascii(); } s.trim_matches('h') }
fn text() -> String { format!("hello {}", "there, you with a long name") }
fn main() {
    let mut s = text(); let mut list = vec![text(), text()];
    let a: String = s.part(); let b = keep(s.part()); let c = Held { text: s.trim_ascii() };
    let mut d: Vec<String> = Vec::new(); d.push(s.part()); d.insert(0, s.trim_matches('h'));
    let e: String = if s.is_empty() { "x" } else { s.part() };
    let f: String = match s.len() { 0 => "none", _ => s.trim_ascii() };
    let g = Kind::One(s.part()); let h: String = s.whole(); let i: String = list.head();
    let j = given(&s); let k = early(&s, true); let l = early(&s, false);
    let mut m = String::new(); m = s.part(); let n: (String, i32) = (s.part(), 1);
    let o: Vec<String> = vec![s.part(), s.trim_ascii()]; let p: String = { let q = 1; s.part() };
    let u = keep(text().trim_matches('h')); let w = keep(given(&s).trim_ascii());
    let r: Option<String> = Some(s.part()); let t: String = s.maybe().unwrap();
    s.clear(); s.push_str("ZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZ"); s = String::new(); list[0].clear(); list = Vec::new();
    let z = format!("{}{}", "ZZZZZ", "ZZZZZZZZZZZZZZZZZZZZZZZZZZZZ"); let z2 = format!("{}{}", "ZZZZZ", "ZZZZZ"); let z3 = format!("{}{}", "Z", "ZZZZ");
    println!("a {}\nb {}\nc {}\nd {:?}\ne {}\nf {}\nh {}\ni {}\nj {}\nk {}\nl {}\nm {}\nn {:?}\no {:?}\np {}\nr {:?}\nt {}\nu {}\nw {}", a, b, c.text, d, e, f, h, i, j, k, l, m, n, o, p, r, t, u, w);
    match g { Kind::One(x) => println!("g {}", x) }
}
