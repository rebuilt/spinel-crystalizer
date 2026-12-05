# The blockless `gsub`/`gsub!` Enumerator on definite patterns, and aliased mutation tracking (n260, 2026-12-04)

Item: `test/gsub_bang_blockless_enum` (REFUSED at the n259 HEAD). `-S` reported
`method 'gsub!' is not in the Crystal subset` four times, at line 6 (the first
`s.gsub!(/b/)`) and onwards.

## Root causes measured

1. **The analyzer's stored-enumerator rewrite hides the receiver.** A local
   bound to a blockless enumerator and then `.each`-ed is rewritten by
   `desugar_stored_enum_each_at`: `e = s.gsub!(/b/)` becomes
   `(__enum_src_5 = s; __enum_src_5.gsub!(/b/))`, and `e.each { }` becomes
   `__enum_src_5.gsub!(/b/) { }` (the direct substitution, which is exactly
   Ruby's Enumerator#each for a bang gsub). `cr_local_mutated_string("s")`
   only matched a mutator call whose receiver READ is the name, so the gsub!
   on `__enum_src_5` did not mark `s` mutable: `s = "abcb".dup` stayed an
   immutable Crystal String and the allowlist refused every `gsub!`.
   (`--dump-ast` shows the pre-analysis tree, where the receiver is still
   `s`; the debug build printed `rkind=97 rname=__enum_src_5` at emission.)
2. **A definite-pattern blockless bang has no target.** `cr_emit_gsub_kind_dispatch`
   returned early for `pdef && rdef`, so `s.gsub!(/b/)` fell through to the
   SpStr mutator arm and emitted `SpStr#gsub!(pat)` with one argument — the
   buffer defines only `(pat, rep)` and `(pat, &block)`.
3. **The definite blockless non-bang arm printed Crystal's Enumerator.** The
   arm at `cr_emit_call_special` used `sp_gsub_enum`, whose value is
   `Enumerator(String)`: its inspect is `#<Enumerator(String):0x...>` where
   CRuby prints `#<Enumerator: "abcb":gsub(/b/)>`, and its `size` is not nil.

## Change

- `cr_read_is_alias_of`: a mutator call whose receiver is a local whose only
  same-scope write is a read of `name` (an alias) counts as a mutation of
  `name`. This is Ruby's own aliasing (`t = s; t << "b"` mutates `s`) and it
  follows the analyzer's synthetic `__enum_src_N`; chains are bounded.
- `cr_emit_gsub_kind_dispatch` claims a DEFINITE-pattern blockless `gsub!/`
  through `sp_gsub_iter(s.to_s, pat, "gsub!", s)`, so the lazy Enumerator is
  the value and a later walk edits the buffer (a plain String bang still
  refuses).
- the definite blockless `gsub` on a String receiver now also emits
  `sp_gsub_iter(s, pat, "gsub", nil)` (label, nil size, lazy `to_a`/`each`);
  the arm sets `uses_class_render_type_error` because the gated helper block
  references `TypeError`.

## Measurement

- Emission manifest delta is exactly five programs: `test_gsub_bang_blockless_enum`
  (NEW-EMIT), `test_hash_local_not_a_strbuf` (NEW-EMIT, the alias rule),
  `test_string_enum_arg_forms`, `test_srange_step_enum_roots`,
  `test_splat_gsub_runtime_length` (CHANGED).
- A 368-program targeted run (every `gsub`/`sub` mention, every
  `share_strings`/`strbuf`/`mutabl` mention, plus the hash-local test):
  **3 transitions, 0 PASS regressions, 0 new DIFF** —
  `test_gsub_bang_blockless_enum` REFUSED→PASS (byte-identical to CRuby, all
  14 lines), `test_hash_local_not_a_strbuf` REFUSED→PASS (byte-identical),
  `test_splat_gsub_runtime_length` BUILDFAIL→PASS (n259's gain confirmed).
- `test_string_enum_arg_forms` holds PASS; `test_srange_step_enum_roots`
  holds BUILDFAIL (its next seam is `("aa".."ad").step(2)`, where Crystal's
  `Range#step` compares an `SpStr`: `undefined method '>' for SpStr` — a
  String-Range rung, unrelated to this change).
- Gate green (agree=177, refuse=18, diverge=0), inventory clean.

Counts expected at HEAD: **2,660 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 138 /
REFUSED 6,321** (baseline 2,650 plus n254–n260).
