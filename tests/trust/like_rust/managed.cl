use std::cmp::Ordering;
#[derive(Debug, Clone)] enum Change { Installed, Held { version: String }, Updated { from: String }, Finished, Unchanged }
fn cmp(a: &str, b: &str) -> Result<Ordering, String> { Ok(a.cmp(b)) }
fn f(old: Option<String>, new: &str, held: bool, fin: bool) -> Result<(String, Change), String> {
    Ok(match old { None => (new.to_string(), Change::Installed), Some(o) => match cmp(new, &o)? { Ordering::Greater if held => (o.clone(), Change::Held { version: new.to_string() }), Ordering::Greater => { println!("u"); (new.to_string(), Change::Updated { from: o.clone() }) } _ => (o.clone(), if fin { Change::Finished } else { Change::Unchanged }) } })
}
fn main() { println!("{:?} {:?} {:?} {:?}", f(None, "1", false, false), f(Some("1".into()), "2", true, false), f(Some("1".into()), "2", false, false), f(Some("3".into()), "2", false, true)); }
