use serde::{Deserialize, Serialize};
use std::io::{Read, Write};
#[derive(Serialize, Deserialize, Debug, PartialEq)]
struct Block { text: String, n: Option<u32>, all: Vec<i64> }
fn wire_len(block: &Block) -> Option<usize> {
    struct Counter(usize);
    impl std::io::Write for Counter {
        fn write(&mut self, bytes: &[u8]) -> std::io::Result<usize> { self.0 += bytes.len(); Ok(bytes.len()) }
        fn flush(&mut self) -> std::io::Result<()> { Ok(()) }
    }
    let mut counter = Counter(0);
    serde_json::to_writer(&mut counter, block).ok()?;
    Some(counter.0)
}
struct Broken;
impl Write for Broken { fn write(&mut self, _: &[u8]) -> std::io::Result<usize> { Err(std::io::Error::new(std::io::ErrorKind::Other, "no room")) } fn flush(&mut self) -> std::io::Result<()> { Ok(()) } }
fn beat(text: &str) -> Result<Block, String> { serde_json::from_reader(text.as_bytes().take(40)).map_err(|e| format!("invalid: {e}")) }
fn main() {
    let b = Block { text: "héy".into(), n: Some(3), all: vec![1, -2] };
    println!("{:?}", wire_len(&b));
    let mut out: Vec<u8> = Vec::new();
    serde_json::to_writer(&mut out, &b).unwrap();
    out.write_all(b"\n").unwrap();
    serde_json::to_writer_pretty(&mut out, &b).unwrap();
    println!("{}", String::from_utf8(out.clone()).unwrap());
    let e = serde_json::to_writer(Broken, &b).unwrap_err();
    println!("{} {} {}", e, e.is_io(), e.is_syntax());
    let first: Block = serde_json::from_reader(&out[..out.iter().position(|c| *c == b'\n').unwrap()]).unwrap();
    println!("{}", first == b);
    println!("{:?}", beat("{\"text\":\"a\",\"n\":null,\"all\":[]}"));
    println!("{:?}", beat("{\"text\":\"a\",\"n\":null,\"all\":[1,2,3,4,5,6,7,8,9]}"));
    let v = serde_json::from_reader::<_, serde_json::Value>("[1, 2]".as_bytes()).unwrap();
    println!("{}", v[1]);
}
