fn main() {
    for n in [0u32, 1, 7, 8, 31, 32, 33, 63, 64, 65] {
        println!("{} {} {} {} {} {}", 0x8123456789abcdefu64.rotate_left(n), (-81985529216486896i64).rotate_left(n), 0x81u8.rotate_left(n), (-127i8).rotate_right(n), 0x80000001u32.rotate_right(n), (-5i128).rotate_left(n));
        println!("{} {} {} {}", 0x8001u16.rotate_left(n), (-2i16).rotate_left(n), ((1u128 << 127) | 31u128).rotate_right(n), (-9i32).rotate_left(n));
    }
    println!("{} {}", 5usize.rotate_right(3), i64::MIN.rotate_left(1));
}
