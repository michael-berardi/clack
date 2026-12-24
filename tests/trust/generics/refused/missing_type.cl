// CL3007
trait A { type T; fn f(&self) -> Self::T; } struct S; impl A for S { fn f(&self) -> i64 { 1 } } fn main() { println!("{}", S.f()); }
