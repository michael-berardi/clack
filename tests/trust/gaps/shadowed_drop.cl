fn drop(v: &Vec<String>) -> usize { v.len() }
mod mem {
    pub fn drop(v: &Vec<String>) -> usize { v.len() }
}
fn main() {
    let v = std::env::args();
    let b = v.first().unwrap();
    assert_eq!(drop(&v), v.len());
    assert_eq!(mem::drop(&v), v.len());
    assert!(!b.is_empty());
    std::mem::drop(v);
    println!("done");
}
