// CL4003
fn main() {
    let a = std::env::args();
    let v = a.first().unwrap().clone();
    std::mem::drop(v);
    println!("{}", v.len());
}
