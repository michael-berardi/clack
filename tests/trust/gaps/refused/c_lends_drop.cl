// CL6001
struct Guard { name: String }
impl Drop for Guard { fn drop(&mut self) { println!("over: {}", self.name); } }
#[no_mangle] pub extern "C" fn keeps(guard: Guard) -> i64 { let kept = guard; kept.name.len() as i64 }
fn main() { println!("{}", unsafe { keeps(Guard { name: "x".to_string() }) }); }
