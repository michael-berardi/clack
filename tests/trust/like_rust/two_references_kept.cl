struct H<'a> { l: Vec<&'a &'a str> }
impl<'a> H<'a> { fn add(&mut self, s: &'a &'a str) { self.l.push(s); } }
fn keep<'a>(l: &mut Vec<&'a &'a i64>, x: &'a &'a i64) { l.push(x); }
fn one<'a>(x: &'a i64) -> &'a i64 { x }
fn main() {
    let v = vec![1i64, 2]; let t = vec!["a", "b"];
    let mut h = H { l: vec![] }; for w in &t { h.add(w); } for w in t.iter() { h.l.push(w); } println!("{:?}", h.l);
    let mut l: Vec<&i64> = vec![]; for n in v.iter() { l.push(one(&n)); l.push(&n); l.push(&*n); } println!("{:?}", l);
    for n in v.iter() { let mut l: Vec<&&i64> = vec![]; keep(&mut l, &n); println!("{:?}", l); }
    let mut o: Option<&&i64> = None; let n = &v[0]; { o = Some(&n); } println!("{:?}", o);
    let mut o: Option<&i64> = None; { let n = &v[1]; let m = &n; o = Some(*m); } println!("{:?}", o);
    let k = &n; let mut l: Vec<&&i64> = vec![]; l.push(k); println!("{:?}", l);
}
