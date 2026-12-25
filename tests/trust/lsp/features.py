"""Every feature of `clack lsp`, through its pipes. features.py CLACK FOLDER"""
import json, os, signal, subprocess, sys, time
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from client import Gone, Server, applied, offset, position, spanned, uri

clack, folder = sys.argv[1], os.path.realpath(sys.argv[2])
bad = 0


def ok(what, holds, got=None):
    global bad
    print(("ok   " if holds else "FAIL ") + what + ("" if holds else f": {str(got)[:600]}"))
    bad += not holds


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)
    return path


# ---- a project of several files, with a package ----
shop, util = folder + "/shop", folder + "/util"
write(util + "/clack.toml", '[package]\nname = "util"\nversion = "0.1.0"\nentry = "src/lib.clack"\n')
write(util + "/src/lib.clack", "/// Twice as much.\npub fn double(x: i64) -> i64 { x * 2 }\npub struct Tag { pub name: String }\n")
write(shop + "/clack.toml", '[package]\nname = "shop"\nversion = "0.1.0"\nentry = "src/main.clack"\n\n[dependencies]\nutil = { path = "../util" }\n')
STOCK = """/// What is in the shop.
pub struct Stock { items: Vec<i64> }
impl Stock {
    pub fn new() -> Stock { Stock { items: vec![1, 2] } }
    /// All of it together.
    pub fn total(&self) -> i64 { let mut sum = 0; for x in &self.items { sum += *x; } sum }
}
"""
AREA = "use crate::stock::Stock;\npub fn area(r: i64) -> i64 { let s = Stock::new(); r * r * 3 + s.total() }\n"
MAIN = """mod stock;
mod geo;
fn main() {
    let s = stock::Stock::new();
    let t = util::Tag { name: "é😀".to_string() };
    println!("{} {} {}", s.total(), util::double(2), t.name);
    println!("{}", geo::circle::area(3));
}
"""
stock_file = write(shop + "/src/stock.clack", STOCK)
write(shop + "/src/geo/mod.clack", "pub mod circle;\n")
circle_file = write(shop + "/src/geo/circle.clack", AREA)
main_file = write(shop + "/src/main.clack", MAIN)

ONE = """use std::collections::HashMap;
/// A point.
struct Point { x: i64, y: i64 }
impl Point {
    /// Adds the parts.
    fn sum(&self) -> i64 { self.x + self.y }
    fn new(x: i64, y: i64) -> Point { Point { x, y } }
}
trait Shape { fn area(&self) -> i64; fn name(&self) -> String { "shape".to_string() } }
impl Shape for Point { fn area(&self) -> i64 { self.x * self.y } }
fn clamp(x: i64, lo: i64, hi: i64) -> i64
    requires { lo <= hi }
    ensures { result >= lo && result <= hi }
{
    if x < lo { lo } else if x > hi { hi } else { x }
}
fn wrong(k: i64) -> i64
    ensures { result > k }
{
    k
}
enum Kind { A(Point), B { n: i64 }, C }
fn main() {
    let point = Point::new(1, 2);
    let list = vec![point.sum(), 3];
    let words: Vec<String> = list.iter().map(|q| format!("{q}")).collect();
    let mut table = HashMap::new();
    table.insert("a".to_string(), point.area());
    let kind = Kind::A(point);
    match &kind { Kind::A(p) => println!("{}", p.x), Kind::B { n } => println!("{}", n), Kind::C => {} }
    if let Some(z) = table.get("a") { println!("{} {}", *z + clamp(3, 1, 2), words.len() + wrong(1) as usize); }
    //HERE
}
"""


def place(text, words, inside=0, nth=0):
    at = -1
    for _ in range(nth + 1):
        at = text.index(words, at + 1)
    return at + inside


