// CL4004
fn some() -> Option<String> { Some("abcd".to_string()) }
fn main() {
    let mut a = some().unwrap().replace("a", "b");
    let b = a.as_str();
    let c = if b.len() > 3 { &b[..3] } else { b };
    a.push_str("more");
    println!("{}", c);
}
