// CL4004
fn main() {
    let a = std::env::current_dir().unwrap();
    let b = a.as_bytes();
    std::mem::drop(a);
    println!("{:?}", b);
}
