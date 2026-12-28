// CL4004
fn main() {
    let v = std::env::args();
    let b = v.first();
    drop(v);
    println!("{:?}", b);
}
