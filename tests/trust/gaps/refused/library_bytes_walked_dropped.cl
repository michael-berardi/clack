// CL4004
fn main() {
    let a = std::env::current_dir().unwrap();
    let b = a.as_bytes().iter();
    drop(a);
    for x in b { println!("{}", x);
    }
}
