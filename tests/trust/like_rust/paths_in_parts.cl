use std::ffi::OsStr;
use std::path::{Component, Path, PathBuf};
fn size(n: &OsStr) -> Option<usize> { Some(n.len()) }
fn walk(p: &Path) -> Option<(PathBuf, usize)> {
    let mut root = PathBuf::from("/"); let mut all = 0;
    for part in p.components() { let Component::Normal(name) = part else { return None; }; all += size(name)?; root.push(name); all += size(name)?; }
    Some((root, all))
}
fn inside(path: &Path, root: &Path) -> bool { path.ancestors().take_while(|p| p.starts_with(root)).all(|p| Some(p).is_some_and(|m| p == path || m.starts_with(root) && p.starts_with(m))) }
fn home(map: &Path, root: &Path) -> bool {
    let Some(home) = root.ancestors().nth(1) else { return false; };
    root == home.join("b") && map.ancestors().take_while(|p| p.starts_with(home)).collect::<Vec<_>>().into_iter().all(|p| p.starts_with(home))
}
fn main() {
    println!("{:?} {:?}", walk(Path::new("a/bc")), walk(Path::new("../a")));
    println!("{} {}", inside(Path::new("/a/b/c"), Path::new("/a")), home(Path::new("/a/b/c"), Path::new("/a/b")));
    let names: Vec<&OsStr> = Path::new("/x/y.z").iter().collect(); let first = names[1]; println!("{:?} {:?} {:?}", first, first, names);
    let kept: Vec<&Path> = Path::new("/x/y").ancestors().collect(); println!("{:?} {}", kept, kept.len());
}
