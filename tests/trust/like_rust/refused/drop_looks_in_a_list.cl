// CL4004
struct G<'a> { r: &'a Vec<i32> } impl<'a> Drop for G<'a> { fn drop(&mut self) { println!("drop {:?}", self.r); } } fn mk(x: &Vec<i32>) -> G { G { r: x } } fn main() { let mut x = vec![1]; let v = vec![mk(&x), mk(&x)]; println!("{}", v.len()); x.push(1); }
