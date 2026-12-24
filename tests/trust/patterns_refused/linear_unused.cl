// CL4001
#[linear]
struct Hd { id: i64 }
struct W { h: Hd, n: i64 }
fn f(w: W) { let W { n, h: _ } = w; }
fn main() {}
