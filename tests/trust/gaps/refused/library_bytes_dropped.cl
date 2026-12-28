// CL4004
fn main() {
    let a = std::env::current_dir().unwrap();
    let b = a.as_bytes();
    drop(a);
    println!("{:?}", b);
}
