// CL4005
fn main() { let v = vec![1i64, 2]; let mut p: (&&i64, i32) = (&&1, 2); { let n = &v[1]; p = (&n, 3); } println!("{} {}", p.0, p.1); }
