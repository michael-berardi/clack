// The part of Rust's standard library that is written in Clack, under Rust's names. It is compiled into the compiler as text, read by a
// program that names something of it, and only what the program uses goes any further (compiler/stdlib_sema.h).
//
// Rules for this file: `//@mod` says which module follows, and every item starts in the first column. What is `pub` can be named by a
// program: a type or a trait by its name, a function or a constant by what follows the `__`. `//@name path Type` gives a type another
// name. In the program each type here ends in `__std`. `#[text]` is a type that is a text to the stages after type checking, `#[pointer]`
// one that stands for the element in its `v`, as a Box does. No bound of a function here is checked before it is used.

extern "C" {
    #[axiom] fn clack_std_pure_utf8(s: &str) -> bool;
    #[axiom] fn clack_std_pure_utf8_lossy(s: &str) -> String;
    #[axiom] fn clack_std_pure_path_join(a: &str, b: &str) -> String;
    #[axiom] fn clack_std_pure_path_part(p: &str, which: i64, ok: &mut bool) -> String;
    #[axiom] fn clack_std_pure_utf8_to(b: &[u8]) -> usize;
    #[axiom] fn clack_std_pure_utf8_more(b: &[u8], at: usize) -> i64;
    #[axiom] fn clack_std_pure_path_hash(p: &str) -> u64;
    #[axiom] fn clack_std_pure_hash(p: &str) -> u64;
    #[axiom] fn clack_std_pure_hash_num(n: u64) -> u64;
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
    #[axiom] fn clack_std_pure_text_of(b: &mut Vec<u8>) -> String;
    #[axiom] fn clack_std_c_text(p: usize) -> String;
    #[axiom] fn clack_std_pure_bytes(s: &str) -> Vec<u8>;
    #[axiom] fn clack_std_ptr_text(p: *const i8) -> String;
    #[axiom] fn clack_std_ptr_at(p: *const i8) -> usize;
    #[axiom] fn clack_std_ptr_copy(from: *const u8, to: *mut u8, n: usize);
    #[axiom] fn clack_std_pure_os(which: i64) -> String;
    #[axiom] fn clack_std_fs_open(p: &str, flags: i64, mode: i64) -> i64;
    #[axiom] fn clack_std_fs_stat(p: &str, follow: bool, out: &mut Vec<i64>) -> i64;
    #[axiom] fn clack_std_fs_fstat(h: i64, out: &mut Vec<i64>) -> i64;
    #[axiom] fn clack_std_fs_read(p: &str, out: &mut Vec<u8>) -> i64;
    #[axiom] fn clack_std_fs_write(p: &str, b: &[u8]) -> i64;
    #[axiom] fn clack_std_pure_path_root(p: &str) -> i64;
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
    #[axiom] fn clack_std_fd_write_text(h: i64, s: &str) -> i64;
    #[axiom] fn clack_std_pure_until(from: &[u8], at: usize, to: usize, end: u8, out: &mut Vec<u8>) -> usize;
    #[axiom] fn clack_std_pure_append(out: &mut Vec<u8>, b: &[u8]);
    #[axiom] fn clack_std_pure_see(b: &[u8], at: usize, to: usize) -> Vec<u8>;
    #[axiom] fn clack_std_pure_see_text(s: &str, at: usize) -> Vec<u8>;
    #[axiom] fn clack_std_buf_see(b: i64, out: &mut Vec<u8>) -> i64;
    #[axiom] fn clack_std_buf_skip(b: i64, n: usize);
    #[axiom] fn clack_std_pure_append_text(out: &mut Vec<u8>, s: &str);
    #[axiom] fn clack_std_pure_byte(s: &str, i: usize) -> u8;
    #[axiom] fn clack_std_lock_new(shared: bool) -> i64;
    #[axiom] fn clack_std_lock_take(m: i64, alone: i64, wait: bool) -> bool;
    #[axiom] fn clack_std_lock_give(m: i64);
    #[axiom] fn clack_std_lock_drop(m: i64);
    #[axiom] fn clack_std_lock_bad(m: i64, forget: bool) -> bool;
    #[axiom] fn clack_std_lock_outside(m: i64, id: i64);
    #[axiom] fn clack_std_gate_outside(h: i64, id: i64);
    #[axiom] fn clack_std_panicking() -> bool;
    #[axiom] fn clack_std_gate_new() -> i64;
    #[axiom] fn clack_std_gate_take(h: i64, alone: bool, wait: bool, stoppable: bool) -> bool;
    #[axiom] fn clack_std_gate_give(h: i64);
    #[axiom] fn clack_std_gate_drop(h: i64);
    #[axiom] fn clack_std_cond_new() -> i64;
    #[axiom] fn clack_std_cond_wake(c: i64, all: bool);
    #[axiom] fn clack_std_cond_wait(c: i64, m: i64, ns: i64) -> bool;
    #[axiom] fn clack_std_cond_drop(c: i64);
    #[axiom] fn clack_std_atom_new(n: i64) -> i64;
    #[axiom] fn clack_std_atom_drop(a: i64);
    #[axiom] fn clack_std_atom_do(a: i64, what: i64, x: i64, y: i64) -> i64;
    #[axiom] fn clack_std_atom_swap_if(a: i64, x: i64, y: i64, ok: &mut bool) -> i64;
    #[axiom] fn clack_std_atom_fence();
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
    #[axiom] fn clack_std_env_get(k: &str, ok: &mut bool) -> String;
    #[axiom] fn clack_std_env_put(k: &str, v: &str, there: bool);
    #[axiom] fn clack_std_env_all() -> Vec<String>;
    #[axiom] fn clack_std_env_dir(what: i64, e: &mut i64) -> String;
    #[axiom] fn clack_std_env_chdir(p: &str) -> i64;
    #[axiom] fn clack_std_time_now(what: i64) -> i64;
    #[axiom] fn clack_std_time_wall(nanos: &mut u32) -> i64;
    #[axiom] fn clack_std_time_sleep(secs: u64, nanos: u32);
    #[axiom] fn clack_std_thread_cpus() -> i64;
    #[axiom] fn clack_std_thread_yield();
    #[axiom] fn clack_std_thread_name(name: &str);
    #[axiom] fn clack_std_seat_named(name: &str);
    #[axiom] fn clack_std_seat_name_of(task: i64, name: &str);
    #[axiom] fn clack_std_seat_mine() -> i64;
    #[axiom] fn clack_std_seat_of(task: i64) -> i64;
    #[axiom] fn clack_std_seat_keep(seat: i64) -> i64;
    #[axiom] fn clack_std_seat_drop(seat: i64);
    #[axiom] fn clack_std_seat_wake(seat: i64);
    #[axiom] fn clack_std_seat_wait(nanos: i64);
    #[axiom] fn clack_std_seat_id(seat: i64) -> u64;
    #[axiom] fn clack_std_seat_name(seat: i64, out: &mut String) -> bool;
    #[axiom] fn clack_std_proc_id(what: i64) -> i64;
    #[axiom] fn clack_std_proc_exit(code: i32);
    #[axiom] fn clack_std_proc_abort();
    #[axiom] fn clack_std_proc_spawn(program: &str, args: &[String], envs: &[String], how: &[i64], cwd: &str, hold: bool, out: &mut Vec<i64>) -> i64;
    #[axiom] fn clack_std_proc_go(e: i64);
    #[axiom] fn clack_std_proc_exec(program: &str, args: &[String], envs: &[String], how: &[i64], cwd: &str) -> i64;
    #[axiom] fn clack_std_proc_keep(h: i64) -> i64;
    #[axiom] fn clack_std_proc_drop(h: i64);
    #[axiom] fn clack_std_proc_ends(h: i64);
    #[axiom] fn clack_std_proc_pid(h: i64) -> i64;
    #[axiom] fn clack_std_proc_wait(h: i64, block: bool, raw: &mut i64) -> i64;
    #[axiom] fn clack_std_proc_kill(h: i64) -> i64;
    #[axiom] fn clack_std_proc_both(a: i64, x: &mut Vec<u8>, b: i64, y: &mut Vec<u8>) -> i64;
    #[axiom] fn clack_std_pure_net_text(hi: u64, lo: u64) -> String;
    #[axiom] fn clack_std_pure_net_parse(s: &str, what: i64, out: &mut Vec<i64>) -> bool;
    #[axiom] fn clack_std_pure_net_why(code: i64) -> String;
    #[axiom] fn clack_std_sock_find(host: &str, port: i64, out: &mut Vec<i64>) -> i64;
    #[axiom] fn clack_std_sock_open(to: &[i64], what: i64, ms: i64) -> i64;
    #[axiom] fn clack_std_sock_path(at: &str, what: i64) -> i64;
    #[axiom] fn clack_std_sock_task(h: i64, on: bool) -> i64;
    #[axiom] fn clack_std_bell_new() -> i64;
    #[axiom] fn clack_std_bell_drop(b: i64);
    #[axiom] fn clack_std_bell_of(b: i64, task: i64);
    #[axiom] fn clack_std_bell_next(b: i64, wait: bool) -> i64;
    #[axiom] fn clack_std_task_keep(task: i64) -> i64;
    #[axiom] fn clack_std_task_drop(task: i64);
    #[axiom] fn clack_std_task_abort(task: i64);
    #[axiom] fn clack_std_task_over(task: i64) -> bool;
    #[axiom] fn clack_std_task_stopped() -> bool;
    #[axiom] fn clack_std_task_here();
    #[axiom] fn clack_std_task_paused();
    #[axiom] fn clack_std_sock_wait(h: i64, write: bool) -> i64;
    #[axiom] fn clack_std_sock_try(h: i64, b: &mut [u8], write: bool) -> i64;
    #[axiom] fn clack_std_sock_who(h: i64, out: &mut Vec<i64>) -> i64;
    #[axiom] fn clack_std_sock_path_of(h: i64, peer: bool, e: &mut i64) -> String;
    #[axiom] fn clack_std_sock_accept(h: i64, from: &mut Vec<i64>) -> i64;
    #[axiom] fn clack_std_sock_pair(other: &mut i64) -> i64;
    #[axiom] fn clack_std_sock_name(h: i64, peer: bool, out: &mut Vec<i64>) -> i64;
    #[axiom] fn clack_std_sock_set(h: i64, what: i64, v: i64) -> i64;
}
//@mod std::path
// How a path or a name may be given: `AsRef<Path>` and `AsRef<OsStr>` say what fits, and `text__` gives it.
trait AsText { fn text__(&self) -> &str; }
impl AsText for String { fn text__(&self) -> &str { self } }
impl AsRef<Path> for String { fn as_ref(&self) -> &Path { self } }
impl AsRef<Path> for Path { fn as_ref(&self) -> &Path { self } }
impl AsRef<Path> for OsStr { fn as_ref(&self) -> &Path { self } }
impl AsRef<Path> for Component { fn as_ref(&self) -> &Path { self.as_os_str() } }
impl AsRef<OsStr> for String { fn as_ref(&self) -> &OsStr { self } }
impl AsRef<OsStr> for Path { fn as_ref(&self) -> &OsStr { self } }
impl AsRef<OsStr> for OsStr { fn as_ref(&self) -> &OsStr { self } }
impl AsRef<OsStr> for Component { fn as_ref(&self) -> &OsStr { self.as_os_str() } }
impl AsText for Component { fn text__(&self) -> &str { self.as_os_str() } }
fn std__path(s: String) -> Path { s }
fn std__os(s: String) -> OsStr { s }
fn std__c(s: String) -> CString { s }

#[derive(Clone, Hash)]
#[text]
pub struct Path {}
//@name std::path::PathBuf Path

impl<P: AsRef<Path>> FromIterator<P> for Path { fn from_iter<I: Iterator<Item = P>>(it: I) -> Path { let mut all = Path::new("").to_path_buf(); let mut it = it; while let Some(p) = it.next() { all.push(p); } all } }
impl Path {
    fn text__(&self) -> &str { self }
    #[fresh] pub fn new<P: AsRef<OsStr>>(s: P) -> &Path { std__path(s.text__().to_string()) }
    #[fresh] pub fn as_os_str(&self) -> &OsStr { std__os(self.text__().to_string()) }
    pub fn into_os_string(self) -> OsStr { std__os(self.text__().to_string()) }
    #[fresh] pub fn as_path(&self) -> &Path { std__path(self.text__().to_string()) }
    pub fn to_path_buf(&self) -> Path { std__path(self.text__().to_string()) }
    pub fn into_path_buf(self) -> Path { std__path(self.text__().to_string()) }
    pub fn into_boxed_path(self) -> Path { std__path(self.text__().to_string()) }
    #[fresh] pub fn to_str(&self) -> Option<&str> { if clack_std_pure_utf8(self.text__()) { Some(self.text__().to_string()) } else { None } }
    pub fn to_string_lossy(&self) -> String { clack_std_pure_utf8_lossy(self.text__()) }
    pub fn display(&self) -> String { clack_std_pure_utf8_lossy(self.text__()) }
    pub fn join<P: AsRef<Path>>(&self, more: P) -> Path { std__path(clack_std_pure_path_join(self.text__(), more.text__())) }
    pub fn push<P: AsRef<Path>>(&mut self, more: P) { *self = std__path(clack_std_pure_path_join(self.text__(), more.text__())); }
    pub fn pop(&mut self) -> bool {
        let mut ok = false;
        let up = clack_std_pure_path_part(self.text__(), 0, &mut ok);
        if ok { *self = std__path(up); }
        ok
    }
    pub fn clear(&mut self) { *self = std__path(String::new()); }
    #[fresh] pub fn parent(&self) -> Option<&Path> {
        let mut ok = false;
        let up = clack_std_pure_path_part(self.text__(), 0, &mut ok);
        if ok { Some(std__path(up)) } else { None }
    }
    #[fresh] pub fn file_name(&self) -> Option<&OsStr> {
        let mut ok = false;
        let name = clack_std_pure_path_part(self.text__(), 1, &mut ok);
        if ok { Some(std__os(name)) } else { None }
    }
    #[fresh] pub fn file_stem(&self) -> Option<&OsStr> {
        let mut ok = false;
        let name = clack_std_pure_path_part(self.text__(), 2, &mut ok);
        if ok { Some(std__os(name)) } else { None }
    }
    #[fresh] pub fn extension(&self) -> Option<&OsStr> {
        let mut ok = false;
        let name = clack_std_pure_path_part(self.text__(), 3, &mut ok);
        if ok { Some(std__os(name)) } else { None }
    }
    pub fn set_file_name<P: AsRef<OsStr>>(&mut self, name: P) { *self = std__path(clack_std_pure_path_with(self.text__(), name.text__(), 0)); }
    pub fn with_file_name<P: AsRef<OsStr>>(&self, name: P) -> Path { std__path(clack_std_pure_path_with(self.text__(), name.text__(), 0)) }
    pub fn with_extension<P: AsRef<OsStr>>(&self, name: P) -> Path { std__path(clack_std_pure_path_with(self.text__(), name.text__(), 1)) }
    pub fn set_extension<P: AsRef<OsStr>>(&mut self, name: P) -> bool {
        let ext = name.text__();
        if ext.contains("/") || (cfg!(windows) && ext.contains("\\")) { panic!("extension cannot contain path separators"); }
        let mut ok = false;
        clack_std_pure_path_part(self.text__(), 1, &mut ok);
        if ok { *self = std__path(clack_std_pure_path_with(self.text__(), ext, 1)); }
        ok
    }
    pub fn is_absolute(&self) -> bool { if cfg!(windows) { clack_std_pure_path_root(self.text__()) == 3 } else { self.text__().starts_with("/") } }
    pub fn is_relative(&self) -> bool { !self.is_absolute() }
    pub fn has_root(&self) -> bool { if cfg!(windows) { clack_std_pure_path_root(self.text__()) & 1 == 1 } else { self.text__().starts_with("/") } }
    pub fn starts_with<P: AsRef<Path>>(&self, other: P) -> bool { clack_std_pure_path_starts(self.text__(), other.text__()) }
    pub fn ends_with<P: AsRef<Path>>(&self, other: P) -> bool { clack_std_pure_path_ends(self.text__(), other.text__()) }
    #[fresh] pub fn strip_prefix<P: AsRef<Path>>(&self, other: P) -> Result<&Path, StripPrefixError> {
        let mut ok = false;
        let rest = clack_std_pure_path_strip(self.text__(), other.text__(), &mut ok);
        if ok { Ok(std__path(rest)) } else { Err(StripPrefixError { none: 0 }) }
    }
    pub fn components(&self) -> Vec<Component> {
        let mut out: Vec<Component> = Vec::new();
        for c in clack_std_pure_path_components(self.text__()) {
            if cfg!(windows) && out.is_empty() && clack_std_pure_path_root(self.text__()) >= 2 { out.push(Component::Prefix(std__prefix(c))); }
            else if c == path__MAIN_SEPARATOR_STR { out.push(Component::RootDir); }
            else if c == "." { out.push(Component::CurDir); }
            else if c == ".." { out.push(Component::ParentDir); }
            else { out.push(Component::Normal(std__os(c.clone()))); }
        }
        out
    }
    #[fresh] pub fn iter(&self) -> Vec<&OsStr> {
        let mut out: Vec<&OsStr> = Vec::new();
        for c in clack_std_pure_path_components(self.text__()) { out.push(std__os(c.clone())); }
        out
    }
    #[fresh] pub fn ancestors(&self) -> Vec<&Path> {
        let mut out: Vec<&Path> = Vec::new();
        for c in clack_std_pure_path_ancestors(self.text__()) { out.push(std__path(c.clone())); }
        out
    }
    pub fn exists(&self) -> bool { let mut v: Vec<i64> = Vec::new(); clack_std_fs_stat(self.text__(), true, &mut v) >= 0 }
    pub fn try_exists(&self) -> Result<bool, Error> {
        let mut v: Vec<i64> = Vec::new();
        let r = clack_std_fs_stat(self.text__(), true, &mut v);
        if r >= 0 { return Ok(true); }
        let e = Error::from_raw_os_error((-r) as i32);
        if e.kind() == ErrorKind::NotFound { Ok(false) } else { Err(e) }
    }
    pub fn is_file(&self) -> bool { match std__symlink_or(self, true) { Ok(m) => m.is_file(), Err(_) => false } }
    pub fn is_dir(&self) -> bool { match std__symlink_or(self, true) { Ok(m) => m.is_dir(), Err(_) => false } }
    pub fn is_symlink(&self) -> bool { match std__symlink_or(self, false) { Ok(m) => m.is_symlink(), Err(_) => false } }
    pub fn metadata(&self) -> Result<Metadata, Error> { std__symlink_or(self, true) }
    pub fn symlink_metadata(&self) -> Result<Metadata, Error> { std__symlink_or(self, false) }
    pub fn canonicalize(&self) -> Result<Path, Error> { fs__canonicalize(self) }
    pub fn read_link(&self) -> Result<Path, Error> { fs__read_link(self) }
    pub fn read_dir(&self) -> Result<ReadDir, Error> { fs__read_dir(self) }
    pub fn debug__(&self) -> String { format!("{:?}", clack_std_pure_utf8_lossy(self.text__())) }
}
impl<P: AsRef<OsStr>> From<P> for Path { fn from(s: P) -> Path { std__path(s.text__().to_string()) } }
impl Default for Path { fn default() -> Path { std__path(String::new()) } }
impl PartialEq for Path { fn eq(&self, other: &Path) -> bool { clack_std_pure_path_cmp(self.text__(), other.text__()) == 0 } }
impl Eq for Path {}
impl PartialOrd for Path { fn partial_cmp(&self, other: &Path) -> Option<Ordering> { Some(self.cmp(other)) } }
impl Ord for Path { fn cmp(&self, other: &Path) -> Ordering { clack_std_pure_path_cmp(self.text__(), other.text__()).cmp(&0) } }
impl Debug for Path { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.debug__()) } }

#[derive(Clone, PartialEq)]
pub struct StripPrefixError { none: i64 }

impl StripPrefixError {
    pub fn show__(&self) -> String { "prefix not found".to_string() }
    pub fn debug__(&self) -> String { "StripPrefixError(())".to_string() }
}
impl Error for StripPrefixError {}
impl Display for StripPrefixError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.show__()) } }
impl Debug for StripPrefixError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.debug__()) } }

// What a path of Windows begins with; elsewhere no path has it.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Prefix { Verbatim(&OsStr), VerbatimUNC(&OsStr, &OsStr), VerbatimDisk(u8), DeviceNS(&OsStr), UNC(&OsStr, &OsStr), Disk(u8) }
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct PrefixComponent { raw: &OsStr, parsed: Prefix }
impl PrefixComponent {
    pub fn kind(&self) -> Prefix { self.parsed.clone() }
    #[fresh] pub fn as_os_str(&self) -> &OsStr { std__os(self.raw.text__().to_string()) }
}

fn std__prefix(raw: &str) -> PrefixComponent {
    let s = raw.replace("/", "\\");
    let upper = |c: &str| c.as_bytes()[0].to_ascii_uppercase();
    let two = |t: &str| match t.split_once("\\") { Some((a, b)) => (a.to_string(), b.to_string()), None => (t.to_string(), String::new()) };
    let parsed = if let Some(rest) = s.strip_prefix("\\\\?\\UNC\\") { let (a, b) = two(rest); Prefix::VerbatimUNC(std__os(a), std__os(b)) }
        else if let Some(rest) = s.strip_prefix("\\\\?\\") { if rest.len() == 2 && rest.ends_with(":") { Prefix::VerbatimDisk(upper(rest)) } else { Prefix::Verbatim(std__os(rest.to_string())) } }
        else if let Some(rest) = s.strip_prefix("\\\\.\\") { Prefix::DeviceNS(std__os(rest.to_string())) }
        else if let Some(rest) = s.strip_prefix("\\\\") { let (a, b) = two(rest); Prefix::UNC(std__os(a), std__os(b)) }
        else { Prefix::Disk(upper(&s)) };
    PrefixComponent { raw: std__os(raw.to_string()), parsed: parsed }
}
impl Prefix { pub fn is_verbatim(&self) -> bool { match self { Prefix::Verbatim(_) | Prefix::VerbatimUNC(_, _) | Prefix::VerbatimDisk(_) => true, _ => false } } }

#[derive(Clone, Debug, PartialEq)]
pub enum Component { Prefix(PrefixComponent), RootDir, CurDir, ParentDir, Normal(&OsStr) }

impl Component {
    #[fresh] pub fn as_os_str(&self) -> &OsStr {
        match self {
            Component::Prefix(p) => p.as_os_str(),
            Component::RootDir => std__os(path__MAIN_SEPARATOR_STR.to_string()),
            Component::CurDir => std__os(".".to_string()),
            Component::ParentDir => std__os("..".to_string()),
            Component::Normal(name) => std__os(name.text__().to_string()),
        }
    }
}

pub const path__MAIN_SEPARATOR: char = if cfg!(windows) { '\\' } else { '/' };
pub const path__MAIN_SEPARATOR_STR: &str = if cfg!(windows) { "\\" } else { "/" };

//@mod std::ffi
#[derive(Clone, Hash)]
#[text]
pub struct OsStr {}
//@name std::ffi::OsString OsStr

impl OsStr {
    fn text__(&self) -> &str { self }
    #[fresh] pub fn new<P: AsRef<OsStr>>(s: P) -> &OsStr { std__os(s.text__().to_string()) }
    #[fresh] pub fn from_bytes(b: &[u8]) -> &OsStr { std__os(clack_std_pure_text(b)) }
    pub fn from_vec(b: Vec<u8>) -> OsStr { std__os(clack_std_pure_text(&b)) }
    #[fresh] pub fn as_os_str(&self) -> &OsStr { std__os(self.text__().to_string()) }
    pub fn to_os_string(&self) -> OsStr { std__os(self.text__().to_string()) }
    #[fresh] pub fn to_str(&self) -> Option<&str> { if clack_std_pure_utf8(self.text__()) { Some(self.text__().to_string()) } else { None } }
    pub fn to_string_lossy(&self) -> String { clack_std_pure_utf8_lossy(self.text__()) }
    pub fn display(&self) -> String { clack_std_pure_utf8_lossy(self.text__()) }
    pub fn into_string(self) -> Result<String, OsStr> {
        if clack_std_pure_utf8(self.text__()) { Ok(self.text__().to_string()) } else { Err(std__os(self.text__().to_string())) }
    }
    pub fn as_bytes(&self) -> Vec<u8> { clack_std_pure_bytes(self.text__()) }
    pub fn as_encoded_bytes(&self) -> Vec<u8> { clack_std_pure_bytes(self.text__()) }
    pub fn into_vec(self) -> Vec<u8> { clack_std_pure_bytes(self.text__()) }
    pub fn len(&self) -> usize { self.text__().len() }
    pub fn is_empty(&self) -> bool { self.text__().is_empty() }
    pub fn push<P: AsRef<OsStr>>(&mut self, more: P) { let mut t = self.text__().to_string(); t.push_str(more.text__()); *self = std__os(t); }
    pub fn clear(&mut self) { *self = std__os(String::new()); }
    pub fn eq_ignore_ascii_case<P: AsRef<OsStr>>(&self, other: P) -> bool { self.text__().eq_ignore_ascii_case(other.text__()) }
    pub fn to_ascii_lowercase(&self) -> OsStr { std__os(self.text__().to_ascii_lowercase()) }
    pub fn debug__(&self) -> String { format!("{:?}", clack_std_pure_utf8_lossy(self.text__())) }
}
impl<P: AsRef<OsStr>> From<P> for OsStr { fn from(s: P) -> OsStr { std__os(s.text__().to_string()) } }
impl Default for OsStr { fn default() -> OsStr { std__os(String::new()) } }
impl PartialEq for OsStr { fn eq(&self, other: &OsStr) -> bool { self.text__() == other.text__() } }
impl PartialEq<str> for OsStr { fn eq(&self, other: &str) -> bool { self.text__() == other } }
impl Eq for OsStr {}
impl PartialOrd for OsStr { fn partial_cmp(&self, other: &OsStr) -> Option<Ordering> { Some(self.cmp(other)) } }
impl Ord for OsStr { fn cmp(&self, other: &OsStr) -> Ordering { self.text__().to_string().cmp(other.text__().to_string()) } }
impl Debug for OsStr { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.debug__()) } }

// A text for C, without a 0 in it. A C function is given one as `x.as_ptr()`, and what it gets ends in a 0.
#[derive(Clone, Hash)]
#[text]
pub struct CString {}
//@name std::ffi::CStr CString

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct NulError { at: usize, bytes: Vec<u8> }
impl NulError {
    pub fn nul_position(&self) -> usize { self.at }
    pub fn into_vec(self) -> Vec<u8> { self.bytes }
}
impl Display for NulError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&format!("nul byte found in provided data at position: {}", self.at)) } }
impl Error for NulError {}

// What a CString is made of.
trait ForC__ { fn for_c__(&self) -> String; }
impl ForC__ for String { fn for_c__(&self) -> String { self.clone() } }
impl ForC__ for Vec<u8> { fn for_c__(&self) -> String { clack_std_pure_text(self) } }
impl<T: ForC__> ForC__ for &T { fn for_c__(&self) -> String { (**self).for_c__() } }

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
//@name std::ffi::FromBytesUntilNulError UntilNulError
pub struct UntilNulError {}
impl Display for UntilNulError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str("data provided does not contain a nul") } }
impl Error for UntilNulError {}
#[derive(Clone, Debug, PartialEq, Eq)]
//@name std::ffi::FromBytesWithNulError WithNulError
pub enum WithNulError { InteriorNul { position: usize }, NotNulTerminated }
impl Display for WithNulError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { match self { WithNulError::InteriorNul { position } => f.write_str(&format!("data provided contains an interior nul byte at byte position {}", position)), WithNulError::NotNulTerminated => f.write_str("data provided is not nul terminated") } } }
impl Error for WithNulError {}

impl CString {
    fn text__(&self) -> &str { self }
    pub fn from_bytes_until_nul(b: &[u8]) -> Result<CString, UntilNulError> { let mut at = 0usize; while at < b.len() { if b[at] == 0 { return Ok(std__c(clack_std_pure_text(&b[..at]))); } at += 1; } Err(UntilNulError {}) }
    pub fn from_bytes_with_nul(b: &[u8]) -> Result<CString, WithNulError> {
        let mut at = 0usize; while at < b.len() && b[at] != 0 { at += 1; }
        if at >= b.len() { Err(WithNulError::NotNulTerminated) } else if at + 1 < b.len() { Err(WithNulError::InteriorNul { position: at }) } else { Ok(std__c(clack_std_pure_text(&b[..at]))) }
    }
    pub fn new<T: ForC__>(t: T) -> Result<CString, NulError> {
        let s = t.for_c__(); let bytes = clack_std_pure_bytes(&s); let mut at = 0usize;
        while at < bytes.len() { if bytes[at] == 0 { return Err(NulError { at: at, bytes: bytes }); } at += 1; }
        Ok(std__c(s))
    }
    // A copy of what C has there, up to its 0.
    #[fresh] pub fn from_ptr(p: *const i8) -> &CString { std__c(clack_std_c_text(p as usize)) }
    pub fn to_str(&self) -> Result<&str, Utf8Error> { match str__from_utf8(&clack_std_pure_bytes(self.text__())) { Ok(_) => Ok(self.text__()), Err(e) => Err(e) } }
    pub fn to_string_lossy(&self) -> String { clack_std_pure_utf8_lossy(self.text__()) }
    pub fn into_string(self) -> Result<String, Utf8Error> { str__from_utf8(&clack_std_pure_bytes(self.text__())) }
    #[fresh] pub fn as_c_str(&self) -> &CString { std__c(self.text__().to_string()) }
    pub fn to_owned(&self) -> CString { std__c(self.text__().to_string()) }
    pub fn to_bytes(&self) -> Vec<u8> { clack_std_pure_bytes(self.text__()) }
    pub fn as_bytes(&self) -> Vec<u8> { clack_std_pure_bytes(self.text__()) }
    pub fn into_bytes(self) -> Vec<u8> { clack_std_pure_bytes(self.text__()) }
    pub fn to_bytes_with_nul(&self) -> Vec<u8> { let mut b = clack_std_pure_bytes(self.text__()); b.push(0); b }
    pub fn count_bytes(&self) -> usize { self.text__().len() }
    pub fn is_empty(&self) -> bool { self.text__().is_empty() }
}
impl Default for CString { fn default() -> CString { std__c(String::new()) } }
impl PartialEq for CString { fn eq(&self, other: &CString) -> bool { self.text__() == other.text__() } }
impl Eq for CString {}
impl Debug for CString { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&format!("{:?}", clack_std_pure_utf8_lossy(self.text__()))) } }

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
    pub fn show__(&self) -> String {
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
impl Display for ErrorKind { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.show__()) } }

fn std__kind_of(code: i64) -> ErrorKind {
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
    pub fn new<E: Display>(kind: ErrorKind, text: E) -> Error { Error { how: 2, code: 0, sort: kind, text: text.to_string() } }
    pub fn other<E: Display>(text: E) -> Error { Error { how: 2, code: 0, sort: ErrorKind::Other, text: text.to_string() } }
    pub fn from_raw_os_error(code: i32) -> Error { Error { how: 1, code: code, sort: std__kind_of(code as i64), text: String::new() } }
    pub fn last_os_error() -> Error { Error::from_raw_os_error(clack_std_proc_id(2) as i32) }
    pub fn kind(&self) -> ErrorKind { self.sort }
    pub fn raw_os_error(&self) -> Option<i32> { if self.how == 1 { Some(self.code) } else { None } }
    pub fn show__(&self) -> String {
        if self.how == 1 { return format!("{} (os error {})", clack_std_pure_errno_text(self.code as i64), self.code); }
        if self.how == 0 { return self.sort.show__(); }
        self.text.clone()
    }
    pub fn debug__(&self) -> String {
        if self.how == 1 { return format!("Os {{ code: {}, kind: {:?}, message: {:?} }}", self.code, self.sort, clack_std_pure_errno_text(self.code as i64)); }
        if self.how == 0 { return format!("Kind({:?})", self.sort); }
        if self.how == 3 { return format!("Error {{ kind: {:?}, message: {:?} }}", self.sort, self.text); }
        format!("Custom {{ kind: {:?}, error: {:?} }}", self.sort, self.text)
    }
}
impl From<NulError> for Error { fn from(e: NulError) -> Error { std__fixed_error(ErrorKind::InvalidInput, "data provided contains a nul byte") } }
impl From<ErrorKind> for Error { fn from(kind: ErrorKind) -> Error { Error { how: 0, code: 0, sort: kind, text: String::new() } } }
impl Error for Error {}
impl Display for Error { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.show__()) } }
impl Debug for Error { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.debug__()) } }

fn std__fixed_error(kind: ErrorKind, text: &str) -> Error { Error { how: 3, code: 0, sort: kind, text: text.to_string() } }
fn std__done(r: i64) -> Result<(), Error> { if r < 0 { Err(std__failed(r)) } else { Ok(()) } }
fn std__count_of(r: i64) -> Result<usize, Error> { if r < 0 { Err(std__failed(r)) } else { Ok(r as usize) } }
fn std__failed(r: i64) -> Error {
    if r == -100001 { return std__fixed_error(ErrorKind::UnexpectedEof, "failed to fill whole buffer"); }
    if r == -100002 { return std__fixed_error(ErrorKind::WriteZero, "failed to write whole buffer"); }
    if r == -100003 { return std__fixed_error(ErrorKind::InvalidData, "stream did not contain valid UTF-8"); }
    if r == -100004 { return std__fixed_error(ErrorKind::InvalidInput, "file name contained an unexpected NUL byte"); }
    if r == -100005 { return std__fixed_error(ErrorKind::TimedOut, "connection timed out"); }
    if r == -100006 { return std__fixed_error(ErrorKind::InvalidInput, "creating or truncating a file requires write or append access"); }
    if r == -100007 { return std__fixed_error(ErrorKind::InvalidInput, "paths must not contain interior null bytes"); }
    if r == -100008 { return std__fixed_error(ErrorKind::InvalidInput, "path must be shorter than SUN_LEN"); }
    if r == -100009 { return std__fixed_error(ErrorKind::UnexpectedEof, "early eof"); }  // as tokio says it
    if r == -100010 { return std__fixed_error(ErrorKind::NotFound, "program not found"); }
    if r == -100011 { return std__fixed_error(ErrorKind::InvalidInput, "batch file arguments are invalid"); }
    if r == -100012 { return std__fixed_error(ErrorKind::InvalidInput, "Windows file names may not contain `\"` or end with `\\`"); }
    if r < -105000 { return Error { how: 2, code: 0, sort: ErrorKind::Uncategorized, text: format!("failed to lookup address information: {}", clack_std_pure_net_why(r)) }; }
    Error::from_raw_os_error((-r) as i32)
}
fn std__text_from(b: Vec<u8>, onto: &mut String) -> Result<usize, Error> {
    let s = clack_std_pure_text(&b);
    if !clack_std_pure_utf8(&s) { return Err(std__failed(-100003)); }
    onto.push_str(&s);
    Ok(b.len())
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum SeekFrom { Start(u64), End(i64), Current(i64) }

pub trait Read {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error>;
    fn read_to_end(&mut self, out: &mut Vec<u8>) -> Result<usize, Error> {
        let mut b: Vec<u8> = vec![0; 32768];
        let mut all: usize = 0;
        loop {
            let n = self.read(&mut b)?;
            if n == 0 { return Ok(all); }
            for i in 0..n { out.push(b[i]); }
            all += n;
        }
    }
    fn read_to_string(&mut self, onto: &mut String) -> Result<usize, Error> {
        let mut b: Vec<u8> = Vec::new();
        self.read_to_end(&mut b)?;
        std__text_from(b, onto)
    }
    fn read_exact(&mut self, out: &mut [u8]) -> Result<(), Error> {
        let mut at: usize = 0;
        while at < out.len() {
            let mut b: Vec<u8> = vec![0; out.len() - at];
            let n = self.read(&mut b)?;
            if n == 0 { return Err(std__failed(-100001)); }
            for i in 0..n { out[at + i] = b[i]; }
            at += n;
        }
        Ok(())
    }
    fn by_ref(&mut self) -> &mut Self { self }
    fn take(self, n: u64) -> Limited<Self> { Limited { inner: self, left: n, seen: std__seen() } }
    fn chain<N: Read>(self, next: N) -> Chained<Self, N> { Chained { first: self, second: next, over: false } }
}
pub trait Write {
    fn write(&mut self, b: &[u8]) -> Result<usize, Error>;
    fn flush(&mut self) -> Result<(), Error>;
    fn write_all(&mut self, b: &[u8]) -> Result<(), Error> {
        let mut at: usize = 0;
        while at < b.len() {
            let n = if at == 0 { self.write(b)? } else { self.write(&b.slice(at, b.len()))? };
            if n == 0 { return Err(std__fixed_error(ErrorKind::WriteZero, "failed to write whole buffer")); }
            at += n;
        }
        Ok(())
    }
    fn write_str(&mut self, s: &str) -> Result<(), Error> { self.write_all(&s.as_bytes()) }
    fn end__(&mut self) -> Result<(), Error> { self.flush() }
}
pub trait BufRead: Read {
    fn fill_buf(&mut self) -> Result<&[u8], Error>;
    fn consume(&mut self, n: usize);
    fn read_until(&mut self, end: u8, out: &mut Vec<u8>) -> Result<usize, Error> {
        let mut all: usize = 0;
        loop {
            let (used, over) = std__until_in(self.fill_buf()?, end, out);
            self.consume(used);
            all += used;
            if over { return Ok(all); }
        }
    }
    fn read_line(&mut self, onto: &mut String) -> Result<usize, Error> {
        let mut b: Vec<u8> = Vec::new();
        self.read_until(10, &mut b)?;
        std__text_from(b, onto)
    }
    fn lines(self) -> Lines<Self> { Lines { inner: self } }
    fn split(self, end: u8) -> Split<Self> { Split { inner: self, end: end } }
}
// What `fill_buf` shows of a buffer: a list whose bytes are those of the buffer. It is only read while that is lent, and frees nothing.
struct Seen { part: Vec<u8> }
fn std__seen() -> Seen { Seen { part: Vec::new() } }
impl Drop for Seen { fn drop(&mut self) { self.part.forget__(); } }
impl Clone for Seen { fn clone(&self) -> Seen { std__seen() } }
// Takes from b up to `end`, or all of it: how much, and whether that was the last there is to take.
fn std__until_in(b: &[u8], end: u8, out: &mut Vec<u8>) -> (usize, bool) {
    if b.len() == 0 { return (0, true); }
    let n = clack_std_pure_until(b, 0, b.len(), end, out);
    (n, b[n - 1] == end)
}
pub trait Seek {
    fn seek(&mut self, to: SeekFrom) -> Result<u64, Error>;
    fn rewind(&mut self) -> Result<(), Error> { self.seek(SeekFrom::Start(0))?; Ok(()) }
    fn stream_position(&mut self) -> Result<u64, Error> { self.seek(SeekFrom::Current(0)) }
    fn seek_relative(&mut self, by: i64) -> Result<(), Error> { self.seek(SeekFrom::Current(by))?; Ok(()) }
}
impl<S: Seek> Seek for &mut S {
    fn seek(&mut self, to: SeekFrom) -> Result<u64, Error> { (**self).seek(to) }
    fn stream_position(&mut self) -> Result<u64, Error> { (**self).stream_position() }
}
// What has a file of the system: `Source` can be read, `Sink` written.
trait Handle { fn handle__(&self) -> i64; }
trait Source: Handle {}
trait Sink: Handle { fn close__(&self) -> i64 { 0 } }
impl<H: Source> Read for H {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> { std__count_of(clack_std_fd_read(self.handle__(), out)) }
    fn read_to_end(&mut self, out: &mut Vec<u8>) -> Result<usize, Error> { std__count_of(clack_std_fd_read_all(self.handle__(), out, -1)) }
    fn read_exact(&mut self, out: &mut [u8]) -> Result<(), Error> { std__done(clack_std_fd_read_exact(self.handle__(), out)) }
}
impl<H: Sink> Write for H {
    fn write(&mut self, b: &[u8]) -> Result<usize, Error> { std__count_of(clack_std_fd_write(self.handle__(), b)) }
    fn flush(&mut self) -> Result<(), Error> { Ok(()) }
    fn write_all(&mut self, b: &[u8]) -> Result<(), Error> { std__done(clack_std_fd_write_all(self.handle__(), b)) }
    fn write_str(&mut self, s: &str) -> Result<(), Error> { std__done(clack_std_fd_write_text(self.handle__(), s)) }
    fn end__(&mut self) -> Result<(), Error> { std__done(self.close__()) }
}

pub struct Stdin { h: i64 }

impl Stdin {
    pub fn lock(&self) -> StdinLock { StdinLock { b: clack_std_buf_new(self.h, 0, false), seen: std__seen() } }
    pub fn read_line(&self, onto: &mut String) -> Result<usize, Error> { let mut r = self.lock(); r.read_line(onto) }
    pub fn lines(self) -> Lines<StdinLock> { let r = self.lock(); r.lines() }
    pub fn is_terminal(&self) -> bool { std::io::is_tty() }
    pub fn as_raw_fd(&self) -> i32 { 0 }
}
impl Read for Stdin {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> { let mut r = self.lock(); r.read(out) }
    fn read_to_end(&mut self, out: &mut Vec<u8>) -> Result<usize, Error> { let mut r = self.lock(); r.read_to_end(out) }
    fn read_exact(&mut self, out: &mut [u8]) -> Result<(), Error> { let mut r = self.lock(); r.read_exact(out) }
}
impl Drop for Stdin { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

pub struct StdinLock { b: i64, seen: Seen }

impl Read for StdinLock {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> { std__count_of(clack_std_buf_read(self.b, out)) }
    fn read_to_end(&mut self, out: &mut Vec<u8>) -> Result<usize, Error> { std__count_of(clack_std_buf_read_all(self.b, out)) }
    fn read_exact(&mut self, out: &mut [u8]) -> Result<(), Error> { std__done(clack_std_buf_read_exact(self.b, out)) }
}
impl BufRead for StdinLock {
    fn fill_buf(&mut self) -> Result<&[u8], Error> { std__count_of(clack_std_buf_see(self.b, &mut self.seen.part))?; Ok(&self.seen.part) }
    fn consume(&mut self, n: usize) { clack_std_buf_skip(self.b, n); }
    fn read_until(&mut self, end: u8, out: &mut Vec<u8>) -> Result<usize, Error> { std__count_of(clack_std_buf_until(self.b, end, out)) }
}
impl Drop for StdinLock { fn drop(&mut self) { clack_std_buf_drop(self.b); } }

pub struct Stdout { h: i64 }
//@name std::io::Stderr Stdout
//@name std::io::StdoutLock Stdout
//@name std::io::StderrLock Stdout

impl Stdout {
    pub fn lock(&self) -> Stdout { Stdout { h: clack_std_fd_keep(self.h) } }
    pub fn is_terminal(&self) -> bool { if clack_std_fd_raw(self.h) == 1 { std::io::stdout_is_tty() } else { std::io::stderr_is_tty() } }
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
}
impl Write for Stdout {
    fn write(&mut self, b: &[u8]) -> Result<usize, Error> { std::io::flush(); std__count_of(clack_std_fd_write(self.h, b)) }
    fn flush(&mut self) -> Result<(), Error> { std::io::flush(); Ok(()) }
    fn write_all(&mut self, b: &[u8]) -> Result<(), Error> { std::io::flush(); std__done(clack_std_fd_write_all(self.h, b)) }
    fn write_str(&mut self, s: &str) -> Result<(), Error> { std::io::flush(); std__done(clack_std_fd_write_text(self.h, s)) }
}
impl Drop for Stdout { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

pub fn io__stdin() -> Stdin { Stdin { h: clack_std_fd_wrap(0) } }
pub fn io__stdout() -> Stdout { Stdout { h: clack_std_fd_wrap(1) } }
pub fn io__stderr() -> Stdout { Stdout { h: clack_std_fd_wrap(2) } }
pub fn io__read_to_string<R: Read>(from: R) -> Result<String, Error> {
    let mut r = from;
    let mut s = String::new();
    r.read_to_string(&mut s)?;
    Ok(s)
}
pub fn io__copy<R: Read, W: Write>(from: &mut R, to: &mut W) -> Result<u64, Error> {
    let mut b: Vec<u8> = vec![0; 65536];
    let mut all: u64 = 0;
    loop {
        let n = from.read(&mut b)?;
        if n == 0 { return Ok(all); }
        if n == b.len() { to.write_all(&b)?; } else { to.write_all(&b.slice(0, n))?; }
        all += n as u64;
    }
}

pub struct BufReader<R> { inner: R, buf: Vec<u8>, at: usize, end: usize, seen: Seen }

impl<R: Read> BufReader<R> {
    pub fn new(inner: R) -> BufReader<R> { BufReader::with_capacity(8192, inner) }
    pub fn with_capacity(room: usize, inner: R) -> BufReader<R> { BufReader { inner: inner, buf: vec![0; room], at: 0, end: 0, seen: std__seen() } }
    pub fn capacity(&self) -> usize { self.buf.len() }
    pub fn buffer(&self) -> &[u8] { &self.buf[self.at..self.end] }
    pub fn get_ref(&self) -> &R { &self.inner }
    pub fn get_mut(&mut self) -> &mut R { &mut self.inner }
    pub fn into_inner(self) -> R { self.inner }
    fn more(&mut self) -> Result<bool, Error> {
        if self.at < self.end { return Ok(true); }
        self.at = 0;
        self.end = 0;
        self.end = self.inner.read(&mut self.buf)?;
        Ok(self.end > 0)
    }
}
impl<R: Read> Read for BufReader<R> {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> {
        if self.at == self.end && out.len() >= self.buf.len() { return self.inner.read(out); }
        if !self.more()? { return Ok(0); }
        let n = std__least(self.end - self.at, out.len());
        for i in 0..n { out[i] = self.buf[self.at + i]; }
        self.at += n;
        Ok(n)
    }
}
impl<R: Read + Seek> Seek for BufReader<R> {
    fn seek(&mut self, to: SeekFrom) -> Result<u64, Error> {
        let ahead = (self.end - self.at) as i64;
        let to = match to { SeekFrom::Current(n) => SeekFrom::Current(n - ahead), other => other };
        self.at = 0;
        self.end = 0;
        self.inner.seek(to)
    }
    fn stream_position(&mut self) -> Result<u64, Error> { Ok(self.inner.stream_position()? - (self.end - self.at) as u64) }
    fn seek_relative(&mut self, by: i64) -> Result<(), Error> {
        let at = self.at as i64 + by;
        if at >= 0 && at <= self.end as i64 { self.at = at as usize; return Ok(()); }
        self.seek(SeekFrom::Current(by))?;
        Ok(())
    }
}
impl<R: Read> BufRead for BufReader<R> {
    fn fill_buf(&mut self) -> Result<&[u8], Error> {
        self.more()?;
        self.seen = Seen { part: clack_std_pure_see(&self.buf, self.at, self.end) };
        Ok(&self.seen.part)
    }
    fn consume(&mut self, n: usize) { self.at = std__least(self.at + n, self.end); }
    fn read_until(&mut self, end: u8, out: &mut Vec<u8>) -> Result<usize, Error> {
        let mut all: usize = 0;
        loop {
            if !self.more()? { return Ok(all); }
            let n = clack_std_pure_until(&self.buf, self.at, self.end, end, out);
            self.at += n;
            all += n;
            if self.buf[self.at - 1] == end { return Ok(all); }
        }
    }
}

impl<R: Read> Read for &mut R {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> { (**self).read(out) }
    fn read_to_end(&mut self, out: &mut Vec<u8>) -> Result<usize, Error> { (**self).read_to_end(out) }
}
impl<R: BufRead> BufRead for &mut R {
    fn fill_buf(&mut self) -> Result<&[u8], Error> { (**self).fill_buf() }
    fn consume(&mut self, n: usize) { (**self).consume(n); }
    fn read_until(&mut self, end: u8, out: &mut Vec<u8>) -> Result<usize, Error> { (**self).read_until(end, out) }
}

impl<R: Read> Read for Box<R> {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> { (**self).read(out) }
    fn read_to_end(&mut self, out: &mut Vec<u8>) -> Result<usize, Error> { (**self).read_to_end(out) }
    fn read_exact(&mut self, out: &mut [u8]) -> Result<(), Error> { (**self).read_exact(out) }
}
impl<I: Iterator> Iterator for Box<I> { type Item = I::Item; fn next(&mut self) -> Option<I::Item> { (**self).next() } }
impl<R: BufRead> BufRead for Box<R> {
    fn fill_buf(&mut self) -> Result<&[u8], Error> { (**self).fill_buf() }
    fn consume(&mut self, n: usize) { (**self).consume(n); }
    fn read_until(&mut self, end: u8, out: &mut Vec<u8>) -> Result<usize, Error> { (**self).read_until(end, out) }
}
// What `text.as_bytes()` gives is a list of its own here; reading takes from its front.
impl Read for Vec<u8> {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> {
        let n = std__least(self.len(), out.len());
        for i in 0..n { out[i] = self[i]; }
        self.drain(0..n);
        Ok(n)
    }
}

impl BufRead for Vec<u8> {
    fn fill_buf(&mut self) -> Result<&[u8], Error> { Ok(self) }
    fn consume(&mut self, n: usize) { self.drain(0..n); }
}

// One reader after the other.
pub struct Chained<A, B> { first: A, second: B, over: bool }
//@name std::io::Chain Chained
impl<A: Read, B: Read> Read for Chained<A, B> {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> {
        if !self.over {
            let n = self.first.read(out)?;
            if n > 0 || out.len() == 0 { return Ok(n); }
            self.over = true;
        }
        self.second.read(out)
    }
}
impl<A: BufRead, B: BufRead> BufRead for Chained<A, B> {
    fn fill_buf(&mut self) -> Result<&[u8], Error> {
        if !self.over && self.first.fill_buf()?.len() == 0 { self.over = true; }
        if self.over { self.second.fill_buf() } else { self.first.fill_buf() }
    }
    fn consume(&mut self, n: usize) { if self.over { self.second.consume(n); } else { self.first.consume(n); } }
}
impl<A, B> Chained<A, B> { pub fn into_inner(self) -> (A, B) { (self.first, self.second) } }

// A `&[u8]` goes on over the bytes it refers to.
impl Read for &[u8] {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> {
        let n = std__least(self.len(), out.len());
        for i in 0..n { out[i] = self[i]; }
        *self = &self[n..];
        Ok(n)
    }
}
impl BufRead for &[u8] {
    fn fill_buf(&mut self) -> Result<&[u8], Error> { Ok(*self) }
    fn consume(&mut self, n: usize) { *self = &self[n..]; }
}

pub struct Lines<B> { inner: B }

impl<B: BufRead> Iterator for Lines<B> {
    type Item = Result<String, Error>;
    fn next(&mut self) -> Option<Result<String, Error>> {
        let mut b: Vec<u8> = Vec::new();
        match self.inner.read_until(10, &mut b) { Ok(n) => { if n == 0 { return None; } } Err(e) => { return Some(Err(e)); } }
        if b[b.len() - 1] == 10 { b.pop(); if !b.is_empty() && b[b.len() - 1] == 13 { b.pop(); } }
        let mut s = String::new();
        match std__text_from(b, &mut s) { Ok(_) => Some(Ok(s)), Err(e) => Some(Err(e)) }
    }
}

impl<B: BufRead> Lines<B> { pub fn next_line(&mut self) -> Result<Option<String>, Error> { match self.next() { Some(Ok(s)) => Ok(Some(s)), Some(Err(e)) => Err(e), None => Ok(None) } } }  // as tokio has it

pub struct Split<B> { inner: B, end: u8 }

impl<B: BufRead> Iterator for Split<B> {
    type Item = Result<Vec<u8>, Error>;
    fn next(&mut self) -> Option<Result<Vec<u8>, Error>> {
        let mut b: Vec<u8> = Vec::new();
        match self.inner.read_until(self.end, &mut b) { Ok(n) => { if n == 0 { return None; } } Err(e) => { return Some(Err(e)); } }
        if b[b.len() - 1] == self.end { b.pop(); }
        Some(Ok(b))
    }
}

// The writer is in a list of one so that `into_inner` can take it out.
pub struct BufWriter<W: Write> { inner: Vec<W>, buf: Vec<u8>, room: usize }
//@name std::io::LineWriter BufWriter

impl<W: Write> BufWriter<W> {
    pub fn new(inner: W) -> BufWriter<W> { BufWriter::with_capacity(8192, inner) }
    pub fn with_capacity(room: usize, inner: W) -> BufWriter<W> { BufWriter { inner: vec![inner], buf: Vec::with_capacity(room), room: room } }
    pub fn get_ref(&self) -> &W { &self.inner[0] }
    pub fn capacity(&self) -> usize { self.room }
    pub fn buffer(&self) -> &[u8] { &self.buf }
    pub fn get_mut(&mut self) -> &mut W { &mut self.inner[0] }
    pub fn into_inner(self) -> Result<W, Error> {
        let mut me = self;
        me.empty()?;
        Ok(me.inner.remove(0))
    }
    fn empty(&mut self) -> Result<(), Error> {
        if self.buf.is_empty() { return Ok(()); }
        let r = self.inner[0].write_all(&self.buf);
        self.buf.clear();
        r
    }
}
impl<W: Write> Write for BufWriter<W> {
    fn write(&mut self, b: &[u8]) -> Result<usize, Error> { self.write_all(b)?; Ok(b.len()) }
    fn write_all(&mut self, b: &[u8]) -> Result<(), Error> {
        if self.buf.len() + b.len() > self.room { self.empty()?; }
        if b.len() >= self.room { return self.inner[0].write_all(b); }
        clack_std_pure_append(&mut self.buf, b);
        Ok(())
    }
    fn write_str(&mut self, s: &str) -> Result<(), Error> {
        if self.buf.len() + s.len() > self.room { self.empty()?; }
        if s.len() >= self.room { return self.inner[0].write_str(s); }
        clack_std_pure_append_text(&mut self.buf, s);
        Ok(())
    }
    fn flush(&mut self) -> Result<(), Error> { self.empty()?; self.inner[0].flush() }
}
impl<W: Write + Seek> Seek for BufWriter<W> { fn seek(&mut self, to: SeekFrom) -> Result<u64, Error> { self.empty()?; self.inner[0].seek(to) } }
impl<W: Write> Drop for BufWriter<W> { fn drop(&mut self) { if !self.inner.is_empty() { let _ = self.empty(); } } }

impl<W: Write> Write for &mut W {
    fn write(&mut self, b: &[u8]) -> Result<usize, Error> { (**self).write(b) }
    fn write_all(&mut self, b: &[u8]) -> Result<(), Error> { (**self).write_all(b) }
    fn write_str(&mut self, s: &str) -> Result<(), Error> { (**self).write_str(s) }
    fn flush(&mut self) -> Result<(), Error> { (**self).flush() }
}
impl<W: Write> Write for Box<W> {
    fn write(&mut self, b: &[u8]) -> Result<usize, Error> { (**self).write(b) }
    fn write_all(&mut self, b: &[u8]) -> Result<(), Error> { (**self).write_all(b) }
    fn write_str(&mut self, s: &str) -> Result<(), Error> { (**self).write_str(s) }
    fn flush(&mut self) -> Result<(), Error> { (**self).flush() }
}
// A `&mut [u8]` is written over from its start on, and goes on behind that.
impl Write for &mut [u8] {
    fn write(&mut self, b: &[u8]) -> Result<usize, Error> {
        let all = mem__take(self); let n = std__least(all.len(), b.len()); let (now, rest) = all.split_at_mut(n);
        for i in 0..n { now[i] = b[i]; }
        *self = rest;
        Ok(n)
    }
    fn flush(&mut self) -> Result<(), Error> { Ok(()) }
}
impl Write for Vec<u8> {
    fn write(&mut self, b: &[u8]) -> Result<usize, Error> { clack_std_pure_append(self, b); Ok(b.len()) }
    fn write_all(&mut self, b: &[u8]) -> Result<(), Error> { clack_std_pure_append(self, b); Ok(()) }
    fn write_str(&mut self, s: &str) -> Result<(), Error> { clack_std_pure_append_text(self, s); Ok(()) }
    fn flush(&mut self) -> Result<(), Error> { Ok(()) }
}

pub struct Limited<R> { inner: R, left: u64, seen: Seen }
//@name std::io::Take Limited

impl<R: Read> Limited<R> {
    pub fn limit(&self) -> u64 { self.left }
    pub fn set_limit(&mut self, n: u64) { self.left = n; }
    pub fn into_inner(self) -> R { self.inner }
}
impl<R: Read> Read for Limited<R> {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> {
        if self.left == 0 { return Ok(0); }
        if out.len() as u64 <= self.left { let n = self.inner.read(out)?; self.left -= n as u64; return Ok(n); }
        let mut b: Vec<u8> = vec![0; self.left as usize];
        let n = self.inner.read(&mut b)?;
        for i in 0..n { out[i] = b[i]; }
        self.left -= n as u64;
        Ok(n)
    }
}
impl<R: BufRead> BufRead for Limited<R> {
    fn fill_buf(&mut self) -> Result<&[u8], Error> {
        if self.left == 0 { self.seen = std__seen(); return Ok(&self.seen.part); }
        let b = self.inner.fill_buf()?;
        let n = if (b.len() as u64) < self.left { b.len() } else { self.left as usize };
        self.seen = Seen { part: clack_std_pure_see(b, 0, n) };
        Ok(&self.seen.part)
    }
    fn consume(&mut self, n: usize) { let n = if (n as u64) < self.left { n } else { self.left as usize }; self.left -= n as u64; self.inner.consume(n); }
    fn read_until(&mut self, end: u8, out: &mut Vec<u8>) -> Result<usize, Error> {
        let mut all: usize = 0;
        loop {
            let (used, over) = std__until_in(self.fill_buf()?, end, out);
            self.consume(used);
            all += used;
            if over { return Ok(all); }
        }
    }
}

// What a Cursor can be over.
trait Content { fn size__(&self) -> usize; fn byte__(&self, i: usize) -> u8; fn see__(&self, at: usize) -> Seen; }
impl Content for Vec<u8> { fn size__(&self) -> usize { self.len() } fn byte__(&self, i: usize) -> u8 { self[i] } fn see__(&self, at: usize) -> Seen { Seen { part: clack_std_pure_see(self, at, self.len()) } } }
impl Content for &[u8] { fn size__(&self) -> usize { self.len() } fn byte__(&self, i: usize) -> u8 { self[i] } fn see__(&self, at: usize) -> Seen { Seen { part: clack_std_pure_see(self, at, self.len()) } } }
impl Content for &str { fn size__(&self) -> usize { self.len() } fn byte__(&self, i: usize) -> u8 { clack_std_pure_byte(self, i) } fn see__(&self, at: usize) -> Seen { Seen { part: clack_std_pure_see_text(self, at) } } }
impl Content for String { fn size__(&self) -> usize { self.len() } fn byte__(&self, i: usize) -> u8 { clack_std_pure_byte(self, i) } fn see__(&self, at: usize) -> Seen { Seen { part: clack_std_pure_see_text(self, at) } } }

#[derive(Clone)]
pub struct Cursor<T> { inner: T, pos: u64, seen: Seen }
impl<T: Debug> Debug for Cursor<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.debug_struct("Cursor").field("inner", &self.inner).field("pos", &self.pos).finish() } }

impl<T> Cursor<T> {
    pub fn new(inner: T) -> Cursor<T> { Cursor { inner: inner, pos: 0, seen: std__seen() } }
    pub fn position(&self) -> u64 { self.pos }
    pub fn set_position(&mut self, at: u64) { self.pos = at; }
    pub fn into_inner(self) -> T { self.inner }
    pub fn get_ref(&self) -> &T { &self.inner }
    pub fn get_mut(&mut self) -> &mut T { &mut self.inner }
}
impl<T: Content> Read for Cursor<T> {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> {
        let from = std__least(self.pos as usize, self.inner.size__());
        let n = std__least(self.inner.size__() - from, out.len());
        for i in 0..n { out[i] = self.inner.byte__(from + i); }
        self.pos += n as u64;
        Ok(n)
    }
}
impl<T: Content> BufRead for Cursor<T> {
    fn fill_buf(&mut self) -> Result<&[u8], Error> { let at = std__least(self.pos as usize, self.inner.size__()); self.seen = self.inner.see__(at); Ok(&self.seen.part) }
    fn consume(&mut self, n: usize) { self.pos += n as u64; }
    fn read_until(&mut self, end: u8, out: &mut Vec<u8>) -> Result<usize, Error> {
        let mut n: usize = 0;
        while (self.pos as usize) < self.inner.size__() {
            let b = self.inner.byte__(self.pos as usize);
            out.push(b);
            self.pos += 1;
            n += 1;
            if b == end { break; }
        }
        Ok(n)
    }
}
impl<T: Content> Seek for Cursor<T> {
    fn seek(&mut self, to: SeekFrom) -> Result<u64, Error> {
        let at = match to {
            SeekFrom::Start(n) => n as i64,
            SeekFrom::End(n) => self.inner.size__() as i64 + n,
            SeekFrom::Current(n) => self.pos as i64 + n,
        };
        if at < 0 { return Err(std__fixed_error(ErrorKind::InvalidInput, "invalid seek to a negative or overflowing position")); }
        self.pos = at as u64;
        Ok(self.pos)
    }
}
impl Write for Cursor<Vec<u8>> {
    fn write(&mut self, b: &[u8]) -> Result<usize, Error> {
        for i in 0..b.len() {
            let at = self.pos as usize;
            while self.inner.len() < at { self.inner.push(0); }
            if at < self.inner.len() { self.inner[at] = b[i]; } else { self.inner.push(b[i]); }
            self.pos += 1;
        }
        Ok(b.len())
    }
    fn flush(&mut self) -> Result<(), Error> { Ok(()) }
}

pub struct Empty {}
pub fn io__empty() -> Empty { Empty {} }
pub fn io__sink() -> Empty { Empty {} }
//@name std::io::Sink Empty
impl Read for Empty { fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> { Ok(0) } }
impl Write for Empty { fn write(&mut self, b: &[u8]) -> Result<usize, Error> { Ok(b.len()) } fn flush(&mut self) -> Result<(), Error> { Ok(()) } }

fn std__least(a: usize, b: usize) -> usize { if a < b { a } else { b } }

//@mod std::fmt
pub trait FmtWrite { fn write_str(&mut self, s: &str) -> Result<(), FmtError>; fn write_char(&mut self, c: char) -> Result<(), FmtError> { self.write_str(&c.to_string()) } }
//@name std::fmt::Write FmtWrite
impl FmtWrite for String { fn write_str(&mut self, s: &str) -> Result<(), FmtError> { self.push_str(s); Ok(()) } }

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
    pub fn modified(&self) -> Result<SystemTime, Error> { Ok(SystemTime { secs: self.v[2], nanos: self.v[3] as u32 }) }
    pub fn accessed(&self) -> Result<SystemTime, Error> { Ok(SystemTime { secs: self.v[4], nanos: self.v[5] as u32 }) }
    pub fn created(&self) -> Result<SystemTime, Error> {
        if self.v[8] < 0 { return Err(std__fixed_error(ErrorKind::Unsupported, "creation time is not available on this platform currently")); }
        Ok(SystemTime { secs: self.v[8], nanos: self.v[9] as u32 })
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
    pub fn path(&self) -> Path { std__path(clack_std_pure_path_join(&self.dir, &self.name)) }
    pub fn file_name(&self) -> OsStr { std__os(self.name.clone()) }
    pub fn metadata(&self) -> Result<Metadata, Error> { std__symlink_or(&self.path(), false) }
    pub fn file_type(&self) -> Result<FileType, Error> {
        if self.mode != 0 { return Ok(FileType { mode: self.mode as u32 }); }
        let m = std__symlink_or(&self.path(), false)?;
        Ok(m.file_type())
    }
    pub fn ino(&self) -> u64 { self.ino as u64 }
    pub fn debug__(&self) -> String { format!("DirEntry({:?})", clack_std_pure_path_join(&self.dir, &self.name)) }
}
impl Debug for DirEntry { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.debug__()) } }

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
    pub fn open<P: AsRef<Path>>(&self, p: P) -> Result<File, Error> {
        let mut how = 0;
        if self.reads { how |= 1; }
        if self.writes { how |= 2; }
        if self.appends { how |= 4; }
        if self.cuts { how |= 8; }
        if self.makes { how |= 16; }
        if self.fresh { how |= 32; }
        let h = clack_std_fs_open(p.text__(), how | ((self.flags as i64) << 8), self.mode as i64);
        if h < 0 { Err(std__failed(h)) } else { Ok(File { h: h }) }
    }
}

// What `set_times` sets: a time that is not named stays as it is.
#[derive(Clone, Copy, Debug)]
pub struct FileTimes { accessed: Option<SystemTime>, modified: Option<SystemTime> }
impl FileTimes {
    pub fn new() -> FileTimes { FileTimes { accessed: None, modified: None } }
    pub fn set_accessed(self, t: SystemTime) -> FileTimes { FileTimes { accessed: Some(t), modified: self.modified } }
    pub fn set_modified(self, t: SystemTime) -> FileTimes { FileTimes { accessed: self.accessed, modified: Some(t) } }
}
impl Default for FileTimes { fn default() -> FileTimes { FileTimes::new() } }

pub struct File { h: i64 }

impl Handle for File { fn handle__(&self) -> i64 { self.h } }
impl Source for File {}
impl Sink for File {}
impl File {
    pub fn open<P: AsRef<Path>>(p: P) -> Result<File, Error> { let h = clack_std_fs_open(p.text__(), 1, 438); if h < 0 { Err(std__failed(h)) } else { Ok(File { h: h }) } }
    pub fn create<P: AsRef<Path>>(p: P) -> Result<File, Error> { let h = clack_std_fs_open(p.text__(), 26, 438); if h < 0 { Err(std__failed(h)) } else { Ok(File { h: h }) } }
    pub fn create_new<P: AsRef<Path>>(p: P) -> Result<File, Error> { let h = clack_std_fs_open(p.text__(), 35, 438); if h < 0 { Err(std__failed(h)) } else { Ok(File { h: h }) } }
    pub fn options() -> OpenOptions { OpenOptions::new() }
    pub fn from_raw_fd(fd: i32) -> File { File { h: clack_std_fd_wrap(fd as i64) } }
    pub fn into_raw_fd(self) -> i32 { clack_std_fd_take(self.h) as i32 }
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
    pub fn metadata(&self) -> Result<Metadata, Error> {
        let mut v: Vec<i64> = Vec::new();
        std__done(clack_std_fs_fstat(self.h, &mut v))?;
        Ok(Metadata { v: v })
    }
    pub fn set_permissions(&self, p: Permissions) -> Result<(), Error> { std__done(clack_std_fd_set(self.h, 0, p.mode as i64, 0)) }
    pub fn set_len(&self, n: u64) -> Result<(), Error> { std__done(clack_std_fd_set(self.h, 1, n as i64, 0)) }
    pub fn set_modified(&self, t: SystemTime) -> Result<(), Error> { std__done(clack_std_fd_set(self.h, 2, t.as_ns__(), 0)) }
    pub fn set_times(&self, t: FileTimes) -> Result<(), Error> {
        let mut how = 0; let mut m = 0; let mut a = 0;
        if let Some(at) = t.modified { how |= 1; m = at.as_ns__(); }
        if let Some(at) = t.accessed { how |= 2; a = at.as_ns__(); }
        std__done(clack_std_fd_set(self.h, 4 + how, m, a))
    }
    pub fn lock(&self) -> Result<(), Error> { std__done(clack_std_fd_set(self.h, 3, 0, 0)) }
    pub fn lock_shared(&self) -> Result<(), Error> { std__done(clack_std_fd_set(self.h, 3, 1, 0)) }
    pub fn unlock(&self) -> Result<(), Error> { std__done(clack_std_fd_set(self.h, 3, 2, 0)) }
    /* The error of one that is held elsewhere has the kind WouldBlock; Rust has an enum of its own for it. */
    pub fn try_lock(&self) -> Result<(), Error> { std__done(clack_std_fd_set(self.h, 3, 0, 1)) }
    pub fn try_lock_shared(&self) -> Result<(), Error> { std__done(clack_std_fd_set(self.h, 3, 1, 1)) }
    pub fn sync_all(&self) -> Result<(), Error> { std__done(clack_std_fd_sync(self.h, 0)) }
    pub fn sync_data(&self) -> Result<(), Error> { std__done(clack_std_fd_sync(self.h, 1)) }
    pub fn try_clone(&self) -> Result<File, Error> { let h = clack_std_fd_dup(self.h); if h < 0 { Err(std__failed(h)) } else { Ok(File { h: h }) } }
    pub fn read_at(&self, out: &mut [u8], at: u64) -> Result<usize, Error> { std__count_of(clack_std_fd_at(self.h, out, at, 0)) }
    pub fn read_exact_at(&self, out: &mut [u8], at: u64) -> Result<(), Error> { std__done(clack_std_fd_at(self.h, out, at, 1)) }
    pub fn write_all_at(&self, b: &[u8], at: u64) -> Result<(), Error> { let mut c = b.clone(); std__done(clack_std_fd_at(self.h, &mut c, at, 2)) }
}
impl Seek for File {
    fn seek(&mut self, to: SeekFrom) -> Result<u64, Error> {
        let at = match to {
            SeekFrom::Start(n) => clack_std_fd_seek(self.h, n as i64, 0),
            SeekFrom::End(n) => clack_std_fd_seek(self.h, n, 2),
            SeekFrom::Current(n) => clack_std_fd_seek(self.h, n, 1),
        };
        if at < 0 { Err(std__failed(at)) } else { Ok(at as u64) }
    }
}
// A file, and a connection, is read and written through a `&` to it as well: the system has its place.
impl Read for &File {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> { std__count_of(clack_std_fd_read((**self).h, out)) }
    fn read_to_end(&mut self, out: &mut Vec<u8>) -> Result<usize, Error> { std__count_of(clack_std_fd_read_all((**self).h, out, -1)) }
    fn read_exact(&mut self, out: &mut [u8]) -> Result<(), Error> { std__done(clack_std_fd_read_exact((**self).h, out)) }
}
impl Write for &File {
    fn write(&mut self, b: &[u8]) -> Result<usize, Error> { std__count_of(clack_std_fd_write((**self).h, b)) }
    fn flush(&mut self) -> Result<(), Error> { Ok(()) }
    fn write_all(&mut self, b: &[u8]) -> Result<(), Error> { std__done(clack_std_fd_write_all((**self).h, b)) }
    fn write_str(&mut self, s: &str) -> Result<(), Error> { std__done(clack_std_fd_write_text((**self).h, s)) }
}
impl Seek for &File {
    fn seek(&mut self, to: SeekFrom) -> Result<u64, Error> {
        let at = match to {
            SeekFrom::Start(n) => clack_std_fd_seek((**self).h, n as i64, 0),
            SeekFrom::End(n) => clack_std_fd_seek((**self).h, n, 2),
            SeekFrom::Current(n) => clack_std_fd_seek((**self).h, n, 1),
        };
        if at < 0 { Err(std__failed(at)) } else { Ok(at as u64) }
    }
}
impl Drop for File { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

pub struct DirBuilder { all: bool, mode: u32 }

impl DirBuilder {
    pub fn new() -> DirBuilder { DirBuilder { all: false, mode: 511 } }
    pub fn recursive(&mut self, on: bool) -> &mut DirBuilder { self.all = on; self }
    pub fn mode(&mut self, mode: u32) -> &mut DirBuilder { self.mode = mode; self }
    pub fn create<P: AsRef<Path>>(&self, p: P) -> Result<(), Error> { std__done(clack_std_fs_mkdir(p.text__(), self.mode as i64, self.all)) }
}

fn std__symlink_or(p: &Path, follow: bool) -> Result<Metadata, Error> {
    let mut v: Vec<i64> = Vec::new();
    std__done(clack_std_fs_stat(p.text__(), follow, &mut v))?;
    Ok(Metadata { v: v })
}
pub fn fs__metadata<P: AsRef<Path>>(p: P) -> Result<Metadata, Error> { std__symlink_or(p, true) }
pub fn fs__symlink_metadata<P: AsRef<Path>>(p: P) -> Result<Metadata, Error> { std__symlink_or(p, false) }
pub fn fs__exists<P: AsRef<Path>>(p: P) -> Result<bool, Error> { p.try_exists() }
pub fn fs__read<P: AsRef<Path>>(p: P) -> Result<Vec<u8>, Error> {
    let mut b: Vec<u8> = Vec::new();
    std__done(clack_std_fs_read(p.text__(), &mut b))?;
    Ok(b)
}
pub fn fs__read_to_string<P: AsRef<Path>>(p: P) -> Result<String, Error> {
    let mut b: Vec<u8> = Vec::new();
    std__done(clack_std_fs_read(p.text__(), &mut b))?;
    let s = clack_std_pure_text_of(&mut b);
    if !clack_std_pure_utf8(&s) { return Err(std__failed(-100003)); }
    Ok(s)
}
// The bytes of a file as they may be given: a text is written from where it is.
pub fn fs__write<P: AsRef<Path>, Q: AsRef<[u8]>>(p: P, b: Q) -> Result<(), Error> { let all: &[u8] = b.as_ref(); std__done(clack_std_fs_write(p.text__(), all)) }
pub fn fs__create_dir<P: AsRef<Path>>(p: P) -> Result<(), Error> { std__done(clack_std_fs_mkdir(p.text__(), 511, false)) }
pub fn fs__create_dir_all<P: AsRef<Path>>(p: P) -> Result<(), Error> { std__done(clack_std_fs_mkdir(p.text__(), 511, true)) }
pub fn fs__remove_file<P: AsRef<Path>>(p: P) -> Result<(), Error> { std__done(clack_std_fs_remove(p.text__(), 0)) }
pub fn fs__remove_dir<P: AsRef<Path>>(p: P) -> Result<(), Error> { std__done(clack_std_fs_remove(p.text__(), 1)) }
pub fn fs__remove_dir_all<P: AsRef<Path>>(p: P) -> Result<(), Error> { std__done(clack_std_fs_remove(p.text__(), 2)) }
pub fn fs__rename<P: AsRef<Path>, Q: AsRef<Path>>(a: P, b: Q) -> Result<(), Error> { std__done(clack_std_fs_two(a.text__(), b.text__(), 0)) }
pub fn fs__hard_link<P: AsRef<Path>, Q: AsRef<Path>>(a: P, b: Q) -> Result<(), Error> { std__done(clack_std_fs_two(a.text__(), b.text__(), 1)) }
pub fn fs__copy<P: AsRef<Path>, Q: AsRef<Path>>(a: P, b: Q) -> Result<u64, Error> { let n = clack_std_fs_copy(a.text__(), b.text__()); if n < 0 { Err(std__failed(n)) } else { Ok(n as u64) } }
pub fn fs__set_permissions<P: AsRef<Path>>(p: P, to: Permissions) -> Result<(), Error> { std__done(clack_std_fs_chmod(p.text__(), to.mode as i64)) }
pub fn fs__read_link<P: AsRef<Path>>(p: P) -> Result<Path, Error> {
    let mut e = 0;
    let s = clack_std_fs_link_text(p.text__(), 0, &mut e);
    if e < 0 { Err(std__failed(e)) } else { Ok(std__path(s)) }
}
pub fn fs__canonicalize<P: AsRef<Path>>(p: P) -> Result<Path, Error> {
    let mut e = 0;
    let s = clack_std_fs_link_text(p.text__(), 1, &mut e);
    if e < 0 { Err(std__failed(e)) } else { Ok(std__path(s)) }
}
pub struct ReadDir { left: Vec<Result<DirEntry, Error>> }
impl Iterator for ReadDir { type Item = Result<DirEntry, Error>; fn next(&mut self) -> Option<Result<DirEntry, Error>> { self.left.pop() } }
pub fn fs__read_dir<P: AsRef<Path>>(p: P) -> Result<ReadDir, Error> {
    let mut e = 0;
    let list = clack_std_fs_list(p.text__(), &mut e);
    if e < 0 { return Err(std__failed(e)); }
    let mut out: Vec<Result<DirEntry, Error>> = Vec::new();
    let mut i = 0;
    while i + 2 < list.len() {
        let mode = list[i + 1].parse_i64().unwrap_or(0);
        let ino = list[i + 2].parse_i64().unwrap_or(0);
        out.push(Ok(DirEntry { dir: p.text__().to_string(), name: list[i].clone(), mode: mode, ino: ino }));
        i += 3;
    }
    out.reverse();
    Ok(ReadDir { left: out })
}

//@mod std::os::fd
pub trait AsRawFd { fn as_raw_fd(&self) -> i32; }
impl<H: Handle> AsRawFd for H { fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.handle__()) as i32 } }
//@name std::os::unix::io::AsRawFd AsRawFd
//@name std::os::fd::raw::AsRawFd AsRawFd
// Closed when it goes, once: what is made of one, or gives one, has the same handle or takes its number out of it.
pub struct OwnedFd { h: i64 }
//@name std::os::unix::io::OwnedFd OwnedFd
impl Handle for OwnedFd { fn handle__(&self) -> i64 { self.h } }
impl OwnedFd {
    pub fn from_raw_fd(fd: i32) -> OwnedFd { OwnedFd { h: clack_std_fd_wrap(fd as i64) } }
    pub fn into_raw_fd(self) -> i32 { clack_std_fd_take(self.h) as i32 }
    pub fn try_clone(&self) -> Result<OwnedFd, Error> { let h = clack_std_fd_dup(self.h); if h < 0 { Err(std__failed(h)) } else { Ok(OwnedFd { h: h }) } }
}
impl Drop for OwnedFd { fn drop(&mut self) { clack_std_fd_drop(self.h); } }
impl<H: Handle> From<H> for File { fn from(x: H) -> File { File { h: clack_std_fd_keep(x.handle__()) } } }
impl From<OwnedFd> for TcpStream { fn from(x: OwnedFd) -> TcpStream { TcpStream { h: clack_std_fd_keep(x.h) } } }
impl From<OwnedFd> for TcpListener { fn from(x: OwnedFd) -> TcpListener { TcpListener { h: clack_std_fd_keep(x.h) } } }
impl From<OwnedFd> for UnixStream { fn from(x: OwnedFd) -> UnixStream { UnixStream { h: clack_std_fd_keep(x.h) } } }
impl From<OwnedFd> for UnixListener { fn from(x: OwnedFd) -> UnixListener { UnixListener { h: clack_std_fd_keep(x.h) } } }
impl From<TcpListener> for OwnedFd { fn from(x: TcpListener) -> OwnedFd { OwnedFd { h: clack_std_fd_keep(x.h) } } }
impl From<UnixListener> for OwnedFd { fn from(x: UnixListener) -> OwnedFd { OwnedFd { h: clack_std_fd_keep(x.h) } } }
impl Debug for OwnedFd { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&format!("OwnedFd {{ fd: {} }}", self.as_raw_fd())) } }
impl<H: Handle> From<H> for OwnedFd { fn from(x: H) -> OwnedFd { OwnedFd { h: clack_std_fd_keep(x.handle__()) } } }
#[derive(Clone, Copy)]
pub struct BorrowedFd { fd: i32 }
//@name std::os::unix::io::BorrowedFd BorrowedFd
impl BorrowedFd {
    pub fn borrow_raw(fd: i32) -> BorrowedFd { BorrowedFd { fd: fd } }
    pub fn as_raw_fd(&self) -> i32 { self.fd }
    pub fn as_fd(&self) -> BorrowedFd { *self }
    pub fn try_clone_to_owned(&self) -> Result<OwnedFd, Error> { let of = OwnedFd { h: clack_std_fd_wrap(self.fd as i64) }; let copy = of.try_clone(); clack_std_fd_take(of.h); copy }
}
impl Debug for BorrowedFd { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&format!("BorrowedFd {{ fd: {} }}", self.fd)) } }
pub trait AsFd { fn as_fd(&self) -> BorrowedFd; }
//@name std::os::unix::io::AsFd AsFd
impl<H: Handle> AsFd for H { fn as_fd(&self) -> BorrowedFd { BorrowedFd { fd: clack_std_fd_raw(self.handle__()) as i32 } } }

//@mod std::os::unix::ffi
// What these add is with the types themselves; `Trait::f(&x)` is `x.f()` (compiler/pointers.h).
pub trait OsStrExt {}
pub trait OsStringExt {}

//@mod std::os::unix::fs
pub trait MetadataExt {}
pub trait PermissionsExt {}
pub trait FileTypeExt {}
pub trait OpenOptionsExt {}
pub trait DirBuilderExt {}
pub trait FileExt {}
pub fn unix_fs__symlink<P: AsRef<Path>, Q: AsRef<Path>>(a: P, b: Q) -> Result<(), Error> { std__done(clack_std_fs_two(a.text__(), b.text__(), 2)) }
pub fn unix_fs__chown<P: AsRef<Path>>(p: P, uid: Option<u32>, gid: Option<u32>) -> Result<(), Error> {
    let u = match uid { Some(n) => n as i64, None => -1 };
    let g = match gid { Some(n) => n as i64, None => -1 };
    std__done(clack_std_fs_chown(p.text__(), u, g, true))
}

//@mod std::os::unix::process
pub trait CommandExt {}
pub trait ExitStatusExt {}
pub fn unix_process__parent_id() -> u32 { clack_std_proc_id(1) as u32 }

//@mod std::os::windows::fs
//@name std::os::windows::fs::MetadataExt MetadataExt
//@name std::os::windows::fs::OpenOptionsExt OpenOptionsExt
//@name std::os::windows::fs::FileExt FileExt
pub fn windows_fs__symlink_file<P: AsRef<Path>, Q: AsRef<Path>>(a: P, b: Q) -> Result<(), Error> { std__done(clack_std_fs_two(a.text__(), b.text__(), 2)) }
pub fn windows_fs__symlink_dir<P: AsRef<Path>, Q: AsRef<Path>>(a: P, b: Q) -> Result<(), Error> { std__done(clack_std_fs_two(a.text__(), b.text__(), 3)) }
//@mod std::os::windows::process
//@name std::os::windows::process::CommandExt CommandExt
//@name std::os::windows::process::ExitStatusExt ExitStatusExt

//@mod std::env
#[derive(Clone, Debug, PartialEq)]
pub enum VarError { NotPresent, NotUnicode(OsStr) }

impl VarError {
    pub fn show__(&self) -> String {
        match self {
            VarError::NotPresent => "environment variable not found".to_string(),
            VarError::NotUnicode(s) => format!("environment variable was not valid unicode: {:?}", s.to_string_lossy()),
        }
    }
}
impl Error for VarError {}
impl Display for VarError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.show__()) } }

pub fn env__var<P: AsRef<OsStr>>(k: P) -> Result<String, VarError> {
    let mut ok = false;
    let v = clack_std_env_get(k.text__(), &mut ok);
    if !ok { return Err(VarError::NotPresent); }
    if !clack_std_pure_utf8(&v) { return Err(VarError::NotUnicode(std__os(v))); }
    Ok(v)
}
pub fn env__var_os<P: AsRef<OsStr>>(k: P) -> Option<OsStr> {
    let mut ok = false;
    let v = clack_std_env_get(k.text__(), &mut ok);
    if ok { Some(std__os(v)) } else { None }
}
pub fn env__set_var<P: AsRef<OsStr>, Q: AsRef<OsStr>>(k: P, v: Q) { clack_std_env_put(k.text__(), v.text__(), true); }
pub fn env__remove_var<P: AsRef<OsStr>>(k: P) { clack_std_env_put(k.text__(), "", false); }
pub fn env__vars() -> Vec<(String, String)> {
    let all = clack_std_env_all();
    let mut out: Vec<(String, String)> = Vec::new();
    let mut i = 0;
    while i + 1 < all.len() { out.push((all[i].clone(), all[i + 1].clone())); i += 2; }
    out
}
pub fn env__vars_os() -> Vec<(OsStr, OsStr)> {
    let all = clack_std_env_all();
    let mut out: Vec<(OsStr, OsStr)> = Vec::new();
    let mut i = 0;
    while i + 1 < all.len() { out.push((std__os(all[i].clone()), std__os(all[i + 1].clone()))); i += 2; }
    out
}
pub fn env__args_os() -> Vec<OsStr> {
    let mut out: Vec<OsStr> = Vec::new();
    for a in std::env::args() { out.push(std__os(a.clone())); }
    out
}
pub fn env__current_dir() -> Result<Path, Error> { std__env_dir(0) }
pub fn env__current_exe() -> Result<Path, Error> { std__env_dir(1) }
fn std__env_dir(what: i64) -> Result<Path, Error> {
    let mut e = 0;
    let s = clack_std_env_dir(what, &mut e);
    if e < 0 { Err(std__failed(e)) } else { Ok(std__path(s)) }
}
pub fn env__temp_dir() -> Path { let mut e = 0; std__path(clack_std_env_dir(2, &mut e)) }
pub fn env__home_dir() -> Option<Path> { let mut e = 0; let s = clack_std_env_dir(3, &mut e); if e < 0 { None } else { Some(std__path(s)) } }
pub fn env__set_current_dir<P: AsRef<Path>>(p: P) -> Result<(), Error> { std__done(clack_std_env_chdir(p.text__())) }
pub fn env__split_paths<P: AsRef<OsStr>>(all: P) -> Vec<Path> {
    let mut out: Vec<Path> = Vec::new();
    for p in all.text__().split(":") { out.push(std__path(p.clone())); }
    out
}

#[derive(Clone, Debug)]
pub struct JoinPathsError { none: i64 }

impl JoinPathsError {
    pub fn show__(&self) -> String { "path segment contains separator `:`".to_string() }
}
impl Error for JoinPathsError {}
impl Display for JoinPathsError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.show__()) } }

pub fn env__join_paths<P>(all: P) -> Result<OsStr, JoinPathsError> {
    for p in all.iter() { if p.contains(":") { return Err(JoinPathsError { none: 0 }); } }
    Ok(std__os(all.join(":")))
}

//@mod std::env::consts
pub const consts__OS: &str = clack_std_pure_os(0);
pub const consts__ARCH: &str = clack_std_pure_os(1);
pub const consts__FAMILY: &str = clack_std_pure_os(2);

//@mod std::time
#[derive(Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord, Default)]
pub struct Duration { secs: u64, nanos: u32 }

impl Duration {
    pub const ZERO: Duration = Duration { secs: 0, nanos: 0 };
    pub const MAX: Duration = Duration { secs: 18446744073709551615, nanos: 999999999 };
    pub const NANOSECOND: Duration = Duration { secs: 0, nanos: 1 };
    pub fn new(secs: u64, nanos: u32) -> Duration { Duration { secs: secs + (nanos / 1000000000) as u64, nanos: nanos % 1000000000 } }
    pub fn from_secs(n: u64) -> Duration { Duration { secs: n, nanos: 0 } }
    pub fn from_millis(n: u64) -> Duration { Duration { secs: n / 1000, nanos: (n % 1000) as u32 * 1000000 } }
    pub fn from_micros(n: u64) -> Duration { Duration { secs: n / 1000000, nanos: (n % 1000000) as u32 * 1000 } }
    pub fn from_nanos(n: u64) -> Duration { Duration { secs: n / 1000000000, nanos: (n % 1000000000) as u32 } }
    pub fn from_mins(n: u64) -> Duration { Duration { secs: n * 60, nanos: 0 } }
    pub fn from_hours(n: u64) -> Duration { Duration { secs: n * 3600, nanos: 0 } }
    pub fn from_secs_f64(n: f64) -> Duration {
        if !n.is_finite() || n < 0.0 || n >= 18446744073709551616.0 { panic!("overflow when converting float to duration"); }
        let whole = n.floor();
        let mut secs = whole as u64;
        let mut nanos = ((n - whole) * 1000000000.0).round() as u64;
        if nanos >= 1000000000 {
            nanos -= 1000000000;
            if secs == 18446744073709551615 { panic!("overflow when converting float to duration"); }
            secs += 1;
        }
        Duration { secs: secs, nanos: nanos as u32 }
    }
    pub fn from_secs_f32(n: f32) -> Duration { Duration::from_secs_f64(n as f64) }
    pub fn as_secs(&self) -> u64 { self.secs }
    pub fn as_millis(&self) -> u128 { self.secs as u128 * 1000 + (self.nanos / 1000000) as u128 }
    pub fn as_micros(&self) -> u128 { self.secs as u128 * 1000000 + (self.nanos / 1000) as u128 }
    pub fn as_nanos(&self) -> u128 { self.secs as u128 * 1000000000 + self.nanos as u128 }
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
    pub fn debug__(&self) -> String { clack_std_pure_duration(self.secs, self.nanos) }
}
impl AddAssign<Duration> for Duration { fn add_assign(&mut self, o: Duration) { *self = *self + o; } }
impl SubAssign<Duration> for Duration { fn sub_assign(&mut self, o: Duration) { *self = *self - o; } }
impl Sum<Duration> for Duration { fn add_up__<I: Iterator<Item = Duration>>(it: I) -> Duration { let mut all = Duration::from_secs(0); let mut it = it; while let Some(d) = it.next() { all = all + d; } all } }
impl Sum<&Duration> for Duration { fn add_up__<I: Iterator<Item = &Duration>>(it: I) -> Duration { let mut all = Duration::from_secs(0); let mut it = it; while let Some(d) = it.next() { all = all + *d; } all } }
impl Mul<Duration> for u32 { type Output = Duration; fn mul(self, o: Duration) -> Duration { o * self } }
impl Add<Duration> for Duration { type Output = Duration; fn add(self, o: Duration) -> Duration { self.checked_add(o).expect("overflow when adding durations") } }
impl Sub<Duration> for Duration { type Output = Duration; fn sub(self, o: Duration) -> Duration { self.checked_sub(o).expect("overflow when subtracting durations") } }
impl Mul<u32> for Duration { type Output = Duration; fn mul(self, n: u32) -> Duration {
        let ns = self.nanos as u64 * n as u64;
        Duration { secs: self.secs * n as u64 + ns / 1000000000, nanos: (ns % 1000000000) as u32 }
    } }
impl Div<u32> for Duration { type Output = Duration; fn div(self, n: u32) -> Duration {
        let secs = self.secs / n as u64;
        let rest = self.secs % n as u64;
        Duration { secs: secs, nanos: ((rest * 1000000000 + self.nanos as u64) / n as u64) as u32 }
    } }
impl Debug for Duration { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&clack_std_pure_duration_as(self.secs, self.nanos, &f.spec.clone())) } }

#[derive(Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub struct Instant { ns: i64 }

fn std__in_ns(d: Duration) -> Option<i64> {
    if d.secs > 9223372035 { return None; }
    Some(d.secs as i64 * 1000000000 + d.nanos as i64)
}
fn std__moved(from: i64, d: Duration, back: bool) -> Option<i64> {
    let n = match std__in_ns(d) { Some(n) => n, None => return None };
    if back { if from < -9223372036854775807 + n { None } else { Some(from - n) } }
    else if from > 9223372036854775807 - n { None } else { Some(from + n) }
}
fn std__between(a: i64, b: i64) -> Duration {
    if a <= b { return Duration { secs: 0, nanos: 0 }; }
    Duration::from_nanos((a - b) as u64)
}

impl Instant {
    pub fn from_std(at: Instant) -> Instant { at }  // tokio's: one type here
    pub fn into_std(self) -> Instant { self }
    pub fn now() -> Instant { Instant { ns: clack_std_time_now(1) } }
    pub fn elapsed(&self) -> Duration { std__between(clack_std_time_now(1), self.ns) }
    pub fn duration_since(&self, o: Instant) -> Duration { std__between(self.ns, o.ns) }
    pub fn saturating_duration_since(&self, o: Instant) -> Duration { std__between(self.ns, o.ns) }
    pub fn checked_duration_since(&self, o: Instant) -> Option<Duration> { if self.ns < o.ns { None } else { Some(std__between(self.ns, o.ns)) } }
    pub fn checked_add(&self, d: Duration) -> Option<Instant> { match std__moved(self.ns, d, false) { Some(n) => Some(Instant { ns: n }), None => None } }
    pub fn checked_sub(&self, d: Duration) -> Option<Instant> { match std__moved(self.ns, d, true) { Some(n) => Some(Instant { ns: n }), None => None } }
}
impl AddAssign<Duration> for Instant { fn add_assign(&mut self, o: Duration) { *self = *self + o; } }
impl SubAssign<Duration> for Instant { fn sub_assign(&mut self, o: Duration) { *self = *self - o; } }
impl Add<Duration> for Instant { type Output = Instant; fn add(self, d: Duration) -> Instant { self.checked_add(d).expect("overflow when adding duration to instant") } }
impl Sub<Duration> for Instant { type Output = Instant; fn sub(self, d: Duration) -> Instant { self.checked_sub(d).expect("overflow when subtracting duration from instant") } }
impl Sub<Instant> for Instant { type Output = Duration; fn sub(self, o: Instant) -> Duration { std__between(self.ns, o.ns) } }

#[hash_as]
#[derive(Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub struct SystemTime { secs: i64, nanos: u32 }
impl SystemTime {
    fn hash_as__<H: Hasher>(&self, to: &mut H) { to.write_i64(self.secs); to.write_u32(self.nanos); }
    fn as_ns__(&self) -> i64 { self.secs.saturating_mul(1000000000).saturating_add(self.nanos as i64) }
}
fn std__time_diff(a: SystemTime, b: SystemTime) -> Duration {
    if a.nanos >= b.nanos { Duration { secs: a.secs.abs_diff(b.secs), nanos: a.nanos - b.nanos } }
    else { Duration { secs: a.secs.abs_diff(b.secs) - 1, nanos: a.nanos + 1000000000 - b.nanos } }
}

impl SystemTime {
    pub const UNIX_EPOCH: SystemTime = SystemTime { secs: 0, nanos: 0 };
    pub fn now() -> SystemTime { let mut ns: u32 = 0; let s = clack_std_time_wall(&mut ns); SystemTime { secs: s, nanos: ns } }
    pub fn elapsed(&self) -> Result<Duration, SystemTimeError> { SystemTime::now().duration_since(*self) }
    pub fn duration_since(&self, o: SystemTime) -> Result<Duration, SystemTimeError> {
        if self.secs > o.secs || (self.secs == o.secs && self.nanos >= o.nanos) { Ok(std__time_diff(*self, o)) }
        else { Err(SystemTimeError { by: std__time_diff(o, *self) }) }
    }
    pub fn checked_add(&self, d: Duration) -> Option<SystemTime> {
        let mut nanos = self.nanos + d.nanos; let mut carry: u64 = 0;
        if nanos >= 1000000000 { nanos -= 1000000000; carry = 1; }
        let add_secs = match d.secs.checked_add(carry) { Some(v) => v, None => return None };
        let secs = match self.secs.checked_add_unsigned(add_secs) { Some(v) => v, None => return None };
        Some(SystemTime { secs: secs, nanos: nanos })
    }
    pub fn checked_sub(&self, d: Duration) -> Option<SystemTime> {
        let mut borrow: u64 = 0;
        let nanos = if self.nanos >= d.nanos { self.nanos - d.nanos } else { borrow = 1; self.nanos + 1000000000 - d.nanos };
        let sub_secs = match d.secs.checked_add(borrow) { Some(v) => v, None => return None };
        let secs = match self.secs.checked_sub_unsigned(sub_secs) { Some(v) => v, None => return None };
        Some(SystemTime { secs: secs, nanos: nanos })
    }
}
impl Add<Duration> for SystemTime { type Output = SystemTime; fn add(self, d: Duration) -> SystemTime { self.checked_add(d).expect("overflow when adding duration to instant") } }
impl Sub<Duration> for SystemTime { type Output = SystemTime; fn sub(self, d: Duration) -> SystemTime { self.checked_sub(d).expect("overflow when subtracting duration from instant") } }
impl AddAssign<Duration> for SystemTime { fn add_assign(&mut self, o: Duration) { *self = *self + o; } }
impl SubAssign<Duration> for SystemTime { fn sub_assign(&mut self, o: Duration) { *self = *self - o; } }

pub const time__UNIX_EPOCH: SystemTime = SystemTime { secs: 0, nanos: 0 };

#[derive(Clone)]
pub struct SystemTimeError { by: Duration }

impl SystemTimeError {
    pub fn duration(&self) -> Duration { self.by }
    pub fn show__(&self) -> String { "second time provided was later than self".to_string() }
    pub fn debug__(&self) -> String { format!("SystemTimeError({:?})", self.by) }
}
impl Error for SystemTimeError {}
impl Display for SystemTimeError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.show__()) } }
impl Debug for SystemTimeError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.debug__()) } }

//@mod std::num
#[derive(Clone, Copy, PartialEq, PartialOrd)]
pub struct NonZeroUsize { n: usize }

impl NonZeroUsize {
    pub fn new(n: usize) -> Option<NonZeroUsize> { if n == 0 { None } else { Some(NonZeroUsize { n: n }) } }
    pub fn get(self) -> usize { self.n }
    pub fn show__(&self) -> String { self.n.to_string() }
    pub fn debug__(&self) -> String { self.n.to_string() }
}
impl Display for NonZeroUsize { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.show__()) } }
impl Debug for NonZeroUsize { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.debug__()) } }

//@mod std::thread
pub fn thread__sleep(d: Duration) { clack_std_time_sleep(d.secs, d.nanos); }
pub fn thread__panicking() -> bool { clack_std_panicking() }
pub fn thread__yield_now() { clack_std_thread_yield(); }
// A thread as others see it: `unpark` lets its next `park` go on, also when that comes later.
pub struct Thread { seat: i64, name: Option<String> }
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct ThreadId { nr: u64 }
impl Debug for ThreadId { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&format!("ThreadId({})", self.nr)) } }
fn std__seated(seat: i64) -> Thread { let mut name = String::new(); let has = clack_std_seat_name(seat, &mut name); Thread { seat: seat, name: if has { Some(name) } else { None } } }
impl Thread {
    pub fn unpark(&self) { clack_std_seat_wake(self.seat); }
    pub fn id(&self) -> ThreadId { ThreadId { nr: clack_std_seat_id(self.seat) } }
    pub fn name(&self) -> Option<&str> { match &self.name { Some(n) => Some(n), None => None } }
}
impl Clone for Thread { fn clone(&self) -> Thread { std__seated(clack_std_seat_keep(self.seat)) } }
impl Drop for Thread { fn drop(&mut self) { clack_std_seat_drop(self.seat); } }
impl Debug for Thread { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&format!("Thread {{ id: {:?}, name: {:?}, .. }}", self.id(), self.name)) } }
pub fn thread__current() -> Thread { std__seated(clack_std_seat_mine()) }
pub fn thread__park() { clack_std_seat_wait(-1); }
pub fn thread__park_timeout(d: Duration) { let n = d.as_nanos(); clack_std_seat_wait(if n > 9223372036854775807 { 9223372036854775807 } else { n as i64 }); }
impl<T> JoinHandle<T> { pub fn thread(&self) -> Thread { std__seated(clack_std_seat_of(self.raw__())) } }
// Every thread has the same stack here, so `stack_size` changes nothing.
pub struct Builder { name: Option<String> }
impl Builder {
    pub fn new() -> Builder { Builder { name: None } }
    pub fn name(self, name: String) -> Builder { Builder { name: Some(name) } }
    pub fn stack_size(self, bytes: usize) -> Builder { self }
    pub fn spawn<T: Send + 'static, F: FnOnce() -> T + Send + 'static>(self, f: F) -> Result<JoinHandle<T>, Error> {
        let name = self.name; let child_name = name.clone();
        let h = std::thread::spawn(move || { match &child_name { Some(n) => { clack_std_thread_name(n); clack_std_seat_named(n); } None => {} } f() });
        match &name { Some(n) => { clack_std_seat_name_of(h.raw__(), n); } None => {} }
        Ok(h)
    }
    pub fn spawn_scoped<T, F: FnOnce() -> T>(self, s: &Scope, f: F) -> Result<ScopedJoinHandle<T>, Error> {
        let name = self.name; let child_name = name.clone();
        let h = s.spawn(move || { match &child_name { Some(n) => { clack_std_thread_name(n); clack_std_seat_named(n); } None => {} } f() });
        match &name { Some(n) => { clack_std_seat_name_of(h.h.raw__(), n); } None => {} }
        Ok(h)
    }
}
// Threads that may use what is around them, because `scope` waits for all of them, also when something panics. `s`: how many still run, and
// how many failed that nobody joined.
#[lent]
pub struct Scope { s: Arc<Mutex<(usize, usize)>>, bell: Arc<Condvar> }
struct ScopeTurn { s: Arc<Mutex<(usize, usize)>>, bell: Arc<Condvar>, ok: bool }
impl Drop for ScopeTurn {
    fn drop(&mut self) { let mut g = self.s.lock().unwrap_or_else(|p| p.into_inner()); g.0 -= 1; if !self.ok { g.1 += 1; } self.bell.notify_all(); }
}
pub struct ScopedJoinHandle<T> { h: JoinHandle<()>, got: Arc<Mutex<Option<T>>>, s: Arc<Mutex<(usize, usize)>> }
impl<T> ScopedJoinHandle<T> {
    pub fn join(self) -> Result<T, String> {
        let ScopedJoinHandle { h, got, s } = self;
        match std::task::join(h) {
            Ok(_) => { let mut g = got.lock().unwrap_or_else(|p| p.into_inner()); let x = mem__replace(&mut *g, None); Ok(x.unwrap()) }
            Err(e) => { let mut g = s.lock().unwrap_or_else(|p| p.into_inner()); g.1 -= 1; Err(e) }
        }
    }
    pub fn is_finished(&self) -> bool { self.h.is_finished() }
    pub fn thread(&self) -> Thread { self.h.thread() }
}
impl Scope {
    pub fn spawn<T, F: FnOnce() -> T>(&self, f: F) -> ScopedJoinHandle<T> {
        { let mut g = self.s.lock().unwrap_or_else(|p| p.into_inner()); g.0 += 1; }
        let turn = ScopeTurn { s: self.s.clone(), bell: self.bell.clone(), ok: false };
        let got: Arc<Mutex<Option<T>>> = Arc::new(Mutex::new(None)); let put = got.clone();
        let h = std::task::spawn(move || {
            let mut turn = turn; let put = put; let x = f();
            { let mut g = put.lock().unwrap_or_else(|p| p.into_inner()); *g = Some(x); }
            drop(put); turn.ok = true;
        });
        ScopedJoinHandle { h: h, got: got, s: self.s.clone() }
    }
    fn wait__(&self) -> usize { let mut g = self.s.lock().unwrap_or_else(|p| p.into_inner()); while g.0 > 0 { g = self.bell.wait(g).unwrap_or_else(|p| p.into_inner()); } g.1 }
}
impl Drop for Scope { fn drop(&mut self) { self.wait__(); } }
pub fn thread__scope<T, F: FnOnce(&Scope) -> T>(f: F) -> T {
    let s = Scope { s: Arc::new(Mutex::new((0, 0))), bell: Arc::new(Condvar::new()) };
    let r = f(&s);
    if s.wait__() > 0 { panic!("a scoped thread panicked"); }
    r
}
pub fn thread__available_parallelism() -> Result<NonZeroUsize, Error> { Ok(NonZeroUsize { n: clack_std_thread_cpus() as usize }) }

//@mod std::panic
// Runs on a thread of its own, which is where a panic ends here; whoever asks waits for it. `f` may lend nothing, as for a thread.
// In a thread that is waited for, whatever happens: the closure may use what is around it.
pub fn panic__catch_unwind<T, F: FnOnce() -> T>(f: F) -> Result<T, String> { clack_std_task_here(); thread__scope(|s: &Scope| s.spawn(f).join()) }
pub fn panic__AssertUnwindSafe<F>(f: F) -> F { f }

//@mod std::process
#[derive(Clone, Copy, PartialEq)]
pub struct ExitStatus { raw: i32 }

impl ExitStatus {
    pub fn from_raw(raw: i32) -> ExitStatus { ExitStatus { raw: raw } }
    pub fn into_raw(self) -> i32 { self.raw }
    pub fn success(&self) -> bool { self.raw == 0 }
    pub fn code(&self) -> Option<i32> { if cfg!(windows) { Some(self.raw) } else if self.raw & 127 == 0 { Some((self.raw >> 8) & 255) } else { None } }
    pub fn signal(&self) -> Option<i32> { let s = self.raw & 127; if !cfg!(windows) && s != 0 && s != 127 { Some(s) } else { None } }
    pub fn core_dumped(&self) -> bool { !cfg!(windows) && self.raw & 127 != 0 && self.raw & 128 != 0 }
    pub fn show__(&self) -> String { clack_std_pure_status(self.raw) }
    pub fn debug__(&self) -> String { if cfg!(windows) { format!("ExitStatus(ExitStatus({}))", self.raw as u32) } else { format!("ExitStatus(unix_wait_status({}))", self.raw) } }
}
impl Display for ExitStatus { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.show__()) } }
impl Debug for ExitStatus { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.debug__()) } }

#[derive(Clone, PartialEq)]
pub struct Output { pub status: ExitStatus, pub stdout: Vec<u8>, pub stderr: Vec<u8> }

impl Output {
    pub fn debug__(&self) -> String {
        format!("Output {{ status: {:?}, stdout: {:?}, stderr: {:?} }}", self.status, clack_std_pure_utf8_lossy(&clack_std_pure_text(&self.stdout)), clack_std_pure_utf8_lossy(&clack_std_pure_text(&self.stderr)))
    }
}
impl Debug for Output { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.debug__()) } }

pub struct Stdio { how: i64, h: i64 }

impl Stdio {
    pub fn inherit() -> Stdio { Stdio { how: 1, h: 0 } }
    pub fn null() -> Stdio { Stdio { how: 2, h: 0 } }
    pub fn piped() -> Stdio { Stdio { how: 3, h: 0 } }
}
impl<P: Handle> From<P> for Stdio { fn from(from: P) -> Stdio { Stdio { how: 4, h: clack_std_fd_keep(from.handle__()) } } }
impl Drop for Stdio { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

pub struct Command { program: String, name: String, words: Vec<String>, envs: Vec<String>, bare: bool, dir: String, group: i64, uid: i64, gid: i64, ends: bool, io: Vec<Stdio>, set: Vec<i64>, before: Vec<Box<dyn FnMut() -> Result<(), Error>>> }

impl Command {
    pub fn new<P: AsRef<OsStr>>(program: P) -> Command {
        Command { program: program.text__().to_string(), name: program.text__().to_string(), words: Vec::new(), envs: Vec::new(), bare: false, dir: String::new(), group: -1, uid: -1, gid: -1, ends: false, before: Vec::new(),
            io: vec![Stdio::inherit(), Stdio::inherit(), Stdio::inherit()], set: vec![0, 0, 0] }
    }
    pub fn arg<P: AsRef<OsStr>>(&mut self, a: P) -> &mut Command { self.words.push(a.text__().to_string()); self }
    pub fn args<I: IntoIterator>(&mut self, all: I) -> &mut Command where I::Item: AsRef<OsStr> { for a in all { self.words.push(a.text__().to_string()); } self }
    pub fn envs<I: IntoIterator<Item = (K, V)>, K: AsRef<OsStr>, V: AsRef<OsStr>>(&mut self, all: I) -> &mut Command { for (k, v) in all { self.env(k, v); } self }
    pub fn arg0<P: AsRef<OsStr>>(&mut self, a: P) -> &mut Command { self.name = a.text__().to_string(); self }
    pub fn env<P: AsRef<OsStr>, Q: AsRef<OsStr>>(&mut self, k: P, v: Q) -> &mut Command { self.envs.push(k.text__().to_string()); self.envs.push("=".to_string() + v.text__()); self }
    pub fn env_remove<P: AsRef<OsStr>>(&mut self, k: P) -> &mut Command { self.envs.push(k.text__().to_string()); self.envs.push(String::new()); self }
    pub fn env_clear(&mut self) -> &mut Command { self.envs.clear(); self.bare = true; self }
    pub fn current_dir<P: AsRef<Path>>(&mut self, p: P) -> &mut Command { self.dir = p.text__().to_string(); self }
    pub fn as_std(&self) -> &Command { self }  // tokio's: one type here
    pub fn as_std_mut(&mut self) -> &mut Command { self }
    pub fn into_std(self) -> Command { self }
    pub fn kill_on_drop(&mut self, yes: bool) -> &mut Command { self.ends = yes; self }
    pub fn process_group(&mut self, group: i32) -> &mut Command { self.group = group as i64; self }
    pub fn uid(&mut self, id: u32) -> &mut Command { self.uid = id as i64; self }
    pub fn gid(&mut self, id: u32) -> &mut Command { self.gid = id as i64; self }
    pub fn creation_flags(&mut self, flags: u32) -> &mut Command { self.uid = flags as i64; self }  // of CreateProcess; only Windows has them, and no uid
    // In the new process, before the program starts: only what a signal handler may do is right there, as in Rust.
    pub fn pre_exec<F: FnMut() -> Result<(), Error> + Send + Sync + 'static>(&mut self, f: F) -> &mut Command { self.before.push(Box::new(f)); self }
    fn hooks(&mut self) -> Result<(), Error> { for i in 0..self.before.len() { (self.before[i])()?; } Ok(()) }
    pub fn stdin<T: Into<Stdio>>(&mut self, s: T) -> &mut Command { self.io[0] = s.into(); self.set[0] = 1; self }
    pub fn stdout<T: Into<Stdio>>(&mut self, s: T) -> &mut Command { self.io[1] = s.into(); self.set[1] = 1; self }
    pub fn stderr<T: Into<Stdio>>(&mut self, s: T) -> &mut Command { self.io[2] = s.into(); self.set[2] = 1; self }
    pub fn get_program(&self) -> &OsStr { std__os(self.program.clone()) }
    pub fn get_args(&self) -> Vec<OsStr> { let mut out: Vec<OsStr> = Vec::new(); for a in self.words.iter() { out.push(std__os(a.clone())); } out }
    pub fn get_current_dir(&self) -> Option<&Path> { if self.dir.is_empty() { None } else { Some(std__path(self.dir.clone())) } }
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
            if v.is_empty() { out.push((std__os(n.clone()), None)); }
            else { out.push((std__os(n.clone()), Some(std__os(v.slice(1))))); }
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
        how.push(self.uid);
        how.push(self.gid);
        how
    }
    fn all_words(&self) -> Vec<String> { let mut w: Vec<String> = Vec::new(); w.push(self.name.clone()); for a in self.words.iter() { w.push(a.clone()); } w }
    fn start(&mut self, other: i64) -> Result<Child, Error> {
        let mut out: Vec<i64> = Vec::new();
        let h = clack_std_proc_spawn(&self.program, &self.all_words(), &self.envs, &self.plan(other), &self.dir, self.before.len() > 0, &mut out);
        if h == 0 { match self.hooks() { Ok(_) => clack_std_proc_go(0), Err(e) => clack_std_proc_go(e.raw_os_error().unwrap_or(22) as i64) } }
        if h < 0 { return Err(std__failed(h)); }
        if self.ends { clack_std_proc_ends(h); }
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
    pub fn exec(&mut self) -> Error { if let Err(e) = self.hooks() { return e; } std__failed(clack_std_proc_exec(&self.program, &self.all_words(), &self.envs, &self.plan(1), &self.dir)) }
    pub fn debug__(&self) -> String {
        let mut s = String::new();
        if !self.dir.is_empty() { s.push_str(&format!("cd {:?} && ", self.dir)); }
        let mut removed: Vec<String> = Vec::new();
        let mut added: Vec<(String, String)> = Vec::new();
        for (k, v) in self.get_envs() {
            match v {
                None => { if !self.bare { removed.push(k.text__().to_string()); } }
                Some(val) => { added.push((k.text__().to_string(), val.text__().to_string())); }
            }
        }
        if self.bare { s.push_str("env -i "); }
        else if !removed.is_empty() {
            s.push_str("env ");
            for k in removed.iter() { s.push_str(&format!("-u {} ", k)); }
        }
        for (k, v) in added.iter() { s.push_str(&format!("{}={:?} ", k, v)); }
        s.push_str(&format!("{:?}", self.program));
        for a in self.words.iter() { s.push_str(&format!(" {:?}", a)); }
        s
    }
}
impl Debug for Command { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.debug__()) } }

pub struct ChildStdin { h: i64 }

impl Handle for ChildStdin { fn handle__(&self) -> i64 { self.h } }
impl Sink for ChildStdin {}
impl ChildStdin {
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
}
impl Drop for ChildStdin { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

pub struct ChildStdout { h: i64 }
//@name std::process::ChildStderr ChildStdout

impl Handle for ChildStdout { fn handle__(&self) -> i64 { self.h } }
impl Source for ChildStdout {}
impl ChildStdout {
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
}
impl Drop for ChildStdout { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

pub struct Child { pub stdin: Option<ChildStdin>, pub stdout: Option<ChildStdout>, pub stderr: Option<ChildStdout>, p: i64 }

impl Child {
    pub fn id(&self) -> u32 { clack_std_proc_pid(self.p) as u32 }
    pub fn kill(&mut self) -> Result<(), Error> { std__done(clack_std_proc_kill(self.p)) }
    pub fn wait(&mut self) -> Result<ExitStatus, Error> {
        self.stdin = None;
        let mut raw = 0;
        std__done(clack_std_proc_wait(self.p, true, &mut raw))?;
        Ok(ExitStatus { raw: raw as i32 })
    }
    pub fn try_wait(&mut self) -> Result<Option<ExitStatus>, Error> {
        let mut raw = 0;
        let r = clack_std_proc_wait(self.p, false, &mut raw);
        if r < 0 { return Err(std__failed(r)); }
        if r == 0 { Ok(None) } else { Ok(Some(ExitStatus { raw: raw as i32 })) }
    }
    pub fn wait_with_output(self) -> Result<Output, Error> {
        let mut c = self;
        c.stdin = None;
        let mut a: Vec<u8> = Vec::new();
        let mut b: Vec<u8> = Vec::new();
        let x = match &c.stdout { Some(s) => s.h, None => 0 };
        let y = match &c.stderr { Some(s) => s.h, None => 0 };
        std__done(clack_std_proc_both(x, &mut a, y, &mut b))?;
        let mut raw = 0;
        std__done(clack_std_proc_wait(c.p, true, &mut raw))?;
        Ok(Output { status: ExitStatus { raw: raw as i32 }, stdout: a, stderr: b })
    }
}
impl Drop for Child { fn drop(&mut self) { clack_std_proc_drop(self.p); } }

/// What `main` can give. A program that fails says why.
pub trait process__Termination { fn says(&self) {} }
impl<T, E: std::fmt::Debug> process__Termination for Result<T, E> { fn says(&self) { if let Err(e) = self { eprintln!("Error: {:?}", e); } } }
impl process__Termination for i64 {} impl process__Termination for i32 {} impl process__Termination for u8 {} impl process__Termination for () {}
pub fn process__main_ended<T: process__Termination>(r: T) -> T { r.says(); r }
pub fn process__id() -> u32 { clack_std_proc_id(0) as u32 }
pub fn process__abort() -> ! { clack_std_proc_abort(); panic!("abort") }

//@mod std::net
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Shutdown { Read, Write, Both }

// What an address is for C: 4 or 6, the two halves of its 128 bits, the port, the flow and the scope.
#[hash_as]
#[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub struct Ipv4Addr { bits: u32 }
impl Ipv4Addr { fn hash_as__<H: Hasher>(&self, to: &mut H) { to.write_u32(self.bits.swap_bytes()); } }

impl Ipv4Addr {
    pub const BITS: u32 = 32;
    pub const LOCALHOST: Ipv4Addr = Ipv4Addr { bits: 2130706433 };
    pub const UNSPECIFIED: Ipv4Addr = Ipv4Addr { bits: 0 };
    pub const BROADCAST: Ipv4Addr = Ipv4Addr { bits: 4294967295 };
    pub fn new(a: u8, b: u8, c: u8, d: u8) -> Ipv4Addr { Ipv4Addr { bits: ((a as u32) << 24) | ((b as u32) << 16) | ((c as u32) << 8) | (d as u32) } }
    pub fn from_bits(bits: u32) -> Ipv4Addr { Ipv4Addr { bits: bits } }
    pub fn to_bits(self) -> u32 { self.bits }
    pub fn from_octets(o: [u8; 4]) -> Ipv4Addr { Ipv4Addr::new(o[0], o[1], o[2], o[3]) }
    pub fn octets(&self) -> [u8; 4] { [(self.bits >> 24) as u8, ((self.bits >> 16) & 255) as u8, ((self.bits >> 8) & 255) as u8, (self.bits & 255) as u8] }
    fn top__(&self, n: u32) -> u32 { self.bits >> (32 - n) }
    pub fn is_unspecified(&self) -> bool { self.bits == 0 }
    pub fn is_loopback(&self) -> bool { self.top__(8) == 127 }
    pub fn is_private(&self) -> bool { self.top__(8) == 10 || self.top__(12) == 2753 || self.top__(16) == 49320 }
    pub fn is_link_local(&self) -> bool { self.top__(16) == 43518 }
    pub fn is_multicast(&self) -> bool { self.top__(4) == 14 }
    pub fn is_broadcast(&self) -> bool { self.bits == 4294967295 }
    pub fn is_documentation(&self) -> bool { let net = self.top__(24); net == 12582914 || net == 12989284 || net == 13303921 }
    pub fn to_ipv6_compatible(&self) -> Ipv6Addr { Ipv6Addr { hi: 0, lo: self.bits as u64 } }
    pub fn to_ipv6_mapped(&self) -> Ipv6Addr { Ipv6Addr { hi: 0, lo: 281470681743360 | (self.bits as u64) } }
    fn show__(&self) -> String { format!("{}.{}.{}.{}", self.bits >> 24, (self.bits >> 16) & 255, (self.bits >> 8) & 255, self.bits & 255) }
}
impl Display for Ipv4Addr { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.pad(&self.show__()) } }
impl Debug for Ipv4Addr { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.pad(&self.show__()) } }
impl From<[u8; 4]> for Ipv4Addr { fn from(o: [u8; 4]) -> Ipv4Addr { Ipv4Addr::from_octets(o) } }
impl From<u32> for Ipv4Addr { fn from(bits: u32) -> Ipv4Addr { Ipv4Addr { bits: bits } } }
impl From<Ipv4Addr> for u32 { fn from(a: Ipv4Addr) -> u32 { a.bits } }
impl BitAnd for Ipv4Addr { type Output = Ipv4Addr; fn bitand(self, o: Ipv4Addr) -> Ipv4Addr { Ipv4Addr { bits: self.bits & o.bits } } }
impl BitOr for Ipv4Addr { type Output = Ipv4Addr; fn bitor(self, o: Ipv4Addr) -> Ipv4Addr { Ipv4Addr { bits: self.bits | o.bits } } }
impl Not for Ipv4Addr { type Output = Ipv4Addr; fn not(self) -> Ipv4Addr { Ipv4Addr { bits: self.bits ^ 4294967295 } } }

#[hash_as]
#[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub struct Ipv6Addr { hi: u64, lo: u64 }
impl Ipv6Addr { fn hash_as__<H: Hasher>(&self, to: &mut H) { to.write_u64(self.hi.swap_bytes()); to.write_u64(self.lo.swap_bytes()); } }

impl Ipv6Addr {
    pub const BITS: u32 = 128;
    pub const LOCALHOST: Ipv6Addr = Ipv6Addr { hi: 0, lo: 1 };
    pub const UNSPECIFIED: Ipv6Addr = Ipv6Addr { hi: 0, lo: 0 };
    pub fn new(a: u16, b: u16, c: u16, d: u16, e: u16, f: u16, g: u16, h: u16) -> Ipv6Addr { Ipv6Addr { hi: std__four(a, b, c, d), lo: std__four(e, f, g, h) } }
    pub fn from_segments(s: [u16; 8]) -> Ipv6Addr { Ipv6Addr::new(s[0], s[1], s[2], s[3], s[4], s[5], s[6], s[7]) }
    pub fn from_octets(o: [u8; 16]) -> Ipv6Addr { Ipv6Addr { hi: std__eight(o.to_vec(), 0), lo: std__eight(o.to_vec(), 8) } }
    fn part__(&self, i: u32) -> u16 { ((if i < 4 { self.hi >> (48 - 16 * i) } else { self.lo >> (112 - 16 * i) }) & 65535) as u16 }
    fn octet__(&self, i: u32) -> u8 { ((if i < 8 { self.hi >> (56 - 8 * i) } else { self.lo >> (120 - 8 * i) }) & 255) as u8 }
    pub fn segments(&self) -> [u16; 8] { [self.part__(0), self.part__(1), self.part__(2), self.part__(3), self.part__(4), self.part__(5), self.part__(6), self.part__(7)] }
    pub fn octets(&self) -> [u8; 16] {
        let mut o: [u8; 16] = [0; 16];
        for i in 0..16 { o[i] = self.octet__(i as u32); }
        o
    }
    pub fn is_unspecified(&self) -> bool { self.hi == 0 && self.lo == 0 }
    pub fn is_loopback(&self) -> bool { self.hi == 0 && self.lo == 1 }
    pub fn is_multicast(&self) -> bool { self.hi >> 56 == 255 }
    pub fn is_unique_local(&self) -> bool { self.hi >> 57 == 126 }
    pub fn is_unicast_link_local(&self) -> bool { self.hi >> 54 == 1018 }
    pub fn to_ipv4_mapped(&self) -> Option<Ipv4Addr> { if self.hi == 0 && self.lo >> 32 == 65535 { Some(Ipv4Addr { bits: (self.lo & 4294967295) as u32 }) } else { None } }
    pub fn to_ipv4(&self) -> Option<Ipv4Addr> { if self.hi == 0 && (self.lo >> 32 == 65535 || self.lo >> 32 == 0) { Some(Ipv4Addr { bits: (self.lo & 4294967295) as u32 }) } else { None } }
    pub fn to_canonical(&self) -> IpAddr { match self.to_ipv4_mapped() { Some(a) => IpAddr::V4(a), None => IpAddr::V6(*self) } }
    fn show__(&self) -> String { clack_std_pure_net_text(self.hi, self.lo) }
}
fn std__eight(o: Vec<u8>, from: usize) -> u64 { let mut n: u64 = 0; for i in 0..8 { n = (n << 8) | (o[from + i] as u64); } n }
fn std__four(a: u16, b: u16, c: u16, d: u16) -> u64 { ((a as u64) << 48) | ((b as u64) << 32) | ((c as u64) << 16) | (d as u64) }
impl Display for Ipv6Addr { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.pad(&self.show__()) } }
impl Debug for Ipv6Addr { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.pad(&self.show__()) } }
impl From<[u8; 16]> for Ipv6Addr { fn from(o: [u8; 16]) -> Ipv6Addr { Ipv6Addr::from_octets(o) } }
impl From<[u16; 8]> for Ipv6Addr { fn from(s: [u16; 8]) -> Ipv6Addr { Ipv6Addr::from_segments(s) } }
impl BitAnd for Ipv6Addr { type Output = Ipv6Addr; fn bitand(self, o: Ipv6Addr) -> Ipv6Addr { Ipv6Addr { hi: self.hi & o.hi, lo: self.lo & o.lo } } }
impl BitOr for Ipv6Addr { type Output = Ipv6Addr; fn bitor(self, o: Ipv6Addr) -> Ipv6Addr { Ipv6Addr { hi: self.hi | o.hi, lo: self.lo | o.lo } } }
impl Not for Ipv6Addr { type Output = Ipv6Addr; fn not(self) -> Ipv6Addr { Ipv6Addr { hi: self.hi ^ 18446744073709551615, lo: self.lo ^ 18446744073709551615 } } }

#[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub enum IpAddr { V4(Ipv4Addr), V6(Ipv6Addr) }

impl IpAddr {
    pub fn is_ipv4(&self) -> bool { match self { IpAddr::V4(_) => true, IpAddr::V6(_) => false } }
    pub fn is_ipv6(&self) -> bool { !self.is_ipv4() }
    pub fn is_unspecified(&self) -> bool { match self { IpAddr::V4(a) => a.is_unspecified(), IpAddr::V6(a) => a.is_unspecified() } }
    pub fn is_loopback(&self) -> bool { match self { IpAddr::V4(a) => a.is_loopback(), IpAddr::V6(a) => a.is_loopback() } }
    pub fn is_multicast(&self) -> bool { match self { IpAddr::V4(a) => a.is_multicast(), IpAddr::V6(a) => a.is_multicast() } }
    pub fn to_canonical(&self) -> IpAddr { match self { IpAddr::V4(_) => *self, IpAddr::V6(a) => a.to_canonical() } }
    fn show__(&self) -> String { match self { IpAddr::V4(a) => a.show__(), IpAddr::V6(a) => a.show__() } }
}
impl Display for IpAddr { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.pad(&self.show__()) } }
impl Debug for IpAddr { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.pad(&self.show__()) } }
impl From<Ipv4Addr> for IpAddr { fn from(a: Ipv4Addr) -> IpAddr { IpAddr::V4(a) } }
impl From<Ipv6Addr> for IpAddr { fn from(a: Ipv6Addr) -> IpAddr { IpAddr::V6(a) } }
// 4 bytes or 16: arrays of different lengths are one type here.
impl<const N: usize> From<[u8; N]> for IpAddr { fn from(o: [u8; N]) -> IpAddr { if o.len() == 4 { IpAddr::V4(Ipv4Addr::new(o[0], o[1], o[2], o[3])) } else { IpAddr::V6(Ipv6Addr { hi: std__eight(o.to_vec(), 0), lo: std__eight(o.to_vec(), 8) }) } } }
impl From<[u16; 8]> for IpAddr { fn from(s: [u16; 8]) -> IpAddr { IpAddr::V6(Ipv6Addr::from_segments(s)) } }
impl PartialEq<Ipv4Addr> for IpAddr { fn eq(&self, o: &Ipv4Addr) -> bool { match self { IpAddr::V4(a) => a.bits == o.bits, IpAddr::V6(_) => false } } }
impl PartialEq<Ipv6Addr> for IpAddr { fn eq(&self, o: &Ipv6Addr) -> bool { match self { IpAddr::V4(_) => false, IpAddr::V6(a) => a.hi == o.hi && a.lo == o.lo } } }
impl PartialEq<IpAddr> for Ipv4Addr { fn eq(&self, o: &IpAddr) -> bool { match o { IpAddr::V4(a) => a.bits == self.bits, IpAddr::V6(_) => false } } }
impl PartialEq<IpAddr> for Ipv6Addr { fn eq(&self, o: &IpAddr) -> bool { match o { IpAddr::V4(_) => false, IpAddr::V6(a) => a.hi == self.hi && a.lo == self.lo } } }

#[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub struct SocketAddrV4 { ip: Ipv4Addr, port: u16 }

impl SocketAddrV4 {
    pub fn new(ip: Ipv4Addr, port: u16) -> SocketAddrV4 { SocketAddrV4 { ip: ip, port: port } }
    pub fn ip(&self) -> &Ipv4Addr { &self.ip }
    pub fn port(&self) -> u16 { self.port }
    pub fn set_ip(&mut self, ip: Ipv4Addr) { self.ip = ip; }
    pub fn set_port(&mut self, port: u16) { self.port = port; }
    fn show__(&self) -> String { format!("{}:{}", self.ip.show__(), self.port) }
}
impl Display for SocketAddrV4 { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.pad(&self.show__()) } }
impl Debug for SocketAddrV4 { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.pad(&self.show__()) } }

#[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub struct SocketAddrV6 { ip: Ipv6Addr, port: u16, flow: u32, scope: u32 }

impl SocketAddrV6 {
    pub fn new(ip: Ipv6Addr, port: u16, flowinfo: u32, scope_id: u32) -> SocketAddrV6 { SocketAddrV6 { ip: ip, port: port, flow: flowinfo, scope: scope_id } }
    pub fn ip(&self) -> &Ipv6Addr { &self.ip }
    pub fn port(&self) -> u16 { self.port }
    pub fn flowinfo(&self) -> u32 { self.flow }
    pub fn scope_id(&self) -> u32 { self.scope }
    pub fn set_ip(&mut self, ip: Ipv6Addr) { self.ip = ip; }
    pub fn set_port(&mut self, port: u16) { self.port = port; }
    pub fn set_flowinfo(&mut self, flowinfo: u32) { self.flow = flowinfo; }
    pub fn set_scope_id(&mut self, scope_id: u32) { self.scope = scope_id; }
    fn show__(&self) -> String { if self.scope == 0 { format!("[{}]:{}", self.ip.show__(), self.port) } else { format!("[{}%{}]:{}", self.ip.show__(), self.scope, self.port) } }
}
impl Display for SocketAddrV6 { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.pad(&self.show__()) } }
impl Debug for SocketAddrV6 { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.pad(&self.show__()) } }

#[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub enum SocketAddr { V4(SocketAddrV4), V6(SocketAddrV6) }

impl SocketAddr {
    pub fn new(ip: IpAddr, port: u16) -> SocketAddr { match ip { IpAddr::V4(a) => SocketAddr::V4(SocketAddrV4::new(a, port)), IpAddr::V6(a) => SocketAddr::V6(SocketAddrV6::new(a, port, 0, 0)) } }
    pub fn ip(&self) -> IpAddr { match self { SocketAddr::V4(a) => IpAddr::V4(a.ip), SocketAddr::V6(a) => IpAddr::V6(a.ip) } }
    pub fn port(&self) -> u16 { match self { SocketAddr::V4(a) => a.port, SocketAddr::V6(a) => a.port } }
    pub fn set_ip(&mut self, ip: IpAddr) { *self = SocketAddr::new(ip, self.port()); }
    pub fn set_port(&mut self, port: u16) { match self { SocketAddr::V4(a) => { a.port = port; } SocketAddr::V6(a) => { a.port = port; } } }
    pub fn is_ipv4(&self) -> bool { match self { SocketAddr::V4(_) => true, SocketAddr::V6(_) => false } }
    pub fn is_ipv6(&self) -> bool { !self.is_ipv4() }
    fn show__(&self) -> String { match self { SocketAddr::V4(a) => a.show__(), SocketAddr::V6(a) => a.show__() } }
    fn parts__(&self) -> Vec<i64> {
        match self {
            SocketAddr::V4(a) => vec![4, 0, a.ip.bits as i64, a.port as i64, 0, 0],
            SocketAddr::V6(a) => vec![6, a.ip.hi as i64, a.ip.lo as i64, a.port as i64, a.flow as i64, a.scope as i64],
        }
    }
}
impl Display for SocketAddr { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.pad(&self.show__()) } }
impl Debug for SocketAddr { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.pad(&self.show__()) } }
impl From<SocketAddrV4> for SocketAddr { fn from(a: SocketAddrV4) -> SocketAddr { SocketAddr::V4(a) } }
impl From<SocketAddrV6> for SocketAddr { fn from(a: SocketAddrV6) -> SocketAddr { SocketAddr::V6(a) } }
impl From<([u8; 4], u16)> for SocketAddr { fn from(a: ([u8; 4], u16)) -> SocketAddr { let (ip, port) = a; SocketAddr::new(IpAddr::V4(Ipv4Addr::from_octets(ip)), port) } }
impl From<([u16; 8], u16)> for SocketAddr { fn from(a: ([u16; 8], u16)) -> SocketAddr { let (ip, port) = a; SocketAddr::new(IpAddr::V6(Ipv6Addr::from_segments(ip)), port) } }
impl From<(IpAddr, u16)> for SocketAddr { fn from(a: (IpAddr, u16)) -> SocketAddr { SocketAddr::new(a.0, a.1) } }
impl From<(Ipv4Addr, u16)> for SocketAddr { fn from(a: (Ipv4Addr, u16)) -> SocketAddr { SocketAddr::new(IpAddr::V4(a.0), a.1) } }
impl From<(Ipv6Addr, u16)> for SocketAddr { fn from(a: (Ipv6Addr, u16)) -> SocketAddr { SocketAddr::new(IpAddr::V6(a.0), a.1) } }

#[derive(Clone, Debug, PartialEq, Eq)]
enum AddrKind { Ip, Ipv4, Ipv6, Socket, SocketV4, SocketV6 }
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct AddrParseError(AddrKind);
impl Display for AddrParseError {
    fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> {
        f.write_str(match self.0 {
            AddrKind::Ip => "invalid IP address syntax", AddrKind::Ipv4 => "invalid IPv4 address syntax", AddrKind::Ipv6 => "invalid IPv6 address syntax",
            AddrKind::Socket => "invalid socket address syntax", AddrKind::SocketV4 => "invalid IPv4 socket address syntax", AddrKind::SocketV6 => "invalid IPv6 socket address syntax",
        })
    }
}
impl Error for AddrParseError {}
fn std__net_at(p: &Vec<i64>, i: usize) -> SocketAddr {
    let ip = if p[i] == 4 { IpAddr::V4(Ipv4Addr { bits: p[i + 2] as u32 }) } else { IpAddr::V6(Ipv6Addr { hi: p[i + 1] as u64, lo: p[i + 2] as u64 }) };
    match ip {
        IpAddr::V4(a) => SocketAddr::V4(SocketAddrV4 { ip: a, port: p[i + 3] as u16 }),
        IpAddr::V6(a) => SocketAddr::V6(SocketAddrV6 { ip: a, port: p[i + 3] as u16, flow: p[i + 4] as u32, scope: p[i + 5] as u32 }),
    }
}
// `what`: 1 an IPv4 address, 2 an IPv6 one, 3 either, and 4 more for one with a port.
fn std__net_read(s: &str, what: i64) -> Option<SocketAddr> { let mut p: Vec<i64> = Vec::new(); if clack_std_pure_net_parse(s, what, &mut p) { Some(std__net_at(&p, 0)) } else { None } }
impl FromStr for Ipv4Addr { type Err = AddrParseError; fn from_str(s: &str) -> Result<Ipv4Addr, AddrParseError> { match std__net_read(s, 1) { Some(SocketAddr::V4(a)) => Ok(a.ip), _ => Err(AddrParseError(AddrKind::Ipv4)) } } }
impl FromStr for Ipv6Addr { type Err = AddrParseError; fn from_str(s: &str) -> Result<Ipv6Addr, AddrParseError> { match std__net_read(s, 2) { Some(SocketAddr::V6(a)) => Ok(a.ip), _ => Err(AddrParseError(AddrKind::Ipv6)) } } }
impl FromStr for IpAddr { type Err = AddrParseError; fn from_str(s: &str) -> Result<IpAddr, AddrParseError> { match std__net_read(s, 3) { Some(a) => Ok(a.ip()), None => Err(AddrParseError(AddrKind::Ip)) } } }
impl FromStr for SocketAddrV4 { type Err = AddrParseError; fn from_str(s: &str) -> Result<SocketAddrV4, AddrParseError> { match std__net_read(s, 5) { Some(SocketAddr::V4(a)) => Ok(a), _ => Err(AddrParseError(AddrKind::SocketV4)) } } }
impl FromStr for SocketAddrV6 { type Err = AddrParseError; fn from_str(s: &str) -> Result<SocketAddrV6, AddrParseError> { match std__net_read(s, 6) { Some(SocketAddr::V6(a)) => Ok(a), _ => Err(AddrParseError(AddrKind::SocketV6)) } } }
impl FromStr for SocketAddr { type Err = AddrParseError; fn from_str(s: &str) -> Result<SocketAddr, AddrParseError> { match std__net_read(s, 7) { Some(a) => Ok(a), None => Err(AddrParseError(AddrKind::Socket)) } } }

// The addresses a name stands for, one after the other.
#[derive(Clone, Debug)]
pub struct SocketAddrs { all: Vec<SocketAddr>, at: usize }
impl Iterator for SocketAddrs { type Item = SocketAddr; fn next(&mut self) -> Option<SocketAddr> { if self.at >= self.all.len() { return None; } self.at += 1; Some(self.all[self.at - 1]) } }
impl SocketAddrs { pub fn len(&self) -> usize { self.all.len() - self.at } }

pub trait ToSocketAddrs { type Iter; fn to_socket_addrs(&self) -> Result<SocketAddrs, Error>; }
fn std__one_addr(a: SocketAddr) -> Result<SocketAddrs, Error> { Ok(SocketAddrs { all: vec![a], at: 0 }) }
fn std__find_addrs(host: &str, port: u16) -> Result<SocketAddrs, Error> {
    match std__net_read(host, 3) { Some(a) => { let mut b = a; b.set_port(port); return std__one_addr(b); } None => {} }
    let mut p: Vec<i64> = Vec::new();
    let r = clack_std_sock_find(host, port as i64, &mut p);
    if r < 0 { return Err(std__failed(r)); }
    let mut all: Vec<SocketAddr> = Vec::new();
    let mut i: usize = 0;
    while i < p.len() { all.push(std__net_at(&p, i)); i += 6; }
    Ok(SocketAddrs { all: all, at: 0 })
}
impl ToSocketAddrs for String {
    type Iter = SocketAddrs;
    fn to_socket_addrs(&self) -> Result<SocketAddrs, Error> {
        match std__net_read(self, 7) { Some(a) => { return std__one_addr(a); } None => {} }
        match self.rsplit_once(":") {
            None => Err(std__fixed_error(ErrorKind::InvalidInput, "invalid socket address")),
            Some((host, port)) => match port.parse::<u16>() { Ok(n) => std__find_addrs(&host, n), Err(_) => Err(std__fixed_error(ErrorKind::InvalidInput, "invalid port value")) },
        }
    }
}
impl<A: ToSocketAddrs> ToSocketAddrs for &A { type Iter = SocketAddrs; fn to_socket_addrs(&self) -> Result<SocketAddrs, Error> { (**self).to_socket_addrs() } }
impl ToSocketAddrs for (&String, u16) { type Iter = SocketAddrs; fn to_socket_addrs(&self) -> Result<SocketAddrs, Error> { std__find_addrs(self.0, self.1) } }
impl ToSocketAddrs for (String, u16) { type Iter = SocketAddrs; fn to_socket_addrs(&self) -> Result<SocketAddrs, Error> { std__find_addrs(&self.0, self.1) } }
impl ToSocketAddrs for (IpAddr, u16) { type Iter = SocketAddrs; fn to_socket_addrs(&self) -> Result<SocketAddrs, Error> { std__one_addr(SocketAddr::new(self.0, self.1)) } }
impl ToSocketAddrs for (Ipv4Addr, u16) { type Iter = SocketAddrs; fn to_socket_addrs(&self) -> Result<SocketAddrs, Error> { std__one_addr(SocketAddr::new(IpAddr::V4(self.0), self.1)) } }
impl ToSocketAddrs for (Ipv6Addr, u16) { type Iter = SocketAddrs; fn to_socket_addrs(&self) -> Result<SocketAddrs, Error> { std__one_addr(SocketAddr::new(IpAddr::V6(self.0), self.1)) } }
impl ToSocketAddrs for SocketAddr { type Iter = SocketAddrs; fn to_socket_addrs(&self) -> Result<SocketAddrs, Error> { std__one_addr(*self) } }
impl ToSocketAddrs for SocketAddrV4 { type Iter = SocketAddrs; fn to_socket_addrs(&self) -> Result<SocketAddrs, Error> { std__one_addr(SocketAddr::V4(*self)) } }
impl ToSocketAddrs for SocketAddrV6 { type Iter = SocketAddrs; fn to_socket_addrs(&self) -> Result<SocketAddrs, Error> { std__one_addr(SocketAddr::V6(*self)) } }
impl ToSocketAddrs for Vec<SocketAddr> { type Iter = SocketAddrs; fn to_socket_addrs(&self) -> Result<SocketAddrs, Error> { Ok(SocketAddrs { all: self.to_vec(), at: 0 }) } }

// Tries one address after the other. `what`: 0 connects, 1 listens.
fn std__net_open<A: ToSocketAddrs>(to: A, what: i64) -> Result<i64, Error> {
    let all = to.to_socket_addrs()?;
    let mut last = std__fixed_error(ErrorKind::InvalidInput, "could not resolve to any addresses");
    for a in all { let h = clack_std_sock_open(&a.parts__(), what, 0); if h >= 0 { return Ok(h); } last = std__failed(h); }
    Err(last)
}
fn std__net_name(h: i64, peer: bool) -> Result<SocketAddr, Error> { let mut p: Vec<i64> = Vec::new(); let r = clack_std_sock_name(h, peer, &mut p); if r < 0 { Err(std__failed(r)) } else { Ok(std__net_at(&p, 0)) } }
fn std__wait_ms(d: Option<Duration>) -> i64 {
    match d {
        Some(d) => {
            if d.secs >= 2147483647 { 2147483647000 }
            else { let ms = d.secs as i64 * 1000 + ((d.nanos + 999999) / 1000000) as i64; if ms == 0 { 1 } else { ms } }
        }
        None => 0
    }
}
fn std__sock_timeout(h: i64, what: i64, d: Option<Duration>) -> Result<(), Error> {
    match d {
        Some(t) if t.is_zero() => Err(std__fixed_error(ErrorKind::InvalidInput, "cannot set a 0 duration timeout")),
        _ => std__done(clack_std_sock_set(h, what, std__wait_ms(d))),
    }
}
fn std__end_of(how: Shutdown) -> i64 { match how { Shutdown::Read => 0, Shutdown::Write => 1, Shutdown::Both => 2 } }

pub struct TcpStream { h: i64 }

impl Handle for TcpStream { fn handle__(&self) -> i64 { self.h } }
impl Source for TcpStream {}
impl Sink for TcpStream {}
impl Read for &TcpStream {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> { std__count_of(clack_std_fd_read((**self).h, out)) }
    fn read_to_end(&mut self, out: &mut Vec<u8>) -> Result<usize, Error> { std__count_of(clack_std_fd_read_all((**self).h, out, -1)) }
    fn read_exact(&mut self, out: &mut [u8]) -> Result<(), Error> { std__done(clack_std_fd_read_exact((**self).h, out)) }
}
impl Write for &TcpStream {
    fn write(&mut self, b: &[u8]) -> Result<usize, Error> { std__count_of(clack_std_fd_write((**self).h, b)) }
    fn flush(&mut self) -> Result<(), Error> { Ok(()) }
    fn write_all(&mut self, b: &[u8]) -> Result<(), Error> { std__done(clack_std_fd_write_all((**self).h, b)) }
    fn write_str(&mut self, s: &str) -> Result<(), Error> { std__done(clack_std_fd_write_text((**self).h, s)) }
}
impl TcpStream {
    pub fn connect<A: ToSocketAddrs>(to: A) -> Result<TcpStream, Error> { Ok(TcpStream { h: std__net_open(to, 0)? }) }
    pub fn connect_timeout(to: &SocketAddr, d: Duration) -> Result<TcpStream, Error> {
        if d.is_zero() { return Err(std__fixed_error(ErrorKind::InvalidInput, "cannot set a 0 duration timeout")); }
        let h = clack_std_sock_open(&to.parts__(), 0, std__wait_ms(Some(d)));
        if h < 0 { Err(std__failed(h)) } else { Ok(TcpStream { h: h }) }
    }
    pub fn peer_addr(&self) -> Result<SocketAddr, Error> { std__net_name(self.h, true) }
    pub fn local_addr(&self) -> Result<SocketAddr, Error> { std__net_name(self.h, false) }
    pub fn set_nodelay(&self, on: bool) -> Result<(), Error> { std__done(clack_std_sock_set(self.h, 3, if on { 1 } else { 0 })) }
    pub fn set_nonblocking(&self, on: bool) -> Result<(), Error> { std__done(clack_std_sock_set(self.h, 2, if on { 1 } else { 0 })) }
    pub fn set_read_timeout(&self, d: Option<Duration>) -> Result<(), Error> { std__sock_timeout(self.h, 0, d) }
    pub fn set_write_timeout(&self, d: Option<Duration>) -> Result<(), Error> { std__sock_timeout(self.h, 1, d) }
    pub fn shutdown(&self, how: Shutdown) -> Result<(), Error> { std__done(clack_std_sock_set(self.h, 4, std__end_of(how))) }
    pub fn try_clone(&self) -> Result<TcpStream, Error> { let h = clack_std_fd_dup(self.h); if h < 0 { Err(std__failed(h)) } else { Ok(TcpStream { h: h }) } }
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
}
impl Drop for TcpStream { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

pub struct TcpListener { h: i64 }

impl TcpListener {
    pub fn bind<A: ToSocketAddrs>(at: A) -> Result<TcpListener, Error> { Ok(TcpListener { h: std__net_open(at, 1)? }) }
    pub fn accept(&self) -> Result<(TcpStream, SocketAddr), Error> {
        let mut from: Vec<i64> = Vec::new();
        let h = clack_std_sock_accept(self.h, &mut from);
        if h < 0 { Err(std__failed(h)) } else { Ok((TcpStream { h: h }, std__net_at(&from, 0))) }
    }
    pub fn incoming(&self) -> Incoming { Incoming { h: clack_std_fd_keep(self.h) } }
    pub fn local_addr(&self) -> Result<SocketAddr, Error> { std__net_name(self.h, false) }
    pub fn set_nonblocking(&self, on: bool) -> Result<(), Error> { std__done(clack_std_sock_set(self.h, 2, if on { 1 } else { 0 })) }
    pub fn try_clone(&self) -> Result<TcpListener, Error> { let h = clack_std_fd_dup(self.h); if h < 0 { Err(std__failed(h)) } else { Ok(TcpListener { h: h }) } }
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
}
impl Drop for TcpListener { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

pub struct Incoming { h: i64 }

impl Iterator for Incoming {
    type Item = Result<TcpStream, Error>;
    fn next(&mut self) -> Option<Result<TcpStream, Error>> {
        let mut from: Vec<i64> = Vec::new();
        let h = clack_std_sock_accept(self.h, &mut from);
        if h < 0 { Some(Err(std__failed(h))) } else { Some(Ok(TcpStream { h: h })) }
    }
}
impl Drop for Incoming { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

//@mod std::os::unix::net
#[derive(Clone)]
pub struct UnixAddr { path: String }
//@name std::os::unix::net::SocketAddr UnixAddr
impl UnixAddr {
    pub fn is_unnamed(&self) -> bool { self.path.is_empty() }
    pub fn as_pathname(&self) -> Option<&Path> { if self.path.is_empty() { None } else { Some(std__path(self.path.clone())) } }
}
impl Debug for UnixAddr { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { if self.path.is_empty() { f.write_str("(unnamed)") } else { f.write_str(&format!("{:?} (pathname)", self.path)) } } }
fn std__unix_name(h: i64, peer: bool) -> Result<UnixAddr, Error> { let mut e = 0; let s = clack_std_sock_path_of(h, peer, &mut e); if e < 0 { Err(std__failed(e)) } else { Ok(UnixAddr { path: s }) } }

pub struct UnixStream { h: i64 }

impl Handle for UnixStream { fn handle__(&self) -> i64 { self.h } }
impl Source for UnixStream {}
impl Sink for UnixStream {}
impl Read for &UnixStream {
    fn read(&mut self, out: &mut [u8]) -> Result<usize, Error> { std__count_of(clack_std_fd_read((**self).h, out)) }
    fn read_to_end(&mut self, out: &mut Vec<u8>) -> Result<usize, Error> { std__count_of(clack_std_fd_read_all((**self).h, out, -1)) }
    fn read_exact(&mut self, out: &mut [u8]) -> Result<(), Error> { std__done(clack_std_fd_read_exact((**self).h, out)) }
}
impl Write for &UnixStream {
    fn write(&mut self, b: &[u8]) -> Result<usize, Error> { std__count_of(clack_std_fd_write((**self).h, b)) }
    fn flush(&mut self) -> Result<(), Error> { Ok(()) }
    fn write_all(&mut self, b: &[u8]) -> Result<(), Error> { std__done(clack_std_fd_write_all((**self).h, b)) }
    fn write_str(&mut self, s: &str) -> Result<(), Error> { std__done(clack_std_fd_write_text((**self).h, s)) }
}
impl UnixStream {
    pub fn connect<P: AsRef<Path>>(at: P) -> Result<UnixStream, Error> {
        let h = clack_std_sock_path(at.text__(), 0);
        if h < 0 { Err(std__failed(h)) } else { Ok(UnixStream { h: h }) }
    }
    pub fn pair() -> Result<(UnixStream, UnixStream), Error> {
        let mut b = 0;
        let a = clack_std_sock_pair(&mut b);
        if a < 0 { Err(std__failed(a)) } else { Ok((UnixStream { h: a }, UnixStream { h: b })) }
    }
    pub fn local_addr(&self) -> Result<UnixAddr, Error> { std__unix_name(self.h, false) }
    pub fn peer_addr(&self) -> Result<UnixAddr, Error> { std__unix_name(self.h, true) }
    pub fn set_nonblocking(&self, on: bool) -> Result<(), Error> { std__done(clack_std_sock_set(self.h, 2, if on { 1 } else { 0 })) }
    pub fn set_read_timeout(&self, d: Option<Duration>) -> Result<(), Error> { std__sock_timeout(self.h, 0, d) }
    pub fn set_write_timeout(&self, d: Option<Duration>) -> Result<(), Error> { std__sock_timeout(self.h, 1, d) }
    pub fn shutdown(&self, how: Shutdown) -> Result<(), Error> { std__done(clack_std_sock_set(self.h, 4, std__end_of(how))) }
    pub fn try_clone(&self) -> Result<UnixStream, Error> { let h = clack_std_fd_dup(self.h); if h < 0 { Err(std__failed(h)) } else { Ok(UnixStream { h: h }) } }
    pub fn from_raw_fd(fd: i32) -> UnixStream { UnixStream { h: clack_std_fd_wrap(fd as i64) } }
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
    pub fn into_raw_fd(self) -> i32 { clack_std_fd_take(self.h) as i32 }
}
impl Drop for UnixStream { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

pub struct UnixListener { h: i64 }

impl UnixListener {
    pub fn bind<P: AsRef<Path>>(at: P) -> Result<UnixListener, Error> {
        let h = clack_std_sock_path(at.text__(), 1);
        if h < 0 { Err(std__failed(h)) } else { Ok(UnixListener { h: h }) }
    }
    pub fn accept(&self) -> Result<(UnixStream, UnixAddr), Error> {
        let mut from: Vec<i64> = Vec::new();
        let h = clack_std_sock_accept(self.h, &mut from);
        if h < 0 { Err(std__failed(h)) } else { Ok((UnixStream { h: h }, std__unix_name(h, true)?)) }
    }
    pub fn local_addr(&self) -> Result<UnixAddr, Error> { std__unix_name(self.h, false) }
    pub fn incoming(&self) -> UnixIncoming { UnixIncoming { h: clack_std_fd_keep(self.h) } }
    pub fn set_nonblocking(&self, on: bool) -> Result<(), Error> { std__done(clack_std_sock_set(self.h, 2, if on { 1 } else { 0 })) }
    pub fn try_clone(&self) -> Result<UnixListener, Error> { let h = clack_std_fd_dup(self.h); if h < 0 { Err(std__failed(h)) } else { Ok(UnixListener { h: h }) } }
    pub fn as_raw_fd(&self) -> i32 { clack_std_fd_raw(self.h) as i32 }
}
impl Drop for UnixListener { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

pub struct UnixIncoming { h: i64 }

impl Iterator for UnixIncoming {
    type Item = Result<UnixStream, Error>;
    fn next(&mut self) -> Option<Result<UnixStream, Error>> {
        let mut from: Vec<i64> = Vec::new();
        let h = clack_std_sock_accept(self.h, &mut from);
        if h < 0 { Some(Err(std__failed(h))) } else { Some(Ok(UnixStream { h: h })) }
    }
}
impl Drop for UnixIncoming { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

//@mod std::sync
// `v` is a list of one that all holders share. Only the last one releases what is in it.
#[pointer]
pub struct Arc<T> { v: Vec<T> }
//@name std::rc::Rc Arc

// What is done with `v` as a whole is written in compiler/shared_does.h: it is one pointer there, and the counts are before the value.
impl<T> Arc<T> {
    pub fn new(x: T) -> Arc<T> { Arc { v: vec![x] } }
    pub fn from(x: T) -> Arc<T> { Arc::new(x) }
    pub fn strong_count(a: &Arc<T>) -> usize { a.v.len() }
    pub fn weak_count(a: &Arc<T>) -> usize { a.v.len() }
    fn sole__(a: &Arc<T>) -> bool { a.v.is_empty() }
    pub fn ptr_eq(a: &Arc<T>, b: &Arc<T>) -> bool { a.v.len() == b.v.len() }
    pub fn downgrade(a: &Arc<T>) -> Weak<T> { Weak { v: a.v.alias__() } }
    pub fn get_mut(a: &mut Arc<T>) -> Option<&mut T> { let one = Arc::sole__(a); if one { Some(&mut a.v[0]) } else { None } }
    pub fn try_unwrap(a: Arc<T>) -> Result<T, Arc<T>> { if a.v.is_empty() { return Err(a); } let mut b = a; Ok(b.v.remove(0)) }
    pub fn into_inner(a: Arc<T>) -> Option<T> { if a.v.is_empty() { return None; } let mut b = a; Some(b.v.remove(0)) }
}
fn std__arc_deref<T>(o: &Option<Arc<T>>) -> Option<&T> { match o { Some(x) => Some(&x.v[0]), None => None } }
impl<T: Clone> Arc<T> {
    pub fn make_mut(a: &mut Arc<T>) -> &mut T {
        if !Arc::sole__(a) { let own = Arc::new(a.v[0].clone()); *a = own; }
        &mut a.v[0]
    }
}
impl<T> Clone for Arc<T> { fn clone(&self) -> Arc<T> { Arc { v: self.v.alias__() } } }
impl<T> Drop for Arc<T> { fn drop(&mut self) { self.v.forget__(); } }
// An `Arc<T>` that is there already as an `Arc<dyn Trait>`: `b` is the `T` in it as that `dyn`, the count stays the same one.
fn arc__inside__<T>(a: &Arc<T>) -> Box<T> { Box { v: a.v.alias__() } }
fn arc__as_dyn__<T, U>(a: Arc<T>, b: U) -> Arc<U> { Arc { v: vec![b] } }
impl<T: PartialEq> PartialEq for Arc<T> { fn eq(&self, other: &Arc<T>) -> bool { self.v[0] == other.v[0] } }
impl<T: Display> Display for Arc<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { Display::fmt(&self.v[0], f) } }
impl<T: Debug> Debug for Arc<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&debug_like__(&self.v[0], &f.spec)) } }
impl<T: Default> Default for Arc<T> { fn default() -> Arc<T> { Arc::new(Default::default()) } }

pub struct Weak<T> { v: Vec<T> }
//@name std::rc::Weak Weak

impl<T> Weak<T> {
    pub fn new() -> Weak<T> { Weak { v: Vec::new() } }
    pub fn upgrade(&self) -> Option<Arc<T>> { if self.v.is_empty() { None } else { Some(Arc { v: self.v.alias__() }) } }
    pub fn strong_count(&self) -> usize { self.v.len() }
}
fn weak__inside__<T>(a: &Weak<T>) -> Box<T> { Box { v: a.v.alias__() } }
fn weak__as_dyn__<T, U>(a: Weak<T>, b: U) -> Weak<U> { Weak { v: vec![b] } }
impl<T> Clone for Weak<T> { fn clone(&self) -> Weak<T> { Weak { v: self.v.alias__() } } }
impl<T> Drop for Weak<T> { fn drop(&mut self) { self.v.forget__(); } }

// A task that panics while it may change what is in a lock leaves it poisoned, as in Rust: `lock()` gives an Err with the guard in it.
#[derive(Clone)]
pub struct PoisonError<G> { inner: Vec<G> }
//@name std::sync::LockResult PoisonError

impl<G> PoisonError<G> {
    pub fn new(g: G) -> PoisonError<G> { PoisonError { inner: vec![g] } }
    pub fn into_inner(self) -> G { let mut me = self; me.inner.remove(0) }
    pub fn get_ref(&self) -> &G { &self.inner[0] }
    pub fn get_mut(&mut self) -> &mut G { &mut self.inner[0] }
}
fn sync__lent__<T>(g: MutexGuard<T>) -> Result<MutexGuard<T>, PoisonError<MutexGuard<T>>> { if clack_std_lock_bad(g.m, false) { Err(PoisonError::new(g)) } else { Ok(g) } }
fn sync__tried__<T>(g: MutexGuard<T>) -> Result<MutexGuard<T>, TryLockError<MutexGuard<T>>> { if clack_std_lock_bad(g.m, false) { Err(TryLockError::Poisoned(PoisonError::new(g))) } else { Ok(g) } }
fn sync__read_lent__<T>(g: RwLockReadGuard<T>) -> Result<RwLockReadGuard<T>, PoisonError<RwLockReadGuard<T>>> { if clack_std_lock_bad(g.m, false) { Err(PoisonError::new(g)) } else { Ok(g) } }
fn sync__read_tried__<T>(g: RwLockReadGuard<T>) -> Result<RwLockReadGuard<T>, TryLockError<RwLockReadGuard<T>>> { if clack_std_lock_bad(g.m, false) { Err(TryLockError::Poisoned(PoisonError::new(g))) } else { Ok(g) } }
impl<G> Display for PoisonError<G> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str("poisoned lock: another task failed inside") } }
impl<G> Debug for PoisonError<G> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str("PoisonError { .. }") } }

pub enum TryLockError<G> { Poisoned(PoisonError<G>), WouldBlock }
impl<G> Display for TryLockError<G> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(match self { TryLockError::Poisoned(_) => "poisoned lock: another task failed inside", TryLockError::WouldBlock => "try_lock failed because the operation would block" }) } }
impl<G> Debug for TryLockError<G> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(match self { TryLockError::Poisoned(_) => "Poisoned(..)", TryLockError::WouldBlock => "WouldBlock" }) } }

pub struct Mutex<T> { v: Vec<T>, m: i64 }

impl<T> Mutex<T> {
    fn between_tests__(self, id: i64) -> Mutex<T> { clack_std_lock_outside(self.m, id); self }
    pub fn new(x: T) -> Mutex<T> { Mutex { v: vec![x], m: clack_std_lock_new(false) } }
    pub fn lock(&self) -> Result<MutexGuard<T>, PoisonError<MutexGuard<T>>> { clack_std_lock_take(self.m, 1, true); sync__lent__(MutexGuard { v: self.v.alias__(), m: self.m }) }
    pub fn try_lock(&self) -> Result<MutexGuard<T>, TryLockError<MutexGuard<T>>> { if clack_std_lock_take(self.m, 1, false) { sync__tried__(MutexGuard { v: self.v.alias__(), m: self.m }) } else { Err(TryLockError::WouldBlock) } }
    pub fn get_mut(&mut self) -> Result<&mut T, PoisonError<&mut T>> { if clack_std_lock_bad(self.m, false) { Err(PoisonError::new(&mut self.v[0])) } else { Ok(&mut self.v[0]) } }
    pub fn into_inner(self) -> Result<T, PoisonError<T>> { let mut me = self; let x = me.v.remove(0); if clack_std_lock_bad(me.m, false) { Err(PoisonError::new(x)) } else { Ok(x) } }
    pub fn is_poisoned(&self) -> bool { clack_std_lock_bad(self.m, false) }
    pub fn clear_poison(&self) { clack_std_lock_bad(self.m, true); }
}
impl<T> Drop for Mutex<T> { fn drop(&mut self) { clack_std_lock_drop(self.m); } }
impl<T: Default> Default for Mutex<T> { fn default() -> Mutex<T> { Mutex::new(Default::default()) } }
impl<T: Debug> Debug for Mutex<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> {
    let poisoned = self.is_poisoned(); let mut d = f.debug_struct("Mutex");  // looks only when nobody writes there
    match self.try_lock() { Ok(g) => { d.field("data", &g.v[0]); } Err(TryLockError::Poisoned(e)) => { let g = e.into_inner(); d.field("data", &g.v[0]); } Err(TryLockError::WouldBlock) => { d.field("data", &"<locked>"); } }
    d.field("poisoned", &poisoned).finish_non_exhaustive() } }

#[pointer]
#[lent]
pub struct MutexGuard<T> { v: Vec<T>, m: i64 }
//@name std::sync::RwLockWriteGuard MutexGuard
impl<T> Drop for MutexGuard<T> { fn drop(&mut self) { self.v.forget__(); clack_std_lock_give(self.m); } }
impl<T: Display> Display for MutexGuard<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { Display::fmt(&self.v[0], f) } }
impl<T: Debug> Debug for MutexGuard<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&debug_like__(&self.v[0], &f.spec)) } }

#[pointer]
#[read_only]
#[lent]
pub struct RwLockReadGuard<T> { v: Vec<T>, m: i64 }
impl<T> Drop for RwLockReadGuard<T> { fn drop(&mut self) { self.v.forget__(); clack_std_lock_give(self.m); } }
impl<T: Display> Display for RwLockReadGuard<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { Display::fmt(&self.v[0], f) } }
impl<T: Debug> Debug for RwLockReadGuard<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&debug_like__(&self.v[0], &f.spec)) } }

pub struct RwLock<T> { v: Vec<T>, m: i64 }

impl<T> RwLock<T> {
    fn between_tests__(self, id: i64) -> RwLock<T> { clack_std_lock_outside(self.m, id); self }
    pub fn new(x: T) -> RwLock<T> { RwLock { v: vec![x], m: clack_std_lock_new(true) } }
    pub fn read(&self) -> Result<RwLockReadGuard<T>, PoisonError<RwLockReadGuard<T>>> { clack_std_lock_take(self.m, 0, true); sync__read_lent__(RwLockReadGuard { v: self.v.alias__(), m: self.m }) }
    pub fn write(&self) -> Result<MutexGuard<T>, PoisonError<MutexGuard<T>>> { clack_std_lock_take(self.m, 1, true); sync__lent__(MutexGuard { v: self.v.alias__(), m: self.m }) }
    pub fn try_read(&self) -> Result<RwLockReadGuard<T>, TryLockError<RwLockReadGuard<T>>> { if clack_std_lock_take(self.m, 0, false) { sync__read_tried__(RwLockReadGuard { v: self.v.alias__(), m: self.m }) } else { Err(TryLockError::WouldBlock) } }
    pub fn try_write(&self) -> Result<MutexGuard<T>, TryLockError<MutexGuard<T>>> { if clack_std_lock_take(self.m, 1, false) { sync__tried__(MutexGuard { v: self.v.alias__(), m: self.m }) } else { Err(TryLockError::WouldBlock) } }
    pub fn into_inner(self) -> Result<T, PoisonError<T>> { let mut me = self; let x = me.v.remove(0); if clack_std_lock_bad(me.m, false) { Err(PoisonError::new(x)) } else { Ok(x) } }
    pub fn get_mut(&mut self) -> Result<&mut T, PoisonError<&mut T>> { if clack_std_lock_bad(self.m, false) { Err(PoisonError::new(&mut self.v[0])) } else { Ok(&mut self.v[0]) } }
    pub fn is_poisoned(&self) -> bool { clack_std_lock_bad(self.m, false) }
    pub fn clear_poison(&self) { clack_std_lock_bad(self.m, true); }
}
impl<T> Drop for RwLock<T> { fn drop(&mut self) { clack_std_lock_drop(self.m); } }
impl<T: Default> Default for RwLock<T> { fn default() -> RwLock<T> { RwLock::new(Default::default()) } }
struct Locked__ {}
impl Debug for Locked__ { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str("<locked>") } }
impl<T: Debug> Debug for RwLock<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> {
    let poisoned = self.is_poisoned(); let mut d = f.debug_struct("RwLock");  // looks only when nobody writes there
    match self.try_read() { Ok(g) => { d.field("data", &g.v[0]); } Err(TryLockError::Poisoned(e)) => { let g = e.into_inner(); d.field("data", &g.v[0]); } Err(TryLockError::WouldBlock) => { d.field("data", &Locked__ {}); } }
    d.field("poisoned", &poisoned).finish_non_exhaustive() } }

pub struct WaitTimeoutResult { out: bool }
impl WaitTimeoutResult { pub fn timed_out(&self) -> bool { self.out } }

pub struct Condvar { c: i64 }

impl Condvar {
    pub fn new() -> Condvar { Condvar { c: clack_std_cond_new() } }
    pub fn notify_one(&self) { clack_std_cond_wake(self.c, false); }
    pub fn notify_all(&self) { clack_std_cond_wake(self.c, true); }
    pub fn wait<T>(&self, g: MutexGuard<T>) -> Result<MutexGuard<T>, PoisonError<MutexGuard<T>>> { clack_std_cond_wait(self.c, g.m, -1); sync__lent__(g) }
    pub fn wait_timeout<T>(&self, g: MutexGuard<T>, d: Duration) -> Result<(MutexGuard<T>, WaitTimeoutResult), PoisonError<(MutexGuard<T>, WaitTimeoutResult)>> {
        let ns = match std__in_ns(d) { Some(n) => n, None => 9223372036854775807 };
        let woken = clack_std_cond_wait(self.c, g.m, ns);
        let bad = clack_std_lock_bad(g.m, false); let both = (g, WaitTimeoutResult { out: !woken });
        if bad { Err(PoisonError::new(both)) } else { Ok(both) }
    }
}
impl Drop for Condvar { fn drop(&mut self) { clack_std_cond_drop(self.c); } }
impl Default for Condvar { fn default() -> Condvar { Condvar::new() } }

// A channel is a queue in a Mutex with a Condvar for each side.
struct Queue<T> { items: Vec<Option<T>>, head: usize, senders: usize, open: bool, room: i64, taken: usize, waiting: usize, handoff: bool }
//@mod std::future
// A future that never ends: only a task that is stopped, or whose time is up, leaves it.
pub struct Pending<T> { none: Option<T> }
pub fn future__pending<T>() -> Pending<T> { Pending { none: None } }
impl<T> Future for Pending<T> { type Output = T; fn wait__(self) -> T { loop { std::time::sleep_ms(3600000); } } }
pub struct Ready<T> { x: T }
pub fn future__ready<T>(x: T) -> Ready<T> { Ready { x: x } }
impl<T> Ready<T> { pub fn into_inner(self) -> T { let Ready { x } = self; x } }
impl<T> Future for Ready<T> { type Output = T; fn wait__(self) -> T { let Ready { x } = self; x } }
//@mod std::task
// What is waited for with `.await`: a task that is stopped, or whose time is up, waits no longer.
//@name std::task::Duration Duration
//@name std::task::Instant Instant
pub fn task__ms__(d: Duration) -> i64 { let ms = d.as_nanos().div_ceil(1000000); if ms > 9223372036854 { 9223372036854 } else { ms as i64 } }
pub fn task__sleep(d: Duration) { std::time::sleep_ms(task__ms__(d)); }
pub fn task__advance(d: Duration) { clack_std_task_paused(); task__sleep(d); }
pub fn task__sleep_until(at: Instant) { task__sleep(at.saturating_duration_since(Instant::now())); }
pub fn task__until__(at: Instant) -> Duration { at.saturating_duration_since(Instant::now()) }
pub fn task__yield_now() { clack_std_thread_yield(); }
pub fn task__block_on<T>(x: T) -> T { x }
// What an `Interval` does when a tick comes late: catch up at once, start anew from now, or leave out what was missed.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum MissedTickBehavior { #[default] Burst, Delay, Skip }
pub struct Interval { every: Duration, next: Instant, late: MissedTickBehavior }
pub fn task__interval(every: Duration) -> Interval { task__interval_at(Instant::now(), every) }
pub fn task__interval_at(start: Instant, every: Duration) -> Interval { if every.is_zero() { panic!("`period` must be non-zero."); } Interval { every: every, next: start, late: MissedTickBehavior::Burst } }
impl Interval {
    pub fn tick(&mut self) -> Instant {
        let at = self.next; task__sleep_until(at); let now = Instant::now();
        if now < at || clack_std_task_stopped() { return at; }
        let behind = now.saturating_duration_since(at);
        self.next = if behind <= Duration::from_millis(5) { at + self.every } else { match self.late {
            MissedTickBehavior::Burst => at + self.every,
            MissedTickBehavior::Delay => now + self.every,
            MissedTickBehavior::Skip => now + Duration::from_nanos((self.every.as_nanos() - behind.as_nanos() % self.every.as_nanos()) as u64),
        } };
        at
    }
    pub fn period(&self) -> Duration { self.every }
    pub fn missed_tick_behavior(&self) -> MissedTickBehavior { self.late }
    pub fn set_missed_tick_behavior(&mut self, late: MissedTickBehavior) { self.late = late; }
    pub fn reset(&mut self) { self.next = Instant::now() + self.every; }
    pub fn reset_immediately(&mut self) { self.next = Instant::now(); }
    pub fn reset_after(&mut self, after: Duration) { self.next = Instant::now() + after; }
    pub fn reset_at(&mut self, at: Instant) { self.next = at; }
}

pub struct TaskMutex<T> { v: Vec<T>, m: i64 }
//@name std::task::Mutex TaskMutex
impl<T> TaskMutex<T> {
    fn between_tests__(self, id: i64) -> TaskMutex<T> { clack_std_gate_outside(self.m, id); self }
    pub fn new(x: T) -> TaskMutex<T> { TaskMutex { v: vec![x], m: clack_std_gate_new() } }
    pub fn const_new(x: T) -> TaskMutex<T> { TaskMutex::new(x) }
    pub fn lock(&self) -> TaskGuard<T> { if clack_std_gate_take(self.m, true, true, true) { TaskGuard { v: self.v.alias__(), m: self.m } } else { TaskGuard { v: Vec::new(), m: 0 } } }
    pub fn blocking_lock(&self) -> TaskGuard<T> { clack_std_gate_take(self.m, true, true, false); TaskGuard { v: self.v.alias__(), m: self.m } }
    pub fn try_lock(&self) -> Result<TaskGuard<T>, TryLockError<TaskGuard<T>>> { if clack_std_gate_take(self.m, true, false, false) { Ok(TaskGuard { v: self.v.alias__(), m: self.m }) } else { Err(TryLockError::WouldBlock) } }
    pub fn get_mut(&mut self) -> &mut T { &mut self.v[0] }
    pub fn into_inner(self) -> T { let mut me = self; me.v.remove(0) }
}
impl<T> Drop for TaskMutex<T> { fn drop(&mut self) { clack_std_gate_drop(self.m); } }
impl<T: Default> Default for TaskMutex<T> { fn default() -> TaskMutex<T> { TaskMutex::new(Default::default()) } }
pub struct TaskRwLock<T> { v: Vec<T>, m: i64 }
//@name std::task::RwLock TaskRwLock
impl<T> TaskRwLock<T> {
    fn between_tests__(self, id: i64) -> TaskRwLock<T> { clack_std_gate_outside(self.m, id); self }
    pub fn new(x: T) -> TaskRwLock<T> { TaskRwLock { v: vec![x], m: clack_std_gate_new() } }
    pub fn const_new(x: T) -> TaskRwLock<T> { TaskRwLock::new(x) }
    pub fn read(&self) -> TaskRwLockReadGuard<T> { if clack_std_gate_take(self.m, false, true, true) { TaskRwLockReadGuard { v: self.v.alias__(), m: self.m } } else { TaskRwLockReadGuard { v: Vec::new(), m: 0 } } }
    pub fn write(&self) -> TaskGuard<T> { if clack_std_gate_take(self.m, true, true, true) { TaskGuard { v: self.v.alias__(), m: self.m } } else { TaskGuard { v: Vec::new(), m: 0 } } }
    pub fn blocking_read(&self) -> TaskRwLockReadGuard<T> { clack_std_gate_take(self.m, false, true, false); TaskRwLockReadGuard { v: self.v.alias__(), m: self.m } }
    pub fn blocking_write(&self) -> TaskGuard<T> { clack_std_gate_take(self.m, true, true, false); TaskGuard { v: self.v.alias__(), m: self.m } }
    pub fn try_read(&self) -> Result<TaskRwLockReadGuard<T>, TryLockError<TaskRwLockReadGuard<T>>> { if clack_std_gate_take(self.m, false, false, false) { Ok(TaskRwLockReadGuard { v: self.v.alias__(), m: self.m }) } else { Err(TryLockError::WouldBlock) } }
    pub fn try_write(&self) -> Result<TaskGuard<T>, TryLockError<TaskGuard<T>>> { if clack_std_gate_take(self.m, true, false, false) { Ok(TaskGuard { v: self.v.alias__(), m: self.m }) } else { Err(TryLockError::WouldBlock) } }
    pub fn into_inner(self) -> T { let mut me = self; me.v.remove(0) }
}
impl<T> Drop for TaskRwLock<T> { fn drop(&mut self) { clack_std_gate_drop(self.m); } }
#[pointer]
#[lent]
pub struct TaskGuard<T> { v: Vec<T>, m: i64 }
//@name std::task::MutexGuard TaskGuard
//@name std::task::RwLockWriteGuard TaskGuard
impl<T> Drop for TaskGuard<T> { fn drop(&mut self) { self.v.forget__(); clack_std_gate_give(self.m); } }
impl<T: Display> Display for TaskGuard<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { Display::fmt(&self.v[0], f) } }
impl<T: Debug> Debug for TaskGuard<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&debug_like__(&self.v[0], &f.spec)) } }
#[pointer]
#[read_only]
#[lent]
pub struct TaskRwLockReadGuard<T> { v: Vec<T>, m: i64 }
//@name std::task::RwLockReadGuard TaskRwLockReadGuard
impl<T> Drop for TaskRwLockReadGuard<T> { fn drop(&mut self) { self.v.forget__(); clack_std_gate_give(self.m); } }
impl<T: Display> Display for TaskRwLockReadGuard<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { Display::fmt(&self.v[0], f) } }
impl<T: Debug> Debug for TaskRwLockReadGuard<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&debug_like__(&self.v[0], &f.spec)) } }

// Stops a task, and does not keep it from being forgotten.
pub struct AbortHandle { t: i64 }
//@name std::task::AbortHandle AbortHandle
impl AbortHandle {
    pub fn abort(&self) { clack_std_task_abort(self.t); }
    pub fn is_finished(&self) -> bool { clack_std_task_over(self.t) }
}
impl Clone for AbortHandle { fn clone(&self) -> AbortHandle { AbortHandle { t: clack_std_task_keep(self.t) } } }
impl Drop for AbortHandle { fn drop(&mut self) { clack_std_task_drop(self.t); } }

// Tasks that are waited for in the order in which they end: each rings the bell when it is over. `spawn` is given a task that runs (the
// compiler makes it of an `async` block, a call or a closure).
pub struct JoinSet<T> { tasks: Vec<JoinHandle<T>>, bell: i64 }
//@name std::task::JoinSet JoinSet
impl<T> JoinSet<T> {
    pub fn new() -> JoinSet<T> { JoinSet { tasks: Vec::new(), bell: clack_std_bell_new() } }
    pub fn spawn(&mut self, task: JoinHandle<T>) -> AbortHandle {
        let t = task.raw__();
        clack_std_bell_of(self.bell, t);
        self.tasks.push(task);
        AbortHandle { t: clack_std_task_keep(t) }
    }
    pub fn spawn_blocking(&mut self, task: JoinHandle<T>) -> AbortHandle { self.spawn(task) }
    pub fn len(&self) -> usize { self.tasks.len() }
    pub fn is_empty(&self) -> bool { self.tasks.len() == 0 }
    fn next__(&mut self, wait: bool) -> Option<Result<T, String>> {
        if self.tasks.len() == 0 { return None; }
        let t = clack_std_bell_next(self.bell, wait);
        if t == 0 { return None; }
        let mut at: usize = 0;
        while at < self.tasks.len() && self.tasks[at].raw__() != t { at += 1; }
        if at == self.tasks.len() { return None; }
        let task = self.tasks.remove(at);
        Some(std::task::join(task))
    }
    pub fn join_next(&mut self) -> Option<Result<T, String>> { self.next__(true) }
    pub fn try_join_next(&mut self) -> Option<Result<T, String>> { self.next__(false) }
    pub fn join_all(self) -> Vec<T> {
        let mut me = self;
        let mut all: Vec<T> = Vec::new();
        loop { match me.join_next() { Some(Ok(x)) => all.push(x), Some(Err(why)) => panic!("{}", why), None => { return all; } } }
    }
    pub fn abort_all(&mut self) { for i in 0..self.tasks.len() { clack_std_task_abort(self.tasks[i].raw__()); } }
    pub fn detach_all(&mut self) { self.tasks.clear(); clack_std_bell_drop(self.bell); self.bell = clack_std_bell_new(); }
    pub fn shutdown(&mut self) { self.abort_all(); while self.tasks.len() > 0 { if self.next__(true).is_none() { return; } } }
}
impl<T> Drop for JoinSet<T> { fn drop(&mut self) { self.abort_all(); clack_std_bell_drop(self.bell); } }
impl<T> Default for JoinSet<T> { fn default() -> JoinSet<T> { JoinSet::new() } }

//@mod std::task::runtime
// A task is a thread, so there is nothing to set up.
pub struct RuntimeBuilder { set: i64 }
//@name std::task::runtime::Builder RuntimeBuilder
impl RuntimeBuilder {
    pub fn new_current_thread() -> RuntimeBuilder { RuntimeBuilder { set: 0 } }
    pub fn new_multi_thread() -> RuntimeBuilder { RuntimeBuilder { set: 0 } }
    pub fn enable_all(&mut self) -> &mut RuntimeBuilder { self }
    pub fn enable_io(&mut self) -> &mut RuntimeBuilder { self }
    pub fn enable_time(&mut self) -> &mut RuntimeBuilder { self }
    pub fn worker_threads(&mut self, n: usize) -> &mut RuntimeBuilder { if n == 0 { panic!("Worker threads cannot be set to 0"); } self }
    pub fn max_blocking_threads(&mut self, n: usize) -> &mut RuntimeBuilder { if n == 0 { panic!("Max blocking threads cannot be set to 0"); } self }
    pub fn thread_name<N: Into<String>>(&mut self, name: N) -> &mut RuntimeBuilder { self }
    pub fn thread_stack_size(&mut self, n: usize) -> &mut RuntimeBuilder { self }
    pub fn build(&mut self) -> Result<Runtime, Error> { Runtime::new() }
}
pub struct Runtime { tasks: Arc<Mutex<Vec<AbortHandle>>> }
impl Runtime {
    pub fn new() -> Result<Runtime, Error> { Ok(Runtime { tasks: Arc::new(Mutex::new(Vec::new())) }) }
    pub fn block_on<T>(&self, done: T) -> T { done }
    fn track__(&self, t: i64) {
        if let Ok(mut list) = self.tasks.lock() {
            let mut i: usize = 0;
            while i < list.len() { if list[i].is_finished() { list.remove(i); } else { i += 1; } }
            list.push(AbortHandle { t: clack_std_task_keep(t) });
        }
    }
    fn abort_all__(&self) {
        if let Ok(list) = self.tasks.lock() {
            for i in 0..list.len() { list[i].abort(); }
        }
    }
    pub fn spawn<T>(&self, task: JoinHandle<T>) -> JoinHandle<T> { self.track__(task.raw__()); task }
    pub fn spawn_blocking<T>(&self, task: JoinHandle<T>) -> JoinHandle<T> { self.track__(task.raw__()); task }
    pub fn handle(&self) -> RuntimeHandle { RuntimeHandle { tasks: self.tasks.clone() } }
    pub fn shutdown_background(self) { self.abort_all__(); }
    pub fn shutdown_timeout(self, d: Duration) {
        self.abort_all__();
        let end = Instant::now() + d;
        loop {
            let mut alive = false;
            if let Ok(mut list) = self.tasks.lock() {
                let mut i: usize = 0;
                while i < list.len() { if list[i].is_finished() { list.remove(i); } else { i += 1; } }
                alive = list.len() > 0;
            }
            if !alive || Instant::now() >= end { break; }
            std::time::sleep_ms(1);
        }
    }
}
impl Drop for Runtime { fn drop(&mut self) { self.abort_all__(); } }
pub struct RuntimeHandle { tasks: Arc<Mutex<Vec<AbortHandle>>> }
//@name std::task::runtime::Handle RuntimeHandle
impl Clone for RuntimeHandle { fn clone(&self) -> RuntimeHandle { RuntimeHandle { tasks: self.tasks.clone() } } }
impl RuntimeHandle {
    pub fn current() -> RuntimeHandle { RuntimeHandle { tasks: Arc::new(Mutex::new(Vec::new())) } }
    pub fn block_on<T>(&self, done: T) -> T { done }
    pub fn spawn<T>(&self, task: JoinHandle<T>) -> JoinHandle<T> {
        let t = task.raw__();
        if let Ok(mut list) = self.tasks.lock() {
            let mut i: usize = 0;
            while i < list.len() { if list[i].is_finished() { list.remove(i); } else { i += 1; } }
            list.push(AbortHandle { t: clack_std_task_keep(t) });
        }
        task
    }
    pub fn spawn_blocking<T>(&self, task: JoinHandle<T>) -> JoinHandle<T> { self.spawn(task) }
}

//@mod std::task
// What tokio::io and tokio::net have. A wait in them ends when the task is stopped or its time is up, as every other one in a task.
//@mod std::io
//@name std::io::AsyncRead Read
//@name std::io::AsyncWrite Write
//@name std::io::AsyncBufRead BufRead
//@name std::io::AsyncSeek Seek
//@name std::io::AsyncBufReadExt BufRead
//@name std::io::AsyncSeekExt Seek
fn std__number<R: Read>(from: &mut R, n: usize, big: bool) -> Result<u64, Error> {
    let mut b: Vec<u8> = vec![0; n];
    match from.read_exact(&mut b) { Ok(_) => {} Err(e) => return Err(if e.kind() == ErrorKind::UnexpectedEof { Error::from(ErrorKind::UnexpectedEof) } else { e }) }
    let mut x: u64 = 0;
    for i in 0..n { x = (x << 8) | (b[if big { i } else { n - 1 - i }] as u64); }
    Ok(x)
}
pub trait AsyncReadExt: Read {
    fn read_u8(&mut self) -> Result<u8, Error> { Ok(std__number(self, 1, true)? as u8) }
    fn read_i8(&mut self) -> Result<i8, Error> { Ok(std__number(self, 1, true)? as i8) }
    fn read_u16(&mut self) -> Result<u16, Error> { Ok(std__number(self, 2, true)? as u16) }
    fn read_u16_le(&mut self) -> Result<u16, Error> { Ok(std__number(self, 2, false)? as u16) }
    fn read_i16(&mut self) -> Result<i16, Error> { Ok(std__number(self, 2, true)? as i16) }
    fn read_i16_le(&mut self) -> Result<i16, Error> { Ok(std__number(self, 2, false)? as i16) }
    fn read_u32(&mut self) -> Result<u32, Error> { Ok(std__number(self, 4, true)? as u32) }
    fn read_u32_le(&mut self) -> Result<u32, Error> { Ok(std__number(self, 4, false)? as u32) }
    fn read_i32(&mut self) -> Result<i32, Error> { Ok(std__number(self, 4, true)? as i32) }
    fn read_i32_le(&mut self) -> Result<i32, Error> { Ok(std__number(self, 4, false)? as i32) }
    fn read_u64(&mut self) -> Result<u64, Error> { Ok(std__number(self, 8, true)? as u64) }
    fn read_u64_le(&mut self) -> Result<u64, Error> { Ok(std__number(self, 8, false)? as u64) }
    fn read_i64(&mut self) -> Result<i64, Error> { Ok(std__number(self, 8, true)? as i64) }
    fn read_i64_le(&mut self) -> Result<i64, Error> { Ok(std__number(self, 8, false)? as i64) }
}
impl<R: Read> AsyncReadExt for R {}
pub trait AsyncWriteExt: Write {
    fn write_u8(&mut self, x: u8) -> Result<(), Error> { self.write_all(&vec![x]) }
    fn write_i8(&mut self, x: i8) -> Result<(), Error> { self.write_all(&vec![x as u8]) }
    fn write_u16(&mut self, x: u16) -> Result<(), Error> { self.write_all(&x.to_be_bytes()) }
    fn write_u16_le(&mut self, x: u16) -> Result<(), Error> { self.write_all(&x.to_le_bytes()) }
    fn write_i16(&mut self, x: i16) -> Result<(), Error> { self.write_all(&x.to_be_bytes()) }
    fn write_i16_le(&mut self, x: i16) -> Result<(), Error> { self.write_all(&x.to_le_bytes()) }
    fn write_u32(&mut self, x: u32) -> Result<(), Error> { self.write_all(&x.to_be_bytes()) }
    fn write_u32_le(&mut self, x: u32) -> Result<(), Error> { self.write_all(&x.to_le_bytes()) }
    fn write_i32(&mut self, x: i32) -> Result<(), Error> { self.write_all(&x.to_be_bytes()) }
    fn write_i32_le(&mut self, x: i32) -> Result<(), Error> { self.write_all(&x.to_le_bytes()) }
    fn write_u64(&mut self, x: u64) -> Result<(), Error> { self.write_all(&x.to_be_bytes()) }
    fn write_u64_le(&mut self, x: u64) -> Result<(), Error> { self.write_all(&x.to_le_bytes()) }
    fn write_i64(&mut self, x: i64) -> Result<(), Error> { self.write_all(&x.to_be_bytes()) }
    fn write_i64_le(&mut self, x: i64) -> Result<(), Error> { self.write_all(&x.to_le_bytes()) }
    fn shutdown(&mut self) -> Result<(), Error> { self.end__() }
}
impl<W: Write> AsyncWriteExt for W {}

//@mod std::task::net
//@name std::task::net::ToSocketAddrs ToSocketAddrs
pub fn task_net__lookup_host<A: ToSocketAddrs>(host: A) -> Result<SocketAddrs, Error> { host.to_socket_addrs() }

// Either end of a socket. The one that writes ends that way when it is dropped, if it is from `into_split`.
pub struct ReadHalf { h: i64 }
//@name std::task::net::tcp::ReadHalf ReadHalf
//@name std::task::net::tcp::OwnedReadHalf ReadHalf
//@name std::task::net::unix::ReadHalf ReadHalf
//@name std::task::net::unix::OwnedReadHalf ReadHalf
impl Handle for ReadHalf { fn handle__(&self) -> i64 { self.h } }
impl Source for ReadHalf {}
impl Drop for ReadHalf { fn drop(&mut self) { clack_std_fd_drop(self.h); } }
pub struct WriteHalf { h: i64, ends: bool }
//@name std::task::net::tcp::WriteHalf WriteHalf
//@name std::task::net::tcp::OwnedWriteHalf WriteHalf
//@name std::task::net::unix::WriteHalf WriteHalf
//@name std::task::net::unix::OwnedWriteHalf WriteHalf
impl Handle for WriteHalf { fn handle__(&self) -> i64 { self.h } }
impl Sink for WriteHalf { fn close__(&self) -> i64 { clack_std_sock_set(self.h, 4, 1) } }
impl WriteHalf { pub fn forget(self) { let mut me = self; me.ends = false; } }
impl Drop for WriteHalf { fn drop(&mut self) { if self.ends { clack_std_sock_set(self.h, 4, 1); } clack_std_fd_drop(self.h); } }

//@name std::task::net::TcpStream TaskTcpStream
//@name std::task::net::TcpListener TaskTcpListener
//@name std::task::net::UnixStream TaskUnixStream
//@name std::task::net::UnixListener TaskUnixListener
//@name std::task::net::unix::SocketAddr UnixAddr
pub struct TaskTcpStream { h: i64 }

impl Handle for TaskTcpStream { fn handle__(&self) -> i64 { self.h } }
impl Source for TaskTcpStream {}
impl Sink for TaskTcpStream { fn close__(&self) -> i64 { clack_std_sock_set(self.h, 4, 1) } }
impl TaskTcpStream {
    pub fn connect<A: ToSocketAddrs>(to: A) -> Result<TaskTcpStream, Error> { Ok(TaskTcpStream { h: clack_std_sock_task(std__net_open(to, 0)?, true) }) }
    pub fn local_addr(&self) -> Result<SocketAddr, Error> { std__net_name(self.h, false) }
    pub fn peer_addr(&self) -> Result<SocketAddr, Error> { std__net_name(self.h, true) }
    pub fn split(&mut self) -> (ReadHalf, WriteHalf) { (ReadHalf { h: clack_std_fd_keep(self.h) }, WriteHalf { h: clack_std_fd_keep(self.h), ends: false }) }
    pub fn into_split(self) -> (ReadHalf, WriteHalf) { (ReadHalf { h: clack_std_fd_keep(self.h) }, WriteHalf { h: clack_std_fd_keep(self.h), ends: true }) }
    pub fn readable(&self) -> Result<(), Error> { std__done(clack_std_sock_wait(self.h, false)) }
    pub fn writable(&self) -> Result<(), Error> { std__done(clack_std_sock_wait(self.h, true)) }
    pub fn try_read(&self, out: &mut [u8]) -> Result<usize, Error> { std__count_of(clack_std_sock_try(self.h, out, false)) }
    pub fn try_write(&self, b: &[u8]) -> Result<usize, Error> { let mut all = b.to_vec(); std__count_of(clack_std_sock_try(self.h, &mut all, true)) }
    pub fn set_nodelay(&self, on: bool) -> Result<(), Error> { std__done(clack_std_sock_set(self.h, 3, if on { 1 } else { 0 })) }
    pub fn from_std(s: TcpStream) -> Result<TaskTcpStream, Error> { Ok(TaskTcpStream { h: clack_std_sock_task(clack_std_fd_keep(s.h), true) }) }
    pub fn into_std(self) -> Result<TcpStream, Error> { Ok(TcpStream { h: clack_std_sock_task(clack_std_fd_keep(self.h), false) }) }
}
impl Drop for TaskTcpStream { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

pub struct TaskTcpListener { h: i64 }

impl Handle for TaskTcpListener { fn handle__(&self) -> i64 { self.h } }
impl TaskTcpListener {
    pub fn bind<A: ToSocketAddrs>(at: A) -> Result<TaskTcpListener, Error> { Ok(TaskTcpListener { h: clack_std_sock_task(std__net_open(at, 1)?, true) }) }
    pub fn local_addr(&self) -> Result<SocketAddr, Error> { std__net_name(self.h, false) }
    pub fn accept(&self) -> Result<(TaskTcpStream, SocketAddr), Error> {
        let mut from: Vec<i64> = Vec::new();
        let h = clack_std_sock_accept(self.h, &mut from);
        if h < 0 { Err(std__failed(h)) } else { Ok((TaskTcpStream { h: clack_std_sock_task(h, true) }, std__net_at(&from, 0))) }
    }
    pub fn from_std(s: TcpListener) -> Result<TaskTcpListener, Error> { Ok(TaskTcpListener { h: clack_std_sock_task(clack_std_fd_keep(s.h), true) }) }
    pub fn into_std(self) -> Result<TcpListener, Error> { Ok(TcpListener { h: clack_std_sock_task(clack_std_fd_keep(self.h), false) }) }
}
impl Drop for TaskTcpListener { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

pub struct TaskUnixStream { h: i64 }

impl Handle for TaskUnixStream { fn handle__(&self) -> i64 { self.h } }
impl Source for TaskUnixStream {}
impl Sink for TaskUnixStream { fn close__(&self) -> i64 { clack_std_sock_set(self.h, 4, 1) } }
impl TaskUnixStream {
    pub fn connect<P: AsRef<Path>>(at: P) -> Result<TaskUnixStream, Error> {
        let h = clack_std_sock_path(at.text__(), 0);
        if h < 0 { Err(std__failed(h)) } else { Ok(TaskUnixStream { h: clack_std_sock_task(h, true) }) }
    }
    pub fn pair() -> Result<(TaskUnixStream, TaskUnixStream), Error> {
        let mut b = 0;
        let a = clack_std_sock_pair(&mut b);
        if a < 0 { Err(std__failed(a)) } else { Ok((TaskUnixStream { h: clack_std_sock_task(a, true) }, TaskUnixStream { h: clack_std_sock_task(b, true) })) }
    }
    pub fn local_addr(&self) -> Result<UnixAddr, Error> { std__unix_name(self.h, false) }
    pub fn peer_addr(&self) -> Result<UnixAddr, Error> { std__unix_name(self.h, true) }
    pub fn split(&mut self) -> (ReadHalf, WriteHalf) { (ReadHalf { h: clack_std_fd_keep(self.h) }, WriteHalf { h: clack_std_fd_keep(self.h), ends: false }) }
    pub fn into_split(self) -> (ReadHalf, WriteHalf) { (ReadHalf { h: clack_std_fd_keep(self.h) }, WriteHalf { h: clack_std_fd_keep(self.h), ends: true }) }
    pub fn readable(&self) -> Result<(), Error> { std__done(clack_std_sock_wait(self.h, false)) }
    pub fn writable(&self) -> Result<(), Error> { std__done(clack_std_sock_wait(self.h, true)) }
    pub fn try_read(&self, out: &mut [u8]) -> Result<usize, Error> { std__count_of(clack_std_sock_try(self.h, out, false)) }
    pub fn try_write(&self, b: &[u8]) -> Result<usize, Error> { let mut all = b.to_vec(); std__count_of(clack_std_sock_try(self.h, &mut all, true)) }
    pub fn peer_cred(&self) -> Result<UCred, Error> { let mut v: Vec<i64> = Vec::new(); let r = clack_std_sock_who(self.h, &mut v); if r < 0 { Err(std__failed(r)) } else { Ok(UCred { uid: v[0] as u32, gid: v[1] as u32, pid: v[2] as i32 }) } }
    pub fn from_std(s: UnixStream) -> Result<TaskUnixStream, Error> { Ok(TaskUnixStream { h: clack_std_sock_task(clack_std_fd_keep(s.h), true) }) }
    pub fn into_std(self) -> Result<UnixStream, Error> { Ok(UnixStream { h: clack_std_sock_task(clack_std_fd_keep(self.h), false) }) }
}
impl Drop for TaskUnixStream { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

pub struct TaskUnixListener { h: i64 }

impl Handle for TaskUnixListener { fn handle__(&self) -> i64 { self.h } }
impl TaskUnixListener {
    pub fn bind<P: AsRef<Path>>(at: P) -> Result<TaskUnixListener, Error> {
        let h = clack_std_sock_path(at.text__(), 1);
        if h < 0 { Err(std__failed(h)) } else { Ok(TaskUnixListener { h: clack_std_sock_task(h, true) }) }
    }
    pub fn local_addr(&self) -> Result<UnixAddr, Error> { std__unix_name(self.h, false) }
    pub fn accept(&self) -> Result<(TaskUnixStream, UnixAddr), Error> {
        let mut from: Vec<i64> = Vec::new();
        let h = clack_std_sock_accept(self.h, &mut from);
        if h < 0 { Err(std__failed(h)) } else { Ok((TaskUnixStream { h: clack_std_sock_task(h, true) }, std__unix_name(h, true)?)) }
    }
    pub fn from_std(s: UnixListener) -> Result<TaskUnixListener, Error> { Ok(TaskUnixListener { h: clack_std_sock_task(clack_std_fd_keep(s.h), true) }) }
    pub fn into_std(self) -> Result<UnixListener, Error> { Ok(UnixListener { h: clack_std_sock_task(clack_std_fd_keep(self.h), false) }) }
}
impl Drop for TaskUnixListener { fn drop(&mut self) { clack_std_fd_drop(self.h); } }

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct UCred { uid: u32, gid: u32, pid: i32 }
//@name std::task::net::unix::UCred UCred
impl UCred {
    pub fn uid(&self) -> u32 { self.uid }
    pub fn gid(&self) -> u32 { self.gid }
    pub fn pid(&self) -> Option<i32> { if self.pid < 0 { None } else { Some(self.pid) } }
}

//@mod std::sync
struct Channel<T> { q: Mutex<Queue<T>>, filled: Condvar, emptied: Condvar }

//@mod std::sync::mpsc
pub struct Sender<T> { c: Arc<Channel<T>> }
//@name std::sync::mpsc::SyncSender Sender
pub struct Receiver<T> { c: Arc<Channel<T>>, active: bool }

pub struct SendError<T> { value: T }
impl<T> Display for SendError<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str("sending on a closed channel") } }
impl<T> Debug for SendError<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str("SendError { .. }") } }
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct RecvError;
impl Display for RecvError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str("receiving on a closed channel") } }
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum TryRecvError { Empty, Disconnected }
impl Display for TryRecvError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(match self { TryRecvError::Empty => "receiving on an empty channel", TryRecvError::Disconnected => "receiving on a closed channel" }) } }
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum RecvTimeoutError { Timeout, Disconnected }
impl Display for RecvTimeoutError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(match self { RecvTimeoutError::Timeout => "timed out waiting on channel", RecvTimeoutError::Disconnected => "channel is empty and sending half is closed" }) } }
pub enum TrySendError<T> { Full(T), Disconnected(T) }
impl<T> Display for TrySendError<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(match self { TrySendError::Full(_) => "sending on a full channel", TrySendError::Disconnected(_) => "sending on a closed channel" }) } }
impl<T> Debug for TrySendError<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(match self { TrySendError::Full(_) => "Full(..)", TrySendError::Disconnected(_) => "Disconnected(..)" }) } }

fn std__channel<T>(room: i64) -> (Sender<T>, Receiver<T>) {
    let c: Arc<Channel<T>> = Arc::new(Channel { q: Mutex::new(Queue { items: Vec::new(), head: 0, senders: 1, open: true, room: room, taken: 0, waiting: 0, handoff: false }), filled: Condvar::new(), emptied: Condvar::new() });
    (Sender { c: c.clone() }, Receiver { c: c, active: true })
}
pub fn mpsc__channel<T>() -> (Sender<T>, Receiver<T>) { std__channel(-1) }
pub fn mpsc__sync_channel<T>(room: usize) -> (Sender<T>, Receiver<T>) { std__channel(room as i64) }

impl<T> Queue<T> {
    fn len(&self) -> usize { self.items.len() - self.head }
    fn take(&mut self) -> T {
        let x = mem__replace(&mut self.items[self.head], None);
        self.head += 1;
        self.taken += 1;
        if self.head == self.items.len() { self.items.clear(); self.head = 0; }
        else if self.head > 1024 && self.head * 2 > self.items.len() {
            let mut left: Vec<Option<T>> = Vec::new();
            for i in self.head..self.items.len() { left.push(mem__replace(&mut self.items[i], None)); }
            self.items = left;
            self.head = 0;
        }
        x.unwrap()
    }
    fn full(&self) -> bool { self.room >= 0 && self.len() as i64 >= if self.room == 0 { 1 } else { self.room } }
}
impl<T> Sender<T> {
    pub fn send(&self, x: T) -> Result<(), SendError<T>> {
        let mut q = self.c.q.lock().unwrap_or_else(|e| e.into_inner());
        while q.open && q.full() { q = self.c.emptied.wait(q).unwrap_or_else(|e| e.into_inner()); }
        if !q.open { return Err(SendError { value: x }); }
        let mine = q.taken + q.len();
        q.items.push(Some(x));
        self.c.filled.notify_one();
        if q.room == 0 {
            q.handoff = true;
            while q.open && q.taken <= mine { q = self.c.emptied.wait(q).unwrap_or_else(|e| e.into_inner()); }  // it is handed over
            q.handoff = false;
            if q.taken <= mine {
                let back = mem__replace(&mut q.items[q.head], None);
                q.items.clear(); q.head = 0;
                return Err(SendError { value: back.unwrap() });
            }
        }
        Ok(())
    }
    pub fn try_send(&self, x: T) -> Result<(), TrySendError<T>> {
        let mut q = self.c.q.lock().unwrap_or_else(|e| e.into_inner());
        if !q.open { return Err(TrySendError::Disconnected(x)); }
        if q.full() || (q.room == 0 && q.waiting == 0) { return Err(TrySendError::Full(x)); }
        q.items.push(Some(x));
        self.c.filled.notify_one();
        Ok(())
    }
}
impl<T> Clone for Sender<T> { fn clone(&self) -> Sender<T> { let mut q = self.c.q.lock().unwrap_or_else(|e| e.into_inner()); q.senders += 1; Sender { c: self.c.clone() } } }
impl<T> Drop for Sender<T> { fn drop(&mut self) { let mut q = self.c.q.lock().unwrap_or_else(|e| e.into_inner()); q.senders -= 1; if q.senders == 0 { self.c.filled.notify_all(); } } }
impl<T> Receiver<T> {
    pub fn recv(&self) -> Result<T, RecvError> {
        let mut q = self.c.q.lock().unwrap_or_else(|e| e.into_inner());
        loop {
            if q.len() > 0 { let x = q.take(); self.c.emptied.notify_all(); return Ok(x); }
            if q.senders == 0 { return Err(RecvError); }
            q.waiting += 1;
            q = self.c.filled.wait(q).unwrap_or_else(|e| e.into_inner());
            q.waiting -= 1;
        }
    }
    pub fn try_recv(&self) -> Result<T, TryRecvError> {
        let mut q = self.c.q.lock().unwrap_or_else(|e| e.into_inner());
        if q.len() > 0 { let x = q.take(); self.c.emptied.notify_all(); return Ok(x); }
        if q.senders == 0 { Err(TryRecvError::Disconnected) } else { Err(TryRecvError::Empty) }
    }
    pub fn recv_timeout(&self, d: Duration) -> Result<T, RecvTimeoutError> {
        let end = std__moved(clack_std_time_now(1), d, false);
        let mut q = self.c.q.lock().unwrap_or_else(|e| e.into_inner());
        loop {
            if q.len() > 0 { let x = q.take(); self.c.emptied.notify_all(); return Ok(x); }
            if q.senders == 0 { return Err(RecvTimeoutError::Disconnected); }
            let left = match end { Some(at) => std__between(at, clack_std_time_now(1)), None => Duration::from_secs(86400) };
            if left.is_zero() { return Err(RecvTimeoutError::Timeout); }
            q.waiting += 1;
            let (g, _) = self.c.filled.wait_timeout(q, left).unwrap_or_else(|e| e.into_inner());
            q = g;
            q.waiting -= 1;
        }
    }
    pub fn iter(&self) -> Incomes<T> { Incomes { c: self.c.clone(), wait: true, owned: false } }
    pub fn try_iter(&self) -> Incomes<T> { Incomes { c: self.c.clone(), wait: false, owned: false } }
    pub fn into_iter(self) -> Incomes<T> { let mut me = self; me.active = false; Incomes { c: me.c.clone(), wait: true, owned: true } }
}
impl<T> Drop for Receiver<T> { fn drop(&mut self) { if self.active { let mut q = self.c.q.lock().unwrap_or_else(|e| e.into_inner()); q.open = false; if !q.handoff { q.items.clear(); q.head = 0; } self.c.emptied.notify_all(); } } }
pub struct Incomes<T> { c: Arc<Channel<T>>, wait: bool, owned: bool }
impl<T> Drop for Incomes<T> { fn drop(&mut self) { if self.owned { let mut q = self.c.q.lock().unwrap_or_else(|e| e.into_inner()); q.open = false; if !q.handoff { q.items.clear(); q.head = 0; } self.c.emptied.notify_all(); } } }
impl<T> Iterator for Incomes<T> {
    type Item = T;
    fn next(&mut self) -> Option<T> {
        let mut q = self.c.q.lock().unwrap_or_else(|e| e.into_inner());
        loop {
            if q.len() > 0 { let x = q.take(); self.c.emptied.notify_all(); return Some(x); }
            if q.senders == 0 || !self.wait { return None; }
            q.waiting += 1;
            q = self.c.filled.wait(q).unwrap_or_else(|e| e.into_inner());
            q.waiting -= 1;
        }
    }
}

//@mod std::sync
// Set once; whoever comes second waits for the first.
pub struct OnceLock<T> { v: Mutex<Vec<T>>, set: AtomicBool }
//@name std::cell::OnceCell OnceLock

impl<T> OnceLock<T> {
    pub fn new() -> OnceLock<T> { OnceLock { v: Mutex::new(Vec::new()), set: AtomicBool::new(false) } }
    pub fn get(&self) -> Option<&T> { if self.set.load(AtomicOrdering::Acquire) { Some(&self.v.v[0][0]) } else { None } }
    pub fn set(&self, x: T) -> Result<(), T> {
        let mut g = self.v.lock().unwrap_or_else(|e| e.into_inner());
        if g.len() > 0 { return Err(x); }
        g.push(x);
        self.set.store(true, AtomicOrdering::Release);
        Ok(())
    }
    pub fn get_or_init<F: FnMut() -> T>(&self, f: F) -> &T {
        if !self.set.load(AtomicOrdering::Acquire) {
            let mut g = self.v.lock().unwrap_or_else(|e| e.into_inner());
            if g.len() == 0 { g.push(f()); self.set.store(true, AtomicOrdering::Release); }
        }
        &self.v.v[0][0]
    }
}

// A closure that runs once in the whole program; whoever comes meanwhile waits for it.
pub struct Once { held: Mutex<bool>, set: AtomicBool }
impl Once {
    pub const fn new() -> Once { Once { held: Mutex::new(false), set: AtomicBool::new(false) } }
    pub fn is_completed(&self) -> bool { self.set.load(AtomicOrdering::Acquire) }
    pub fn call_once<F: FnOnce()>(&self, f: F) {
        if self.is_completed() { return; }
        let mut done = self.held.lock().unwrap();
        if !*done { f(); *done = true; self.set.store(true, AtomicOrdering::Release); }
    }
}
impl Debug for Once { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str("Once { .. }") } }

// Of a `static`: `LazyLock::new(f)` is written there as made__(f()), and the whole static is made when it is first asked for.
#[pointer]
pub struct LazyLock<T> { v: Vec<T> }
//@name std::cell::LazyCell LazyLock
impl<T> LazyLock<T> {
    fn made__(x: T) -> LazyLock<T> { LazyLock { v: vec![x] } }
    pub fn force(a: &LazyLock<T>) -> &T { &a.v[0] }
}

pub struct Barrier { n: usize, held: Mutex<usize>, round: AtomicUsize, all: Condvar }
pub struct BarrierWaitResult { last: bool }
impl BarrierWaitResult { pub fn is_leader(&self) -> bool { self.last } }
impl Barrier {
    pub fn new(n: usize) -> Barrier { Barrier { n: n, held: Mutex::new(0), round: AtomicUsize::new(0), all: Condvar::new() } }
    pub fn wait(&self) -> BarrierWaitResult {
        let mut held = self.held.lock().unwrap();
        *held += 1;
        if *held >= self.n { *held = 0; self.round.fetch_add(1, AtomicOrdering::SeqCst); self.all.notify_all(); return BarrierWaitResult { last: true }; }
        let round = self.round.load(AtomicOrdering::SeqCst);
        while self.round.load(AtomicOrdering::SeqCst) == round { held = self.all.wait(held).unwrap(); }
        BarrierWaitResult { last: false }
    }
}

//@mod std::cell
// What is in a cell changes through a `&`: a list of one, which every holder of the cell sees.
pub struct Cell<T> { v: Vec<T> }
impl<T> Cell<T> {
    pub fn new(x: T) -> Cell<T> { Cell { v: vec![x] } }
    pub fn from(x: T) -> Cell<T> { Cell::new(x) }
    pub fn replace(&self, x: T) -> T { let mut a = self.v.alias__(); let was = mem__replace(&mut a[0], x); a.forget__(); was }
    pub fn set(&self, x: T) { let mut a = self.v.alias__(); let was = mem__replace(&mut a[0], x); a.forget__(); }
    pub fn into_inner(self) -> T { let Cell { v } = self; let mut v = v; v.remove(0) }
    pub fn get_mut(&mut self) -> &mut T { &mut self.v[0] }
}
impl<T: Clone> Cell<T> {
    pub fn get(&self) -> T { self.v[0].clone() }
    pub fn update<F: FnMut(T) -> T>(&self, f: F) { self.set(f(self.get())); }
}
impl<T: Default> Cell<T> { pub fn take(&self) -> T { self.replace(Default::default()) } }
impl<T: Default> Default for Cell<T> { fn default() -> Cell<T> { Cell::new(Default::default()) } }
impl<T: Clone> Clone for Cell<T> { fn clone(&self) -> Cell<T> { Cell::new(self.v[0].clone()) } }
impl<T: PartialEq> PartialEq for Cell<T> { fn eq(&self, other: &Cell<T>) -> bool { self.v[0] == other.v[0] } }
impl<T: Debug> Debug for Cell<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.debug_struct("Cell").field("value", &self.v[0]).finish() } }

// `lent` holds one number: how many borrow() are out, or -1 while a borrow_mut() is.
pub struct RefCell<T> { v: Vec<T>, lent: Vec<i64> }
fn std__lend(lent: &Vec<i64>, by: i64) { let mut a = lent.alias__(); a[0] += by; a.forget__(); }
#[derive(Debug)]
pub struct BorrowError;
impl Display for BorrowError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str("already mutably borrowed") } }
#[derive(Debug)]
pub struct BorrowMutError;
impl Display for BorrowMutError { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str("already borrowed") } }
impl<T> RefCell<T> {
    pub fn new(x: T) -> RefCell<T> { RefCell { v: vec![x], lent: vec![0] } }
    pub fn from(x: T) -> RefCell<T> { RefCell::new(x) }
    pub fn borrow(&self) -> Ref<T> { if self.lent[0] < 0 { panic!("RefCell already mutably borrowed"); } std__lend(&self.lent, 1); Ref { v: self.v.alias__(), lent: self.lent.alias__() } }
    pub fn borrow_mut(&self) -> RefMut<T> { if self.lent[0] != 0 { panic!("RefCell already borrowed"); } std__lend(&self.lent, -1); RefMut { v: self.v.alias__(), lent: self.lent.alias__() } }
    pub fn try_borrow(&self) -> Result<Ref<T>, BorrowError> { if self.lent[0] < 0 { Err(BorrowError) } else { Ok(self.borrow()) } }
    pub fn try_borrow_mut(&self) -> Result<RefMut<T>, BorrowMutError> { if self.lent[0] != 0 { Err(BorrowMutError) } else { Ok(self.borrow_mut()) } }
    pub fn replace(&self, x: T) -> T { if self.lent[0] != 0 { panic!("RefCell already borrowed"); } let mut a = self.v.alias__(); let was = mem__replace(&mut a[0], x); a.forget__(); was }
    pub fn into_inner(self) -> T { let RefCell { v, .. } = self; let mut v = v; v.remove(0) }
    pub fn get_mut(&mut self) -> &mut T { &mut self.v[0] }
}
impl<T: Default> RefCell<T> { pub fn take(&self) -> T { self.replace(Default::default()) } }
impl<T: Default> Default for RefCell<T> { fn default() -> RefCell<T> { RefCell::new(Default::default()) } }
impl<T: Clone> Clone for RefCell<T> { fn clone(&self) -> RefCell<T> { RefCell::new(self.v[0].clone()) } }
impl<T: PartialEq> PartialEq for RefCell<T> { fn eq(&self, other: &RefCell<T>) -> bool { self.v[0] == other.v[0] } }
impl<T: Debug> Debug for RefCell<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { if self.lent[0] < 0 { f.write_str("RefCell { value: <borrowed> }") } else { f.debug_struct("RefCell").field("value", &self.v[0]).finish() } } }

pub fn thread__with<T, R>(x: &T, f: impl FnOnce(&T) -> R) -> R { f(x) }
pub fn thread__with_borrow<T, R>(x: &RefCell<T>, f: impl FnOnce(&T) -> R) -> R { let held = x.borrow(); f(&held.v[0]) }
pub fn thread__with_borrow_mut<T, R>(x: &RefCell<T>, f: impl FnOnce(&mut T) -> R) -> R { let mut held = x.borrow_mut(); f(&mut held.v[0]) }

#[pointer]
#[lent]
pub struct Ref<T> { v: Vec<T>, lent: Vec<i64> }
impl<T> Drop for Ref<T> { fn drop(&mut self) { std__lend(&self.lent, -1); self.v.forget__(); self.lent.forget__(); } }
impl<T: Display> Display for Ref<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { Display::fmt(&self.v[0], f) } }
impl<T: Debug> Debug for Ref<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&debug_like__(&self.v[0], &f.spec)) } }
#[pointer]
#[lent]
pub struct RefMut<T> { v: Vec<T>, lent: Vec<i64> }
impl<T> Drop for RefMut<T> { fn drop(&mut self) { std__lend(&self.lent, 1); self.v.forget__(); self.lent.forget__(); } }
impl<T: Display> Display for RefMut<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { Display::fmt(&self.v[0], f) } }
impl<T: Debug> Debug for RefMut<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&debug_like__(&self.v[0], &f.spec)) } }

//@mod std::sync::atomic
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum AtomicOrdering { Relaxed, Release, Acquire, AcqRel, SeqCst }
//@name std::sync::atomic::Ordering AtomicOrdering
pub fn atomic__fence(o: AtomicOrdering) { clack_std_atom_fence(); }

pub struct AtomicBool { a: i64 }
impl AtomicBool {
    pub fn new(x: bool) -> AtomicBool { AtomicBool { a: clack_std_atom_new((if x { 1 } else { 0 })) } }
    pub fn load(&self, o: AtomicOrdering) -> bool { clack_std_atom_do(self.a, 0, 0, 0) != 0 }
    pub fn store(&self, x: bool, o: AtomicOrdering) { clack_std_atom_do(self.a, 1, (if x { 1 } else { 0 }), 0); }
    pub fn swap(&self, x: bool, o: AtomicOrdering) -> bool { clack_std_atom_do(self.a, 2, (if x { 1 } else { 0 }), 0) != 0 }
    pub fn compare_exchange(&self, x: bool, y: bool, o: AtomicOrdering, p: AtomicOrdering) -> Result<bool, bool> { let mut ok = false; let was = clack_std_atom_swap_if(self.a, (if x { 1 } else { 0 }), (if y { 1 } else { 0 }), &mut ok) != 0; if ok { Ok(was) } else { Err(was) } }
    pub fn compare_exchange_weak(&self, x: bool, y: bool, o: AtomicOrdering, p: AtomicOrdering) -> Result<bool, bool> { self.compare_exchange(x, y, o, p) }
    pub fn into_inner(self) -> bool { self.load(AtomicOrdering::SeqCst) }
    pub fn fetch_and(&self, x: bool, o: AtomicOrdering) -> bool { clack_std_atom_do(self.a, 5, (if x { 1 } else { 0 }), 8) != 0 }
    pub fn fetch_or(&self, x: bool, o: AtomicOrdering) -> bool { clack_std_atom_do(self.a, 6, (if x { 1 } else { 0 }), 8) != 0 }
    pub fn fetch_xor(&self, x: bool, o: AtomicOrdering) -> bool { clack_std_atom_do(self.a, 7, (if x { 1 } else { 0 }), 8) != 0 }
}
impl Drop for AtomicBool { fn drop(&mut self) { clack_std_atom_drop(self.a); } }
impl Default for AtomicBool { fn default() -> AtomicBool { AtomicBool::new(false) } }
impl Debug for AtomicBool { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.load(AtomicOrdering::SeqCst).to_string()) } }

pub struct AtomicI64 { a: i64 }
impl AtomicI64 {
    pub fn new(x: i64) -> AtomicI64 { AtomicI64 { a: clack_std_atom_new((x as i64)) } }
    pub fn load(&self, o: AtomicOrdering) -> i64 { clack_std_atom_do(self.a, 0, 0, 0) as i64 }
    pub fn store(&self, x: i64, o: AtomicOrdering) { clack_std_atom_do(self.a, 1, (x as i64), 0); }
    pub fn swap(&self, x: i64, o: AtomicOrdering) -> i64 { clack_std_atom_do(self.a, 2, (x as i64), 0) as i64 }
    pub fn compare_exchange(&self, x: i64, y: i64, o: AtomicOrdering, p: AtomicOrdering) -> Result<i64, i64> { let mut ok = false; let was = clack_std_atom_swap_if(self.a, (x as i64), (y as i64), &mut ok) as i64; if ok { Ok(was) } else { Err(was) } }
    pub fn compare_exchange_weak(&self, x: i64, y: i64, o: AtomicOrdering, p: AtomicOrdering) -> Result<i64, i64> { self.compare_exchange(x, y, o, p) }
    pub fn into_inner(self) -> i64 { self.load(AtomicOrdering::SeqCst) }
    pub fn fetch_and(&self, x: i64, o: AtomicOrdering) -> i64 { clack_std_atom_do(self.a, 5, (x as i64), 64) as i64 }
    pub fn fetch_or(&self, x: i64, o: AtomicOrdering) -> i64 { clack_std_atom_do(self.a, 6, (x as i64), 64) as i64 }
    pub fn fetch_xor(&self, x: i64, o: AtomicOrdering) -> i64 { clack_std_atom_do(self.a, 7, (x as i64), 64) as i64 }
    pub fn fetch_add(&self, x: i64, o: AtomicOrdering) -> i64 { clack_std_atom_do(self.a, 3, (x as i64), 64) as i64 }
    pub fn fetch_sub(&self, x: i64, o: AtomicOrdering) -> i64 { clack_std_atom_do(self.a, 4, (x as i64), 64) as i64 }
    pub fn fetch_max(&self, x: i64, o: AtomicOrdering) -> i64 { clack_std_atom_do(self.a, 8, (x as i64), 64) as i64 }
    pub fn fetch_min(&self, x: i64, o: AtomicOrdering) -> i64 { clack_std_atom_do(self.a, 9, (x as i64), 64) as i64 }
    pub fn fetch_update<F: FnMut(i64) -> Option<i64>>(&self, o: AtomicOrdering, p: AtomicOrdering, f: F) -> Result<i64, i64> {
        loop { let was = self.load(p); match f(was) { Some(n) => { if self.compare_exchange(was, n, o, p).is_ok() { return Ok(was); } } None => { return Err(was); } } }
    }
}
impl Drop for AtomicI64 { fn drop(&mut self) { clack_std_atom_drop(self.a); } }
impl Default for AtomicI64 { fn default() -> AtomicI64 { AtomicI64::new(0) } }
impl Debug for AtomicI64 { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.load(AtomicOrdering::SeqCst).to_string()) } }

pub struct AtomicU64 { a: i64 }
impl AtomicU64 {
    pub fn new(x: u64) -> AtomicU64 { AtomicU64 { a: clack_std_atom_new((x as i64)) } }
    pub fn load(&self, o: AtomicOrdering) -> u64 { clack_std_atom_do(self.a, 0, 0, 0) as u64 }
    pub fn store(&self, x: u64, o: AtomicOrdering) { clack_std_atom_do(self.a, 1, (x as i64), 0); }
    pub fn swap(&self, x: u64, o: AtomicOrdering) -> u64 { clack_std_atom_do(self.a, 2, (x as i64), 0) as u64 }
    pub fn compare_exchange(&self, x: u64, y: u64, o: AtomicOrdering, p: AtomicOrdering) -> Result<u64, u64> { let mut ok = false; let was = clack_std_atom_swap_if(self.a, (x as i64), (y as i64), &mut ok) as u64; if ok { Ok(was) } else { Err(was) } }
    pub fn compare_exchange_weak(&self, x: u64, y: u64, o: AtomicOrdering, p: AtomicOrdering) -> Result<u64, u64> { self.compare_exchange(x, y, o, p) }
    pub fn into_inner(self) -> u64 { self.load(AtomicOrdering::SeqCst) }
    pub fn fetch_and(&self, x: u64, o: AtomicOrdering) -> u64 { clack_std_atom_do(self.a, 5, (x as i64), 64) as u64 }
    pub fn fetch_or(&self, x: u64, o: AtomicOrdering) -> u64 { clack_std_atom_do(self.a, 6, (x as i64), 64) as u64 }
    pub fn fetch_xor(&self, x: u64, o: AtomicOrdering) -> u64 { clack_std_atom_do(self.a, 7, (x as i64), 64) as u64 }
    pub fn fetch_add(&self, x: u64, o: AtomicOrdering) -> u64 { clack_std_atom_do(self.a, 3, (x as i64), 64) as u64 }
    pub fn fetch_sub(&self, x: u64, o: AtomicOrdering) -> u64 { clack_std_atom_do(self.a, 4, (x as i64), 64) as u64 }
    pub fn fetch_max(&self, x: u64, o: AtomicOrdering) -> u64 { clack_std_atom_do(self.a, 10, (x as i64), 64) as u64 }
    pub fn fetch_min(&self, x: u64, o: AtomicOrdering) -> u64 { clack_std_atom_do(self.a, 11, (x as i64), 64) as u64 }
    pub fn fetch_update<F: FnMut(u64) -> Option<u64>>(&self, o: AtomicOrdering, p: AtomicOrdering, f: F) -> Result<u64, u64> {
        loop { let was = self.load(p); match f(was) { Some(n) => { if self.compare_exchange(was, n, o, p).is_ok() { return Ok(was); } } None => { return Err(was); } } }
    }
}
impl Drop for AtomicU64 { fn drop(&mut self) { clack_std_atom_drop(self.a); } }
impl Default for AtomicU64 { fn default() -> AtomicU64 { AtomicU64::new(0) } }
impl Debug for AtomicU64 { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.load(AtomicOrdering::SeqCst).to_string()) } }

pub struct AtomicUsize { a: i64 }
impl AtomicUsize {
    pub fn new(x: usize) -> AtomicUsize { AtomicUsize { a: clack_std_atom_new((x as i64)) } }
    pub fn load(&self, o: AtomicOrdering) -> usize { clack_std_atom_do(self.a, 0, 0, 0) as usize }
    pub fn store(&self, x: usize, o: AtomicOrdering) { clack_std_atom_do(self.a, 1, (x as i64), 0); }
    pub fn swap(&self, x: usize, o: AtomicOrdering) -> usize { clack_std_atom_do(self.a, 2, (x as i64), 0) as usize }
    pub fn compare_exchange(&self, x: usize, y: usize, o: AtomicOrdering, p: AtomicOrdering) -> Result<usize, usize> { let mut ok = false; let was = clack_std_atom_swap_if(self.a, (x as i64), (y as i64), &mut ok) as usize; if ok { Ok(was) } else { Err(was) } }
    pub fn compare_exchange_weak(&self, x: usize, y: usize, o: AtomicOrdering, p: AtomicOrdering) -> Result<usize, usize> { self.compare_exchange(x, y, o, p) }
    pub fn into_inner(self) -> usize { self.load(AtomicOrdering::SeqCst) }
    pub fn fetch_and(&self, x: usize, o: AtomicOrdering) -> usize { clack_std_atom_do(self.a, 5, (x as i64), 64) as usize }
    pub fn fetch_or(&self, x: usize, o: AtomicOrdering) -> usize { clack_std_atom_do(self.a, 6, (x as i64), 64) as usize }
    pub fn fetch_xor(&self, x: usize, o: AtomicOrdering) -> usize { clack_std_atom_do(self.a, 7, (x as i64), 64) as usize }
    pub fn fetch_add(&self, x: usize, o: AtomicOrdering) -> usize { clack_std_atom_do(self.a, 3, (x as i64), 64) as usize }
    pub fn fetch_sub(&self, x: usize, o: AtomicOrdering) -> usize { clack_std_atom_do(self.a, 4, (x as i64), 64) as usize }
    pub fn fetch_max(&self, x: usize, o: AtomicOrdering) -> usize { clack_std_atom_do(self.a, 10, (x as i64), 64) as usize }
    pub fn fetch_min(&self, x: usize, o: AtomicOrdering) -> usize { clack_std_atom_do(self.a, 11, (x as i64), 64) as usize }
    pub fn fetch_update<F: FnMut(usize) -> Option<usize>>(&self, o: AtomicOrdering, p: AtomicOrdering, f: F) -> Result<usize, usize> {
        loop { let was = self.load(p); match f(was) { Some(n) => { if self.compare_exchange(was, n, o, p).is_ok() { return Ok(was); } } None => { return Err(was); } } }
    }
}
impl Drop for AtomicUsize { fn drop(&mut self) { clack_std_atom_drop(self.a); } }
impl Default for AtomicUsize { fn default() -> AtomicUsize { AtomicUsize::new(0) } }
impl Debug for AtomicUsize { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.load(AtomicOrdering::SeqCst).to_string()) } }

pub struct AtomicIsize { a: i64 }
impl AtomicIsize {
    pub fn new(x: isize) -> AtomicIsize { AtomicIsize { a: clack_std_atom_new((x as i64)) } }
    pub fn load(&self, o: AtomicOrdering) -> isize { clack_std_atom_do(self.a, 0, 0, 0) as isize }
    pub fn store(&self, x: isize, o: AtomicOrdering) { clack_std_atom_do(self.a, 1, (x as i64), 0); }
    pub fn swap(&self, x: isize, o: AtomicOrdering) -> isize { clack_std_atom_do(self.a, 2, (x as i64), 0) as isize }
    pub fn compare_exchange(&self, x: isize, y: isize, o: AtomicOrdering, p: AtomicOrdering) -> Result<isize, isize> { let mut ok = false; let was = clack_std_atom_swap_if(self.a, (x as i64), (y as i64), &mut ok) as isize; if ok { Ok(was) } else { Err(was) } }
    pub fn compare_exchange_weak(&self, x: isize, y: isize, o: AtomicOrdering, p: AtomicOrdering) -> Result<isize, isize> { self.compare_exchange(x, y, o, p) }
    pub fn into_inner(self) -> isize { self.load(AtomicOrdering::SeqCst) }
    pub fn fetch_and(&self, x: isize, o: AtomicOrdering) -> isize { clack_std_atom_do(self.a, 5, (x as i64), 64) as isize }
    pub fn fetch_or(&self, x: isize, o: AtomicOrdering) -> isize { clack_std_atom_do(self.a, 6, (x as i64), 64) as isize }
    pub fn fetch_xor(&self, x: isize, o: AtomicOrdering) -> isize { clack_std_atom_do(self.a, 7, (x as i64), 64) as isize }
    pub fn fetch_add(&self, x: isize, o: AtomicOrdering) -> isize { clack_std_atom_do(self.a, 3, (x as i64), 64) as isize }
    pub fn fetch_sub(&self, x: isize, o: AtomicOrdering) -> isize { clack_std_atom_do(self.a, 4, (x as i64), 64) as isize }
    pub fn fetch_max(&self, x: isize, o: AtomicOrdering) -> isize { clack_std_atom_do(self.a, 8, (x as i64), 64) as isize }
    pub fn fetch_min(&self, x: isize, o: AtomicOrdering) -> isize { clack_std_atom_do(self.a, 9, (x as i64), 64) as isize }
    pub fn fetch_update<F: FnMut(isize) -> Option<isize>>(&self, o: AtomicOrdering, p: AtomicOrdering, f: F) -> Result<isize, isize> {
        loop { let was = self.load(p); match f(was) { Some(n) => { if self.compare_exchange(was, n, o, p).is_ok() { return Ok(was); } } None => { return Err(was); } } }
    }
}
impl Drop for AtomicIsize { fn drop(&mut self) { clack_std_atom_drop(self.a); } }
impl Default for AtomicIsize { fn default() -> AtomicIsize { AtomicIsize::new(0) } }
impl Debug for AtomicIsize { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.load(AtomicOrdering::SeqCst).to_string()) } }

pub struct AtomicI32 { a: i64 }
impl AtomicI32 {
    pub fn new(x: i32) -> AtomicI32 { AtomicI32 { a: clack_std_atom_new((x as i64)) } }
    pub fn load(&self, o: AtomicOrdering) -> i32 { clack_std_atom_do(self.a, 0, 0, 0) as i32 }
    pub fn store(&self, x: i32, o: AtomicOrdering) { clack_std_atom_do(self.a, 1, (x as i64), 0); }
    pub fn swap(&self, x: i32, o: AtomicOrdering) -> i32 { clack_std_atom_do(self.a, 2, (x as i64), 0) as i32 }
    pub fn compare_exchange(&self, x: i32, y: i32, o: AtomicOrdering, p: AtomicOrdering) -> Result<i32, i32> { let mut ok = false; let was = clack_std_atom_swap_if(self.a, (x as i64), (y as i64), &mut ok) as i32; if ok { Ok(was) } else { Err(was) } }
    pub fn compare_exchange_weak(&self, x: i32, y: i32, o: AtomicOrdering, p: AtomicOrdering) -> Result<i32, i32> { self.compare_exchange(x, y, o, p) }
    pub fn into_inner(self) -> i32 { self.load(AtomicOrdering::SeqCst) }
    pub fn fetch_and(&self, x: i32, o: AtomicOrdering) -> i32 { clack_std_atom_do(self.a, 5, (x as i64), -32) as i32 }
    pub fn fetch_or(&self, x: i32, o: AtomicOrdering) -> i32 { clack_std_atom_do(self.a, 6, (x as i64), -32) as i32 }
    pub fn fetch_xor(&self, x: i32, o: AtomicOrdering) -> i32 { clack_std_atom_do(self.a, 7, (x as i64), -32) as i32 }
    pub fn fetch_add(&self, x: i32, o: AtomicOrdering) -> i32 { clack_std_atom_do(self.a, 3, (x as i64), -32) as i32 }
    pub fn fetch_sub(&self, x: i32, o: AtomicOrdering) -> i32 { clack_std_atom_do(self.a, 4, (x as i64), -32) as i32 }
    pub fn fetch_max(&self, x: i32, o: AtomicOrdering) -> i32 { clack_std_atom_do(self.a, 8, (x as i64), -32) as i32 }
    pub fn fetch_min(&self, x: i32, o: AtomicOrdering) -> i32 { clack_std_atom_do(self.a, 9, (x as i64), -32) as i32 }
    pub fn fetch_update<F: FnMut(i32) -> Option<i32>>(&self, o: AtomicOrdering, p: AtomicOrdering, f: F) -> Result<i32, i32> {
        loop { let was = self.load(p); match f(was) { Some(n) => { if self.compare_exchange(was, n, o, p).is_ok() { return Ok(was); } } None => { return Err(was); } } }
    }
}
impl Drop for AtomicI32 { fn drop(&mut self) { clack_std_atom_drop(self.a); } }
impl Default for AtomicI32 { fn default() -> AtomicI32 { AtomicI32::new(0) } }
impl Debug for AtomicI32 { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.load(AtomicOrdering::SeqCst).to_string()) } }

pub struct AtomicU32 { a: i64 }
impl AtomicU32 {
    pub fn new(x: u32) -> AtomicU32 { AtomicU32 { a: clack_std_atom_new((x as i64)) } }
    pub fn load(&self, o: AtomicOrdering) -> u32 { clack_std_atom_do(self.a, 0, 0, 0) as u32 }
    pub fn store(&self, x: u32, o: AtomicOrdering) { clack_std_atom_do(self.a, 1, (x as i64), 0); }
    pub fn swap(&self, x: u32, o: AtomicOrdering) -> u32 { clack_std_atom_do(self.a, 2, (x as i64), 0) as u32 }
    pub fn compare_exchange(&self, x: u32, y: u32, o: AtomicOrdering, p: AtomicOrdering) -> Result<u32, u32> { let mut ok = false; let was = clack_std_atom_swap_if(self.a, (x as i64), (y as i64), &mut ok) as u32; if ok { Ok(was) } else { Err(was) } }
    pub fn compare_exchange_weak(&self, x: u32, y: u32, o: AtomicOrdering, p: AtomicOrdering) -> Result<u32, u32> { self.compare_exchange(x, y, o, p) }
    pub fn into_inner(self) -> u32 { self.load(AtomicOrdering::SeqCst) }
    pub fn fetch_and(&self, x: u32, o: AtomicOrdering) -> u32 { clack_std_atom_do(self.a, 5, (x as i64), 32) as u32 }
    pub fn fetch_or(&self, x: u32, o: AtomicOrdering) -> u32 { clack_std_atom_do(self.a, 6, (x as i64), 32) as u32 }
    pub fn fetch_xor(&self, x: u32, o: AtomicOrdering) -> u32 { clack_std_atom_do(self.a, 7, (x as i64), 32) as u32 }
    pub fn fetch_add(&self, x: u32, o: AtomicOrdering) -> u32 { clack_std_atom_do(self.a, 3, (x as i64), 32) as u32 }
    pub fn fetch_sub(&self, x: u32, o: AtomicOrdering) -> u32 { clack_std_atom_do(self.a, 4, (x as i64), 32) as u32 }
    pub fn fetch_max(&self, x: u32, o: AtomicOrdering) -> u32 { clack_std_atom_do(self.a, 10, (x as i64), 32) as u32 }
    pub fn fetch_min(&self, x: u32, o: AtomicOrdering) -> u32 { clack_std_atom_do(self.a, 11, (x as i64), 32) as u32 }
    pub fn fetch_update<F: FnMut(u32) -> Option<u32>>(&self, o: AtomicOrdering, p: AtomicOrdering, f: F) -> Result<u32, u32> {
        loop { let was = self.load(p); match f(was) { Some(n) => { if self.compare_exchange(was, n, o, p).is_ok() { return Ok(was); } } None => { return Err(was); } } }
    }
}
impl Drop for AtomicU32 { fn drop(&mut self) { clack_std_atom_drop(self.a); } }
impl Default for AtomicU32 { fn default() -> AtomicU32 { AtomicU32::new(0) } }
impl Debug for AtomicU32 { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.load(AtomicOrdering::SeqCst).to_string()) } }

pub struct AtomicU16 { a: i64 }
impl AtomicU16 {
    pub fn new(x: u16) -> AtomicU16 { AtomicU16 { a: clack_std_atom_new((x as i64)) } }
    pub fn load(&self, o: AtomicOrdering) -> u16 { clack_std_atom_do(self.a, 0, 0, 0) as u16 }
    pub fn store(&self, x: u16, o: AtomicOrdering) { clack_std_atom_do(self.a, 1, (x as i64), 0); }
    pub fn swap(&self, x: u16, o: AtomicOrdering) -> u16 { clack_std_atom_do(self.a, 2, (x as i64), 0) as u16 }
    pub fn compare_exchange(&self, x: u16, y: u16, o: AtomicOrdering, p: AtomicOrdering) -> Result<u16, u16> { let mut ok = false; let was = clack_std_atom_swap_if(self.a, (x as i64), (y as i64), &mut ok) as u16; if ok { Ok(was) } else { Err(was) } }
    pub fn compare_exchange_weak(&self, x: u16, y: u16, o: AtomicOrdering, p: AtomicOrdering) -> Result<u16, u16> { self.compare_exchange(x, y, o, p) }
    pub fn into_inner(self) -> u16 { self.load(AtomicOrdering::SeqCst) }
    pub fn fetch_and(&self, x: u16, o: AtomicOrdering) -> u16 { clack_std_atom_do(self.a, 5, (x as i64), 16) as u16 }
    pub fn fetch_or(&self, x: u16, o: AtomicOrdering) -> u16 { clack_std_atom_do(self.a, 6, (x as i64), 16) as u16 }
    pub fn fetch_xor(&self, x: u16, o: AtomicOrdering) -> u16 { clack_std_atom_do(self.a, 7, (x as i64), 16) as u16 }
    pub fn fetch_add(&self, x: u16, o: AtomicOrdering) -> u16 { clack_std_atom_do(self.a, 3, (x as i64), 16) as u16 }
    pub fn fetch_sub(&self, x: u16, o: AtomicOrdering) -> u16 { clack_std_atom_do(self.a, 4, (x as i64), 16) as u16 }
    pub fn fetch_max(&self, x: u16, o: AtomicOrdering) -> u16 { clack_std_atom_do(self.a, 10, (x as i64), 16) as u16 }
    pub fn fetch_min(&self, x: u16, o: AtomicOrdering) -> u16 { clack_std_atom_do(self.a, 11, (x as i64), 16) as u16 }
    pub fn fetch_update<F: FnMut(u16) -> Option<u16>>(&self, o: AtomicOrdering, p: AtomicOrdering, f: F) -> Result<u16, u16> {
        loop { let was = self.load(p); match f(was) { Some(n) => { if self.compare_exchange(was, n, o, p).is_ok() { return Ok(was); } } None => { return Err(was); } } }
    }
}
impl Drop for AtomicU16 { fn drop(&mut self) { clack_std_atom_drop(self.a); } }
impl Default for AtomicU16 { fn default() -> AtomicU16 { AtomicU16::new(0) } }
impl Debug for AtomicU16 { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.load(AtomicOrdering::SeqCst).to_string()) } }

pub struct AtomicU8 { a: i64 }
impl AtomicU8 {
    pub fn new(x: u8) -> AtomicU8 { AtomicU8 { a: clack_std_atom_new((x as i64)) } }
    pub fn load(&self, o: AtomicOrdering) -> u8 { clack_std_atom_do(self.a, 0, 0, 0) as u8 }
    pub fn store(&self, x: u8, o: AtomicOrdering) { clack_std_atom_do(self.a, 1, (x as i64), 0); }
    pub fn swap(&self, x: u8, o: AtomicOrdering) -> u8 { clack_std_atom_do(self.a, 2, (x as i64), 0) as u8 }
    pub fn compare_exchange(&self, x: u8, y: u8, o: AtomicOrdering, p: AtomicOrdering) -> Result<u8, u8> { let mut ok = false; let was = clack_std_atom_swap_if(self.a, (x as i64), (y as i64), &mut ok) as u8; if ok { Ok(was) } else { Err(was) } }
    pub fn compare_exchange_weak(&self, x: u8, y: u8, o: AtomicOrdering, p: AtomicOrdering) -> Result<u8, u8> { self.compare_exchange(x, y, o, p) }
    pub fn into_inner(self) -> u8 { self.load(AtomicOrdering::SeqCst) }
    pub fn fetch_and(&self, x: u8, o: AtomicOrdering) -> u8 { clack_std_atom_do(self.a, 5, (x as i64), 8) as u8 }
    pub fn fetch_or(&self, x: u8, o: AtomicOrdering) -> u8 { clack_std_atom_do(self.a, 6, (x as i64), 8) as u8 }
    pub fn fetch_xor(&self, x: u8, o: AtomicOrdering) -> u8 { clack_std_atom_do(self.a, 7, (x as i64), 8) as u8 }
    pub fn fetch_add(&self, x: u8, o: AtomicOrdering) -> u8 { clack_std_atom_do(self.a, 3, (x as i64), 8) as u8 }
    pub fn fetch_sub(&self, x: u8, o: AtomicOrdering) -> u8 { clack_std_atom_do(self.a, 4, (x as i64), 8) as u8 }
    pub fn fetch_max(&self, x: u8, o: AtomicOrdering) -> u8 { clack_std_atom_do(self.a, 10, (x as i64), 8) as u8 }
    pub fn fetch_min(&self, x: u8, o: AtomicOrdering) -> u8 { clack_std_atom_do(self.a, 11, (x as i64), 8) as u8 }
    pub fn fetch_update<F: FnMut(u8) -> Option<u8>>(&self, o: AtomicOrdering, p: AtomicOrdering, f: F) -> Result<u8, u8> {
        loop { let was = self.load(p); match f(was) { Some(n) => { if self.compare_exchange(was, n, o, p).is_ok() { return Ok(was); } } None => { return Err(was); } } }
    }
}
impl Drop for AtomicU8 { fn drop(&mut self) { clack_std_atom_drop(self.a); } }
impl Default for AtomicU8 { fn default() -> AtomicU8 { AtomicU8::new(0) } }
impl Debug for AtomicU8 { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.load(AtomicOrdering::SeqCst).to_string()) } }

//@mod std::string
pub struct FromUtf8Error { bytes: Vec<u8>, at: usize }
impl FromUtf8Error {
    pub fn into_bytes(self) -> Vec<u8> { self.bytes }
    pub fn as_bytes(&self) -> &[u8] { &self.bytes }
    pub fn utf8_error(&self) -> Utf8Error { Utf8Error { at: self.at, more: clack_std_pure_utf8_more(&self.bytes, self.at) } }
}
impl Display for FromUtf8Error { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.utf8_error().show__()) } }
impl Debug for FromUtf8Error { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&format!("FromUtf8Error {{ bytes: {:?}, error: {} }}", self.bytes, self.utf8_error().debug__())) } }
impl Error for FromUtf8Error {}
pub fn string__from_utf8(mut b: Vec<u8>) -> Result<String, FromUtf8Error> { let at = clack_std_pure_utf8_to(&b); if at == b.len() { Ok(clack_std_pure_text_of(&mut b)) } else { Err(FromUtf8Error { bytes: b, at: at }) } }
pub struct FromUtf16Error { odd: bool }
impl Display for FromUtf16Error { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str("invalid utf-16: lone surrogate found") } }
impl Debug for FromUtf16Error { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str("FromUtf16Error(())") } }
impl Error for FromUtf16Error {}
// The character at `i` and how many numbers it takes; none where half of a pair stands alone.
fn string__utf16_at(b: &[u16], i: usize) -> (Option<char>, usize) {
    let n = b[i] as u32;
    if n < 55296 || n > 57343 { return (char::from_u32(n), 1); }
    if n > 56319 || i + 1 >= b.len() { return (None, 1); }
    let m = b[i + 1] as u32;
    if m < 56320 || m > 57343 { return (None, 1); }
    (char::from_u32(65536 + ((n - 55296) << 10) + (m - 56320)), 2)
}
pub fn string__from_utf16(b: &[u16]) -> Result<String, FromUtf16Error> { let mut s = String::new(); let mut i = 0; while i < b.len() { let (c, n) = string__utf16_at(b, i); match c { Some(c) => { s.push(c); } None => { return Err(FromUtf16Error { odd: true }); } } i += n; } Ok(s) }
pub fn string__from_utf16_lossy(b: &[u16]) -> String { let mut s = String::new(); let mut i = 0; while i < b.len() { let (c, n) = string__utf16_at(b, i); match c { Some(c) => { s.push(c); } None => { s.push_str("\u{FFFD}"); } } i += n; } s }
pub fn string__from_utf8_lossy(b: &[u8]) -> String { clack_std_pure_utf8_lossy(&clack_std_pure_text(b)) }

//@mod std::str
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct Utf8Error { at: usize, more: i64 }
impl Utf8Error {
    pub fn valid_up_to(&self) -> usize { self.at }
    pub fn error_len(&self) -> Option<usize> { if self.more == 0 { None } else { Some(self.more as usize) } }
    fn show__(&self) -> String {
        if self.more == 0 { format!("incomplete utf-8 byte sequence from index {}", self.at) } else { format!("invalid utf-8 sequence of {} bytes from index {}", self.more, self.at) }
    }
    fn debug__(&self) -> String { format!("Utf8Error {{ valid_up_to: {}, error_len: {:?} }}", self.at, self.error_len()) }
}
impl Display for Utf8Error { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.show__()) } }
impl Debug for Utf8Error { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&self.debug__()) } }
impl Error for Utf8Error {}
pub fn str__from_utf8(b: &[u8]) -> Result<String, Utf8Error> { let at = clack_std_pure_utf8_to(b); if at == b.len() { Ok(clack_std_pure_text(b)) } else { Err(Utf8Error { at: at, more: clack_std_pure_utf8_more(b, at) }) } }

//@mod std::mem
//@mod std::hint
pub fn hint__black_box<T>(x: T) -> T { x }
pub fn hint__spin_loop() { clack_std_thread_yield(); }
//@mod std::mem
pub fn mem__swap<T>(a: &mut T, b: &mut T) { swap__(a, b); }
pub fn mem__replace<T>(a: &mut T, b: T) -> T { let mut x = b; swap__(a, &mut x); x }
pub fn mem__take<T: Default>(a: &mut T) -> T { let mut x: T = Default::default(); swap__(a, &mut x); x }
pub fn mem__drop<T>(x: T) {}
pub fn mem__forget<T>(x: T) { let mut kept: Vec<T> = Vec::new(); kept.push(x); kept.forget__(); }
pub fn mem__zeroed<T>() -> T { zeroed__::<T>() }
// Zeros until something is written, so that nothing is read that was there before. A type that zeros are no value of is refused.
pub struct MaybeUninit<T> { pub v__: T }
impl<T> MaybeUninit<T> {
    pub fn new(x: T) -> MaybeUninit<T> { MaybeUninit { v__: x } }
    pub fn uninit() -> MaybeUninit<T> { MaybeUninit { v__: zeroed__::<T>() } }
    pub fn zeroed() -> MaybeUninit<T> { MaybeUninit { v__: zeroed__::<T>() } }
    pub fn write(&mut self, x: T) -> &mut T { self.v__ = x; &mut self.v__ }
    pub fn assume_init(self) -> T { self.v__ }
    pub fn assume_init_ref(&self) -> &T { &self.v__ }
    pub fn assume_init_mut(&mut self) -> &mut T { &mut self.v__ }
}
pub fn mem__size_of<T>() -> usize { size_of__::<T>() }
pub fn mem__size_of_val<T>(x: &T) -> usize { size_of_val__(x) }

//@mod std::ptr
pub fn ptr__eq<T>(a: &T, b: &T) -> bool { address__(a) == address__(b) }
// What `*p` of a raw pointer becomes (compiler/pointers.h). The address went through clack_std_ptr_at.
pub fn ptr__load__<T>(at: usize) -> T { load__::<T>(at) }
pub fn ptr__store__<T>(at: usize, x: T) { store__::<T>(at, x); }

//@mod std::cmp
pub fn cmp__max<T: Ord>(a: T, b: T) -> T { match Ord::cmp(&a, &b) { Ordering::Greater => a, _ => b } }
pub fn cmp__min<T: Ord>(a: T, b: T) -> T { match Ord::cmp(&a, &b) { Ordering::Greater => b, _ => a } }
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Reverse<T>(pub T);
impl<T: Ord> PartialOrd for Reverse<T> { fn partial_cmp(&self, other: &Reverse<T>) -> Option<Ordering> { Some(Ord::cmp(&other.0, &self.0)) } }
impl<T: Ord> Ord for Reverse<T> { fn cmp(&self, other: &Reverse<T>) -> Ordering { Ord::cmp(&other.0, &self.0) } }

//@mod std::hash
// What can be a key. `derive(Hash)` writes this for a type of the program (generic.c).
// `hash_of__` is for the maps here: quick, and another one each time the program runs. `hash` gives a Hasher byte for byte what Rust gives it.
trait Hashed {
    fn hash_of__(&self) -> u64 { let mut h = DefaultHasher::new(); h.a ^= clack_std_pure_hash_num(1); h.c ^= clack_std_pure_hash_num(2); self.hash(&mut h); h.finish() }
    fn hash<H: Hasher>(&self, to: &mut H);
}
impl<N: Num__> Hashed for N { fn hash_of__(&self) -> u64 { clack_std_pure_hash_num(*self as u64) } fn hash<H: Hasher>(&self, to: &mut H) { match size_of__::<N>() { 1 => to.write_u8(*self as u8), 2 => to.write_u16(*self as u16), 4 => to.write_u32(*self as u32), 16 => to.write_u128(*self as u128), _ => to.write_u64(*self as u64) } } }
impl Hashed for bool { fn hash_of__(&self) -> u64 { if *self { 0x9e3779b97f4a7c15 } else { 1 } } fn hash<H: Hasher>(&self, to: &mut H) { to.write_u8(if *self { 1 } else { 0 }); } }
impl Hashed for String { fn hash_of__(&self) -> u64 { clack_std_pure_hash(self) } fn hash<H: Hasher>(&self, to: &mut H) { to.write(self.as_bytes()); to.write_u8(255); } }
impl Hashed for Path { fn hash_of__(&self) -> u64 { clack_std_pure_path_hash(self.text__()) } fn hash<H: Hasher>(&self, to: &mut H) { path_hash__(self.text__().as_bytes(), to); } }
impl Hashed for OsStr { fn hash_of__(&self) -> u64 { clack_std_pure_hash(self.text__()) } fn hash<H: Hasher>(&self, to: &mut H) { to.write_usize(self.text__().len()); to.write(self.text__().as_bytes()); } }
impl<T: Hashed> Hashed for Vec<T> { fn hash_of__(&self) -> u64 { let mut h = 3; for x in self { h = std__mix(h, x.hash_of__()); } h } fn hash<H: Hasher>(&self, to: &mut H) { to.write_usize(self.len()); for x in self { x.hash(to); } } }
impl<T: Hashed> Hashed for Option<T> { fn hash_of__(&self) -> u64 { match self { Some(x) => std__mix(5, x.hash_of__()), None => 7 } } fn hash<H: Hasher>(&self, to: &mut H) { match self { Some(x) => { to.write_u64(1); x.hash(to); } None => { to.write_u64(0); } } } }
impl<T: Hashed> Hashed for &T { fn hash_of__(&self) -> u64 { (**self).hash_of__() } fn hash<H: Hasher>(&self, to: &mut H) { (**self).hash(to); } }
impl<T: Hashed> Hashed for Box<T> { fn hash_of__(&self) -> u64 { self.v[0].hash_of__() } fn hash<H: Hasher>(&self, to: &mut H) { self.v[0].hash(to); } }
impl<T: Hashed> Hashed for Arc<T> { fn hash_of__(&self) -> u64 { self.v[0].hash_of__() } fn hash<H: Hasher>(&self, to: &mut H) { self.v[0].hash(to); } }
impl<A: Hashed, B: Hashed> Hashed for (A, B) { fn hash_of__(&self) -> u64 { std__mix(self.0.hash_of__(), self.1.hash_of__()) } fn hash<H: Hasher>(&self, to: &mut H) { self.0.hash(to); self.1.hash(to); } }
impl<A: Hashed, B: Hashed, C: Hashed> Hashed for (A, B, C) { fn hash_of__(&self) -> u64 { std__mix(std__mix(self.0.hash_of__(), self.1.hash_of__()), self.2.hash_of__()) } fn hash<H: Hasher>(&self, to: &mut H) { self.0.hash(to); self.1.hash(to); self.2.hash(to); } }
impl<A: Hashed, B: Hashed, C: Hashed, D: Hashed> Hashed for (A, B, C, D) { fn hash_of__(&self) -> u64 { std__mix(std__mix(self.0.hash_of__(), self.1.hash_of__()), std__mix(self.2.hash_of__(), self.3.hash_of__())) } fn hash<H: Hasher>(&self, to: &mut H) { self.0.hash(to); self.1.hash(to); self.2.hash(to); self.3.hash(to); } }
impl<A: Hashed, B: Hashed, C: Hashed, D: Hashed, E: Hashed> Hashed for (A, B, C, D, E) { fn hash_of__(&self) -> u64 { let mut h: u64 = 9; h = std__mix(h, self.0.hash_of__()); h = std__mix(h, self.1.hash_of__()); h = std__mix(h, self.2.hash_of__()); h = std__mix(h, self.3.hash_of__()); h = std__mix(h, self.4.hash_of__()); h } fn hash<H: Hasher>(&self, to: &mut H) { self.0.hash(to); self.1.hash(to); self.2.hash(to); self.3.hash(to); self.4.hash(to); } }
impl<A: Hashed, B: Hashed, C: Hashed, D: Hashed, E: Hashed, F: Hashed> Hashed for (A, B, C, D, E, F) { fn hash_of__(&self) -> u64 { let mut h: u64 = 9; h = std__mix(h, self.0.hash_of__()); h = std__mix(h, self.1.hash_of__()); h = std__mix(h, self.2.hash_of__()); h = std__mix(h, self.3.hash_of__()); h = std__mix(h, self.4.hash_of__()); h = std__mix(h, self.5.hash_of__()); h } fn hash<H: Hasher>(&self, to: &mut H) { self.0.hash(to); self.1.hash(to); self.2.hash(to); self.3.hash(to); self.4.hash(to); self.5.hash(to); } }
impl<A: Hashed, B: Hashed, C: Hashed, D: Hashed, E: Hashed, F: Hashed, G: Hashed> Hashed for (A, B, C, D, E, F, G) { fn hash_of__(&self) -> u64 { let mut h: u64 = 9; h = std__mix(h, self.0.hash_of__()); h = std__mix(h, self.1.hash_of__()); h = std__mix(h, self.2.hash_of__()); h = std__mix(h, self.3.hash_of__()); h = std__mix(h, self.4.hash_of__()); h = std__mix(h, self.5.hash_of__()); h = std__mix(h, self.6.hash_of__()); h } fn hash<H: Hasher>(&self, to: &mut H) { self.0.hash(to); self.1.hash(to); self.2.hash(to); self.3.hash(to); self.4.hash(to); self.5.hash(to); self.6.hash(to); } }
impl<A: Hashed, B: Hashed, C: Hashed, D: Hashed, E: Hashed, F: Hashed, G: Hashed, H: Hashed> Hashed for (A, B, C, D, E, F, G, H) { fn hash_of__(&self) -> u64 { let mut h: u64 = 9; h = std__mix(h, self.0.hash_of__()); h = std__mix(h, self.1.hash_of__()); h = std__mix(h, self.2.hash_of__()); h = std__mix(h, self.3.hash_of__()); h = std__mix(h, self.4.hash_of__()); h = std__mix(h, self.5.hash_of__()); h = std__mix(h, self.6.hash_of__()); h = std__mix(h, self.7.hash_of__()); h } fn hash<H: Hasher>(&self, to: &mut H) { self.0.hash(to); self.1.hash(to); self.2.hash(to); self.3.hash(to); self.4.hash(to); self.5.hash(to); self.6.hash(to); self.7.hash(to); } }
impl<A: Hashed, B: Hashed, C: Hashed, D: Hashed, E: Hashed, F: Hashed, G: Hashed, H: Hashed, I: Hashed> Hashed for (A, B, C, D, E, F, G, H, I) { fn hash_of__(&self) -> u64 { let mut h: u64 = 9; h = std__mix(h, self.0.hash_of__()); h = std__mix(h, self.1.hash_of__()); h = std__mix(h, self.2.hash_of__()); h = std__mix(h, self.3.hash_of__()); h = std__mix(h, self.4.hash_of__()); h = std__mix(h, self.5.hash_of__()); h = std__mix(h, self.6.hash_of__()); h = std__mix(h, self.7.hash_of__()); h = std__mix(h, self.8.hash_of__()); h } fn hash<H: Hasher>(&self, to: &mut H) { self.0.hash(to); self.1.hash(to); self.2.hash(to); self.3.hash(to); self.4.hash(to); self.5.hash(to); self.6.hash(to); self.7.hash(to); self.8.hash(to); } }
impl<A: Hashed, B: Hashed, C: Hashed, D: Hashed, E: Hashed, F: Hashed, G: Hashed, H: Hashed, I: Hashed, J: Hashed> Hashed for (A, B, C, D, E, F, G, H, I, J) { fn hash_of__(&self) -> u64 { let mut h: u64 = 9; h = std__mix(h, self.0.hash_of__()); h = std__mix(h, self.1.hash_of__()); h = std__mix(h, self.2.hash_of__()); h = std__mix(h, self.3.hash_of__()); h = std__mix(h, self.4.hash_of__()); h = std__mix(h, self.5.hash_of__()); h = std__mix(h, self.6.hash_of__()); h = std__mix(h, self.7.hash_of__()); h = std__mix(h, self.8.hash_of__()); h = std__mix(h, self.9.hash_of__()); h } fn hash<H: Hasher>(&self, to: &mut H) { self.0.hash(to); self.1.hash(to); self.2.hash(to); self.3.hash(to); self.4.hash(to); self.5.hash(to); self.6.hash(to); self.7.hash(to); self.8.hash(to); self.9.hash(to); } }
impl<A: Hashed, B: Hashed, C: Hashed, D: Hashed, E: Hashed, F: Hashed, G: Hashed, H: Hashed, I: Hashed, J: Hashed, K: Hashed> Hashed for (A, B, C, D, E, F, G, H, I, J, K) { fn hash_of__(&self) -> u64 { let mut h: u64 = 9; h = std__mix(h, self.0.hash_of__()); h = std__mix(h, self.1.hash_of__()); h = std__mix(h, self.2.hash_of__()); h = std__mix(h, self.3.hash_of__()); h = std__mix(h, self.4.hash_of__()); h = std__mix(h, self.5.hash_of__()); h = std__mix(h, self.6.hash_of__()); h = std__mix(h, self.7.hash_of__()); h = std__mix(h, self.8.hash_of__()); h = std__mix(h, self.9.hash_of__()); h = std__mix(h, self.10.hash_of__()); h } fn hash<H: Hasher>(&self, to: &mut H) { self.0.hash(to); self.1.hash(to); self.2.hash(to); self.3.hash(to); self.4.hash(to); self.5.hash(to); self.6.hash(to); self.7.hash(to); self.8.hash(to); self.9.hash(to); self.10.hash(to); } }
impl<A: Hashed, B: Hashed, C: Hashed, D: Hashed, E: Hashed, F: Hashed, G: Hashed, H: Hashed, I: Hashed, J: Hashed, K: Hashed, L: Hashed> Hashed for (A, B, C, D, E, F, G, H, I, J, K, L) { fn hash_of__(&self) -> u64 { let mut h: u64 = 9; h = std__mix(h, self.0.hash_of__()); h = std__mix(h, self.1.hash_of__()); h = std__mix(h, self.2.hash_of__()); h = std__mix(h, self.3.hash_of__()); h = std__mix(h, self.4.hash_of__()); h = std__mix(h, self.5.hash_of__()); h = std__mix(h, self.6.hash_of__()); h = std__mix(h, self.7.hash_of__()); h = std__mix(h, self.8.hash_of__()); h = std__mix(h, self.9.hash_of__()); h = std__mix(h, self.10.hash_of__()); h = std__mix(h, self.11.hash_of__()); h } fn hash<H: Hasher>(&self, to: &mut H) { self.0.hash(to); self.1.hash(to); self.2.hash(to); self.3.hash(to); self.4.hash(to); self.5.hash(to); self.6.hash(to); self.7.hash(to); self.8.hash(to); self.9.hash(to); self.10.hash(to); self.11.hash(to); } }
impl Hashed for Ordering { fn hash_of__(&self) -> u64 { if self.is_lt() { 1 } else if self.is_gt() { 2 } else { 3 } } fn hash<H: Hasher>(&self, to: &mut H) { to.write_i8(if self.is_lt() { -1 } else if self.is_gt() { 1 } else { 0 }); } }
impl<T: Hash> Hash for Box<T> {}
impl<T: Hash> Hash for Arc<T> {}
impl<K: Hash, V: Hash> Hash for BTreeMap<K, V> {}
impl<T: Hash> Hash for BTreeSet<T> {}
impl Hashed for () { fn hash_of__(&self) -> u64 { 13 } fn hash<H: Hasher>(&self, to: &mut H) {} }
impl<T: Hashed, E: Hashed> Hashed for Result<T, E> {
    fn hash_of__(&self) -> u64 { match self { Ok(x) => std__mix(5, x.hash_of__()), Err(x) => std__mix(7, x.hash_of__()) } }
    fn hash<H: Hasher>(&self, to: &mut H) { match self { Ok(x) => { to.write_u64(0); x.hash(to); } Err(x) => { to.write_u64(1); x.hash(to); } } }
}
impl<K: Hashed, V: Hashed> Hashed for BTreeMap<K, V> {
    fn hash_of__(&self) -> u64 { let mut h = 3; for (k, v) in self.iter() { h = std__mix(h, std__mix(k.hash_of__(), v.hash_of__())); } h }
    fn hash<H: Hasher>(&self, to: &mut H) { to.write_usize(self.len()); for (k, v) in self.iter() { k.hash(to); v.hash(to); } }
}
impl<T: Hashed> Hashed for BTreeSet<T> {
    fn hash_of__(&self) -> u64 { let mut h = 3; for x in self.iter() { h = std__mix(h, x.hash_of__()); } h }
    fn hash<H: Hasher>(&self, to: &mut H) { to.write_usize(self.len()); for x in self.iter() { x.hash(to); } }
}
impl<T: Hashed> Hashed for VecDeque<T> {
    fn hash_of__(&self) -> u64 { let mut h = 3; for x in self.iter() { h = std__mix(h, x.hash_of__()); } h }
    fn hash<H: Hasher>(&self, to: &mut H) { to.write_usize(self.len()); for x in self.iter() { x.hash(to); } }
}
trait Mixed { fn mixed__(self, b: u64) -> u64; }
impl Mixed for u64 { fn mixed__(self, b: u64) -> u64 { std__mix(self, b) } }
fn std__mix(a: u64, b: u64) -> u64 { (a ^ (a >> 29)).wrapping_mul(0x9e3779b97f4a7c15).wrapping_add(b) }

fn path_hash__<H: Hasher>(b: &[u8], to: &mut H) {
    let mut from = 0usize; let mut bits = 0usize; let mut i = 0usize;
    while i <= b.len() {
        if i == b.len() || b[i] == 47 {
            if i > from { to.write(&b[from..i]); bits = bits.wrapping_add(i - from).rotate_right(2); }
            from = i + 1;
            if from < b.len() && b[from] == 46 && (from + 1 == b.len() || b[from + 1] == 47) { from += 1; }
        }
        i += 1;
    }
    to.write_usize(bits);
}
pub trait Hasher {
    fn finish(&self) -> u64;
    fn write(&mut self, b: &[u8]);
    fn write_u8(&mut self, x: u8) { self.write(&[x]); }
    fn write_u16(&mut self, x: u16) { self.write(&x.to_ne_bytes()); }
    fn write_u32(&mut self, x: u32) { self.write(&x.to_ne_bytes()); }
    fn write_u64(&mut self, x: u64) { self.write(&x.to_ne_bytes()); }
    fn write_usize(&mut self, x: usize) { self.write(&x.to_ne_bytes()); }
    fn write_i8(&mut self, x: i8) { self.write_u8(x as u8); }
    fn write_u128(&mut self, x: u128) { self.write(&x.to_ne_bytes()); }
    fn write_i128(&mut self, x: i128) { self.write_u128(x as u128); }
    fn write_i16(&mut self, x: i16) { self.write_u16(x as u16); }
    fn write_i32(&mut self, x: i32) { self.write_u32(x as u32); }
    fn write_i64(&mut self, x: i64) { self.write_u64(x as u64); }
    fn write_isize(&mut self, x: isize) { self.write_usize(x as usize); }
}
// SipHash-1-3 with the key 0, 0. `part` holds the bytes that do not fill a word yet, `len` counts all of them.
#[derive(Clone, Debug)]
pub struct DefaultHasher { a: u64, b: u64, c: u64, d: u64, part: u64, len: u64 }
//@name std::collections::hash_map::DefaultHasher DefaultHasher
impl DefaultHasher {
    pub fn new() -> DefaultHasher { DefaultHasher { a: 0x736f6d6570736575, b: 0x646f72616e646f6d, c: 0x6c7967656e657261, d: 0x7465646279746573, part: 0, len: 0 } }
    fn round__(&mut self) {
        self.a = self.a.wrapping_add(self.b); self.b = self.b.rotate_left(13) ^ self.a; self.a = self.a.rotate_left(32);
        self.c = self.c.wrapping_add(self.d); self.d = self.d.rotate_left(16) ^ self.c;
        self.a = self.a.wrapping_add(self.d); self.d = self.d.rotate_left(21) ^ self.a;
        self.c = self.c.wrapping_add(self.b); self.b = self.b.rotate_left(17) ^ self.c; self.c = self.c.rotate_left(32);
    }
    fn word__(&mut self, w: u64) { self.d ^= w; self.round__(); self.a ^= w; }
    // The lowest `n` bytes of `x`; what is above them is 0.
    fn take__(&mut self, x: u64, n: u64) {
        let have = self.len & 7; self.len = self.len.wrapping_add(n); self.part |= x << (have * 8);
        if have + n >= 8 { let w = self.part; self.word__(w); self.part = if have == 0 { 0 } else { x >> ((8 - have) * 8) }; }
    }
}
impl Hasher for DefaultHasher {
    fn finish(&self) -> u64 {
        let mut a = self.a; let mut b = self.b; let mut c = self.c; let mut d = self.d;
        let w = self.part | ((self.len & 255) << 56);
        d ^= w;
        a = a.wrapping_add(b); b = b.rotate_left(13) ^ a; a = a.rotate_left(32);
        c = c.wrapping_add(d); d = d.rotate_left(16) ^ c;
        a = a.wrapping_add(d); d = d.rotate_left(21) ^ a;
        c = c.wrapping_add(b); b = b.rotate_left(17) ^ c; c = c.rotate_left(32);
        a ^= w; c ^= 255;
        let mut r = 0u32;
        while r < 3 {
            a = a.wrapping_add(b); b = b.rotate_left(13) ^ a; a = a.rotate_left(32);
            c = c.wrapping_add(d); d = d.rotate_left(16) ^ c;
            a = a.wrapping_add(d); d = d.rotate_left(21) ^ a;
            c = c.wrapping_add(b); b = b.rotate_left(17) ^ c; c = c.rotate_left(32);
            r += 1;
        }
        a ^ b ^ c ^ d
    }
    fn write(&mut self, b: &[u8]) {
        let n = b.len();
        if n == 0 { return; }
        let mut a = self.a; let mut bb = self.b; let mut c = self.c; let mut d = self.d;
        let mut part = self.part; let mut have = self.len & 7;
        let mut i = 0usize;
        if have != 0 {
            while i < n && have < 8 { part |= (b[i] as u64) << (have * 8); have += 1; i += 1; }
            if have == 8 {
                d ^= part;
                a = a.wrapping_add(bb); bb = bb.rotate_left(13) ^ a; a = a.rotate_left(32);
                c = c.wrapping_add(d); d = d.rotate_left(16) ^ c;
                a = a.wrapping_add(d); d = d.rotate_left(21) ^ a;
                c = c.wrapping_add(bb); bb = bb.rotate_left(17) ^ c; c = c.rotate_left(32);
                a ^= part; part = 0; have = 0;
            }
        }
        while i + 8 <= n {
            let hi = ((b[i + 7] as u64) << 56) | ((b[i + 6] as u64) << 48) | ((b[i + 5] as u64) << 40) | ((b[i + 4] as u64) << 32); let w = hi | ((b[i + 3] as u64) << 24) | ((b[i + 2] as u64) << 16) | ((b[i + 1] as u64) << 8) | (b[i] as u64);
            d ^= w;
            a = a.wrapping_add(bb); bb = bb.rotate_left(13) ^ a; a = a.rotate_left(32);
            c = c.wrapping_add(d); d = d.rotate_left(16) ^ c;
            a = a.wrapping_add(d); d = d.rotate_left(21) ^ a;
            c = c.wrapping_add(bb); bb = bb.rotate_left(17) ^ c; c = c.rotate_left(32);
            a ^= w;
            i += 8;
        }
        while i < n { part |= (b[i] as u64) << (have * 8); have += 1; i += 1; }
        self.a = a; self.b = bb; self.c = c; self.d = d; self.part = part;
        self.len = self.len.wrapping_add(n as u64);
    }
    fn write_u8(&mut self, x: u8) { self.take__(x as u64, 1); }
    fn write_u16(&mut self, x: u16) { self.take__(x as u64, 2); }
    fn write_u32(&mut self, x: u32) { self.take__(x as u64, 4); }
    fn write_u64(&mut self, x: u64) { if (self.len & 7) == 0 { self.len = self.len.wrapping_add(8); self.word__(x); } else { self.take__(x, 8); } }
    fn write_usize(&mut self, x: usize) { if (self.len & 7) == 0 { self.len = self.len.wrapping_add(8); self.word__(x as u64); } else { self.take__(x as u64, 8); } }
}
impl Default for DefaultHasher { fn default() -> DefaultHasher { DefaultHasher::new() } }

//@mod std::ops
#[derive(Clone, Copy, PartialEq, Eq, Debug, Hash)]
pub enum Bound<T> { Included(T), Excluded(T), Unbounded }

//@mod std::collections
// What a key can be looked up by: itself, or what it refers to.
trait Keyed__<K> { fn is__(&self, k: &K) -> bool; }
trait Sorted__<K> { fn after__(&self, k: &K) -> Ordering; }
impl<T: Ord> Sorted__<T> for T { fn after__(&self, k: &T) -> Ordering { Ord::cmp(self, k) } }
impl<T: Ord> Sorted__<&T> for T { fn after__(&self, k: &&T) -> Ordering { Ord::cmp(self, *k) } }
impl<T: PartialEq> Keyed__<T> for T { fn is__(&self, k: &T) -> bool { *k == *self } }
impl<T: PartialEq> Keyed__<&T> for T { fn is__(&self, k: &&T) -> bool { **k == *self } }
impl<T: PartialEq> Keyed__<Arc<T>> for T { fn is__(&self, k: &Arc<T>) -> bool { k.v[0] == *self } }
fn hash_table_cap__(need: usize) -> usize {
    if need == 0 { return 0; }
    let mut n = 8usize;
    while need > (n >> 2) * 3 {
        if n as u64 >= 0x100000000u64 || n > (usize::MAX >> 1) { panic!("the map is too large"); }
        n *= 2;
    }
    n
}
// Keys and values stand in the order they were put in; what is removed is replaced by the last one. `index` finds the place of a key: its place + 1,
// and above that the upper half of its hash, so that a look at the wrong key is rare and most looks need nothing else.
pub struct HashMap<K, V> { keys: Vec<K>, vals: Vec<V>, sums: Vec<u64>, index: Vec<u64> }

impl<K, V> HashMap<K, V> {
    pub fn new() -> HashMap<K, V> { HashMap { keys: Vec::new(), vals: Vec::new(), sums: Vec::new(), index: Vec::new() } }
    pub fn with_capacity(n: usize) -> HashMap<K, V> {
        let cap = hash_table_cap__(n);
        HashMap { keys: Vec::with_capacity(n), vals: Vec::with_capacity(n), sums: Vec::with_capacity(n), index: if cap > 0 { vec![0u64; cap] } else { Vec::new() } }
    }
    pub fn from(it: Vec<(K, V)>) -> HashMap<K, V> { let mut m: HashMap<K, V> = HashMap::with_capacity(it.len()); for (k, v) in it { m.insert(k, v); } m }
    pub fn len(&self) -> usize { self.keys.len() }
    pub fn is_empty(&self) -> bool { self.keys.len() == 0 }
    pub fn capacity(&self) -> usize { self.keys.capacity() }
    pub fn reserve(&mut self, n: usize) {
        self.keys.reserve(n); self.vals.reserve(n); self.sums.reserve(n);
        let need = self.keys.len().saturating_add(n);
        let cap = hash_table_cap__(need);
        if cap > self.index.len() { self.rehash__(cap); }
    }
    pub fn shrink_to_fit(&mut self) {}
    pub fn clear(&mut self) {
        if self.keys.len() == 0 { return; }
        self.keys.clear(); self.vals.clear(); self.sums.clear();
        let n = self.index.len();
        for i in 0..n { self.index[i] = 0; }
    }
    // Where the key is, or where in `index` it would go: `.0` is its place + 1, or 0.
    fn find__<Q: Keyed__<K>>(&self, k: &Q, sum: u64) -> (usize, usize) {
        let mask = self.index.len() - 1;
        let tag = sum & 0xffffffff00000000;
        let mut at = sum as usize & mask;
        loop {
            let i = self.index[at];
            if i == 0 { return (0, at); }
            if (i & 0xffffffff00000000) == tag { let idx = (i & 0xffffffff) as usize; if k.is__(&self.keys[idx - 1]) { return (idx, at); } }
            at = (at + 1) & mask;
        }
    }
    fn place__<Q: Keyed__<K>>(&self, k: &Q) -> usize { if self.keys.len() == 0 { return 0; } let (i, _) = self.find__(k, k.hash_of__()); i }
    fn rehash__(&mut self, n: usize) {
        let mut index: Vec<u64> = vec![0u64; n];
        let mask = n - 1;
        for i in 0..self.sums.len() {
            let s = self.sums[i];
            let mut at = s as usize & mask;
            while index[at] != 0 { at = (at + 1) & mask; }
            index[at] = (s & 0xffffffff00000000) | (i as u64 + 1);
        }
        self.index = index;
    }
    fn grow__(&mut self) {
        let cap = hash_table_cap__(self.keys.len() + 1);
        if cap > self.index.len() { self.rehash__(cap); }
    }
    fn add__(&mut self, k: K, v: V, sum: u64) -> usize {
        self.grow__();
        let mask = self.index.len() - 1;
        let mut at = sum as usize & mask;
        while self.index[at] != 0 { at = (at + 1) & mask; }
        self.keys.push(k); self.vals.push(v); self.sums.push(sum);
        self.index[at] = (sum & 0xffffffff00000000) | self.keys.len() as u64;
        self.keys.len() - 1
    }
    fn add_at__(&mut self, k: K, v: V, sum: u64, at: usize) -> usize {
        if self.index.len() > 0 && self.keys.len() + 1 <= (self.index.len() >> 2) * 3 {
            self.keys.push(k); self.vals.push(v); self.sums.push(sum);
            self.index[at] = (sum & 0xffffffff00000000) | self.keys.len() as u64;
            return self.keys.len() - 1;
        }
        self.add__(k, v, sum)
    }
    pub fn insert(&mut self, k: K, v: V) -> Option<V> {
        let sum = k.hash_of__();
        if self.index.len() == 0 {
            self.rehash__(8);
            let at = sum as usize & 7;
            self.keys.push(k); self.vals.push(v); self.sums.push(sum);
            self.index[at] = (sum & 0xffffffff00000000) | 1;
            return None;
        }
        let (i, at) = self.find__(&k, sum);
        if i > 0 { return Some(mem__replace(&mut self.vals[i - 1], v)); }
        if self.keys.len() + 1 > (self.index.len() >> 2) * 3 {
            self.add__(k, v, sum);
        } else {
            self.keys.push(k); self.vals.push(v); self.sums.push(sum);
            self.index[at] = (sum & 0xffffffff00000000) | self.keys.len() as u64;
        }
        None
    }
    fn cut__(&mut self, i: usize) -> (K, V) {
        let mask = self.index.len() - 1;
        let mut hole = self.sums[i] as usize & mask;
        while self.index[hole] & 0xffffffff != i as u64 + 1 { hole = (hole + 1) & mask; }
        let mut at = (hole + 1) & mask;
        while self.index[at] != 0 {  // what follows moves up, so that no gap is left before it
            let home = self.sums[(self.index[at] & 0xffffffff) as usize - 1] as usize & mask;
            if (at.wrapping_sub(home) & mask) >= (at.wrapping_sub(hole) & mask) { self.index[hole] = self.index[at]; hole = at; }
            at = (at + 1) & mask;
        }
        self.index[hole] = 0;
        let last = self.keys.len() - 1;
        if i != last {
            let mut at = self.sums[last] as usize & mask;
            while self.index[at] & 0xffffffff != last as u64 + 1 { at = (at + 1) & mask; }
            self.index[at] = (self.sums[last] & 0xffffffff00000000) | (i as u64 + 1);
        }
        self.sums.swap_remove(i);
        (self.keys.swap_remove(i), self.vals.swap_remove(i))
    }
    pub fn get<Q: Keyed__<K>>(&self, k: &Q) -> Option<&V> { let i = self.place__(k); if i > 0 { Some(&self.vals[i - 1]) } else { None } }
    pub fn get_mut<Q: Keyed__<K>>(&mut self, k: &Q) -> Option<&mut V> { let i = self.place__(k); if i > 0 { Some(&mut self.vals[i - 1]) } else { None } }
    pub fn get_key_value<Q: Keyed__<K>>(&self, k: &Q) -> Option<(&K, &V)> { let i = self.place__(k); if i > 0 { Some((&self.keys[i - 1], &self.vals[i - 1])) } else { None } }
    pub fn index<Q: Keyed__<K>>(&self, k: &Q) -> &V { let i = self.place__(k); if i == 0 { panic!("there is no such key in the map"); } &self.vals[i - 1] }
    pub fn contains_key<Q: Keyed__<K>>(&self, k: &Q) -> bool { self.place__(k) > 0 }
    pub fn remove<Q: Keyed__<K>>(&mut self, k: &Q) -> Option<V> { let i = self.place__(k); if i > 0 { let (_, v) = self.cut__(i - 1); Some(v) } else { None } }
    pub fn remove_entry<Q: Keyed__<K>>(&mut self, k: &Q) -> Option<(K, V)> { let i = self.place__(k); if i > 0 { Some(self.cut__(i - 1)) } else { None } }
    fn add_entered__(&mut self, k: K, v: V, sum: u64, at: usize) -> usize { self.add_at__(k, v, sum, at) }  /* the key of an entry: entry() lent it to the map already */
    pub fn entry(&mut self, k: K) -> Entry<K, V> {
        let sum = k.hash_of__();
        let (i, at) = if self.index.len() == 0 { (0, 0) } else { self.find__(&k, sum) };
        if i > 0 { Entry::Occupied(OccupiedEntry { m: self, i: i - 1 }) } else { Entry::Vacant(VacantEntry { m: self, k: k, sum: sum, at: at }) }
    }
    pub fn iter(&self) -> Pairs<K, V> { Pairs { keys: &self.keys, vals: &self.vals, i: 0, end: self.keys.len() } }
    pub fn iter_mut(&mut self) -> PairsMut<K, V> { PairsMut { keys: &self.keys, vals: &mut self.vals, i: 0, end: self.keys.len() } }
    pub fn keys(&self) -> Each<K> { Each { v: &self.keys, i: 0, end: self.keys.len() } }
    pub fn values(&self) -> Each<V> { Each { v: &self.vals, i: 0, end: self.vals.len() } }
    pub fn values_mut(&mut self) -> &mut Vec<V> { &mut self.vals }
    pub fn into_iter(self) -> Owned<K, V> { let HashMap { keys, vals, sums, index } = self; let mut k = keys; let mut v = vals; k.reverse(); v.reverse(); Owned { keys: k, vals: v } }
    pub fn into_keys(self) -> Vec<K> { let HashMap { keys, .. } = self; keys }
    pub fn into_values(self) -> Vec<V> { let HashMap { vals, .. } = self; vals }
    pub fn drain(&mut self) -> Owned<K, V> {
        self.sums.clear(); self.index.clear();
        let mut keys = mem__replace(&mut self.keys, Vec::new()); let mut vals = mem__replace(&mut self.vals, Vec::new());
        keys.reverse(); vals.reverse();
        Owned { keys: keys, vals: vals }
    }
    pub fn retain<F: FnMut(&K, &mut V) -> bool>(&mut self, f: F) {
        let mut i = 0;
        while i < self.keys.len() { if f(&self.keys[i], &mut self.vals[i]) { i += 1; } else { self.cut__(i); } }
    }
    pub fn extend<I: Iterator<Item = (K, V)>>(&mut self, it: I) { let mut it = it; while let Some((k, v)) = it.next() { self.insert(k, v); } }
}
impl<K, V> Default for HashMap<K, V> { fn default() -> HashMap<K, V> { HashMap::new() } }
impl<K: Clone, V: Clone> Clone for HashMap<K, V> { fn clone(&self) -> HashMap<K, V> { HashMap { keys: self.keys.clone(), vals: self.vals.clone(), sums: self.sums.clone(), index: self.index.clone() } } }
impl<K, V: PartialEq> PartialEq for HashMap<K, V> {
    fn eq(&self, other: &HashMap<K, V>) -> bool {
        if self.len() != other.len() { return false; }
        for i in 0..self.keys.len() { let k = other.place__(&self.keys[i]); if k == 0 || self.vals[i] != other.vals[k - 1] { return false; } }
        true
    }
}
impl<K: Debug, V: Debug> Debug for HashMap<K, V> {
    fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> {
        let mut all = f.debug_map(); for i in 0..self.keys.len() { all.entry(&self.keys[i], &self.vals[i]); } all.finish()
    }
}

pub struct OccupiedEntry<K, V> { m: &mut HashMap<K, V>, i: usize }
//@name std::collections::hash_map::OccupiedEntry OccupiedEntry
impl<K, V> OccupiedEntry<K, V> {
    pub fn key(&self) -> &K { &self.m.keys[self.i] }
    pub fn get(&self) -> &V { &self.m.vals[self.i] }
    pub fn get_mut(&mut self) -> &mut V { &mut self.m.vals[self.i] }
    pub fn into_mut(self) -> &mut V { &mut self.m.vals[self.i] }
    pub fn insert(&mut self, v: V) -> V { mem__replace(&mut self.m.vals[self.i], v) }
    pub fn remove(self) -> V { let (_, v) = self.m.cut__(self.i); v }
    pub fn remove_entry(self) -> (K, V) { self.m.cut__(self.i) }
}
pub struct VacantEntry<K, V> { m: &mut HashMap<K, V>, k: K, sum: u64, at: usize }
//@name std::collections::hash_map::VacantEntry VacantEntry
impl<K, V> VacantEntry<K, V> {
    pub fn key(&self) -> &K { &self.k }
    pub fn into_key(self) -> K { self.k }
    pub fn insert(self, v: V) -> &mut V { let VacantEntry { m, k, sum, at } = self; let p = m.add_at__(k, v, sum, at); &mut m.vals[p] }
    pub fn insert_entry(self, v: V) -> OccupiedEntry<K, V> { let VacantEntry { m, k, sum, at } = self; let p = m.add_at__(k, v, sum, at); OccupiedEntry { m: m, i: p } }
}
pub enum Entry<K, V> { Occupied(OccupiedEntry<K, V>), Vacant(VacantEntry<K, V>) }
//@name std::collections::hash_map::Entry Entry
impl<K, V> Entry<K, V> {
    pub fn key(&self) -> &K { match self { Entry::Occupied(e) => e.key(), Entry::Vacant(e) => e.key() } }
    pub fn or_insert(self, v: V) -> &mut V { match self { Entry::Occupied(e) => e.into_mut(), Entry::Vacant(e) => e.insert(v) } }
    pub fn or_insert_with<F: FnMut() -> V>(self, f: F) -> &mut V { match self { Entry::Occupied(e) => e.into_mut(), Entry::Vacant(e) => { let VacantEntry { m, k, sum, at } = e; let p = m.add_entered__(k, f(), sum, at); &mut m.vals[p] } } }
    pub fn or_insert_with_key<F: FnMut(&K) -> V>(self, f: F) -> &mut V { match self { Entry::Occupied(e) => e.into_mut(), Entry::Vacant(e) => { let VacantEntry { m, k, sum, at } = e; let v = f(&k); let p = m.add_entered__(k, v, sum, at); &mut m.vals[p] } } }
    pub fn or_default(self) -> &mut V { match self { Entry::Occupied(e) => e.into_mut(), Entry::Vacant(e) => e.insert(Default::default()) } }
    pub fn and_modify<F: FnMut(&mut V)>(self, f: F) -> Entry<K, V> { match self { Entry::Occupied(mut e) => { f(e.get_mut()); Entry::Occupied(e) } Entry::Vacant(e) => Entry::Vacant(e) } }
    pub fn insert_entry(self, v: V) -> OccupiedEntry<K, V> { match self { Entry::Occupied(mut e) => { e.insert(v); e } Entry::Vacant(e) => e.insert_entry(v) } }
}

pub struct Pairs<K, V> { keys: &Vec<K>, vals: &Vec<V>, i: usize, end: usize }
impl<K, V> Iterator for Pairs<K, V> { type Item = (&K, &V); fn next(&mut self) -> Option<(&K, &V)> { if self.i >= self.end { return None; } self.i += 1; Some((&self.keys[self.i - 1], &self.vals[self.i - 1])) } }
impl<K, V> DoubleEndedIterator for Pairs<K, V> { fn next_back(&mut self) -> Option<(&K, &V)> { if self.i >= self.end { return None; } self.end -= 1; Some((&self.keys[self.end], &self.vals[self.end])) } }
impl<K, V> Pairs<K, V> { pub fn len(&self) -> usize { self.end - self.i } }
pub struct PairsMut<K, V> { keys: &Vec<K>, vals: &mut Vec<V>, i: usize, end: usize }
impl<K, V> Iterator for PairsMut<K, V> { type Item = (&K, &mut V); fn next(&mut self) -> Option<(&K, &mut V)> { if self.i >= self.end { return None; } self.i += 1; Some((&self.keys[self.i - 1], &mut self.vals[self.i - 1])) } }
pub struct Each<T> { v: &Vec<T>, i: usize, end: usize }
impl<T> Iterator for Each<T> { type Item = &T; fn next(&mut self) -> Option<&T> { if self.i >= self.end { return None; } self.i += 1; Some(&self.v[self.i - 1]) } }
impl<T> DoubleEndedIterator for Each<T> { fn next_back(&mut self) -> Option<&T> { if self.i >= self.end { return None; } self.end -= 1; Some(&self.v[self.end]) } }
impl<T> Each<T> { pub fn len(&self) -> usize { self.end - self.i } }
pub struct Owned<K, V> { keys: Vec<K>, vals: Vec<V> }
impl<K, V> Iterator for Owned<K, V> { type Item = (K, V); fn next(&mut self) -> Option<(K, V)> { match self.keys.pop() { Some(k) => match self.vals.pop() { Some(v) => Some((k, v)), None => None }, None => None } } }
impl<K, V> DoubleEndedIterator for Owned<K, V> { fn next_back(&mut self) -> Option<(K, V)> { if self.keys.len() == 0 { return None; } Some((self.keys.remove(0), self.vals.remove(0))) } }
impl<K, V> FromIterator<(K, V)> for HashMap<K, V> { fn from_iter<I: Iterator<Item = (K, V)>>(it: I) -> HashMap<K, V> { let mut m: HashMap<K, V> = HashMap::new(); let mut it = it; while let Some((k, v)) = it.next() { m.insert(k, v); } m } }

pub struct HashSet<T> { keys: Vec<T>, sums: Vec<u64>, index: Vec<u64> }
impl<T> HashSet<T> {
    pub fn new() -> HashSet<T> { HashSet { keys: Vec::new(), sums: Vec::new(), index: Vec::new() } }
    pub fn with_capacity(n: usize) -> HashSet<T> {
        let cap = hash_table_cap__(n);
        HashSet { keys: Vec::with_capacity(n), sums: Vec::with_capacity(n), index: if cap > 0 { vec![0u64; cap] } else { Vec::new() } }
    }
    pub fn from(it: Vec<T>) -> HashSet<T> { let mut s: HashSet<T> = HashSet::with_capacity(it.len()); for x in it { s.insert(x); } s }
    pub fn len(&self) -> usize { self.keys.len() }
    pub fn is_empty(&self) -> bool { self.keys.len() == 0 }
    pub fn capacity(&self) -> usize { self.keys.capacity() }
    pub fn reserve(&mut self, n: usize) {
        self.keys.reserve(n); self.sums.reserve(n);
        let need = self.keys.len().saturating_add(n);
        let cap = hash_table_cap__(need);
        if cap > self.index.len() { self.rehash__(cap); }
    }
    pub fn shrink_to_fit(&mut self) {}
    pub fn clear(&mut self) {
        if self.keys.len() == 0 { return; }
        self.keys.clear(); self.sums.clear();
        let n = self.index.len();
        for i in 0..n { self.index[i] = 0; }
    }
    fn find__<Q: Keyed__<T>>(&self, k: &Q, sum: u64) -> (usize, usize) {
        let mask = self.index.len() - 1;
        let tag = sum & 0xffffffff00000000;
        let mut at = sum as usize & mask;
        loop {
            let i = self.index[at];
            if i == 0 { return (0, at); }
            if (i & 0xffffffff00000000) == tag { let idx = (i & 0xffffffff) as usize; if k.is__(&self.keys[idx - 1]) { return (idx, at); } }
            at = (at + 1) & mask;
        }
    }
    fn place__<Q: Keyed__<T>>(&self, k: &Q) -> usize { if self.keys.len() == 0 { return 0; } let (i, _) = self.find__(k, k.hash_of__()); i }
    fn rehash__(&mut self, n: usize) {
        let mut index: Vec<u64> = vec![0u64; n];
        let mask = n - 1;
        for i in 0..self.sums.len() {
            let s = self.sums[i];
            let mut at = s as usize & mask;
            while index[at] != 0 { at = (at + 1) & mask; }
            index[at] = (s & 0xffffffff00000000) | (i as u64 + 1);
        }
        self.index = index;
    }
    fn cut__(&mut self, i: usize) -> T {
        let mask = self.index.len() - 1;
        let mut hole = self.sums[i] as usize & mask;
        while self.index[hole] & 0xffffffff != i as u64 + 1 { hole = (hole + 1) & mask; }
        let mut at = (hole + 1) & mask;
        while self.index[at] != 0 {
            let home = self.sums[(self.index[at] & 0xffffffff) as usize - 1] as usize & mask;
            if (at.wrapping_sub(home) & mask) >= (at.wrapping_sub(hole) & mask) { self.index[hole] = self.index[at]; hole = at; }
            at = (at + 1) & mask;
        }
        self.index[hole] = 0;
        let last = self.keys.len() - 1;
        if i != last {
            let mut at = self.sums[last] as usize & mask;
            while self.index[at] & 0xffffffff != last as u64 + 1 { at = (at + 1) & mask; }
            self.index[at] = (self.sums[last] & 0xffffffff00000000) | (i as u64 + 1);
        }
        self.sums.swap_remove(i);
        self.keys.swap_remove(i)
    }
    pub fn insert(&mut self, x: T) -> bool {
        let sum = x.hash_of__();
        if self.index.len() == 0 {
            self.rehash__(8);
            let at = sum as usize & 7;
            self.keys.push(x); self.sums.push(sum);
            self.index[at] = (sum & 0xffffffff00000000) | 1;
            return true;
        }
        let (i, at) = self.find__(&x, sum);
        if i > 0 { return false; }
        if self.keys.len() + 1 > (self.index.len() >> 2) * 3 {
            let cap = hash_table_cap__(self.keys.len() + 1);
            self.rehash__(cap);
            let mask = self.index.len() - 1;
            let mut slot = sum as usize & mask;
            while self.index[slot] != 0 { slot = (slot + 1) & mask; }
            self.keys.push(x); self.sums.push(sum);
            self.index[slot] = (sum & 0xffffffff00000000) | self.keys.len() as u64;
        } else {
            self.keys.push(x); self.sums.push(sum);
            self.index[at] = (sum & 0xffffffff00000000) | self.keys.len() as u64;
        }
        true
    }
    pub fn contains<Q: Keyed__<T>>(&self, x: &Q) -> bool { self.place__(x) > 0 }
    pub fn get<Q: Keyed__<T>>(&self, x: &Q) -> Option<&T> { let i = self.place__(x); if i > 0 { Some(&self.keys[i - 1]) } else { None } }
    pub fn remove<Q: Keyed__<T>>(&mut self, x: &Q) -> bool { let i = self.place__(x); if i > 0 { let _ = self.cut__(i - 1); true } else { false } }
    pub fn take<Q: Keyed__<T>>(&mut self, x: &Q) -> Option<T> { let i = self.place__(x); if i > 0 { Some(self.cut__(i - 1)) } else { None } }
    pub fn iter(&self) -> Each<T> { Each { v: &self.keys, i: 0, end: self.keys.len() } }
    pub fn into_iter(self) -> Vec<T> { let HashSet { keys, .. } = self; keys }
    pub fn drain(&mut self) -> Vec<T> { self.sums.clear(); self.index.clear(); mem__replace(&mut self.keys, Vec::new()) }
    pub fn extend<I: Iterator<Item = T>>(&mut self, it: I) { let mut it = it; while let Some(x) = it.next() { self.insert(x); } }
    pub fn retain<F: FnMut(&T) -> bool>(&mut self, f: F) { let mut i = 0; while i < self.keys.len() { if f(&self.keys[i]) { i += 1; } else { let _ = self.cut__(i); } } }
    pub fn difference(&self, other: &HashSet<T>) -> Vec<&T> { let mut all = Vec::new(); for x in self.iter() { if !other.contains(x) { all.push(x); } } all }
    pub fn intersection(&self, other: &HashSet<T>) -> Vec<&T> { let mut all = Vec::new(); for x in self.iter() { if other.contains(x) { all.push(x); } } all }
    pub fn union(&self, other: &HashSet<T>) -> Vec<&T> { let mut all = Vec::new(); for x in self.iter() { all.push(x); } for x in other.iter() { if !self.contains(x) { all.push(x); } } all }
    pub fn symmetric_difference(&self, other: &HashSet<T>) -> Vec<&T> { let mut all = self.difference(other); for x in other.iter() { if !self.contains(x) { all.push(x); } } all }
    pub fn is_subset(&self, other: &HashSet<T>) -> bool { if self.len() > other.len() { return false; } for x in self.iter() { if !other.contains(x) { return false; } } true }
    pub fn is_superset(&self, other: &HashSet<T>) -> bool { other.is_subset(self) }
    pub fn is_disjoint(&self, other: &HashSet<T>) -> bool { for x in self.iter() { if other.contains(x) { return false; } } true }
}
impl<T> Default for HashSet<T> { fn default() -> HashSet<T> { HashSet::new() } }
impl<T: Clone> Clone for HashSet<T> { fn clone(&self) -> HashSet<T> { HashSet { keys: self.keys.clone(), sums: self.sums.clone(), index: self.index.clone() } } }
impl<T> PartialEq for HashSet<T> { fn eq(&self, other: &HashSet<T>) -> bool { self.len() == other.len() && self.is_subset(other) } }
impl<T: Debug> Debug for HashSet<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.debug_set().entries(self.keys.iter()).finish() } }
impl<T> FromIterator<T> for HashSet<T> { fn from_iter<I: Iterator<Item = T>>(it: I) -> HashSet<T> { let mut s: HashSet<T> = HashSet::new(); let mut it = it; while let Some(x) = it.next() { s.insert(x); } s } }
impl<T: Clone> BitAnd for &HashSet<T> { type Output = HashSet<T>; fn bitand(self, other: &HashSet<T>) -> HashSet<T> { let mut s: HashSet<T> = HashSet::new(); for x in self.intersection(other) { s.insert((*x).clone()); } s } }
impl<T: Clone> BitOr for &HashSet<T> { type Output = HashSet<T>; fn bitor(self, other: &HashSet<T>) -> HashSet<T> { let mut s: HashSet<T> = HashSet::new(); for x in self.union(other) { s.insert((*x).clone()); } s } }
impl<T: Clone> BitXor for &HashSet<T> { type Output = HashSet<T>; fn bitxor(self, other: &HashSet<T>) -> HashSet<T> { let mut s: HashSet<T> = HashSet::new(); for x in self.symmetric_difference(other) { s.insert((*x).clone()); } s } }
impl<T: Clone> Sub for &HashSet<T> { type Output = HashSet<T>; fn sub(self, other: &HashSet<T>) -> HashSet<T> { let mut s: HashSet<T> = HashSet::new(); for x in self.difference(other) { s.insert((*x).clone()); } s } }

// The greatest first. The order inside is that of Rust's own, step by step.
#[derive(Clone)]
pub struct BinaryHeap<T> { v: Vec<T> }
impl<T> BinaryHeap<T> {
    pub fn new() -> BinaryHeap<T> { BinaryHeap { v: Vec::new() } }
    pub fn with_capacity(n: usize) -> BinaryHeap<T> { BinaryHeap { v: Vec::with_capacity(n) } }
    pub fn from(it: Vec<T>) -> BinaryHeap<T> { let mut h: BinaryHeap<T> = BinaryHeap { v: it }; let mut n = h.v.len() / 2; while n > 0 { n -= 1; h.down__(n); } h }
    pub fn len(&self) -> usize { self.v.len() }
    pub fn is_empty(&self) -> bool { self.v.len() == 0 }
    pub fn clear(&mut self) { self.v.clear(); }
    pub fn peek(&self) -> Option<&T> { if self.v.len() == 0 { None } else { Some(&self.v[0]) } }
    fn less__(&self, a: usize, b: usize) -> bool { Ord::cmp(&self.v[a], &self.v[b]) == Ordering::Less }
    fn up__(&mut self, from: usize) { let mut i = from; while i > 0 { let up = (i - 1) / 2; if !self.less__(up, i) { break; } self.v.swap(i, up); i = up; } }
    fn down__(&mut self, from: usize) {
        let n = self.v.len(); let mut i = from; let mut c = 2 * i + 1;
        while c + 1 < n { if !self.less__(c + 1, c) { c += 1; } if !self.less__(i, c) { return; } self.v.swap(i, c); i = c; c = 2 * i + 1; }
        if c + 1 == n && self.less__(i, c) { self.v.swap(i, c); }
    }
    pub fn push(&mut self, x: T) { self.v.push(x); let n = self.v.len(); self.up__(n - 1); }
    pub fn pop(&mut self) -> Option<T> {
        let n = self.v.len(); if n == 0 { return None; }
        let x = self.v.swap_remove(0);
        if n > 2 {  // all the way down, and up again from there
            let n = n - 1; let mut i = 0; let mut c = 1;
            while c + 1 < n { if !self.less__(c + 1, c) { c += 1; } self.v.swap(i, c); i = c; c = 2 * i + 1; }
            if c + 1 == n { self.v.swap(i, c); i = c; }
            self.up__(i);
        }
        Some(x)
    }
    pub fn iter(&self) -> Each<T> { Each { v: &self.v, i: 0, end: self.v.len() } }
    pub fn into_iter(self) -> Vec<T> { let BinaryHeap { v } = self; v }
    pub fn into_vec(self) -> Vec<T> { let BinaryHeap { v } = self; v }
    pub fn into_sorted_vec(self) -> Vec<T> { let BinaryHeap { v } = self; let mut v = v; v.sort_by(|a, b| Ord::cmp(a, b)); v }
    pub fn drain(&mut self) -> Vec<T> { mem__replace(&mut self.v, Vec::new()) }
    pub fn append(&mut self, other: &mut BinaryHeap<T>) { for x in other.drain() { self.push(x); } }
    pub fn extend<I: Iterator<Item = T>>(&mut self, it: I) { let mut it = it; while let Some(x) = it.next() { self.push(x); } }
    pub fn retain<F: FnMut(&T) -> bool>(&mut self, f: F) { let mut f = f; let mut kept: Vec<T> = Vec::new(); for x in self.drain() { if f(&x) { kept.push(x); } } *self = BinaryHeap::from(kept); }
}
impl<T> Default for BinaryHeap<T> { fn default() -> BinaryHeap<T> { BinaryHeap::new() } }
impl<T: Debug> Debug for BinaryHeap<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.write_str(&debug_like__(&self.v, &f.spec)) } }
impl<T> FromIterator<T> for BinaryHeap<T> { fn from_iter<I: Iterator<Item = T>>(it: I) -> BinaryHeap<T> { let mut v: Vec<T> = Vec::new(); let mut it = it; while let Some(x) = it.next() { v.push(x); } BinaryHeap::from(v) } }

// Arena-backed B-Tree (minimum degree B = 16: 15..=31 keys per non-root node, 16..=32 children).
const BT_MIN__: usize = 15;
const BT_MAX__: usize = 31;
const BT_NONE__: usize = usize::MAX;

struct TreeCursor__ {
    fnodes: [usize; 16], fidxs: [usize; 16], flen: usize,
    bnodes: [usize; 16], bidxs: [usize; 16], blen: usize,
    done: bool, rem: usize,
}
impl TreeCursor__ {
    fn empty__() -> TreeCursor__ {
        TreeCursor__ { fnodes: [0usize; 16], fidxs: [0usize; 16], flen: 0, bnodes: [0usize; 16], bidxs: [0usize; 16], blen: 0, done: true, rem: 0 }
    }
    fn push_front__(&mut self, n: usize, i: usize) { self.fnodes[self.flen] = n; self.fidxs[self.flen] = i; self.flen += 1; }
    fn push_back__(&mut self, n: usize, i: usize) { self.bnodes[self.blen] = n; self.bidxs[self.blen] = i; self.blen += 1; }
    fn clone__(&self) -> TreeCursor__ {
        let mut fnodes = [0usize; 16];
        let mut fidxs = [0usize; 16];
        let mut bnodes = [0usize; 16];
        let mut bidxs = [0usize; 16];
        for i in 0..self.flen { fnodes[i] = self.fnodes[i]; fidxs[i] = self.fidxs[i]; }
        for i in 0..self.blen { bnodes[i] = self.bnodes[i]; bidxs[i] = self.bidxs[i]; }
        TreeCursor__ { fnodes: fnodes, fidxs: fidxs, flen: self.flen, bnodes: bnodes, bidxs: bidxs, blen: self.blen, done: self.done, rem: self.rem }
    }
    fn count_keys__<K>(&self, keys: &Vec<Vec<K>>, kids: &Vec<Vec<usize>>) -> usize {
        if self.done { return 0; }
        if self.rem != BT_NONE__ { return self.rem; }
        let mut cur = self.clone__();
        let mut n = 0usize;
        while !cur.done {
            let cur_len = keys[cur.fnodes[cur.flen - 1]].len();
            let _ = cur.step_front__(kids, cur_len);
            n += 1;
        }
        n
    }
    fn step_front__(&mut self, kids: &Vec<Vec<usize>>, cur_len: usize) -> (usize, usize) {
        let n = self.fnodes[self.flen - 1];
        let i = self.fidxs[self.flen - 1];
        if self.rem != BT_NONE__ && self.rem > 0 { self.rem -= 1; }
        if n == self.bnodes[self.blen - 1] && i == self.bidxs[self.blen - 1] {
            self.done = true;
            self.rem = 0;
            return (n, i);
        }
        if kids[n].len() > 0 {
            let next_child = kids[n][i + 1];
            if i + 1 < kids[n].len() - 1 { self.fidxs[self.flen - 1] = i + 1; } else { self.flen -= 1; }
            let mut c = next_child;
            loop {
                self.fnodes[self.flen] = c; self.fidxs[self.flen] = 0; self.flen += 1;
                if kids[c].len() == 0 { break; }
                c = kids[c][0];
            }
        } else {
            if i + 1 < cur_len { self.fidxs[self.flen - 1] = i + 1; }
            else { self.flen -= 1; if self.flen == 0 { self.done = true; self.rem = 0; } }
        }
        (n, i)
    }
    fn step_back_begin__(&mut self, kids: &Vec<Vec<usize>>) -> (usize, usize, usize) {
        let n = self.bnodes[self.blen - 1];
        let i = self.bidxs[self.blen - 1];
        if self.rem != BT_NONE__ && self.rem > 0 { self.rem -= 1; }
        if n == self.fnodes[self.flen - 1] && i == self.fidxs[self.flen - 1] {
            self.done = true;
            self.rem = 0;
            return (n, i, BT_NONE__);
        }
        if kids[n].len() > 0 {
            let next_child = kids[n][i];
            if i > 0 { self.bidxs[self.blen - 1] = i - 1; } else { self.blen -= 1; }
            let mut c = next_child;
            while kids[c].len() > 0 {
                let last_key = kids[c].len() - 2;
                self.bnodes[self.blen] = c; self.bidxs[self.blen] = last_key; self.blen += 1;
                c = kids[c][last_key + 1];
            }
            (n, i, c)
        } else {
            if i > 0 { self.bidxs[self.blen - 1] = i - 1; }
            else { self.blen -= 1; if self.blen == 0 { self.done = true; self.rem = 0; } }
            (n, i, BT_NONE__)
        }
    }
}

pub struct BTreeMap<K, V> { keys: Vec<Vec<K>>, vals: Vec<Vec<V>>, kids: Vec<Vec<usize>>, parent: Vec<usize>, free: Vec<usize>, root: usize, len: usize }
impl<K, V> BTreeMap<K, V> {
    pub fn new() -> BTreeMap<K, V> { BTreeMap { keys: Vec::new(), vals: Vec::new(), kids: Vec::new(), parent: Vec::new(), free: Vec::new(), root: BT_NONE__, len: 0 } }
    pub fn from(it: Vec<(K, V)>) -> BTreeMap<K, V> { let mut m: BTreeMap<K, V> = BTreeMap::new(); for (k, v) in it { m.insert(k, v); } m }
    pub fn len(&self) -> usize { self.len }
    pub fn is_empty(&self) -> bool { self.len == 0 }
    pub fn clear(&mut self) { self.keys.clear(); self.vals.clear(); self.kids.clear(); self.parent.clear(); self.free.clear(); self.root = BT_NONE__; self.len = 0; }

    fn alloc_node__(&mut self, keys: Vec<K>, vals: Vec<V>, kids: Vec<usize>, parent: usize) -> usize {
        match self.free.pop() {
            Some(id) => { self.keys[id] = keys; self.vals[id] = vals; self.kids[id] = kids; self.parent[id] = parent; id }
            None => { let id = self.keys.len(); self.keys.push(keys); self.vals.push(vals); self.kids.push(kids); self.parent.push(parent); id }
        }
    }
    fn search_node__<Q: Sorted__<K>>(&self, n: usize, k: &Q) -> (bool, usize) {
        let ks = &self.keys[n];
        let mut from = 0usize; let mut to = ks.len();
        while from < to {
            let mid = from + (to - from) / 2;
            match k.after__(&ks[mid]) { Ordering::Equal => { return (true, mid); } Ordering::Greater => { from = mid + 1; } Ordering::Less => { to = mid; } }
        }
        (false, from)
    }
    fn find_slot__<Q: Sorted__<K>>(&self, k: &Q) -> (bool, usize, usize) {
        if self.len == 0 { return (false, BT_NONE__, 0); }
        let mut n = self.root;
        loop {
            let (there, i) = self.search_node__(n, k);
            if there { return (true, n, i); }
            if self.kids[n].len() == 0 { return (false, n, i); }
            n = self.kids[n][i];
        }
    }
    fn split_up__(&mut self, start: usize, track_node: usize, track_idx: usize) -> (usize, usize) {
        let mut cur = start;
        let mut ret_node = track_node;
        let mut ret_idx = track_idx;
        while self.keys[cur].len() > BT_MAX__ {
            let mut r_keys = self.keys[cur].split_off(BT_MIN__ + 1); r_keys.reserve(BT_MAX__ - BT_MIN__);
            let mut r_vals = self.vals[cur].split_off(BT_MIN__ + 1); r_vals.reserve(BT_MAX__ - BT_MIN__);
            let mut r_kids = if self.kids[cur].len() > 0 { let mut rk = self.kids[cur].split_off(BT_MIN__ + 1); rk.reserve(BT_MAX__ - BT_MIN__); rk } else { Vec::new() };
            let med_k = self.keys[cur].pop().unwrap();
            let med_v = self.vals[cur].pop().unwrap();
            let p = self.parent[cur];
            let r = self.alloc_node__(r_keys, r_vals, r_kids, p);
            let rkn = self.kids[r].len();
            for j in 0..rkn { let ch = self.kids[r][j]; self.parent[ch] = r; }
            let mut promoted = false;
            if ret_node == cur {
                if ret_idx == BT_MIN__ { promoted = true; }
                else if ret_idx > BT_MIN__ { ret_node = r; ret_idx -= BT_MIN__ + 1; }
            }
            if p == BT_NONE__ {
                let mut nk: Vec<K> = Vec::with_capacity(BT_MAX__ + 1); nk.push(med_k);
                let mut nv: Vec<V> = Vec::with_capacity(BT_MAX__ + 1); nv.push(med_v);
                let mut nc: Vec<usize> = Vec::with_capacity(BT_MAX__ + 2); nc.push(cur); nc.push(r);
                let nr = self.alloc_node__(nk, nv, nc, BT_NONE__);
                self.parent[cur] = nr; self.parent[r] = nr; self.root = nr;
                if promoted { ret_node = nr; ret_idx = 0; }
                break;
            }
            let mut ci = 0usize;
            while self.kids[p][ci] != cur { ci += 1; }
            self.keys[p].insert(ci, med_k);
            self.vals[p].insert(ci, med_v);
            self.kids[p].insert(ci + 1, r);
            if promoted { ret_node = p; ret_idx = ci; }
            cur = p;
        }
        (ret_node, ret_idx)
    }
    fn insert_at_leaf__(&mut self, leaf: usize, idx: usize, k: K, v: V) -> (usize, usize) {
        if leaf == BT_NONE__ {
            let mut nk: Vec<K> = Vec::with_capacity(BT_MAX__ + 1); nk.push(k);
            let mut nv: Vec<V> = Vec::with_capacity(BT_MAX__ + 1); nv.push(v);
            let nr = self.alloc_node__(nk, nv, Vec::new(), BT_NONE__);
            self.root = nr; self.len = 1;
            return (nr, 0);
        }
        self.keys[leaf].insert(idx, k);
        self.vals[leaf].insert(idx, v);
        self.len += 1;
        if self.keys[leaf].len() > BT_MAX__ { return self.split_up__(leaf, leaf, idx); }
        (leaf, idx)
    }
    fn insert_new__(&mut self, k: K, v: V) -> (usize, usize) {
        let (_, leaf, idx) = self.find_slot__(&k);
        self.insert_at_leaf__(leaf, idx, k, v)
    }
    pub fn insert(&mut self, k: K, v: V) -> Option<V> {
        let (there, node, idx) = self.find_slot__(&k);
        if there { return Some(mem__replace(&mut self.vals[node][idx], v)); }
        let _ = self.insert_at_leaf__(node, idx, k, v);
        None
    }
    fn replace_key__(&mut self, k: K, v: V) -> Option<K> {
        let (there, node, idx) = self.find_slot__(&k);
        if there { return Some(mem__replace(&mut self.keys[node][idx], k)); }
        let _ = self.insert_at_leaf__(node, idx, k, v);
        None
    }
    pub fn get<Q: Sorted__<K>>(&self, k: &Q) -> Option<&V> { let (there, n, i) = self.find_slot__(k); if there { Some(&self.vals[n][i]) } else { None } }
    pub fn get_mut<Q: Sorted__<K>>(&mut self, k: &Q) -> Option<&mut V> { let (there, n, i) = self.find_slot__(k); if there { Some(&mut self.vals[n][i]) } else { None } }
    pub fn get_key_value<Q: Sorted__<K>>(&self, k: &Q) -> Option<(&K, &V)> { let (there, n, i) = self.find_slot__(k); if there { Some((&self.keys[n][i], &self.vals[n][i])) } else { None } }
    pub fn index<Q: Sorted__<K>>(&self, k: &Q) -> &V { let (there, n, i) = self.find_slot__(k); if !there { panic!("there is no such key in the map"); } &self.vals[n][i] }
    pub fn contains_key<Q: Sorted__<K>>(&self, k: &Q) -> bool { let (there, _, _) = self.find_slot__(k); there }
    fn remove_at__(&mut self, node: usize, idx: usize) -> (K, V) {
        let (rk, rv, mut cur) = if self.kids[node].len() == 0 {
            (self.keys[node].remove(idx), self.vals[node].remove(idx), node)
        } else {
            let mut pred = self.kids[node][idx];
            while self.kids[pred].len() > 0 { pred = self.kids[pred][self.kids[pred].len() - 1]; }
            let pk = self.keys[pred].pop().unwrap();
            let pv = self.vals[pred].pop().unwrap();
            (mem__replace(&mut self.keys[node][idx], pk), mem__replace(&mut self.vals[node][idx], pv), pred)
        };
        self.len -= 1;
        while self.parent[cur] != BT_NONE__ && self.keys[cur].len() < BT_MIN__ {
            let p = self.parent[cur];
            let mut ci = 0usize;
            while self.kids[p][ci] != cur { ci += 1; }
            if ci > 0 && self.keys[self.kids[p][ci - 1]].len() > BT_MIN__ {
                let left = self.kids[p][ci - 1];
                let lk = self.keys[left].pop().unwrap();
                let lv = self.vals[left].pop().unwrap();
                let sk = mem__replace(&mut self.keys[p][ci - 1], lk);
                let sv = mem__replace(&mut self.vals[p][ci - 1], lv);
                self.keys[cur].insert(0, sk);
                self.vals[cur].insert(0, sv);
                if self.kids[left].len() > 0 {
                    let lc = self.kids[left].pop().unwrap();
                    self.parent[lc] = cur;
                    self.kids[cur].insert(0, lc);
                }
                break;
            }
            if ci + 1 < self.kids[p].len() && self.keys[self.kids[p][ci + 1]].len() > BT_MIN__ {
                let right = self.kids[p][ci + 1];
                let rk2 = self.keys[right].remove(0);
                let rv2 = self.vals[right].remove(0);
                let sk = mem__replace(&mut self.keys[p][ci], rk2);
                let sv = mem__replace(&mut self.vals[p][ci], rv2);
                self.keys[cur].push(sk);
                self.vals[cur].push(sv);
                if self.kids[right].len() > 0 {
                    let rc = self.kids[right].remove(0);
                    self.parent[rc] = cur;
                    self.kids[cur].push(rc);
                }
                break;
            }
            if ci > 0 {
                let left = self.kids[p][ci - 1];
                let sk = self.keys[p].remove(ci - 1);
                let sv = self.vals[p].remove(ci - 1);
                let _ = self.kids[p].remove(ci);
                self.keys[left].push(sk);
                self.vals[left].push(sv);
                let mut ck = mem__replace(&mut self.keys[cur], Vec::new());
                let mut cv = mem__replace(&mut self.vals[cur], Vec::new());
                let mut cc = mem__replace(&mut self.kids[cur], Vec::new());
                for j in 0..cc.len() { self.parent[cc[j]] = left; }
                self.keys[left].append(&mut ck);
                self.vals[left].append(&mut cv);
                self.kids[left].append(&mut cc);
                self.parent[cur] = BT_NONE__;
                self.free.push(cur);
            } else {
                let right = self.kids[p][1];
                let sk = self.keys[p].remove(0);
                let sv = self.vals[p].remove(0);
                let _ = self.kids[p].remove(1);
                self.keys[cur].push(sk);
                self.vals[cur].push(sv);
                let mut rk2 = mem__replace(&mut self.keys[right], Vec::new());
                let mut rv2 = mem__replace(&mut self.vals[right], Vec::new());
                let mut rc2 = mem__replace(&mut self.kids[right], Vec::new());
                for j in 0..rc2.len() { self.parent[rc2[j]] = cur; }
                self.keys[cur].append(&mut rk2);
                self.vals[cur].append(&mut rv2);
                self.kids[cur].append(&mut rc2);
                self.parent[right] = BT_NONE__;
                self.free.push(right);
            }
            cur = p;
        }
        if self.root != BT_NONE__ && self.keys[self.root].len() == 0 {
            let old_root = self.root;
            if self.kids[old_root].len() > 0 {
                let nr = self.kids[old_root].pop().unwrap();
                self.parent[nr] = BT_NONE__;
                self.root = nr;
            } else {
                self.root = BT_NONE__;
            }
            self.parent[old_root] = BT_NONE__;
            self.free.push(old_root);
        }
        (rk, rv)
    }
    pub fn remove<Q: Sorted__<K>>(&mut self, k: &Q) -> Option<V> { let (there, n, i) = self.find_slot__(k); if there { let (_, v) = self.remove_at__(n, i); Some(v) } else { None } }
    pub fn remove_entry<Q: Sorted__<K>>(&mut self, k: &Q) -> Option<(K, V)> { let (there, n, i) = self.find_slot__(k); if there { Some(self.remove_at__(n, i)) } else { None } }
    fn add_entered__(&mut self, k: K, v: V) -> (usize, usize) { self.insert_new__(k, v) }
    pub fn entry(&mut self, k: K) -> TreeEntry<K, V> {
        let (there, n, i) = self.find_slot__(&k);
        if there { TreeEntry::Occupied(TreeOccupiedEntry { m: self, node: n, idx: i }) }
        else { TreeEntry::Vacant(TreeVacantEntry { m: self, k: k }) }
    }

    fn full_cursor__(&self) -> TreeCursor__ {
        if self.len == 0 { return TreeCursor__::empty__(); }
        let mut c = TreeCursor__::empty__();
        c.done = false; c.rem = self.len;
        let mut n = self.root;
        loop {
            c.push_front__(n, 0);
            if self.kids[n].len() == 0 { break; }
            n = self.kids[n][0];
        }
        n = self.root;
        loop {
            let last = self.keys[n].len() - 1;
            c.push_back__(n, last);
            if self.kids[n].len() == 0 { break; }
            n = self.kids[n][last + 1];
        }
        c
    }
    fn set_front_first__(&self, c: &mut TreeCursor__) {
        let mut n = self.root;
        loop {
            c.push_front__(n, 0);
            if self.kids[n].len() == 0 { break; }
            n = self.kids[n][0];
        }
    }
    fn set_back_last__(&self, c: &mut TreeCursor__) {
        let mut n = self.root;
        loop {
            let last = self.keys[n].len() - 1;
            c.push_back__(n, last);
            if self.kids[n].len() == 0 { break; }
            n = self.kids[n][last + 1];
        }
    }
    fn set_front_bound__(&self, c: &mut TreeCursor__, k: &K, included: bool) {
        let mut n = self.root;
        loop {
            let (there, i) = self.search_node__(n, k);
            if there {
                if included { c.push_front__(n, i); return; }
                if i + 1 < self.keys[n].len() { c.push_front__(n, i + 1); }
                if self.kids[n].len() > 0 {
                    let mut ch = self.kids[n][i + 1];
                    loop {
                        c.push_front__(ch, 0);
                        if self.kids[ch].len() == 0 { break; }
                        ch = self.kids[ch][0];
                    }
                }
                return;
            }
            if i < self.keys[n].len() { c.push_front__(n, i); }
            if self.kids[n].len() == 0 { return; }
            n = self.kids[n][i];
        }
    }
    fn set_back_bound__(&self, c: &mut TreeCursor__, k: &K, included: bool) {
        let mut n = self.root;
        loop {
            let (there, i) = self.search_node__(n, k);
            if there {
                if included { c.push_back__(n, i); return; }
                if i > 0 { c.push_back__(n, i - 1); }
                if self.kids[n].len() > 0 {
                    let mut ch = self.kids[n][i];
                    loop {
                        let last = self.keys[ch].len() - 1;
                        c.push_back__(ch, last);
                        if self.kids[ch].len() == 0 { break; }
                        ch = self.kids[ch][last + 1];
                    }
                }
                return;
            }
            if i > 0 { c.push_back__(n, i - 1); }
            if self.kids[n].len() == 0 { return; }
            n = self.kids[n][i];
        }
    }
    fn range_cursor_bounds__(&self, from: Bound<K>, to: Bound<K>) -> TreeCursor__ {
        match (&from, &to) {
            (Bound::Included(lo), Bound::Included(hi)) => { if lo.after__(hi) == Ordering::Greater { panic!("range start is greater than range end in BTreeMap"); } }
            (Bound::Included(lo), Bound::Excluded(hi)) => { if lo.after__(hi) == Ordering::Greater { panic!("range start is greater than range end in BTreeMap"); } }
            (Bound::Excluded(lo), Bound::Included(hi)) => { if lo.after__(hi) == Ordering::Greater { panic!("range start is greater than range end in BTreeMap"); } }
            (Bound::Excluded(lo), Bound::Excluded(hi)) => { if lo.after__(hi) != Ordering::Less { panic!("range start and end are equal and excluded in BTreeMap"); } }
            _ => {}
        }
        if self.len == 0 { return TreeCursor__::empty__(); }
        let full = match (&from, &to) { (Bound::Unbounded, Bound::Unbounded) => true, _ => false };
        let mut c = TreeCursor__::empty__();
        match from {
            Bound::Included(k) => { self.set_front_bound__(&mut c, &k, true); }
            Bound::Excluded(k) => { self.set_front_bound__(&mut c, &k, false); }
            Bound::Unbounded => { self.set_front_first__(&mut c); }
        }
        match to {
            Bound::Included(k) => { self.set_back_bound__(&mut c, &k, true); }
            Bound::Excluded(k) => { self.set_back_bound__(&mut c, &k, false); }
            Bound::Unbounded => { self.set_back_last__(&mut c); }
        }
        if c.flen == 0 || c.blen == 0 { return c; }
        let fn_ = c.fnodes[c.flen - 1]; let fi = c.fidxs[c.flen - 1];
        let bn = c.bnodes[c.blen - 1]; let bi = c.bidxs[c.blen - 1];
        if self.keys[fn_][fi].after__(&self.keys[bn][bi]) == Ordering::Greater { return c; }
        c.done = false;
        c.rem = if full { self.len } else { BT_NONE__ };
        c
    }
    fn range_cursor__(&self, from: Option<K>, to: Option<K>, closed: bool) -> TreeCursor__ {
        let fb = match from { Some(k) => Bound::Included(k), None => Bound::Unbounded };
        let tb = match to { Some(k) => if closed { Bound::Included(k) } else { Bound::Excluded(k) }, None => Bound::Unbounded };
        self.range_cursor_bounds__(fb, tb)
    }
    pub fn range__(&self, from: Option<K>, to: Option<K>, closed: bool) -> TreePairs<K, V> { let c = self.range_cursor__(from, to, closed); TreePairs { keys: &self.keys, vals: &self.vals, kids: &self.kids, c: c } }
    pub fn range_mut__(&mut self, from: Option<K>, to: Option<K>, closed: bool) -> TreePairsMut<K, V> { let c = self.range_cursor__(from, to, closed); TreePairsMut { keys: &self.keys, vals: &mut self.vals, kids: &self.kids, c: c } }
    pub fn range(&self, bounds: (Bound<K>, Bound<K>)) -> TreePairs<K, V> { let (from, to) = bounds; let c = self.range_cursor_bounds__(from, to); TreePairs { keys: &self.keys, vals: &self.vals, kids: &self.kids, c: c } }
    pub fn range_mut(&mut self, bounds: (Bound<K>, Bound<K>)) -> TreePairsMut<K, V> { let (from, to) = bounds; let c = self.range_cursor_bounds__(from, to); TreePairsMut { keys: &self.keys, vals: &mut self.vals, kids: &self.kids, c: c } }
    pub fn first_key_value(&self) -> Option<(&K, &V)> {
        if self.len == 0 { return None; }
        let mut n = self.root;
        while self.kids[n].len() > 0 { n = self.kids[n][0]; }
        Some((&self.keys[n][0], &self.vals[n][0]))
    }
    pub fn last_key_value(&self) -> Option<(&K, &V)> {
        if self.len == 0 { return None; }
        let mut n = self.root;
        while self.kids[n].len() > 0 { n = self.kids[n][self.kids[n].len() - 1]; }
        let last = self.keys[n].len() - 1;
        Some((&self.keys[n][last], &self.vals[n][last]))
    }
    pub fn pop_first(&mut self) -> Option<(K, V)> {
        if self.len == 0 { return None; }
        let mut n = self.root;
        while self.kids[n].len() > 0 { n = self.kids[n][0]; }
        Some(self.remove_at__(n, 0))
    }
    pub fn pop_last(&mut self) -> Option<(K, V)> {
        if self.len == 0 { return None; }
        let mut n = self.root;
        while self.kids[n].len() > 0 { n = self.kids[n][self.kids[n].len() - 1]; }
        let last = self.keys[n].len() - 1;
        Some(self.remove_at__(n, last))
    }
    pub fn iter(&self) -> TreePairs<K, V> { let c = self.full_cursor__(); TreePairs { keys: &self.keys, vals: &self.vals, kids: &self.kids, c: c } }
    pub fn iter_mut(&mut self) -> TreePairsMut<K, V> { let c = self.full_cursor__(); TreePairsMut { keys: &self.keys, vals: &mut self.vals, kids: &self.kids, c: c } }
    pub fn keys(&self) -> TreeKeys<K> { let c = self.full_cursor__(); TreeKeys { keys: &self.keys, kids: &self.kids, c: c } }
    pub fn values(&self) -> TreeValues<V> { let c = self.full_cursor__(); TreeValues { vals: &self.vals, kids: &self.kids, c: c } }
    pub fn values_mut(&mut self) -> TreeValuesMut<V> { let c = self.full_cursor__(); TreeValuesMut { vals: &mut self.vals, kids: &self.kids, c: c } }
    fn take_all_rev__(&mut self) -> (Vec<K>, Vec<V>) {
        let mut rk: Vec<K> = Vec::with_capacity(self.len);
        let mut rv: Vec<V> = Vec::with_capacity(self.len);
        if self.len > 0 {
            let mut stack: Vec<usize> = Vec::new();
            stack.push(self.root);
            while let Some(n) = stack.pop() {
                if self.kids[n].len() > 0 {
                    let ch = self.kids[n].pop().unwrap();
                    if self.keys[n].len() > 0 { stack.push(n); }
                    stack.push(ch);
                } else {
                    while let Some(k) = self.keys[n].pop() {
                        rk.push(k);
                        rv.push(self.vals[n].pop().unwrap());
                    }
                    if stack.len() > 0 {
                        let pn = stack[stack.len() - 1];
                        if self.keys[pn].len() > 0 {
                            rk.push(self.keys[pn].pop().unwrap());
                            rv.push(self.vals[pn].pop().unwrap());
                        }
                    }
                }
            }
        }
        self.clear();
        (rk, rv)
    }
    fn push_sorted_back__(&mut self, k: K, v: V) {
        if self.len == 0 {
            let _ = self.insert_at_leaf__(BT_NONE__, 0, k, v);
            return;
        }
        let mut n = self.root;
        while self.kids[n].len() > 0 { n = self.kids[n][self.kids[n].len() - 1]; }
        let idx = self.keys[n].len();
        let _ = self.insert_at_leaf__(n, idx, k, v);
    }
    pub fn into_iter(self) -> Owned<K, V> { let mut m = self; let (rk, rv) = m.take_all_rev__(); Owned { keys: rk, vals: rv } }
    pub fn into_keys(self) -> Vec<K> { let mut m = self; let (mut rk, _) = m.take_all_rev__(); rk.reverse(); rk }
    pub fn into_values(self) -> Vec<V> { let mut m = self; let (_, mut rv) = m.take_all_rev__(); rv.reverse(); rv }
    pub fn retain<F: FnMut(&K, &mut V) -> bool>(&mut self, f: F) {
        let (mut rk, mut rv) = self.take_all_rev__();
        while let Some(k) = rk.pop() {
            let mut v = rv.pop().unwrap();
            if f(&k, &mut v) { self.push_sorted_back__(k, v); }
        }
    }
    pub fn extend<I: Iterator<Item = (K, V)>>(&mut self, it: I) { let mut it = it; while let Some((k, v)) = it.next() { self.insert(k, v); } }
}
impl<K, V> Default for BTreeMap<K, V> { fn default() -> BTreeMap<K, V> { BTreeMap::new() } }
impl<K: Clone, V: Clone> Clone for BTreeMap<K, V> { fn clone(&self) -> BTreeMap<K, V> { BTreeMap { keys: self.keys.clone(), vals: self.vals.clone(), kids: self.kids.clone(), parent: self.parent.clone(), free: self.free.clone(), root: self.root, len: self.len } } }
impl<K: PartialEq, V: PartialEq> PartialEq for BTreeMap<K, V> {
    fn eq(&self, other: &BTreeMap<K, V>) -> bool {
        if self.len != other.len { return false; }
        let mut a = self.iter(); let mut b = other.iter();
        loop {
            match (a.next(), b.next()) {
                (Some((ak, av)), Some((bk, bv))) => { if *ak != *bk || *av != *bv { return false; } }
                (None, None) => { return true; }
                _ => { return false; }
            }
        }
    }
}
impl<K: Debug, V: Debug> Debug for BTreeMap<K, V> {
    fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> {
        let mut all = f.debug_map(); for (k, v) in self.iter() { all.entry(k, v); } all.finish()
    }
}
impl<K, V> FromIterator<(K, V)> for BTreeMap<K, V> { fn from_iter<I: Iterator<Item = (K, V)>>(it: I) -> BTreeMap<K, V> { let mut m: BTreeMap<K, V> = BTreeMap::new(); let mut it = it; while let Some((k, v)) = it.next() { m.insert(k, v); } m } }

pub struct TreePairs<K, V> { keys: &Vec<Vec<K>>, vals: &Vec<Vec<V>>, kids: &Vec<Vec<usize>>, c: TreeCursor__ }
impl<K, V> Iterator for TreePairs<K, V> {
    type Item = (&K, &V);
    fn next(&mut self) -> Option<(&K, &V)> {
        if self.c.done { return None; }
        let cur_len = self.keys[self.c.fnodes[self.c.flen - 1]].len();
        let (n, i) = self.c.step_front__(self.kids, cur_len);
        Some((&self.keys[n][i], &self.vals[n][i]))
    }
}
impl<K, V> DoubleEndedIterator for TreePairs<K, V> {
    fn next_back(&mut self) -> Option<(&K, &V)> {
        if self.c.done { return None; }
        let (n, i, leaf) = self.c.step_back_begin__(self.kids);
        if leaf != BT_NONE__ { self.c.push_back__(leaf, self.keys[leaf].len() - 1); }
        Some((&self.keys[n][i], &self.vals[n][i]))
    }
}
impl<K, V> TreePairs<K, V> { pub fn len(&self) -> usize { self.c.count_keys__(self.keys, self.kids) } }

pub struct TreePairsMut<K, V> { keys: &Vec<Vec<K>>, vals: &mut Vec<Vec<V>>, kids: &Vec<Vec<usize>>, c: TreeCursor__ }
impl<K, V> Iterator for TreePairsMut<K, V> {
    type Item = (&K, &mut V);
    fn next(&mut self) -> Option<(&K, &mut V)> {
        if self.c.done { return None; }
        let cur_len = self.keys[self.c.fnodes[self.c.flen - 1]].len();
        let (n, i) = self.c.step_front__(self.kids, cur_len);
        Some((&self.keys[n][i], &mut self.vals[n][i]))
    }
}
impl<K, V> DoubleEndedIterator for TreePairsMut<K, V> {
    fn next_back(&mut self) -> Option<(&K, &mut V)> {
        if self.c.done { return None; }
        let (n, i, leaf) = self.c.step_back_begin__(self.kids);
        if leaf != BT_NONE__ { self.c.push_back__(leaf, self.keys[leaf].len() - 1); }
        Some((&self.keys[n][i], &mut self.vals[n][i]))
    }
}
impl<K, V> TreePairsMut<K, V> { pub fn len(&self) -> usize { self.c.count_keys__(self.keys, self.kids) } }

pub struct TreeKeys<K> { keys: &Vec<Vec<K>>, kids: &Vec<Vec<usize>>, c: TreeCursor__ }
impl<K> Iterator for TreeKeys<K> {
    type Item = &K;
    fn next(&mut self) -> Option<&K> {
        if self.c.done { return None; }
        let cur_len = self.keys[self.c.fnodes[self.c.flen - 1]].len();
        let (n, i) = self.c.step_front__(self.kids, cur_len);
        Some(&self.keys[n][i])
    }
}
impl<K> DoubleEndedIterator for TreeKeys<K> {
    fn next_back(&mut self) -> Option<&K> {
        if self.c.done { return None; }
        let (n, i, leaf) = self.c.step_back_begin__(self.kids);
        if leaf != BT_NONE__ { self.c.push_back__(leaf, self.keys[leaf].len() - 1); }
        Some(&self.keys[n][i])
    }
}
impl<K> TreeKeys<K> { pub fn len(&self) -> usize { self.c.count_keys__(self.keys, self.kids) } }

pub struct TreeValues<V> { vals: &Vec<Vec<V>>, kids: &Vec<Vec<usize>>, c: TreeCursor__ }
impl<V> Iterator for TreeValues<V> {
    type Item = &V;
    fn next(&mut self) -> Option<&V> {
        if self.c.done { return None; }
        let cur_len = self.vals[self.c.fnodes[self.c.flen - 1]].len();
        let (n, i) = self.c.step_front__(self.kids, cur_len);
        Some(&self.vals[n][i])
    }
}
impl<V> DoubleEndedIterator for TreeValues<V> {
    fn next_back(&mut self) -> Option<&V> {
        if self.c.done { return None; }
        let (n, i, leaf) = self.c.step_back_begin__(self.kids);
        if leaf != BT_NONE__ { self.c.push_back__(leaf, self.vals[leaf].len() - 1); }
        Some(&self.vals[n][i])
    }
}
impl<V> TreeValues<V> { pub fn len(&self) -> usize { self.c.rem } }

pub struct TreeValuesMut<V> { vals: &mut Vec<Vec<V>>, kids: &Vec<Vec<usize>>, c: TreeCursor__ }
impl<V> Iterator for TreeValuesMut<V> {
    type Item = &mut V;
    fn next(&mut self) -> Option<&mut V> {
        if self.c.done { return None; }
        let cur_len = self.vals[self.c.fnodes[self.c.flen - 1]].len();
        let (n, i) = self.c.step_front__(self.kids, cur_len);
        Some(&mut self.vals[n][i])
    }
}
impl<V> DoubleEndedIterator for TreeValuesMut<V> {
    fn next_back(&mut self) -> Option<&mut V> {
        if self.c.done { return None; }
        let (n, i, leaf) = self.c.step_back_begin__(self.kids);
        if leaf != BT_NONE__ { self.c.push_back__(leaf, self.vals[leaf].len() - 1); }
        Some(&mut self.vals[n][i])
    }
}
impl<V> TreeValuesMut<V> { pub fn len(&self) -> usize { self.c.rem } }

pub struct TreeOccupiedEntry<K, V> { m: &mut BTreeMap<K, V>, node: usize, idx: usize }
//@name std::collections::btree_map::OccupiedEntry TreeOccupiedEntry
impl<K, V> TreeOccupiedEntry<K, V> {
    pub fn key(&self) -> &K { &self.m.keys[self.node][self.idx] }
    pub fn get(&self) -> &V { &self.m.vals[self.node][self.idx] }
    pub fn get_mut(&mut self) -> &mut V { &mut self.m.vals[self.node][self.idx] }
    pub fn into_mut(self) -> &mut V { &mut self.m.vals[self.node][self.idx] }
    pub fn insert(&mut self, v: V) -> V { mem__replace(&mut self.m.vals[self.node][self.idx], v) }
    pub fn remove(self) -> V { let (_, v) = self.m.remove_at__(self.node, self.idx); v }
    pub fn remove_entry(self) -> (K, V) { self.m.remove_at__(self.node, self.idx) }
}
pub struct TreeVacantEntry<K, V> { m: &mut BTreeMap<K, V>, k: K }
//@name std::collections::btree_map::VacantEntry TreeVacantEntry
impl<K, V> TreeVacantEntry<K, V> {
    pub fn key(&self) -> &K { &self.k }
    pub fn into_key(self) -> K { self.k }
    pub fn insert(self, v: V) -> &mut V { let TreeVacantEntry { m, k } = self; let (node, idx) = m.insert_new__(k, v); &mut m.vals[node][idx] }
    pub fn insert_entry(self, v: V) -> TreeOccupiedEntry<K, V> { let TreeVacantEntry { m, k } = self; let (node, idx) = m.insert_new__(k, v); TreeOccupiedEntry { m: m, node: node, idx: idx } }
}
pub enum TreeEntry<K, V> { Occupied(TreeOccupiedEntry<K, V>), Vacant(TreeVacantEntry<K, V>) }
//@name std::collections::btree_map::Entry TreeEntry
impl<K, V> TreeEntry<K, V> {
    pub fn key(&self) -> &K { match self { TreeEntry::Occupied(e) => e.key(), TreeEntry::Vacant(e) => e.key() } }
    pub fn or_insert(self, v: V) -> &mut V { match self { TreeEntry::Occupied(e) => e.into_mut(), TreeEntry::Vacant(e) => e.insert(v) } }
    pub fn or_insert_with<F: FnMut() -> V>(self, f: F) -> &mut V { match self { TreeEntry::Occupied(e) => e.into_mut(), TreeEntry::Vacant(e) => { let TreeVacantEntry { m, k } = e; let (node, idx) = m.add_entered__(k, f()); &mut m.vals[node][idx] } } }
    pub fn or_insert_with_key<F: FnMut(&K) -> V>(self, f: F) -> &mut V { match self { TreeEntry::Occupied(e) => e.into_mut(), TreeEntry::Vacant(e) => { let TreeVacantEntry { m, k } = e; let v = f(&k); let (node, idx) = m.add_entered__(k, v); &mut m.vals[node][idx] } } }
    pub fn or_default(self) -> &mut V { match self { TreeEntry::Occupied(e) => e.into_mut(), TreeEntry::Vacant(e) => e.insert(Default::default()) } }
    pub fn and_modify<F: FnMut(&mut V)>(self, f: F) -> TreeEntry<K, V> { match self { TreeEntry::Occupied(mut e) => { f(e.get_mut()); TreeEntry::Occupied(e) } TreeEntry::Vacant(e) => TreeEntry::Vacant(e) } }
    pub fn insert_entry(self, v: V) -> TreeOccupiedEntry<K, V> { match self { TreeEntry::Occupied(mut e) => { e.insert(v); e } TreeEntry::Vacant(e) => e.insert_entry(v) } }
}

pub struct BTreeSet<T> { m: BTreeMap<T, ()> }
impl<T> BTreeSet<T> {
    pub fn range__(&self, from: Option<T>, to: Option<T>, closed: bool) -> TreeKeys<T> { let c = self.m.range_cursor__(from, to, closed); TreeKeys { keys: &self.m.keys, kids: &self.m.kids, c: c } }
    pub fn range(&self, bounds: (Bound<T>, Bound<T>)) -> TreeKeys<T> { let (from, to) = bounds; let c = self.m.range_cursor_bounds__(from, to); TreeKeys { keys: &self.m.keys, kids: &self.m.kids, c: c } }
    pub fn new() -> BTreeSet<T> { BTreeSet { m: BTreeMap::new() } }
    pub fn from(it: Vec<T>) -> BTreeSet<T> { let mut s: BTreeSet<T> = BTreeSet::new(); for x in it { s.insert(x); } s }
    pub fn len(&self) -> usize { self.m.len() }
    pub fn is_empty(&self) -> bool { self.m.len() == 0 }
    pub fn clear(&mut self) { self.m.clear(); }
    pub fn insert(&mut self, x: T) -> bool { self.m.insert(x, ()).is_none() }
    pub fn contains<Q: Sorted__<T>>(&self, x: &Q) -> bool { self.m.contains_key(x) }
    pub fn get<Q: Sorted__<T>>(&self, x: &Q) -> Option<&T> { match self.m.get_key_value(x) { Some((k, _)) => Some(k), None => None } }
    pub fn take<Q: Sorted__<T>>(&mut self, x: &Q) -> Option<T> { match self.m.remove_entry(x) { Some((k, _)) => Some(k), None => None } }
    pub fn replace(&mut self, x: T) -> Option<T> { self.m.replace_key__(x, ()) }
    pub fn remove<Q: Sorted__<T>>(&mut self, x: &Q) -> bool { self.m.remove(x).is_some() }
    pub fn first(&self) -> Option<&T> { match self.m.first_key_value() { Some((k, _)) => Some(k), None => None } }
    pub fn last(&self) -> Option<&T> { match self.m.last_key_value() { Some((k, _)) => Some(k), None => None } }
    pub fn pop_first(&mut self) -> Option<T> { match self.m.pop_first() { Some((k, _)) => Some(k), None => None } }
    pub fn pop_last(&mut self) -> Option<T> { match self.m.pop_last() { Some((k, _)) => Some(k), None => None } }
    pub fn iter(&self) -> TreeKeys<T> { self.m.keys() }
    pub fn into_iter(self) -> Vec<T> { let BTreeSet { m } = self; m.into_keys() }
    pub fn extend<I: Iterator<Item = T>>(&mut self, it: I) { let mut it = it; while let Some(x) = it.next() { self.insert(x); } }
    pub fn retain<F: FnMut(&T) -> bool>(&mut self, f: F) {
        let (mut rk, _) = self.m.take_all_rev__();
        while let Some(k) = rk.pop() { if f(&k) { self.m.push_sorted_back__(k, ()); } }
    }
    pub fn difference(&self, other: &BTreeSet<T>) -> Vec<&T> { let mut all = Vec::new(); for x in self.iter() { if !other.contains(x) { all.push(x); } } all }
    pub fn intersection(&self, other: &BTreeSet<T>) -> Vec<&T> { let mut all = Vec::new(); for x in self.iter() { if other.contains(x) { all.push(x); } } all }
    pub fn union(&self, other: &BTreeSet<T>) -> Vec<&T> { self.merged__(other, true) }
    pub fn symmetric_difference(&self, other: &BTreeSet<T>) -> Vec<&T> { self.merged__(other, false) }
    pub fn merged__(&self, other: &BTreeSet<T>, both: bool) -> Vec<&T> {
        let mut all: Vec<&T> = Vec::new();
        let mut ia = self.iter(); let mut ib = other.iter();
        let mut na = ia.next(); let mut nb = ib.next();
        loop {
            match (na, nb) {
                (Some(a), Some(b)) => {
                    match Ord::cmp(a, b) {
                        Ordering::Less => { all.push(a); na = ia.next(); nb = Some(b); }
                        Ordering::Greater => { all.push(b); na = Some(a); nb = ib.next(); }
                        Ordering::Equal => { if both { all.push(a); } na = ia.next(); nb = ib.next(); }
                    }
                }
                (Some(a), None) => { all.push(a); na = ia.next(); nb = None; }
                (None, Some(b)) => { all.push(b); na = None; nb = ib.next(); }
                (None, None) => { break; }
            }
        }
        all
    }
    pub fn is_subset(&self, other: &BTreeSet<T>) -> bool { if self.len() > other.len() { return false; } for x in self.iter() { if !other.contains(x) { return false; } } true }
    pub fn is_superset(&self, other: &BTreeSet<T>) -> bool { other.is_subset(self) }
    pub fn is_disjoint(&self, other: &BTreeSet<T>) -> bool { for x in self.iter() { if other.contains(x) { return false; } } true }
}
impl<T: Clone> BitAnd for &BTreeSet<T> { type Output = BTreeSet<T>; fn bitand(self, other: &BTreeSet<T>) -> BTreeSet<T> { let mut s: BTreeSet<T> = BTreeSet::new(); for x in self.intersection(other) { s.insert((*x).clone()); } s } }
impl<T: Clone> BitOr for &BTreeSet<T> { type Output = BTreeSet<T>; fn bitor(self, other: &BTreeSet<T>) -> BTreeSet<T> { let mut s: BTreeSet<T> = BTreeSet::new(); for x in self.union(other) { s.insert((*x).clone()); } s } }
impl<T: Clone> BitXor for &BTreeSet<T> { type Output = BTreeSet<T>; fn bitxor(self, other: &BTreeSet<T>) -> BTreeSet<T> { let mut s: BTreeSet<T> = BTreeSet::new(); for x in self.symmetric_difference(other) { s.insert((*x).clone()); } s } }
impl<T: Clone> Sub for &BTreeSet<T> { type Output = BTreeSet<T>; fn sub(self, other: &BTreeSet<T>) -> BTreeSet<T> { let mut s: BTreeSet<T> = BTreeSet::new(); for x in self.difference(other) { s.insert((*x).clone()); } s } }
impl<T> Default for BTreeSet<T> { fn default() -> BTreeSet<T> { BTreeSet::new() } }
impl<T: Clone> Clone for BTreeSet<T> { fn clone(&self) -> BTreeSet<T> { BTreeSet { m: self.m.clone() } } }
impl<T: PartialEq> PartialEq for BTreeSet<T> {
    fn eq(&self, other: &BTreeSet<T>) -> bool {
        if self.len() != other.len() { return false; }
        let mut a = self.iter(); let mut b = other.iter();
        loop {
            match (a.next(), b.next()) {
                (Some(x), Some(y)) => { if *x != *y { return false; } }
                (None, None) => { return true; }
                _ => { return false; }
            }
        }
    }
}
impl<T: Debug> Debug for BTreeSet<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { f.debug_set().entries(self.iter()).finish() } }
impl<T> FromIterator<T> for BTreeSet<T> { fn from_iter<I: Iterator<Item = T>>(it: I) -> BTreeSet<T> { let mut s: BTreeSet<T> = BTreeSet::new(); let mut it = it; while let Some(x) = it.next() { s.insert(x); } s } }

// Power-of-2 ring buffer: `buf.len()` is 0 or a power of 2 >= 8; occupied slots are `(head + i) & (buf.len() - 1)` for `0 <= i < len`.
fn deque_cap__(need: usize) -> usize {
    if need == 0 { return 0; }
    let mut n = 8usize;
    while n < need {
        if n > (usize::MAX >> 1) { panic!("capacity overflow"); }
        n *= 2;
    }
    n
}
pub struct VecDeque<T> { buf: Vec<Option<T>>, head: usize, len: usize }
impl<T> VecDeque<T> {
    pub fn new() -> VecDeque<T> { VecDeque { buf: Vec::new(), head: 0, len: 0 } }
    pub fn with_capacity(n: usize) -> VecDeque<T> {
        let cap = deque_cap__(n);
        let mut buf: Vec<Option<T>> = Vec::with_capacity(cap);
        for _ in 0..cap { buf.push(None); }
        VecDeque { buf: buf, head: 0, len: 0 }
    }
    pub fn from(it: Vec<T>) -> VecDeque<T> { let mut d: VecDeque<T> = VecDeque::with_capacity(it.len()); for x in it { d.push_back(x); } d }
    pub fn len(&self) -> usize { self.len }
    pub fn is_empty(&self) -> bool { self.len == 0 }
    pub fn capacity(&self) -> usize { self.buf.len() }
    pub fn clear(&mut self) {
        if self.len == 0 { self.head = 0; return; }
        let mask = self.buf.len() - 1;
        for i in 0..self.len { let _ = mem__replace(&mut self.buf[(self.head + i) & mask], None); }
        self.head = 0; self.len = 0;
    }
    fn grow__(&mut self) {
        let old_cap = self.buf.len();
        let new_cap = if old_cap == 0 { 8 } else {
            if old_cap > (usize::MAX >> 1) { panic!("capacity overflow"); }
            old_cap * 2
        };
        let mut next: Vec<Option<T>> = Vec::with_capacity(new_cap);
        if self.len > 0 {
            let mask = old_cap - 1;
            for i in 0..self.len { next.push(mem__replace(&mut self.buf[(self.head + i) & mask], None)); }
        }
        for _ in self.len..new_cap { next.push(None); }
        self.buf = next;
        self.head = 0;
    }
    pub fn push_back(&mut self, x: T) {
        if self.len == self.buf.len() { self.grow__(); }
        let mask = self.buf.len() - 1;
        let tail = (self.head + self.len) & mask;
        self.buf[tail] = Some(x);
        self.len += 1;
    }
    pub fn push_front(&mut self, x: T) {
        if self.len == self.buf.len() { self.grow__(); }
        let mask = self.buf.len() - 1;
        self.head = self.head.wrapping_sub(1) & mask;
        self.buf[self.head] = Some(x);
        self.len += 1;
    }
    pub fn pop_back(&mut self) -> Option<T> {
        if self.len == 0 { return None; }
        self.len -= 1;
        let mask = self.buf.len() - 1;
        let tail = (self.head + self.len) & mask;
        mem__replace(&mut self.buf[tail], None)
    }
    pub fn pop_front(&mut self) -> Option<T> {
        if self.len == 0 { return None; }
        let x = mem__replace(&mut self.buf[self.head], None);
        let mask = self.buf.len() - 1;
        self.head = (self.head + 1) & mask;
        self.len -= 1;
        x
    }
    pub fn get(&self, i: usize) -> Option<&T> {
        if i < self.len { let mask = self.buf.len() - 1; as_ref__(&self.buf[(self.head + i) & mask]) } else { None }
    }
    pub fn get_mut(&mut self, i: usize) -> Option<&mut T> {
        if i < self.len { let mask = self.buf.len() - 1; as_mut__(&mut self.buf[(self.head + i) & mask]) } else { None }
    }
    pub fn front(&self) -> Option<&T> { self.get(0) }
    pub fn back(&self) -> Option<&T> { if self.len == 0 { None } else { self.get(self.len - 1) } }
    pub fn front_mut(&mut self) -> Option<&mut T> { self.get_mut(0) }
    pub fn back_mut(&mut self) -> Option<&mut T> { if self.len == 0 { None } else { self.get_mut(self.len - 1) } }
    pub fn remove(&mut self, i: usize) -> Option<T> {
        if i >= self.len { return None; }
        if i == 0 { return self.pop_front(); }
        if i + 1 == self.len { return self.pop_back(); }
        let mask = self.buf.len() - 1;
        let out = mem__replace(&mut self.buf[(self.head + i) & mask], None);
        if i < self.len - 1 - i {
            let mut k = i;
            while k > 0 {
                let dst = (self.head + k) & mask;
                let src = (self.head + k - 1) & mask;
                self.buf.swap(dst, src);
                k -= 1;
            }
            self.head = (self.head + 1) & mask;
        } else {
            let mut k = i;
            while k + 1 < self.len {
                let dst = (self.head + k) & mask;
                let src = (self.head + k + 1) & mask;
                self.buf.swap(dst, src);
                k += 1;
            }
        }
        self.len -= 1;
        out
    }
    pub fn truncate(&mut self, n: usize) { while self.len > n { let _ = self.pop_back(); } }
    pub fn extend<I: Iterator<Item = T>>(&mut self, it: I) { let mut it = it; while let Some(x) = it.next() { self.push_back(x); } }
    pub fn flat__(&mut self) {
        if self.head == 0 || self.len == 0 { self.head = 0; return; }
        let cap = self.buf.len();
        let mask = cap - 1;
        let mut next: Vec<Option<T>> = Vec::with_capacity(cap);
        for i in 0..self.len { next.push(mem__replace(&mut self.buf[(self.head + i) & mask], None)); }
        for _ in self.len..cap { next.push(None); }
        self.buf = next;
        self.head = 0;
    }
    pub fn drain__(&mut self, from: usize, to: usize, kind: usize) -> Vec<T> {
        let n = self.len; let end = if kind == 2 { n } else if kind == 1 { to + 1 } else { to };
        if from > end { panic!("slice index starts at {} but ends at {}", from, end); }
        if end > n { panic!("range end index {} out of range for slice of length {}", end, n); }
        let count = end - from;
        let mut out: Vec<T> = Vec::with_capacity(count);
        if count == 0 { return out; }
        if from == 0 {
            for _ in 0..count { match self.pop_front() { Some(x) => { out.push(x); } None => {} } }
            return out;
        }
        let mask = self.buf.len() - 1;
        for i in from..end {
            match mem__replace(&mut self.buf[(self.head + i) & mask], None) { Some(x) => { out.push(x); } None => {} }
        }
        if end == n {
            self.len = from;
            return out;
        }
        let tail_len = n - end;
        if from <= tail_len {
            let mut k = from;
            while k > 0 {
                k -= 1;
                let src = (self.head + k) & mask;
                let dst = (self.head + k + count) & mask;
                self.buf.swap(src, dst);
            }
            self.head = (self.head + count) & mask;
        } else {
            for k in 0..tail_len {
                let src = (self.head + end + k) & mask;
                let dst = (self.head + from + k) & mask;
                self.buf.swap(src, dst);
            }
        }
        self.len -= count;
        out
    }
    pub fn insert(&mut self, i: usize, x: T) {
        if i > self.len { panic!("index out of bounds"); }
        if i == 0 { self.push_front(x); return; }
        if i == self.len { self.push_back(x); return; }
        if self.len == self.buf.len() { self.grow__(); }
        let mask = self.buf.len() - 1;
        if i <= self.len - i {
            self.head = self.head.wrapping_sub(1) & mask;
            for k in 0..i {
                let dst = (self.head + k) & mask;
                let src = (self.head + k + 1) & mask;
                self.buf.swap(dst, src);
            }
            self.buf[(self.head + i) & mask] = Some(x);
        } else {
            let mut k = self.len;
            while k > i {
                let dst = (self.head + k) & mask;
                let src = (self.head + k - 1) & mask;
                self.buf.swap(dst, src);
                k -= 1;
            }
            self.buf[(self.head + i) & mask] = Some(x);
        }
        self.len += 1;
    }
    pub fn swap(&mut self, a: usize, b: usize) {
        if a >= self.len || b >= self.len { panic!("assertion failed: i < self.len()"); }
        let mask = self.buf.len() - 1;
        self.buf.swap((self.head + a) & mask, (self.head + b) & mask);
    }
    pub fn append(&mut self, other: &mut VecDeque<T>) { loop { match other.pop_front() { Some(x) => { self.push_back(x); } None => { break; } } } }
    pub fn split_off(&mut self, at: usize) -> VecDeque<T> {
        if at > self.len { panic!("`at` out of bounds"); }
        let take = self.len - at;
        let mut rest: VecDeque<T> = VecDeque::with_capacity(take);
        if take > 0 {
            let mask = self.buf.len() - 1;
            for i in at..self.len {
                match mem__replace(&mut self.buf[(self.head + i) & mask], None) { Some(x) => { rest.push_back(x); } None => {} }
            }
            self.len = at;
        }
        rest
    }
    pub fn rotate_left(&mut self, n: usize) {
        if n > self.len { panic!("assertion failed: n <= self.len()"); }
        if self.len <= 1 || n == 0 || n == self.len { return; }
        if self.len == self.buf.len() { self.head = (self.head + n) & (self.buf.len() - 1); return; }
        if n <= self.len - n {
            for _ in 0..n { match self.pop_front() { Some(x) => { self.push_back(x); } None => {} } }
        } else {
            for _ in 0..(self.len - n) { match self.pop_back() { Some(x) => { self.push_front(x); } None => {} } }
        }
    }
    pub fn rotate_right(&mut self, n: usize) {
        if n > self.len { panic!("assertion failed: n <= self.len()"); }
        if self.len <= 1 || n == 0 || n == self.len { return; }
        if self.len == self.buf.len() { self.head = self.head.wrapping_sub(n) & (self.buf.len() - 1); return; }
        if n <= self.len - n {
            for _ in 0..n { match self.pop_back() { Some(x) => { self.push_front(x); } None => {} } }
        } else {
            for _ in 0..(self.len - n) { match self.pop_front() { Some(x) => { self.push_back(x); } None => {} } }
        }
    }
    pub fn iter_mut(&mut self) -> QueuedMut<T> { let n = self.len; QueuedMut { d: self, i: 0, end: n } }
    pub fn iter(&self) -> Queued<T> { Queued { d: self, i: 0, end: self.len } }
    pub fn into_iter(self) -> Vec<T> { let mut d = self; d.all__() }
    pub fn all__(&mut self) -> Vec<T> { let mut all = Vec::with_capacity(self.len); loop { match self.pop_front() { Some(x) => { all.push(x); } None => { break; } } } all }
    pub fn retain<F: FnMut(&T) -> bool>(&mut self, f: F) {
        if self.len == 0 { return; }
        let mask = self.buf.len() - 1;
        let old_head = self.head;
        let old_len = self.len;
        let mut old_buf = mem__replace(&mut self.buf, Vec::new());
        self.head = 0;
        self.len = 0;
        for r in 0..old_len {
            let slot = (old_head + r) & mask;
            match mem__replace(&mut old_buf[slot], None) {
                Some(x) => { if f(&x) { self.push_back(x); } }
                None => {}
            }
        }
    }
}
impl<T> Index<usize> for VecDeque<T> { type Output = T; fn index(&self, i: usize) -> &T { match self.get(i) { Some(x) => x, None => { panic!("Out of bounds access"); } } } }
impl<T> IndexMut<usize> for VecDeque<T> { fn index_mut(&mut self, i: usize) -> &mut T { match self.get_mut(i) { Some(x) => x, None => { panic!("Out of bounds access"); } } } }
impl<T: Ord> VecDeque<T> { pub fn binary_search(&self, x: &T) -> Result<usize, usize> { self.binary_search_by(|y| y.cmp(x)) } }
impl<T> VecDeque<T> {
    pub fn binary_search_by<F: FnMut(&T) -> Ordering>(&self, f: F) -> Result<usize, usize> {
        let mut size = self.len(); if size == 0 { return Err(0); } let mut base = 0usize;
        while size > 1 { let half = size / 2; if !f(&self[base + half]).is_gt() { base += half; } size -= half; }
        let last = f(&self[base]); if last.is_eq() { Ok(base) } else if last.is_lt() { Err(base + 1) } else { Err(base) }
    }
    pub fn binary_search_by_key<B: Ord, F: FnMut(&T) -> B>(&self, key: &B, f: F) -> Result<usize, usize> { self.binary_search_by(|y| f(y).cmp(key)) }
    pub fn partition_point<P: FnMut(&T) -> bool>(&self, p: P) -> usize { let mut from = 0usize; let mut to = self.len(); while from < to { let mid = from + (to - from) / 2; if p(&self[mid]) { from = mid + 1; } else { to = mid; } } from }
}
impl<T: PartialEq> VecDeque<T> { pub fn contains(&self, x: &T) -> bool { for y in self.iter() { if *y == *x { return true; } } false } }
impl<T> Default for VecDeque<T> { fn default() -> VecDeque<T> { VecDeque::new() } }
impl<T: Clone> Clone for VecDeque<T> { fn clone(&self) -> VecDeque<T> { VecDeque { buf: self.buf.clone(), head: self.head, len: self.len } } }
impl<T: PartialEq> PartialEq for VecDeque<T> {
    fn eq(&self, other: &VecDeque<T>) -> bool {
        if self.len != other.len { return false; }
        if self.len == 0 { return true; }
        let smask = self.buf.len() - 1;
        let omask = other.buf.len() - 1;
        for i in 0..self.len {
            if self.buf[(self.head + i) & smask] != other.buf[(other.head + i) & omask] { return false; }
        }
        true
    }
}
impl<T: Debug> Debug for VecDeque<T> { fn fmt(&self, f: &mut Formatter) -> Result<(), FmtError> { let mut all: Vec<&T> = Vec::new(); for x in self.iter() { all.push(x); } f.write_str(&debug_like__(&all, &f.spec)) } }
impl<T> FromIterator<T> for VecDeque<T> { fn from_iter<I: Iterator<Item = T>>(it: I) -> VecDeque<T> { let mut d: VecDeque<T> = VecDeque::new(); let mut it = it; while let Some(x) = it.next() { d.push_back(x); } d } }
pub struct Queued<T> { d: &VecDeque<T>, i: usize, end: usize }
impl<T> Iterator for Queued<T> { type Item = &T; fn next(&mut self) -> Option<&T> { if self.i >= self.end { return None; } self.i += 1; self.d.get(self.i - 1) } }
impl<T> DoubleEndedIterator for Queued<T> { fn next_back(&mut self) -> Option<&T> { if self.i >= self.end { return None; } self.end -= 1; self.d.get(self.end) } }
impl<T> Queued<T> { pub fn len(&self) -> usize { self.end - self.i } }
pub struct QueuedMut<T> { d: &mut VecDeque<T>, i: usize, end: usize }
impl<T> Iterator for QueuedMut<T> { type Item = &mut T; fn next(&mut self) -> Option<&mut T> { if self.i >= self.end { return None; } self.i += 1; self.d.get_mut(self.i - 1) } }

//@mod std::f64::consts
pub const f64__PI: f64 = 3.14159265358979323846264338327950288;
pub const f64__TAU: f64 = 6.28318530717958647692528676655900577;
pub const f64__E: f64 = 2.71828182845904523536028747135266250;
pub const f64__SQRT_2: f64 = 1.41421356237309504880168872420969808;
pub const f64__LN_2: f64 = 0.693147180559945309417232121458176568;
pub const f64__LN_10: f64 = 2.30258509299404568401799145468436421;
pub const f64__FRAC_PI_2: f64 = 1.57079632679489661923132169163975144;
pub const f64__FRAC_PI_3: f64 = 1.04719755119659774615421446109316763;
pub const f64__FRAC_PI_4: f64 = 0.785398163397448309615660845819875721;
pub const f64__FRAC_PI_6: f64 = 0.52359877559829887307710723054658381;
pub const f64__FRAC_PI_8: f64 = 0.39269908169872415480783042290993786;
pub const f64__FRAC_1_PI: f64 = 0.318309886183790671537767526745028724;
pub const f64__FRAC_2_PI: f64 = 0.636619772367581343075535053490057448;
pub const f64__FRAC_1_SQRT_2: f64 = 0.707106781186547524400844362104849039;
pub const f64__LOG2_E: f64 = 1.44269504088896340735992468100189214;
pub const f64__LOG10_E: f64 = 0.434294481903251827651128918916605082;
pub const f64__LOG2_10: f64 = 3.32192809488736234787031942948939018;
pub const f64__LOG10_2: f64 = 0.301029995663981195213738894724493027;

//@mod std::f32::consts
pub const f32__PI: f32 = 3.14159265358979323846264338327950288;
pub const f32__TAU: f32 = 6.28318530717958647692528676655900577;
pub const f32__E: f32 = 2.71828182845904523536028747135266250;
pub const f32__SQRT_2: f32 = 1.41421356237309504880168872420969808;
pub const f32__LN_2: f32 = 0.693147180559945309417232121458176568;
pub const f32__LN_10: f32 = 2.30258509299404568401799145468436421;
pub const f32__FRAC_PI_2: f32 = 1.57079632679489661923132169163975144;
pub const f32__FRAC_PI_3: f32 = 1.04719755119659774615421446109316763;
pub const f32__FRAC_PI_4: f32 = 0.785398163397448309615660845819875721;
pub const f32__FRAC_PI_6: f32 = 0.52359877559829887307710723054658381;
pub const f32__FRAC_PI_8: f32 = 0.39269908169872415480783042290993786;
pub const f32__FRAC_1_PI: f32 = 0.318309886183790671537767526745028724;
pub const f32__FRAC_2_PI: f32 = 0.636619772367581343075535053490057448;
pub const f32__FRAC_1_SQRT_2: f32 = 0.707106781186547524400844362104849039;
pub const f32__LOG2_E: f32 = 1.44269504088896340735992468100189214;
pub const f32__LOG10_E: f32 = 0.434294481903251827651128918916605082;
pub const f32__LOG2_10: f32 = 3.32192809488736234787031942948939018;
pub const f32__LOG10_2: f32 = 0.301029995663981195213738894724493027;

//@mod std::borrow
pub trait Borrow<T> { fn borrow(&self) -> &T; }
impl<T> Borrow<T> for T { fn borrow(&self) -> &T { self } }
impl<T> Borrow<T> for &T { fn borrow(&self) -> &T { *self } }
impl<T> Borrow<[T]> for Vec<T> { fn borrow(&self) -> &[T] { self } }
impl Borrow<str> for String { fn borrow(&self) -> &str { self } }
pub struct Cow<T> { of: T }
pub fn borrow__cow_borrowed<T: Clone>(x: &T) -> T { x.clone() }
pub fn borrow__cow_owned<T>(x: T) -> T { x }
// A `Cow` is what it would own, so that is what is changed, too.
pub trait InCow__ { fn to_mut(&mut self) -> &mut Self; }
impl<T> InCow__ for T { fn to_mut(&mut self) -> &mut T { self } }
pub trait IntoCow__ { type Out; fn cow__(self) -> Self::Out; }
impl IntoCow__ for String { type Out = String; fn cow__(self) -> String { self } }
impl IntoCow__ for &String { type Out = String; fn cow__(self) -> String { self.to_string() } }
impl<T> IntoCow__ for Vec<T> { type Out = Vec<T>; fn cow__(self) -> Vec<T> { self } }
pub fn borrow__cow_from<T: IntoCow__>(x: T) -> <T as IntoCow__>::Out { IntoCow__::cow__(x) }
