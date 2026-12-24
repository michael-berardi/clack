trait Named { const N: i32; const S: &'static [i32]; fn all(&self) -> &'static [i32] { Self::S } fn n(&self) -> i32 { Self::N } }
struct A; struct B;
impl Named for A { const N: i32 = 3; const S: &'static [i32] = &[1, 2]; }
impl Named for B { const N: i32 = 4; const S: &'static [i32] = &[3]; }
fn main() { println!("{:?} {:?} {} {}", A.all(), B.all(), A.n(), B.n()); }
