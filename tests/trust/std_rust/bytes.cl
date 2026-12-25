use std::collections::HashMap;
fn show(b: &[u8]) {
    match std::str::from_utf8(b) { Ok(s) => println!("ok {:?}", s), Err(e) => println!("{} | {:?} | {} {:?}", e, e, e.valid_up_to(), e.error_len()) }
    println!("{:?}", String::from_utf8_lossy(b));
}
fn main() {
    show("héllo".as_bytes());
    show(&[65, 0xff, 66]);
    show(&[65, 0xe2, 0x82]);
    show(&[0xf0, 0x9f, 0x41]);
    show(b"");
    println!("{:?}", String::from_utf8(vec![0xe2, 0x82, 0xac]));
    match String::from_utf8(vec![1, 0xc0]) { Ok(_) => println!("?"), Err(e) => { println!("{}", e); println!("{:?}", e.into_bytes()); } }
    let code = if show_code() { 3 } else { std::process::exit(9) };
    let m: HashMap<u8, u8> = HashMap::new();
    println!("{} {}", code, m.len());
    std::process::exit(code);
}
fn show_code() -> bool { true }
