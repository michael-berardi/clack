// CL4004
// rustc: E0502, what the method is called on is still lent while its argument is worked out.
struct P { name: String }
impl P { fn tag(&self, n: i64) -> String { format!("{} {}", self.name, n) } }
fn wipe(v: &mut Vec<String>) -> String { v.clear(); "z".to_string() }
fn wipe_p(v: &mut Vec<P>) -> i64 { v.clear(); 3 }
fn wipe_l(v: &mut Vec<Vec<String>>) -> String { v.clear(); "-".to_string() }
fn main() { let mut l = vec![vec![format!("a{}", 1), format!("b{}", 2)]]; println!("{} {}", l.last().unwrap().join(wipe_l(&mut l)), l.len()); }
