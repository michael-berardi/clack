// Programs that are started on Windows: arguments that come out as they went in, batch files, variables, codes, streams and ends.
use std::io::{Read, Write};
use std::os::windows::process::CommandExt;
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    if let Some(what) = args.first() {
        match what.as_str() {
            "args" => for a in &args[1..] { println!("[{}]", a); },
            "copy" => { let mut b = Vec::new(); std::io::stdin().read_to_end(&mut b).unwrap(); std::io::stdout().write_all(&b).unwrap(); }
            "both" => for _ in 0..2000 { println!("{}", "o".repeat(99)); eprintln!("{}", "e".repeat(99)); },
            "wait" => std::thread::sleep(Duration::from_secs(60)),
            "code" => std::process::exit(args[1].parse::<i32>().unwrap()),
            "abort" => std::process::abort(),
            _ => println!("{:?} {:?} {:?}", std::env::var("Mixed_Case"), std::env::var("MIXED_CASE"), std::env::current_dir().unwrap().file_name()),
        }
        return;
    }
    let me = std::env::current_exe().unwrap();
    let odd = ["", "a b", "\"", "\\", "a\\\\b", "a\\\"b", "c:\\dir with space\\", "ü 世界 🎉", "%PATH%", "a&b|c>d", "tab\there", "'x'", "*.txt", "^"];
    let out = Command::new(&me).arg("args").args(odd).output().unwrap();
    let got = String::from_utf8(out.stdout).unwrap();
    println!("arguments {}", got == odd.iter().map(|a| format!("[{}]\n", a)).collect::<String>());

    let bat = std::env::temp_dir().join(format!("clack {}.bat", std::process::id()));
    std::fs::write(&bat, "@echo off\r\necho first %1\r\necho second %2\r\nexit /b 5\r\n").unwrap();
    let out = Command::new(&bat).args(["one", "two & three"]).output().unwrap();
    println!("batch {:?} {:?}", out.status.code(), String::from_utf8_lossy(&out.stdout));
    println!("batch {:?}", Command::new(&bat).arg("a\nb").output().map(|_| ()).map_err(|e| (e.kind(), e.to_string())));
    // The system drops a dot at the end of a name, so this is the same batch file, whose arguments are written for cmd.exe. No name has a quote.
    let out = Command::new(format!("{}.", bat.display())).args(["\"&echo bad", "x"]).output().unwrap();
    println!("batch. {:?} {:?}", out.status.code(), String::from_utf8_lossy(&out.stdout));
    println!("batch\" {:?}", Command::new("C:\\none\" & echo bad & rem \".bat").output().map(|_| ()).map_err(|e| (e.kind(), e.to_string())));
    std::fs::remove_file(&bat).unwrap();

    let out = Command::new(&me).arg("env").env("Mixed_Case", "1").env("MIXED_case", "2").current_dir("C:\\windows").output().unwrap();
    println!("{}", String::from_utf8_lossy(&out.stdout).trim().to_lowercase());
    for c in [0, 1, 259, -1] { let s = Command::new(&me).args(["code", &c.to_string()]).status().unwrap(); println!("{:?} {} {}", s.code(), s.success(), s); }
    println!("aborted {}", !Command::new(&me).arg("abort").stderr(Stdio::null()).status().unwrap().success());
    println!("{:?} {:?}", Command::new("no-such-program").spawn().map(|_| ()).map_err(|e| (e.kind(), e.to_string())), Command::new(&me).current_dir("C:\\no\\such").spawn().map(|_| ()).map_err(|e| e.raw_os_error()));

    // More than a pipe holds, both ways and in both streams at once.
    let mut child = Command::new(&me).arg("copy").stdin(Stdio::piped()).stdout(Stdio::piped()).spawn().unwrap();
    let mut to = child.stdin.take().unwrap(); let data: Vec<u8> = (0..1_000_000u32).map(|i| (i % 251) as u8).collect(); let sent = data.clone();
    let w = std::thread::spawn(move || to.write_all(&sent).is_ok());
    let out = child.wait_with_output().unwrap(); println!("piped {} {}", out.stdout == data, w.join().unwrap());
    let out = Command::new(&me).arg("both").output().unwrap(); println!("both {} {}", out.stdout.len(), out.stderr.len());

    let mut child = Command::new(&me).arg("wait").creation_flags(0x0800_0000).spawn().unwrap();
    println!("runs {:?}", child.try_wait().unwrap().is_none());
    let t = Instant::now(); child.kill().unwrap(); println!("killed {:?} {}", child.wait().unwrap().code(), t.elapsed() < Duration::from_secs(20));
    println!("again {}", child.kill().is_ok());

    let file = std::env::temp_dir().join(format!("clack-out-{}", std::process::id()));
    let f = std::fs::File::create(&file).unwrap();
    Command::new(&me).args(["args", "into a file"]).stdout(f).status().unwrap();
    println!("{:?}", std::fs::read_to_string(&file).unwrap()); std::fs::remove_file(&file).unwrap();
    let mut first = Command::new(&me).args(["args", "through"]).stdout(Stdio::piped()).spawn().unwrap();
    let out = Command::new(&me).arg("copy").stdin(first.stdout.take().unwrap()).output().unwrap(); first.wait().unwrap();
    println!("{:?}", String::from_utf8_lossy(&out.stdout));
    // lines for the system's shell, side by side
    println!("{}", std::process::run_batch("[{\"cmd\":\"echo a & echo \\\"b c\\\"\"},{\"cmd\":\"exit 3\",\"timeout_ms\":30000},{\"cmd\":\"cd\",\"cwd\":\"C:\\\\windows\"}]", 3).to_lowercase());  // the disk says `Windows`, wine `windows`
    println!("{}", std::process::shell("exit 4"));
}
