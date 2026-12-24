#[derive(Clone, Debug)] struct PaneRow { pane: String, pid: i32, dead: bool, command: String }
#[derive(Debug)] struct Host { pid: i32 }
#[derive(Debug)] enum Source { Published(Host), Pane(Host) }
fn host(pid: i32) -> Result<Host, String> { Ok(Host { pid: pid + 1 }) }
fn same(a: &str, b: &str) -> bool { a == b }
fn pane_source(slot: u32, executable: &str, read: &dyn Fn(u32) -> Result<PaneRow, String>) -> Result<Host, String> {
    let no_host = |reason: String| format!("terminal {slot}: {reason}");
    let row = read(slot)?;
    if row.dead { return Err(no_host("exited".into())); }
    if !same(&row.command, executable) { return Err(no_host(format!("is {:?}, not {executable:?}", row.command))); }
    host(row.pid)
}
fn source(slot: u32, ex: Option<&str>, published: &dyn Fn(u32) -> Result<Host, String>, pane_row: &dyn Fn(u32) -> Result<PaneRow, String>) -> Result<Source, String> {
    let Some(executable) = ex else { return Ok(Source::Published(published(slot)?)); };
    Ok(Source::Pane(pane_source(slot, executable, pane_row)?))
}
fn main() {
    let row = PaneRow { pane: "%7".into(), pid: 4242, dead: false, command: "agy".into() };
    let read = |_: u32| Ok(row.clone());
    let none = |_: u32| -> Result<Host, String> { panic!("must not") };
    println!("{:?}", source(5, Some("agy"), &none, &read));
    let dead = |_: u32| Ok(PaneRow { dead: true, ..row.clone() });
    println!("{:?}", source(5, Some("agy"), &none, &dead));
    let two = |_: u32| Err("two".to_string()); println!("{:?}", source(5, Some("agy"), &none, &two)); let missing = |_: u32| Err("no".to_string()); println!("{:?}", source(5, None, &missing, &read));
    println!("{:?}", source(5, None, &|n| host(n as i32), &read)); println!("{}", row.pane);
}