# ---- the protocol ----
s = Server(clack, start=False)
ok("nothing before initialize", s.ask("textDocument/hover", {})["error"]["code"] == -32002)
s.raw(b"{ this is no json")
ok("what is no JSON gets an error, and the server goes on", s.reply(None)["error"]["code"] == -32700)
s.ask("initialize", {"capabilities": {}})
ok("an unknown method", s.ask("textDocument/nothing", {})["error"]["code"] == -32601)
s.tell("$/something", {})
ok("exit without shutdown is a failure", (s.tell("exit", None), s.process.wait(20))[1] == 1)
s = Server(clack, start=False)
s.process.stdin.close()
ok("the server ends with its editor", s.process.wait(20) == 1)

# ---- the project ----
s = Server(clack, root=shop)
ok("the project is checked before a file of it is open", s.until(lambda: any(r["method"] == "client/registerCapability" for r in s.requests)))
m = s.open(main_file)
ok("no error in the project", s.checked(m) == [], s.said)


def names(found):
    found = found if isinstance(found, list) else [found] if found else []
    return sorted((os.path.basename(e["uri"]), e["range"]["start"]["line"]) for e in found)


r = s.at("definition", m, place(MAIN, "total"))
ok("definition in another file", names(r) == [("stock.clack", 5)], r)
r = s.at("definition", m, place(MAIN, "double"))
ok("definition in a package", names(r) == [("lib.clack", 1)], r)
r = s.at("definition", m, place(MAIN, "circle"))
ok("definition of a module", names(r) == [("circle.clack", 0)], r)
r = s.at("references", m, place(MAIN, "total"), context={"includeDeclaration": True})
ok("references in all files", names(r) == [("circle.clack", 1), ("main.clack", 5), ("stock.clack", 5)], r)
r = s.at("references", m, place(MAIN, "total"), context={"includeDeclaration": False})
ok("references without the declaration", names(r) == [("circle.clack", 1), ("main.clack", 5)], r)
r = s.at("rename", m, place(MAIN, "total"), newName="amount")
ok("rename in all files", sorted(os.path.basename(k) for k in r.get("changes", {})) == ["circle.clack", "main.clack", "stock.clack"], r)
c = s.at("completion", m, place(MAIN, "double"))
ok("completion in a package", {i["label"] for i in c["items"]} == {"double", "Tag"}, c)
c = s.at("completion", m, place(MAIN, "area"))
ok("completion in a module", "area" in {i["label"] for i in c["items"]}, c)
r = s.ask("workspace/symbol", {"query": "tot"})
ok("workspace symbols", ("total", "Stock") in {(x["name"], x.get("containerName")) for x in r}, r)
after = place(MAIN, '", s.total') + 3
s.edit(m, place(MAIN, "t.name"), place(MAIN, "t.name") + 6, "t.nam")
r = s.checked(m)
ok("an error behind characters of two units", [spanned(s.texts[m][1], d["range"]) for d in r] == ["t.nam"], r)
s.edit(m, place(MAIN, "é😀") + 2, place(MAIN, "é😀") + 2, "é")
ok("an edit behind such a character", '"é😀é"' in s.texts[m][1] and len(s.checked(m)) == 1)
s.replace(m, MAIN)
ok("and it is gone", s.checked(m) == [])
k = s.open(stock_file)
s.edit(k, place(STOCK, "total"), place(STOCK, "total") + 5, "sum")
s.checked(k)
ok("a change that is not saved has errors in files that are not open",
   s.until(lambda: len(s.said.get(uri(circle_file), {}).get("diagnostics", [])) == 1 and len(s.said[m]["diagnostics"]) == 1), s.said)
