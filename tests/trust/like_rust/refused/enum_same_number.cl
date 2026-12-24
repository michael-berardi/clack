// CL3002
#[derive(Clone, Copy)] enum E { A = 1, B = 1 } fn main() { println!("{}", E::A as i32 + E::B as i32); }
