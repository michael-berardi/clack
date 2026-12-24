// The part of Rust's standard library that is written in Clack. A program gets the types and functions it names, and those
// these use; nothing of it is compiled otherwise (compiler/stdlib_sema.h takes it apart).
//
// Rules for this file: `//@mod` says which module follows. An item starts in the first column and ends with a brace or a
// semicolon there; a method starts in the fifth. `AsPath`, `AsText`, `AsTexts` and `AsBytes` take whatever Rust's `AsRef` takes;
// `AsHandle` takes anything with a field `h`. A method that begins with `std_` always comes along with its type: `std_drop` and
// `std_copy` run when a value is released or copied, `std_show` and `std_debug` are `{}` and `{:?}`, `std_add__Duration` is `+`.

//@mod std::path
extern "C" {
    #[axiom] fn clack_std_pure_utf8(s: &str) -> bool;
    #[axiom] fn clack_std_pure_utf8_lossy(s: &str) -> String;
    #[axiom] fn clack_std_pure_path_join(a: &str, b: &str) -> String;
    #[axiom] fn clack_std_pure_path_part(p: &str, which: i64, ok: &mut bool) -> String;
    #[axiom] fn clack_std_pure_path_cmp(a: &str, b: &str) -> i64;
    #[axiom] fn clack_std_pure_path_starts(p: &str, with: &str) -> bool;
    #[axiom] fn clack_std_pure_path_ends(p: &str, with: &str) -> bool;
    #[axiom] fn clack_std_pure_path_strip(p: &str, with: &str, ok: &mut bool) -> String;
    #[axiom] fn clack_std_pure_path_with(p: &str, name: &str, what: i64) -> String;
    #[axiom] fn clack_std_pure_path_components(p: &str) -> Vec<String>;
    #[axiom] fn clack_std_pure_path_ancestors(p: &str) -> Vec<String>;
    #[axiom] fn clack_std_pure_errno_text(code: i64) -> String;
    #[axiom] fn clack_std_pure_errno_kind(code: i64) -> i64;
    #[axiom] fn clack_std_pure_duration(secs: u64, nanos: u32) -> String;
    #[axiom] fn clack_std_pure_duration_as(secs: u64, nanos: u32, spec: &str) -> String;
    #[axiom] fn clack_std_pure_status(raw: i32) -> String;
    #[axiom] fn clack_std_pure_text(b: &[u8]) -> String;
    #[axiom] fn clack_std_pure_bytes(s: &str) -> Vec<u8>;
    #[axiom] fn clack_std_pure_os(which: i64) -> String;
    #[axiom] fn clack_std_fs_open(p: &str, flags: i64, mode: i64) -> i64;
    #[axiom] fn clack_std_fs_stat(p: &str, follow: bool, out: &mut Vec<i64>) -> i64;
    #[axiom] fn clack_std_fs_fstat(h: i64, out: &mut Vec<i64>) -> i64;
    #[axiom] fn clack_std_fs_read(p: &str, out: &mut Vec<u8>) -> i64;
    #[axiom] fn clack_std_fs_write(p: &str, b: &[u8]) -> i64;
    #[axiom] fn clack_std_fs_mkdir(p: &str, mode: i64, all: bool) -> i64;
    #[axiom] fn clack_std_fs_remove(p: &str, what: i64) -> i64;
    #[axiom] fn clack_std_fs_two(a: &str, b: &str, what: i64) -> i64;
    #[axiom] fn clack_std_fs_copy(a: &str, b: &str) -> i64;
    #[axiom] fn clack_std_fs_link_text(p: &str, what: i64, e: &mut i64) -> String;
    #[axiom] fn clack_std_fs_chmod(p: &str, mode: i64) -> i64;
    #[axiom] fn clack_std_fs_chown(p: &str, uid: i64, gid: i64, follow: bool) -> i64;
    #[axiom] fn clack_std_fs_list(p: &str, e: &mut i64) -> Vec<String>;
    #[axiom] fn clack_std_fd_wrap(fd: i64) -> i64;
    #[axiom] fn clack_std_fd_keep(h: i64) -> i64;
    #[axiom] fn clack_std_fd_drop(h: i64);
    #[axiom] fn clack_std_fd_raw(h: i64) -> i64;
    #[axiom] fn clack_std_fd_take(h: i64) -> i64;
    #[axiom] fn clack_std_fd_dup(h: i64) -> i64;
    #[axiom] fn clack_std_fd_read(h: i64, b: &mut [u8]) -> i64;
    #[axiom] fn clack_std_fd_read_exact(h: i64, b: &mut [u8]) -> i64;
    #[axiom] fn clack_std_fd_read_all(h: i64, out: &mut Vec<u8>, most: i64) -> i64;
    #[axiom] fn clack_std_fd_write(h: i64, b: &[u8]) -> i64;
    #[axiom] fn clack_std_fd_write_all(h: i64, b: &[u8]) -> i64;
    #[axiom] fn clack_std_fd_at(h: i64, b: &mut [u8], at: u64, what: i64) -> i64;
    #[axiom] fn clack_std_fd_seek(h: i64, by: i64, from: i64) -> i64;
    #[axiom] fn clack_std_fd_sync(h: i64, what: i64) -> i64;
    #[axiom] fn clack_std_fd_set(h: i64, what: i64, a: i64, b: i64) -> i64;
    #[axiom] fn clack_std_buf_new(h: i64, room: i64, writes: bool) -> i64;
    #[axiom] fn clack_std_buf_keep(b: i64) -> i64;
    #[axiom] fn clack_std_buf_drop(b: i64);
    #[axiom] fn clack_std_buf_until(b: i64, end: u8, out: &mut Vec<u8>) -> i64;
    #[axiom] fn clack_std_buf_read(b: i64, out: &mut [u8]) -> i64;
    #[axiom] fn clack_std_buf_read_exact(b: i64, out: &mut [u8]) -> i64;
    #[axiom] fn clack_std_buf_read_all(b: i64, out: &mut Vec<u8>) -> i64;
    #[axiom] fn clack_std_buf_write(b: i64, from: &[u8]) -> i64;
    #[axiom] fn clack_std_buf_flush(b: i64) -> i64;
    #[axiom] fn clack_std_buf_of(b: i64) -> i64;
    #[axiom] fn clack_std_env_get(k: &str, ok: &mut bool) -> String;
    #[axiom] fn clack_std_env_put(k: &str, v: &str, there: bool);
    #[axiom] fn clack_std_env_all() -> Vec<String>;
    #[axiom] fn clack_std_env_dir(what: i64, e: &mut i64) -> String;
    #[axiom] fn clack_std_env_chdir(p: &str) -> i64;
    #[axiom] fn clack_std_time_now(what: i64) -> i64;
    #[axiom] fn clack_std_time_sleep(secs: u64, nanos: u32);
    #[axiom] fn clack_std_thread_cpus() -> i64;
    #[axiom] fn clack_std_thread_yield();
    #[axiom] fn clack_std_proc_id(what: i64) -> i64;
    #[axiom] fn clack_std_proc_exit(code: i32);
    #[axiom] fn clack_std_proc_abort();
    #[axiom] fn clack_std_proc_spawn(program: &str, args: &[String], envs: &[String], how: &[i64], cwd: &str, out: &mut Vec<i64>) -> i64;
    #[axiom] fn clack_std_proc_exec(program: &str, args: &[String], envs: &[String], how: &[i64], cwd: &str) -> i64;
    #[axiom] fn clack_std_proc_keep(h: i64) -> i64;
    #[axiom] fn clack_std_proc_drop(h: i64);
    #[axiom] fn clack_std_proc_pid(h: i64) -> i64;
    #[axiom] fn clack_std_proc_wait(h: i64, block: bool, raw: &mut i64) -> i64;
    #[axiom] fn clack_std_proc_kill(h: i64) -> i64;
    #[axiom] fn clack_std_proc_both(a: i64, x: &mut Vec<u8>, b: i64, y: &mut Vec<u8>) -> i64;
    #[axiom] fn clack_std_sock_open(at: &str, port: i64, what: i64, ms: i64) -> i64;
    #[axiom] fn clack_std_sock_accept(h: i64, from: &mut String) -> i64;
    #[axiom] fn clack_std_sock_pair(other: &mut i64) -> i64;
    #[axiom] fn clack_std_sock_name(h: i64, peer: bool, e: &mut i64) -> String;
    #[axiom] fn clack_std_sock_set(h: i64, what: i64, v: i64) -> i64;
}

#[derive(Clone)]
pub struct Path { text: String }

