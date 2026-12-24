struct D { n: i64 }
impl Drop for D { fn drop(&mut self) { println!("drop {}", self.n); } }
struct B { d: D, n: i64 }
impl B {
    fn more(mut self) -> B { self.n += 1; self }
    fn same(self) -> B { self }
    fn part(self) -> i64 { self.n }
    fn re(mut self) -> D { self.d.n = 9; self.d }
    fn end(mut self) { self.d.n = 77; self.n = 3; }
    fn maybe(mut self, yes: bool) -> Option<B> { if yes { self.d.n += 1; Some(self) } else { None } }
}
#[derive(Clone, Debug)] struct Cfg { name: String, tags: Vec<String> }
impl Cfg { fn name(mut self, n: &str) -> Self { self.name = n.to_string(); self } fn tag(mut self, t: impl Into<String>) -> Self { self.tags.push(t.into()); self } fn done(mut self) -> Vec<String> { self.tags.sort(); self.tags } }
#[derive(Clone, Copy, Debug)] struct V { x: i32 }
impl V { fn up(mut self) -> V { self.x += 1; self } }
trait Step { fn step(self) -> Self; }
impl Step for V { fn step(mut self) -> Self { self.x *= 2; self } }
impl Step for i32 { fn step(mut self) -> i32 { self += 5; self } }
fn main() {
    let b = B { d: D { n: 0 }, n: 0 }.more(); println!("{}", b.n);
    let c = b.same().more(); println!("{}", c.part());
    println!("{}", B { d: D { n: 5 }, n: 0 }.re().n);
    B { d: D { n: 6 }, n: 0 }.end();
    println!("{:?} {}", B { d: D { n: 1 }, n: 0 }.maybe(true).map(|b| b.d.n), B { d: D { n: 2 }, n: 0 }.maybe(false).is_none());
    let base = Cfg { name: "a".into(), tags: vec![] }; let two = base.clone().name("b").tag("z").tag(String::from("y")); println!("{:?} {:?} {:?}", base, two, two.clone().done());
    let v = V { x: 1 }; let w = v.up().up(); println!("{:?} {:?} {:?} {}", v, w, w.step(), 3.step());
    let mut hold = vec![V { x: 3 }]; let q = hold[0].up(); hold[0] = q.up(); println!("{:?}", hold);
}
