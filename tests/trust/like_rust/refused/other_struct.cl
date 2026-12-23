// CL6001
struct C { a: i64, b: i64 } struct D { a: i64, b: i64 } fn main() { let d = D { a: 1, b: 2 }; let c = C { a: 1, ..d }; println!("{}", c.b); }
