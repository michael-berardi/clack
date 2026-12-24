// CL4005
trait T { fn n(&self) -> i32; fn up(&mut self); }
impl T for i32 { fn n(&self) -> i32 { *self } fn up(&mut self) { *self += 1; } }
fn id<'a>(x: &'a mut dyn T) -> &'a mut dyn T { x }
fn bad() -> &'static mut dyn T { let mut c = 4i32; id(&mut c) }
fn main() { println!("{}", bad().n()); }
