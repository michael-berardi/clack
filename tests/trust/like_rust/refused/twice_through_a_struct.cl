// CL4004
struct H<'a> { r: &'a mut Vec<i32> } fn two(a: H, b: &mut Vec<i32>) { a.r.push(1); b.push(2); } fn main() { let mut v = vec![0]; let h = H { r: &mut v }; two(h, &mut v); println!("{:?}", v); }
