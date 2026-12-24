// CL4003
fn dup<T>(a: T) -> (T, T) { (a, a) } fn main() { let p = dup(1); println!("{}", p.0); }
