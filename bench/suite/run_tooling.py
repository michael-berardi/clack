#!/usr/bin/env python3
"""How fast the tools answer: Clack and Blood on generated projects of one shape (standard library only).

  run_tooling.py [--clack PATH] [--blood PATH] [--lines 1000,10000,100000] [--reps N] [--out FILE]

Both get the same program: modules of about 200 lines with structs, enums, loops, lists, text and
two tests each; every module calls into another one, as branches of a tree. Measured, the two in
turns at each step, CPU (user + system, with the compilers they start) and wall time, and the peak
memory of the largest process:

  check   from nothing, unchanged, after a change in one body, after a change of a signature with
          its callers in three files
  test    from nothing, unchanged, after a change that exactly one test reaches
  hello   the program of `new`, built from nothing in development and release mode; its size
  install size of what has to be installed

"From nothing" is an empty cache, store and HOME. Every answer is checked: a check has to pass, a
test run has to report all tests passed; a type error put in after a check has to be found.
"""
import argparse, json, os, platform, re, shutil, statistics, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
GROUPS = 3        # repeated blocks in one module
MODULE_LINES = 200

CLACK_GROUP = """
pub struct Rec@ {
    pub id: i64,
    pub score: i64,
    pub name: String,
}

pub enum Kind@ {
    Low,
    Mid(i64),
    High(i64),
}

pub fn make@(id: i64) -> Rec@ {
    let score = step@(id) * 2;
    Rec@ { id: id, score: score, name: format!("rec{}", id) }
}

pub fn step@(x: i64) -> i64 {
    let a = x % 97 + #;
    if a > 50 {
        return a - 7;
    }
    a + shared(x$)
}

pub fn kind@(x: i64) -> Kind@ {
    if x < 10 {
        Kind@::Low
    } else if x < 100 {
        Kind@::Mid(x)
    } else {
        Kind@::High(x - 100)
    }
}

pub fn weight@(k: &Kind@) -> i64 {
    match k {
        Kind@::Low => 1,
        Kind@::Mid(v) => *v + 2,
        Kind@::High(v) => *v * 3,
    }
}

pub fn sum@(xs: &Vec<i64>) -> i64 {
    let mut total: i64 = 0;
    for i in 0..xs.len() {
        if xs[i] % 2 == 0 {
            total += xs[i];
        } else {
            total += step@(xs[i]);
        }
    }
    total
}
pub fn run@(n: i64) -> i64 {
    let mut xs: Vec<i64> = Vec::new();
    for i in 0..n {
        xs.push(i * #);
    }
    let r = make@(n);
    sum@(&xs) + weight@(&kind@(r.score)) + r.name.len() as i64
}
"""

BLOOD_GROUP = """
pub struct Rec@ {
    pub id: i64
    pub score: i64
    pub name: str
}

pub enum Kind@ {
    Low
    Mid { v: i64 }
    High { v: i64 }
}

pub fn make@(id: i64) -> Rec@ {
    let score = step@(id) * 2
    Rec@ { id: id, score: score, name: "rec${id}" }
}

pub fn step@(x: i64) -> i64 {
    let a = x % 97 + #
    if a > 50 {
        return a - 7
    }
    a + shared(x$)
}

pub fn kind@(x: i64) -> Kind@ {
    if x < 10 {
        Kind@.Low
    } else if x < 100 {
        Kind@.Mid(x)
    } else {
        Kind@.High(x - 100)
    }
}

pub fn weight@(k: Kind@) -> i64 {
    match k {
        .Low => 1,
        .Mid(v) => v + 2,
        .High(v) => v * 3,
    }
}

pub fn sum@(xs: Vec<i64>) -> i64 {
    let total: i64 = 0
    for i in 0..xs.len() {
        if xs[i] % 2 == 0 {
            total += xs[i]
        } else {
            total += step@(xs[i])
        }
    }
    total
}
pub fn run@(n: i64) -> i64 {
    let xs: Vec<i64> = []
    for i in 0..n {
        xs.push(i * #)
    }
    let r = make@(n)
    sum@(xs) + weight@(kind@(r.score)) + r.name.len().to_i64()
}
"""


