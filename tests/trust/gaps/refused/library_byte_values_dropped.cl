// CL4004
fn main() {
    let a = std::env::current_dir().unwrap();
    let b = a.bytes();
    drop(a);
    for x in b { println!("{}", x);
    }
}
