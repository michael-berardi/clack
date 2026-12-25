fn less(keys: &Vec<String>, x: i64, y: i64) -> bool {
    keys[x as usize] < keys[y as usize]
}

fn insertion(keys: &Vec<String>, a: &mut Vec<i64>, lo: usize, hi: usize) {
    let mut i = lo + 1;
    while i < hi {
        let x = a[i];
        let mut j = i;
        while j > lo && less(keys, x, a[j - 1]) {
            a[j] = a[j - 1];
            j -= 1;
        }
        a[j] = x;
        i += 1;
    }
}

fn msort(keys: &Vec<String>, a: &mut Vec<i64>, t: &mut Vec<i64>, lo: usize, hi: usize) {
    if hi - lo <= 16 {
        insertion(keys, a, lo, hi);
        return;
    }
    let mid = lo + (hi - lo) / 2;
    msort(keys, a, t, lo, mid);
    msort(keys, a, t, mid, hi);
    if !less(keys, a[mid], a[mid - 1]) {
        return;
    }
    for i in lo..hi {
        t[i] = a[i];
    }
    let mut i = lo;
    let mut j = mid;
    let mut k = lo;
    while i < mid && j < hi {
        if less(keys, t[j], t[i]) {
            a[k] = t[j];
            j += 1;
        } else {
            a[k] = t[i];
            i += 1;
        }
        k += 1;
    }
    while i < mid {
        a[k] = t[i];
        i += 1;
        k += 1;
    }
    while j < hi {
        a[k] = t[j];
        j += 1;
        k += 1;
    }
}

fn main() {
    let n: usize = 500000;
    let mut keys: Vec<String> = Vec::with_capacity(n);
    let mut a: Vec<i64> = Vec::with_capacity(n);
    let mut t: Vec<i64> = Vec::with_capacity(n);
    let mut x: i64 = 7;
    for i in 0..n {
        x = (x * 1103515245 + 12345) % 2147483648;
        keys.push(format!("k{}", x));
        a.push(i as i64);
        t.push(0);
    }
    msort(&keys, &mut a, &mut t, 0, n);
    let mut sorted = true;
    let mut check: i64 = 0;
    for i in 1..n {
        if keys[a[i] as usize] < keys[a[i - 1] as usize] { sorted = false; }
    }
    let mut i: usize = 0;
    while i < n {
        check += (keys[a[i] as usize].len() as i64) * (i as i64 % 97);
        i += 1000;
    }
    println!("sorted={} first={} last={} check={}", sorted, keys[a[0] as usize], keys[a[n - 1] as usize], check);
}
