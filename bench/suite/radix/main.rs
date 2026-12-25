// A million pixels, each with its row and column in its upper bits, are put back in their order: by row, then by column.
fn restore(input: &Vec<u64>, rows: &mut Vec<u64>, out: &mut Vec<u64>, pos: &mut Vec<usize>) {
    let side = pos.len();
    let mut i = 0;
    while i < side { pos[i] = 0; i += 1; }
    i = 0;
    while i < input.len() {
        let k = (input[i] >> 34) as usize;
        pos[k] += 1;
        i += 1;
    }
    let mut at = 0;
    i = 0;
    while i < side { let size = pos[i]; pos[i] = at; at += size; i += 1; }
    i = 0;
    while i < input.len() {
        let px = input[i];
        let k = (px >> 34) as usize;
        rows[pos[k]] = px;
        pos[k] += 1;
        i += 1;
    }
    let mut start = 0;
    while start < rows.len() {
        i = 0;
        while i < side { pos[i] = 0; i += 1; }
        i = start;
        while i < start + side {
            let k = ((rows[i] >> 24) & 1023) as usize;
            pos[k] += 1;
            i += 1;
        }
        at = start;
        i = 0;
        while i < side { let size = pos[i]; pos[i] = at; at += size; i += 1; }
        i = start;
        while i < start + side {
            let px = rows[i];
            let k = ((px >> 24) & 1023) as usize;
            out[pos[k]] = px;
            pos[k] += 1;
            i += 1;
        }
        start += side;
    }
}

fn main() {
    let side: usize = 1000;
    let n = side * side;
    let mut input: Vec<u64> = Vec::with_capacity(n);
    for i in 0..n {
        let row = (i / side) as u64;
        let column = (i % side) as u64;
        input.push(row * 17179869184 + column * 16777216 + (i as u64 * 7919) % 16777216);
    }
    let mut x: u64 = 42;
    let mut i = n - 1;
    while i > 0 {
        x = (x * 1103515245 + 12345) % 2147483648;
        let j = (x % (i as u64 + 1)) as usize;
        let t = input[i];
        input[i] = input[j];
        input[j] = t;
        i -= 1;
    }
    let mut rows: Vec<u64> = vec![0; n];
    let mut out: Vec<u64> = vec![0; n];
    let mut pos: Vec<usize> = vec![0; side];
    let mut check: u64 = 0;
    for round in 0..60 {
        restore(&input, &mut rows, &mut out, &mut pos);
        check += out[round * 1000 + 7] % 16777216;
    }
    let mut sorted = true;
    for i in 1..n {
        if out[i - 1] >= out[i] { sorted = false; }
    }
    println!("sorted={} check={}", sorted, check);
}
