// Two type parameters that stand for the same type: each has what its own bound says
use std::path::Path; fn both<P: AsRef<Path>, S: AsRef<str>, B: AsRef<[u8]>>(p: P, s: S, b: B) -> (usize, usize, usize) { (p.as_ref().components().count(), s.as_ref().chars().count(), b.as_ref().len()) } fn swap<S: AsRef<str>, P: AsRef<Path>>(s: S, p: P) -> String { let q = p.as_ref(); format!("{} {:?}", s.as_ref().to_uppercase(), q.file_name()) } fn conv<A: Into<String>, B: Into<Vec<u8>>>(a: A, b: B) -> (String, Vec<u8>) { (a.into(), b.into()) }
fn p0() { let a = std::path::PathBuf::from("/tmp/ue2-gapx"); let b = std::fs::read(&a).is_ok(); std::fs::write("/tmp/ue2-gapx", "abc").unwrap(); println!("{:?}", std::fs::read("/tmp/ue2-gapx")); std::fs::remove_file("/tmp/ue2-gapx").unwrap(); }
fn p1() { let a = std::path::PathBuf::from("/tmp/ue2-gapx"); std::fs::write("/tmp/ue2-gapx", "abc".to_string()).unwrap(); std::fs::write("/tmp/ue2-gapx", &"abd".to_string()).unwrap(); println!("{:?}", std::fs::read(&a)); std::fs::remove_file(&a).unwrap(); }
fn p2() { std::fs::write("/tmp/ue2-gapx", "abc").unwrap(); println!("{:?}", std::fs::read("/tmp/ue2-gapx")); std::fs::remove_file("/tmp/ue2-gapx").unwrap(); }
fn p3() { std::fs::write("/tmp/ue2-gapx".to_string(), "abc".to_string()).unwrap(); println!("{:?}", std::fs::read_to_string("/tmp/ue2-gapx")); std::fs::remove_file("/tmp/ue2-gapx").unwrap(); }
fn p4() { let p = std::path::Path::new("/tmp/ue2-gapx"); std::fs::write(p, "abc").unwrap(); std::fs::write(p, vec![1u8]).unwrap(); println!("{:?}", std::fs::read(p)); std::fs::remove_file(p).unwrap(); }
fn p5() { println!("{:?} {:?}", both("a/b", "xäy", "xäy"), both(String::from("a/b/c"), String::from("ä"), String::from("ä"))); }
fn p6() { println!("{} {}", swap("a/b", "a/b"), swap("q".to_string(), "r/s".to_string())); }
fn main() { p0(); p1(); p2(); p3(); p4(); p5(); p6(); }
