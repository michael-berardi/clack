// CL3003
fn make<T: Default>() -> T { T::default() } fn main() { let x = make(); println!("a"); }
