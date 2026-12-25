use std::path::Path;
struct B { v: Vec<u8> }
impl AsRef<[u8]> for B { fn as_ref(&self) -> &[u8] { &self.v } }
fn put(p: &Path, bytes: impl AsRef<[u8]>) { std::fs::write(p, bytes).unwrap(); }
fn all<T: AsRef<[u8]>>(p: &Path, b: &T) { std::fs::write(p, b).unwrap(); }
fn main() {
    let p = std::env::temp_dir().join("clack-test-write-bytes");
    let show = |p: &Path| println!("{:?}", std::fs::read(p).unwrap());
    put(&p, "abc"); show(&p); put(&p, String::from("de")); show(&p); put(&p, vec![1u8, 2]); show(&p); put(&p, b"xy"); show(&p); put(&p, [7u8, 8, 9]); show(&p); put(&p, B { v: vec![4] }); show(&p);
    all(&p, &"q"); show(&p); let s = "long".to_string(); std::fs::write(&p, &s).unwrap(); show(&p); std::fs::write(&p, &s[1..3]).unwrap(); show(&p); let v = vec![1u8, 2, 3]; std::fs::write(&p, &v[1..]).unwrap(); show(&p); std::fs::write(&p, &v).unwrap(); show(&p); std::fs::write(&p, []).unwrap(); show(&p);
    std::fs::write(&p, format!("{}", 5)).unwrap(); show(&p); println!("{}", v.len() + s.len());
    std::fs::remove_file(&p).unwrap();
}
