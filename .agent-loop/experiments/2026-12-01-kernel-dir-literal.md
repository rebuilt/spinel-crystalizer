# n170 — `Kernel#__dir__` as a compile-time literal

## Hypothesis

Three programs refused SOLELY on `a compiler-synthesized helper call (__dir__)`
in the n169 census:

- `test/kernel_dir.rb`
- `test/autoload_literal_path.rb`
- `test/require_rewrites_tree.rb`

The C backend already translates it
(`src/codegen_call_kernel.c` ~106: `recv < 0 && sp_streq(name, "__dir__") &&
argc == 0` -> `an_node_dir(nt, id, dir, sizeof dir)` then a string literal).
The Crystal emitter had no arm, so the name fell into
`cr_emit_call_inner`'s `name[0] == '_' && name[1] == '_'` synthesized-helper
block and reached the final
`cr_mark_unsupportedf(g, id, "a compiler-synthesized helper call (`%s`)")`
at src/codegen_crystal.c:50305. The analyzer already types it `TY_STRING`
(src/analyze_infer.c:9480).

## Probe 1 — the `__dir__` arm alone

Arm added at the top of the `__` block (guarded by
`!cr_program_defines_method(g, "__dir__")`, since a program's own `__dir__` on
Object shadows Kernel's):

```
spinel-crystal-why: (none)   -> unsupported=0 for all three
```

Build + run against CRuby 4.0.9:

- `test/kernel_dir` — **IDENTICAL** (`true` / `true`)
- `test/autoload_literal_path` — `Unhandled exception: Nil assertion failed`
  at `gc/boehm.cr:193 in 'main'`
- `test/require_rewrites_tree` — the same crash

The emitted program is
`SpGlob.g_LOAD_PATH.not_nil!.unshift(sp_file_join(".../test", "..."))`, and
`@@LOAD_PATH : Array(String)? = nil`: `$LOAD_PATH` is an uninitialized SpGlob
slot, so `.not_nil!` raises before any output. Ruby's `$LOAD_PATH` exists from
the start.

## Probe 2 — hand-patch the slot

Inserting `SpGlob.g_LOAD_PATH = [] of String` before the first use in both
emitted `.cr` files makes both programs build and answer **IDENTICAL** to
CRuby. So the two seams are exactly (a) `__dir__` and (b) the `$LOAD_PATH`
slot.

Also measured: `$:` and `$-I` are refused outright as unsupported globals
(`the global variable '$:'`), and `$"` likewise, so only `$LOAD_PATH` needs
the slot.

## Landed

1. `__dir__` arm in `cr_emit_call_inner`'s `__` block — `an_node_dir`'s
   result through `cr_emit_escaped` as a Crystal string literal.

2. `$LOAD_PATH` becomes the third builtin-predefined global beside
   `$DEBUG`/`$VERBOSE`: `@@LOAD_PATH : Array(String)? = [] of String`. Exact
   for a MUTATION because every `require` is resolved at compile time.

3. `cr_load_path_read_ok` (the read's parent is a call whose RECEIVER is the
   read, named `unshift`/`prepend`/`push`/`append`/`<<`/`insert`/`clear`)
   gates the read: a program that hands the Array itself to the program
   (`p $LOAD_PATH`, `.size`, `-`, `include?`) observes Ruby's installation's
   own default entries, which no compile-time value can reproduce, so it keeps
   a NAMED refusal instead of answering differently (e.g. `p $LOAD_PATH.size`
   refuses, `$LOAD_PATH.unshift`+`.include?` refuses at the `include?`).

## Result

3 REFUSED→PASS, byte-identical to CRuby 4.0.9:
`test_kernel_dir`, `test_autoload_literal_path`, `test_require_rewrites_tree`.

Manifest delta is EXACTLY those three programs (2,552 emitted / 6,607 refused
of 9,159), which also proves no other program in the corpus carries a
`$LOAD_PATH` global. The 112-program `*require*`/`*autoload*`/`*dir*` family
subset went 24 PASS / 2 DIFF / 86 REFUSED with those three REFUSED→PASS and no
other transition. Ledger gains `kernel_dir_is_a_source_literal` (AGREE) and
`load_path_value_read` (REFUSE) — `agree=164 refuse=18 diverge=0`. Gate green.

Counts at HEAD: **2,415 PASS / DIFF 34 / EXITDIFF 2 / BUILDFAIL 101 /
REFUSED 6,607** (the driver's next run re-baselines).

## Residuals recorded

- A `$LOAD_PATH` value read is refused by name (above). If a future rung models
  Ruby's default load path (it would have to be an environment-derived literal
  list, inherently machine-specific), that refusal can be lifted.
- `$:`, `$-I`, `$"` (and `$LOADED_FEATURES`) still refuse as unsupported
  globals; `test/load_path.rb` needs all four names to be ONE Array
  (`$:.equal?($LOAD_PATH)`), so it stays refused.
- `__FILE__` as a VALUE is still unsupported (`SourceFileNode`); `__dir__` no
  longer depends on it, and the require rewrite handles the `__FILE__` shapes
  at compile time.
