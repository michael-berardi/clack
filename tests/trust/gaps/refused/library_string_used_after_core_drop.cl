// CL4003
fn main() {
    let v = std::env::os();
    core::mem::drop(v);
    println!("{}", v.len());
}
