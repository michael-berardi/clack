// CL4004
fn main() {
    let v = std::fs::read_dir(".").unwrap();
    let b = v.get(0);
    drop(v);
    println!("{:?}", b);
}
