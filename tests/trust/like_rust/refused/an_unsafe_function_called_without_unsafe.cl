// CL3103
struct S(i64);
impl S { unsafe fn raw(&self) -> i64 { self.0 } }
unsafe fn a() -> i64 { let s = S(4); s.raw() + b() }
unsafe extern "C" fn b() -> i64 { 1 }
fn main() { println!("{} {}", unsafe { a() }, S(2).raw()); }
