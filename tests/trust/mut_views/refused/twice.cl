// CL4004
// rustc: error[E0499]
fn main() { let mut v = vec![1, 2, 3]; let mut all: Vec<&mut [i32]> = Vec::new(); for _ in 0..2 { all.push(&mut v[..2]); } all[0][0] = 5; println!("{}", all.len()); }
