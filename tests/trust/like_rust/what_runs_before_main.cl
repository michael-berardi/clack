use std::sync::atomic::{AtomicI64, Ordering};
use std::sync::OnceLock;
static COUNT: AtomicI64 = AtomicI64::new(0);
static WORDS: OnceLock<Vec<String>> = OnceLock::new();
mod early {
    use super::*;
    extern "C" fn initialize() {
        COUNT.fetch_add(41, Ordering::SeqCst);
        let args: Vec<String> = std::env::args().skip(1).collect();
        println!("before main {}", args.len());
        WORDS.get_or_init(|| vec!["set".to_string(), "early".to_string()]);
    }
    #[used]
    #[cfg_attr(target_os = "macos", link_section = "__DATA,__mod_init_func,mod_init_funcs")]
    #[cfg_attr(target_os = "linux", link_section = ".init_array")]
    static INITIALIZER: extern "C" fn() = initialize;
}
fn main() {
    COUNT.fetch_add(1, Ordering::SeqCst);
    println!("{} {:?}", COUNT.load(Ordering::SeqCst), WORDS.get());
}
