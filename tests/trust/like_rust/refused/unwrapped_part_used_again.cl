// CL4003
struct A { s: String }
impl Drop for A { fn drop(&mut self) { println!("drop {}", self.s); } }
fn main() { let l = (Some(A { s: String::from("p") }), 1); let x = l.0.unwrap(); println!("{} {}", x.s, l.0.is_some()); }
