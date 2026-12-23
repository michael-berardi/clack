struct Meters(f64);
struct Pair(i64, String);
struct Marker;
impl Pair { fn new(n: i64) -> Self { Self(n, format!("n{}", n)) } fn both(&self) -> String { format!("{} {}", self.0, self.1) } }
fn far(m: &Meters) -> bool { m.0 > 10.0 }
fn main() {
    let mut p = Pair::new(4); p.0 += 1; p.1.push_str("!"); println!("{} {}", p.both(), far(&Meters(12.5)));
    let _m = Marker; let v = vec![Meters(1.0), Meters(2.5)]; let mut t = 0.0; for m in &v { t += m.0; } println!("{}", t);
}
