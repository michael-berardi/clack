use std::path::{Path, PathBuf};
use std::cmp::Ordering;
fn main() {
    let v = ["", "/", "//", ".", "./a", "a", "a/", "a/.", "a/./b", "a//b", "a/b", "a/b/c", "a-b/c", "a/bc", "/a", "//a", "/./a", "/a/b", "/a-b", "/a/", "..", "../a", "/usr/local/share/x", "/usr/local/shared", "/usr/local/share/x/", "/usr/local/share/./x", "/usr/local/share//y"];
    for a in v.iter() {
        let mut row = String::new();
        for b in v.iter() {
            row.push(match Path::new(a).cmp(Path::new(b)) { Ordering::Less => '<', Ordering::Equal => '=', Ordering::Greater => '>' });
        }
        println!("{} {}", row, a);
    }
    let mut s: Vec<PathBuf> = v.iter().map(|x| PathBuf::from(x)).collect();
    s.sort();
    for p in s.iter() { println!("{}", p.display()); }
}
