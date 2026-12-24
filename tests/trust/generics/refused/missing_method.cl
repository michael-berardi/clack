// CL3007
trait A { fn f(&self) -> i64; } struct S; impl A for S {} fn main() { println!("{}", S.f()); }
