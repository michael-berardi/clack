// CL3004
enum E<T> { A(T), B } fn main() { let e: E<i64> = E::B; match e { E::A(n) => println!("{}", n) } }
