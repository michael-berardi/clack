struct G { name: String }
struct S { grant: Option<G>, n: i64 }
struct M { x: i64 }
fn status(s: &mut S, m: Option<&M>) -> Result<i64, String> { s.n += 1; m.map(|m| m.x + s.n).ok_or("no".into()) }
fn go(what: Option<&str>, m: Option<&M>) -> Result<Vec<i64>, String> {
    let lock = std::sync::Mutex::new(S { grant: None, n: 0 }); let mut state = lock.lock().map_err(|_| "x")?;
    match what { Some("end") => { state.grant = None; Ok(vec![status(&mut state, m)?]) } Some("status") => Ok(vec![4, status(&mut state, m)?]), _ => Err(format!("{}", state.grant.as_ref().map_or("none", |g| g.name.as_str()))) }
}
fn main() { println!("{:?} {:?} {:?}", go(Some("end"), Some(&M { x: 1 })), go(Some("status"), None), go(None, None)); }
