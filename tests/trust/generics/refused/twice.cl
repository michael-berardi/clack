// CL3002
trait A { fn f(&self) -> i64; } struct S; impl A for S { fn f(&self) -> i64 { 1 } } impl A for S { fn f(&self) -> i64 { 2 } } fn main() { println!("{}", S.f()); }
