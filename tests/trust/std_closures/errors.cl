use std::collections::*;
use std::error::Error;
use std::sync::mpsc;
use std::thread;
#[derive(Debug)]
struct E;
impl std::fmt::Display for E {
    fn fmt(&self, f: &mut std::fmt::Formatter) -> std::fmt::Result {
        f.write_str("e")
    }
}
impl Error for E {}
fn num(b: bool) -> Result<i32, E> {
    if b {
        Ok(1)
    } else {
        Err(E)
    }
}
fn t0() {
    let r: Result<(), Box<dyn Error>> = (|| {
        num(true)?;
        num(false)?;
        Ok(())
    })();
    println!("{}", r.unwrap_err());
}
fn t1() {
    let f = || {
        num(true)?;
        num(false)?;
        Ok(())
    };
    let r: Result<(), Box<dyn Error>> = f();
    println!("{}", r.unwrap_err());
}
fn t2() {
    let r: Result<Vec<i32>, Box<dyn Error>> = vec![true, false].into_iter().map(|b| Ok(num(b)?)).collect();
    println!("{}", r.unwrap_err());
}
fn t3() {
    let r: Result<Vec<i32>, Box<dyn Error>> = vec![true, false].into_iter().map(|b| num(b).map_err(|e| e.into())).collect();
    println!("{}", r.unwrap_err());
}
fn t4() {
    let r: Result<i32, Box<dyn Error>> = num(false).map_err(Into::into);
    println!("{}", r.unwrap_err());
}
fn t5() {
    let r: Result<i32, Box<dyn Error>> = num(false).map_err(Box::from);
    println!("{}", r.unwrap_err());
}
fn t6() {
    let r: Result<i32, Box<dyn Error>> = num(false).map_err(Box::<dyn Error>::from);
    println!("{}", r.unwrap_err());
}
fn t7() {
    let r: Result<i32, Box<dyn Error>> = num(false).map_err(|e| Box::new(e) as Box<dyn Error>);
    println!("{}", r.unwrap_err());
}
fn t8() {
    let (tx, rx) = mpsc::channel::<Result<i32, String>>();
    tx.send(Ok(1)).unwrap();
    drop(tx);
    println!("{:?}", rx.iter().collect::<Result<Vec<_>, _>>());
}
fn t9() {
    let (tx, rx) = mpsc::channel::<Result<i32, String>>();
    tx.send(Ok(1)).unwrap();
    drop(tx);
    println!("{:?}", rx.iter().map(|x| x).collect::<Result<Vec<_>, _>>());
}
fn t10() {
    let v = vec![1, 2, 3];
    println!("{}", v.iter().sum::<i32>());
}
fn t11() {
    let v = vec![1, 2, 3];
    let n = v.iter().sum::<i32>();
    let m: i32 = n;
    println!("{}", m);
}
fn t12() {
    let v = vec![1, 2, 3];
    let h = thread::spawn(move || v.iter().sum::<i32>());
    println!("{}", h.join().unwrap());
}
fn t13() {
    let v = vec![1, 2, 3];
    let m: u8 = v.iter().sum();
    println!("{}", m);
}
fn t14() {
    let v = vec![1.5, 2.0];
    println!("{}", v.iter().map(|x| x * 2.0).sum::<f32>());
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
    println!("-- 13");
    t13();
    println!("-- 14");
    t14();
}
