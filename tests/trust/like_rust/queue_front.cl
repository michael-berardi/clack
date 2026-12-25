// Taking from the front of a long queue costs what is taken, not what stays: 20000 times from a million here.
use std::collections::VecDeque;
fn main() {
    let mut tail: VecDeque<u8> = VecDeque::new();
    tail.extend(vec![7u8; 1 << 20].iter().copied());
    let mut seen = 0usize;
    for i in 0..20000usize { seen += tail.drain(..1).count(); tail.push_back((i % 251) as u8); }
    let middle: Vec<u8> = tail.drain(3..6).collect();
    println!("{} {} {:?} {} {:?}", seen, tail.len(), middle, tail[0], tail.back());
}