class Project:
    """One generated program in one language. `body`, `leaf` and `wide` are what the edits change."""

    def __init__(self, lang, folder, modules):
        self.lang, self.folder, self.modules = lang, folder, modules
        self.at = modules // 4          # the module that is edited; it has callers in two others
        self.body = self.leaf = 0
        self.wide = False
        shutil.rmtree(folder, ignore_errors=True)
        os.makedirs(os.path.join(folder, "src"))
        self.put("clack.toml" if lang == "clack" else "package.blood",
                 '[package]\nname = "load"\nversion = "0.1.0"\nentry = "src/main.clack"\ncrate_type = "bin"\n' if lang == "clack"
                 else 'Package {\n    name: "load"\n    version: "0.1.0"\n    entry: "load.main"\n}\n')
        for k in range(modules):
            self.write(k)
        self.main()

    def put(self, name, text):
        with open(os.path.join(self.folder, name), "w") as f:
            f.write(text)

    def write(self, k):
        c, up = self.lang == "clack", (k - 1) // 2
        extra = lambda m: ", 2" if self.wide and m == self.at else ""
        add = 3 + k % 11 + (self.body if k == self.at else 0)
        by = " + by" if self.wide and k == self.at else ""
        param = ", by: i64" if by else ""
        below = "x" if k == 0 else (f"crate::m{up}::shared(x{extra(up)})" if c else f"load.m{up}.shared(x{extra(up)})")
        leaf = 5 + k % 7 + (self.leaf if k == self.at else 0)
        semi = ";" if c else ""
        text = "" if c else f"namespace load.m{k}\n"
        text += f"pub fn shared(x: i64{param}) -> i64 {{\n    ({below} + {add}{by}) % 1009\n}}\n\n"
        text += f"pub fn leaf(x: i64) -> i64 {{\n    let a = x * {leaf}{semi}\n    a + 1\n}}\n"
        for g in range(GROUPS):
            text += (CLACK_GROUP if c else BLOOD_GROUP).replace("@", str(g)).replace("#", str(2 + (k + g) % 13)).replace("(x$)", f"(x{extra(k)})")
        for name, expr in (("runs", "run0(5) > 0"), ("leaf", "leaf(3) > 0")):
            text += f"\n#[test]\nfn {name}_{k}() {{\n    assert!({expr});\n}}\n" if c else f"\n/// A test\ntest \"{name} {k}\" {{\n    assert {expr}\n}}\n"
        self.put(f"src/m{k}.{self.lang}", text)

    def main(self):
        if self.lang == "clack":
            text = "".join(f"mod m{k};\n" for k in range(self.modules)) + "\nfn main() {\n    let mut total: i64 = 0;\n"
            text += "".join(f"    total += m{k}::run0(3) + m{k}::run1(4) + m{k}::run2(5);\n" for k in range(self.modules))
            text += '    println!("{}", total);\n}\n'
        else:
            text = "namespace load\n\npub fn main() needs { std.sys.Stdio } fails { std.sys.IoError } {\n    let total: i64 = 0\n"
            text += "".join(f"    total += load.m{k}.run0(3) + load.m{k}.run1(4) + load.m{k}.run2(5)\n" for k in range(self.modules))
            text += '    std.sys.Stdio.write_out("${total}\\n")?\n}\n'
        self.put(f"src/main.{self.lang}", text)

    def lines(self):
        src = os.path.join(self.folder, "src")
        return sum(open(os.path.join(src, f)).read().count("\n") for f in os.listdir(src))

    def edit_body(self):
        self.body += 1
        self.write(self.at)

    def edit_wrong(self):
        """A type error in one body: what is reused must not hide it."""
        name = f"src/m{self.at}.{self.lang}"
        with open(os.path.join(self.folder, name)) as f:
            text = f.read()
        self.put(name, text.replace("    a + 1\n", "    a + \"1\"\n", 1))

    def edit_leaf(self):
        self.leaf += 1
        self.write(self.at)

    def edit_signature(self):
        self.wide = True
        for k in (self.at, 2 * self.at + 1, 2 * self.at + 2):
            if k < self.modules:
                self.write(k)