s.close(k)
ok("the file counts again when its text is closed", s.until(lambda: not s.said[uri(circle_file)]["diagnostics"] and not s.said[m]["diagnostics"]), s.said)
write(circle_file, AREA.replace("s.total()", "s.totl()"))
s.tell("workspace/didChangeWatchedFiles", {"changes": [{"uri": uri(circle_file), "type": 2}]})
ok("a file that something else changed", s.until(lambda: len(s.said[uri(circle_file)]["diagnostics"]) == 1), s.said)
write(circle_file, AREA)
s.tell("workspace/didChangeWatchedFiles", {"changes": [{"uri": uri(circle_file), "type": 2}]})
s.until(lambda: not s.said[uri(circle_file)]["diagnostics"])
t = s.open(shop + "/clack.toml")
s.replace(t, "[package\n")
ok("a clack.toml that cannot be read says so", s.until(lambda: s.said.get(t, {}).get("diagnostics")), s.said)
s.close(t)
s.until(lambda: not s.said[t]["diagnostics"])
r = s.at("rename", m, place(MAIN, "circle"), newName="round")
ok("a module is not renamed without its file", "error" in r, r)
ok("shutdown and exit", s.stop() == 0)

# ---- a file on its own ----
s = Server(clack)
u = s.open(folder + "/one.cl", ONE)
r = s.checked(u)
ok("a promise that is not proved is a warning", [(d["severity"], d["code"]) for d in r] == [(2, "CL5010")], r)


def hover(words, inside=0, nth=0):
    r = s.at("hover", u, place(s.texts[u][1], words, inside, nth))
    return r["contents"]["value"] if r else ""


ok("hover: an inferred type", s.until(lambda: "table: HashMap<String, i64>" in hover("table")), hover("table"))
h = hover("clamp(3")
ok("hover: signature, contract, and what is proved", "fn clamp(x: i64, lo: i64, hi: i64) -> i64" in h and "requires lo <= hi" in h and "`ensures result >= lo && result <= hi`: proved" in h and "requires: proved" in h, h)
h = hover("wrong(1")
ok("hover: a promise that is not proved is not called proved", "result > k`: not proved" in h, h)
ok("hover: the comment before it", "Adds the parts." in hover("sum()"), hover("sum()"))
ok("hover: the library", "fn insert(&mut self" in hover("insert"), hover("insert"))
ok("hover: a field", "x: i64" in hover("p.x", 2), hover("p.x", 2))
ok("hover: a closure's parameter", "i64" in hover("|q|", 1), hover("|q|", 1))
ok("hover: nothing on an empty place", s.at("hover", u, place(ONE, "\n{\n    if") + 1) is None)


def line_of(words, nth=0):
    return position(ONE, place(ONE, words, 0, nth))["line"]


def goes(method, words, inside=0, nth=0, **more):
    r = s.at(method, u, place(ONE, words, inside, nth), **more)
    return [x[1] for x in names(r)] if not (isinstance(r, dict) and "error" in r) else r


ok("definition of a method", goes("definition", "point.area", 6) == [line_of("impl Shape")])
ok("declaration: in the trait", goes("declaration", "fn area", 3, 1) == [line_of("trait Shape")])
ok("type definition", goes("typeDefinition", "kind {") == [line_of("enum Kind")])
ok("implementation of a trait", goes("implementation", "Shape {") == [line_of("impl Shape")])
ok("implementation of its method", goes("implementation", "area") == [line_of("impl Shape")])
r = s.at("definition", u, place(ONE, "insert"))
ok("definition in the library opens a text", r["uri"].startswith("file:") and "fn insert" in open(r["uri"][7:]).read().split("\n")[r["range"]["start"]["line"]], r)
r = s.at("documentHighlight", u, place(ONE, "table"))
ok("highlights", [(x["kind"], x["range"]["start"]["line"]) for x in r][0] == (3, line_of("let mut table")) and len(r) == 3, r)
r = s.at("prepareRename", u, place(ONE, "point ="))
ok("prepare a rename", r.get("placeholder") == "point", r)


def renamed(words, new, inside=0, nth=0):
    r = s.at("rename", u, place(ONE, words, inside, nth), newName=new)
    return applied(ONE, r["changes"][u]) if "changes" in r else r["error"]["message"]


