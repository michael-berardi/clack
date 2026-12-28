// CL4004
fn main() {
    let mut s = std::env::var("PATH").unwrap();
    let r = s.as_str();
    s.push_str("x");
    println!("{}", r);
}
