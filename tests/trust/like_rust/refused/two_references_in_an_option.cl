// CL6001
fn main() { let v = vec![1, 2]; let r0 = &v; let mut o = Some(&r0); if v.len() == 2 { o = Some(&v); } println!("{}", o.unwrap().len()); }
