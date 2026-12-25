use serde_json::{json, Map, Value};
use std::env;
use std::fs;
use std::json as raw_json;
use std::process;
use std::time;

extern "C" {
    #[axiom] #[link_name("strlen")] fn c_strlen(s: &str) -> usize;
    #[axiom] #[link_name("strlen")] fn c_strlen_ptr(p: *const u8) -> usize;
}

fn check_slice(s: &str) -> usize {
    unsafe { c_strlen(s) }
}

fn main() {
    // Finding 5: C FFI & runtime OS wrappers with non-NUL slices (short stack & long heap)
    let padded = String::from("  hello_c  ");
    let t = padded.trim();
    unsafe {
        println!("c_short: {} {} {}", c_strlen(t), check_slice(t), c_strlen_ptr(t as *const u8));
    }
    let mut big = String::new();
    for _ in 0..700 { big.push_str("a"); }
    big.push_str("   ");
    let big_t = big.trim();
    unsafe {
        println!("c_long: {} {}", c_strlen(big_t), c_strlen_ptr(big_t as *const u8));
    }

    let hosts_s = String::from("/etc/hosts   ");
    println!("rt_fs_file: {}", fs::is_file(hosts_s.trim()));
    let ek = String::from("CLACK_RT_CLACK_V   ");
    let ev = String::from("ok_v   ");
    env::set_var(ek.trim(), ev.trim());
    println!("rt_env: {:?}", env::var(ek.trim()).ok());

    let bin_s = String::from("/bin/echo   ");
    let arg_s = String::from("pipe_ok   ");
    let cmd_out = process::run(bin_s.trim(), vec![arg_s.trim().to_string()], "");
    println!("rt_run: {} {}", cmd_out.ok, cmd_out.stdout_str.trim());

    // Finding 6: pipe_read_line with i64::MAX timeout and trimmed program/arg
    let ph = process::pipe_spawn(bin_s.trim(), vec![arg_s.trim().to_string()], "");
    let line = process::pipe_read_line(ph, i64::MAX);
    let rc = process::pipe_wait(ph);
    println!("rt_pipe: {:?} {}", line, rc);

    // Finding 10: empty JSON Pointer segments ("/", "/a//b")
    let v = json!({"": 11, "a": {"": {"b": 22}}});
    println!("ptr_empty: {:?} {:?}", v.pointer("/"), v.pointer("/a//b"));

    // Finding 15: std::json::parse strings
    let parsed = raw_json::parse("{\"k\":\"short\",\"e\":\"a\\nb\",\"l\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"}").unwrap();
    println!("raw_json_len: {}", parsed.len());

    // Finding 16 & 17: write_atomic + remove_dir_all with 100 files
    let base = env::args()[1].clone();
    let dir = format!("{}/tree", base);
    fs::create_dir_all(&dir).unwrap();
    let af = format!("{}/atomic.txt", dir);
    fs::write_atomic(&af, "atomic_data").unwrap();
    println!("atomic: {}", fs::read_to_string(&af).unwrap());
    for i in 0..100 {
        let p = format!("{}/f_{}.txt", dir, i);
        fs::write_str(&p, "x").unwrap();
    }
    fs::remove_dir_all(&dir).unwrap();
    println!("removed_all: {}", !fs::is_dir(&dir));

    // Finding 18: sorted serde_json::Map ordering across all observers + fast reverse insert
    let mut m: Map<String, Value> = Map::new();
    m.insert("delta".to_string(), json!(4));
    m.insert("alpha".to_string(), json!(1));
    m.insert("charlie".to_string(), json!(3));
    m.insert("bravo".to_string(), json!(2));
    println!("map_keys: {:?}", m.keys());
    let mut ref_order: Vec<String> = Vec::new();
    for (k, _) in &m {
        ref_order.push(k.clone());
    }
    println!("map_ref: {:?}", ref_order);
    let mut val_order: Vec<String> = Vec::new();
    for (k, _) in m.clone() {
        val_order.push(k);
    }
    println!("map_val: {:?}", val_order);
    println!("map_dbg: {:?}", m);
    println!("map_json: {}", Value::Object(m));

    let t0 = time::monotonic_ns();
    let mut big_map: Map<String, Value> = Map::new();
    for i in 0..2000 {
        let k = format!("k_{:05}", 1999 - i);
        big_map.insert(k, json!(i));
    }
    let dt_ms = (time::monotonic_ns() - t0) / 1000000;
    let first_k = big_map.keys()[0].clone();
    println!("map_2000: {} {} {}", big_map.len(), first_k, dt_ms < 2000);
}
