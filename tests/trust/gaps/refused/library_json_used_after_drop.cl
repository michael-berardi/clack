// CL4003
fn main() {
    let v = std::json::parse("[]").unwrap();
    drop(v);
    println!("{}", v.len());
}
