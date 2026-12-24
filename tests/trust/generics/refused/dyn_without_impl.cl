// CL3003
trait A { fn f(&self) -> i64; } trait B: A { fn g(&self) -> i64; } struct S; impl B for S { fn g(&self) -> i64 { 1 } } fn main() { println!("{}", S.g()); }
