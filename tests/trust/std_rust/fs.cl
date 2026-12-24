use std::fs::{self, File, OpenOptions};
use std::io::{self, BufRead, BufReader, BufWriter, ErrorKind, Read, Seek, SeekFrom, Write};
use std::os::unix::fs::{MetadataExt, OpenOptionsExt, PermissionsExt};
use std::path::{Path, PathBuf};

fn save(path: &Path, text: &str) -> io::Result<()> {
    if let Some(dir) = path.parent() { fs::create_dir_all(dir)?; }
    let tmp = path.with_extension("tmp");
    {
        let mut f = OpenOptions::new().write(true).create(true).truncate(true).mode(0o600).open(&tmp)?;
        f.write_all(text.as_bytes())?;
        f.sync_all()?;
    }
    fs::rename(&tmp, path)
}

fn names(dir: &Path) -> io::Result<Vec<String>> {
    let mut out = Vec::new();
    for entry in fs::read_dir(dir)? {
        let entry = entry?;
        out.push(entry.file_name().to_string_lossy().into_owned());
    }
    out.sort();
    Ok(out)
}

fn count_lines(path: &Path) -> Result<usize, io::Error> {
    let file = File::open(path)?;
    let mut n = 0;
    for line in BufReader::new(file).lines() {
        let line = line?;
        if !line.trim().is_empty() { n += 1; }
    }
    Ok(n)
}

fn main() -> io::Result<()> {
    let dir = std::env::temp_dir().join(format!("clack-std-{}", std::process::id()));
    fs::create_dir_all(&dir)?;
    let file = dir.join("deep/one.txt");
    save(&file, "first\nsecond\n\nthird")?;
    println!("{}", fs::read_to_string(&file)?);
    println!("{}", count_lines(&file)?);
    let meta = fs::metadata(&file)?;
    println!("{} {} {} {:o}", meta.len(), meta.is_file(), meta.is_dir(), meta.permissions().mode() & 0o777);
    println!("{}", meta.modified().is_ok() && meta.mtime() > 0);
    fs::set_permissions(&file, fs::Permissions::from_mode(0o644))?;
    println!("{:o}", fs::metadata(&file)?.permissions().mode() & 0o777);
    let mut f = OpenOptions::new().append(true).open(&file)?;
    writeln!(f, " and {}", 4)?;
    drop(f);
    let mut f = File::open(&file)?;
    f.seek(SeekFrom::Start(6))?;
    let mut buf = [0u8; 6];
    f.read_exact(&mut buf)?;
    println!("{:?} {}", buf, f.stream_position()?);
    let mut rest = String::new();
    f.read_to_string(&mut rest)?;
    println!("{:?}", rest);
    println!("{}", f.read(&mut buf)?);
    match f.read_exact(&mut buf) { Ok(()) => println!("?"), Err(e) => println!("{} {:?}", e, e.kind()) }
    let mut bytes = Vec::new();
    File::open(&file)?.read_to_end(&mut bytes)?;
    println!("{}", bytes.len());
    println!("{}", fs::read(&file)?.len());
    {
        let mut w = BufWriter::new(File::create(dir.join("big"))?);
        for i in 0..5000 { write!(w, "{},", i)?; }
        w.flush()?;
    }
    println!("{}", fs::metadata(dir.join("big"))?.len());
    std::os::unix::fs::symlink(&file, dir.join("link"))?;
    println!("{} {}", fs::symlink_metadata(dir.join("link"))?.file_type().is_symlink(), fs::read_link(dir.join("link"))? == file);
    println!("{:?}", names(&dir)?);
    println!("{}", fs::copy(&file, dir.join("copy"))?);
    fs::hard_link(&file, dir.join("hard"))?;
    println!("{}", fs::metadata(&file)?.nlink());
    match File::open(dir.join("none")) {
        Ok(_) => println!("?"),
        Err(ref e) if e.kind() == ErrorKind::NotFound => println!("none"),
        Err(e) => return Err(e),
    }
    match OpenOptions::new().write(true).create_new(true).open(&file) {
        Ok(_) => println!("?"),
        Err(e) => println!("{} {:?} {:?}", e, e, e.raw_os_error()),
    }
    println!("{:?}", fs::remove_dir(&dir).map_err(|e| e.kind()));
    println!("{:?}", fs::create_dir(&dir).map_err(|e| e.kind()));
    println!("{:?}", fs::read_to_string(&dir).map_err(|e| e.kind()));
    fs::write(dir.join("bad"), [255u8, 254, 65])?;
    println!("{:?}", fs::read_to_string(dir.join("bad")).map_err(|e| e.to_string()));
    fs::write(dir.join("s"), "text")?;
    fs::write(dir.join("s"), String::from("more text"))?;
    println!("{}", fs::read_to_string(dir.join("s")).unwrap_or_default());
    fs::remove_file(dir.join("s"))?;
    println!("{} {}", dir.join("s").exists(), file.exists());
    println!("{}", dir.is_dir() && file.is_file() && !dir.join("x").is_dir());
    let real: PathBuf = fs::canonicalize(&dir)?;
    println!("{}", real.is_absolute());
    fs::remove_dir_all(&dir)?;
    println!("{}", dir.exists());
    let e = io::Error::new(ErrorKind::InvalidData, "bad header");
    println!("{} | {:?}", e, e);
    let e = io::Error::other(format!("n {}", 3));
    println!("{} {:?}", e, e.kind());
    let e: io::Error = ErrorKind::TimedOut.into();
    println!("{} {:?}", e, e);
    println!("{}", io::Error::from_raw_os_error(13));
    Ok(())
}
