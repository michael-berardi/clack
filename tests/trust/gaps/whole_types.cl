use std::collections::HashMap;
use std::ffi::CStr;
use std::fs::File;
use std::io::{Read, Seek, SeekFrom, Write};

struct W { n: i32 }
impl Drop for W { fn drop(&mut self) { println!("never"); } }

struct V { c: Option<String> }
impl V { fn g(&self) -> Option<&String> { self.c.as_ref() } }
fn key(s: &str) -> &'static str { if s == "a" { "p" } else { "?" } }

fn failed(m: &'static str) -> impl Fn(i32) -> String { println!("made {m}"); move |e| format!("{m}: {e}") }
fn go(r: Result<u64, i32>) -> Result<u64, String> { let n = r.map_err(failed("copy"))?; Ok(n) }

fn length(t: &CStr) -> usize { t.to_bytes().len() }
fn add(s: &mut Vec<i32>) { s.push(3); }
fn twice(mut s: &mut Vec<i32>) { add(&mut s); add(s); }

fn through(f: &File) -> std::io::Result<String> {
    let mut to = f;
    to.write_all(b"one two")?;
    write!(to, " {}", 3)?;
    to.seek(SeekFrom::Start(4))?;
    let mut s = String::new();
    to.read_to_string(&mut s)?;
    Ok(s)
}

fn main() {
    let a: &'static mut W = Box::leak(Box::new(W { n: 4 }));
    a.n += 1;
    let b: &'static i32 = Box::leak(Box::new(7));
    let c: &'static mut String = Box::leak(Box::new(String::from("kept")));
    c.push('!');
    println!("{} {} {}", a.n, b, c);

    let o = Some(V { c: Some("a".to_string()) });
    println!("{:?}", o.as_ref().and_then(|v| v.g().map(String::as_str).map(key)));
    if let Some(c) = o.and_then(|v| v.g().map(|s| key(s))) { println!("{c}"); }

    println!("{:?} {:?}", go(Err(5)), go(Ok(6)));

    let raw = [97u8, 98, 0, 7];
    println!("{} {:?}", length(CStr::from_bytes_until_nul(&raw).unwrap()), CStr::from_bytes_until_nul(&raw).ok().map(|t| { let b = t.to_bytes(); b.len() }));

    let mut v = vec![1];
    twice(&mut v);
    println!("{v:?}");

    let names = [String::from("a"), String::from("b")];
    let pairs: Vec<(String, i32)> = names.into_iter().zip([1, 2]).collect();
    println!("{pairs:?}");
    println!("{:?}", format!("x\0{}\0y", 1));

    let mut m: HashMap<String, usize> = HashMap::new();
    *m.entry("four".to_string()).or_insert_with_key(|k| k.len()) += 1;
    *m.entry("four".to_string()).or_insert_with_key(|k| k.len()) += 1;
    println!("{m:?}");

    let at = std::env::temp_dir().join(format!("clack-whole-types-{}", std::process::id()));
    let f = File::options().read(true).write(true).create(true).truncate(true).open(&at).unwrap();
    println!("{:?}", through(&f).unwrap());
    std::fs::remove_file(&at).unwrap();
}
