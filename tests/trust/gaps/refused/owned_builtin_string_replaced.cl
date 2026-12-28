// CL4005
fn main() {
    let mut v = Vec::new();
    {
        let x = String::from("x");
        let mut s = std::env::var("PATH").unwrap();
        s = &x;
        v.push(s);
    }
    println!("{}", v.len());
}
