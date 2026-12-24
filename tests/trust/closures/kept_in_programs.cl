use std::thread;
#[derive(Debug, Clone, PartialEq)]
enum Ev { Key(char), Resize { w: u16, h: u16 }, Quit }
#[derive(Debug, Clone, Default)]
struct Cfg { name: Option<String>, port: Option<u16>, tags: Vec<String> }
trait Plugin { fn name(&self) -> String; fn on(&mut self, e: &Ev) -> bool; }
struct FnPlugin<F: FnMut(&Ev) -> bool> { n: String, f: F }
impl<F: FnMut(&Ev) -> bool> Plugin for FnPlugin<F> { fn name(&self) -> String { self.n.clone() } fn on(&mut self, e: &Ev) -> bool { (self.f)(e) } }
fn plugin(n: &str, f: impl FnMut(&Ev) -> bool + 'static) -> Box<dyn Plugin> { Box::new(FnPlugin { n: n.to_string(), f }) }
fn dispatch(ps: &mut Vec<Box<dyn Plugin>>, e: Ev) -> usize { let mut c = 0; for p in ps.iter_mut() { if p.on(&e) { c += 1; } } c }
fn cut(s: &str) -> Option<(String, String)> { let i = s.find('=')?; Some((s[..i].to_string(), s[i + 1..].to_string())) }
fn parse(line: &str) -> Result<(String, i64), String> {
    let (k, v) = cut(line).ok_or_else(|| format!("no = in {:?}", line))?;
    let n = v.trim().parse::<i64>().map_err(|e| format!("{}: {}", k, e))?;
    Ok((k.trim().to_string(), n))
}
fn load(text: &str) -> Result<Map<String, i64>, String> { let mut m = Map::new(); for l in text.lines().filter(|l| !l.trim().is_empty()) { let (k, v) = parse(l)?; m.insert(k, v); } Ok(m) }
fn group<T: Clone, K: Fn(&T) -> String>(v: &[T], key: K) -> Vec<(String, Vec<T>)> {
    let mut out: Vec<(String, Vec<T>)> = Vec::new();
    for x in v { let k = key(x); if let Some(i) = out.iter().position(|(n, _)| *n == k) { out[i].1.push(x.clone()); } else { out.push((k, vec![x.clone()])); } }
    out
}
struct Matcher { rules: Vec<(String, Box<dyn Fn(&str) -> Option<usize> + Send + Sync>)> }
impl Matcher {
    fn new() -> Self { Self { rules: Vec::new() } }
    fn rule(mut self, n: &str, f: impl Fn(&str) -> Option<usize> + Send + Sync + 'static) -> Self { self.rules.push((n.to_string(), Box::new(f))); self }
    fn first(&self, s: &str) -> Option<(&str, usize)> { self.rules.iter().find_map(|(n, f)| f(s).map(|i| (n.as_str(), i))) }
}
fn main() {
    let mut keys = 0;
    let mut ps = vec![plugin("keys", move |e| { if let Ev::Key(_) = e { keys += 1; } keys > 1 }), plugin("quit", |e| *e == Ev::Quit)];
    println!("{} {} {}", dispatch(&mut ps, Ev::Key('a')), dispatch(&mut ps, Ev::Key('b')), dispatch(&mut ps, Ev::Quit));
    println!("{}", ps.iter().map(|p| p.name()).collect::<Vec<_>>().join("/"));
    println!("{:?} {:?} {:?}", parse("a = 4"), parse("b"), parse("c=x"));
    println!("{:?}", load("a=1\n\nb=2\n").map(|m| m.len())); println!("{:?}", load("a=1\nzz").map(|m| m.len()));
    println!("{:?}", group(&["apple", "ant", "bee"], |s| s[..1].to_string()));
    let m = Matcher::new().rule("dot", |s| s.find('.')).rule("len", |s| if s.len() > 3 { Some(s.len()) } else { None });
    println!("{:?} {:?} {:?}", m.first("a.b"), m.first("abcd"), m.first("ab"));
    let c = Cfg { name: Some("x".into()), port: None, ..Default::default() };
    println!("{} {}", c.name.as_deref().unwrap_or("none"), c.port.map(|p| p.to_string()).unwrap_or_else(|| "default".to_string()));
    let evs = vec![Ev::Resize { w: 3, h: 4 }, Ev::Key('q'), Ev::Quit];
    println!("{:?}", evs.iter().filter_map(|e| match e { Ev::Resize { w, h } => Some(*w as u32 * *h as u32), _ => None }).sum::<u32>());
    let chunks: Vec<Vec<i64>> = vec![vec![1, 2], vec![3], vec![]];
    let handles: Vec<thread::JoinHandle<i64>> = chunks.into_iter().map(|c| thread::spawn(move || c.iter().sum::<i64>())).collect();
    println!("{:?}", handles.into_iter().map(|h| h.join().unwrap()).collect::<Vec<_>>());
}
