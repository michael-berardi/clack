#[derive(Debug, Clone)]
struct Pt { a: String, b: i64 }
struct Holder { m: Map<String, Pt>, seen: Vec<String> }
impl Holder {
    fn note(&mut self) { for (k, p) in self.m.iter() { self.seen.push(format!("{}={}", k, p.a)); } }
    fn first(&self) -> Option<String> { for (k, _) in &self.m { return Some(k.clone()); } None }
}
fn fill(n: i64) -> Map<String, Pt> {
    let mut m: Map<String, Pt> = Map::new();
    for i in 0..n { m.insert(format!("key number {}", i), Pt { a: format!("a value with a text of its own {}", i), b: i }); }
    m
}
fn total(m: &Map<String, Pt>) -> i64 { let mut t = 0; for (_, p) in m { t += p.b; } t }
fn main() {
    let mut m = fill(40);
    let mut keep: Vec<String> = Vec::new();
    let mut parts: Vec<Pt> = Vec::new();
    for (k, p) in &m { if p.b % 7 == 0 { keep.push(k.clone()); parts.push(p.clone()); } }
    for e in m.iter() { if e.1.b == 3 { keep.push(e.0.clone()); } if e.1.b == 5 { break; } }
    for (k, p) in m.iter() { for (j, q) in m.iter() { if p.b + 1 == q.b && q.b < 4 { keep.push(format!("{} then {}", k, j)); } } }
    m.remove(&keep[1]);
    println!("{:?}", keep);
    println!("{:?}", parts);
    println!("{} {}", m.len(), total(&m));
    let mut n: Map<String, i64> = Map::new();
    for (k, p) in &m { *n.entry(p.a.clone()).or_insert(0) += k.len() as i64; }
    let mut sum = 0;
    for (k, c) in &n { sum += *c + k.len() as i64; }
    println!("{}", sum);
    let mut h = Holder { m: m, seen: Vec::new() };
    h.note();
    println!("{} {} {:?}", h.seen.len(), h.seen[38], h.first());
    for (k, p) in h.m { if p.b > 37 { println!("{} {}", k, p.a); } }
}