impl Path {
    pub fn new(s: AsText) -> &Path { std_path(s.text.clone()) }
    pub fn from(s: AsText) -> Path { Path { text: s.text.clone() } }
    pub fn default() -> Path { Path { text: String::new() } }
    pub fn as_os_str(&self) -> &OsStr { std_os(self.text.clone()) }
    pub fn into_os_string(self) -> OsStr { OsStr { text: self.text.clone() } }
    pub fn as_path(&self) -> &Path { std_path(self.text.clone()) }
    pub fn to_path_buf(&self) -> Path { Path { text: self.text.clone() } }
    pub fn into_path_buf(self) -> Path { Path { text: self.text.clone() } }
    pub fn into_boxed_path(self) -> Path { Path { text: self.text.clone() } }
    pub fn to_str(&self) -> Option<&str> { if clack_std_pure_utf8(&self.text) { Some(&self.text) } else { None } }
    pub fn to_string_lossy(&self) -> String { clack_std_pure_utf8_lossy(&self.text) }
    pub fn display(&self) -> String { clack_std_pure_utf8_lossy(&self.text) }
    pub fn join(&self, more: AsPath) -> Path { Path { text: clack_std_pure_path_join(&self.text, &more.text) } }
    pub fn push(&mut self, more: AsPath) { self.text = clack_std_pure_path_join(&self.text, &more.text); }
    pub fn pop(&mut self) -> bool {
        let mut ok = false;
        let up = clack_std_pure_path_part(&self.text, 0, &mut ok);
        if ok { self.text = up; }
        ok
    }
    pub fn clear(&mut self) { self.text = String::new(); }
    pub fn parent(&self) -> Option<&Path> {
        let mut ok = false;
        let up = clack_std_pure_path_part(&self.text, 0, &mut ok);
        if ok { Some(Path { text: up }) } else { None }
    }
    pub fn file_name(&self) -> Option<&OsStr> {
        let mut ok = false;
        let name = clack_std_pure_path_part(&self.text, 1, &mut ok);
        if ok { Some(OsStr { text: name }) } else { None }
    }
    pub fn file_stem(&self) -> Option<&OsStr> {
        let mut ok = false;
        let name = clack_std_pure_path_part(&self.text, 2, &mut ok);
        if ok { Some(OsStr { text: name }) } else { None }
    }
    pub fn extension(&self) -> Option<&OsStr> {
        let mut ok = false;
        let name = clack_std_pure_path_part(&self.text, 3, &mut ok);
        if ok { Some(OsStr { text: name }) } else { None }
    }
    pub fn set_file_name(&mut self, name: AsText) { self.text = clack_std_pure_path_with(&self.text, &name.text, 0); }
    pub fn with_file_name(&self, name: AsText) -> Path { Path { text: clack_std_pure_path_with(&self.text, &name.text, 0) } }
    pub fn with_extension(&self, name: AsText) -> Path { Path { text: clack_std_pure_path_with(&self.text, &name.text, 1) } }
    pub fn set_extension(&mut self, name: AsText) -> bool {
        let mut ok = false;
        clack_std_pure_path_part(&self.text, 1, &mut ok);
        if ok { self.text = clack_std_pure_path_with(&self.text, &name.text, 1); }
        ok
    }
    pub fn is_absolute(&self) -> bool { self.text.starts_with("/") }
    pub fn is_relative(&self) -> bool { !self.text.starts_with("/") }
    pub fn has_root(&self) -> bool { self.text.starts_with("/") }
    pub fn starts_with(&self, other: AsPath) -> bool { clack_std_pure_path_starts(&self.text, &other.text) }
    pub fn ends_with(&self, other: AsPath) -> bool { clack_std_pure_path_ends(&self.text, &other.text) }
    pub fn strip_prefix(&self, other: AsPath) -> Result<&Path, StripPrefixError> {
        let mut ok = false;
        let rest = clack_std_pure_path_strip(&self.text, &other.text, &mut ok);
        if ok { Ok(Path { text: rest }) } else { Err(StripPrefixError { none: 0 }) }
    }
    pub fn components(&self) -> Vec<Component> {
        let mut out: Vec<Component> = Vec::new();
        for c in clack_std_pure_path_components(&self.text) {
            if c == "/" { out.push(Component::RootDir); }
            else if c == "." { out.push(Component::CurDir); }
            else if c == ".." { out.push(Component::ParentDir); }
            else { out.push(Component::Normal(OsStr { text: c.clone() })); }
        }
        out
    }
    pub fn iter(&self) -> Vec<OsStr> {
        let mut out: Vec<OsStr> = Vec::new();
        for c in clack_std_pure_path_components(&self.text) { out.push(OsStr { text: c.clone() }); }
        out
    }
    pub fn ancestors(&self) -> Vec<Path> {
        let mut out: Vec<Path> = Vec::new();
        for c in clack_std_pure_path_ancestors(&self.text) { out.push(Path { text: c.clone() }); }
        out
    }
    pub fn exists(&self) -> bool { let mut v: Vec<i64> = Vec::new(); clack_std_fs_stat(&self.text, true, &mut v) >= 0 }
    pub fn try_exists(&self) -> Result<bool, Error> {
        let mut v: Vec<i64> = Vec::new();
        let r = clack_std_fs_stat(&self.text, true, &mut v);
        if r >= 0 { return Ok(true); }
        let e = Error::from_raw_os_error((-r) as i32);
        if e.kind() == ErrorKind::NotFound { Ok(false) } else { Err(e) }
    }
    pub fn is_file(&self) -> bool { match symlink_or(self, true) { Ok(m) => m.is_file(), Err(_) => false } }
    pub fn is_dir(&self) -> bool { match symlink_or(self, true) { Ok(m) => m.is_dir(), Err(_) => false } }
    pub fn is_symlink(&self) -> bool { match symlink_or(self, false) { Ok(m) => m.is_symlink(), Err(_) => false } }
    pub fn metadata(&self) -> Result<Metadata, Error> { symlink_or(self, true) }
    pub fn symlink_metadata(&self) -> Result<Metadata, Error> { symlink_or(self, false) }
    pub fn canonicalize(&self) -> Result<Path, Error> { canonicalize(self) }
    pub fn read_link(&self) -> Result<Path, Error> { read_link(self) }
    pub fn read_dir(&self) -> Result<Vec<Result<DirEntry, Error>>, Error> { read_dir(self) }
    pub fn std_debug(&self) -> String { format!("{:?}", clack_std_pure_utf8_lossy(&self.text)) }
    pub fn std_cmp(&self, other: &Path) -> i64 { clack_std_pure_path_cmp(&self.text, &other.text) }
}

#[derive(Clone, Debug, PartialEq)]
pub struct StripPrefixError { none: i64 }

impl StripPrefixError {
    pub fn std_show(&self) -> String { "prefix not found".to_string() }
    pub fn std_debug(&self) -> String { "StripPrefixError(())".to_string() }
}

#[derive(Clone, Debug, PartialEq)]
pub enum Component { RootDir, CurDir, ParentDir, Normal(OsStr) }

impl Component {
    pub fn as_os_str(&self) -> &OsStr {
        match self {
            Component::RootDir => std_os("/".to_string()),
            Component::CurDir => std_os(".".to_string()),
            Component::ParentDir => std_os("..".to_string()),
            Component::Normal(name) => std_os(name.text.clone()),
        }
    }
}

pub const MAIN_SEPARATOR: char = '/';

//@mod std::ffi
#[derive(Clone)]
pub struct OsStr { text: String }

impl OsStr {
    pub fn new(s: AsText) -> &OsStr { std_os(s.text.clone()) }
    pub fn from(s: AsText) -> OsStr { OsStr { text: s.text.clone() } }
    pub fn default() -> OsStr { OsStr { text: String::new() } }
    pub fn from_bytes(b: AsBytes) -> &OsStr { std_os(clack_std_pure_text(b)) }
    pub fn from_vec(b: Vec<u8>) -> OsStr { OsStr { text: clack_std_pure_text(&b) } }
    pub fn as_os_str(&self) -> &OsStr { std_os(self.text.clone()) }
    pub fn to_os_string(&self) -> OsStr { OsStr { text: self.text.clone() } }
    pub fn to_str(&self) -> Option<&str> { if clack_std_pure_utf8(&self.text) { Some(&self.text) } else { None } }
    pub fn to_string_lossy(&self) -> String { clack_std_pure_utf8_lossy(&self.text) }
    pub fn display(&self) -> String { clack_std_pure_utf8_lossy(&self.text) }
    pub fn into_string(self) -> Result<String, OsStr> {
        if clack_std_pure_utf8(&self.text) { Ok(self.text.clone()) } else { Err(OsStr { text: self.text.clone() }) }
    }
    pub fn as_bytes(&self) -> Vec<u8> { clack_std_pure_bytes(&self.text) }
    pub fn as_encoded_bytes(&self) -> Vec<u8> { clack_std_pure_bytes(&self.text) }
    pub fn into_vec(self) -> Vec<u8> { clack_std_pure_bytes(&self.text) }
    pub fn len(&self) -> usize { self.text.len() }
    pub fn is_empty(&self) -> bool { self.text.is_empty() }
    pub fn push(&mut self, more: AsText) { self.text.push_str(&more.text); }
    pub fn clear(&mut self) { self.text = String::new(); }
    pub fn eq_ignore_ascii_case(&self, other: AsText) -> bool { self.text.eq_ignore_ascii_case(&other.text) }
    pub fn to_ascii_lowercase(&self) -> OsStr { OsStr { text: self.text.to_ascii_lowercase() } }
    pub fn std_debug(&self) -> String { format!("{:?}", clack_std_pure_utf8_lossy(&self.text)) }
    pub fn std_cmp(&self, other: &OsStr) -> i64 { if self.text < other.text { -1 } else if self.text > other.text { 1 } else { 0 } }
}

//@mod std::io
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub enum ErrorKind {
    NotFound, PermissionDenied, ConnectionRefused, ConnectionReset, HostUnreachable, NetworkUnreachable, ConnectionAborted,
    NotConnected, AddrInUse, AddrNotAvailable, NetworkDown, BrokenPipe, AlreadyExists, WouldBlock, NotADirectory, IsADirectory,
    DirectoryNotEmpty, ReadOnlyFilesystem, StaleNetworkFileHandle, InvalidInput, InvalidData, TimedOut, WriteZero, StorageFull,
    NotSeekable, QuotaExceeded, FileTooLarge, ResourceBusy, ExecutableFileBusy, Deadlock, CrossesDevices, TooManyLinks,
    InvalidFilename, ArgumentListTooLong, Interrupted, Unsupported, UnexpectedEof, OutOfMemory, InProgress, Other, Uncategorized
}

impl ErrorKind {
    pub fn std_show(&self) -> String {
        match self {
            ErrorKind::NotFound => "entity not found".to_string(),
            ErrorKind::PermissionDenied => "permission denied".to_string(),
            ErrorKind::ConnectionRefused => "connection refused".to_string(),
            ErrorKind::ConnectionReset => "connection reset".to_string(),
            ErrorKind::HostUnreachable => "host unreachable".to_string(),
            ErrorKind::NetworkUnreachable => "network unreachable".to_string(),
            ErrorKind::ConnectionAborted => "connection aborted".to_string(),
            ErrorKind::NotConnected => "not connected".to_string(),
            ErrorKind::AddrInUse => "address in use".to_string(),
            ErrorKind::AddrNotAvailable => "address not available".to_string(),
            ErrorKind::NetworkDown => "network down".to_string(),
            ErrorKind::BrokenPipe => "broken pipe".to_string(),
            ErrorKind::AlreadyExists => "entity already exists".to_string(),
            ErrorKind::WouldBlock => "operation would block".to_string(),
            ErrorKind::NotADirectory => "not a directory".to_string(),
            ErrorKind::IsADirectory => "is a directory".to_string(),
            ErrorKind::DirectoryNotEmpty => "directory not empty".to_string(),
            ErrorKind::ReadOnlyFilesystem => "read-only filesystem or storage medium".to_string(),
            ErrorKind::StaleNetworkFileHandle => "stale network file handle".to_string(),
            ErrorKind::InvalidInput => "invalid input parameter".to_string(),
            ErrorKind::InvalidData => "invalid data".to_string(),
            ErrorKind::TimedOut => "timed out".to_string(),
            ErrorKind::WriteZero => "write zero".to_string(),
            ErrorKind::StorageFull => "no storage space".to_string(),
            ErrorKind::NotSeekable => "seek on unseekable file".to_string(),
            ErrorKind::QuotaExceeded => "quota exceeded".to_string(),
            ErrorKind::FileTooLarge => "file too large".to_string(),
            ErrorKind::ResourceBusy => "resource busy".to_string(),
            ErrorKind::ExecutableFileBusy => "executable file busy".to_string(),
            ErrorKind::Deadlock => "deadlock".to_string(),
            ErrorKind::CrossesDevices => "cross-device link or rename".to_string(),
            ErrorKind::TooManyLinks => "too many links".to_string(),
            ErrorKind::InvalidFilename => "invalid filename".to_string(),
            ErrorKind::ArgumentListTooLong => "argument list too long".to_string(),
            ErrorKind::Interrupted => "operation interrupted".to_string(),
            ErrorKind::Unsupported => "unsupported".to_string(),
            ErrorKind::UnexpectedEof => "unexpected end of file".to_string(),
            ErrorKind::OutOfMemory => "out of memory".to_string(),
            ErrorKind::InProgress => "in progress".to_string(),
            ErrorKind::Other => "other error".to_string(),
            ErrorKind::Uncategorized => "uncategorized error".to_string(),
        }
    }
}

