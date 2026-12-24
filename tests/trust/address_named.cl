#[axiom] extern "C" { fn getentropy(p: *mut u8, n: usize) -> i32; fn strlen(p: *const u8) -> usize; fn strncmp(a: *const u8, b: *const u8, n: usize) -> i32; }
fn fill(b: &mut [u8]) -> i32 { let n = b.len(); let p = if b.is_empty() { std::ptr::null_mut() } else { b.as_mut_ptr().cast() }; let r = unsafe { getentropy(p, n) }; if r == 0 { n as i32 } else { -1 } }
fn main() {
    let mut b = [0u8; 16]; println!("{} {}", fill(&mut b), b.iter().any(|x| *x != 0)); println!("{}", fill(&mut []));
    let t = b"abc\0"; println!("{}", unsafe { strlen(t.as_ptr()) }); let n = unsafe { strlen(t.as_ptr()) }; println!("{}", n);
    let a = b"abd\0"; let x = t.as_ptr(); let y = a.as_ptr(); let same = unsafe { strncmp(x, y, 2) }; println!("{}", same == 0);
    let q = a.as_ptr(); unsafe { strlen(q) };
}
