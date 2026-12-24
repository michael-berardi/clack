// CL4004
struct G<'a> { r: &'a Vec<i32> } impl<'a> Drop for G<'a> { fn drop(&mut self) { println!("drop {:?}", self.r); } } fn main() { let x = vec![1, 2]; let _g = G { r: &x }; drop(x); println!("end"); }
