// CL4004
fn id<'a>(a: &'a mut Vec<i32>) -> &'a mut Vec<i32> { a } fn two(a: &mut Vec<i32>, b: &mut Vec<i32>) { a.push(1); b.push(2); } fn main() { let mut v = vec![0]; let a = id(&mut v); let b = id(&mut v); two(a, b); println!("{:?}", v); }
