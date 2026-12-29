// CL4003
fn main() {
    let v = std::encoding::hex::decode("ff").unwrap();
    mem::drop(v);
    println!("{}", v.len());
}
