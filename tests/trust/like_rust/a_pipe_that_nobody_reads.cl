use std::io::Write;
use std::process::{Command, Stdio};
fn main() {
    let mut c = Command::new("/bin/sleep"); c.arg("30").stdin(Stdio::piped());
    let mut child = c.spawn().unwrap(); let mut stdin = child.stdin.take().unwrap();
    let w = std::thread::spawn(move || stdin.write_all(&vec![7u8; 1_000_000]));
    std::thread::sleep(std::time::Duration::from_millis(50)); child.kill().unwrap(); child.wait().unwrap();
    println!("{:?}", w.join().unwrap().map_err(|e| e.kind()));
}
