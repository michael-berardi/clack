// The functions over the bits of a number, for every width and sign, against a way that only looks at one bit after another.
macro_rules! all { ($name:ident, $t:ty, $u:ty, $bits:expr) => {
    fn $name() -> u64 {
        let mut x: $u = 1; let mut sum = 0u64; let mut wrong = 0u64;
        for round in 0..400u32 {
            let v: $t = (if round == 0 { 0 as $u } else if round == 1 { !(0 as $u) } else if round < 2 + $bits { (1 as $u) << (round - 2) } else { x >> (round % $bits) }) as $t;
            x = x.wrapping_mul(0x6D).wrapping_add(0x3B) ^ (x >> 3);
            let u = v as $u;
            let mut ones = 0u32; let mut high = $bits as u32; let mut low = $bits as u32; let mut back: $u = 0; let mut swapped: $u = 0;
            for i in 0..$bits as u32 { if (u >> i) & 1 == 1 {
                ones += 1; high = $bits - 1 - i; if low == $bits { low = i; }
                back |= (1 as $u) << ($bits - 1 - i); swapped |= (1 as $u) << (($bits / 8 - 1 - i / 8) * 8 + i % 8);
            } }
            if v.count_ones() != ones || v.count_zeros() != $bits - ones || v.leading_zeros() != high || v.trailing_zeros() != low { wrong += 1; }
            if v.reverse_bits() as $u != back || v.swap_bytes() as $u != swapped { wrong += 1; }
            for by in 0..2 * $bits as u32 + 1 {
                let mut left: $u = 0; let mut right: $u = 0;
                for i in 0..$bits as u32 { if (u >> i) & 1 == 1 { left |= (1 as $u) << ((i + by) % $bits); right |= (1 as $u) << ((i + 2 * $bits - by % $bits) % $bits); } }
                if v.rotate_left(by) as $u != left || v.rotate_right(by) as $u != right { wrong += 1; }
            }
            sum += ones as u64 + high as u64 + low as u64;
        }
        println!("{} {} wrong", sum, wrong);
        wrong
    }
} }
all!(u8s, u8, u8, 8); all!(i8s, i8, u8, 8); all!(u16s, u16, u16, 16); all!(i16s, i16, u16, 16); all!(u32s, u32, u32, 32); all!(i32s, i32, u32, 32);
all!(u64s, u64, u64, 64); all!(i64s, i64, u64, 64); all!(u128s, u128, u128, 128); all!(i128s, i128, u128, 128); all!(usizes, usize, usize, 64);
fn main() {
    let wrong = u8s() + i8s() + u16s() + i16s() + u32s() + i32s() + u64s() + i64s() + u128s() + i128s() + usizes();
    if wrong == 0 { println!("fine"); }
}
