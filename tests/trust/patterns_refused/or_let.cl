// CL3004
struct P { a: i64, s: String }
fn f(r: Option<Result<i64, i64>>) -> i64 { let (Some(Ok(n)) | Some(Err(n))) = r; n }
fn main() {}
