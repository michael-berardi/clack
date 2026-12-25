// CL6001
struct S<'a> { v: &'a Vec<i32> }
fn main() { let all = vec![1, 2, 3, 4]; let mut o = vec![]; for i in 0..3 { let p = &all[i..]; o.push(S { v: p }); } for s in &o { println!("{:?}", s.v); } }
