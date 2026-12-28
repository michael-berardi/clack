// CL4004
fn main() {
    let v = std::env::args();
    let b = v.first().unwrap();
    drop(v);
    println!("{}", b);
}
