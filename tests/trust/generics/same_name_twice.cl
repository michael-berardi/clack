struct A { s: String } struct B { s: String, k: i64 }
impl A { fn name(&self) -> &str { &self.s } } impl B { fn name(&self) -> &str { &self.s } fn bump(&mut self) -> &mut i64 { self.k += 1; &mut self.k } }
enum E { X(A), Y(B) }
impl E { fn name(&self) -> &str { match self { E::X(a) => a.name(), E::Y(b) => b.name() } }
  fn text(&self) -> &String { match self { E::X(a) => &a.s, E::Y(b) => &b.s } } }
fn pick<'a>(o: &'a Option<String>, d: &'a str) -> &'a str { match o { Some(s) => s, None => d } }
fn main() { let e = E::X(A { s: "q".to_string() }); println!("{} {}", e.name(), e.text()); println!("{}", pick(&Some("z".to_string()), "d")); }
