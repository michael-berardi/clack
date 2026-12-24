use std::collections::HashMap;
use std::env;
use std::io::{self, BufRead, BufReader, Read, Write};
use std::os::unix::process::{CommandExt, ExitStatusExt};
use std::process::{Command, ExitStatus, Stdio};
use std::time::Duration;

fn run(program: &str, args: &[&str]) -> Result<String, String> {
    let out = match Command::new(program).args(args).output() {
        Ok(o) => o,
        Err(e) => return Err(format!("{}: {}", program, e)),
    };
    if !out.status.success() {
        return Err(format!("{} [{}] {}", program, out.status, String::from_utf8_lossy(&out.stderr).trim()));
    }
    Ok(String::from_utf8_lossy(&out.stdout).trim().to_string())
}
fn told(s: ExitStatus) -> String { format!("{:?} {:?} {}", s.code(), s.signal(), s) }

fn main() -> io::Result<()> {
    println!("{:?}", run("echo", &["a", "b c"]));
    println!("{:?}", run("sh", &["-c", "echo bad >&2; exit 3"]));
    println!("{:?}", run("/no/such/program", &[]));
    let mut child = Command::new("cat").stdin(Stdio::piped()).stdout(Stdio::piped()).spawn()?;
    {
        let mut to = child.stdin.take().unwrap();
        to.write_all(b"one\ntwo\n")?;
        writeln!(to, "{}", 3)?;
    }
    let from = child.stdout.take().expect("stdout");
    for line in BufReader::new(from).lines() { println!("> {}", line?); }
    println!("{}", told(child.wait()?));
    let status = Command::new("sh").arg("-c").arg("echo $ONE-$TWO-$PWD; exit 7").env("ONE", "1").env_remove("TWO").current_dir("/").status()?;
    println!("{}", told(status));
    let mut slow = Command::new("sleep").arg("30").stdin(Stdio::null()).stdout(Stdio::null()).stderr(Stdio::null()).spawn()?;
    println!("{:?} {}", slow.try_wait()?.is_none(), slow.id() > 1);
    slow.kill()?;
    println!("{}", told(slow.wait()?));
    let mut cmd = Command::new("sh");
    cmd.args(["-c", "echo out; echo err >&2"]).stdout(Stdio::piped()).stderr(Stdio::piped()).process_group(0);
    let mut child = cmd.spawn()?;
    let mut text = String::new();
    if let Some(mut out) = child.stdout.take() { out.read_to_string(&mut text)?; }
    if let Some(mut err) = child.stderr.take() { err.read_to_string(&mut text)?; }
    child.wait()?;
    println!("{:?}", text);
    let out = Command::new("env").env_clear().env("A", "x").output()?;
    println!("{:?}", String::from_utf8(out.stdout).unwrap());
    env::set_var("CLACK_STD_TEST", "yes");
    println!("{:?} {:?}", env::var("CLACK_STD_TEST"), env::var("CLACK_STD_NONE"));
    env::remove_var("CLACK_STD_TEST");
    println!("{} {:?}", env::var("CLACK_STD_TEST").is_err(), env::var_os("CLACK_STD_TEST"));
    println!("{}", env::args().count() == 1 && env::current_dir()?.is_absolute() && env::current_exe()?.exists());
    println!("{} {}", env::consts::OS.is_empty(), env::consts::ARCH.is_empty());
    let cmd = Command::new("ls");
    println!("{:?}", cmd.get_program());
    std::thread::sleep(Duration::from_millis(1));
    io::stdout().flush()?;
    let mut all: HashMap<String, i32> = HashMap::new();
    all.insert("k".to_string(), 1);
    println!("{:?}", all.get("k"));
    let mut line = String::new();
    println!("{}", io::stdin().lock().read_line(&mut line)?);
    io::stdout().flush()?;
    eprintln!("to stderr");
    std::process::exit(if line.is_empty() { 0 } else { 2 });
}
