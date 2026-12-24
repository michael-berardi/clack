use std::time::Duration; use std::path::{Path, PathBuf}; use std::collections::BTreeMap;
fn wait<T>(delays: &[Duration], pause: impl Fn(Duration), mut again: impl FnMut() -> T) -> T { let mut r = again(); for d in delays { pause(*d); r = again(); } r }
fn until(cancelled: impl Fn() -> bool, n: &std::cell::Cell<i32>) -> i32 { loop { if cancelled() { return n.get(); } n.set(n.get() + 1); } }
fn anchor(full: &Path) -> &Path { ["/tmp", "/var", "/etc"].into_iter().map(Path::new).find(|p| full.starts_with(p)).unwrap_or(Path::new("/")) }
const KEYS: [(&str, i32); 2] = [("a", 1), ("b", 2)];
#[derive(Debug)] struct Holder { slot: u32, opening: Option<String> }
fn holder(h: &BTreeMap<(PathBuf, String), Holder>, home: &Path, tid: &str, key: &String) -> Option<(String, u32)> { h.iter().find(|((folder, id), holder)| { folder == home && id != tid && match &holder.opening { Some(o) => o == key, None => holder.slot == 9 } }).map(|((_, id), holder)| (id.clone(), holder.slot)) }
fn main() { let mut k = 0; println!("{}", wait(&[Duration::from_millis(1), Duration::from_millis(1)], std::thread::sleep, || { k += 1; k }));
 let n = std::cell::Cell::new(0); let done = || n.get() > 3; println!("{}", until(done, &n)); let m = std::cell::Cell::new(0); println!("{}", until(|| m.get() > 1, &m));
 println!("{:?} {:?}", anchor(Path::new("/etc/x")), anchor(Path::new("/usr"))); let names = vec!["a".to_string(), "c".to_string()]; println!("{:?}", names.iter().find(|key| !KEYS.iter().any(|(name, _)| name == key)));
 let mut h = BTreeMap::new(); h.insert((PathBuf::from("/h"), "t1".to_string()), Holder { slot: 1, opening: Some("k".into()) }); h.insert((PathBuf::from("/h"), "t2".to_string()), Holder { slot: 9, opening: None }); println!("{:?} {:?}", holder(&h, Path::new("/h"), "t1", &"k".to_string()), holder(&h, Path::new("/h"), "t3", &"k".to_string())); }
