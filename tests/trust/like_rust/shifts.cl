fn bit(n: usize) -> u8 { 128 >> (n % 8) }
fn mask(n: u32) -> u64 { !0 << n }
fn both(n: usize) -> u16 { (1 << n) | (1 << (n + 1)) }
fn takes(x: u8) -> u8 { x }
struct S { m: u8 }
fn main() {
    let n: usize = 2; let mask8: u8 = 128 >> (n % 8); let k: u32 = 3;
    println!("{} {} {} {}", mask8, bit(3), mask(60), both(2));
    println!("{} {}", takes(1 << n), S { m: 0x80 >> k }.m);
    let v: Vec<u8> = (0..8usize).map(|i| 1 << i).collect(); println!("{:?}", v);
    let b = [0b1010_0000u8]; println!("{} {}", b[0] & (0x80 >> n) != 0, b[0] & (1 << (7 - n)) != 0);
    let w = 1i64 << k; let z = 1 << n; println!("{} {}", w, z); let mut acc = 0u32; for i in 0..4usize { acc |= 1 << (i * 2); } println!("{}", acc);
}
