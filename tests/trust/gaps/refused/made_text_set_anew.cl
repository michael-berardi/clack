// CL4004
fn main() {
    let mut a = std::fs::read_to_string("/dev/null").map_err(|e| e.to_string()).unwrap();
    let b = &a[..];
    a = "new".to_string();
    println!("{}", b);
}
