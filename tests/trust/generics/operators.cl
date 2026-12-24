use std::fmt::{self, Display, Debug};
use std::ops::{Add, Mul, Neg, Sub, Index, IndexMut, AddAssign};
trait Shape { const SIDES: i64; const NAME: &'static str = "shape"; fn area(&self) -> f64; fn describe(&self) -> String { format!("{} {} {:.1}", Self::NAME, Self::SIDES, self.area()) } }
struct Sq(f64); struct Tri { b: f64, h: f64 }
impl Shape for Sq { const SIDES: i64 = 4; const NAME: &'static str = "sq"; fn area(&self) -> f64 { self.0 * self.0 } }
impl Shape for Tri { const SIDES: i64 = 3; fn area(&self) -> f64 { self.b * self.h / 2.0 } }
fn show(s: &impl Shape) -> String { s.describe() }
fn total<A: Shape, B>(a: &A, b: &B) -> f64 where B: Shape + ?Sized { a.area() + b.area() }
fn sides<T: Shape>() -> i64 { T::SIDES }
fn text(x: impl Display + Clone) -> String { format!("<{}>", x.clone()) }
#[derive(Debug, Clone, Copy, PartialEq, PartialOrd, Default)]
struct V2 { x: f64, y: f64 }
impl Add for V2 { type Output = V2; fn add(self, o: V2) -> V2 { V2 { x: self.x + o.x, y: self.y + o.y } } }
impl Sub for V2 { type Output = Self; fn sub(self, o: Self) -> Self { V2 { x: self.x - o.x, y: self.y - o.y } } }
impl Mul<f64> for V2 { type Output = V2; fn mul(self, k: f64) -> V2 { V2 { x: self.x * k, y: self.y * k } } }
impl Neg for V2 { type Output = V2; fn neg(self) -> V2 { V2 { x: -self.x, y: -self.y } } }
impl AddAssign for V2 { fn add_assign(&mut self, o: V2) { self.x += o.x; self.y += o.y; } }
fn sum<T: Add<Output = T> + Copy + Default>(v: &[T]) -> T { let mut s = T::default(); for x in v { s = s + *x; } s }
struct Grid<T> { w: usize, d: Vec<T> }
impl<T> Index<(usize, usize)> for Grid<T> { type Output = T; fn index(&self, p: (usize, usize)) -> &T { &self.d[p.1 * self.w + p.0] } }
impl<T> IndexMut<(usize, usize)> for Grid<T> { fn index_mut(&mut self, p: (usize, usize)) -> &mut T { &mut self.d[p.1 * self.w + p.0] } }
fn main() {
    println!("{} | {}", show(&Sq(2.0)), show(&Tri { b: 3.0, h: 2.0 })); println!("{} {} {}", total(&Sq(1.0), &Tri { b: 2.0, h: 2.0 }), sides::<Sq>(), sides::<Tri>()); println!("{} {}", text(4), text("a".to_string()));
    let a = V2 { x: 1.0, y: 2.0 }; let mut b = a + a * 3.0 - -a; b += a; println!("{:?} {:?}", b, sum(&[a, b])); println!("{}", sum(&[1, 2, 3]));
    let mut g = Grid { w: 2, d: vec![0; 4] }; g[(1, 1)] = 7; g[(0, 1)] += 2; println!("{} {} {:?}", g[(1, 1)], g[(0, 1)], g.d);
}
