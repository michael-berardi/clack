#[axiom] extern "C" { static mut optind: i32; static optopt: i32; fn getpid() -> i32; }
fn main() { let a = unsafe { optind }; println!("{} {} {}", a, unsafe { optopt } == 63, unsafe { getpid() } > 0); }
