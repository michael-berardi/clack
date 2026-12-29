// CL4003
fn main() {
    let v = std::env::args();
    drop(v);
    println!("{}", v.len());
}
