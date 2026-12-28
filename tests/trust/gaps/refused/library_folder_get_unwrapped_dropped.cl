// CL4004
fn main() {
    let v = std::fs::read_dir(".").unwrap();
    let b = v.get(0).unwrap();
    drop(v);
    println!("{}", b);
}
