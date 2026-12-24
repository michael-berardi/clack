// CL4005
trait T { fn n(&self) -> i32; fn up(&mut self); }
impl T for i32 { fn n(&self) -> i32 { *self } fn up(&mut self) { *self += 1; } }
fn id<'a>(x: &'a mut dyn T) -> &'a mut dyn T { x }
fn main() { let mut c = 4i32; let o: &mut dyn T = &mut c; let p = id(o); let q = id(o); p.up(); q.up(); }
