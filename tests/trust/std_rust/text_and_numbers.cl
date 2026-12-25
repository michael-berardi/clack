fn main() {
    // split with char array/slice variables (no UAF)
    let s = String::from("claude:opus/high,plan");
    let delims = [':', '/', ','];
    let v1: Vec<&str> = s.split(delims).collect();
    let v2: Vec<&str> = s.split(&delims).collect();
    let slice: &[char] = &delims[..];
    let v3: Vec<&str> = s.split(slice).collect();
    let vec_c = vec![':', '/', ','];
    let v4: Vec<&str> = s.split(&vec_c[..]).collect();
    let _junk1 = String::from("1111111111111111");
    let _junk2 = String::from("2222222222222222");
    println!("split_set={:?} {:?} {:?} {:?}", v1, v2, v3, v4);

    // empty-pattern string operations & rsplit_terminator
    let e = String::new();
    println!("split_e={:?} empty={:?} uni={:?}", "ab".split(&e).collect::<Vec<_>>(), "".split(&e).collect::<Vec<_>>(), "aé".split(&e).collect::<Vec<_>>());
    println!("rsplit_e={:?} empty={:?}", "ab".rsplit(&e).collect::<Vec<_>>(), "".rsplit(&e).collect::<Vec<_>>());
    println!("splitn_e={:?} {:?} {:?} {:?}", "ab".splitn(0, &e).collect::<Vec<_>>(), "ab".splitn(1, &e).collect::<Vec<_>>(), "ab".splitn(3, &e).collect::<Vec<_>>(), "ab".splitn(5, &e).collect::<Vec<_>>());
    println!("rsplitn_e={:?} {:?} {:?} {:?}", "ab".rsplitn(0, &e).collect::<Vec<_>>(), "ab".rsplitn(1, &e).collect::<Vec<_>>(), "ab".rsplitn(3, &e).collect::<Vec<_>>(), "ab".rsplitn(5, &e).collect::<Vec<_>>());
    println!("split_t={:?} {:?}", "ab".split_terminator(&e).collect::<Vec<_>>(), "".split_terminator(&e).collect::<Vec<_>>());
    println!("rsplit_t={:?} {:?} {:?} {:?} {:?}", "ab".rsplit_terminator(&e).collect::<Vec<_>>(), "".rsplit_terminator(&e).collect::<Vec<_>>(), "aaa".rsplit_terminator("aa").collect::<Vec<_>>(), "aaaa".rsplit_terminator("aa").collect::<Vec<_>>(), "ab".rsplit_terminator("a").collect::<Vec<_>>());
    println!("split_inc={:?} {:?} {:?}", "ab".split_inclusive(&e).collect::<Vec<_>>(), "".split_inclusive(&e).collect::<Vec<_>>(), "aé".split_inclusive(&e).collect::<Vec<_>>());
    println!("match_idx={:?} {:?} {:?}", "ab".match_indices(&e).collect::<Vec<_>>(), "".match_indices(&e).collect::<Vec<_>>(), "aé".match_indices(&e).collect::<Vec<_>>());
    println!("rmatch_idx={:?} {:?} {:?}", "ab".rmatch_indices(&e).collect::<Vec<_>>(), "".rmatch_indices(&e).collect::<Vec<_>>(), "aé".rmatch_indices(&e).collect::<Vec<_>>());
    println!("matches_e={:?}", "ab".matches(&e).collect::<Vec<_>>());
    println!("replace_e={:?} {:?} {:?}", "ab".replace(&e, "-"), "".replace(&e, "-"), "aé".replace(&e, "-"));
    println!("replacen_e={:?} {:?} {:?} {:?}", "ab".replacen(&e, "-", 0), "ab".replacen(&e, "-", 2), "ab".replacen(&e, "-", 3), "ab".replacen(&e, "-", 99));

    // Greek final sigma (Cased and Case_Ignorable)
    println!("sigma={:?} {:?} {:?} {:?} {:?} {:?} {:?} {:?}",
        "אΣ".to_lowercase(), "一Σ".to_lowercase(), "α\u{0301}Σ".to_lowercase(),
        "α\u{2019}Σ".to_lowercase(), "α:Σ".to_lowercase(), "ΟΣΟΣ".to_lowercase(),
        "Ο\u{0301}Σ\u{0301}Ο".to_lowercase(), "Σ".to_lowercase());

    // combining marks in Debug and escape_debug
    println!("c_comb={:?} esc={}", '\u{0301}', '\u{0301}'.escape_debug());
    println!("s_comb={:?} esc={}", "a\u{0301}", "a\u{0301}".escape_debug());
    println!("s_lead={:?} esc={}", "\u{0301}a", "\u{0301}a".escape_debug());
    println!("ist={:?}", "İSTANBUL".to_lowercase());
    println!("esc_q={}", "a'b\"c\\d\0\n\r\t".escape_debug());

    // i128 / u128 parse
    println!("p_i128={:?} {:?} {:?} {:?} {:?}",
        "-1".parse::<i128>(), "-42".parse::<i128>(), "18446744073709551616".parse::<i128>(),
        "-170141183460469231731687303715884105728".parse::<i128>(),
        "170141183460469231731687303715884105727".parse::<i128>());
    println!("p_u128={:?} {:?} {}",
        "18446744073709551616".parse::<u128>(),
        "340282366920938463463374607431768211455".parse::<u128>(),
        "340282366920938463463374607431768211456".parse::<u128>().is_err());

    // f32 shortest Display/Debug, direct parse, and unary-negated float &self
    for bits in [1u32, 2, 3, 10, 100, 0x007fffff, 0x00800000, 0x3f800000, 0x3f800001] {
        let f = f32::from_bits(bits);
        println!("f32(0x{:x}) disp={} dbg={:?}", bits, f, f);
    }
    println!("f32_parse=0x{:08x} 0x{:08x}",
        "7038531e-32".parse::<f32>().unwrap().to_bits(),
        "1.0000000596046447753906250000001".parse::<f32>().unwrap().to_bits());
    println!("neg_nan={:?} neg_f={:?}", (-f64::NAN).total_cmp(&f64::NEG_INFINITY), (-3.5f64).total_cmp(&-2.0));
}
