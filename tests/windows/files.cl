// Files as Windows has them: read-only ones, long and foreign names, links, locks, and what is open while it is moved or removed.
use std::fs::{self, File, OpenOptions};
use std::io::{self, ErrorKind, Read, Seek, SeekFrom, Write};
use std::time::{Duration, SystemTime};

fn kind<T>(r: io::Result<T>) -> String { match r { Ok(_) => "ok".to_string(), Err(e) => format!("{:?} {:?}", e.kind(), e.raw_os_error()) } }

fn main() -> io::Result<()> {
    let dir = std::env::temp_dir().join(format!("clack-files-{}", std::process::id()));
    fs::create_dir_all(&dir)?;
    println!("again {} {}", kind(fs::create_dir(&dir)), kind(fs::create_dir_all(&dir)));
    println!("none {} {}", kind(File::open(dir.join("none"))), kind(File::open(dir.join("none").join("x"))));
    println!("{}", fs::read(dir.join("none")).unwrap_err());
    println!("folder {} {}", kind(fs::remove_file(&dir)), kind(fs::read(&dir)));

    let name = dir.join("Grüße 世界 🎉.txt");
    fs::write(&name, "one\r\ntwo\n")?;
    println!("{:?} {}", fs::read_to_string(&name)?, name.file_name().unwrap().to_string_lossy());
    println!("same {}", dir.join("GRÜSSE").exists() || !dir.join("grüße 世界 🎉.TXT").exists());
    let m = fs::metadata(&name)?;
    println!("{} {} {} {}", m.len(), m.is_file(), m.is_dir(), m.permissions().readonly());
    println!("{}", m.modified()?.elapsed().unwrap_or(Duration::ZERO) < Duration::from_secs(60) && m.created().is_ok());

    let mut p = m.permissions(); p.set_readonly(true); fs::set_permissions(&name, p)?;
    println!("readonly {}", fs::metadata(&name)?.permissions().readonly());  // that it cannot be written then wine as root does not know
    let mut p = fs::metadata(&name)?.permissions(); p.set_readonly(false); fs::set_permissions(&name, p)?;
    println!("again {}", kind(OpenOptions::new().write(true).open(&name)));

    // Longer than the 260 characters that the system's old functions take.
    let mut deep = dir.clone();
    for i in 0..8 { deep.push(format!("{}{}", i, "x".repeat(50))); }
    fs::create_dir_all(&deep)?;
    let far = deep.join("far.txt"); fs::write(&far, "far")?;
    println!("deep {} {:?} {}", far.as_os_str().len() > 400, fs::read_to_string(&far)?, fs::read_dir(&deep)?.count());
    fs::rename(&far, deep.join("moved.txt"))?;
    println!("moved {} {}", far.exists(), deep.join("moved.txt").exists());

    // What is open can be moved away and removed, as Rust opens it. (Something else in its place at once: only Windows itself, not wine.)
    let a = dir.join("a"); let b = dir.join("b");
    fs::write(&a, "from a")?; fs::write(&b, "from b")?;
    let mut held = File::open(&b)?;
    fs::rename(&b, dir.join("b2"))?; fs::remove_file(dir.join("b2"))?; fs::rename(&a, &b)?;
    let mut text = String::new(); held.read_to_string(&mut text)?;
    println!("{:?} {:?}", text, fs::read_to_string(&b)?);
    drop(held);

    let mut f = OpenOptions::new().read(true).write(true).create(true).truncate(true).open(&a)?;
    f.write_all(b"0123456789")?; f.seek(SeekFrom::Start(3))?; f.write_all(b"xy")?; f.set_len(7)?; f.seek(SeekFrom::End(-3))?;
    let mut text = String::new(); f.read_to_string(&mut text)?; println!("{:?} {}", text, f.metadata()?.len()); f.sync_all()?;
    let mut two = f.try_clone()?; two.seek(SeekFrom::Start(0))?; println!("one place {}", f.stream_position()?);
    let when = SystemTime::UNIX_EPOCH + Duration::new(1_000_000_000, 123_456_700);
    f.set_modified(when)?; println!("{}", fs::metadata(&a)?.modified()? == when);
    drop(f); drop(two);
    let mut f = OpenOptions::new().append(true).open(&a)?; f.write_all(b"+")?; f.write_all(b"-")?; drop(f);
    println!("{:?} {}", fs::read_to_string(&a)?, kind(OpenOptions::new().write(true).create_new(true).open(&a)));

    println!("copy {} {}", fs::copy(&a, dir.join("c"))?, fs::read_to_string(dir.join("c"))?);
    fs::hard_link(&a, dir.join("d"))?; fs::write(dir.join("d"), "both")?; println!("link {}", fs::read_to_string(&a)?);
    println!("whole {}", fs::canonicalize(&a)?.to_string_lossy().starts_with("\\\\?\\") && fs::canonicalize(dir.join(".").join("a"))? == fs::canonicalize(&a)?);
    println!("{}", kind(fs::canonicalize(dir.join("none"))));
    println!("not a folder {} {}", kind(fs::read_dir(&a)), kind(fs::remove_dir(&dir)));

    let mut names: Vec<String> = fs::read_dir(&dir)?.map(|e| e.map(|e| format!("{}{}", e.file_name().to_string_lossy(), if e.file_type().unwrap().is_dir() { "/" } else { "" }))).collect::<Result<_, _>>()?;
    names.sort(); println!("{}", names.iter().map(|n| if n.len() > 20 && n.starts_with('0') { "0x..".to_string() } else { n.clone() }).collect::<Vec<_>>().join(" "));

    // A folder with a separator at its end; a junction in it is taken away and what it points to stays.
    for end in ["\\", "/"] {
        let away = dir.join("away"); fs::create_dir_all(away.join("in").join("it"))?; fs::write(away.join("in").join("f"), "x")?;
        fs::create_dir_all(dir.join("kept"))?; fs::write(dir.join("kept").join("f"), "kept")?;
        let made = std::process::Command::new("cmd").args(["/c", "mklink", "/J"]).arg(away.join("in").join("to")).arg(dir.join("kept")).output()?;
        let there = away.join("in").join("to").join("f").exists();
        println!("away {} {} {}", made.status.success() == there, kind(fs::remove_dir_all(format!("{}{}", away.display(), end))), away.exists());
        println!("{}", fs::read_to_string(dir.join("kept").join("f"))?);
    }
    // A new file is not made where a link to nothing points. (Who may make links depends on the computer.)
    let to = dir.join("nothing"); let link = dir.join("link");
    let _ = std::os::windows::fs::symlink_file(&to, &link); let _ = File::create_new(&link);  // wine says that it made one
    println!("new {}", !to.exists());
    // A short name in a folder with a long one.
    let long = dir.join("y".repeat(230 - dir.as_os_str().len().min(200)));
    let back = std::env::current_dir()?;
    fs::create_dir_all(&long)?; std::env::set_current_dir(&long)?;
    fs::write("z".repeat(60), "far")?; println!("from here {}", fs::read_to_string("z".repeat(60))?);
    std::env::set_current_dir(&back)?;

    fs::remove_dir_all(&dir)?;
    println!("gone {} {}", dir.exists(), kind(fs::metadata(&dir)).starts_with(&format!("{:?}", ErrorKind::NotFound)));
    Ok(())
}
