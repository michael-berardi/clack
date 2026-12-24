// CL4003
struct D(i64); impl Drop for D { fn drop(&mut self) {} } fn main() { let a = D(1); let b = a; println!("{} {}", a.0, b.0); }
