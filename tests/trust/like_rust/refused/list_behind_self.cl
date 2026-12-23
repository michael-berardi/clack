// CL4004
struct R { l: Vec<Vec<i64>> } impl R { fn wipe(&mut self) -> i64 { self.l.clear(); 1 } fn go(&mut self) { self.l[0].push(self.wipe()); } } fn main() { let mut r = R { l: vec![vec![1]] }; r.go(); }
