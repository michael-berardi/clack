use std::io::{Read, Write};
use std::process::{Command, Stdio};
fn main() {
    let path = std::env::temp_dir().join("clack-stdio-into");
    let log = std::fs::File::create(&path).unwrap();
    let both = log.try_clone().unwrap();
    let mut command = Command::new("/bin/sh");
    command.args(["-c", "echo out; echo err >&2"]).stdin(Stdio::null()).stdout(both).stderr(log);
    println!("{}", command.status().unwrap().success());
    println!("{:?}", std::fs::read_to_string(&path).unwrap());
    let mut first = Command::new("echo").arg("hello").stdout(Stdio::piped()).spawn().unwrap();
    let out = first.stdout.take().unwrap();
    let second = Command::new("tr").args(["a-z", "A-Z"]).stdin(out).output().unwrap();
    first.wait().unwrap();
    print!("{}", String::from_utf8_lossy(&second.stdout));
    let from = Command::new("cat").stdin(Stdio::from(std::fs::File::open(&path).unwrap())).output().unwrap();
    println!("{}", from.stdout.len());
    let mut c = Command::new("cat").stdin(Stdio::piped()).stdout(Stdio::piped()).spawn().unwrap();
    c.stdin.take().unwrap().write_all(b"x").unwrap();
    let mut s = String::new(); c.stdout.take().unwrap().read_to_string(&mut s).unwrap(); c.wait().unwrap();
    println!("{s}");
    let _ = std::fs::remove_file(&path);
}
