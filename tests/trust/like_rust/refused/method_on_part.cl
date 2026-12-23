// CL4004
struct P { n: i64 } impl P { fn put(&mut self, n: i64) { self.n = n; } } fn wipe(v: &mut Vec<P>) -> i64 { v.clear(); 3 } fn main() { let mut v = vec![P { n: 1 }]; v[0].put(wipe(&mut v)); }
