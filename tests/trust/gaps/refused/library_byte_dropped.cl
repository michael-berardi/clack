// CL4004
fn main() {
    let a = std::env::current_dir().unwrap();
    let b: &u8 = a.as_bytes().first().unwrap();
    drop(a);
    println!("{}", b);
}
