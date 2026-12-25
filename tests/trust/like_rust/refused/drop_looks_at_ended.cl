// CL4005
struct G<'a> { r: &'a Vec<i32> } impl<'a> Drop for G<'a> { fn drop(&mut self) { println!("drop {:?}", self.r); } } fn main() { let g; let x = vec![1, 2]; g = G { r: &x }; println!("{}", g.r.len()); }
