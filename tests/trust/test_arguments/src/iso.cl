pub fn x() -> i32 { 1 }
#[cfg(test)]
mod tests {
    #[test]
    fn probe() { println!("probe out"); eprintln!("args {}", std::env::args().count()); if std::env::var_os("P").is_some() { std::process::exit(78); } }
    #[test]
    fn again() {
        let o = std::process::Command::new(std::env::current_exe().unwrap()).args(["--exact", "iso::tests::probe", "--nocapture"]).env("P", "1").output().unwrap();
        assert_eq!(o.status.code(), Some(78)); assert!(String::from_utf8_lossy(&o.stdout).contains("probe out"));
    }
}
