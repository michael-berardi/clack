// CL3007
enum E { A { a: i64, b: i64 } } fn main() { let e = E::A { a: 1 }; match e { E::A { a, b } => println!("{} {}", a, b) } }
