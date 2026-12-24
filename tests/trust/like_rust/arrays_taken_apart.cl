fn vals() -> Option<[i32; 3]> { Some([1, 2, 3]) }
fn main() { let r = vals().unwrap(); let [a, b, c] = r; println!("{a} {b} {c}"); let q = [4, 5]; let [d, e] = q; println!("{}", d + e); let [f, ..] = r; println!("{f}"); }
