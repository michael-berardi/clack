use std::borrow::Cow;
use std::collections::{BTreeMap, HashMap, HashSet, VecDeque};
use std::fmt::Write as _;
use std::sync::{mpsc, Arc, Condvar, Mutex, OnceLock, RwLock};
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::rc::Rc;
use std::cell::{Cell, RefCell};
use std::time::Duration;
use std::io::{self, BufRead, BufReader, Read, Seek, SeekFrom, Write};
use std::os::unix::net::{UnixListener, UnixStream};
use std::net::{TcpListener, TcpStream};

static COUNT: AtomicUsize = AtomicUsize::new(0);
static NAME: OnceLock<String> = OnceLock::new();

fn clean(s: &str) -> Cow<'_, str> { if s.contains(' ') { Cow::Owned(s.replace(' ', "_")) } else { Cow::Borrowed(s) } }

struct Shared { list: Mutex<Vec<i64>>, on: AtomicBool }

fn work(s: Arc<Shared>) { s.list.lock().unwrap().push(7); s.on.store(true, Ordering::SeqCst); }

fn sockets() -> io::Result<()> {
    let path = std::env::temp_dir().join(format!("cs-{}.sock", std::process::id()));
    let _ = std::fs::remove_file(&path);
    let l = UnixListener::bind(&path)?;
    let mut c = UnixStream::connect(&path)?;
    let (mut s, _) = l.accept()?;
    c.write_all(b"ping\n")?; c.flush()?;
    let mut r = BufReader::new(s.try_clone()?); let mut line = String::new(); r.read_line(&mut line)?;
    s.write_all(line.to_uppercase().as_bytes())?; drop(s); drop(r);
    let mut back = String::new(); c.read_to_string(&mut back)?; println!("{:?}", back);
    std::fs::remove_file(&path)?;
    let l = TcpListener::bind("127.0.0.1:0")?; let at = l.local_addr()?;
    let mut c = TcpStream::connect(at)?; c.set_read_timeout(Some(Duration::from_millis(500)))?;
    let (mut s, _) = l.accept()?; s.write_all(&[1, 2, 3])?; drop(s);
    let mut b = Vec::new(); c.read_to_end(&mut b)?; println!("{:?}", b);
    Ok(())
}

fn name() -> String { "n".to_string() }

fn main() {
    println!("{} {}", clean("a b"), clean("ab").into_owned());
    let mut out = String::new(); write!(out, "{}-{:02}", 1, 2).unwrap(); writeln!(out, "!").unwrap(); print!("{}", out);
    let shared = Arc::new(Shared { list: Mutex::new(vec![1]), on: AtomicBool::new(false) });
    work(Arc::clone(&shared)); println!("{:?} {} {}", shared.list.lock().unwrap(), shared.on.load(Ordering::Relaxed), Arc::strong_count(&shared));
    COUNT.fetch_add(2, Ordering::SeqCst); println!("{} {}", COUNT.load(Ordering::SeqCst), NAME.get_or_init(name));
    let (tx, rx) = mpsc::channel::<String>(); tx.send("m".into()).unwrap(); let t2 = tx.clone(); drop(tx); t2.send("n".to_string()).unwrap(); drop(t2);
    for m in rx { println!("{}", m); }
    let rw = RwLock::new(HashMap::new()); rw.write().unwrap().insert("k".to_string(), 1); println!("{:?}", rw.read().unwrap().get("k"));
    let rc = Rc::new(RefCell::new(vec![1])); rc.borrow_mut().push(2); println!("{:?} {}", rc.borrow(), Rc::strong_count(&rc));
    let c = Cell::new(1); c.set(c.get() + 1); println!("{}", c.get());
    let pair = (Mutex::new(false), Condvar::new()); let g = pair.0.lock().unwrap(); let (g, t) = pair.1.wait_timeout(g, Duration::from_millis(5)).unwrap(); println!("{} {}", *g, t.timed_out());
    let mut q: VecDeque<i32> = VecDeque::new(); q.push_back(1); q.push_front(0); println!("{:?}", q); println!("{:?}", q.pop_front());
    let mut m: BTreeMap<String, Vec<i32>> = BTreeMap::new(); m.entry("z".into()).or_default().push(1); m.entry("a".to_string()).or_insert_with(Vec::new).push(2); println!("{:?}", m);
    let mut seen = HashSet::new(); println!("{} {}", seen.insert("x"), seen.insert("x"));
    *m.entry("a".to_string()).or_default() = vec![9]; println!("{:?}", m.get("a"));
    let mut cur = io::Cursor::new(vec![1u8, 2, 3, 4]); cur.seek(SeekFrom::Start(2)).unwrap(); let mut b = [0u8; 2]; cur.read_exact(&mut b).unwrap(); println!("{:?}", b);
    if let Err(e) = std::fs::read_to_string("/no/such") { println!("{:?} {}", e.kind(), e); }
    sockets().unwrap();
}
