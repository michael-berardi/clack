use std::fmt;
use std::fmt::Display;
#[derive(Debug, Clone, Copy, PartialEq, Default)]
struct V2 { x: f64, y: f64 }
impl std::ops::Add for V2 { type Output = V2; fn add(self, o: V2) -> V2 { V2 { x: self.x + o.x, y: self.y + o.y } } }
impl std::ops::Mul<f64> for V2 { type Output = V2; fn mul(self, k: f64) -> V2 { V2 { x: self.x * k, y: self.y * k } } }
impl std::ops::Mul<V2> for f64 { type Output = V2; fn mul(self, v: V2) -> V2 { v * self } }
impl std::ops::Neg for V2 { type Output = V2; fn neg(self) -> V2 { V2 { x: -self.x, y: -self.y } } }
impl std::ops::AddAssign for V2 { fn add_assign(&mut self, o: V2) { self.x += o.x; self.y += o.y; } }
impl Display for V2 { fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result { write!(f, "<{:.1},{:.1}>", self.x, self.y) } }
#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord)]
enum Level { Low, Mid(i64), High { n: i64 } }
#[derive(Debug, Clone, PartialEq, Eq, PartialOrd, Ord)]
struct Ver { major: i64, minor: i64, tag: String }
trait Describe { fn describe(&self) -> String; }
impl<T: Display> Describe for T { fn describe(&self) -> String { format!("[{}]", self) } }
trait Named { const NAME: &'static str; fn id() -> i64; }
struct A; struct B;
impl Named for A { const NAME: &'static str = "a"; fn id() -> i64 { 1 } }
impl Named for B { const NAME: &'static str = "b"; fn id() -> i64 { 2 } }
fn tell<T: Named>() -> String { format!("{}{}", T::NAME, T::id()) }
trait Base { fn base(&self) -> i64; }
trait Derived: Base { fn more(&self) -> i64 { self.base() * 2 } }
impl Base for V2 { fn base(&self) -> i64 { 21 } }
impl Derived for V2 {}
fn use_it<T: Derived>(t: &T) -> i64 { t.more() + t.base() }
fn sum<T: std::ops::Add<Output = T> + Default + Copy>(v: &[T]) -> T { let mut s = T::default(); for x in v { s = s + *x; } s }
fn main() {
    let a = V2 { x: 1.0, y: 2.0 }; let mut b = a + a * 2.0; b += -a; let c = 2.0 * b;
    println!("{} {} {}", a, b, c); println!("{:?}", a == b);
    println!("{} {}", 5.describe(), "s".describe()); println!("{}", a.describe());
    println!("{} {}", tell::<A>(), tell::<B>()); println!("{}", use_it(&a));
    println!("{} {} {}", sum(&[1, 2, 3]), sum(&[0.5, 0.25]), sum(&[a, b]));
    println!("{} {} {}", Level::Low < Level::Mid(0), Level::Mid(3) < Level::Mid(2), Level::High { n: 1 } > Level::Mid(9));
    let v1 = Ver { major: 1, minor: 2, tag: "a".to_string() }; let v2 = Ver { major: 1, minor: 2, tag: "b".to_string() };
    println!("{} {:?} {:?}", v1 < v2, v1.cmp(&v2), v2.partial_cmp(&v1));
    let m = if v1 > v2 { v1 } else { v2 }; println!("{:?}", m);
    println!("{:>10}|{:<8}|{}", "ab", "cd", 4);
}
