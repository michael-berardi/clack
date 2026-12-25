// Starts `clack lsp` and hands the editor over to it.
const vscode = require("vscode");
const { LanguageClient } = require("vscode-languageclient/node");

let client;

function make() {
  const command = vscode.workspace.getConfiguration("clack").get("path") || "clack";
  const server = { command, args: ["lsp"] };
  return new LanguageClient("clack", "Clack", server, {
    documentSelector: [
      { scheme: "file", language: "clack" },
      { scheme: "untitled", language: "clack" },
      { scheme: "file", pattern: "**/clack.toml" },
    ],
  });
}

async function start() {
  client = make();
  try {
    await client.start();
  } catch (e) {
    vscode.window.showErrorMessage(`Clack: \`clack lsp\` did not start: ${e.message || e}. Set "clack.path" to where clack is.`);
  }
}

async function stop() {
  const old = client;
  client = undefined;
  if (old) await old.stop().catch(() => {});
}

async function activate(context) {
  const again = async () => { await stop(); await start(); };
  context.subscriptions.push(
    vscode.commands.registerCommand("clack.restart", again),
    vscode.workspace.onDidChangeConfiguration((e) => { if (e.affectsConfiguration("clack.path")) again(); }),
  );
  await start();
}

module.exports = { activate, deactivate: stop };
