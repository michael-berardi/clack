use std::io::{BufRead, BufReader, Read};
fn rd<R: Read>(mut from: R) -> usize { let mut all: Vec<u8> = Vec::new(); match from.read_to_end(&mut all) { Ok(_) => all.len(), Err(_) => 0 } }
fn lines(from: impl BufRead) -> Vec<String> { from.lines().map(|l| l.unwrap()).collect() }
fn main() {
    let v = b"one\ntwo\nthree".to_vec();
    println!("{} {} {}", rd(&v[..2]), rd(&v[4..]), rd(v.as_slice()));
    println!("{:?}", lines(&v[4..]));
    for l in BufReader::new(&v[..]).lines() { println!("{}", l.unwrap()); }
    println!("{}", rd(&b"static"[..]));
    println!("{}", v.len());
}
