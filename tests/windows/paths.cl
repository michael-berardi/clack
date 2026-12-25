// What a path is made of on Windows: drives, shares, `\\?\`, both separators, and what joining, comparing and taking apart give.
use std::path::{Path, PathBuf, MAIN_SEPARATOR};
fn main() {
    for p in ["C:\\a\\..\\b", "c:x", "C:", "\\\\srv\\share\\d", "\\\\srv\\share", "\\\\?\\C:\\x/y", "\\\\?\\UNC\\s\\h\\q", "\\\\.\\COM1", "\\x/y", "a\\b\\", "a/./b", ".\\a", ""] {
        let q = Path::new(p);
        println!("{} abs {} root {} {:?} {:?} {:?} {:?}", p, q.is_absolute(), q.has_root(), q.components(), q.parent(), q.file_name(), q.extension());
    }
    for (a, b) in [("C:\\a", "b"), ("C:\\a", "\\b"), ("C:\\a", "D:\\b"), ("C:\\a", "D:b"), ("C:", "b"), ("C:\\", "b"), ("a/", "b"), ("a", ""), ("\\\\s\\h\\a", "\\b"), ("\\\\?\\C:\\a", "..\\b/c"), ("", "b")] {
        println!("{} + {} = {}", a, b, Path::new(a).join(b).display());
    }
    println!("{} {} {}", Path::new("C:\\a\\b") == Path::new("c:/a//b/"), Path::new("C:\\A") == Path::new("C:\\a"), Path::new("C:\\a") == Path::new("\\a"));
    println!("{:?} {:?}", Path::new("C:\\a\\b\\c").strip_prefix("C:/a"), Path::new("C:\\a").strip_prefix("D:\\").is_err());
    println!("{} {} {}", Path::new("C:\\a\\b").starts_with("C:\\a"), Path::new("C:\\ab").starts_with("C:\\a"), Path::new("C:\\a\\b").ends_with("a/b"));
    let mut p = PathBuf::from("C:\\x\\y.tar.gz"); p.set_extension("zip"); println!("{}", p.display()); p.set_file_name("z"); println!("{} {} {}", p.display(), p.pop(), p.display());
    println!("{} {}", p.pop(), p.pop());
    println!("{:?}", Path::new("C:\\a\\b").ancestors().map(|a| a.display().to_string()).collect::<Vec<_>>());
    println!("{:?}", Path::new("C:\\a/b").iter().map(|a| a.to_string_lossy().to_string()).collect::<Vec<_>>());
    let mut all = vec![PathBuf::from("b"), PathBuf::from("a\\z"), PathBuf::from("C:\\"), PathBuf::from("a-b"), PathBuf::from("\\a"), PathBuf::from("a")]; all.sort(); println!("{:?}", all);
    println!("{} {}", MAIN_SEPARATOR, std::path::MAIN_SEPARATOR_STR);
}
