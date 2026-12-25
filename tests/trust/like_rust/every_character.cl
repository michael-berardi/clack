// Upper and lower case and the kind of every character there is, and how `{:?}` writes it: one number over all of them, as Rust 1.97 gives it.
fn main() {
    let (mut h, mut n) = (1469598103934665603u64, 0u64);
    let mut add = |v: u64| { h = (h ^ v).wrapping_mul(1099511628211); n += 1; };
    for c in 0u32..0x110000 {
        if let Some(ch) = char::from_u32(c) {
            for u in ch.to_uppercase() { add(u as u64); }
            for u in ch.to_lowercase() { add(u as u64); }
            add((ch.is_alphabetic() as u64) | (ch.is_numeric() as u64) << 1 | (ch.is_uppercase() as u64) << 2 | (ch.is_lowercase() as u64) << 3 | (ch.is_whitespace() as u64) << 4);
        }
    }
    println!("{n} {h:x}");
    println!("{} {}", "ὒ ὔ ὖ ὗ ß ﬁ".to_uppercase(), "ΑΣ ΟΔΟΣ İ".to_lowercase());
    println!("{:?} {:?} {:?}", 'e', "e\u{301}\u{ad}\u{378}\u{e000}", '\u{301}');
}
