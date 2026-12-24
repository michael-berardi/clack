use std::sync::*;
use std::thread;
#[derive(Debug, Clone)]
struct P {
    n: i32,
}
fn t0() {
    let (tx, rx) = mpsc::channel();
    tx.send((1, "a".to_string())).unwrap();
    drop(tx);
    let v: Vec<(i32, String)> = rx.iter().collect();
    println!("{:?}", v);
}
fn t1() {
    let (tx, rx) = mpsc::channel();
    {
        let tx = tx.clone();
        thread::spawn(move || {
            tx.send(1).unwrap();
        });
    }
    drop(tx);
    println!("{:?}", rx.recv());
}
fn t2() {
    let (tx, rx) = mpsc::channel();
    let t2 = tx.clone();
    thread::spawn(move || {
        t2.send(1).unwrap();
    });
    drop(tx);
    println!("{:?}", rx.recv());
}
fn t3() {
    let (tx, rx) = mpsc::channel();
    thread::spawn(move || {
        tx.send(1).unwrap();
    });
    println!("{:?}", rx.recv());
}
fn t4() {
    let (tx, rx) = mpsc::channel();
    thread::spawn(move || tx.send(1).unwrap());
    println!("{:?}", rx.recv());
}
fn t5() {
    let (tx, rx) = mpsc::channel();
    thread::spawn(move || {
        for p in vec![P { n: 1 }] {
            tx.send(p).unwrap();
        }
    });
    println!("{:?}", rx.recv());
}
fn t6() {
    let (tx, rx) = mpsc::channel::<P>();
    thread::spawn(move || {
        for p in vec![P { n: 1 }] {
            tx.send(p).unwrap();
        }
    });
    println!("{:?}", rx.recv());
}
fn t7() {
    let (tx, rx) = mpsc::sync_channel::<P>(1);
    thread::spawn(move || {
        for p in vec![P { n: 1 }] {
            tx.send(p).unwrap();
        }
    });
    println!("{:?}", rx.recv());
}
fn t8() {
    let (tx, rx) = mpsc::channel::<Box<dyn Fn(i32) -> i32 + Send>>();
    tx.send(Box::new(|x| x + 1)).unwrap();
    for f in rx.try_iter() {
        println!("{}", f(1));
    }
}
fn t9() {
    let (tx, rx) = mpsc::channel::<Box<dyn Fn(i32) -> i32 + Send>>();
    drop(tx);
    println!("{}", rx.recv().is_err());
}
fn t10() {
    let (tx, rx) = mpsc::channel::<Box<dyn FnOnce() + Send>>();
    let h = thread::spawn(move || {
        for f in rx {
            f();
        }
    });
    tx.send(Box::new(|| println!("job"))).unwrap();
    drop(tx);
    h.join().unwrap();
}
fn t11() {
    let (tx, rx) = mpsc::channel::<Option<P>>();
    tx.send(None).unwrap();
    tx.send(Some(P { n: 2 })).unwrap();
    println!("{:?} {:?}", rx.recv().unwrap(), rx.recv().unwrap().map(|p| p.n));
}
fn t12() {
    let (tx, rx) = mpsc::channel::<i32>();
    let rx = Arc::new(Mutex::new(rx));
    let hs: Vec<_> = (0..2)
        .map(|_| {
            let rx = Arc::clone(&rx);
            thread::spawn(move || {
                let mut n = 0;
                while let Ok(x) = rx.lock().unwrap().recv() {
                    n += x;
                }
                n
            })
        })
        .collect();
    for i in 0..5 {
        tx.send(i).unwrap();
    }
    drop(tx);
    println!("{}", hs.into_iter().map(|h| h.join().unwrap()).sum::<i32>());
}
fn main() {
    println!("-- 0");
    t0();
    println!("-- 1");
    t1();
    println!("-- 2");
    t2();
    println!("-- 3");
    t3();
    println!("-- 4");
    t4();
    println!("-- 5");
    t5();
    println!("-- 6");
    t6();
    println!("-- 7");
    t7();
    println!("-- 8");
    t8();
    println!("-- 9");
    t9();
    println!("-- 10");
    t10();
    println!("-- 11");
    t11();
    println!("-- 12");
    t12();
}
