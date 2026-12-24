// CL4005
struct H<'a> { f: Box<dyn Fn() -> usize + 'a> }
fn main() { let mut h = H { f: Box::new(|| 0) }; { let s = String::from("abc"); h = H { f: Box::new(|| s.len()) }; } println!("{}", (h.f)()); }
