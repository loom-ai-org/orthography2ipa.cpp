# o2i_ir: a C++17 interpreter of the orthography2ipa IR v1

`o2i_ir` reads one canonical IR document of
[orthography2ipa](https://github.com/TigreGotico/orthography2ipa)
(`docs/ir/o2i-ir-v1.md`) and turns text into IPA. It ports the reference
interpreters `orthography2ipa/ir/interpreter.py` and `interpreter.lua` at
commit `ba5ef2a1d7049e7b38e799b8875a4fd12abc44e0`. The output must be
byte-identical to the reference on the IR v1 conformance vectors.

## Constraints

1. No third-party dependency: the C++17 standard library only. No ICU, no
   Boost, no regex library, no platform Unicode functions. The JSON reader
   and the pattern matcher are in `src/`.
2. Unicode facts come from the IR: `chars.ranges` (char bits) and
   `char_maps` (NFC, casefold, lowercase), as section 4 of the contract
   requires. `data/unidata.json` is a copy of
   `orthography2ipa/ir/unidata.json` at the pinned commit: the compiler
   builds those IR tables from it, and the interpreter does not read it.
3. No language knowledge in the code: no language codes and no
   per-language branches. The IR drives every stage.

The interpreter refuses an IR whose `ir_version`, primitive version or
predicate version it does not know. The error text contains
`unsupported primitive version`.

## Build

```sh
cmake -S ir -B build -DCMAKE_BUILD_TYPE=Release \
      -DO2I_CONFORMANCE_DIR=/path/to/orthography2ipa/tests/conformance/ir-v1
cmake --build build -j4
ctest --test-dir build --output-on-failure
```

The directory is a standalone CMake project, and `add_subdirectory(ir)`
also works. Targets:

| Target | Kind | Use |
|---|---|---|
| `o2i_ir` | static library | `#include <o2i/ir.hpp>` |
| `o2i-ir` | CLI | `o2i-ir IR.json [width] < lines`: one IPA line per input line |
| `o2i-ir-conformance` | test runner | `o2i-ir-conformance FILE.jsonl...` |

When `O2I_CONFORMANCE_DIR` is not set, CMake skips the conformance test.

## API

```cpp
#include <o2i/ir.hpp>

o2i::ir::Interpreter it(ir_json);                // donors: second argument
std::string ipa = it.transcribe("text", 1);       // width 1: greedy
auto dropped = it.unmapped("text");               // unknown and digit chars
auto sylls = it.syllables("word");                // written syllables (S5)
auto [dotted, stressed] = it.syllabify_text("text", "written");
it.set_lexicon({{"word", "ipa"}});
```

Errors are `o2i::ir::Error` exceptions with the reference message text.
Codepoint overloads (`std::u32string`) of `transcribe`, `syllables` and
`syllabify_text` exist for callers that hold codepoint arrays.

## Conformance

```sh
o2i-ir-conformance /path/to/tests/conformance/ir-v1/*.jsonl
```

The runner prints `N in`, `N pass` and `N fail` for each file, for each
record kind and in total, with the first failures of each file. The exit
status is 1 when a record fails or when no record ran. The vectors are not
in this repository.

`NOTES-doc-gaps.md` lists the facts that the contract does not give and
that this port took from the reference code.
