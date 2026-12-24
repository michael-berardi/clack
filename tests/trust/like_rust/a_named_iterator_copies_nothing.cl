struct D(i32); impl Drop for D { fn drop(&mut self) { println!("d{}", self.0); } }
struct R<'a> { r: &'a i32, s: String }
fn main() {
    let v = vec![D(1), D(2)]; let it = v.iter(); let mut t = 0; for x in it { t += x.0; } println!("{} {}", t, v.len());
    let n = 5; let v = vec![R { r: &n, s: "q".to_string() }]; let it = v.iter(); let mut k = &v[0]; for x in it { k = x; } println!("{} {}", k.r, k.s);
    let v = vec![Some(&n), None]; let it = v.iter(); for x in it { print!("{:?} ", x); } println!();
    let v = vec!["a".to_string(), "bc".to_string()]; let it = v.iter(); let jt = it.clone(); for x in it { print!("{} ", x); } let l: Vec<&String> = jt.collect(); println!("{:?}", l);
}
