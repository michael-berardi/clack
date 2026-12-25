use std::fs;
fn all(path: &str) -> Result<usize, String> { let t = fs::read_to_string(path)?; let words: Vec<&str> = t.split(" ").collect(); let mut n = 0; for w in &words { n += w.trim().len(); } Ok(n) }
fn keep(path: &str) -> Vec<String> { let t = std::fs::read_to_string(path).unwrap(); let l = t.lines(); let mut v: Vec<String> = Vec::new(); for i in 0..l.len() { v.push(l[i].to_string()); } v }
fn first(path: &str) -> String { let t = std::fs::read_to_string(path).unwrap(); let l = t.lines(); l[0].to_string() }
fn main() {
    std::fs::write("lines2.tmp", "one two\nthree  four\n").unwrap();
    let mut back = std::fs::read_to_string("lines2.tmp").unwrap();
    let lines = back.lines();
    let n = lines.len(); let last = lines[n - 1].to_string();
    back.push_str("more");
    println!("{} {} {}", n, last, back.len());
    println!("{:?} {:?} {} {:?}", all("lines2.tmp"), keep("lines2.tmp"), first("lines2.tmp"), all("no such file").is_err());
    std::fs::remove_file("lines2.tmp").unwrap();
}
