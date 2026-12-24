struct H<T> { v: Vec<T> }
impl<T> H<T> {
    fn sole(a: &H<T>) -> bool { a.v.len() == 1 }
    fn get(a: &mut H<T>) -> Option<&mut T> { if H::sole(a) { Some(&mut a.v[0]) } else { None } }
}
struct A { n: i64, d: &'static str }
fn main() { let mut h = H { v: vec![A { n: 1, d: "x" }] }; H::get(&mut h).unwrap().n += 1; println!("{}", h.v[0].n); }