r = renamed("x: i64, y: i64 }", "left")
ok("rename a field, where a variable has its name too", "struct Point { left: i64" in r and "Point { left: x, y }" in r and "self.left + self.y" in r and "p.left" in r and "fn new(x: i64" in r, r)
r = renamed("x: i64, y: i64) -> Point", "a")
ok("rename a parameter, where a field has its name too", "fn new(a: i64, y: i64) -> Point { Point { x: a, y } }" in r and "self.x + self.y" in r, r)
r = renamed("|q|", "word", 1)
ok("rename a name in a text", 'map(|word| format!("{word}"))' in r, r)
r = renamed("fn area", "extent", 3)
ok("rename a method of a trait in its impls and calls", r.count("extent") == 3 and "area" not in r, r)
for words, new, why, say in [("list =", "words", "words", "a variable"), ("clamp(x", "wrong", "wrong", "a function"), ("x: i64, y: i64 }", "y", "y", "a field"), ("sum(&self)", "new", "new", "a method"),
                             ("A(Point)", "C", "C", "a case"), ("clamp(x", "match", "match", "a word of the language"), ("clamp(x", "a b", "a b", "two words"), ("struct Point", "HashMap", "HashMap", "an import")]:
    r = renamed(words, new, 7 if words.startswith("struct") else 0)
    ok(f"rename refuses a clash: {say}", f"`{why}`" in r and "fn main" not in r, r)
ok("rename refuses the library", "library" in renamed("insert", "put"))
ok("rename refuses `main`", "main" in renamed("main()", "start") and "fn start" not in renamed("main()", "start"))
r = s.at("prepareRename", u, place(ONE, "match &kind"))
ok("rename refuses what is no name", "error" in r, r)


def offered(line, text=ONE):
    """What is offered where | stands in a line at //HERE."""
    at = text.index("//HERE") + line.index("|")
    s.replace(u, text.replace("//HERE", line.replace("|", "", 1)))
    r = s.at("completion", u, at)
    return {i["label"]: i for i in (r or {"items": []})["items"]}


c = offered("point.|")
ok("completion: fields and methods", {"x", "y", "sum", "area", "name"} <= set(c) and "clamp" not in c and "len" not in c, sorted(c))
ok("completion: details", c["x"]["detail"] == "i64" and "-> i64" in c["sum"]["detail"], c["sum"])
r = s.ask("completionItem/resolve", c["sum"])
ok("completion: the comment of what is chosen", "Adds the parts." in r["documentation"]["value"], r)
ok("completion: in half a statement before another", "sum" in offered("let z = point.|\n    let w = 1;"))
ok("completion: in half a call", "sum" in offered('println!("{}", point.|'))
ok("completion: after a chain", "sum" in offered('let m: HashMap<String, Point> = HashMap::new(); m.get("a").unwrap().|'))
ok("completion: a list", {"push", "len", "iter", "sort_by"} <= set(offered("list.|")))
ok("completion: a text", {"trim", "split", "len"} <= set(offered('"abc".|')))
c = offered("po|")
ok("completion: names in scope", {"point", "clamp", "Point", "Kind", "println!", "let"} <= set(c) and c["clamp"]["textEdit"]["newText"] == "clamp($0)", sorted(c))
ok("completion: nothing that is declared later", "later" not in offered("lat|; let later = 1;"))
ok("completion: cases", set(offered("let k = Kind::|;")) == {"A", "B", "C"})
ok("completion: functions of a type", {"new", "sum"} <= set(offered("Point::|")))
ok("completion: fields of a literal that are not there yet", set(offered("let p = Point { x: 1, | };")) == {"y"})
ok("completion: a module of the library", {"read_to_string", "File"} <= set(offered("std::fs::|")))
c = offered("let q: Po|")
ok("completion: types only", "Point" in c and "point" not in c and "clamp" not in c, sorted(c))
ok("completion: variables in a text", "point" in offered('println!("{po|}")') and "clamp" not in offered('println!("{cl|}")'))
ok("completion: not in a comment, nor in a text", not offered("// po|") and not offered('"po|"'))
c = offered("let b = BTreeMa|")
ok("completion: with the `use` it needs", "use std::collections::BTreeMap;" in json.dumps(c["BTreeMap"].get("additionalTextEdits")), c.get("BTreeMap"))
c = offered("|", "use std::collections::{HashMap, //HERE};\nfn main() {}\n")
ok("completion: in a `use`", "BTreeMap" in c and "main" not in c, sorted(c))


