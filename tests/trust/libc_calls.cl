// library/libc used as a program uses it; test_libc.sh runs it in an empty folder that has a listening socket `sock`.
fn check(what: &str, good: bool) {
    if good { println!("ok {}", what); } else { println!("FAIL {}", what); }
}
// A signal can arrive in the middle of anything, so the handler only leaves, with the signal's number: no text, no memory.
fn on_signal(sig: i32) {
    unsafe { libc::_exit(sig + 40); }
}
fn text_at(address: *const libc::c_char) -> String {
    unsafe {
        let n = libc::strlen(address);
        let mut bytes = vec![0u8; n];
        libc::memcpy(&mut bytes, address, n);
        let mut text = String::new();
        for b in bytes { text.push(b as char); }  // the names here are ASCII
        return text;
    }
}
fn files(dir: &str) {
    unsafe {
        let top = libc::open(dir, libc::O_RDONLY | libc::O_DIRECTORY | libc::O_CLOEXEC, 0);
        check("open a folder", top >= 0);
        check("mkdirat", libc::mkdirat(top, "in", 448) == 0);
        let fd = libc::openat(top, "f", libc::O_WRONLY | libc::O_CREAT | libc::O_EXCL | libc::O_NOFOLLOW, 384);
        check("openat", fd >= 0);
        check("errno of a file that is there", libc::openat(top, "f", libc::O_CREAT | libc::O_EXCL, 384) < 0 && libc::errno() == libc::EEXIST);
        libc::set_errno(0);
        check("set_errno", libc::errno() == 0);
        let data: Vec<u8> = vec![104u8, 101u8, 108u8, 108u8, 111u8];
        check("write", libc::write(fd, &data, 5) == 5);
        check("fsync", libc::fsync(fd) == 0);
        check("flock", libc::flock(fd, libc::LOCK_EX | libc::LOCK_NB) == 0 && libc::flock(fd, libc::LOCK_UN) == 0);
        check("fchmod", libc::fchmod(fd, 256) == 0);
        check("close", libc::close(fd) == 0);
        let mut st = libc::stat::zeroed();
        check("fstatat", libc::fstatat(top, "f", &mut st, libc::AT_SYMLINK_NOFOLLOW) == 0);
        check("size, mode and owner", st.st_size == 5 && (st.st_mode & libc::S_IFMT) == libc::S_IFREG && (st.st_mode & 511) == 256 && st.st_uid == libc::geteuid());
        let mut now = libc::timespec::zeroed();
        check("clock_gettime", libc::clock_gettime(libc::CLOCK_THREAD_CPUTIME_ID, &mut now) == 0 && now.tv_nsec < 1000000000);
        check("time of the file", st.st_mtime > 1700000000);
        check("access", libc::access(dir, libc::W_OK | libc::X_OK) == 0);
        check("symlinkat", libc::symlinkat("f", top, "l") == 0);
        check("a link is one", libc::fstatat(top, "l", &mut st, libc::AT_SYMLINK_NOFOLLOW) == 0 && (st.st_mode & libc::S_IFMT) == libc::S_IFLNK);
        check("O_NOFOLLOW", libc::openat(top, "l", libc::O_RDONLY | libc::O_NOFOLLOW, 0) < 0 && libc::errno() == libc::ELOOP);
        check("linkat", libc::linkat(top, "f", top, "g", 0) == 0);
        check("renameat", libc::renameat(top, "g", top, "h") == 0);
        check("unlinkat", libc::unlinkat(top, "h", 0) == 0 && libc::unlinkat(top, "in", libc::AT_REMOVEDIR) == 0);
        check("stat of nothing", libc::stat("/no/such/file", &mut st) != 0 && libc::errno() == libc::ENOENT);
        check("stat as a pointer", libc::stat(dir.as_ptr(), &mut st as *mut libc::stat) == 0 && st.st_nlink > 0);
        check("stat", libc::stat(dir, &mut st) == 0 && (st.st_mode & libc::S_IFMT) == libc::S_IFDIR);
        let fifo = format!("{}/fifo", dir);
        check("mkfifo", libc::mkfifo(&fifo, 384) == 0);
        let list = libc::openat(top, ".", libc::O_RDONLY | libc::O_DIRECTORY, 0);
        let listing = libc::fdopendir(list);
        check("fdopendir", !listing.is_null());
        let mut seen = 0;
        loop {
            let entry = libc::readdir(listing);
            if entry.is_null() { break; }
            let name = text_at(libc::d_name(entry));
            if name == "f" || name == "l" || name == "fifo" { seen += 1; }
        }
        check("readdir", seen == 3);
        check("closedir", libc::closedir(listing) == 0);
        check("statfs", { let mut fs = libc::statfs::zeroed(); libc::statfs(dir, &mut fs) == 0 && fs.f_bsize > 0 && fs.f_bavail <= fs.f_blocks });
        let before = libc::umask(63);
        check("umask", libc::umask(before) == 63);
        let pattern = format!("{}/tXXXXXX", dir);
        let mut template: Vec<u8> = Vec::new();
        for b in pattern.bytes() { template.push(b); }
        template.push(0u8);
        check("mkdtemp", libc::mkdtemp(&mut template) != 0);
        check("close the folder", libc::close(top) == 0);
    }
}
fn pipes() {
    unsafe {
        let mut fds: Vec<i32> = vec![0i32, 0i32];
        check("pipe", libc::pipe(&mut fds) == 0 && fds[0] > 0 && fds[1] > fds[0]);
        let flags = libc::fcntl(fds[0], libc::F_GETFL, 0);
        check("fcntl", flags >= 0 && libc::fcntl(fds[0], libc::F_SETFL, flags | libc::O_NONBLOCK) == 0);
        let mut got = vec![0u8; 4];
        check("a read that would wait", libc::read(fds[0], &mut got, 4) < 0 && libc::errno() == libc::EWOULDBLOCK);
        let data: Vec<u8> = vec![1u8, 2u8];
        check("write to the pipe", libc::write(fds[1], &data, 2) == 2);
        let mut wait = libc::pollfd { fd: fds[0], events: libc::POLLIN, revents: 0 };
        check("poll", libc::poll(&mut wait, 1, 1000) == 1 && (wait.revents & libc::POLLIN) != 0);
        check("read", libc::read(fds[0], &mut got, 4) == 2 && got[1] == 2);
        let copy = libc::fcntl(fds[0], libc::F_DUPFD_CLOEXEC, 100);
        check("F_DUPFD_CLOEXEC", copy >= 100);
        libc::close(copy);
        libc::close(fds[0]);
        libc::close(fds[1]);
    }
}
fn processes() {
    unsafe {
        check("who", libc::getuid() == libc::geteuid() && libc::getppid() > 0 && libc::getpgid(0) > 0);
        check("pthread_self", libc::pthread_self() != 0);
        let child = libc::fork();
        if child == 0 {
            libc::setsid();  // a group of its own, so that the signal reaches nothing else
            libc::signal(libc::SIGHUP, on_signal);
            libc::kill(0, libc::SIGHUP);
            libc::_exit(7);
        }
        let mut status: libc::c_int = 0;
        let mut done = libc::waitpid(child, &mut status, 0);
        while done < 0 && libc::errno() == libc::EINTR { done = libc::waitpid(child, &mut status, 0); }
        check("fork, signal, kill, _exit and waitpid", done == child && status == (libc::SIGHUP + 40) * 256);
        check("no child is left", libc::waitpid(child, &mut status, libc::WNOHANG) < 0 && libc::errno() == libc::ECHILD);
        let mut entry = libc::passwd::zeroed();
        let mut room = vec![0u8; 4096];
        let mut result: *mut libc::passwd = std::ptr::null_mut();
        check("getpwuid_r", libc::getpwuid_r(libc::getuid(), &mut entry, &mut room, 4096, &mut result) == 0 && !result.is_null());
        check("the home folder", text_at(entry.pw_dir).starts_with("/"));
    }
}
fn sockets(dir: &str) {
    unsafe {
        let fd = libc::socket(libc::AF_UNIX, libc::SOCK_STREAM, 0);
        check("socket", fd >= 0);
        let mut address = std::mem::zeroed::<libc::sockaddr_un>();
        address.sun_family = libc::AF_UNIX as libc::sa_family_t;
        let at = format!("{}/sock", dir); std::ptr::copy_nonoverlapping(at.as_ptr(), address.sun_path.as_mut_ptr().cast(), at.len());
        check("connect", libc::connect(fd, &address, std::mem::size_of_val(&address) as u32) == 0);
        check("it is a socket", { let mut st = libc::stat::zeroed(); libc::stat(&at, &mut st) == 0 });
        libc::close(fd);
    }
}
#[cfg(target_os = "macos")]
fn here(dir: &str) {
    unsafe {
        let mut name: Vec<i32> = vec![libc::CTL_KERN, libc::KERN_ARGMAX];
        let mut value = vec![0u8; 4];
        let mut length: usize = 4;
        let nothing: Vec<u8> = Vec::new();
        check("sysctl", libc::sysctl(&mut name, 2, &mut value, &mut length, &nothing, 0) == 0 && length == 4);
        let mut buffer = vec![0u8; 1024];
        check("proc_name", libc::proc_name(libc::getppid(), &mut buffer, 1024) > 0);
        check("proc_pidinfo", libc::proc_pidinfo(libc::getppid(), 3, 0, &mut buffer, 1024) > 0);
        let mut usage = libc::rusage_info_v2::zeroed();
        check("proc_pid_rusage", libc::proc_pid_rusage(libc::getppid(), libc::RUSAGE_INFO_V2, &mut usage) == 0 && usage.ri_phys_footprint > 0);
        check("confstr", libc::confstr(libc::_CS_DARWIN_USER_TEMP_DIR, &mut buffer, 1024) > 1);
        let top = libc::open(dir, libc::O_RDONLY, 0);
        check("renameatx_np", libc::renameatx_np(top, "f", top, "l", libc::RENAME_EXCL) != 0 && libc::errno() == libc::EEXIST);
        libc::close(top);
        let mut fd = libc::socket(libc::AF_UNIX, libc::SOCK_STREAM, 0);
        let mut address = std::mem::zeroed::<libc::sockaddr_un>();
        let at = format!("{}/sock", dir); std::ptr::copy_nonoverlapping(at.as_ptr(), address.sun_path.as_mut_ptr().cast(), at.len());
        libc::connect(fd, &address, std::mem::size_of_val(&address) as u32);
        let mut uid: libc::uid_t = 0;
        let mut gid: libc::gid_t = 0;
        check("getpeereid", libc::getpeereid(fd, &mut uid, &mut gid) == 0 && uid == libc::getuid());
        libc::close(fd);
    }
}
#[cfg(target_os = "linux")]
fn here(dir: &str) {
    unsafe {
        check("errno's place", libc::__errno_location() != 0);
        let mut buffer = vec![0u8; 256];
        check("confstr", libc::confstr(0, &mut buffer, 256) > 1);
    }
}
fn main() {
    let args = std::env::args();
    let dir = args[1].clone();
    files(&dir);
    pipes();
    processes();
    sockets(&dir);
    here(&dir);
}
