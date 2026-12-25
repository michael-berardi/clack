// CL4005
fn main() { let t; { let all = vec![1, 2, 3, 4]; let left: &[i32] = &all; if let [_, r @ ..] = left { t = r; } else { t = &[]; } } println!("{:?}", t); }
