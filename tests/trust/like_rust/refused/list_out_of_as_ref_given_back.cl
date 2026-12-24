// CL4005
fn f() -> &'static Vec<i64> { let s = Some(vec![vec![1], vec![2]]); let l = s.as_ref().unwrap(); let mut q = &l[0]; for x in l { q = x; } q }
fn main() { println!("{:?}", f()); }
