// A list with `v.as_slice()` in its elements, given on as one of `&[u8]`: lent, given away, nested, and in options and tuples.
use std::path::{Component, Path};
struct C { enabled: Vec<u8> }
type Row<'a> = (&'a str, &'a [u8], Option<&'a str>);
fn rows(u: &[Row]) { println!("{} {:?}", u.len(), u); }
fn lent(u: &[(String, &[u8])]) -> usize { u.iter().map(|x| x.0.len() + x.1.len()).sum() }
fn given(u: Vec<(String, &[u8])>) -> String { u[0].0.clone() }
fn nested(u: &Vec<Vec<(String, &[u8])>>) -> usize { u[0][0].1.len() }
fn maybe(u: Option<Vec<(String, &[u8])>>) -> usize { u.map_or(0, |v| v.len()) }
fn both(u: &(Vec<(String, &[u8])>, String)) -> usize { u.0[0].0.len() + u.1.len() }
fn made(v: &Vec<u8>, n: i32) -> Vec<(String, &[u8])> { let t = vec![(format!("row {}", n), v.as_slice())]; t }
fn put(path: &Path, bytes: impl AsRef<[u8]>) { std::fs::write(path, bytes).unwrap(); }
fn kind(p: &Path) -> i32 { for part in p.components() { match part { Component::Normal(_) | Component::CurDir => {} Component::ParentDir => return -1, Component::RootDir | Component::Prefix(_) => return 2 } } 1 }
fn main() {
    let olds: Vec<(&str, Vec<u8>)> = vec![("a", b"abc".to_vec()), ("b", b"d".to_vec())];
    let one: Vec<_> = olds.iter().map(|(name, old)| (*name, old.as_slice(), None)).collect(); rows(&one);
    let two: Vec<_> = olds.iter().map(|x| (x.0, x.1.as_slice(), Some("s"))).collect(); rows(&two); rows(&two);
    let three: Vec<(&str, &Vec<u8>, i32)> = olds.iter().map(|(n, o)| (*n, o, 1)).filter(|(_, o, _)| o.len() > 1).collect(); println!("{:?}", three);
    let bytes = b"xyz".to_vec();
    for i in 0..3 {
        let t = vec![(format!("text {}", i), bytes.as_slice())]; println!("{} {} {}", lent(&t), lent(&t), t[0].0); println!("{}", given(t));
        let t = vec![vec![(format!("text {}", i), bytes.as_slice())]]; println!("{} {}", nested(&t), t[0][0].0);
        println!("{}", maybe(Some(vec![(format!("text {}", i), bytes.as_slice())])));
        let t = (vec![(format!("text {}", i), bytes.as_slice())], format!("more {}", i)); println!("{} {}", both(&t), t.1);
        println!("{:?}", made(&bytes, i));
    }
    let c = Some(C { enabled: vec![1, 2] }); println!("{} {}", c.as_ref().is_some_and(|c| c.enabled.as_slice() == [1, 2]), c.as_ref().map(|c| c.enabled.as_slice().len()).unwrap_or(0));
    println!("{} {} {}", kind(Path::new("a/b")), kind(Path::new("/a")), kind(Path::new("../a")));
    let p = std::env::temp_dir().join(format!("clack-lists-of-slices-{}", std::process::id())); put(&p, "abc"); put(&p, b"abcd"); put(&p, vec![1u8, 2]); println!("{}", std::fs::read(&p).unwrap().len()); let _ = std::fs::remove_file(&p);
}
