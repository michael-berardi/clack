#!/usr/bin/env clack
//! The syntax of Rust programs that ported code carries. The output is in rust_syntax.txt.
#![allow(dead_code)]
/* A block comment /* with one inside */ ends here. */

mod outer {
    pub(crate) fn one() -> i64 { 1 }
    pub(super) fn two() -> i64 { 2 }
    pub mod deeper {
        pub(in crate::outer) fn hidden() -> i64 { 3 }
        pub fn three() -> i64 { hidden() + super::one() - self::zero() - 1 }
        fn zero() -> i64 { 0 }
    }
}
use crate::outer::{self, deeper::{self, three as drei}, two};

#[path = "rust_syntax/beside.rs"]
mod elsewhere;

const fn double(x: i64) -> i64 { x * 2 }
unsafe fn risky() -> i64 { 4 }
extern "C" {
    #[axiom]
    fn abs(x: i32) -> i32;
}

#[cfg(unix)]
fn family() -> String { "unix".to_string() }
#[cfg(not(unix))]
fn family() -> String { "other".to_string() }

#[cfg(any(target_os = "macos", target_os = "linux"))]
const KNOWN: bool = true;
#[cfg(not(any(target_os = "macos", target_os = "linux")))]
const KNOWN: bool = false;

#[cfg(target_os = "plan9")]
use nothing::at_all;
#[cfg(target_os = "plan9")]
mod gone;
#[cfg(target_os = "plan9")]
thread_local! { static X: i64 = const { 1 }; }
#[cfg(target_os = "plan9")]
compile_error!("never");
#[cfg(all(test, unix))]
mod tests { fn t() { let x: NotThere = 1; } }

#[cfg_attr(unix, derive(Clone, Debug), allow(unused))]
struct Record {
    pub id: i64,
    #[cfg(target_os = "plan9")]
    other: Map<String, i64>,
}
#[repr(u8)]
enum Kind {
    #[cfg(target_os = "plan9")]
    Never(i64, i64),
    Plain,
}

macro_rules! square {
    ($x:expr) => { $x * $x };
}
macro_rules! sum {
    ($($name:ident = $value:literal),* $(,)?) => {{
        let mut total = 0;
        $( let $name = $value; total += $name; )*
        total
    }};
}
macro_rules! count {
    () => { 0 };
    ($head:tt $($tail:tt)*) => { 1 + count!($($tail)*) };
}
macro_rules! table {
    ($($key:literal => [$($v:expr),*]);*) => {{
        let mut n = 0;
        $( n += $key; $( n += $v; )* )*
        n
    }};
}
macro_rules! make {
    ($v:vis, $($n:ident: $t:ty => $b:block),+) => { $( $v fn $n() -> $t $b )+ };
}
make!(pub(crate), ten: i64 => { 10 }, name: String => { "made".to_string() });
macro_rules! own_names {
    ($e:expr) => {{ let t = 10; t + $e }};
}
macro_rules! say {
    () => { let t = 1; println!("inside {t}"); };
}

fn checked(x: i64) -> Result<i64, String> {
    if x > 0 { Ok(x) } else { Err("low".to_string()) }
}
fn preflighted(x: i64) -> Result<i64, String> {
    macro_rules! preflight {
        ($state:literal, $result:expr) => {
            match $result {
                Ok(value) => value,
                Err(result) => return Err($state.to_string() + &result),
            }
        };
    }
    let v = preflight!("error: ", checked(x));
    Ok(v + 1)
}

#[must_use]
#[inline]
fn last_value() -> i64 {
    macro_rules! seven { () => { 7 } }
    #[cfg(unix)]
    { seven!() }
    #[cfg(not(unix))]
    { 0 }
}

