// CL4004
fn main() {
    let v = std::fs::read_dir(".").unwrap();
    let b = v.first();
    drop(v);
    println!("{:?}", b);
}
