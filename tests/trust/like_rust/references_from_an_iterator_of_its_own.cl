#[derive(Debug)] struct O { a: Vec<i64> }
struct It<'a> { v: &'a [O], i: usize }
impl<'a> Iterator for It<'a> { type Item = &'a O; fn next(&mut self) -> Option<&'a O> { let r = self.v.get(self.i); self.i += 1; r } }
fn main() { let r: Vec<&O>; let v = vec![O { a: vec![1] }, O { a: vec![2] }]; { let it = It { v: &v, i: 0 }; r = it.filter(|x| x.a[0] > 1).collect(); } println!("{:?}", r); }
