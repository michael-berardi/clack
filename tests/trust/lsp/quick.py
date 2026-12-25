"""A large program: the server looks only at what an edit can have changed. The same edits to two servers, of which one looks at everything
each time: they must say the same faults, and know the same types. quick.py CLACK PROJECT WORK COUNT [SEED]"""
import os, pathlib, random, re, shutil, sys, time
from client import Server

clack, source, work, count = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
r = random.Random(int(sys.argv[5]) if len(sys.argv) > 5 else 1)
root = pathlib.Path(work) / "quick"
shutil.rmtree(root, ignore_errors=True)
shutil.copytree(source, root, ignore=shutil.ignore_patterns("build", ".git"))
files = sorted(str(f) for f in root.rglob("*") if f.suffix in (".cl", ".clack") and f.stat().st_size > 200 and "src" in f.parts)
servers = []
for large in ("0", "1000000"):
    os.environ["CLACK_LSP_LARGE"] = large
    servers.append(Server(clack, root=str(root)))
opened = {}
for f in files[:3]:
    for s in servers:
        opened[f] = s.open(f)


def faults(s):
    return {u: sorted((d["range"]["start"]["line"], d["range"]["start"]["character"], d["message"]) for d in s.checked(u)) for u in opened.values()}


def hints(s):
    out = {}
    for u in opened.values():
        end = {"line": s.texts[u][1].count("\n") + 1, "character": 0}
        out[u] = sorted((h["position"]["line"], h["position"]["character"], h["label"]) for h in s.of("inlayHint", u, range={"start": {"line": 0, "character": 0}, "end": end}))
    return out


def change(text):
    how = r.randrange(6)
    lines = text.split("\n")
    i = r.randrange(len(lines))
    if how == 0:
        return "\n".join(lines[:i] + lines[i + 1:])
    if how == 1:
        return "\n".join(lines[:i] + [""] + lines[i:])
    spots = [m for m in re.finditer({2: r"\b\d+\b", 3: r"(?m)^( +)(?=let |return |if )", 4: r"\bmut ", 5: r"(?<=let )[a-z]\w*"}[how], text)]
    if not spots:
        return text + "\n"
    m = r.choice(spots)
    new = {2: str(r.randrange(9)), 3: m[0] + "let zq = vec![1, 2];\n" + m[0], 4: "", 5: m[0] + "_"}[how]
    return text[:m.start()] + new + text[m.end():]


both = [faults(s) for s in servers]
assert both[0] == both[1], both
bad = compared = 0
for n in range(count):
    f = r.choice(list(opened))
    u = opened[f]
    was = servers[0].texts[u][1]
    now = change(was)
    for s in servers:
        s.replace(u, now)
    if r.randrange(3) == 0:  # and taken back at once, or after a look at it
        if r.randrange(2):
            [faults(s) for s in servers]
        now = was
        for s in servers:
            s.replace(u, now)
    a, b = (faults(s) for s in servers)
    if a != b:
        bad += 1
        print("faults differ", n, f, a, b)
    clean = not any(b.values())
    if clean:
        want = None
        end = time.time() + 30
        while time.time() < end:
            want = hints(servers[1])
            if (got := hints(servers[0])) == want:
                break
            time.sleep(0.05)
            for s in servers:
                try:
                    s.pump(0.01)
                except TimeoutError:
                    pass
        else:
            bad += 1
            print("types differ", n, f, [(u, set(got[u]) ^ set(want[u])) for u in got if got[u] != want[u]])
            pathlib.Path(work, "was").write_text(was); pathlib.Path(work, "now").write_text(now)
        compared += 1
    if not clean or r.randrange(2):
        for s in servers:
            s.replace(u, was)
for s in servers:
    s.stop()
if bad or not compared:
    print(f"FAIL {bad} of {count}, {compared} compared")
    sys.exit(1)
print("ok   a large program: the same faults and types as when all of it is looked at")
