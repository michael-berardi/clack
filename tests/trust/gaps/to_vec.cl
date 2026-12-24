fn f(d: &[u8]) -> Vec<u8> { let mut v = d.to_vec(); v.extend_from_slice(d); v }
fn g(d: &Vec<String>) -> Vec<String> { let mut v = d.to_vec(); v.extend_from_slice(&d[1..]); v.extend_from_slice(d); v }
struct B { b: Vec<u8> }
impl B { fn add(&mut self, x: &[u8]) { self.b.extend_from_slice(x); self.b.extend_from_slice(&[1, 2]); self.b.extend_from_slice(&x[..1]); } }
fn main() {
    println!("{:?} {}", f(b"ab"), f(b"a").len());
    let s = vec!["x".to_string(), "y".to_string()]; println!("{:?} {:?}", g(&s), s);
    let mut b = B { b: vec![] }; b.add(b"hey"); let c = b.b.clone(); b.add(&c); println!("{:?} {:?}", b.b, c);
    let a = [1i64, 2, 3]; let mut w = a.to_vec(); w.push(4); w.extend_from_slice(&a); println!("{:?} {:?}", w, a[1..].to_vec());
    let mut t: Vec<i64> = Vec::new(); t.extend_from_slice(&w); t.extend_from_slice(w.as_slice()); println!("{} {}", t.len(), w.len());
}