fn kind_of(code: i64) -> ErrorKind {
    match clack_std_pure_errno_kind(code) {
        0 => ErrorKind::NotFound, 1 => ErrorKind::PermissionDenied, 2 => ErrorKind::ConnectionRefused, 3 => ErrorKind::ConnectionReset,
        4 => ErrorKind::HostUnreachable, 5 => ErrorKind::NetworkUnreachable, 6 => ErrorKind::ConnectionAborted, 7 => ErrorKind::NotConnected,
        8 => ErrorKind::AddrInUse, 9 => ErrorKind::AddrNotAvailable, 10 => ErrorKind::NetworkDown, 11 => ErrorKind::BrokenPipe,
        12 => ErrorKind::AlreadyExists, 13 => ErrorKind::WouldBlock, 14 => ErrorKind::NotADirectory, 15 => ErrorKind::IsADirectory,
        16 => ErrorKind::DirectoryNotEmpty, 17 => ErrorKind::ReadOnlyFilesystem, 18 => ErrorKind::StaleNetworkFileHandle,
        19 => ErrorKind::InvalidInput, 21 => ErrorKind::TimedOut, 23 => ErrorKind::StorageFull, 24 => ErrorKind::NotSeekable,
        25 => ErrorKind::QuotaExceeded, 26 => ErrorKind::FileTooLarge, 27 => ErrorKind::ResourceBusy, 28 => ErrorKind::ExecutableFileBusy,
        29 => ErrorKind::Deadlock, 30 => ErrorKind::CrossesDevices, 31 => ErrorKind::TooManyLinks, 32 => ErrorKind::InvalidFilename,
        33 => ErrorKind::ArgumentListTooLong, 34 => ErrorKind::Interrupted, 35 => ErrorKind::Unsupported, 37 => ErrorKind::OutOfMemory,
        38 => ErrorKind::InProgress, _ => ErrorKind::Uncategorized,
    }
}

// How: 0 a kind alone, 1 a number of the system, 2 a text of the program, 3 a fixed text of the library.
#[derive(Clone)]
pub struct Error { how: i64, code: i32, sort: ErrorKind, text: String }

impl Error {
    pub fn new(kind: ErrorKind, text: AsText) -> Error { Error { how: 2, code: 0, sort: kind, text: text.text.clone() } }
    pub fn other(text: AsText) -> Error { Error { how: 2, code: 0, sort: ErrorKind::Other, text: text.text.clone() } }
    pub fn from(kind: ErrorKind) -> Error { Error { how: 0, code: 0, sort: kind, text: String::new() } }
    pub fn from_raw_os_error(code: i32) -> Error { Error { how: 1, code: code, sort: kind_of(code as i64), text: String::new() } }
    pub fn last_os_error() -> Error { Error::from_raw_os_error(clack_std_proc_id(2) as i32) }
    pub fn kind(&self) -> ErrorKind { self.sort }
    pub fn raw_os_error(&self) -> Option<i32> { if self.how == 1 { Some(self.code) } else { None } }
    pub fn std_show(&self) -> String {
        if self.how == 1 { return format!("{} (os error {})", clack_std_pure_errno_text(self.code as i64), self.code); }
        if self.how == 0 { return self.sort.std_show(); }
        self.text.clone()
    }
    pub fn std_debug(&self) -> String {
        if self.how == 1 { return format!("Os {{ code: {}, kind: {:?}, message: {:?} }}", self.code, self.sort, clack_std_pure_errno_text(self.code as i64)); }
        if self.how == 0 { return format!("Kind({:?})", self.sort); }
        if self.how == 3 { return format!("Error {{ kind: {:?}, message: {:?} }}", self.sort, self.text); }
        format!("Custom {{ kind: {:?}, error: {:?} }}", self.sort, self.text)
    }
}

