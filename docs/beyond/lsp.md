# The language server

## For the changelog

- **`clack lsp`** is a language server for editors, in C, with nothing but the C library. An editor starts it and talks to it over standard input and output. `editors/` has an extension for VS Code and settings for Neovim, Helix and Zed.
- It checks the whole project as you type, before you save, with the compiler itself: the same errors, borrow checks and unproved promises as `clack check`. A new edit stops the check that runs.
- Hover shows the signature, the comment, the contract, the inferred type, and of each promise whether it is proved. What is not proved is never called proved.
- Completion works in half-typed code: names in scope, methods and fields of the receiver's type, modules, enum cases, packages. Signature help shows the parameter you are at.
- Definition, declaration, type, implementations, references, highlights, symbols of a file and of the project, colors by meaning, inferred types next to `let`, folding, growing selections, and formatting with `clack fmt`.
- Rename changes every use in every file, and refuses a name that would clash or change what the program means.
- Quick fixes: the missing arms of a `match`, the nearest name, and every fix a diagnostic carries.
- Fixed: a generic function that calls itself with a new closure each time made the compiler run without end. It is the error CL3099 now.
- Fixed: `for x in ..n` crashed the compiler in some programs, and `for x in ..` was taken without a word. Both are errors that say what to write.
- Fixed: whether a type has references in it could be answered from an earlier question about another type.
- Fixed: a method that its trait has with `self`, written without one, crashed the compiler after it had reported the error.

## For the guide

### In your editor

`clack lsp` is a language server. `editors/README.md` says how to set up VS Code, Neovim, Helix and Zed; any other editor that knows the protocol starts `clack lsp` with the folder of `clack.toml` as the root. A file that belongs to no project is checked on its own.

The server never writes to your files, and asks no network. A package that is not there yet is an error in `clack.toml` until `clack install` has fetched it.

## How it works (for ARCHITECTURE.md)

- `jsonrpc.c`: messages and JSON. `lsp.c`: open texts, projects, when to check; one thread, one `poll` loop. `lsp_tree.c`: a parser that never gives up, for text that is broken at the moment. `lsp_names.c`: what a name means and which type an expression has. `lsp_look.c`: a check in a child process. `lsp_ask.c`: the answers.
- Requests are answered from the server's own trees and from what the last check said about types and proofs, so they do not wait for a check.
- A check runs in a forked child. The compiler keeps state in static tables and leaves its memory to the end of the process; a fork gives each check a fresh copy, so a repeated check says what a first one says, and memory does not grow. A crash, an endless loop (120 seconds) or too much memory ends the child, and the editor is told; the server goes on.
- The diagnostics go to the editor first. Then the child goes on to the types. A program that did not need the stage that knows all types goes through it for that, and stops there, without proving anything again.
- The first edit after a pause is checked at once. Edits that follow closely wait until they pause.
- Hooks in the compiler: `clack_watch` (types and calls, as `generic.c` finds them), `clack_unsaved` (the text an editor has), `BuildRequest.seen`. All are NULL in every other command.

## Against `blood lsp` 0.0.22

The same program in both languages (functions, structs, loops, calls between modules), 6 modules with 1,038 lines and 100 modules with 17,300. Both servers got the same requests in turns on a busy Apple Silicon Mac; medians in milliseconds; CPU time is that of the server and of everything it started.

| | Clack, 1,038 lines | Blood | Clack, 17,300 lines | Blood |
| --- | --- | --- | --- | --- |
| an edit that makes an error: until it is shown | 2.5 (10.1 CPU) | 20.5 (18.6 CPU) | 27 (58 CPU) | 204 (372 CPU) |
| the edit that mends it: until the error is gone | 7.6 (14.7 CPU) | 14.1 (13.0 CPU) | 127 (155 CPU) | 197 (354 CPU) |
| hover | 0.03 | 0.05 | 0.04 | 0.07 |
| definition | 0.02 | 0.05 | 0.03 | 0.10 |
| symbols of a file | 0.06 | 0.07 | 0.07 | 0.10 |
| folding | 0.08 | 0.04 | 0.09 | 0.07 |
| symbols of the project | 0.03 | 0.03 | 0.13 | 0.15 |
| memory of the server | 4 MB | 40 MB | 22 MB | 191 MB |

Where Blood is ahead: folding, by 0.02 to 0.04 ms, and 13% less CPU time for a mended error in the small program.

`blood lsp` answers diagnostics, hover, definition, symbols of a file and of the project, and folding. `clack lsp` answers those, and completion, signature help, declaration, type definition, implementations, references, highlights, rename, semantic tokens, inlay hints, formatting, selection ranges and quick fixes. Blood's editor files have colors for VS Code, Sublime, Zed and Neovim, and a tree-sitter grammar of its own; its VS Code extension starts no server. Clack has no tree-sitter grammar of its own: Neovim, Helix and Zed use the Rust one, and the server's semantic tokens.
