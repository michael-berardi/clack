// CL3003
trait A { fn f(&self) -> i64; } struct S; fn g<T: A>(t: T) -> i64 { t.f() } fn main() { println!("{}", g(S)); }
