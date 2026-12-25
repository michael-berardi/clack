type Op = fn(i64, i64) -> i64;
fn one() -> i64 { 1 }
fn add(a: i64, b: i64) -> i64 { a + b }
fn id<T>(t: T) -> T { t }
static F: fn() -> i64 = one;
const G: Op = add;
mod m { pub static H: fn() -> i64 = super::one; pub fn f() -> i64 { H() + 1 } }
use m::H as h;
fn main() {
    println!("{} {} {} {} {}", F(), G(2, 3), m::H(), m::f(), h());
    println!("{} {}", (F)(), id(F()));
    let all: Vec<i64> = [1, 2].iter().map(|x| G(*x, F())).collect();
    println!("{all:?}");
}
