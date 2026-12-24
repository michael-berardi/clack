use std::ffi::{OsStr, OsString};
use std::path::{Component, Path, PathBuf};

struct Place { root: PathBuf, name: Option<OsString> }

impl Place {
    fn new(root: impl Into<PathBuf>) -> Place { Place { root: root.into(), name: None } }
    fn root(&self) -> &Path { &self.root }
    fn file(&self, name: &str) -> PathBuf { self.root().join(name) }
}

fn parent_of(p: &Path) -> Option<PathBuf> { match p.parent() { Some(p) => Some(p.to_path_buf()), None => None } }
fn depth<P: AsRef<Path>>(p: P) -> usize { p.as_ref().components().count() }

fn show(p: &Path) {
    println!("{:?} parent={:?} name={:?} stem={:?} ext={:?} abs={}", p, p.parent(), p.file_name(), p.file_stem(), p.extension(), p.is_absolute());
}

fn main() {
    for s in ["/", "", ".", "..", "a", "a/", "a//b", "/usr/lib/x.tar.gz", "a/..", ".hidden", "x.", "/a/./b"] { show(Path::new(s)); }
    let mut p = PathBuf::from("/srv/data");
    p.push("logs");
    p.push("today.log");
    println!("{}", p.display());
    p.set_extension("txt");
    println!("{}", p.display());
    p.set_file_name("other");
    println!("{}", p.display()); println!("{}", p.pop());
    println!("{}", p.display());
    p.push("/etc");
    println!("{}", p.display());
    let base = Path::new("/srv/data");
    let full = base.join("logs").join("a.log");
    println!("{:?}", full.strip_prefix(base));
    println!("{:?}", full.strip_prefix("/other").is_err());
    println!("{} {}", full.starts_with("/srv"), full.starts_with("/sr"));
    println!("{} {}", full.ends_with("a.log"), full.ends_with("log"));
    println!("{}", full.with_extension("gz").display());
    println!("{}", full.with_file_name("b").display());
    for c in Path::new("/a/../b/./c").components() {
        match c {
            Component::RootDir => println!("root"),
            Component::ParentDir => println!("up"),
            Component::CurDir => println!("here"),
            Component::Normal(n) => println!("part {}", n.to_string_lossy()),
            _ => println!("other"),
        }
    }
    println!("{}", Path::new("a//b/") == Path::new("a/b"));
    println!("{}", PathBuf::from("a/b") != PathBuf::from("a/c"));
    let place = Place::new("/opt/app");
    println!("{} {:?}", place.file("bin/x").display(), place.name);
    let other = Place { root: PathBuf::from("/x"), name: Some(OsString::from("n")) };
    println!("{:?} {:?}", other.root, other.name);
    println!("{:?} {}", parent_of(&full), depth("a/b/c"));
    println!("{} {}", depth(&full), depth(String::from("/a")));
    if let Some(name) = full.file_name() { if let Some(name) = name.to_str() { println!("name {}", name); } }
    let ext = match full.extension() { Some(e) => e.to_str().unwrap_or("none"), None => "none" };
    println!("{}", ext);
    if full.extension() == Some(OsStr::new("log")) { println!("a log"); }
    let mut all = vec![PathBuf::from("b"), PathBuf::from("a/z"), PathBuf::from("a-b"), PathBuf::from("a")];
    all.sort();
    println!("{:?}", all);
    let s: String = full.to_string_lossy().into_owned();
    println!("{}", s);
    let s = full.to_str().unwrap().to_string();
    println!("{}", s.len());
    let os: OsString = full.clone().into_os_string();
    println!("{:?} {}", os, os.len());
    for a in Path::new("/a/b/c").ancestors() { println!("{}", a.display()); }
    let mut joined = PathBuf::new(); for a in ["a", "b", "c"] { joined.push(a); }
    println!("{}", joined.display());
}
