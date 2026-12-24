use std::ffi::{CStr, CString};
use std::fs::File;
use std::io;
use std::mem::MaybeUninit;
use std::os::fd::{AsFd, AsRawFd, BorrowedFd, FromRawFd, IntoRawFd, OwnedFd};
struct Dir(OwnedFd);
fn cstring(b: &[u8]) -> io::Result<CString> { CString::new(b).map_err(|_| io::Error::new(io::ErrorKind::InvalidInput, "path contains NUL")) }
impl Dir {
    fn open(p: &str) -> io::Result<Self> {
        let c = cstring(p.as_bytes())?;
        let fd = unsafe { libc::open(c.as_ptr(), libc::O_RDONLY | libc::O_DIRECTORY | libc::O_CLOEXEC) };
        if fd < 0 { return Err(io::Error::last_os_error()); }
        Ok(Self(unsafe { OwnedFd::from_raw_fd(fd) }))
    }
    fn is_dir(&self, name: &[u8]) -> io::Result<bool> {
        let name = cstring(name)?;
        let mut stat = MaybeUninit::<libc::stat>::zeroed();
        if unsafe { libc::fstatat(self.0.as_raw_fd(), name.as_ptr(), stat.as_mut_ptr(), libc::AT_SYMLINK_NOFOLLOW) } < 0 { return Err(io::Error::last_os_error()); }
        let stat = unsafe { stat.assume_init() };
        Ok((stat.st_mode as libc::mode_t & libc::S_IFMT) == libc::S_IFDIR)
    }
    fn names(&self) -> io::Result<Vec<Vec<u8>>> {
        let duplicate = unsafe { libc::fcntl(self.0.as_raw_fd(), libc::F_DUPFD_CLOEXEC, 0) };
        if duplicate < 0 { return Err(io::Error::last_os_error()); }
        let directory = unsafe { libc::fdopendir(duplicate) };
        if directory.is_null() { unsafe { libc::close(duplicate); } return Err(io::Error::last_os_error()); }
        let mut names = Vec::new();
        loop {
            unsafe { *libc::__error() = 0; }
            let entry = unsafe { libc::readdir(directory) };
            if entry.is_null() {
                let error = unsafe { *libc::__error() };
                let closed = unsafe { libc::closedir(directory) };
                if error != 0 { return Err(io::Error::from_raw_os_error(error)); }
                if closed != 0 { return Err(io::Error::last_os_error()); }
                break;
            }
            let name = unsafe { CStr::from_ptr((*entry).d_name.as_ptr()) }.to_bytes().to_vec();
            if name != b"." && name != b".." { names.push(name); }
        }
        Ok(names)
    }
}
fn stat_at(d: &File, name: &str) -> io::Result<libc::stat> {
    let name = cstring(name.as_bytes())?;
    let mut stat = std::mem::MaybeUninit::uninit();
    if unsafe { libc::fstatat(d.as_raw_fd(), name.as_ptr(), stat.as_mut_ptr(), libc::AT_SYMLINK_NOFOLLOW) } != 0 { return Err(io::Error::last_os_error()); }
    Ok(unsafe { stat.assume_init() })
}
fn home() -> Option<String> {
    unsafe {
        let mut entry: libc::passwd = std::mem::zeroed();
        let mut result = std::ptr::null_mut();
        let mut buffer = vec![0u8; 16384];
        if libc::getpwuid_r(libc::geteuid(), &mut entry, buffer.as_mut_ptr().cast(), buffer.len(), &mut result) != 0 || result.is_null() || entry.pw_dir.is_null() { return None; }
        let home = CStr::from_ptr(entry.pw_dir).to_bytes();
        (!home.is_empty()).then(|| String::from_utf8_lossy(home).into_owned())
    }
}
fn is_open(fd: i32) -> bool { unsafe { libc::fcntl(fd, libc::F_GETFD) != -1 } }
fn number(b: BorrowedFd<'_>) -> i32 { b.as_raw_fd() }
fn main() {
    let root = std::env::temp_dir().join(format!("lc-{}", std::process::id())); std::fs::create_dir_all(root.join("sub")).unwrap(); std::fs::write(root.join("f.txt"), "hello").unwrap();
    let d = Dir::open(root.to_str().unwrap()).unwrap();
    println!("{:?} {:?} {}", d.is_dir(b"sub").unwrap(), d.is_dir(b"f.txt").unwrap(), d.is_dir(b"none").unwrap_err());
    let mut n = d.names().unwrap(); n.sort(); for x in &n { println!("{}", String::from_utf8_lossy(x)); }
    let f = File::open(&root).unwrap(); let s = stat_at(&f, "f.txt").unwrap(); println!("{} {}", s.st_size, s.st_mode & libc::S_IFMT == libc::S_IFREG);
    println!("{}", stat_at(&f, "gone").is_err());
    println!("{}", home() == std::env::var("HOME").ok());
    let mut now = MaybeUninit::<libc::timespec>::uninit();
    println!("{}", unsafe { libc::clock_gettime(libc::CLOCK_THREAD_CPUTIME_ID, now.as_mut_ptr()) }); let now = unsafe { now.assume_init() }; println!("{}", now.tv_sec >= 0 && now.tv_nsec > 0);
    let mut st: libc::statfs = unsafe { std::mem::zeroed() }; let c = CString::new("/").unwrap(); println!("{}", unsafe { libc::statfs(c.as_ptr(), &mut st) }); println!("{}", st.f_bavail as u64 * st.f_bsize as u64 > 0);
    let fd = d.0.as_raw_fd(); println!("{}", is_open(fd)); drop(d); println!("{}", is_open(fd));
    let o = OwnedFd::from(f); let k = o.as_raw_fd(); println!("{} {}", number(o.as_fd()) == k, is_open(k));
    let o2 = o.try_clone().unwrap(); let k2 = o2.as_raw_fd(); println!("{}", k2 != k); drop(o2); println!("{} {}", is_open(k), is_open(k2));
    let file: File = o.into(); println!("{}", file.metadata().unwrap().is_dir()); let raw = file.into_raw_fd(); println!("{}", is_open(raw)); { let _again = unsafe { OwnedFd::from_raw_fd(raw) }; } println!("{}", is_open(raw));
    let (a, b) = std::os::unix::net::UnixStream::pair().unwrap(); let a: OwnedFd = a.into(); let mut a = std::os::unix::net::UnixStream::from(a); let mut b = b; { use std::io::{Read, Write}; a.write_all(b"hey").unwrap(); drop(a); let mut t = String::new(); b.read_to_string(&mut t).unwrap(); println!("{}", t); }
    let mut m = MaybeUninit::<i64>::uninit(); m.write(5); println!("{}", unsafe { m.assume_init() }); let z: i32 = unsafe { MaybeUninit::zeroed().assume_init() }; println!("{}", z); let w = MaybeUninit::new(String::from("kept")); println!("{}", unsafe { w.assume_init() });
    std::fs::remove_dir_all(&root).unwrap();
}
