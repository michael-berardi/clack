// CL4004
fn main() {
    let v = std::env::args();
    let b = v.last().unwrap();
    std::mem::drop(v);
    println!("{}", b.len());
}
