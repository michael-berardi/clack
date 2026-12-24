// NEW with whole-rustfree 0bf7661 (14:49), fine before: error[CL6001]: this is a copy and not a reference, so nothing can be lent out of it
// rustc prints: Some(8.0) None
struct M { w: Vec<f64> }
impl M {
    fn columns(&self, on: bool) -> Option<Vec<f64>> { if on { Some(vec![1.0, 2.0]) } else { None } }
    fn sum(&self, on: bool) -> Option<f64> {
        let mut s = 0.0;
        for (i, c) in self.columns(on)?.iter().enumerate() { s += c * self.w[i]; }
        Some(s)
    }
}
fn main() { let m = M { w: vec![2.0, 3.0] }; println!("{:?} {:?}", m.sum(true), m.sum(false)); }
