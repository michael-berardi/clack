"""Cut and broken versions of the sources in this repository, and requests on each. broken.py CLACK ROOT FOLDER FILES (0: all of them)"""
import os, pathlib, random, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from client import Gone, Server, position, uri

clack, root, folder, count = sys.argv[1], pathlib.Path(sys.argv[2]), sys.argv[3], int(sys.argv[4])
pick = random.Random(7)
files = sorted(f for d in ("examples", "tests/trust") for f in (root / d).rglob("*") if f.suffix in (".cl", ".clack", ".rs", ".rt") and f.stat().st_size < 200000)
if count:
    files = pick.sample(files, min(count, len(files)))
BITS = ["{", "}", "(", ")", "<", ">", ".", "::", "..", '"', "'", "|", "&", "fn ", "let ", "match ", "impl ", "for ", "use ", "#[", "/*", 'r#"', "::<", "=>", "é😀", "\0"]
places = ["completion", "hover", "signatureHelp", "definition", "typeDefinition", "implementation", "references", "documentHighlight", "prepareRename"]
wholes = ["documentSymbol", "semanticTokens/full", "inlayHint", "foldingRange", "selectionRange", "codeAction"]
s, bad, texts, asked, stopped = Server(clack), 0, 0, 0, []
for n, f in enumerate(files):
    text = f.read_text(errors="replace")
    u = s.open(f"{folder}/broken/{n}/main{f.suffix}", text)
    try:
        for round in range(4):
            at = pick.randrange(len(text) + 1)
            now = text[:at] if round < 2 else text[:at] + pick.choice(BITS) + text[at:] if round == 2 else text[:at] + text[at + pick.choice([1, 2, 10, 100]):]
            s.replace(u, now)
            texts += 1
            for m in pick.sample(places, 4):
                r = s.at(m, u, min(at, len(now)), context={"includeDeclaration": True})
                asked += 1
                if isinstance(r, dict) and r.get("error", {}).get("code", -32803) != -32803:
                    bad += 1
                    print(f"FAIL {m} in {f} at {at}: {r}")
            whole = {"start": position(now, 0), "end": position(now, len(now))}
            s.of(pick.choice(wholes), u, range=whole, positions=[position(now, len(now) // 2)], context={"diagnostics": []})
            asked += 1
            if round in (0, 2) and any("did not come to its end" in d["message"] for d in s.checked(u, 300)):
                stopped.append(f"{f}, round {round}, at {at}")
                pathlib.Path(folder, f"stopped{len(stopped)}{f.suffix}").write_text(now)
    except (Gone, OSError, TimeoutError) as e:
        print(f"FAIL {f}, round {round}, at {at}: {e!r}")
        sys.exit(1)
    s.close(u)
# Long chains: what is around the one before, 20000 times.
for i, (before, link) in enumerate([("a", ".b()"), ("1", " + 1"), ("f", "()"), ("a", "?"), ("a", "[0]"), ("1", " as i64"), ("if a {1}", " else if a {1}"), ("", "-"), ("", "("), ("", "|x| "), ("", "a::<")]):
    text = "fn main() { let x = " + before + link * 20000 + "; }"
    u = s.open(f"{folder}/broken/long{i}/main.cl", text)
    try:
        for m in wholes:
            s.of(m, u, range={"start": position(text, 0), "end": position(text, len(text))}, positions=[position(text, 30)], context={"diagnostics": []})
        s.at("hover", u, 30)
    except (Gone, OSError, TimeoutError) as e:
        print(f"FAIL a chain of {link!r}: {e!r}")
        sys.exit(1)
    s.close(u)
for x in stopped:
    print(f"FAIL the compiler stopped on a broken version of {x}; the server went on")
print(("FAIL " if bad else "ok   ") + f"{texts} broken versions of {len(files)} files, {asked} requests: the server answered them all")
sys.exit(bool(bad or stopped or s.stop()))
