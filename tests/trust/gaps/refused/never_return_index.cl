// CL3003
// Indexing a Vec produces a value, not !
fn bad() -> ! { let x: Vec<i64> = vec![7]; x[0] }
fn main() { bad(); }
