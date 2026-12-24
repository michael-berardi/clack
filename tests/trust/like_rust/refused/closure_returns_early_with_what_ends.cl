// CL4005
fn main() { let r; { let o = vec![1, 2]; let c = o.len() > 0; r = (|| { if c { return &o[0]; } &o[1] })(); } println!("{}", r); }
