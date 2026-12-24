struct A { s: String, t: String }
impl A {
    fn text(&self, a: bool) -> &String { if a { &self.s } else { &self.t } }
    fn one(&self) -> &String { match self { A { s, .. } => s } }
    fn on(&self, k: i32) -> &String { let x = &self.s; match k { 0 => x, _ => { let y = &self.t; y } } }
    fn part(&self, k: i32) -> &str { let x = self.s.as_str(); match k { 0 => x, 1 => &x[1..], _ => { let y = self.t.trim(); y } } }
    fn best(&self) -> &String { let mut b = &self.s; for _ in 0..2 { b = if b.len() < self.t.len() { &self.t } else { b }; } b }
}
fn longer<'a>(a: &'a String, b: &'a String) -> &'a String { if a.len() > b.len() { a } else { b } }
fn main() {
    let e = A { s: "qrs".to_string(), t: " ttabcdefghijklmnopqrstuvwxyz ".to_string() };
    println!("{} {} {} {}", e.text(true), e.text(false), e.on(0), e.on(1)); println!("{} {} {}", e.one(), e.best(), longer(&e.s, &e.t));
    println!("{} {} {}", e.part(0), e.part(1), e.part(2));
    let kept: Vec<&String> = vec![e.text(true), e.on(1), longer(e.one(), e.best())]; println!("{kept:?}");
    let x: &String = if kept.len() > 2 { e.one() } else { &e.t }; let y: &String = match e.s.len() { 3 => &e.s, _ => &e.t }; println!("{x} {y}");
}