fn fixed_error(kind: ErrorKind, text: &str) -> Error { Error { how: 3, code: 0, sort: kind, text: text.to_string() } }
fn done(r: i64) -> Result<(), Error> { if r < 0 { Err(failed(r)) } else { Ok(()) } }
fn count_of(r: i64) -> Result<usize, Error> { if r < 0 { Err(failed(r)) } else { Ok(r as usize) } }
fn failed(r: i64) -> Error {
    if r == -100001 { return fixed_error(ErrorKind::UnexpectedEof, "failed to fill whole buffer"); }
    if r == -100002 { return fixed_error(ErrorKind::WriteZero, "failed to write whole buffer"); }
    if r == -100003 { return fixed_error(ErrorKind::InvalidData, "stream did not contain valid UTF-8"); }
    if r == -100004 { return fixed_error(ErrorKind::InvalidInput, "file name contained an unexpected NUL byte"); }
    if r == -100005 { return fixed_error(ErrorKind::InvalidInput, "invalid socket address"); }
    if r == -100006 { return fixed_error(ErrorKind::InvalidInput, "creating or truncating a file requires write or append access"); }
    if r == -100007 { return Error { how: 2, code: 0, sort: ErrorKind::Uncategorized, text: "failed to lookup address information: nodename nor servname provided, or not known".to_string() }; }
    Error::from_raw_os_error((-r) as i32)
}
fn text_from(b: Vec<u8>, onto: &mut String) -> Result<usize, Error> {
    let s = clack_std_pure_text(&b);
    if !clack_std_pure_utf8(&s) { return Err(failed(-100003)); }
    onto.push_str(&s);
    Ok(b.len())
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum SeekFrom { Start(u64), End(i64), Current(i64) }

pub struct Stdin { h: i64 }

impl Stdin {
    pub fn lock(&self) -> BufReader { BufReader { h: clack_std_fd_keep(self.h), b: clack_std_buf_new(self.h, 0, false) } }
    pub fn read_line(&self, onto: &mut String) -> Result<usize, Error> { let r = self.lock(); r.read_line(onto) }
    pub fn read_to_string(&self, onto: &mut String) -> Result<usize, Error> { let r = self.lock(); r.read_to_string(onto) }
    pub fn read_to_end(&self, out: &mut Vec<u8>) -> Result<usize, Error> { let r = self.lock(); r.read_to_end(out) }
    pub fn read(&self, out: &mut [u8]) -> Result<usize, Error> { let r = self.lock(); r.read(out) }
    pub fn read_exact(&self, out: &mut [u8]) -> Result<(), Error> { let r = self.lock(); r.read_exact(out) }
    pub fn lines(self) -> Lines { let r = self.lock(); r.lines() }
    pub fn is_terminal(&self) -> bool { std::io::is_tty() }
    pub fn as_raw_fd(&self) -> i32 { 0 }
    pub fn std_drop(&mut self) { clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> Stdin { Stdin { h: clack_std_fd_keep(self.h) } }
}

pub struct Stdout { h: i64 }

impl Stdout {
    pub fn lock(&self) -> Stdout { Stdout { h: clack_std_fd_keep(self.h) } }
    pub fn write(&self, b: AsBytes) -> Result<usize, Error> { std::io::flush(); count_of(clack_std_fd_write(self.h, b)) }
    pub fn write_all(&self, b: AsBytes) -> Result<(), Error> { std::io::flush(); done(clack_std_fd_write_all(self.h, b)) }
    pub fn flush(&self) -> Result<(), Error> { std::io::flush(); Ok(()) }
    pub fn is_terminal(&self) -> bool { if clack_std_fd_raw(self.h) == 1 { std::io::stdout_is_tty() } else { std::io::stderr_is_tty() } }
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
    pub fn std_drop(&mut self) { clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> Stdout { Stdout { h: clack_std_fd_keep(self.h) } }
}

pub fn stdin() -> Stdin { Stdin { h: clack_std_fd_wrap(0) } }
pub fn stdout() -> Stdout { Stdout { h: clack_std_fd_wrap(1) } }
pub fn stderr() -> Stdout { Stdout { h: clack_std_fd_wrap(2) } }
pub fn read_to_string(from: AsHandle) -> Result<String, Error> {
    let mut b: Vec<u8> = Vec::new();
    let mut s = String::new();
    done(clack_std_fd_read_all(from, &mut b, -1))?;
    text_from(b, &mut s)?;
    Ok(s)
}
pub fn copy(from: AsHandle, to: AsHandle) -> Result<u64, Error> {
    let mut all: u64 = 0;
    loop {
        let mut b: Vec<u8> = Vec::new();
        done(clack_std_fd_read_all(from, &mut b, 65536))?;
        if b.is_empty() { return Ok(all); }
        done(clack_std_fd_write_all(to, &b))?;
        all += b.len() as u64;
    }
}

pub struct BufReader { h: i64, b: i64 }

impl BufReader {
    pub fn new(from: AsHandle) -> BufReader { BufReader { h: clack_std_fd_keep(from), b: clack_std_buf_new(from, 0, false) } }
    pub fn with_capacity(room: usize, from: AsHandle) -> BufReader { BufReader { h: clack_std_fd_keep(from), b: clack_std_buf_new(from, room as i64, false) } }
    pub fn read_line(&self, onto: &mut String) -> Result<usize, Error> {
        let mut b: Vec<u8> = Vec::new();
        done(clack_std_buf_until(self.b, 10, &mut b))?;
        text_from(b, onto)
    }
    pub fn read_until(&self, end: u8, out: &mut Vec<u8>) -> Result<usize, Error> { count_of(clack_std_buf_until(self.b, end, out)) }
    pub fn read(&self, out: &mut [u8]) -> Result<usize, Error> { count_of(clack_std_buf_read(self.b, out)) }
    pub fn read_exact(&self, out: &mut [u8]) -> Result<(), Error> { done(clack_std_buf_read_exact(self.b, out)) }
    pub fn read_to_end(&self, out: &mut Vec<u8>) -> Result<usize, Error> { count_of(clack_std_buf_read_all(self.b, out)) }
    pub fn read_to_string(&self, onto: &mut String) -> Result<usize, Error> {
        let mut b: Vec<u8> = Vec::new();
        done(clack_std_buf_read_all(self.b, &mut b))?;
        text_from(b, onto)
    }
    pub fn lines(self) -> Lines { Lines { b: clack_std_buf_keep(self.b) } }
    pub fn std_drop(&mut self) { clack_std_buf_drop(self.b); clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> BufReader { BufReader { h: clack_std_fd_keep(self.h), b: clack_std_buf_keep(self.b) } }
}

pub struct Lines { b: i64 }

impl Lines {
    pub fn next(&mut self) -> Option<Result<String, Error>> {
        let mut b: Vec<u8> = Vec::new();
        let n = clack_std_buf_until(self.b, 10, &mut b);
        if n == 0 { return None; }
        if n < 0 { return Some(Err(failed(n))); }
        if b[b.len() - 1] == 10 { b.pop(); if !b.is_empty() && b[b.len() - 1] == 13 { b.pop(); } }
        let mut s = String::new();
        match text_from(b, &mut s) { Ok(_) => Some(Ok(s)), Err(e) => Some(Err(e)) }
    }
    pub fn std_drop(&mut self) { clack_std_buf_drop(self.b); }
    pub fn std_copy(&self) -> Lines { Lines { b: clack_std_buf_keep(self.b) } }
}

pub struct BufWriter { h: i64, b: i64 }

impl BufWriter {
    pub fn new(to: AsHandle) -> BufWriter { BufWriter { h: clack_std_fd_keep(to), b: clack_std_buf_new(to, 0, true) } }
    pub fn with_capacity(room: usize, to: AsHandle) -> BufWriter { BufWriter { h: clack_std_fd_keep(to), b: clack_std_buf_new(to, room as i64, true) } }
    pub fn write(&self, b: AsBytes) -> Result<usize, Error> { count_of(clack_std_buf_write(self.b, b)) }
    pub fn write_all(&self, b: AsBytes) -> Result<(), Error> { done(clack_std_buf_write(self.b, b)) }
    pub fn flush(&self) -> Result<(), Error> { done(clack_std_buf_flush(self.b)) }
    pub fn get_ref(&self) -> File { File { h: clack_std_fd_keep(self.h) } }
    pub fn into_inner(self) -> Result<File, Error> { done(clack_std_buf_flush(self.b))?; Ok(File { h: clack_std_fd_keep(self.h) }) }
    pub fn std_drop(&mut self) { clack_std_buf_drop(self.b); clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> BufWriter { BufWriter { h: clack_std_fd_keep(self.h), b: clack_std_buf_keep(self.b) } }
}

pub struct Take { h: i64, left: u64 }

impl Take {
    pub fn read_to_end(&mut self, out: &mut Vec<u8>) -> Result<usize, Error> {
        let n = count_of(clack_std_fd_read_all(self.h, out, self.left as i64))?;
        self.left -= n as u64;
        Ok(n)
    }
    pub fn read_to_string(&mut self, onto: &mut String) -> Result<usize, Error> {
        let mut b: Vec<u8> = Vec::new();
        self.read_to_end(&mut b)?;
        text_from(b, onto)
    }
    pub fn limit(&self) -> u64 { self.left }
    pub fn std_drop(&mut self) { clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> Take { Take { h: clack_std_fd_keep(self.h), left: self.left } }
}

#[derive(Clone, Debug)]
pub struct Cursor { bytes: Vec<u8>, at: u64 }

impl Cursor {
    pub fn new(b: AsBytes) -> Cursor { Cursor { bytes: b.clone(), at: 0 } }
    pub fn position(&self) -> u64 { self.at }
    pub fn set_position(&mut self, at: u64) { self.at = at; }
    pub fn into_inner(self) -> Vec<u8> { self.bytes.clone() }
    pub fn get_ref(&self) -> Vec<u8> { self.bytes.clone() }
    pub fn read_to_end(&mut self, out: &mut Vec<u8>) -> Result<usize, Error> {
        let from = min_of(self.at, self.bytes.len() as u64) as usize;
        let n = self.bytes.len() - from;
        for i in from..self.bytes.len() { out.push(self.bytes[i]); }
        self.at += n as u64;
        Ok(n)
    }
    pub fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> {
        let from = min_of(self.at, self.bytes.len() as u64) as usize;
        let n = min_of((self.bytes.len() - from) as u64, out.len() as u64) as usize;
        for i in 0..n { out[i] = self.bytes[from + i]; }
        self.at += n as u64;
        Ok(n)
    }
    pub fn read_exact(&mut self, out: &mut [u8]) -> Result<(), Error> {
        let from = min_of(self.at, self.bytes.len() as u64) as usize;
        if self.bytes.len() - from < out.len() { self.at = self.bytes.len() as u64; return Err(failed(-100001)); }
        self.read(out)?;
        Ok(())
    }
    pub fn write_all(&mut self, b: AsBytes) -> Result<(), Error> {
        for x in b.iter() {
            let at = self.at as usize;
            while self.bytes.len() < at { self.bytes.push(0); }
            if at < self.bytes.len() { self.bytes[at] = x; } else { self.bytes.push(x); }
            self.at += 1;
        }
        Ok(())
    }
    pub fn seek(&mut self, to: SeekFrom) -> Result<u64, Error> {
        let at = match to {
            SeekFrom::Start(n) => n as i64,
            SeekFrom::End(n) => self.bytes.len() as i64 + n,
            SeekFrom::Current(n) => self.at as i64 + n,
        };
        if at < 0 { return Err(fixed_error(ErrorKind::InvalidInput, "invalid seek to a negative or overflowing position")); }
        self.at = at as u64;
        Ok(self.at)
    }
}

fn min_of(a: u64, b: u64) -> u64 { if a < b { a } else { b } }

//@mod std::fmt
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct FmtError { none: i64 }

impl FmtError {
    pub fn std_show(&self) -> String { "an error occurred when formatting an argument".to_string() }
    pub fn std_debug(&self) -> String { "Error".to_string() }
}

//@mod std::fs
#[derive(Clone)]
pub struct Metadata { v: Vec<i64> }

impl Metadata {
    pub fn len(&self) -> u64 { self.v[1] as u64 }
    pub fn size(&self) -> u64 { self.v[1] as u64 }
    pub fn mode(&self) -> u32 { self.v[0] as u32 }
    pub fn is_dir(&self) -> bool { self.v[0] & 61440 == 16384 }
    pub fn is_file(&self) -> bool { self.v[0] & 61440 == 32768 }
    pub fn is_symlink(&self) -> bool { self.v[0] & 61440 == 40960 }
    pub fn file_type(&self) -> FileType { FileType { mode: self.v[0] as u32 } }
    pub fn permissions(&self) -> Permissions { Permissions { mode: self.v[0] as u32 } }
    pub fn modified(&self) -> Result<SystemTime, Error> { Ok(SystemTime { ns: self.v[2] * 1000000000 + self.v[3] }) }
    pub fn accessed(&self) -> Result<SystemTime, Error> { Ok(SystemTime { ns: self.v[4] * 1000000000 + self.v[5] }) }
    pub fn created(&self) -> Result<SystemTime, Error> {
        if self.v[8] < 0 { return Err(fixed_error(ErrorKind::Unsupported, "creation time is not available on this platform currently")); }
        Ok(SystemTime { ns: self.v[8] * 1000000000 + self.v[9] })
    }
    pub fn mtime(&self) -> i64 { self.v[2] }
    pub fn mtime_nsec(&self) -> i64 { self.v[3] }
    pub fn atime(&self) -> i64 { self.v[4] }
    pub fn atime_nsec(&self) -> i64 { self.v[5] }
    pub fn ctime(&self) -> i64 { self.v[6] }
    pub fn ctime_nsec(&self) -> i64 { self.v[7] }
    pub fn uid(&self) -> u32 { self.v[10] as u32 }
    pub fn gid(&self) -> u32 { self.v[11] as u32 }
    pub fn ino(&self) -> u64 { self.v[12] as u64 }
    pub fn dev(&self) -> u64 { self.v[13] as u64 }
    pub fn nlink(&self) -> u64 { self.v[14] as u64 }
    pub fn blocks(&self) -> u64 { self.v[15] as u64 }
    pub fn blksize(&self) -> u64 { self.v[16] as u64 }
    pub fn rdev(&self) -> u64 { self.v[17] as u64 }
}

#[derive(Clone, Copy, PartialEq)]
pub struct FileType { mode: u32 }

impl FileType {
    pub fn is_dir(&self) -> bool { self.mode & 61440 == 16384 }
    pub fn is_file(&self) -> bool { self.mode & 61440 == 32768 }
    pub fn is_symlink(&self) -> bool { self.mode & 61440 == 40960 }
    pub fn is_fifo(&self) -> bool { self.mode & 61440 == 4096 }
    pub fn is_socket(&self) -> bool { self.mode & 61440 == 49152 }
    pub fn is_char_device(&self) -> bool { self.mode & 61440 == 8192 }
    pub fn is_block_device(&self) -> bool { self.mode & 61440 == 24576 }
}

#[derive(Clone, PartialEq)]
pub struct Permissions { mode: u32 }

impl Permissions {
    pub fn from_mode(mode: u32) -> Permissions { Permissions { mode: mode } }
    pub fn mode(&self) -> u32 { self.mode }
    pub fn set_mode(&mut self, mode: u32) { self.mode = mode; }
    pub fn readonly(&self) -> bool { self.mode & 146 == 0 }
    pub fn set_readonly(&mut self, on: bool) { if on { self.mode &= 4294967149; } else { self.mode |= 146; } }
}

pub struct DirEntry { dir: String, name: String, mode: i64, ino: i64 }

impl DirEntry {
    pub fn path(&self) -> Path { Path { text: clack_std_pure_path_join(&self.dir, &self.name) } }
    pub fn file_name(&self) -> OsStr { OsStr { text: self.name.clone() } }
    pub fn metadata(&self) -> Result<Metadata, Error> { symlink_or(&self.path(), false) }
    pub fn file_type(&self) -> Result<FileType, Error> {
        if self.mode != 0 { return Ok(FileType { mode: self.mode as u32 }); }
        let m = symlink_or(&self.path(), false)?;
        Ok(m.file_type())
    }
    pub fn ino(&self) -> u64 { self.ino as u64 }
    pub fn std_debug(&self) -> String { format!("DirEntry({:?})", clack_std_pure_path_join(&self.dir, &self.name)) }
}

#[derive(Clone)]
pub struct OpenOptions { reads: bool, writes: bool, appends: bool, cuts: bool, makes: bool, fresh: bool, mode: u32, flags: i32 }

impl OpenOptions {
    pub fn new() -> OpenOptions { OpenOptions { reads: false, writes: false, appends: false, cuts: false, makes: false, fresh: false, mode: 438, flags: 0 } }
    pub fn read(&mut self, on: bool) -> &mut OpenOptions { self.reads = on; self }
    pub fn write(&mut self, on: bool) -> &mut OpenOptions { self.writes = on; self }
    pub fn append(&mut self, on: bool) -> &mut OpenOptions { self.appends = on; self }
    pub fn truncate(&mut self, on: bool) -> &mut OpenOptions { self.cuts = on; self }
    pub fn create(&mut self, on: bool) -> &mut OpenOptions { self.makes = on; self }
    pub fn create_new(&mut self, on: bool) -> &mut OpenOptions { self.fresh = on; self }
    pub fn mode(&mut self, mode: u32) -> &mut OpenOptions { self.mode = mode; self }
    pub fn custom_flags(&mut self, flags: i32) -> &mut OpenOptions { self.flags = flags; self }
    pub fn open(&self, p: AsPath) -> Result<File, Error> {
        let mut how = 0;
        if self.reads { how |= 1; }
        if self.writes { how |= 2; }
        if self.appends { how |= 4; }
        if self.cuts { how |= 8; }
        if self.makes { how |= 16; }
        if self.fresh { how |= 32; }
        let h = clack_std_fs_open(&p.text, how | ((self.flags as i64) << 8), self.mode as i64);
        if h < 0 { Err(failed(h)) } else { Ok(File { h: h }) }
    }
}

pub struct File { h: i64 }

impl File {
    pub fn open(p: AsPath) -> Result<File, Error> { let h = clack_std_fs_open(&p.text, 1, 438); if h < 0 { Err(failed(h)) } else { Ok(File { h: h }) } }
    pub fn create(p: AsPath) -> Result<File, Error> { let h = clack_std_fs_open(&p.text, 26, 438); if h < 0 { Err(failed(h)) } else { Ok(File { h: h }) } }
    pub fn create_new(p: AsPath) -> Result<File, Error> { let h = clack_std_fs_open(&p.text, 35, 438); if h < 0 { Err(failed(h)) } else { Ok(File { h: h }) } }
    pub fn options() -> OpenOptions { OpenOptions::new() }
    pub fn from_raw_fd(fd: i32) -> File { File { h: clack_std_fd_wrap(fd as i64) } }
    pub fn from(from: AsHandle) -> File { File { h: clack_std_fd_keep(from) } }
    pub fn into_raw_fd(self) -> i32 { clack_std_fd_take(self.h) as i32 }
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
    pub fn metadata(&self) -> Result<Metadata, Error> {
        let mut v: Vec<i64> = Vec::new();
        done(clack_std_fs_fstat(self.h, &mut v))?;
        Ok(Metadata { v: v })
    }
    pub fn set_permissions(&self, p: Permissions) -> Result<(), Error> { done(clack_std_fd_set(self.h, 0, p.mode as i64, 0)) }
    pub fn set_len(&self, n: u64) -> Result<(), Error> { done(clack_std_fd_set(self.h, 1, n as i64, 0)) }
    pub fn set_modified(&self, t: SystemTime) -> Result<(), Error> { done(clack_std_fd_set(self.h, 2, t.ns, 0)) }
    pub fn lock(&self) -> Result<(), Error> { done(clack_std_fd_set(self.h, 3, 0, 0)) }
    pub fn lock_shared(&self) -> Result<(), Error> { done(clack_std_fd_set(self.h, 3, 1, 0)) }
    pub fn unlock(&self) -> Result<(), Error> { done(clack_std_fd_set(self.h, 3, 2, 0)) }
    pub fn sync_all(&self) -> Result<(), Error> { done(clack_std_fd_sync(self.h, 0)) }
    pub fn sync_data(&self) -> Result<(), Error> { done(clack_std_fd_sync(self.h, 1)) }
    pub fn try_clone(&self) -> Result<File, Error> { let h = clack_std_fd_dup(self.h); if h < 0 { Err(failed(h)) } else { Ok(File { h: h }) } }
    pub fn read(&self, out: &mut [u8]) -> Result<usize, Error> { count_of(clack_std_fd_read(self.h, out)) }
    pub fn read_exact(&self, out: &mut [u8]) -> Result<(), Error> { done(clack_std_fd_read_exact(self.h, out)) }
    pub fn read_to_end(&self, out: &mut Vec<u8>) -> Result<usize, Error> { count_of(clack_std_fd_read_all(self.h, out, -1)) }
    pub fn read_to_string(&self, onto: &mut String) -> Result<usize, Error> {
        let mut b: Vec<u8> = Vec::new();
        done(clack_std_fd_read_all(self.h, &mut b, -1))?;
        text_from(b, onto)
    }
    pub fn take(self, n: u64) -> Take { Take { h: clack_std_fd_keep(self.h), left: n } }
    pub fn by_ref(&self) -> File { File { h: clack_std_fd_keep(self.h) } }
    pub fn read_at(&self, out: &mut [u8], at: u64) -> Result<usize, Error> { count_of(clack_std_fd_at(self.h, out, at, 0)) }
    pub fn read_exact_at(&self, out: &mut [u8], at: u64) -> Result<(), Error> { done(clack_std_fd_at(self.h, out, at, 1)) }
    pub fn write_all_at(&self, b: &[u8], at: u64) -> Result<(), Error> { let mut c = b.clone(); done(clack_std_fd_at(self.h, &mut c, at, 2)) }
    pub fn write(&self, b: AsBytes) -> Result<usize, Error> { count_of(clack_std_fd_write(self.h, b)) }
    pub fn write_all(&self, b: AsBytes) -> Result<(), Error> { done(clack_std_fd_write_all(self.h, b)) }
    pub fn flush(&self) -> Result<(), Error> { Ok(()) }
    pub fn seek(&self, to: SeekFrom) -> Result<u64, Error> {
        let at = match to {
            SeekFrom::Start(n) => clack_std_fd_seek(self.h, n as i64, 0),
            SeekFrom::End(n) => clack_std_fd_seek(self.h, n, 2),
            SeekFrom::Current(n) => clack_std_fd_seek(self.h, n, 1),
        };
        if at < 0 { Err(failed(at)) } else { Ok(at as u64) }
    }
    pub fn rewind(&self) -> Result<(), Error> { done(clack_std_fd_seek(self.h, 0, 0)) }
    pub fn stream_position(&self) -> Result<u64, Error> { let at = clack_std_fd_seek(self.h, 0, 1); if at < 0 { Err(failed(at)) } else { Ok(at as u64) } }
    pub fn std_drop(&mut self) { clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> File { File { h: clack_std_fd_keep(self.h) } }
}

pub struct DirBuilder { all: bool, mode: u32 }

impl DirBuilder {
    pub fn new() -> DirBuilder { DirBuilder { all: false, mode: 511 } }
    pub fn recursive(&mut self, on: bool) -> &mut DirBuilder { self.all = on; self }
    pub fn mode(&mut self, mode: u32) -> &mut DirBuilder { self.mode = mode; self }
    pub fn create(&self, p: AsPath) -> Result<(), Error> { done(clack_std_fs_mkdir(&p.text, self.mode as i64, self.all)) }
}

fn symlink_or(p: &Path, follow: bool) -> Result<Metadata, Error> {
    let mut v: Vec<i64> = Vec::new();
    done(clack_std_fs_stat(&p.text, follow, &mut v))?;
    Ok(Metadata { v: v })
}
pub fn metadata(p: AsPath) -> Result<Metadata, Error> { symlink_or(p, true) }
pub fn symlink_metadata(p: AsPath) -> Result<Metadata, Error> { symlink_or(p, false) }
pub fn exists(p: AsPath) -> Result<bool, Error> { p.try_exists() }
pub fn read(p: AsPath) -> Result<Vec<u8>, Error> {
    let mut b: Vec<u8> = Vec::new();
    done(clack_std_fs_read(&p.text, &mut b))?;
    Ok(b)
}
pub fn read_to_string(p: AsPath) -> Result<String, Error> {
    let mut b: Vec<u8> = Vec::new();
    let mut s = String::new();
    done(clack_std_fs_read(&p.text, &mut b))?;
    text_from(b, &mut s)?;
    Ok(s)
}
pub fn write(p: AsPath, b: AsBytes) -> Result<(), Error> { done(clack_std_fs_write(&p.text, b)) }
pub fn create_dir(p: AsPath) -> Result<(), Error> { done(clack_std_fs_mkdir(&p.text, 511, false)) }
pub fn create_dir_all(p: AsPath) -> Result<(), Error> { done(clack_std_fs_mkdir(&p.text, 511, true)) }
pub fn remove_file(p: AsPath) -> Result<(), Error> { done(clack_std_fs_remove(&p.text, 0)) }
pub fn remove_dir(p: AsPath) -> Result<(), Error> { done(clack_std_fs_remove(&p.text, 1)) }
pub fn remove_dir_all(p: AsPath) -> Result<(), Error> { done(clack_std_fs_remove(&p.text, 2)) }
pub fn rename(a: AsPath, b: AsPath) -> Result<(), Error> { done(clack_std_fs_two(&a.text, &b.text, 0)) }
pub fn hard_link(a: AsPath, b: AsPath) -> Result<(), Error> { done(clack_std_fs_two(&a.text, &b.text, 1)) }
pub fn copy(a: AsPath, b: AsPath) -> Result<u64, Error> { let n = clack_std_fs_copy(&a.text, &b.text); if n < 0 { Err(failed(n)) } else { Ok(n as u64) } }
pub fn set_permissions(p: AsPath, to: Permissions) -> Result<(), Error> { done(clack_std_fs_chmod(&p.text, to.mode as i64)) }
pub fn read_link(p: AsPath) -> Result<Path, Error> {
    let mut e = 0;
    let s = clack_std_fs_link_text(&p.text, 0, &mut e);
    if e < 0 { Err(failed(e)) } else { Ok(Path { text: s }) }
}
pub fn canonicalize(p: AsPath) -> Result<Path, Error> {
    let mut e = 0;
    let s = clack_std_fs_link_text(&p.text, 1, &mut e);
    if e < 0 { Err(failed(e)) } else { Ok(Path { text: s }) }
}
pub fn read_dir(p: AsPath) -> Result<Vec<Result<DirEntry, Error>>, Error> {
    let mut e = 0;
    let list = clack_std_fs_list(&p.text, &mut e);
    if e < 0 { return Err(failed(e)); }
    let mut out: Vec<Result<DirEntry, Error>> = Vec::new();
    let mut i = 0;
    while i + 2 < list.len() {
        let mode = list[i + 1].parse_i64().unwrap_or(0);
        let ino = list[i + 2].parse_i64().unwrap_or(0);
        out.push(Ok(DirEntry { dir: p.text.clone(), name: list[i].clone(), mode: mode, ino: ino }));
        i += 3;
    }
    Ok(out)
}

//@mod std::os::unix::fs
pub fn symlink(a: AsPath, b: AsPath) -> Result<(), Error> { done(clack_std_fs_two(&a.text, &b.text, 2)) }
pub fn chown(p: AsPath, uid: Option<u32>, gid: Option<u32>) -> Result<(), Error> {
    let u = match uid { Some(n) => n as i64, None => -1 };
    let g = match gid { Some(n) => n as i64, None => -1 };
    done(clack_std_fs_chown(&p.text, u, g, true))
}

//@mod std::os::unix::process
pub fn parent_id() -> u32 { clack_std_proc_id(1) as u32 }

//@mod std::env
#[derive(Clone, Debug, PartialEq)]
pub enum VarError { NotPresent, NotUnicode(OsStr) }

impl VarError {
    pub fn std_show(&self) -> String {
        match self {
            VarError::NotPresent => "environment variable not found".to_string(),
            VarError::NotUnicode(s) => format!("environment variable was not valid unicode: {:?}", s.to_string_lossy()),
        }
    }
}

pub fn var(k: AsText) -> Result<String, VarError> {
    let mut ok = false;
    let v = clack_std_env_get(&k.text, &mut ok);
    if !ok { return Err(VarError::NotPresent); }
    if !clack_std_pure_utf8(&v) { return Err(VarError::NotUnicode(OsStr { text: v })); }
    Ok(v)
}
pub fn var_os(k: AsText) -> Option<OsStr> {
    let mut ok = false;
    let v = clack_std_env_get(&k.text, &mut ok);
    if ok { Some(OsStr { text: v }) } else { None }
}
pub fn set_var(k: AsText, v: AsText) { clack_std_env_put(&k.text, &v.text, true); }
pub fn remove_var(k: AsText) { clack_std_env_put(&k.text, "", false); }
pub fn vars() -> Vec<(String, String)> {
    let all = clack_std_env_all();
    let mut out: Vec<(String, String)> = Vec::new();
    let mut i = 0;
    while i + 1 < all.len() { out.push((all[i].clone(), all[i + 1].clone())); i += 2; }
    out
}
pub fn vars_os() -> Vec<(OsStr, OsStr)> {
    let all = clack_std_env_all();
    let mut out: Vec<(OsStr, OsStr)> = Vec::new();
    let mut i = 0;
    while i + 1 < all.len() { out.push((OsStr { text: all[i].clone() }, OsStr { text: all[i + 1].clone() })); i += 2; }
    out
}
pub fn args_os() -> Vec<OsStr> {
    let mut out: Vec<OsStr> = Vec::new();
    for a in std::env::args() { out.push(OsStr { text: a.clone() }); }
    out
}
pub fn current_dir() -> Result<Path, Error> { env_dir(0) }
pub fn current_exe() -> Result<Path, Error> { env_dir(1) }
fn env_dir(what: i64) -> Result<Path, Error> {
    let mut e = 0;
    let s = clack_std_env_dir(what, &mut e);
    if e < 0 { Err(failed(e)) } else { Ok(Path { text: s }) }
}
pub fn temp_dir() -> Path { let mut e = 0; Path { text: clack_std_env_dir(2, &mut e) } }
pub fn home_dir() -> Option<Path> { let mut e = 0; let s = clack_std_env_dir(3, &mut e); if e < 0 { None } else { Some(Path { text: s }) } }
pub fn set_current_dir(p: AsPath) -> Result<(), Error> { done(clack_std_env_chdir(&p.text)) }
pub fn split_paths(all: AsText) -> Vec<Path> {
    let mut out: Vec<Path> = Vec::new();
    for p in all.text.split(":") { out.push(Path { text: p.clone() }); }
    out
}

#[derive(Clone, Debug)]
pub struct JoinPathsError { none: i64 }

impl JoinPathsError {
    pub fn std_show(&self) -> String { "path segment contains separator `:`".to_string() }
}

pub fn join_paths(all: AsTexts) -> Result<OsStr, JoinPathsError> {
    for p in all.iter() { if p.contains(":") { return Err(JoinPathsError { none: 0 }); } }
    Ok(OsStr { text: all.join(":") })
}

//@mod std::env::consts
pub fn OS() -> &str { clack_std_pure_os(0) }
pub fn ARCH() -> &str { clack_std_pure_os(1) }
pub fn FAMILY() -> &str { clack_std_pure_os(2) }

//@mod std::time
#[derive(Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub struct Duration { secs: u64, nanos: u32 }

impl Duration {
    pub fn ZERO() -> Duration { Duration { secs: 0, nanos: 0 } }
    pub fn MAX() -> Duration { Duration { secs: 18446744073709551615, nanos: 999999999 } }
    pub fn default() -> Duration { Duration { secs: 0, nanos: 0 } }
    pub fn new(secs: u64, nanos: u32) -> Duration { Duration { secs: secs + (nanos / 1000000000) as u64, nanos: nanos % 1000000000 } }
    pub fn from_secs(n: u64) -> Duration { Duration { secs: n, nanos: 0 } }
    pub fn from_millis(n: u64) -> Duration { Duration { secs: n / 1000, nanos: (n % 1000) as u32 * 1000000 } }
    pub fn from_micros(n: u64) -> Duration { Duration { secs: n / 1000000, nanos: (n % 1000000) as u32 * 1000 } }
    pub fn from_nanos(n: u64) -> Duration { Duration { secs: n / 1000000000, nanos: (n % 1000000000) as u32 } }
    pub fn from_mins(n: u64) -> Duration { Duration { secs: n * 60, nanos: 0 } }
    pub fn from_hours(n: u64) -> Duration { Duration { secs: n * 3600, nanos: 0 } }
    pub fn from_secs_f64(n: f64) -> Duration {
        if !(n >= 0.0) { panic!("cannot convert float seconds to Duration: value is negative"); }
        let whole = n.floor();
        let mut secs = whole as u64;
        let mut nanos = ((n - whole) * 1000000000.0).round() as u64;
        if nanos >= 1000000000 { nanos -= 1000000000; secs += 1; }
        Duration { secs: secs, nanos: nanos as u32 }
    }
    pub fn from_secs_f32(n: f32) -> Duration { Duration::from_secs_f64(n as f64) }
    pub fn as_secs(&self) -> u64 { self.secs }
    pub fn as_millis(&self) -> u64 { self.secs * 1000 + (self.nanos / 1000000) as u64 }
    pub fn as_micros(&self) -> u64 { self.secs * 1000000 + (self.nanos / 1000) as u64 }
    pub fn as_nanos(&self) -> u64 { self.secs * 1000000000 + self.nanos as u64 }
    pub fn as_secs_f64(&self) -> f64 { self.secs as f64 + self.nanos as f64 / 1000000000.0 }
    pub fn as_secs_f32(&self) -> f32 { (self.secs as f64 + self.nanos as f64 / 1000000000.0) as f32 }
    pub fn subsec_nanos(&self) -> u32 { self.nanos }
    pub fn subsec_micros(&self) -> u32 { self.nanos / 1000 }
    pub fn subsec_millis(&self) -> u32 { self.nanos / 1000000 }
    pub fn is_zero(&self) -> bool { self.secs == 0 && self.nanos == 0 }
    pub fn checked_add(self, o: Duration) -> Option<Duration> {
        let mut nanos = self.nanos + o.nanos;
        let mut more = 0;
        if nanos >= 1000000000 { nanos -= 1000000000; more = 1; }
        if self.secs > 18446744073709551615 - o.secs { return None; }
        let secs = self.secs + o.secs;
        if more > 18446744073709551615 - secs { return None; }
        Some(Duration { secs: secs + more, nanos: nanos })
    }
    pub fn checked_sub(self, o: Duration) -> Option<Duration> {
        if self.secs < o.secs || (self.secs == o.secs && self.nanos < o.nanos) { return None; }
        if self.nanos >= o.nanos { return Some(Duration { secs: self.secs - o.secs, nanos: self.nanos - o.nanos }); }
        Some(Duration { secs: self.secs - o.secs - 1, nanos: self.nanos + 1000000000 - o.nanos })
    }
    pub fn saturating_add(self, o: Duration) -> Duration { match self.checked_add(o) { Some(d) => d, None => Duration::MAX } }
    pub fn saturating_sub(self, o: Duration) -> Duration { match self.checked_sub(o) { Some(d) => d, None => Duration::ZERO } }
    pub fn abs_diff(self, o: Duration) -> Duration { match self.checked_sub(o) { Some(d) => d, None => o.saturating_sub(self) } }
    pub fn mul_f64(self, by: f64) -> Duration { Duration::from_secs_f64(self.as_secs_f64() * by) }
    pub fn min(self, o: Duration) -> Duration { if self.std_cmp(&o) <= 0 { self } else { o } }
    pub fn max(self, o: Duration) -> Duration { if self.std_cmp(&o) > 0 { self } else { o } }
    pub fn std_cmp(&self, o: &Duration) -> i64 {
        if self.secs != o.secs { return if self.secs < o.secs { -1 } else { 1 }; }
        if self.nanos != o.nanos { return if self.nanos < o.nanos { -1 } else { 1 }; }
        0
    }
    pub fn std_add__Duration(&self, o: &Duration) -> Duration { self.checked_add(*o).expect("overflow when adding durations") }
    pub fn std_sub__Duration(&self, o: &Duration) -> Duration { self.checked_sub(*o).expect("overflow when subtracting durations") }
    pub fn std_mul__u32(&self, n: u32) -> Duration {
        let ns = self.nanos as u64 * n as u64;
        Duration { secs: self.secs * n as u64 + ns / 1000000000, nanos: (ns % 1000000000) as u32 }
    }
    pub fn std_div__u32(&self, n: u32) -> Duration {
        let secs = self.secs / n as u64;
        let rest = self.secs % n as u64;
        Duration { secs: secs, nanos: ((rest * 1000000000 + self.nanos as u64) / n as u64) as u32 }
    }
    pub fn std_debug(&self) -> String { clack_std_pure_duration(self.secs, self.nanos) }
    pub fn std_debug_as(&self, spec: &str) -> String { clack_std_pure_duration_as(self.secs, self.nanos, spec) }
}

#[derive(Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub struct Instant { ns: i64 }

fn in_ns(d: Duration) -> Option<i64> {
    if d.secs > 9223372035 { return None; }
    Some(d.secs as i64 * 1000000000 + d.nanos as i64)
}
fn moved(from: i64, d: Duration, back: bool) -> Option<i64> {
    let n = match in_ns(d) { Some(n) => n, None => return None };
    if back { if from < -9223372036854775807 + n { None } else { Some(from - n) } }
    else if from > 9223372036854775807 - n { None } else { Some(from + n) }
}
fn between(a: i64, b: i64) -> Duration {
    if a <= b { return Duration { secs: 0, nanos: 0 }; }
    Duration::from_nanos((a - b) as u64)
}

impl Instant {
    pub fn now() -> Instant { Instant { ns: clack_std_time_now(1) } }
    pub fn elapsed(&self) -> Duration { between(clack_std_time_now(1), self.ns) }
    pub fn duration_since(&self, o: Instant) -> Duration { between(self.ns, o.ns) }
    pub fn saturating_duration_since(&self, o: Instant) -> Duration { between(self.ns, o.ns) }
    pub fn checked_duration_since(&self, o: Instant) -> Option<Duration> { if self.ns < o.ns { None } else { Some(between(self.ns, o.ns)) } }
    pub fn checked_add(&self, d: Duration) -> Option<Instant> { match moved(self.ns, d, false) { Some(n) => Some(Instant { ns: n }), None => None } }
    pub fn checked_sub(&self, d: Duration) -> Option<Instant> { match moved(self.ns, d, true) { Some(n) => Some(Instant { ns: n }), None => None } }
    pub fn std_cmp(&self, o: &Instant) -> i64 { if self.ns < o.ns { -1 } else if self.ns > o.ns { 1 } else { 0 } }
    pub fn std_add__Duration(&self, d: &Duration) -> Instant { self.checked_add(*d).expect("overflow when adding duration to instant") }
    pub fn std_sub__Duration(&self, d: &Duration) -> Instant { self.checked_sub(*d).expect("overflow when subtracting duration from instant") }
    pub fn std_sub__Instant(&self, o: &Instant) -> Duration { between(self.ns, o.ns) }
}

#[derive(Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub struct SystemTime { ns: i64 }

impl SystemTime {
    pub fn UNIX_EPOCH() -> SystemTime { SystemTime { ns: 0 } }
    pub fn now() -> SystemTime { SystemTime { ns: clack_std_time_now(0) } }
    pub fn elapsed(&self) -> Result<Duration, SystemTimeError> { SystemTime::now().duration_since(*self) }
    pub fn duration_since(&self, o: SystemTime) -> Result<Duration, SystemTimeError> {
        if self.ns >= o.ns { Ok(between(self.ns, o.ns)) } else { Err(SystemTimeError { by: between(o.ns, self.ns) }) }
    }
    pub fn checked_add(&self, d: Duration) -> Option<SystemTime> { match moved(self.ns, d, false) { Some(n) => Some(SystemTime { ns: n }), None => None } }
    pub fn checked_sub(&self, d: Duration) -> Option<SystemTime> { match moved(self.ns, d, true) { Some(n) => Some(SystemTime { ns: n }), None => None } }
    pub fn std_cmp(&self, o: &SystemTime) -> i64 { if self.ns < o.ns { -1 } else if self.ns > o.ns { 1 } else { 0 } }
    pub fn std_add__Duration(&self, d: &Duration) -> SystemTime { self.checked_add(*d).expect("overflow when adding duration to instant") }
    pub fn std_sub__Duration(&self, d: &Duration) -> SystemTime { self.checked_sub(*d).expect("overflow when subtracting duration from instant") }
}

pub fn UNIX_EPOCH() -> SystemTime { SystemTime { ns: 0 } }

#[derive(Clone, Debug)]
pub struct SystemTimeError { by: Duration }

impl SystemTimeError {
    pub fn duration(&self) -> Duration { self.by }
    pub fn std_show(&self) -> String { "second time provided was later than self".to_string() }
    pub fn std_debug(&self) -> String { format!("SystemTimeError({:?})", self.by) }
}

//@mod std::num
#[derive(Clone, Copy, PartialEq, PartialOrd)]
pub struct NonZeroUsize { n: usize }

impl NonZeroUsize {
    pub fn new(n: usize) -> Option<NonZeroUsize> { if n == 0 { None } else { Some(NonZeroUsize { n: n }) } }
    pub fn get(self) -> usize { self.n }
    pub fn std_show(&self) -> String { self.n.to_string() }
    pub fn std_debug(&self) -> String { self.n.to_string() }
}

//@mod std::thread
pub fn sleep(d: Duration) { clack_std_time_sleep(d.secs, d.nanos); }
pub fn yield_now() { clack_std_thread_yield(); }
pub fn available_parallelism() -> Result<NonZeroUsize, Error> { Ok(NonZeroUsize { n: clack_std_thread_cpus() as usize }) }

//@mod std::process
#[derive(Clone, Copy, PartialEq)]
pub struct ExitStatus { raw: i32 }

impl ExitStatus {
    pub fn from_raw(raw: i32) -> ExitStatus { ExitStatus { raw: raw } }
    pub fn into_raw(self) -> i32 { self.raw }
    pub fn success(&self) -> bool { self.raw == 0 }
    pub fn code(&self) -> Option<i32> { if self.raw & 127 == 0 { Some((self.raw >> 8) & 255) } else { None } }
    pub fn signal(&self) -> Option<i32> { let s = self.raw & 127; if s != 0 && s != 127 { Some(s) } else { None } }
    pub fn core_dumped(&self) -> bool { self.raw & 127 != 0 && self.raw & 128 != 0 }
    pub fn std_show(&self) -> String { clack_std_pure_status(self.raw) }
    pub fn std_debug(&self) -> String { format!("ExitStatus(unix_wait_status({}))", self.raw) }
}

#[derive(Clone, PartialEq)]
pub struct Output { pub status: ExitStatus, pub stdout: Vec<u8>, pub stderr: Vec<u8> }

impl Output {
    pub fn std_debug(&self) -> String {
        format!("Output {{ status: {:?}, stdout: {:?}, stderr: {:?} }}", self.status, clack_std_pure_utf8_lossy(&clack_std_pure_text(&self.stdout)), clack_std_pure_utf8_lossy(&clack_std_pure_text(&self.stderr)))
    }
}

pub struct Stdio { how: i64, h: i64 }

impl Stdio {
    pub fn inherit() -> Stdio { Stdio { how: 1, h: 0 } }
    pub fn null() -> Stdio { Stdio { how: 2, h: 0 } }
    pub fn piped() -> Stdio { Stdio { how: 3, h: 0 } }
    pub fn from(from: AsHandle) -> Stdio { Stdio { how: 4, h: clack_std_fd_keep(from) } }
    pub fn std_drop(&mut self) { clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> Stdio { Stdio { how: self.how, h: clack_std_fd_keep(self.h) } }
}

pub struct Command { program: String, name: String, words: Vec<String>, envs: Vec<String>, bare: bool, dir: String, group: i64, io: Vec<Stdio>, set: Vec<i64> }

impl Command {
    pub fn new(program: AsText) -> Command {
        Command { program: program.text.clone(), name: program.text.clone(), words: Vec::new(), envs: Vec::new(), bare: false, dir: String::new(), group: -1,
            io: vec![Stdio::inherit(), Stdio::inherit(), Stdio::inherit()], set: vec![0, 0, 0] }
    }
    pub fn arg(&mut self, a: AsText) -> &mut Command { self.words.push(a.text.clone()); self }
    pub fn args(&mut self, all: AsTexts) -> &mut Command { for a in all.iter() { self.words.push(a.clone()); } self }
    pub fn arg0(&mut self, a: AsText) -> &mut Command { self.name = a.text.clone(); self }
    pub fn env(&mut self, k: AsText, v: AsText) -> &mut Command { self.envs.push(k.text.clone()); self.envs.push("=".to_string() + &v.text); self }
    pub fn env_remove(&mut self, k: AsText) -> &mut Command { self.envs.push(k.text.clone()); self.envs.push(String::new()); self }
    pub fn env_clear(&mut self) -> &mut Command { self.envs.clear(); self.bare = true; self }
    pub fn current_dir(&mut self, p: AsPath) -> &mut Command { self.dir = p.text.clone(); self }
    pub fn process_group(&mut self, group: i32) -> &mut Command { self.group = group as i64; self }
    pub fn stdin(&mut self, s: Stdio) -> &mut Command { self.io[0] = s; self.set[0] = 1; self }
    pub fn stdout(&mut self, s: Stdio) -> &mut Command { self.io[1] = s; self.set[1] = 1; self }
    pub fn stderr(&mut self, s: Stdio) -> &mut Command { self.io[2] = s; self.set[2] = 1; self }
    pub fn get_program(&self) -> &OsStr { std_os(self.program.clone()) }
    pub fn get_args(&self) -> Vec<OsStr> { let mut out: Vec<OsStr> = Vec::new(); for a in self.words.iter() { out.push(OsStr { text: a.clone() }); } out }
    pub fn get_current_dir(&self) -> Option<&Path> { if self.dir.is_empty() { None } else { Some(Path { text: self.dir.clone() }) } }
    pub fn get_envs(&self) -> Vec<(OsStr, Option<OsStr>)> {
        let mut names: Vec<String> = Vec::new();
        let mut i = 0;
        while i < self.envs.len() { if !names.contains(self.envs[i].clone()) { names.push(self.envs[i].clone()); } i += 2; }
        names.sort();
        let mut out: Vec<(OsStr, Option<OsStr>)> = Vec::new();
        for n in names.iter() {
            let mut v = String::new();
            let mut j = 0;
            while j < self.envs.len() { if self.envs[j] == n { v = self.envs[j + 1].clone(); } j += 2; }
            if v.is_empty() { out.push((OsStr { text: n.clone() }, None)); }
            else { out.push((OsStr { text: n.clone() }, Some(OsStr { text: v.slice(1) }))); }
        }
        out
    }
    fn plan(&self, other: i64) -> Vec<i64> {
        let mut how: Vec<i64> = Vec::new();
        for i in 0..3 {
            let set = self.set[i] == 1;
            how.push(if set { self.io[i].how } else if i == 0 && other == 3 { 2 } else { other });
            how.push(if set { self.io[i].h } else { 0 });
        }
        how.push(self.group);
        how.push(if self.bare { 1 } else { 0 });
        how
    }
    fn all_words(&self) -> Vec<String> { let mut w: Vec<String> = Vec::new(); w.push(self.name.clone()); for a in self.words.iter() { w.push(a.clone()); } w }
    fn start(&self, other: i64) -> Result<Child, Error> {
        let mut out: Vec<i64> = Vec::new();
        let h = clack_std_proc_spawn(&self.program, &self.all_words(), &self.envs, &self.plan(other), &self.dir, &mut out);
        if h < 0 { return Err(failed(h)); }
        Ok(Child {
            stdin: if out[0] != 0 { Some(ChildStdin { h: out[0] }) } else { None },
            stdout: if out[1] != 0 { Some(ChildStdout { h: out[1] }) } else { None },
            stderr: if out[2] != 0 { Some(ChildStdout { h: out[2] }) } else { None },
            p: h,
        })
    }
    pub fn spawn(&mut self) -> Result<Child, Error> { self.start(1) }
    pub fn status(&mut self) -> Result<ExitStatus, Error> { let mut c = self.start(1)?; c.wait() }
    pub fn output(&mut self) -> Result<Output, Error> { let c = self.start(3)?; c.wait_with_output() }
    pub fn exec(&mut self) -> Error { failed(clack_std_proc_exec(&self.program, &self.all_words(), &self.envs, &self.plan(1), &self.dir)) }
    pub fn std_debug(&self) -> String {
        let mut s = String::new();
        if !self.dir.is_empty() { s.push_str(&format!("cd {:?} && ", self.dir)); }
        let mut i = 0;
        while i < self.envs.len() { if !self.envs[i + 1].is_empty() { s.push_str(&format!("{}={:?} ", self.envs[i], self.envs[i + 1].slice(1))); } i += 2; }
        s.push_str(&format!("{:?}", self.program));
        for a in self.words.iter() { s.push_str(&format!(" {:?}", a)); }
        s
    }
}

pub struct ChildStdin { h: i64 }

impl ChildStdin {
    pub fn write(&self, b: AsBytes) -> Result<usize, Error> { count_of(clack_std_fd_write(self.h, b)) }
    pub fn write_all(&self, b: AsBytes) -> Result<(), Error> { done(clack_std_fd_write_all(self.h, b)) }
    pub fn flush(&self) -> Result<(), Error> { Ok(()) }
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
    pub fn std_drop(&mut self) { clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> ChildStdin { ChildStdin { h: clack_std_fd_keep(self.h) } }
}

pub struct ChildStdout { h: i64 }

impl ChildStdout {
    pub fn read(&self, out: &mut [u8]) -> Result<usize, Error> { count_of(clack_std_fd_read(self.h, out)) }
    pub fn read_exact(&self, out: &mut [u8]) -> Result<(), Error> { done(clack_std_fd_read_exact(self.h, out)) }
    pub fn read_to_end(&self, out: &mut Vec<u8>) -> Result<usize, Error> { count_of(clack_std_fd_read_all(self.h, out, -1)) }
    pub fn read_to_string(&self, onto: &mut String) -> Result<usize, Error> {
        let mut b: Vec<u8> = Vec::new();
        done(clack_std_fd_read_all(self.h, &mut b, -1))?;
        text_from(b, onto)
    }
    pub fn take(self, n: u64) -> Take { Take { h: clack_std_fd_keep(self.h), left: n } }
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
    pub fn std_drop(&mut self) { clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> ChildStdout { ChildStdout { h: clack_std_fd_keep(self.h) } }
}

pub struct Child { pub stdin: Option<ChildStdin>, pub stdout: Option<ChildStdout>, pub stderr: Option<ChildStdout>, p: i64 }

impl Child {
    pub fn id(&self) -> u32 { clack_std_proc_pid(self.p) as u32 }
    pub fn kill(&mut self) -> Result<(), Error> { done(clack_std_proc_kill(self.p)) }
    pub fn wait(&mut self) -> Result<ExitStatus, Error> {
        self.stdin = None;
        let mut raw = 0;
        done(clack_std_proc_wait(self.p, true, &mut raw))?;
        Ok(ExitStatus { raw: raw as i32 })
    }
    pub fn try_wait(&mut self) -> Result<Option<ExitStatus>, Error> {
        let mut raw = 0;
        let r = clack_std_proc_wait(self.p, false, &mut raw);
        if r < 0 { return Err(failed(r)); }
        if r == 0 { Ok(None) } else { Ok(Some(ExitStatus { raw: raw as i32 })) }
    }
    pub fn wait_with_output(self) -> Result<Output, Error> {
        let mut c = self;
        c.stdin = None;
        let mut a: Vec<u8> = Vec::new();
        let mut b: Vec<u8> = Vec::new();
        let x = match &c.stdout { Some(s) => s.h, None => 0 };
        let y = match &c.stderr { Some(s) => s.h, None => 0 };
        done(clack_std_proc_both(x, &mut a, y, &mut b))?;
        let mut raw = 0;
        done(clack_std_proc_wait(c.p, true, &mut raw))?;
        Ok(Output { status: ExitStatus { raw: raw as i32 }, stdout: a, stderr: b })
    }
    pub fn std_drop(&mut self) { clack_std_proc_drop(self.p); }
    pub fn std_keep(&self) { clack_std_proc_keep(self.p); }
}

pub fn id() -> u32 { clack_std_proc_id(0) as u32 }
pub fn abort() -> ! { clack_std_proc_abort(); panic!("abort") }

//@mod std::net
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Shutdown { Read, Write, Both }

#[derive(Clone, PartialEq)]
pub struct SocketAddr { host: String, port: u16 }

impl SocketAddr {
    pub fn port(&self) -> u16 { self.port }
    pub fn ip(&self) -> String { self.host.clone() }
    pub fn std_show(&self) -> String { if self.host.contains(":") { format!("[{}]:{}", self.host, self.port) } else { format!("{}:{}", self.host, self.port) } }
    pub fn std_debug(&self) -> String { self.std_show() }
}

fn address(s: &str) -> SocketAddr {
    let at = s.rfind(":").unwrap_or(0);
    let port = s.slice(at + 1).parse_i64().unwrap_or(0);
    SocketAddr { host: s.slice(0, at), port: port as u16 }
}
fn wait_ms(d: Option<Duration>) -> i64 {
    match d { Some(d) => { let ms = d.secs as i64 * 1000 + ((d.nanos + 999999) / 1000000) as i64; if ms == 0 { 1 } else { ms } } None => 0 }
}
fn end_of(how: Shutdown) -> i64 { match how { Shutdown::Read => 0, Shutdown::Write => 1, Shutdown::Both => 2 } }

pub struct TcpStream { h: i64 }

impl TcpStream {
    pub fn connect(at: AsText) -> Result<TcpStream, Error> {
        let h = clack_std_sock_open(&at.text, -1, 0, 0);
        if h < 0 { Err(failed(h)) } else { Ok(TcpStream { h: h }) }
    }
    pub fn connect_timeout(at: &SocketAddr, d: Duration) -> Result<TcpStream, Error> {
        let h = clack_std_sock_open(&at.std_show(), -1, 0, wait_ms(Some(d)));
        if h < 0 { Err(failed(h)) } else { Ok(TcpStream { h: h }) }
    }
    pub fn peer_addr(&self) -> Result<SocketAddr, Error> { let mut e = 0; let s = clack_std_sock_name(self.h, true, &mut e); if e < 0 { Err(failed(e)) } else { Ok(address(&s)) } }
    pub fn local_addr(&self) -> Result<SocketAddr, Error> { let mut e = 0; let s = clack_std_sock_name(self.h, false, &mut e); if e < 0 { Err(failed(e)) } else { Ok(address(&s)) } }
    pub fn set_nodelay(&self, on: bool) -> Result<(), Error> { done(clack_std_sock_set(self.h, 3, if on { 1 } else { 0 })) }
    pub fn set_nonblocking(&self, on: bool) -> Result<(), Error> { done(clack_std_sock_set(self.h, 2, if on { 1 } else { 0 })) }
    pub fn set_read_timeout(&self, d: Option<Duration>) -> Result<(), Error> { done(clack_std_sock_set(self.h, 0, wait_ms(d))) }
    pub fn set_write_timeout(&self, d: Option<Duration>) -> Result<(), Error> { done(clack_std_sock_set(self.h, 1, wait_ms(d))) }
    pub fn shutdown(&self, how: Shutdown) -> Result<(), Error> { done(clack_std_sock_set(self.h, 4, end_of(how))) }
    pub fn try_clone(&self) -> Result<TcpStream, Error> { let h = clack_std_fd_dup(self.h); if h < 0 { Err(failed(h)) } else { Ok(TcpStream { h: h }) } }
    pub fn read(&self, out: &mut [u8]) -> Result<usize, Error> { count_of(clack_std_fd_read(self.h, out)) }
    pub fn read_exact(&self, out: &mut [u8]) -> Result<(), Error> { done(clack_std_fd_read_exact(self.h, out)) }
    pub fn read_to_end(&self, out: &mut Vec<u8>) -> Result<usize, Error> { count_of(clack_std_fd_read_all(self.h, out, -1)) }
    pub fn read_to_string(&self, onto: &mut String) -> Result<usize, Error> {
        let mut b: Vec<u8> = Vec::new();
        done(clack_std_fd_read_all(self.h, &mut b, -1))?;
        text_from(b, onto)
    }
    pub fn take(self, n: u64) -> Take { Take { h: clack_std_fd_keep(self.h), left: n } }
    pub fn write(&self, b: AsBytes) -> Result<usize, Error> { count_of(clack_std_fd_write(self.h, b)) }
    pub fn write_all(&self, b: AsBytes) -> Result<(), Error> { done(clack_std_fd_write_all(self.h, b)) }
    pub fn flush(&self) -> Result<(), Error> { Ok(()) }
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
    pub fn std_drop(&mut self) { clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> TcpStream { TcpStream { h: clack_std_fd_keep(self.h) } }
}

pub struct TcpListener { h: i64 }

impl TcpListener {
    pub fn bind(at: AsText) -> Result<TcpListener, Error> {
        let h = clack_std_sock_open(&at.text, -1, 1, 0);
        if h < 0 { Err(failed(h)) } else { Ok(TcpListener { h: h }) }
    }
    pub fn accept(&self) -> Result<(TcpStream, SocketAddr), Error> {
        let mut from = String::new();
        let h = clack_std_sock_accept(self.h, &mut from);
        if h < 0 { Err(failed(h)) } else { Ok((TcpStream { h: h }, address(&from))) }
    }
    pub fn incoming(&self) -> Incoming { Incoming { h: clack_std_fd_keep(self.h) } }
    pub fn local_addr(&self) -> Result<SocketAddr, Error> { let mut e = 0; let s = clack_std_sock_name(self.h, false, &mut e); if e < 0 { Err(failed(e)) } else { Ok(address(&s)) } }
    pub fn set_nonblocking(&self, on: bool) -> Result<(), Error> { done(clack_std_sock_set(self.h, 2, if on { 1 } else { 0 })) }
    pub fn try_clone(&self) -> Result<TcpListener, Error> { let h = clack_std_fd_dup(self.h); if h < 0 { Err(failed(h)) } else { Ok(TcpListener { h: h }) } }
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
    pub fn std_drop(&mut self) { clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> TcpListener { TcpListener { h: clack_std_fd_keep(self.h) } }
}

pub struct Incoming { h: i64 }

impl Incoming {
    pub fn next(&mut self) -> Option<Result<TcpStream, Error>> {
        let mut from = String::new();
        let h = clack_std_sock_accept(self.h, &mut from);
        if h < 0 { Some(Err(failed(h))) } else { Some(Ok(TcpStream { h: h })) }
    }
    pub fn std_drop(&mut self) { clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> Incoming { Incoming { h: clack_std_fd_keep(self.h) } }
}

//@mod std::os::unix::net
pub struct UnixStream { h: i64 }

impl UnixStream {
    pub fn connect(at: AsPath) -> Result<UnixStream, Error> {
        let h = clack_std_sock_open(&at.text, 0, 2, 0);
        if h < 0 { Err(failed(h)) } else { Ok(UnixStream { h: h }) }
    }
    pub fn pair() -> Result<(UnixStream, UnixStream), Error> {
        let mut b = 0;
        let a = clack_std_sock_pair(&mut b);
        if a < 0 { Err(failed(a)) } else { Ok((UnixStream { h: a }, UnixStream { h: b })) }
    }
    pub fn set_nonblocking(&self, on: bool) -> Result<(), Error> { done(clack_std_sock_set(self.h, 2, if on { 1 } else { 0 })) }
    pub fn set_read_timeout(&self, d: Option<Duration>) -> Result<(), Error> { done(clack_std_sock_set(self.h, 0, wait_ms(d))) }
    pub fn set_write_timeout(&self, d: Option<Duration>) -> Result<(), Error> { done(clack_std_sock_set(self.h, 1, wait_ms(d))) }
    pub fn shutdown(&self, how: Shutdown) -> Result<(), Error> { done(clack_std_sock_set(self.h, 4, end_of(how))) }
    pub fn try_clone(&self) -> Result<UnixStream, Error> { let h = clack_std_fd_dup(self.h); if h < 0 { Err(failed(h)) } else { Ok(UnixStream { h: h }) } }
    pub fn from_raw_fd(fd: i32) -> UnixStream { UnixStream { h: clack_std_fd_wrap(fd as i64) } }
    pub fn read(&self, out: &mut [u8]) -> Result<usize, Error> { count_of(clack_std_fd_read(self.h, out)) }
    pub fn read_exact(&self, out: &mut [u8]) -> Result<(), Error> { done(clack_std_fd_read_exact(self.h, out)) }
    pub fn read_to_end(&self, out: &mut Vec<u8>) -> Result<usize, Error> { count_of(clack_std_fd_read_all(self.h, out, -1)) }
    pub fn read_to_string(&self, onto: &mut String) -> Result<usize, Error> {
        let mut b: Vec<u8> = Vec::new();
        done(clack_std_fd_read_all(self.h, &mut b, -1))?;
        text_from(b, onto)
    }
    pub fn take(self, n: u64) -> Take { Take { h: clack_std_fd_keep(self.h), left: n } }
    pub fn write(&self, b: AsBytes) -> Result<usize, Error> { count_of(clack_std_fd_write(self.h, b)) }
    pub fn write_all(&self, b: AsBytes) -> Result<(), Error> { done(clack_std_fd_write_all(self.h, b)) }
    pub fn flush(&self) -> Result<(), Error> { Ok(()) }
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
    pub fn into_raw_fd(self) -> i32 { clack_std_fd_take(self.h) as i32 }
    pub fn std_drop(&mut self) { clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> UnixStream { UnixStream { h: clack_std_fd_keep(self.h) } }
}

pub struct UnixListener { h: i64 }

impl UnixListener {
    pub fn bind(at: AsPath) -> Result<UnixListener, Error> {
        let h = clack_std_sock_open(&at.text, 0, 3, 0);
        if h < 0 { Err(failed(h)) } else { Ok(UnixListener { h: h }) }
    }
    pub fn accept(&self) -> Result<(UnixStream, String), Error> {
        let mut from = String::new();
        let h = clack_std_sock_accept(self.h, &mut from);
        if h < 0 { Err(failed(h)) } else { Ok((UnixStream { h: h }, from)) }
    }
    pub fn incoming(&self) -> UnixIncoming { UnixIncoming { h: clack_std_fd_keep(self.h) } }
    pub fn set_nonblocking(&self, on: bool) -> Result<(), Error> { done(clack_std_sock_set(self.h, 2, if on { 1 } else { 0 })) }
    pub fn try_clone(&self) -> Result<UnixListener, Error> { let h = clack_std_fd_dup(self.h); if h < 0 { Err(failed(h)) } else { Ok(UnixListener { h: h }) } }
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
    pub fn std_drop(&mut self) { clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> UnixListener { UnixListener { h: clack_std_fd_keep(self.h) } }
}

pub struct UnixIncoming { h: i64 }

impl UnixIncoming {
    pub fn next(&mut self) -> Option<Result<UnixStream, Error>> {
        let mut from = String::new();
        let h = clack_std_sock_accept(self.h, &mut from);
        if h < 0 { Some(Err(failed(h))) } else { Some(Ok(UnixStream { h: h })) }
    }
    pub fn std_drop(&mut self) { clack_std_fd_drop(self.h); }
    pub fn std_copy(&self) -> UnixIncoming { UnixIncoming { h: clack_std_fd_keep(self.h) } }
}
