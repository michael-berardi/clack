// Methods, functions and constants of numbers, texts, characters, lists, options and results: a line for each.
use std::collections::HashMap;
fn part_0() {
    println!("{:?}", "Ab-C".to_ascii_lowercase());
    println!("{:?}", "Ab-C".to_ascii_uppercase());
    println!("{:?}", "AbC".eq_ignore_ascii_case("aBc"));
    println!("{:?}", "v1.2".strip_prefix("v"));
    println!("{:?}", "v1.2".strip_prefix('x'));
    println!("{:?}", "a.rs".strip_suffix(".rs"));
    println!("{:?}", "k=v=w".split_once('='));
    println!("{:?}", "k=v=w".split_once("::"));
    println!("{:?}", "k=v=w".rsplit_once('='));
    println!("{:?}", "  x ".trim_start());
    println!("{:?}", "  x ".trim_end());
    println!("{:?}", "xxaxx".trim_matches('x'));
}
fn part_1() {
    println!("{:?}", "xxaxx".trim_start_matches('x'));
    println!("{:?}", "xxaxx".trim_end_matches("x"));
    println!("{:?}", "/a/b/".trim_end_matches('/'));
    println!("{:?}", "ab".repeat(3));
    println!("{:?}", "ab".to_owned());
    println!("{:?}", "ab".to_string().into_bytes());
    println!("{:?}", "aXbXc".replacen("X", "-", 1));
    println!("{:?}", "aXbXc".replace('X', ""));
    println!("{:?}", "héy".is_char_boundary(2));
    println!("{:?}", "héy".chars().count());
    println!("{:?}", "héy".chars().last());
    println!("{:?}", "héy".bytes().len());
}
fn part_2() {
    println!("{:?}", "hey".get(1..));
    println!("{:?}", "héy".get(2..));
    println!("{:?}", "hey".get(0..9));
    println!("{:?}", "a-b-c".matches('-').count());
    println!("{:?}", "hello".contains('l'));
    println!("{:?}", "hello".find('l'));
    println!("{:?}", "hello".rfind('l'));
    println!("{:?}", "hello".starts_with('h'));
    println!("{:?}", "hello".ends_with("lo"));
    println!("{:?}", "hello".is_ascii());
    println!("{:?}", "a b".split(' ').last());
    println!("{:?}", "a b".split(' ').count());
}
fn part_3() {
    println!("{:?}", "abc".split_at(1));
    println!("{:?}", "ab" < "b");
    println!("{:?}", "ab".cmp("b"));
    println!("{:?}", { let mut s = String::from("abc"); s.truncate(2); s.insert(0, 'x'); s.insert_str(1, "yy"); s });
    println!("{:?}", { let mut s = String::from("abc"); let a = s.pop(); let b = s.remove(0); (a, b, s) });
    println!("{:?}", { let mut s = String::from("abc"); s.push('d'); s.extend(['e', 'f']); s });
    println!("{:?}", { let mut s = String::from("abc"); s.make_ascii_uppercase(); s });
    println!("{:?}", String::from_utf8_lossy(&[104, 105]).into_owned());
    println!("{:?}", 'a'.is_ascii_digit());
    println!("{:?}", '7'.is_ascii_digit());
    println!("{:?}", 'f'.is_ascii_hexdigit());
    println!("{:?}", 'Z'.is_ascii_uppercase());
}
fn part_4() {
    println!("{:?}", 'z'.is_ascii_lowercase());
    println!("{:?}", '_'.is_ascii_alphanumeric());
    println!("{:?}", 'z'.is_ascii_alphabetic());
    println!("{:?}", 'é'.is_alphanumeric());
    println!("{:?}", 'é'.is_alphabetic());
    println!("{:?}", '5'.is_numeric());
    println!("{:?}", ' '.is_whitespace());
    println!("{:?}", ' '.is_ascii_whitespace());
    println!("{:?}", '\n'.is_control());
    println!("{:?}", '!'.is_ascii_punctuation());
    println!("{:?}", '!'.is_ascii_graphic());
    println!("{:?}", '\u{7f}'.is_ascii_control());
}
fn part_5() {
    println!("{:?}", 'A'.to_ascii_lowercase());
    println!("{:?}", 'a'.to_ascii_uppercase());
    println!("{:?}", 'É'.to_lowercase().to_string());
    println!("{:?}", 'É'.is_uppercase());
    println!("{:?}", 'é'.is_lowercase());
    println!("{:?}", '7'.to_digit(10));
    println!("{:?}", 'f'.to_digit(16));
    println!("{:?}", 'g'.to_digit(16));
    println!("{:?}", 'é'.len_utf8());
    println!("{:?}", '😀'.len_utf16());
    println!("{:?}", 'a'.eq_ignore_ascii_case(&'A'));
    println!("{:?}", 'a' as u32);
}
fn part_6() {
    println!("{:?}", char::from(65u8));
    println!("{:?}", char::from_u32(0x41));
    println!("{:?}", char::from_digit(7, 10));
    println!("{:?}", b'7'.is_ascii_digit());
    println!("{:?}", b'A'.to_ascii_lowercase());
    println!("{:?}", b' '.is_ascii_whitespace());
    println!("{:?}", b'f'.is_ascii_hexdigit());
    println!("{:?}", b'a'.is_ascii_alphanumeric());
    println!("{:?}", 5u64.saturating_sub(9));
    println!("{:?}", 250u8.saturating_add(9));
    println!("{:?}", (i64::MIN).saturating_sub(1));
    println!("{:?}", (i64::MAX).saturating_mul(2));
}
fn part_7() {
    println!("{:?}", (-5i32).saturating_mul(i32::MAX));
    println!("{:?}", 5u64.checked_sub(9));
    println!("{:?}", 5u64.checked_sub(4));
    println!("{:?}", 250u8.checked_add(9));
    println!("{:?}", (i64::MAX).checked_mul(2));
    println!("{:?}", 7i64.checked_div(0));
    println!("{:?}", 7i64.checked_rem(2));
    println!("{:?}", i32::MIN.checked_neg());
    println!("{:?}", 2u32.checked_pow(40));
    println!("{:?}", 7u32.abs_diff(9));
    println!("{:?}", (-7i32).unsigned_abs());
    println!("{:?}", (-7i32).rem_euclid(3));
}
fn part_8() {
    println!("{:?}", (-7i32).div_euclid(3));
    println!("{:?}", 7usize.div_ceil(2));
    println!("{:?}", 7u64.next_multiple_of(4));
    println!("{:?}", 0b1011u32.count_ones());
    println!("{:?}", 1u32.leading_zeros());
    println!("{:?}", 8u64.trailing_zeros());
    println!("{:?}", 8u64.is_power_of_two());
    println!("{:?}", 5usize.next_power_of_two());
    println!("{:?}", (-3i64).signum());
    println!("{:?}", 0x12345678u32.rotate_left(8));
    println!("{:?}", 0x1234u16.swap_bytes());
    println!("{:?}", 250u8.overflowing_add(9));
}
fn part_9() {
    println!("{:?}", 250u8.wrapping_add(9));
    println!("{:?}", 1u32.wrapping_shl(33));
    println!("{:?}", 0x01020304u32.to_le_bytes());
    println!("{:?}", 0x01020304u32.to_be_bytes());
    println!("{:?}", u32::from_le_bytes([1, 2, 3, 4]));
    println!("{:?}", u16::from_be_bytes([1, 2]));
    println!("{:?}", i64::from_ne_bytes([1, 0, 0, 0, 0, 0, 0, 0]));
    println!("{:?}", u64::from_str_radix("ff", 16));
    println!("{:?}", u8::from_str_radix("fg", 16));
    println!("{:?}", u32::try_from(-1i64).is_err());
    println!("{:?}", i64::from(3u32));
    println!("{:?}", u64::from(true));
}
fn part_10() {
    println!("{:?}", "12".parse::<u32>());
    println!("{:?}", "x".parse::<u32>());
    println!("{:?}", "300".parse::<u8>());
    println!("{:?}", "1.5".parse::<f64>());
    println!("{:?}", 3.7f64.fract() > 0.69);
    println!("{:?}", 100.0f64.log10());
    println!("{:?}", 8.0f64.log2());
    println!("{:?}", 1.5f64.to_bits());
    println!("{:?}", f64::from_bits(4609434218613702656));
    println!("{:?}", 3.0f64.hypot(4.0));
    println!("{:?}", 1.0f64.atan2(1.0));
    println!("{:?}", 180.0f64.to_radians());
}
fn part_11() {
    println!("{:?}", (-2.5f64).signum());
    println!("{:?}", 2.5f64.round());
    println!("{:?}", (-0.5f64).abs());
    println!("{:?}", 2.0f64.mul_add(3.0, 1.0));
    println!("{:?}", 1.0f64.total_cmp(&2.0));
    println!("{:?}", 1.0f64.partial_cmp(&2.0));
    println!("{:?}", f64::NAN.max(1.0));
    println!("{:?}", 2.0f64.recip());
    println!("{:.3}", 27.0f64.cbrt());
    println!("{:?}", 1.0f64.is_infinite());
    println!("{:?}", (-0.0f64).is_sign_negative());
    println!("{:?}", vec![1, 2, 3].to_vec());
}
fn part_12() {
    println!("{:?}", [1, 2, 3].to_vec());
    println!("{:?}", vec![vec![1], vec![2, 3]].concat());
    println!("{:?}", ["a", "b"].concat());
    println!("{:?}", ["a", "b"].join("-"));
    println!("{:?}", vec!["a".to_string(), "b".to_string()].join("/"));
    println!("{:?}", { let mut v = vec![1]; v.extend_from_slice(&[2, 3]); v });
    println!("{:?}", { let mut v = vec![1, 2, 3, 4]; let w = v.split_off(1); (v, w) });
    println!("{:?}", { let mut v = vec![1, 1, 2, 1]; v.dedup(); v });
    println!("{:?}", { let mut v = vec![0; 3]; v.fill(7); v });
    println!("{:?}", { let mut v = vec![0; 3]; v.copy_from_slice(&[4, 5, 6]); v });
    println!("{:?}", { let mut v = vec![1, 2, 3]; v.rotate_left(1); v });
    println!("{:?}", { let mut v = vec![3, 1, 2]; v.sort_unstable(); v.reverse(); v });
}
fn part_13() {
    println!("{:?}", { let mut v = vec!["b", "a"]; v.sort(); v });
    println!("{:?}", { let mut v = vec![1.5, 2.5]; v.swap(0, 1); v });
    println!("{:?}", { let mut v = vec![1, 2, 3]; v.splice(0..1, [7, 8]); v });
    println!("{:?}", { let mut v: Vec<String> = Vec::new(); v.resize(2, "z".to_string()); v });
    println!("{:?}", [1, 2, 3].windows(2).count());
    println!("{:?}", [1, 2, 3].chunks(2).count());
    println!("{:?}", [1, 2, 3].chunks(2).last());
    println!("{:?}", [1, 2, 3, 4, 5].chunks_exact(2).count());
    println!("{:?}", [1, 2, 3].split_first());
    println!("{:?}", [1, 2, 3].split_last());
    println!("{:?}", [1, 2, 3].split_at(1));
    println!("{:?}", [1, 2, 3].starts_with(&[1, 2]));
}
fn part_14() {
    println!("{:?}", [1, 2, 3].ends_with(&[3]));
    println!("{:?}", [1, 3, 5].binary_search(&3));
    println!("{:?}", [1, 3, 5].binary_search(&4));
    println!("{:?}", [1, 2, 3].contains(&2));
    println!("{:?}", [1, 2, 3].first().copied());
    println!("{:?}", [1, 2, 3].last().copied());
    println!("{:?}", ["a".to_string()].first().cloned());
    println!("{:?}", [1, 2, 3].get(1).copied());
    println!("{:?}", [1, 2, 3].get(1..));
    println!("{:?}", [1, 2, 3].get(7..));
    println!("{:?}", [1, 2, 3].is_sorted());
    println!("{:?}", [0u8; 4].len());
}
fn part_15() {
    println!("{:?}", vec![1u8, 2].as_slice().len());
    println!("{:?}", Some(3).ok_or("no"));
    println!("{:?}", None::<i32>.ok_or("no"));
    println!("{:?}", Some(3).unwrap_or_default());
    println!("{:?}", None::<String>.unwrap_or_default());
    println!("{:?}", Some(3).or(Some(4)));
    println!("{:?}", None.or(Some(4)));
    println!("{:?}", Some(3).and(Some("x")));
    println!("{:?}", Some(3).xor(None));
    println!("{:?}", Some(Some(3)).flatten());
    println!("{:?}", Some(3).zip(Some('a')));
    println!("{:?}", Some("a".to_string()).as_deref());
}
fn part_16() {
    println!("{:?}", Some("a".to_string()).as_deref().unwrap_or("z"));
    println!("{:?}", Some(&3).copied());
    println!("{:?}", Some(&"a".to_string()).cloned());
    println!("{:?}", Some(3) == Some(3));
    println!("{:?}", Some(3) < None);
    println!("{:?}", Ok::<i32, String>(3).ok());
    println!("{:?}", Err::<i32, String>("e".to_string()).ok());
    println!("{:?}", Err::<i32, String>("e".to_string()).err());
    println!("{:?}", Err::<i32, String>("e".to_string()).unwrap_err());
    println!("{:?}", Err::<i32, String>("e".to_string()).expect_err("m"));
    println!("{:?}", Ok::<i32, String>(3).unwrap_or_default());
    println!("{:?}", Ok::<i32, String>(3).or(Ok::<i32, i32>(4)));
}
fn part_17() {
    println!("{:?}", Ok::<i32, String>(3).and(Ok::<&str, String>("x")));
    println!("{:?}", Ok::<i32, String>(3).as_ref().is_ok());
    println!("{:?}", Some(Ok::<i32, String>(3)).transpose());
    println!("{:?}", Ok::<Option<i32>, String>(Some(3)).transpose());
    println!("{:?}", true.then_some(3));
    println!("{:?}", false.then_some("x"));
    println!("{:?}", true.then_some(3).is_some());
    println!("{:?}", std::cmp::max(1, 2));
    println!("{:?}", std::cmp::min("a", "b"));
    println!("{:?}", std::cmp::Ordering::Less.reverse());
    println!("{:?}", 1.cmp(&2).then(3.cmp(&1)));
    println!("{:?}", std::mem::size_of::<u64>());
}
fn part_18() {
    println!("{:?}", i32::MAX.wrapping_add(1));
    println!("{:?}", u8::MAX);
    println!("{:?}", u32::BITS);
    println!("{:?}", f64::EPSILON);
    println!("{:?}", f64::INFINITY);
    println!("{:?}", f32::MAX);
    println!("{:?}", f64::MIN_POSITIVE);
    println!("{:?}", std::f64::consts::PI);
    println!("{:?}", (1e16, 1e15, 1.5e-7f32, 1e21, 3.4e38f32, 1e-5, 1e-4, -0.0, 5e-324, f64::MAX, f64::MIN));
    println!("{:?}", format!("{} {} {} {} {}", 1e21, 1e-7, -0.0, f64::INFINITY, 1.5));
    println!("{:?}", i64::try_from(300u64).unwrap());
    println!("{:?}", { let x: usize = 7i64.try_into().unwrap(); x });
}
fn part_19() {
    println!("{:?}", u32::try_from(5usize).unwrap_or(9));
    println!("{:?}", { let mut s = String::from("hello"); s.replace_range(1..3, "XY"); s });
    println!("{:?}", i64::from_str_radix("-7f", 16));
    println!("{:?}", u8::from_str_radix("300", 10).is_err());
    println!("{:?}", "a,b;c".contains(&[',', 'x']));
    println!("{:?}", "a,b;c".starts_with(['a', 'b']));
    println!("{:?}", "é;c".ends_with(&['c', 'b'][..]));
    println!("{:?}", "a,b;c".rfind([',', ';']).unwrap());
}
fn main() {
    let empty: HashMap<String, i64> = HashMap::new();
    println!("{}", empty.len());
    part_0();
    part_1();
    part_2();
    part_3();
    part_4();
    part_5();
    part_6();
    part_7();
    part_8();
    part_9();
    part_10();
    part_11();
    part_12();
    part_13();
    part_14();
    part_15();
    part_16();
    part_17();
    part_18();
    part_19();
}
