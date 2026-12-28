// CL4004
fn main() {
    let a = std::env::args().next().unwrap();
    let r = &a;
    let b = r.as_str();
    std::mem::drop(a);
    println!("{}", b);
}
