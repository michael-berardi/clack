// Programs that are started: what they print and answer, their folder and environment, and those that cannot be.
use std::process::{Command, Stdio}; use std::io::{Read, Write};
fn show(n: &str, r: std::io::Result<std::process::Output>) { match r { Ok(o) => println!("{} {:?} {:?} {:?}", n, o.status.code(), String::from_utf8_lossy(&o.stdout), String::from_utf8_lossy(&o.stderr)), Err(e) => println!("{} err {:?}", n, e.kind()) } }
fn main() {
    show("echo", Command::new("echo").arg("a b").output());
    show("path", Command::new("/bin/sh").args(["-c", "echo out; echo err >&2; exit 3"]).output());
    show("none", Command::new("/no/such/program").output());
    show("none2", Command::new("no-such-program-x").output());
    show("noexec", Command::new("/etc/hosts").output());
    show("dir", Command::new("/bin/pwd").current_dir("/usr").output());
    show("baddir", Command::new("/bin/pwd").current_dir("/no/dir").output());
    show("env", Command::new("/bin/sh").args(["-c", "echo $A-$HOME"]).env("A", "1").env_remove("HOME").output());
    show("clear", Command::new("/usr/bin/env").env_clear().env("Z", "9").output());
    show("nameenv", Command::new("sh").args(["-c", "echo $A"]).env("A", "2").output());
    show("sig", Command::new("/bin/sh").args(["-c", "kill -9 $$"]).output());
    show("pipe", Command::new("/bin/sh").args(["-c", "yes | head -1"]).output());
    let mut c = Command::new("/bin/cat").stdin(Stdio::piped()).stdout(Stdio::piped()).spawn().unwrap(); c.stdin.take().unwrap().write_all(b"in and out").unwrap(); let mut s = String::new(); c.stdout.take().unwrap().read_to_string(&mut s).unwrap(); println!("{} {:?}", s, c.wait().unwrap().code());
    let s = Command::new("/bin/sh").args(["-c", "exit 7"]).stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::null()).status().unwrap(); println!("{:?} {}", s.code(), s.success());
    let mut k = Command::new("/bin/sleep").arg("30").spawn().unwrap(); println!("{:?}", k.try_wait().unwrap().is_none()); k.kill().unwrap(); println!("{:?}", k.wait().unwrap().code());
}
