mod c { pub const LEN: usize = 3; pub const FULL: usize = LEN + 1; } fn main() { let a: [u8; c::LEN] = [1; c::LEN]; let b = [0u8; c::FULL]; println!("{:?} {:?}", a, b); }
