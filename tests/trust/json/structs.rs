use serde::{Deserialize, Serialize};
use serde_json::{json, Value};

#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
pub struct Pane {
    pub pane_id: String,
    pub is_active: bool,
    #[serde(default)]
    pub count: u32,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub title: Option<String>,
    #[serde(rename = "kind")]
    pub pane_kind: Kind,
    #[serde(default = "one")]
    pub scale: f64,
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub tags: Vec<String>,
}
fn one() -> f64 { 1.0 }

#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum Kind { TerminalView, WebView, Other(i64), Sized { width: u16, height: u16 } }

fn parse(s: &str) -> Result<Pane, String> {
    match serde_json::from_str::<Pane>(s) { Ok(p) => Ok(p), Err(e) => Err(e.to_string()) }
}
fn show(s: &str) {
    match parse(s) {
        Ok(p) => println!("{}", serde_json::to_string(&p).unwrap()),
        Err(e) => println!("error: {}", e),
    }
}
fn main() {
    show("{\"paneId\":\"a\",\"isActive\":true,\"kind\":\"terminal_view\"}");
    show("{\"paneId\":\"a\\n\\u00e9\",\"isActive\":true,\"kind\":{\"other\":-5},\"tags\":[\"x\",\"y\"],\"title\":\"t\",\"scale\":2.5}");
    show("{\"paneId\":\"a\",\"isActive\":true,\"kind\":{\"sized\":{\"width\":3,\"height\":70000}}}");
    show("{\"paneId\":\"a\",\"isActive\":true}");
    show("{\"paneId\":\"a\",\n \"isActive\":1}");
    show("{\"paneId\":\"a\",\"extra\":1}");
    show("{\"paneId\":\"a\",\"paneId\":\"b\"}");
    show("{\"kind\":\"nothing\"}");
    show("{\"paneId\":\"a\"");
    show("{\"paneId\":\"a\",}");
    show("[1]");
    show("nul");
    show("");
    let v: Value = serde_json::from_str("{\"b\":[1,-2,3.5,1e300,\"x\",null,true],\"a\":{\"z\":1,\"k\":2}}").unwrap();
    println!("{}", v);
    println!("{}", serde_json::to_string_pretty(&v).unwrap());
    println!("{:?}", v);
    println!("{}", v["a"]["k"]);
    println!("{}", v["b"][2]);
    println!("{}", v["none"]["deeper"]);
    if let Some(n) = v["b"][1].as_i64() { println!("{}", n); }
    if v["b"][4] == "x" { println!("is x"); }
    if v["a"]["z"] == 1 { println!("is 1"); }
    let name = "n".to_string();
    let w = json!({ "name": name, "list": [1, 2, { "deep": null }], "on": true, "pane": { "x": 1.5 }, "none": Option::<i64>::None });
    println!("{} {}", w, name);
    let same = json!({"on": true});
    if same["on"] == w["on"] { println!("same"); }
    let p = Pane { pane_id: "q".to_string(), is_active: false, count: 7, title: None, pane_kind: Kind::WebView, scale: 100000000000000000.0, tags: vec![] };
    let pv = serde_json::to_value(&p).unwrap();
    println!("{}", pv);
    let back: Pane = serde_json::from_value(pv).unwrap();
    println!("{}", back == p);
    println!("{}", serde_json::to_string_pretty(&p).unwrap());
}
