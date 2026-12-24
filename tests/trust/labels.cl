struct Buf<'a> {
    s: &'a str
}

fn pick<'a>(a: &'a str, _b: &'a str) -> &'a str {
    a
}

fn find(g: &Vec<Vec<i64>>, x: i64) -> i64 {
    let at = 'search: {
        for (i, row) in g.iter().enumerate() {
            for v in row {
                if *v == x {
                    break 'search i as i64;
                }
            }
        }
        - 1
    };
    at
}

fn main() {
    let v = loop {
        break 4;
    };
    let mut n = 0;
    let s = loop {
        n += 1;
        if n == 3 {
            break String::from("three");
        }
    };
    'outer: for i in 0..5 {
        let held = vec![String::from("x")];
        let mut j = 0;
        'inner: loop {
            j += 1;
            let t = format!("{}{}", held[0], j);
            if j > i {
                continue 'outer;
            }
            if i == 3 {
                break 'outer;
            }
            if t.len() > 100 {
                break 'inner;
            }
        }
    }
    let mut k = 0;
    'w: while k < 10 {
        k += 1;
        for _ in 0..3 {
            if k < 5 {
                continue 'w;
            }
        } break;
    }
    let mut out = 0;
    for i in 0..3 {
        let z = 'b: {
            if i == 1 {
                break 'b 10;
            } if i == 2 {
                continue;
            } i
        };
        out += z;
    }
    let w: u8 = loop {
        break 200;
    };
    let grid = vec![vec![1, 2], vec![3, 4]];
    println!("{} {} {} {} {} {} {} {}", v, s, k, out, w, find(&grid, 3), find(&grid, 9), pick("a", "b"));
    let text: String = 'c: {
        if n > 0 {
            break 'c s.clone() + "!";
        } String::new()
    };
    println!("{}", text);
}
