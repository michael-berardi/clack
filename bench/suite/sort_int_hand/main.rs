fn insertion(a: &mut Vec<i64>, lo: usize, hi: usize) {
    let mut i = lo + 1;
    while i < hi {
        let x = a[i];
        let mut j = i;
        while j > lo && a[j - 1] > x {
            a[j] = a[j - 1];
            j -= 1;
        }
        a[j] = x;
        i += 1;
    }
}

fn msort(a: &mut Vec<i64>, t: &mut Vec<i64>, lo: usize, hi: usize) {
    if hi - lo <= 16 {
        insertion(a, lo, hi);
        return;
    }
    let mid = lo + (hi - lo) / 2;
    msort(a, t, lo, mid);
    msort(a, t, mid, hi);
    if a[mid - 1] <= a[mid] {
        return;
    }
    for i in lo..hi {
        t[i] = a[i];
    }
    let mut i = lo;
    let mut j = mid;
    let mut k = lo;
    while i < mid && j < hi {
        if t[j] < t[i] {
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
    let n: usize = 5000000;
    let mut a: Vec<i64> = Vec::with_capacity(n);
    let mut t: Vec<i64> = Vec::with_capacity(n);
    let mut x: i64 = 42;
    for _ in 0..n {
        x = (x * 1103515245 + 12345) % 2147483648;
        let hi = x;
        x = (x * 1103515245 + 12345) % 2147483648;
        a.push(hi * 2147483648 + x);
        t.push(0);
    }
    msort(&mut a, &mut t, 0, n);
    let mut sorted = true;
    let mut check: i64 = 0;
    for i in 1..n {
        if a[i - 1] > a[i] { sorted = false; }
    }
    let mut i: usize = 0;
    while i < n {
        check += a[i] % 1000003;
        i += 1000;
    }
    println!("sorted={} first={} last={} check={}", sorted, a[0], a[n - 1], check);
}
