use std::os::fd::{AsRawFd, FromRawFd};
use std::os::unix::ffi::OsStrExt;
use std::io::{Read, Write};
#[repr(C)] struct Pair { a: u8, b: u32, c: [u16; 3], d: i64 }

struct Entries { stream: *mut libc::DIR, finished: bool }
impl Entries { fn open(p: &str) -> Entries { let c = std::ffi::CString::new(p).unwrap(); let fd = unsafe { libc::open(c.as_ptr(), libc::O_RDONLY) }; Entries { stream: unsafe { libc::fdopendir(fd) }, finished: false } } }
impl Iterator for Entries {
    type Item = Result<std::ffi::OsString, String>;
    fn next(&mut self) -> Option<Self::Item> {
        use std::os::unix::ffi::OsStringExt;
        if self.finished { return None; }
        #[cfg(target_os = "macos")] let errno: *mut libc::c_int = unsafe { libc::__error() };
        #[cfg(target_os = "linux")] let errno: *mut libc::c_int = unsafe { libc::__errno_location() };
        loop {
            unsafe { *errno = 0; }
            let entry = unsafe { libc::readdir(self.stream) };
            if entry.is_null() { self.finished = true; return if unsafe { *errno } == 0 { None } else { Some(Err("incomplete".into())) }; }
            let name = unsafe { std::ffi::CStr::from_ptr((*entry).d_name.as_ptr()) }.to_bytes();
            if name == b"." || name == b".." { continue; }
            return Some(Ok(std::ffi::OsString::from_vec(name.to_vec())));
        }
    }
}
impl Drop for Entries { fn drop(&mut self) { unsafe { libc::closedir(self.stream); } } }
fn connect(path: &std::path::Path) -> Option<(std::os::unix::net::UnixStream, i32)> {
    let raw = unsafe { libc::socket(libc::AF_UNIX, libc::SOCK_STREAM, 0) };
    if raw < 0 { return None }
    let stream = unsafe { std::os::unix::net::UnixStream::from_raw_fd(raw) };
    let mut address: libc::sockaddr_un = unsafe { std::mem::zeroed() };
    let path = path.as_os_str().as_bytes();
    if path.len() >= address.sun_path.len() || path.contains(&0) { return None }
    address.sun_family = libc::AF_UNIX as libc::sa_family_t;
    #[cfg(target_os = "macos")] { address.sun_len = std::mem::size_of_val(&address) as u8; }
    unsafe { std::ptr::copy_nonoverlapping(path.as_ptr(), address.sun_path.as_mut_ptr().cast(), path.len()) };
    if unsafe { libc::connect(stream.as_raw_fd(), (&address as *const libc::sockaddr_un).cast(), std::mem::size_of_val(&address) as libc::socklen_t) } != 0 { return None }
    let mut pid: libc::pid_t = 0; let mut len = std::mem::size_of_val(&pid) as libc::socklen_t;
    #[cfg(target_os = "macos")] if unsafe { libc::getsockopt(stream.as_raw_fd(), 0, 2, (&mut pid as *mut libc::pid_t).cast(), &mut len) } != 0 { return None }
    Some((stream, pid))
}
fn main() {
    println!("{} {} {}", std::mem::size_of::<libc::sockaddr_un>() == if cfg!(target_os = "macos") { 106 } else { 110 }, std::mem::size_of::<Pair>(), std::mem::size_of::<libc::dirent>() == if cfg!(target_os = "macos") { 1048 } else { 280 });
    let dir = std::env::temp_dir().join(format!("lcs-{}", std::process::id())); std::fs::create_dir_all(&dir).unwrap(); let at = dir.join("s");
    let l = std::os::unix::net::UnixListener::bind(&at).unwrap();
    let t = std::thread::spawn(move || { let (mut s, _) = l.accept().unwrap(); s.read_exact(&mut [0u8; 1]).unwrap(); /* not gone before it was asked who it is */ s.write_all(b"hello").unwrap(); });
    let (mut s, pid) = connect(&at).unwrap(); s.write_all(b"?").unwrap(); let mut got = String::new(); s.read_to_string(&mut got).unwrap(); t.join().unwrap();
    println!("{} {}", got, pid == std::process::id() as i32 || cfg!(target_os = "linux"));
    println!("{}", connect(&dir.join("none")).is_none()); println!("{}", connect(&dir.join("x".repeat(200))).is_none());
    println!("{:?}", Entries::open(dir.to_str().unwrap()).collect::<Vec<_>>());
    let e = unsafe { libc::__error() }; unsafe { *e = 5; *e += 3; } println!("{}", unsafe { *e }); println!("{}", std::io::Error::last_os_error());
    let mut limit: libc::rlimit = unsafe { std::mem::zeroed() }; println!("{} {}", unsafe { libc::getrlimit(libc::RLIMIT_FSIZE, &mut limit) }, limit.rlim_cur > 0);
    let p: *const i32 = std::ptr::null(); println!("{}", p.is_null());
    std::fs::remove_dir_all(&dir).unwrap();
}
