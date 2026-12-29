// CL4004
fn main() {
    let v = std::env::args();
    let b = v.first().unwrap();
    std::mem::drop(v);
    println!("{}", b.len());
}
