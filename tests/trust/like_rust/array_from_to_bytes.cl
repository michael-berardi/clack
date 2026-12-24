fn main() { let b: [u8; 8] = 5u64.to_be_bytes(); let c: [u8; std::mem::size_of::<u32>()] = 5u32.to_be_bytes(); println!("{:?} {:?}", b, c); }
