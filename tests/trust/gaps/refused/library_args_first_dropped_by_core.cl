// CL4004
fn main() {
    let v = std::env::args();
    let b = v.first().unwrap();
    core::mem::drop(v);
    println!("{}", b.len());
}
