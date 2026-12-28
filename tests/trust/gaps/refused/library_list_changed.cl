// CL4004
fn main() {
    let mut v = std::fs::read_dir(".").unwrap();
    let b = &v[0];
    v.clear();
    println!("{}", b);
}
