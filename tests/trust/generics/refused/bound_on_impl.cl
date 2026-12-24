// CL3003
use std::ops::Add; #[derive(Clone, Copy)] struct V(i64); impl Add for V { type Output = V; fn add(self, o: V) -> V { V(self.0 + o.0) } } fn main() { let v = V(1) + 1; println!("{}", v.0); }
