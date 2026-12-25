use std::sync::{self, Arc};
use std::sync::atomic::{AtomicBool, Ordering};
use std::task::{self, broadcast, mpsc, watch, Mutex as TaskMutex, RwLock as TaskRwLock, Semaphore};
use std::time::{Duration, sleep_ms};

struct Custom { n: i32, s: String }
impl Clone for Custom {
    fn clone(&self) -> Custom { Custom { n: self.n + 100, s: self.s.clone() } }
}

struct Plain { n: i32 }
impl Clone for Plain {
    fn clone(&self) -> Plain { Plain { n: self.n + 10 } }
}

async fn main() {
    // 1: Arc<Semaphore> and Arc<MpscSender> shared across tasks with panic + try_unwrap
    {
        let sem = Arc::new(Semaphore::new(4));
        let mut hs = Vec::new();
        for i in 0..6 {
            let s = sem.clone();
            hs.push(task::spawn(async move {
                if i == 2 { panic!("sem task boom"); }
                let _p = s.acquire().await.unwrap();
                i
            }));
        }
        let mut sum = 0; let mut errs = 0;
        for h in hs { match h.await { Ok(v) => sum += v, Err(_) => errs += 1 } }
        let inner = Arc::try_unwrap(sem).unwrap();
        println!("1_arc_sem: avail={} sum={} errs={}", inner.available_permits(), sum, errs);

        let (tx, mut rx) = mpsc::channel::<i64>(16);
        let atx = Arc::new(tx);
        let mut hs2 = Vec::new();
        for i in 0..5 {
            let t = atx.clone();
            hs2.push(task::spawn(async move {
                if i == 1 { panic!("tx task boom"); }
                t.send(i).await.unwrap();
            }));
        }
        for h in hs2 { let _ = h.await; }
        drop(atx);
        let mut got = Vec::new();
        while let Some(v) = rx.recv().await { got.push(v); }
        got.sort();
        println!("1_arc_tx: {:?}", got);
    }

    // 2: mpsc bounded channel closed() does not stall sends or steal wakeups
    {
        let (tx, mut rx) = mpsc::channel::<i64>(1);
        let txw = tx.clone();
        let watcher = task::spawn(async move { txw.closed().await; "closed" });
        sleep_ms(20).await;
        tx.send(10).await.unwrap();
        let tx2 = tx.clone();
        let sender = task::spawn(async move { tx2.send(20).await.unwrap(); "sent20" });
        sleep_ms(20).await;
        let a = rx.recv().await.unwrap();
        let s = task::timeout(Duration::from_millis(500), sender).await.unwrap().unwrap();
        let b = rx.recv().await.unwrap();
        drop(rx);
        let w = task::timeout(Duration::from_millis(500), watcher).await.unwrap().unwrap();
        println!("2_mpsc_closed: {} {} {} {}", a, b, s, w);
    }

    // 3: cancelled TaskMutex / TaskRwLock never returns an unlocked guard; blocking_lock waits
    {
        let m = Arc::new(TaskMutex::new(10i64));
        let m2 = m.clone();
        let holder = m.lock();
        let mut r1 = false;
        let t1 = task::timeout(Duration::from_millis(40), async { let mut g = m2.lock().await; *g = 99; r1 = true; });
        let mut r2 = false;
        let t2 = task::timeout(Duration::from_millis(40), async { let mut g = m2.lock(); *g = 88; r2 = true; });
        let r3 = Arc::new(AtomicBool::new(false));
        let m3 = m.clone(); let r3c = r3.clone();
        let h3 = task::spawn(async move { let mut g = m3.lock(); *g = 77; r3c.store(true, Ordering::SeqCst); });
        sleep_ms(25).await;
        h3.abort();
        let _ = h3.await;
        let r4 = Arc::new(AtomicBool::new(false));
        let m4 = m.clone(); let r4c = r4.clone();
        let h4 = task::spawn(async move { let mut g = m4.blocking_lock(); *g = 42; r4c.store(true, Ordering::SeqCst); });
        sleep_ms(25).await;
        h4.abort();
        sleep_ms(25).await;
        let held_r4 = r4.load(Ordering::SeqCst);
        let held_val = *holder;
        drop(holder);
        let _ = h4.await;
        println!("3_mutex: {} {} {} {} {} {} {} {}", t1.is_err(), r1, t2.is_err(), r2, r3.load(Ordering::SeqCst), held_r4, held_val, *m.lock());

        let rw = Arc::new(TaskRwLock::new(5i64));
        let rw2 = rw.clone();
        let wh = rw.write();
        let mut rr = false;
        let rt = task::timeout(Duration::from_millis(40), async { let g = rw2.read(); let _ = *g; rr = true; });
        drop(wh);
        let rh = rw.read();
        let mut wr = false;
        let wt = task::timeout(Duration::from_millis(40), async { let mut g = rw2.write(); *g = 55; wr = true; });
        let rval = *rh;
        drop(rh);
        println!("3_rwlock: {} {} {} {} {}", rt.is_err(), rr, wt.is_err(), wr, rval);
    }

    // 17: reentrant low-level mutex_lock panics instead of returning unlocked
    {
        let m = sync::mutex_new();
        let h = task::spawn(async move { sync::mutex_lock(m); sync::mutex_lock(m); 1 });
        let err = h.await.is_err();
        sync::mutex_lock(m);
        sync::mutex_unlock(m);
        sync::mutex_drop(m);
        println!("17_reentrant: {}", err);
    }

    // 18: broadcast::recv and watch::borrow honor user impl Clone
    {
        let (tx, mut rx) = broadcast::channel::<Custom>(4);
        let _ = tx.send(Custom { n: 1, s: "hi".to_string() });
        let c = rx.try_recv().unwrap();
        let (wtx, wrx) = watch::channel(Custom { n: 2, s: "lo".to_string() });
        let w = wrx.borrow();
        drop(wtx);
        let (ptx, mut prx) = broadcast::channel::<Plain>(4);
        let _ = ptx.send(Plain { n: 5 });
        let pc = prx.try_recv().unwrap();
        let (pwtx, pwrx) = watch::channel(Plain { n: 7 });
        let pw = pwrx.borrow();
        drop(pwtx);
        println!("18_clone: {} {} {} {} {} {}", c.n, c.s, w.n, w.s, pc.n, pw.n);
    }
}
