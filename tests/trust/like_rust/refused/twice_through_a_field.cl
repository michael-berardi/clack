// CL4004
struct H<'a> { r: &'a mut Vec<i32> } fn two(a: &mut H, b: &mut Vec<i32>) { a.r.push(1); b.push(2); } fn main() { let mut v = vec![0]; let mut h = H { r: &mut v }; let q = &mut *h.r; two(&mut h, q); println!("{:?}", v); }
