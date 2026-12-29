// CL4004
fn main() {
    let v = std::env::args();
    let b = v.last().unwrap();
    core::mem::drop(v);
    println!("{}", b.len());
}
