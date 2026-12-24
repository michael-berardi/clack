// CL3003
trait A { fn f(&self) -> i64; } struct S; impl A for S { fn f(&self) -> String { "a".to_string() } } fn main() { println!("{}", S.f()); }
