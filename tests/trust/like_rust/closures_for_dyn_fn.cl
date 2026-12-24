use std::ffi::OsString; use std::collections::HashMap;
struct R; impl R { fn prepare(&mut self, n: usize, args: &mut Vec<String>, env: &dyn Fn(&str) -> Option<OsString>, all: bool) -> usize { args.push("x".into()); n + env("DIR").map(|d| d.len()).unwrap_or(0) + env("no").is_none() as usize + all as usize } }
fn export(n: usize, lookup: &dyn Fn(&str) -> Result<Option<String>, String>) -> Result<usize, String> { Ok(n + lookup("key")?.map_or(0, |k| k.len())) }
fn main() { let mut r = R; let mut a = Vec::new(); let data = std::path::PathBuf::from("/abc").into_os_string();
  println!("{}", r.prepare(1, &mut a, &|name| (name == "DIR").then(|| data.clone()), true));
  let child = |n: &usize, lookup: &dyn Fn(&str) -> Result<Option<String>, String>| { let m: HashMap<String, usize> = export(*n, lookup).map(|k| vec![("k".to_string(), k)].into_iter().collect()).unwrap_or_default(); m };
  let w = child(&2, &|p| { assert_eq!(p, "key"); Ok(Some("sk-1".to_string())) }); let no = child(&2, &|_| Ok(None)); println!("{:?} {:?}", w, no);
  let bad = child(&1, &|_| Err("e".into())); println!("{:?}", bad); println!("{:?}", data); }
