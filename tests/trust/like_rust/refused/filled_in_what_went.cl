// CL4003
struct D(i32); impl Drop for D { fn drop(&mut self) { println!("d{}", self.0); } } impl D { fn eat(self) {} } struct In { d: D, e: D } struct Out { i: In, j: In } fn mk(n: i32) -> In { In { d: D(n), e: D(n + 1) } } fn main() { let mut q = Out { i: mk(1), j: mk(3) }; let x = q.i; q.i.e = D(9); println!("end"); }
