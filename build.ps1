$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
New-Item -ItemType Directory -Force -Path "$Root\build" | Out-Null

$Srcs = @(
  "$Root\compiler\common.c",
  "$Root\compiler\diag.c",
  "$Root\compiler\lexer.c",
  "$Root\compiler\macro.c",
  "$Root\compiler\parser.c",
  "$Root\compiler\closures.c",
  "$Root\compiler\slice.c",
  "$Root\compiler\sema.c",
  "$Root\compiler\generic.c",
  "$Root\compiler\mir.c",
  "$Root\compiler\verify.c",
  "$Root\compiler\codegen_c.c",
  "$Root\compiler\cas.c",
  "$Root\compiler\testcache.c",
  "$Root\compiler\benchrun.c",
  "$Root\compiler\fix.c",
  "$Root\compiler\driver.c",
  "$Root\compiler\macho.c",
  "$Root\compiler\elf.c",
  "$Root\compiler\embed.c",
  "$Root\compiler\package.c",
  "$Root\compiler\fetch.c",
  "$Root\compiler\wasm.c",
  "$Root\compiler\jsonrpc.c",
  "$Root\compiler\lsp_tree.c",
  "$Root\compiler\lsp_names.c",
  "$Root\compiler\lsp_look.c",
  "$Root\compiler\lsp_ask.c",
  "$Root\compiler\lsp.c",
  "$Root\compiler\main.c"
)

# The part of the standard library that is written in Clack, as text in the compiler.
foreach ($Part in "std", "methods") {
  $Text = Get-Content "$Root\runtime\clack_$Part.cl" | ForEach-Object { '"' + $_.Replace('\', '\\').Replace('"', '\"') + '\n",' }
  [IO.File]::WriteAllLines("$Root\build\$($Part)_library.h", $Text)
}

$RootEsc = $Root.Replace('\', '/')
if (Get-Command cl.exe -ErrorAction SilentlyContinue) {
  & cl.exe /nologo /O2 /std:c11 /W3 /D_CRT_SECURE_NO_WARNINGS "/DCLACK_ROOT_DIR=`"$RootEsc`"" "/I$Root\compiler" "/I$Root\runtime" "/I$Root\build" @Srcs "/Fe:$Root\build\clack.exe"
} elseif (Get-Command clang.exe -ErrorAction SilentlyContinue) {
  & clang.exe -O2 -std=c11 -Wall -Wextra -Wno-unused-parameter "-DCLACK_ROOT_DIR=`"$RootEsc`"" "-I$Root\compiler" "-I$Root\runtime" "-I$Root\build" @Srcs -o "$Root\build\clack.exe"
} elseif (Get-Command gcc.exe -ErrorAction SilentlyContinue) {
  & gcc.exe -O2 -std=c11 -Wall -Wextra -Wno-unused-parameter "-DCLACK_ROOT_DIR=`"$RootEsc`"" "-I$Root\compiler" "-I$Root\runtime" "-I$Root\build" @Srcs -o "$Root\build\clack.exe" -lm
} else {
  throw "No C11 compiler found (cl.exe, clang.exe, or gcc.exe required)."
}
Write-Host "[clack] built $Root\build\clack.exe"
