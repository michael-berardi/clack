// CL4005
struct G { v: Vec<i64> } impl std::ops::Deref for G { type Target = Vec<i64>; fn deref(&self) -> &Vec<i64> { &self.v } } fn a(v: &Vec<i64>) -> &i64 { &v[0] } fn main() { let mut r = &0; { let g = G { v: vec![1] }; r = a(&g); } println!("{:?}", r); }
