// CL4004
fn main() {
    let v = std::env::args();
    let b = v[0].as_str();
    drop(v);
    println!("{}", b);
}
