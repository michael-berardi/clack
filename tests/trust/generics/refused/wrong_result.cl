// CL3003
struct W<T> { v: T } fn main() { let w: W<String> = W { v: 3 }; println!("{}", w.v); }
