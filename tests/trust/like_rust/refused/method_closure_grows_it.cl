// CL3003
struct A { v: Vec<i32> } impl A { fn go(&mut self, f: impl FnOnce()) { let r = &mut self.v[0]; f(); *r = 1; } } fn main() { let mut a = A { v: vec![0] }; a.go(|| { for i in 0..1000 { a.v.push(i); } }); println!("{:?}", a.v.len()); }
