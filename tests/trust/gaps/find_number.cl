// `sep` is a number, until the program also has a boxed closure: then find() is an Option and `sep < 1` is error CL3003.
// Without the last line of main this builds and prints 1.
fn main() {
    let text = "a=b".to_string();
    let sep = text.find("=");
    if sep < 1 { println!("none"); return; }
    println!("{}", sep);
    let f: Box<dyn Fn()> = Box::new(move || println!("x")); f();
}