def signature(line):
    at = ONE.index("//HERE") + line.index("|")
    s.replace(u, ONE.replace("//HERE", line.replace("|", "", 1)))
    return s.at("signatureHelp", u, at)


r = signature("clamp(1, |")
ok("signature help in half a call", r and r["activeParameter"] == 1 and r["signatures"][0]["label"] == "fn clamp(x: i64, lo: i64, hi: i64) -> i64" and "requires lo <= hi" in r["signatures"][0]["documentation"]["value"], r)
r = signature("clamp(point.sum(), Point::new(1, |), 2)")
ok("signature help: the inner call", r and "fn new(" in r["signatures"][0]["label"] and r["activeParameter"] == 1, r)
r = signature('table.insert("a".to_string(), |)')
ok("signature help: a method of the library", r and "insert(" in r["signatures"][0]["label"] and r["activeParameter"] == 1, r)
s.replace(u, ONE)
s.checked(u)
r = s.of("documentSymbol", u)
tree = {x["name"]: [y["name"] for y in x.get("children", [])] for x in r}
ok("document symbols", tree.get("Point") == ["x", "y"] and tree.get("impl Point") == ["sum", "new"] and tree.get("Kind") == ["A", "B", "C"] and "main" in tree, tree)
everything = {"start": {"line": 0, "character": 0}, "end": {"line": 99, "character": 0}}
hints = lambda: {spanned(ONE, {"start": {"line": h["position"]["line"], "character": 0}, "end": h["position"]}).split()[-1]: h["label"] for h in s.of("inlayHint", u, range=everything)}
ok("inlay hints", s.until(lambda: hints().get("point") == ": Point" and hints().get("list") == ": Vec<i64>" and hints().get("table") == ": HashMap<String, i64>") and "words:" not in hints(), hints())


def colored(**more):
    legend, out, line, column = s.can["capabilities"]["semanticTokensProvider"]["legend"]["tokenTypes"], [], 0, 0
    d = s.of("semanticTokens/" + ("range" if more else "full"), u, **more)["data"]
    for i in range(0, len(d), 5):
        line, column = line + d[i], d[i + 1] + (0 if d[i] else column)
        a = offset(s.texts[u][1], {"line": line, "character": column})
        out.append((spanned(s.texts[u][1], {"start": {"line": line, "character": column}, "end": {"line": line, "character": column + d[i + 2]}}), legend[d[i + 3]]))
    return out


r = colored()
want = {("Point", "struct"), ("Shape", "interface"), ("Kind", "enum"), ("B", "enumMember"), ("sum", "method"), ("clamp", "function"), ("lo", "parameter"), ("x", "property"), ("x", "parameter"), ("table", "variable"), ("q", "parameter"), ("println", "macro"),
        ("fn", "keyword"), ("ensures", "keyword"), ("/// A point.", "comment"), ("3", "number"), ("i64", "type"), ("collections", "namespace")}
ok("semantic tokens", want <= set(r), want - set(r))
part = colored(range={"start": {"line": 1, "character": 0}, "end": {"line": 3, "character": 0}})
ok("semantic tokens of a part", 0 < len(part) < len(r) and ("Point", "struct") in part and ("clamp", "function") not in part, part)
r = s.of("foldingRange", u)
ok("folding", {"startLine": line_of("impl Point"), "endLine": line_of("impl Point") + 3} in r, r)
r = s.of("selectionRange", u, positions=[position(ONE, place(ONE, "lo <= hi"))])[0]
widths = []
while r:
    widths.append(len(spanned(ONE, r["range"])))
    r = r.get("parent")
