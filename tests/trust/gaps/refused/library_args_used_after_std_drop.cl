// CL4003
fn main() {
    let v = std::env::args();
    std::mem::drop(v);
    println!("{}", v.len());
}
