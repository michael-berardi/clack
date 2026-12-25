use std::collections::HashSet;
fn placeholder_title_rest<'a>(title: &'a str, is_label: &dyn Fn(&str) -> bool) -> Option<&'a str> {
    let numbered = title.strip_prefix("Terminal ")?;
    let rest = numbered.trim_start_matches(|c: char| c.is_ascii_digit());
    let default = rest.is_empty() || rest.strip_prefix(" — ").is_some_and(is_label);
    (rest.len() < numbered.len() && default).then_some(rest)
}
pub(crate) fn renumbered_title(title: &str, slot: u32, labels: &HashSet<String>) -> String {
    placeholder_title_rest(title, &|label| labels.contains(label)).map_or_else(|| title.to_string(), |rest| format!("Terminal {slot}{rest}"))
}
struct M { name: String, id: String }
fn all() -> Vec<M> { vec![M { name: "Gauss".into(), id: "gauss".into() }, M { name: "Claude Code".into(), id: "claude-code".into() }] }
fn manifests() -> Result<Vec<(M, i64)>, String> { Ok(all().into_iter().map(|m| (m, 1)).collect()) }
fn harness_labels() -> HashSet<String> {
    let known = manifests().unwrap_or_default().into_iter().flat_map(|(manifest, _)| [manifest.name, manifest.id]);
    known.chain(all().into_iter().flat_map(|cli| [cli.name, cli.id])).collect()
}
fn main() {
    let labels = harness_labels();
    println!("{} {}", labels.len(), labels.contains("Gauss"));
    println!("{}", renumbered_title("Terminal 9 — Gauss", 4, &labels));
    println!("{}", renumbered_title("Terminal 12", 3, &labels));
}
