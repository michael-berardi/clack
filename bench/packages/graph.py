"""Deterministic synthetic dependency graph + per-ecosystem source rendering.

build_graph(seed) returns plain Python data (the generator hook for any adapter,
including Clack):

  {"seed": int, "go_prefix": "pkgbench.test", "versions": ["1.0.0", ... "1.4.0"],
   "files_per_version": 12, "file_bytes": ~3000,
   "app":  {"name": "app", "version": "0.1.0", "deps": [(name, min_version), ...20]},
   "packages": {name: {"layer": int,
                       "versions": {ver: {"deps": [(dep_name, min_version), ...]}}}},  # 200
   "add":  {"name": "pkgadd", "layer": 10, "versions": {...}}}   # package used by the `add` scenario

Dependency semantics: every dependency means "caret from min_version", i.e.
>=min_version,<2.0.0 (all versions are 1.x). All 200 packages are reachable
from the app, and every package is the *newest* version (1.4.0) under every
resolver family: newest-wins (npm/cargo/uv) and Go's minimal version
selection (each non-top package has an "anchor" dependent whose latest
version requires it at 1.4.0; the app requires its 20 direct deps at 1.4.0).
"""
import random

SEED = 20260101
N_PKGS = 200
LAYERS = 10
DIRECT = 20
VERSIONS = ["1.0.0", "1.1.0", "1.2.0", "1.3.0", "1.4.0"]
LATEST = VERSIONS[-1]
FILES = 12
FILE_BYTES = 3000          # mean; each file 2800..3200 bytes
GO_PREFIX = "pkgbench.test"
MAX_DEPS = 5


def pkg_name(i):
    return f"pkg{i:03d}"


def build_graph(seed=SEED):
    rng = random.Random(seed)
    per = N_PKGS // LAYERS
    layer = lambda i: i // per
    deps = {i: set() for i in range(N_PKGS)}
    for i in range(per, N_PKGS):
        want = rng.randint(0, MAX_DEPS)
        pool = list(range(0, layer(i) * per))
        deps[i] = set(rng.sample(pool, min(want, len(pool))))
    top = list(range(N_PKGS - DIRECT, N_PKGS))
    # every non-top package needs a dependent (reachability + anchor)
    dependents = {i: [d for d in range(N_PKGS) if i in deps[d]] for i in range(N_PKGS)}
    for j in range(N_PKGS - DIRECT - 1, -1, -1):
        if not dependents[j]:
            cands = [d for d in range(N_PKGS) if layer(d) > layer(j) and len(deps[d]) < MAX_DEPS]
            d = rng.choice(cands)
            deps[d].add(j)
            dependents[j].append(d)
    anchor = {j: rng.choice(dependents[j]) for j in range(N_PKGS - DIRECT)}
    packages = {}
    for i in range(N_PKGS):
        vers = {}
        for vi, v in enumerate(VERSIONS):
            dl = []
            for d in sorted(deps[i]):
                m = VERSIONS[-1] if (vi == len(VERSIONS) - 1 and anchor[d] == i) else VERSIONS[rng.randrange(len(VERSIONS))]
                dl.append((pkg_name(d), m))
            vers[v] = {"deps": dl}
        packages[pkg_name(i)] = {"layer": layer(i), "versions": vers}
    add_deps = [pkg_name(i) for i in (10, 50, 120)]
    add = {"name": "pkgadd", "layer": LAYERS,
           "versions": {v: {"deps": [(d, VERSIONS[1 + k % 3]) for k, d in enumerate(add_deps)]} for v in VERSIONS}}
    g = {"seed": seed, "go_prefix": GO_PREFIX, "versions": list(VERSIONS),
         "files_per_version": FILES, "file_bytes": FILE_BYTES,
         "app": {"name": "app", "version": "0.1.0", "deps": [(pkg_name(i), LATEST) for i in top]},
         "packages": packages, "add": add}
    assert reachable(g) == N_PKGS, "graph not fully reachable"
    return g


