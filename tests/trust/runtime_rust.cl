use std::collections::HashMap;
use std::env;
use std::fs;
use std::io::{self, Read};
use std::os::unix::process::CommandExt;
use std::process::{Command, Stdio};
use std::thread;
use std::time::Duration;

fn main() {
    // Finding 1: concurrent HashMap creation on startup
    let mut handles = Vec::new();
    for t in 0..4 {
        handles.push(thread::spawn(move || {
            let mut m = HashMap::new();
            m.insert("hello".to_string(), t);
            m.insert("world".to_string(), t + 10);
            *m.get("hello").unwrap() + *m.get("world").unwrap()
        }));
    }
    let mut sum = 0;
    for h in handles {
        sum += h.join().unwrap();
    }
    println!("sip_sum: {}", sum);

    // Finding 4: concurrent stdin().lock()
    let mut rhandles = Vec::new();
    for _ in 0..4 {
        rhandles.push(thread::spawn(|| {
            let mut total = 0usize;
            let mut buf = [0u8; 8];
            loop {
                let mut lock = io::stdin().lock();
                let n = lock.read(&mut buf).unwrap();
                if n == 0 {
                    break;
                }
                total += n;
            }
            total
        }));
    }
    let mut rtotal = 0usize;
    for h in rhandles {
        rtotal += h.join().unwrap();
    }
    println!("stdin_bytes: {}", rtotal);

    // Finding 5: non-NUL-terminated slices to std::fs, std::env, std::process
    let hosts_raw = String::from("/etc/hosts   ");
    let hosts = hosts_raw.trim();
    println!("fs_exists: {}", fs::metadata(hosts).is_ok());

    let key_raw = String::from("CLACK_RT_SAFETY_VAR   ");
    let val_raw = String::from("slice_ok   ");
    env::set_var(key_raw.trim(), val_raw.trim());
    println!("env_var: {:?}", env::var(key_raw.trim()).ok());

    let bin_raw = String::from("/bin/echo   ");
    let arg_raw = String::from("hello_slice   ");
    let out = Command::new(bin_raw.trim()).arg(arg_raw.trim()).output().unwrap();
    println!("cmd_out: {}", String::from_utf8(out.stdout).unwrap().trim());

    // Finding 9: valid remainders (overflow panics tested separately)
    println!("rem_ok: {} {}", -7i64 % 3i64, i64::MIN % 2i64);
    println!("rem128_ok: {} {}", -7i128 % 3i128, i128::MIN % 2i128);

    // Finding 11: CommandExt::exec failure preserves environ and returns error
    let err = Command::new("/nonexistent_clack_exec_bin_xyz")
        .env("CLACK_RT_SAFETY_VAR", "clobbered")
        .stdin(Stdio::piped())
        .exec();
    println!("exec_err: {}", err.raw_os_error().is_some());
    println!("env_after_exec: {:?}", env::var("CLACK_RT_SAFETY_VAR").ok());

    // Finding 12: Duration Debug formatting
    let dmax = Duration::new(u64::MAX, 999_999_999);
    println!("dur_max_0: {:.0?}", dmax);
    println!("dur_max_2: {:.2?}", dmax);
    println!("dur_max_half: {:.0?}", Duration::new(u64::MAX, 500_000_000));
    println!("dur_max_even: {:.0?}", Duration::new(u64::MAX - 1, 500_000_000));
    println!("dur_prec_25: {:.25?}", Duration::new(1, 0));
    println!("dur_prec_30: {:.30?}", Duration::new(1, 123_456_789));

    // Finding 19: str boundary and empty push_str
    let s = String::from("abc");
    println!("edge: {} {} {}", s.is_char_boundary(0), s.is_char_boundary(3), s.is_char_boundary(4));
    let mut p = String::with_capacity(16);
    p.push_str("hi");
    p.push_str("");
    println!("pushed: {}", p);
}