class Tool:
    def __init__(self, lang, path, build):
        self.lang, self.path, self.home = lang, path, os.path.join(build, "home-" + lang)

    def forget(self):
        """An empty cache and HOME, as after installing."""
        shutil.rmtree(self.home, ignore_errors=True)
        os.makedirs(self.home)

    def run(self, args, cwd, want=None, fails=False):
        env = {k: v for k, v in os.environ.items() if not k.startswith(("BLOOD_", "CLACK_"))}
        if self.lang == "clack":
            env["CLACK_CACHE_DIR"] = os.path.join(self.home, "cache")
        else:
            env["HOME"] = self.home
        log = os.path.join(self.home, "output")
        with open(log, "wb") as f:
            t0 = time.perf_counter()
            p = subprocess.Popen([self.path] + args, cwd=cwd, stdout=f, stderr=f, stdin=subprocess.DEVNULL, env=env)
            _, status, ru = os.wait4(p.pid, 0)
            wall = time.perf_counter() - t0
        p.returncode = os.waitstatus_to_exitcode(status)
        with open(log, errors="replace") as f:
            said = f.read()
        if (p.returncode != 0) != fails or (want and not re.search(want, said)):
            sys.exit(f"{self.lang} {' '.join(args)} in {cwd}: exit {p.returncode}, expected {'an error' if fails else 'success'} {want or ''}\n{said[-3000:]}")
        rss = ru.ru_maxrss * (1 if sys.platform == "darwin" else 1024)
        return {"wall_ms": wall * 1000, "cpu_ms": (ru.ru_utime + ru.ru_stime) * 1000, "rss": rss, "said": said}

    def passed(self, n):
        return rf"\b{n} passed; 0 failed" if self.lang == "clack" else rf"\bpassed={n} failed=0\b"


def folder_bytes(path):
    if os.path.isfile(path):
        return os.path.getsize(path)
    return sum(os.lstat(os.path.join(d, f)).st_size for d, _, fs in os.walk(path) for f in fs)


def steps(tool, folder, modules):
    """Yields (name, function) in order; a function prepares and runs one step and returns its numbers."""
    state = {}

    def fresh():
        tool.forget()
        state["p"] = Project(tool.lang, folder, modules)

    def check(edit=None):
        if edit:
            getattr(state["p"], edit)()
        return tool.run(["check"], folder)

    def test(edit=None):
        if edit:
            getattr(state["p"], edit)()
        return tool.run(["test"], folder, tool.passed(2 * modules))

    return [("check from nothing", lambda: (fresh(), check())[1]),
            ("check unchanged", check),
            ("check after a body edit", lambda: check("edit_body")),
            ("check after a signature edit", lambda: check("edit_signature")),
            ("test from nothing", lambda: (fresh(), test())[1]),
            ("test unchanged", test),
            ("test after an edit one test reaches", lambda: test("edit_leaf"))]


def sees_errors(tool, folder, modules):
    """Not timed: a check that reuses results still has to refuse a program that became wrong."""
    tool.forget()
    p = Project(tool.lang, folder, modules)
    tool.run(["check"], folder)
    p.edit_wrong()
    tool.run(["check"], folder, rf"m{p.at}\.{tool.lang}", fails=True)


def hello(tool, build):
    folder = os.path.join(build, "hello-" + tool.lang)
    out = os.path.join(build, "hello-program-" + tool.lang)

    def go(mode):
        tool.forget()
        shutil.rmtree(folder, ignore_errors=True)
        tool.run(["new", os.path.basename(folder)], build)
        r = tool.run(["build"] + mode + ["-o", out], folder)
        r["bytes"] = os.path.getsize(out)
        return r

    dev, release = ([], ["--release"]) if tool.lang == "clack" else (["--dev"], [])
    return [("hello, development build from nothing", lambda: go(dev)), ("hello, release build from nothing", lambda: go(release))]


def measure(tools, plan, reps):
    """Runs the steps of all tools in turns, `reps` times; medians per step and tool."""
    got = {}
    for rep in range(reps):
        plans = {t.lang: plan(t) for t in tools}
        for i in range(len(next(iter(plans.values())))):
            for t in (tools if (rep + i) % 2 == 0 else tools[::-1]):
                name, run = plans[t.lang][i]
                got.setdefault(name, {}).setdefault(t.lang, []).append(run())
    out = {}
    for name, per in got.items():
        out[name] = {}
        for lang, rs in per.items():
            v = {k + "_median": round(statistics.median(r[k] for r in rs), 3) for k in ("cpu_ms", "wall_ms")}
            v.update({k + "_samples": [round(r[k], 3) for r in rs] for k in ("cpu_ms", "wall_ms")})
            v["peak_rss_bytes"] = max(r["rss"] for r in rs)
            if "bytes" in rs[0]:
                v["program_bytes"] = rs[-1]["bytes"]
            out[name][lang] = v
    return out


