// The arguments may read the list the receiver is in, or change something else.
struct R { l: Vec<Vec<i64>>, n: i64 }
impl R { fn next(&self) -> i64 { self.n + 1 } fn add(&mut self) { let k = self.l.len() - 1; self.l[k].push(self.next()); self.l[0].push(self.l[0][0]); self.l[0].insert(0, self.l[k].len() as i64); } }
fn bump(n: &mut i64) -> i64 { *n += 1; *n }
fn main() { let mut r = R { l: vec![vec![1]], n: 2 }; r.add(); r.l[0].push(bump(&mut r.n)); let mut q = 5; r.l[0].push(bump(&mut q)); println!("{:?}", r.l); }