fn texts() {
    let bytes = b"ab\x43\n\0";
    let raw = br#"a"b"#;
    let joined = "one \
                  line\t\u{41}\x21";
    println!("{} {} {} {}", bytes.len(), bytes[2], raw.len(), joined);
    println!("{} {} {}", r#"a "quote" \n"#, b'\'', c"ab".len());
    let r#type = 1_000u64 + 0xff_u8 as u64 + 0o17 + 0b1_01;
    println!("{} {:.1} {}", r#type, 1_5.0e-1_f64, 'é');
}

fn given_by_the_compiler() {
    const TEXT: &str = include_str!("rust_syntax/beside.txt");
    const BOTH: &str = concat!(include_str!("rust_syntax/beside.txt"), "a", 1, true, 1.5, 'c', -2);
    println!("{}|{}|{}", TEXT.len(), include_bytes!("rust_syntax/beside.txt").len(), BOTH.len());
    println!("{}", concat!("a", 1, true, 1.5, 'c', -2, stringify!(a + b)));
    println!("{} {} {}", line!(), column!(), module_path!().ends_with("rust_syntax"));
    println!("{}", file!().ends_with("rust_syntax.rs"));
    println!("{} {}", env!("PATH").len() > 0, option_env!("CLACK_NOT_SET_ANYWHERE").is_none());
    println!("{} {} {}", cfg!(unix), cfg!(all()), cfg!(any()));
}

fn written() {
    let mut s = String::new();
    write!(s, "{}-", 1).unwrap();
    writeln!(&mut s, "{n}", n = 2).unwrap();
    let _ = writeln!(s);
    write!(&mut s, "{}", format_args!("end {}", 3)).unwrap();
    println!("{s}");
    let x = dbg!(double(2));
    eprint!("seen\n");
    let v: Vec<u8> = vec![];
    let w = vec![0u8; 3];
    let u = vec![1, #[cfg(target_os = "plan9")] 2, 3,];
    println!("{} {} {} {}", x, v.len(), w.len(), u.len());
}

fn checks() {
    assert!(true, "never {}", 1);
    assert_eq!(1, 1, "never");
    assert_ne!(1, 2, "never {x}", x = 1);
    debug_assert!(true, "never");
    debug_assert_eq!(2, 2);
    debug_assert_ne!(2, 3, "never {}", 3);
    if outer::one() == 0 {
        unreachable!("x {}", 1);
        todo!();
        unimplemented!("y");
    }
}

fn blocks(c: bool) {
    let a = if c { 1 } else { 2 };
    let b = double({ let a = 3; a });
    let r = Record { id: match c { true => 4, false => 5 } };
    let r2 = Record { ..r };
    let n = match a {
        1 => { a + 1 }
        _ => { 0 }
    };
    let len = if c { "ab" } else { "c" }.len();
    let v = vec![0, 1, 2, 3];
    #[allow(unused_variables)]
    let cast = (-1.5f64 as i64 as u32) << 3 >> 1;
    #[cfg(target_os = "plan9")]
    { missing(); }
    #[cfg(target_os = "plan9")]
    missing();
    for i in (0..=2).rev() { print!("{i}"); }
    println!(" {} {} {} {} {} {:?} {}", a, b, r2.id, n, len, &v[1..=2], cast);
}

fn main() {
    println!("{} {} {} {} {}", outer::one(), two(), drei(), deeper::three(), elsewhere::beside());
    println!("{} {}", unsafe { risky() }, unsafe { abs(-5) });
    println!("{} {}", family(), KNOWN);
    let k = Kind::Plain;
    match k {
        #[cfg(target_os = "plan9")]
        Kind::Never(a, b) => {}
        Kind::Plain => println!("plain"),
    }
    println!("{} {} {}", square!(1 + 2), sum!(a = 1, b = 2,), count!(a b c d));
    println!("{} {} {}", table!(1 => [2, 3]; 4 => []), ten(), name());
    let t = 5;
    println!("{}", own_names!(t));
    say!();
    println!("{}", t);
    println!("{} {}", preflighted(1).unwrap(), preflighted(0).unwrap_err());
    println!("{}", last_value());
    texts();
    given_by_the_compiler();
    written();
    checks();
    blocks(true);
}
