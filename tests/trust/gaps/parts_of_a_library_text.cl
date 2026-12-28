// A `String` of the library is one of its own without a type written, also what is made of it: parts of it are lent, not copied.
use std::fs;
fn some() -> Option<String> { Some("abcd ef".to_string()) }
fn head(s: &str) -> usize { if s.len() > 3 { 3 } else { s.len() } }
fn last_part(p: &str) -> Result<String, String> {
    let a = std::fs::canonicalize(p)?;
    let mut rest = a.as_str();
    while let Some(e) = rest.find("/") { rest = &rest[e + 1..]; }
    Ok(rest.to_string())
}

fn main() {
    // Where the program is, and what it was given.
    let a = std::env::current_dir().unwrap();
    let b = a.as_str();
    let c = if b.len() > 3 { &b[..3] } else { b };
    println!("{}", c.len() == head(b));
    for l in a.lines() { let c = if l.len() > 3 { &l[..3] } else { l }; println!("{}", a.starts_with(c)); }
    let a = std::env::current_dir().expect("a folder");
    let mut rest = &a[..];
    while let Some(e) = rest.find("/") { rest = &rest[e + 1..]; }
    println!("{}", a.ends_with(rest));
    let a = std::env::home_dir().unwrap();
    let c = if a.len() > 3 { &a[..3] } else { a.as_str() };
    println!("{}", c.len() == head(&a));
    let a = fs::canonicalize(".").unwrap();
    let mut rest = a.as_str();
    while let Some(e) = rest.find("/") { rest = &rest[e + 1..]; }
    println!("{} {}", a.ends_with(rest), last_part(".").unwrap() == rest);
    let a = std::env::args().nth(1).unwrap_or("d e f".to_string());
    let mut rest = &a[..];
    while let Some(e) = rest.find(" ") { rest = &rest[e + 1..]; }
    println!("{}", rest);
    let a = std::env::args().nth(1).unwrap_or_default();
    for l in a.lines() { let c = if l.len() > 3 { &l[..3] } else { l }; println!("{}", c); }
    let b = a.as_str(); let c = if b.len() > 3 { &b[..3] } else { b };
    println!("[{}]", c);
    let a = std::env::args().nth(1).unwrap_or_else(|| "one\nfour".to_string());
    for l in a.lines() { let c = if l.len() > 3 { &l[..3] } else { l }; println!("{}", c); }
    let a = std::env::args().next().unwrap();
    let b = a.as_str(); let c = if b.len() > 3 { &b[..3] } else { b };
    println!("{}", a.starts_with(c));
    for a in std::env::args() { let b = a.as_str(); let c = if b.len() > 3 { &b[..3] } else { b }; println!("{}", c.len()); }

    // Files and folders.
    let d = "parts_of_a_library_text.d";
    fs::create_dir_all(d).unwrap();
    let p = "parts_of_a_library_text.d/names.txt";
    fs::write(p, "first line\nab").unwrap();
    let a = fs::read_to_string(p).ok().unwrap_or_default();
    for l in a.lines() { let c = if l.len() > 3 { &l[..3] } else { l }; println!("{}", c); }
    let a = fs::read_to_string(p).map_err(|e| e.to_string()).unwrap();
    let mut rest = a.as_str();
    while let Some(e) = rest.find(" ") { rest = &rest[e + 1..]; }
    println!("{}", rest);
    let a = fs::read_dir(d).unwrap()[0].clone();
    let b = a.as_str(); let c = if b.len() > 5 { &b[..5] } else { b };
    println!("{}", c);
    let mut v = fs::read_dir(d).unwrap();
    v.push("a.b".to_string());
    for n in v { let c = if n.len() > 5 { &n[..5] } else { &n }; println!("{}", c); }
    fs::remove_dir_all(d).unwrap();

    // What is made of a text.
    let a = some().unwrap().replace("a", "b");
    let b = a.as_str(); let c = if b.len() > 3 { &b[..3] } else { b };
    println!("{}", c);
    let a = some().unwrap().to_uppercase();
    for l in a.lines() { let c = if l.len() > 3 { &l[..3] } else { l }; println!("{}", c); }
    let t = some().unwrap(); let a = t.replace("cd", " x ");
    let mut rest = &a[..];
    while let Some(e) = rest.find(" ") { rest = &rest[e + 1..]; }
    println!("{} {}", rest, t);
    let a = some().unwrap().clone();
    for l in a.lines() { let c = if l.len() > 3 { &l[..3] } else { l }; println!("{}", c); }
    let a = some().unwrap() + "gh";
    let b = a.as_str(); let c = if b.len() > 3 { &b[5..] } else { b };
    println!("{}", c);
    let r: Result<String, String> = Err("no".to_string());
    let a = r.unwrap_or_else(|e| e.replace("n", "zer"));
    for l in a.lines() { let c = if l.len() > 3 { &l[..3] } else { l }; println!("{}", c); }

    // It can go when nothing of it is used any longer.
    let a = std::env::temp_dir(); let n = a.trim().len(); drop(a); println!("{}", n > 0);
}
