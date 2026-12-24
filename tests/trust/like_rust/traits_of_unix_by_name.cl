use std::ffi::{OsStr, OsString};
use std::os::unix::ffi::{OsStrExt, OsStringExt};
use std::os::unix::fs::{MetadataExt, PermissionsExt};
use std::path::Path;
fn main() -> std::io::Result<()> {
    let s = OsStr::new("abc");
    println!("{} {}", OsStrExt::as_bytes(s).len(), s.as_bytes()[1]);
    let o: OsString = OsStringExt::from_vec(vec![104, 105]);
    println!("{:?} {:?}", o, OsStringExt::into_vec(o.clone()));
    let p: std::fs::Permissions = PermissionsExt::from_mode(0o640);
    println!("{:o}", PermissionsExt::mode(&p));
    let q = std::fs::Permissions::from_mode(0o600);
    println!("{:o}", q.mode());
    let m = std::fs::metadata(Path::new("/"))?;
    println!("{} {}", MetadataExt::uid(&m), m.uid());
    println!("{:?}", <OsStr as OsStrExt>::from_bytes(b"xy"));
    Ok(())
}
