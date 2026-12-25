#[derive(Debug, Clone, PartialEq)]
struct Clock { at: u128, off: i128 }

fn rescale(frames: u64, to: u32, from: u32) -> u64 {
    ((frames as u128 * to as u128) / from as u128).min(u64::MAX as u128) as u64
}
fn total(v: &[u128]) -> u128 { let mut t: u128 = 0; for x in v { t += *x; } t }

fn main() {
    let ns = 1_798_000_000i128 * 1_000_000_000 + 7;
    println!("{} {:?} {}", ns, -ns, -ns / 1000);
    println!("{}", rescale(u64::MAX, 48000, 16000));
    println!("{}", rescale(9_000_000_000_000_000_000, 16000, 48000));
    let big: u128 = 1 << 100;
    println!("{} {:x} {:#b} {:>40}|{:<33}|{:040}", big, big, 5u128, big, 1u128 << 99, big);
    println!("{} {} {}", big >> 90, big % 1000, big / 3);
    println!("{:?}", Clock { at: big + 1, off: -5 });
    let mut c = Clock { at: 3, off: 4 }; c.at *= 5; c.off -= 9;
    println!("{:?} {}", c, c == c.clone());
    let mut v: Vec<u128> = vec![big, 1, 3]; v.push(2); v.sort();
    println!("{:?} {}", v, total(&v));
    println!("{} {}", (u64::MAX as u128 + 1) as u64, (big as f64) == 1267650600228229401496703205376.0);
    println!("{} {}", (3.9f64 * 1e20) as u128, (-1.5f64) as i128);
    println!("{} {}", 3u128.pow(60), (-2i128).pow(101));
    println!("{:?} {:?}", Some(7u128), (1i128, -2i128));
    println!("{} {}", 5i128 < -6, 5u128.max(9).min(8));
}
