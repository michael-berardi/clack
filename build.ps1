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
  "$Root\compiler\sema.c",
  "$Root\compiler\generic.c",
  "$Root\compiler\mir.c",
  "$Root\compiler\verify.c",
  "$Root\compiler\codegen_c.c",
  "$Root\compiler\cas.c",
  "$Root\compiler\driver.c",
  "$Root\compiler\macho.c",
  "$Root\compiler\elf.c",
  "$Root\compiler\embed.c",
  "$Root\compiler\package.c",
  "$Root\compiler\fetch.c",
  "$Root\compiler\main.c"
)

$RootEsc = $Root.Replace('\', '/')
if (Get-Command cl.exe -ErrorAction SilentlyContinue) {
  & cl.exe /nologo /O2 /std:c11 /W3 /D_CRT_SECURE_NO_WARNINGS "/DCLACK_ROOT_DIR=`"$RootEsc`"" "/I$Root\compiler" "/I$Root\runtime" @Srcs "/Fe:$Root\build\clack.exe"
} elseif (Get-Command clang.exe -ErrorAction SilentlyContinue) {
  & clang.exe -O2 -std=c11 -Wall -Wextra -Wno-unused-parameter "-DCLACK_ROOT_DIR=`"$RootEsc`"" "-I$Root\compiler" "-I$Root\runtime" @Srcs -o "$Root\build\clack.exe"
} elseif (Get-Command gcc.exe -ErrorAction SilentlyContinue) {
  & gcc.exe -O2 -std=c11 -Wall -Wextra -Wno-unused-parameter "-DCLACK_ROOT_DIR=`"$RootEsc`"" "-I$Root\compiler" "-I$Root\runtime" @Srcs -o "$Root\build\clack.exe" -lm
} else {
  throw "No C11 compiler found (cl.exe, clang.exe, or gcc.exe required)."
}
Write-Host "[clack] built $Root\build\clack.exe"
