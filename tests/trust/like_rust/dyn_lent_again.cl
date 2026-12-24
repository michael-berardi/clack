// A `&mut dyn T` is lent once more, returned, kept in a struct and taken out of it.
trait T { fn n(&self) -> i32; fn up(&mut self); }
impl T for i32 { fn n(&self) -> i32 { *self } fn up(&mut self) { *self += 1; } }
struct Big { a: [i64; 4], s: String } impl T for Big { fn n(&self) -> i32 { self.s.len() as i32 } fn up(&mut self) { self.s.push('x'); } }
struct H<'a> { t: &'a mut dyn T, k: i32 }
impl<'a> H<'a> { fn new(t: &'a mut dyn T) -> Self { H { t, k: 1 } } fn go(&mut self) { one(self.t); self.t.up(); self.k += self.t.n(); } fn part(&mut self) -> &mut dyn T { self.t } fn see(&self) -> &dyn T { self.t } fn out(self) -> &'a mut dyn T { self.t } }
fn one(o: &mut dyn T) { o.up(); }
fn shared<'a>(o: &'a mut dyn T) -> &'a dyn T { o }
fn pick<'a>(a: &'a mut dyn T, b: &'a mut dyn T, first: bool) -> &'a mut dyn T { if first { a } else { b } }
fn all(l: &mut Vec<Box<dyn T>>) { for b in l.iter_mut() { one(b.as_mut()); one(&mut **b); } }
fn last<'a>(l: &'a mut Vec<Box<dyn T>>) -> Option<&'a mut Box<dyn T>> { l.last_mut() }
fn deep(o: &mut dyn T, n: i32) -> i32 { if n == 0 { return o.n(); } o.up(); deep(o, n - 1) }
fn main() {
    let (mut a, mut b) = (4i32, Big { a: [1; 4], s: String::from("ab") });
    { let mut h = H::new(&mut a); h.go(); h.part().up(); println!("{} {}", h.see().n(), h.k); let o = h.out(); o.up(); println!("{}", shared(o).n()); }
    { let p = pick(&mut a, &mut b, false); p.up(); one(p); println!("{}", p.n()); }
    println!("{} {} {}", a, b.s, b.a[3]); println!("{}", deep(&mut b, 5));
    let mut l: Vec<Box<dyn T>> = vec![Box::new(1i32), Box::new(Big { a: [0; 4], s: String::new() })]; all(&mut l); if let Some(x) = last(&mut l) { x.up(); } println!("{} {}", l[0].n(), l[1].n());
}
