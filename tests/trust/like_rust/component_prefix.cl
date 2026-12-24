// rustc prints: 1 2
// clack 95fee84: error[CL6001]: invalid variant pattern 'Prefix' for Component__std
use std::path::{Component, Path};

fn escapes(path: &Path) -> i32 {
    let mut n = 0;
    for part in path.components() {
        match part {
            Component::Normal(_) | Component::CurDir => n += 1,
            Component::ParentDir => return -1,
            Component::RootDir | Component::Prefix(_) => return 2,
        }
    }
    n
}

fn main() {
    println!("{} {}", escapes(Path::new("a")), escapes(Path::new("/a")));
}
