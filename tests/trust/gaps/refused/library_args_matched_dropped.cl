// CL4004
fn main() {
    let v = std::env::args();
    let b = match v.first() { Some(x) => x, None => return };
    drop(v);
    println!("{}", b);
}
