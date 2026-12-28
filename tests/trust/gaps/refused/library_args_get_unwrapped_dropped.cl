// CL4004
fn main() {
    let v = std::env::args();
    let b = v.get(0).unwrap();
    drop(v);
    println!("{}", b);
}
