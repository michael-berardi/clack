// CL4004
fn path() -> Option<String> { std::env::var("PATH").ok() }
fn take(s: String) -> usize { s.len() }
fn main() {
    let s = path().unwrap();
    let l = s.as_str();
    let n = take(s);
    println!("{} {}", n, l);
}
