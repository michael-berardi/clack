// Parts of parts that have a `drop`: what is beside one that went stays, and it can be filled again.
struct D(i32); impl Drop for D { fn drop(&mut self) { println!("d{}", self.0); } } impl D { fn eat(self) {} } struct In { d: D, e: D } struct Out { i: In, j: In } fn mk(n: i32) -> In { In { d: D(n), e: D(n + 1) } }
fn p1() { let mut q = Out { i: mk(1), j: mk(3) }; q.i.e.eat(); q.i.d.eat(); println!("end"); }
fn p4() { let mut q = Out { i: mk(1), j: mk(3) }; q.i.e.eat(); let x = q.j; println!("{}", q.i.d.0); println!("end"); }
fn p5() { let mut q = Out { i: mk(1), j: mk(3) }; q.i.e.eat(); q.i = mk(7); q.i.e.eat(); println!("end"); }
fn p6() { let mut q = Out { i: mk(1), j: mk(3) }; q.i.e.eat(); q.i.e = D(9); let x = q.i; println!("end"); }
fn p10() { let mut q = Out { i: mk(1), j: mk(3) }; q.i.e.eat(); let r = &mut q.i.d; r.0 = 5; println!("end"); }
fn main() { p1(); p4(); p5(); p6(); p10(); }