def reachable(g):
    seen, stack = set(), [d for d, _ in g["app"]["deps"]]
    while stack:
        n = stack.pop()
        if n in seen:
            continue
        seen.add(n)
        for v in g["packages"][n]["versions"].values():
            stack.extend(d for d, _ in v["deps"])
    return len(seen)


def all_packages(g):
    """name -> {"versions": {...}} including the `add` package."""
    out = dict(g["packages"])
    out[g["add"]["name"]] = g["add"]
    return out


# ---------------------------------------------------------------- sources
_srng = random.Random(7)
_SYL = ["ka", "to", "mi", "re", "sun", "bal", "dor", "fin", "gla", "hex", "jor", "lum", "nev", "pri", "qua", "ros", "sil", "tar", "vex", "wyn", "zor", "ond", "eld", "ith"]
WORDS = ["".join(_srng.choice(_SYL) for _ in range(_srng.randint(1, 3))) for _ in range(400)]


def _fn(lang, i, k, c1, c2):
    if lang == "js":
        return f"function f{i}_{k}(a, b) {{\n  return (a * {c1} + b) ^ {c2};\n}}\nexports.f{i}_{k} = f{i}_{k};\n\n"
    if lang == "py":
        return f"def f{i}_{k}(a, b):\n    return (a * {c1} + b) ^ {c2}\n\n\n"
    if lang == "rs":
        return f"pub fn f{i}_{k}(a: u64, b: u64) -> u64 {{\n    a.wrapping_mul({c1}u64).wrapping_add(b) ^ {c2}u64\n}}\n\n"
    if lang == "go":
        return f"func F{i}_{k}(a, b uint64) uint64 {{\n\treturn (a*{c1} + b) ^ {c2}\n}}\n\n"
    raise ValueError(lang)


def make_file(g, name, ver, i, lang, dep_names):
    rng = random.Random(f"{g['seed']}/{name}/{ver}/{i}")
    target = 2800 + rng.randrange(401)
    consts = [(rng.randrange(1 << 20, 1 << 40), rng.randrange(1 << 20, 1 << 40)) for _ in range(5)]
    cm = "#" if lang == "py" else "//"
    head = ""
    if lang == "go":
        head = f"package {name}\n\n"
        if i == 0 and dep_names:
            head += "import (\n" + "".join(f'\t_ "{g["go_prefix"]}/{d}"\n' for d in dep_names) + ")\n\n"
    elif lang == "rs" and i == 0:
        head = "".join(f"pub mod m{k};\n" for k in range(1, FILES)) + "\n"
    elif lang == "js":
        head = "'use strict';\n"
    head += f"{cm} {name} {ver} file {i}\n"
    body = head + "".join(_fn(lang, i, k, a, b) for k, (a, b) in enumerate(consts))
    while len(body) + 100 < target:
        body += cm + " " + " ".join(rng.choice(WORDS) for _ in range(9)) + "\n"
    r = target - len(body)                      # exact length; the cut never splits the comment marker
    if r >= 4:
        body += (cm + " " + " ".join(rng.choice(WORDS) for _ in range(30)))[:r - 1] + "\n"
    else:
        body += "\n" * r
    assert len(body) == target
    return body.encode()


def render(g, name, ver, lang):
    """-> [(relative_path, bytes)] : exactly FILES source files for one version."""
    deps = [d for d, _ in all_packages(g)[name]["versions"][ver]["deps"]]
    out = []
    for i in range(FILES):
        if lang == "js":
            p = "index.js" if i == 0 else f"m{i}.js"
        elif lang == "rs":
            p = "src/lib.rs" if i == 0 else f"src/m{i}.rs"
        elif lang == "go":
            p = f"{name}.go" if i == 0 else f"m{i}.go"
        elif lang == "py":
            p = f"{name}/__init__.py" if i == 0 else f"{name}/m{i}.py"
        out.append((p, make_file(g, name, ver, i, lang, deps)))
    return out
