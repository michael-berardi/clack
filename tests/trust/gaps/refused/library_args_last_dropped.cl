// CL4004
fn main() {
    let v = std::env::args();
    let b = v.last();
    drop(v);
    println!("{:?}", b);
}
