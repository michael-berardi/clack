use std::os::unix::process::CommandExt;
use std::process::{Command, Stdio};
use std::sync::atomic::{AtomicUsize, Ordering};
static CALLS: AtomicUsize = AtomicUsize::new(0);
fn main() {
    let mut c = Command::new("/bin/sh"); c.arg("-c").arg("umask; echo $0").arg0("named");
    unsafe { c.pre_exec(|| { libc::umask(0o077); CALLS.fetch_add(1, Ordering::SeqCst); Ok(()) }); }
    let o = c.output().unwrap(); println!("{:?} {}", String::from_utf8_lossy(&o.stdout), CALLS.load(Ordering::SeqCst));
    let word = String::from("why"); let mut n = 0;
    let mut d = Command::new("/bin/echo"); d.stdout(Stdio::null()); unsafe { d.pre_exec(move || { n += word.len(); if n > 3 { return Err(std::io::Error::from_raw_os_error(1)); } Err(std::io::Error::new(std::io::ErrorKind::Other, "x")) }); }
    println!("{:?}", d.spawn().map(|_| ()).map_err(|e| e.raw_os_error()));
    println!("{:?}", d.status().map_err(|e| e.to_string()).is_err());
    let mut p = Command::new("/bin/sh"); p.args(["-c", "kill -s 0 -- -$$ && echo leads"]); p.process_group(0); println!("{:?}", String::from_utf8(p.output().unwrap().stdout).unwrap());
    let mut q = Command::new("/bin/cat"); unsafe { std::os::unix::process::CommandExt::pre_exec(&mut q, || { if libc::umask(0) == 0o777 { return Err(std::io::Error::last_os_error()); } Ok(()) }); } q.stdin(Stdio::null()); println!("{}", q.status().unwrap().success());
    let mut u = Command::new("/usr/bin/true"); u.uid(1); println!("{:?}", u.status().map_err(|e| e.kind()));
    let mut m = Command::new("/no/such"); println!("{:?}", m.exec().kind());
    println!("last"); let mut z = Command::new("/bin/sh"); z.args(["-c", "echo $0"]).arg0("new name"); let e = z.exec(); println!("never {}", e);
}
