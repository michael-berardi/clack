use std::io::ErrorKind;
use std::net::{TcpListener, TcpStream};
use std::os::unix::net::UnixStream;
use std::sync::{mpsc, Arc, Condvar, LazyLock, Mutex, OnceLock, RwLock};
use std::thread;
use std::time::Duration;

static LAZY_PANIC: LazyLock<i64> = LazyLock::new(|| -> i64 {
    panic!("lazy init failed");
});

static LAZY_WAIT_PANIC: LazyLock<i64> = LazyLock::new(|| -> i64 {
    thread::sleep(Duration::from_millis(25));
    panic!("slow lazy fail");
});

static LAZY_OK: LazyLock<i64> = LazyLock::new(|| -> i64 { 42 });

fn main() {
    // 4: mpsc::Receiver::into_iter keeps buffered messages after block and closes on break
    {
        let (tx, rx) = mpsc::channel::<i32>();
        tx.send(10).unwrap();
        tx.send(20).unwrap();
        let it = {
            let r = rx;
            r.into_iter()
        };
        let while_alive = tx.send(30).is_ok();
        drop(tx);
        let mut got = Vec::new();
        for x in it { got.push(x); }
        println!("4_block: alive={} got={:?}", while_alive, got);
    }
    {
        let (tx, rx) = mpsc::channel::<i32>();
        tx.send(10).unwrap();
        tx.send(20).unwrap();
        let mut first = 0;
        for x in rx { first = x; break; }
        println!("4_break: first={} send_ok={}", first, tx.send(30).is_ok());
    }
    {
        let (tx, rx) = mpsc::channel::<i32>();
        tx.send(1).unwrap();
        tx.send(2).unwrap();
        for _ in rx.iter() { break; }
        let after_iter = tx.send(3).is_ok();
        for _ in rx.try_iter() { break; }
        let after_try_iter = tx.send(4).is_ok();
        println!("4_borrow_iter: {} {} {}", after_iter, after_try_iter, rx.recv().unwrap());
    }

    // 5: LazyLock poisons on panic instead of deadlocking
    {
        let r1 = thread::spawn(|| { let _ = *LAZY_PANIC; }).join().is_err();
        let r2 = thread::spawn(|| { let _ = *LAZY_PANIC; }).join().is_err();
        let h1 = thread::spawn(|| { let _ = *LAZY_WAIT_PANIC; });
        thread::sleep(Duration::from_millis(10));
        let h2 = thread::spawn(|| { let _ = *LAZY_WAIT_PANIC; });
        println!("5_lazy: {} {} {} {} ok={}", r1, r2, h1.join().is_err(), h2.join().is_err(), *LAZY_OK);
    }

    // 6: Condvar::wait and wait_timeout preserve Mutex poisoning
    {
        let pair = Arc::new((Mutex::new(false), Condvar::new()));
        let p2 = pair.clone();
        let h = thread::spawn(move || {
            let mut g = p2.0.lock().unwrap();
            while !*g { g = p2.1.wait(g).unwrap(); }
            panic!("boom after wait");
        });
        thread::sleep(Duration::from_millis(20));
        {
            let mut g = pair.0.lock().unwrap();
            *g = true;
            pair.1.notify_one();
        }
        let _ = h.join();
        println!("6_wait: poisoned={} lock_err={}", pair.0.is_poisoned(), pair.0.lock().is_err());
    }
    {
        let pair = Arc::new((Mutex::new(false), Condvar::new()));
        let p2 = pair.clone();
        let h = thread::spawn(move || {
            let mut g = p2.0.lock().unwrap();
            let (g2, _) = p2.1.wait_timeout(g, Duration::from_millis(20)).unwrap();
            g = g2;
            let _ = *g;
            panic!("boom after wait_timeout");
        });
        let _ = h.join();
        println!("6_wait_timeout: poisoned={} lock_err={}", pair.0.is_poisoned(), pair.0.lock().is_err());
    }

    // 7: sync_channel(0) rendezvous semantics
    {
        let (tx, rx) = mpsc::sync_channel::<i32>(0);
        let no_waiter_full = match tx.try_send(1) { Err(mpsc::TrySendError::Full(_)) => true, _ => false };
        let h = thread::spawn(move || rx.recv().unwrap());
        thread::sleep(Duration::from_millis(20));
        let with_waiter_ok = tx.try_send(7).is_ok();
        let got = h.join().unwrap();
        println!("7_try_send: no_waiter_full={} with_waiter_ok={} got={}", no_waiter_full, with_waiter_ok, got);
    }
    {
        let (tx, rx) = mpsc::sync_channel::<i32>(0);
        let h = thread::spawn(move || { thread::sleep(Duration::from_millis(20)); drop(rx); });
        let send_err = tx.send(9).is_err();
        h.join().unwrap();
        println!("7_send_drop: err={}", send_err);
    }

    // 8: OnceLock does not poison on initializer panic
    {
        let cell = Arc::new(OnceLock::<i32>::new());
        let c2 = cell.clone();
        let panicked = thread::spawn(move || { let _ = c2.get_or_init(|| -> i32 { panic!("once fail"); }); }).join().is_err();
        let val = *cell.get_or_init(|| 42);
        let set_err = cell.set(99).is_err();
        println!("8_oncelock: panicked={} val={} set_err={}", panicked, val, set_err);
    }

    // 13: TcpStream & UnixStream timeouts reject ZERO and saturate large durations
    {
        let listener = TcpListener::bind("127.0.0.1:0").unwrap();
        let addr = listener.local_addr().unwrap();
        let stream = TcpStream::connect(addr).unwrap();
        let tcp_r_zero = stream.set_read_timeout(Some(Duration::ZERO)).unwrap_err().kind() == ErrorKind::InvalidInput;
        let tcp_w_zero = stream.set_write_timeout(Some(Duration::ZERO)).unwrap_err().kind() == ErrorKind::InvalidInput;
        let tcp_r_max = stream.set_read_timeout(Some(Duration::from_secs(u64::MAX))).is_ok();
        let tcp_w_max = stream.set_write_timeout(Some(Duration::from_secs(u64::MAX))).is_ok();
        let (u1, _u2) = UnixStream::pair().unwrap();
        let unix_r_zero = u1.set_read_timeout(Some(Duration::ZERO)).unwrap_err().kind() == ErrorKind::InvalidInput;
        let unix_w_zero = u1.set_write_timeout(Some(Duration::ZERO)).unwrap_err().kind() == ErrorKind::InvalidInput;
        let unix_r_max = u1.set_read_timeout(Some(Duration::from_secs(u64::MAX))).is_ok();
        println!("13_timeouts: {} {} {} {} {} {} {}", tcp_r_zero, tcp_w_zero, tcp_r_max, tcp_w_max, unix_r_zero, unix_w_zero, unix_r_max);
    }

    // 14: Builder::spawn thread name visible immediately in parent and child
    {
        let mut ok = 0;
        for i in 0..20 {
            let nm = format!("w-{}", i);
            let h = thread::Builder::new().name(nm.clone()).spawn(|| {
                thread::current().name().unwrap_or("").to_string()
            }).unwrap();
            let p = h.thread().name().unwrap_or("").to_string();
            let c = h.join().unwrap();
            if p == nm && c == nm { ok += 1; }
        }
        println!("14_builder_name: {}/20", ok);
    }

    // 15: RwLock read/write + interior mutability
    {
        let rw = RwLock::new(vec![1i64, 2]);
        {
            let r = rw.read().unwrap();
            println!("15_read: len={} first={}", r.len(), r[0]);
        }
        {
            let mut w = rw.write().unwrap();
            w.push(3);
        }
        println!("15_after_write: {:?}", *rw.read().unwrap());
        let rm = RwLock::new(Mutex::new(10i64));
        {
            let r = rm.read().unwrap();
            *r.lock().unwrap() += 5;
        }
        println!("15_inner_mut: {}", *rm.read().unwrap().lock().unwrap());
    }
}
