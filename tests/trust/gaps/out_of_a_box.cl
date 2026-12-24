// What is taken out of a Box, by `*b` or by a method that takes `self`, is moved: it is dropped once, and by who has it.
struct D { n: i32 }
impl Drop for D { fn drop(&mut self) { println!("drop {}", self.n); } }
trait Go { fn go(self) -> i32; }
struct P { d: D }
impl Go for P { fn go(self) -> i32 { println!("in"); self.d.n } }
impl P { fn own(self) -> D { self.d } }
fn mk(n: i32) -> Box<P> { Box::new(P { d: D { n } }) }
fn open(b: Box<P>) -> P { *b }
fn main() {
    let b = mk(1); println!("{}", b.go()); println!("after 1");
    let b = mk(2); let p = *b; println!("moved"); println!("{}", p.go()); println!("after 2");
    let b = mk(3); let d = b.own(); println!("have {}", d.n); drop(d); println!("after 3");
    let d = P { d: D { n: 4 } }.own(); println!("have {}", d.n);
    let p = open(mk(5)); println!("{}", p.d.n);
    for b in vec![mk(6), mk(7)] { println!("{}", b.go()); }
    let mut q = *mk(8); q = *mk(9); println!("{}", q.d.n);
    let c = q.d.n > 2; let b = mk(10); let r = if c { *b } else { q }; println!("{}", r.d.n);
}
