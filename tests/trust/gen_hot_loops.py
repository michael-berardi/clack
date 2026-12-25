#!/usr/bin/env python3
"""Programs of random loops over lists, for test_hot_loops.sh: gen_hot_loops.py <seed> <functions>. The text is Rust and Clack.
Indices are often wrong on purpose: a program says for each function what came out and what was in the lists when it stopped."""
import random, sys


class Gen:
    def __init__(self, seed):
        self.r = random.Random(seed)

    def index(self, names):
        """An index in terms of a variable of the loop, or of an element of `p`, which holds indices."""
        r, n = self.r, self.r.choice(names)
        return r.choice([n, n, n, n, f"{n} + 1", f"{n} - 1", f"{n} + 2", f"{n} - 2", f"p[{n}]", f"p[{n}]", f"(x >> 60) as usize"])

    def value(self, names, depth=0):
        r = self.r
        kind = r.randrange(6 if depth < 2 else 3)
        if kind == 0:
            return str(r.randrange(9))
        if kind in (1, 2):
            return f"{r.choice('ab')}[{self.index(names)}]"
        if kind == 3:
            return "x"
        return f"({self.value(names, depth + 1)} {r.choice('+^&|')} {self.value(names, depth + 1)}) % 1000003"

    def plain(self, names):
        r = self.r
        kind = r.randrange(9)
        i = self.index(names)
        if kind == 0:
            return [f"let t = {r.choice('ab')}[{i}];", f"{r.choice('ab')}[{self.index(names)}] = t;"]
        if kind == 1:
            return [f"x = (x ^ {self.value(names)}) % 1000003;"]
        if kind == 2:
            n = r.choice(names)
            return [f"let c = p[{n}];", f"b[c] = {self.value(names)};", f"p[{n}] += 1;"]
        if kind == 3:
            n = r.choice(names)
            return [f"let q = p[{n}];", f"p[q] = {r.randrange(5)};", f"x += p[{n}] as u64;"]
        if kind == 4:
            return [f"let v = {self.value(names)};", f"a[{i}] = v;"]
        if kind == 5:
            return [f"let v = {self.value(names)};", f"b[{i}] += v % 7;"]
        if kind == 6:
            n = r.choice(names)
            return ["{", f"    let {n} = {n} + {r.randrange(3)};", f"    x += a[{n}] % 11;", "}"]
        if kind == 7:
            return [f"x += {r.choice('ab')}.len() as u64;"]
        n = r.choice(names)
        return [f"let y = a[{n}];", f"b[{n}] = y % 5 + 1;", f"x += a[{n}] + y;"]

    def body(self, names, steps):
        """Statements, and somewhere among them those that move the counters."""
        r, out = self.r, []
        for _ in range(r.randrange(1, 4)):
            some = self.plain(names)
            kind = r.randrange(8)
            if kind == 0:
                some = [f"if {self.value(names)} % 3 == 1 {{"] + ["    " + s for s in some] + ["} else {"] + ["    " + s for s in self.plain(names)] + ["}"]
            elif kind == 1:
                n = r.choice(names)
                some = [f"if a[{n}] < b[{n}] {{ a[{names[-1]}] = b[{n}]; }} else {{ a[{names[-1]}] = a[{n}]; }}"]
            elif kind == 2:
                some = [f"if x % 13 == 5 {{ {r.choice(['break;', 'return x;'])} }}"]
            out += ["{"] + ["    " + s for s in some] + ["}"] if any(s.startswith("let") for s in some) and r.random() < 0.5 else some
        for s in steps:
            out.insert(len(out) if r.random() < 0.8 else self.top(out), s)
        return out

    def top(self, out):
        """A place that is not inside a block and does not come between a name and its use."""
        depth, good = 0, [0]
        for i, s in enumerate(out):
            depth += s.count("{") - s.count("}")
            if depth == 0:
                good.append(i + 1)
        return self.r.choice(good)

    def loop(self):
        r = self.r
        end = r.choice(["n", "n", "a.len()", "b.len()", "p.len()", "n + 1", "n - 1", "m"])
        other = r.random() < 0.5
        names = ["i"] + (["k"] if other else [])
        side = [f"k += {r.choice([1, 1, 1, 2])};"] if other else []
        head = [f"let mut k: usize = {r.randrange(3)};"] if other else []
        kind = r.randrange(7)
        if kind < 3:
            more = r.choice(["", "", f" && a[i] != {r.randrange(9)}", " && b[i] + 1 > x % 2"])
            body = self.body(names, [f"i += {r.choice([1, 1, 1, 2, 'm / 3 + 1'])};"] + side)
            return head + [f"let mut i: usize = {r.choice([0, 0, 1, 2])};", f"while i {r.choice(['<', '<', '<='])} {end}{more} {{"] + ["    " + s for s in body] + ["}", "x += i as u64;"]
        if kind == 3:
            body = self.body(["i"], [f"i -= {r.choice([1, 1, 1, 2])};"])
            more = r.choice(["", " && a[i - 1] > 3", " && b[i] != 4"])
            return [f"let mut i: usize = {end};", f"while i {r.choice(['>', '>', '>='])} {r.choice(['0', '1', 'm / 2'])}{more} {{"] + ["    " + s for s in body] + ["}"]
        span = f"{r.randrange(2)}..{r.choice(['', '', '='])}{end}"
        return head + [f"for i in {f'({span}).rev()' if kind == 6 else span} {{"] + ["    " + s for s in self.body(names, side)] + ["}"]

    def program(self, count):
        out = ["use std::panic::{catch_unwind, AssertUnwindSafe};"]
        for f in range(count):
            out += [f"fn f{f}(a: &mut Vec<u64>, b: &mut Vec<u64>, p: &mut Vec<usize>, n: usize, m: usize) -> u64 {{", "    let mut x: u64 = 1;"]
            for _ in range(self.r.randrange(1, 3)):
                out += ["    {"] + ["        " + s for s in self.loop()] + ["    }"]
            out += ["    x", "}"]
        out += ["fn lists(n: usize, s: usize) -> (Vec<u64>, Vec<u64>, Vec<usize>) {",
                "    let mut a: Vec<u64> = Vec::new(); let mut b: Vec<u64> = Vec::new(); let mut p: Vec<usize> = Vec::new();",
                "    for i in 0..n { a.push(((i * 7 + s) % 10) as u64); p.push((i * 5 + s) % n); }",
                "    for i in 0..(n + s % 4) { b.push(((i * 3 + s) % 8) as u64); }", "    (a, b, p)", "}"]
        for f in range(count):
            out += [f"fn try{f}(room: usize, s: usize, n: usize, m: usize) {{", "    let (mut a, mut b, mut p) = lists(room, s);",
                    f"    let r = catch_unwind(AssertUnwindSafe(|| f{f}(&mut a, &mut b, &mut p, n, m)));",
                    f"    match r {{ Ok(x) => println!(\"f{f} {{}} {{:?}} {{:?}} {{:?}}\", x, a, b, p), Err(_) => println!(\"f{f} stopped {{:?}} {{:?}} {{:?}}\", a, b, p) }}", "}"]
        out += ["fn main() {"]
        for f in range(count):
            for n, room, m in ((6, 6, 3), (6, 9, 9), (4, 12, 2), (9, 5, 7)):
                out += [f"    try{f}({room}, {self.r.randrange(50)}, {n}, {m});"]
        return "\n".join(out + ["}"]) + "\n"


if __name__ == "__main__":
    sys.stdout.write(Gen(int(sys.argv[1])).program(int(sys.argv[2])))