def show(title, table, langs):
    print(f"\n{title}\n{'':38s}" + "".join(f"{l + ' CPU':>13s}{l + ' wall':>13s}{'MiB':>8s}" for l in langs) + ("   CPU ratio" if len(langs) == 2 else ""))
    for name, per in table.items():
        row = "".join(f"{per[l]['cpu_ms_median']:11.1f}ms{per[l]['wall_ms_median']:11.1f}ms{per[l]['peak_rss_bytes'] / 1048576:8.1f}" for l in langs)
        if len(langs) == 2:
            row += f"   {per[langs[0]]['cpu_ms_median'] / max(per[langs[1]]['cpu_ms_median'], 0.001):8.2f}x"
        print(f"{name:38s}{row}", flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--clack", default="clack")
    ap.add_argument("--blood", default="blood")
    ap.add_argument("--clack-install", default="", help="what a Clack installation is, when it is more than the program itself")
    ap.add_argument("--blood-install", default="", help="the folder of the Blood installation (default: that of the program)")
    ap.add_argument("--lines", default="1000,10000,100000")
    ap.add_argument("--langs", default="clack,blood")
    ap.add_argument("--reps", type=int, default=5)
    ap.add_argument("--build-dir", default=os.path.join(HERE, "build", "tooling"))
    ap.add_argument("--out", default="")
    a = ap.parse_args()
    build = os.path.abspath(a.build_dir)
    os.makedirs(build, exist_ok=True)
    out = a.out or os.path.join(build, "results.json")
    tools = []
    for lang in [l for l in a.langs.split(",") if l]:
        if lang not in ("clack", "blood"):
            sys.exit(f"unknown language {lang}")
        path = shutil.which(getattr(a, lang))
        if not path:
            sys.exit(f"{lang} is not at {getattr(a, lang)}: say where with --{lang} PATH")
        tools.append(Tool(lang, os.path.realpath(path), build))
    langs = [t.lang for t in tools]
    doc = {"reps": a.reps, "platform": platform.platform(), "load_before": os.getloadavg(), "tools": {}, "install_bytes": {}, "projects": {}}
    try:
        for t in tools:
            t.forget()
            doc["tools"][t.lang] = t.run(["--version"], build)["said"].strip().splitlines()[0]
            where = getattr(a, t.lang + "_install") or (t.path if t.lang == "clack" else os.path.dirname(t.path))
            doc["install_bytes"][t.lang] = folder_bytes(where)
        print("Installed size: " + ", ".join(f"{l} {b / 1048576:.1f} MiB" for l, b in doc["install_bytes"].items()) + " (Clack also needs a C compiler)")
        doc["hello"] = measure(tools, lambda t: hello(t, build), a.reps)
        show("hello", doc["hello"], langs)
        print("Program size: " + "; ".join(f"{name.split(',')[1].split(' build')[0].strip()}: " + ", ".join(f"{l} {v['program_bytes']:,} bytes" for l, v in sorted(per.items()))
                                           for name, per in doc["hello"].items()))
        for want in [int(x) for x in a.lines.split(",") if x]:
            modules = max(4, round(want / MODULE_LINES))
            folder = lambda t: os.path.join(build, "project-" + t.lang)
            size = {t.lang: Project(t.lang, folder(t), modules).lines() for t in tools}
            for t in tools:
                sees_errors(t, folder(t), modules)
            table = measure(tools, lambda t: steps(t, folder(t), modules), a.reps)
            doc["projects"][str(want)] = {"modules": modules, "tests": 2 * modules, "lines": size, "steps": table}
            show(f"{modules} modules, {2 * modules} tests, lines: " + ", ".join(f"{l} {n:,}" for l, n in size.items()), table, langs)
    finally:
        for t in tools:
            shutil.rmtree(t.home, ignore_errors=True)
            for d in ("project-", "hello-"):
                shutil.rmtree(os.path.join(build, d + t.lang), ignore_errors=True)
            shutil.rmtree(os.path.join(build, f"hello-program-{t.lang}.dSYM"), ignore_errors=True)
            if os.path.exists(os.path.join(build, "hello-program-" + t.lang)):
                os.unlink(os.path.join(build, "hello-program-" + t.lang))
    doc["load_after"] = os.getloadavg()
    with open(out, "w") as f:
        json.dump(doc, f, indent=1)
    print(f"\n{out}")


if __name__ == "__main__":
    main()