ok("selection grows", widths[0] == 2 and widths == sorted(set(widths)) and widths[-1] == len(ONE), widths)
s.replace(u, "fn  main( ){let x=1;\nprintln!(\"{}\",x);}\n")
r = s.of("formatting", u, options={"tabSize": 4, "insertSpaces": True})
write(folder + "/format.cl", s.texts[u][1])
subprocess.run([clack, "fmt", folder + "/format.cl"], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ok("formatting is `clack fmt`", applied(s.texts[u][1], r) == open(folder + "/format.cl").read(), r)
s.replace(u, applied(s.texts[u][1], r))
ok("formatting: nothing to do", s.of("formatting", u, options={}) == [])
s.replace(u, "fn main() { let s = \"abc; }")
ok("formatting: half a program stays as it is", s.of("formatting", u, options={}) is None)


def repaired(line, title, text=ONE):
    """The text with the fix of that title, and what is still wrong with it."""
    t = text.replace("//HERE", line)
    s.replace(u, t)
    found = [d for d in s.checked(u) if d["severity"] == 1]
    actions = [a for d in found for a in s.of("codeAction", u, range=d["range"], context={"diagnostics": [d]})]
    for a in actions:
        if a["title"] == title:
            s.replace(u, applied(t, a["edit"]["changes"][u]))
            return s.texts[u][1], [d["message"] for d in s.checked(u) if d["severity"] == 1], a
    return "", [d["message"] for d in found], [a["title"] for a in actions]


for line, title, want in [("match Kind::C { Kind::A(p) => {} }", "Add the missing match arms", "Kind::B { .. } => todo!(),"), ("match Some(1) { Some(x) => {} }", "Add the missing match arm", "None => todo!(),"),
                          ("match 3 { 1 => {} }", "Add the missing match arm", "_ => todo!(),"), ("match Some(true) { Some(true) => {}, None => {} }", "Add the missing match arm", "Some(_) => todo!(),"),
                          ('println!("{}", clmp(1, 0, 3));', "Change to `clamp`", "clamp(1, 0, 3)"), ('println!("{}", wrds.len());', "Change to `words`", "words.len()"), ("words.lne();", "Change to `len`", "words.len()"),
                          ('println!("{}", Point::new(1, 2).summ());', "Change to `sum`", ".sum()"), ("let w: Pont = Point::new(1, 2);", "Change to `Point`", "let w: Point"), ("let w = Point { x: 1 };", "Add the missing field", "x: 1, y: todo!()"),
                          ("let m: BTreeMap<String, i64> = BTreeMap::new();", "Add `use std::collections::BTreeMap;`", "use std::collections::HashMap;\nuse std::collections::BTreeMap;\n"), ('let a = 1; a = 2; println!("{}", a);', "Make `a` mutable", "let mut a = 1"),
                          ("let g = 1\n    let h = 2;", "insert a semicolon", "let g = 1;")]:
    text, left, action = repaired(line, title)
    ok(f"fix: {title}", want in text and not left, (left, action))
text, left, action = repaired("", "Add the missing method", ONE + "struct Dot {}\nimpl Shape for Dot {}\n")
ok("fix: Add the missing method", "fn area(&self) -> i64 {\n        todo!()" in text and not left, (left, action))
ok("a fix that is sure is preferred, with its diagnostic", action and action["isPreferred"] and len(action["diagnostics"]) == 1, action)

# ---- cancelled and late ----
s.replace(u, ONE)
s.checked(u)
a = {"textDocument": {"uri": u}, "position": {"line": 2, "character": 8}}
bodies = [json.dumps({"jsonrpc": "2.0", "id": 9001, "method": "textDocument/hover", "params": a}), json.dumps({"jsonrpc": "2.0", "id": 9002, "method": "textDocument/hover", "params": a}), json.dumps({"jsonrpc": "2.0", "method": "$/cancelRequest", "params": {"id": 9002}})]
s.process.stdin.write(b"".join(b"Content-Length: %d\r\n\r\n%s" % (len(b), b.encode()) for b in bodies))
s.process.stdin.flush()
ok("a request that is cancelled", "result" in s.reply(9001) and s.reply(9002).get("error", {}).get("code") == -32800)

# ---- the compiler stops, or never does: the server goes on ----
BIG = "".join(f"fn f{i}(a: i64, b: i64) -> i64 {{ let c = a * {i} + b; let d = if c > {i} {{ c - a }} else {{ b + c }}; d * 2 + c }}\n" for i in range(9000)) + 'fn main() { println!("{}", f1(1, 2)); }\n'
b = s.open(folder + "/big.cl", BIG)


def child():
    r = subprocess.run(["pgrep", "-P", str(s.process.pid)], capture_output=True, text=True).stdout.split()
    return int(r[0]) if r else None


def with_child(send):
    end = time.time() + 30
    while time.time() < end:
        if c := child():
            try:
                os.kill(c, send)
                return True
            except ProcessLookupError:
                pass
        time.sleep(0.002)


ok("a check that crashes", with_child(signal.SIGSEGV) and s.until(lambda: "did not come to its end" in json.dumps(s.said.get(b, {}))), s.said.get(b))
s.edit(b, 0, 0, "// again\n")
ok("the next one says how it is", s.checked(b) == [], s.said[b])
s.edit(b, 0, 0, "// once more\n")
ok("a check that hangs", with_child(signal.SIGSTOP))
began = time.time()
r = s.at("hover", b, BIG.index("f3(") + len("// again\n// once more\n"))
ok("does not hold up an answer", r and "fn f3" in r["contents"]["value"] and time.time() - began < 20, r)
s.edit(b, 0, 0, "// and an edit ends it\n")
ok("and the next edit ends it", s.checked(b) == [], s.said[b])
s.close(b)

# ---- the same answers after a thousand edits as at first, and no more memory ----
broken = [ONE.replace("//HERE", x) for x in ("point.nope();", "let = 3;", "match kind {", "let x: i64 = \"a\"; clamp(1);", "", "}", "let v = list; let w = list;")]


def fresh(text):
    path = write(folder + "/fresh.cl", text)
    r = json.loads(subprocess.run([clack, "check", "--json", path], capture_output=True, text=True).stdout)
    return [(d["code"], d["byte_start"], d["byte_end"], d["message"]) for d in r["diagnostics"]]


def memory():
    return int(subprocess.run(["ps", "-o", "rss=", "-p", str(s.process.pid)], capture_output=True, text=True).stdout)


def served(text):
    s.replace(u, text)
    bytes_at = lambda p: len(text[:offset(text, p)].encode())
    return [(d["code"], bytes_at(d["range"]["start"]), bytes_at(d["range"]["end"]), d["message"]) for d in s.checked(u) if d["code"] != "CL5010"]


def same():
    for text in broken:
        a, b = fresh(text), served(text)
        if [x[:3] for x in a] != [x[:3] for x in b] or not all(y[3].startswith(x[3]) for x, y in zip(a, b)):
            return a, b
    return True


r = same()
ok("the same diagnostics as `clack check`", r is True, r)


def work(n):
    for i in range(n):
        t = broken[i % len(broken)]
        s.replace(u, t)
        s.at("completion", u, (i * 37) % len(t))
        s.of("semanticTokens/full", u)
        s.of("inlayHint", u, range=everything)


work(300)
s.checked(u)
before = memory()
work(1000)
s.checked(u)
after = memory()
ok("memory does not grow with the edits", after - before < 3000, f"{before} KB, then {after} KB")
r = same()
ok("and the same after all those edits", r is True, r)
ok("shutdown and exit", s.stop() == 0)

# ---- positions in UTF-8 ----
s = Server(clack, encodings=["utf-8", "utf-16"])
u = s.open(folder + "/utf8.cl", 'fn main() { let a = "é😀"; b(); }\n')
r = s.checked(u)
ok("positions in UTF-8, if the editor can", s.can["capabilities"]["positionEncoding"] == "utf-8" and r[0]["range"]["start"]["character"] == len('fn main() { let a = "é😀"; '.encode()), r)
s.stop()
sys.exit(bad > 0)
