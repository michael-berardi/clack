// CL4004
fn main() { let mut all = vec![1, 2, 3, 4]; if let [_, r @ ..] = &all[..] { all.push(1); println!("{:?}", r); } }
