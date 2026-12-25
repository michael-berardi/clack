fn main() {
    let mut s = "hello".to_string(); s.retain(|c| c != 'l'); println!("{}", s);
    let mut s = "h\u{e9}llo".to_string(); let d: String = s.drain(1..3).collect(); for c in s.drain(..1) { println!("{}", c); } println!("{} {}", d, s);
    let n = String::with_capacity(10); println!("{} {}", n.capacity() >= 10, String::new().capacity());
    let mut b = [0u8; 4]; println!("{} {:?}", 'é'.encode_utf8(&mut b).len(), 'x'.encode_utf8(&mut [0; 1]));  println!("{:?}", b);
    println!("{:?} {:?}", String::from_utf16(&[104, 105]).unwrap(), String::from_utf16(&[0xD800]).is_err());
    println!("{} {}", String::from_utf16_lossy(&[104, 0xDC00]), "a.b,c".replace(['.', ','], " "));
    let mut v = vec![5, 1, 4]; v.select_nth_unstable(1); println!("{}", v[1]); v.rotate_right(1); println!("{:?}", v.len());
}
