use std::path::{Component, Path};
fn kind(p: &Path) -> String {
    let mut out = String::new();
    for c in p.components() {
        let name = match c {
            Component::RootDir | Component::CurDir => { out.push('/'); continue }
            Component::Normal(name) => name,
            Component::ParentDir | Component::Prefix(_) => { out.push('^'); continue }
        };
        let name = std::os::unix::ffi::OsStrExt::as_bytes(name);
        out.push_str(&format!("{}:{};", name.len(), name[0]));
    }
    out
}
fn main() {
    println!("{} {}", kind(Path::new("/a/bcd/../e")), kind(Path::new("x")));
    println!("{}", matches!(Path::new("/a").components().next(), Some(Component::Prefix(_))));
}
