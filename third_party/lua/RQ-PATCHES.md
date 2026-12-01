# RQ MOD changes to Lua

This folder is Lua 5.4.9, built into the engine (`src/meson.build`, `onelua.c`): the tag `v5.4.9` of
github.com/lua/lua without its `testes` folder, whose `.c` and `.h` files are those of lua.org's
`lua-5.4.9.tar.gz`. It is Lua's own code with the changes below. Each one is marked `RQ MOD` in the
source. Carry them over when Lua is updated, and run Lua's own test suite on the result.

It was Lua 5.4.7 until loader 2.76.0. Loader 2.76.1 took 5.4.9 for lua.org's fixes since 5.4.7,
among them the compiler's wrong code for a table in an enclosing function's local indexed by a
comparison (`T[x == 1]` inside a function read or wrote whatever a register held whenever the
comparison was true; 5.4.7's bug list, "Wrong code generation for indices with comparisons").

## Updating Lua

1. Take the release's tag from github.com/lua/lua, without `testes`. Check that its `.c` and `.h`
   files are the release's `src` (lua.org's `lua-5.4.x.tar.gz`, its sha256 on lua.org's download
   page), line endings aside.
2. Put it in this folder and carry the changes below over: the `diff -u` of the old tag's `lvm.c` and
   `onelua.c` against this folder's, applied to the new ones. The diff from the old folder to the new
   one is then the diff between the two tags, and nothing else.
3. Run Lua's test suite, as below, and name the new release in this file, the engine's `README.md`
   and `CREDITS.md`, and the first line of `dist/lua/rq.lua`.

## Running Lua's test suite

The suite is `lua-5.4.x-tests` from lua.org, run with two builds of this folder made with MSYS2's
UCRT64 gcc:

- the console interpreter, `gcc -O2 -std=c99 -o lua.exe onelua.c -lm`, which has both changes;
- one with Lua's internal test library, as Lua's own `makefile` builds it: every `l*.c` file but
  `onelua.c` compiled apart, `gcc -O0 -g -std=c99 -DLUA_USER_H='"ltests.h"' ... -o lua.exe -lm`. It
  has change 1, not change 2, which lives in `onelua.c`. It runs the parts the console interpreter
  skips ("testC not active"): the C API, the opcodes, the collector's states, memory checked.

In the suite's folder, with each:
`lua -e "_port=true; local n=0; os.tmpname=function() n=n+1; return [[C:\some\dir\t]]..n end" all.lua`.
On Windows `os.tmpname` names a file at the root of the drive, which `files.lua` and `verybig.lua`
cannot write, so it is pointed at a folder you can write to. `all.lua` runs every file and ends with
`final OK !!!`; on Windows it also skips `string.format`'s `%a` modifiers.

## 1. A tail call into another chunk is a plain call (loader 2.24.1)

`lvm.c`, `OP_TAILCALL`. When the callee is a Lua function from another chunk (its `Proto`'s `source`
is not the caller's), the VM calls it as `OP_CALL` does, keeping every result, and goes on with the
`OP_RETURN` that the compiler always puts after `OP_TAILCALL`. That `OP_RETURN` returns the call's
results, closes the upvalues and fixes the varargs, as it does for `return x, f()`.

A tail call within one chunk stays a tail call. So does one into a C function, which never took the
caller's frame in Lua 5.4.

Why: the loader names the calling mod by the nearest stack frame that runs a file in a mod's folder
(`rq.mod.id`, the sandbox's paths, the `rq.log` tag). A tail call such as
`return rq.ui.confirm(...)` used to replace the mod's frame with the loader's Lua, so the call ran as
if outside any mod.

What it costs:

- A chain of tail calls that crosses chunks grows the stack, as plain recursion does. It stops with
  "stack overflow" at about 499,000 levels.
- `debug.traceback` shows those frames where it showed `(...tail calls...)`.

Lua's test suite passes on the changed VM as on the unchanged one: `lua-5.4.7-tests` on 5.4.7
(2026-11-10, the console interpreter), `lua-5.4.9-tests` on 5.4.9 (2026-12-01, both builds).

## 2. File names in UTF-8 on Windows (loader 2.64.0)

`onelua.c`, before the libraries. On Windows, `fopen`, `freopen`, `remove` and `rename` in `lauxlib.c`,
`liolib.c`, `loadlib.c` and `loslib.c` go through small functions that turn a UTF-8 name into wide
characters and call `_wfopen`, `_wfreopen`, `_wremove` and `_wrename`. A name that is not valid UTF-8
is read in the system's code page, as the C library's own calls read it (each name of a `rename` on its
own). Lua's core, above the change in `onelua.c`, opens no file.

Why: the engine's paths are UTF-8, as libsys4's are, while the C library's calls read a name in the
system's code page. A mod's `io.open`, `require`, `dofile` and `loadfile` would fail in a folder named
outside ASCII, and no code page can spell every folder's name.

What it costs: a name in the system's code page whose bytes happen to be valid UTF-8 is read as UTF-8.

Lua's test suite (`lua-5.4.9-tests`, 2026-12-01, the console interpreter) passes on it, as on Lua
5.4.9 unchanged. The suite names its files in ASCII.
