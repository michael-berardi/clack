use std::ffi::CString; use std::path::Path; use std::os::unix::ffi::OsStrExt;
fn f(p: &Path) -> std::io::Result<usize> { let c = CString::new(p.as_os_str().as_bytes())?; Ok(c.as_bytes().len()) }
fn main() { println!("{:?}", f(Path::new("ab"))); let e = f(Path::new("a\0b")).unwrap_err(); println!("{} {:?}", e, e.kind()); }
