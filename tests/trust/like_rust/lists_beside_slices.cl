fn main() { let picks: [&[&str]; 3] = [&["--continue"], &["--resume", "x"], &["-r", "x"]]; for own in picks { let p = [&["--model", "m"], own, &["--verbose"]].concat(); println!("{:?} {own:?}", p); }
 for own in &picks[..2] { let p = [&["--model", "m"], *own, &["--verbose"]].concat(); println!("{:?}", p); } let q: Vec<u8> = [&[1u8, 2][..], &[3]].concat(); println!("{:?}", q); }
