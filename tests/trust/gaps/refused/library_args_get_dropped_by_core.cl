// CL4004
fn main() {
    let v = std::env::args();
    let b = v.get(0).unwrap();
    core::mem::drop(v);
    println!("{}", b.len());
}
