# Per-argument `p`/`puts`/`print` context, and a program `hash` fed to Crystal's hasher (2 PASS)

Date: 2026-11-04 (iteration 658)
Item: `STATE.md` frontier (11), the BUILDFAIL frontier — taken from the DIFF
inventory's `hash-key` row (`test_hash_key_user_hash_only`) after measuring it.

## First measurement: why the DIFF crashed

`bin/spinel --target crystal test/hash_key_user_hash_only.rb -S` + build + run
raised `Missing hash key: #<K …> (KeyError)` at
`p h.size, h[a], h[b], h[K.new(1)]`. Ruby's `Hash#[]` answers nil for a missing
key; the emitter's nil-tolerant `[]?` read is selected by `g->nil_ok`, and a
one-argument `p(h[:b])` does emit `h[:b]?` while `p 0, h[:b]` emitted `h[:b]`.

Cause: `cr_emit_call`'s output-helper arm set `g->nil_ok = 1` (and
`class_render`) ONCE before the argument loop, but every child emission clears
the flag (`cr_emit_expr` resets it for the node and only hands it back to the
reads that consult it), so every argument after the first lost Ruby's
nil-tolerant read (and the class-value rendering).

The second half is `$calls`: a program-defined `def hash` was emitted as
`def hash()` (0-argument), which Crystal's Hash never calls — it calls
`hash(hasher)`, answered by the default Object implementation — so the method
never ran and `p $calls > 0` was false.

## Change

1. `cr_emit_call`: set `nil_ok`/`class_render` per ARGUMENT inside the loop.
2. `cr_emit_class`: for a program class's 0-parameter, non-cmethod `hash`
   method, also emit `def hash(hasher); hasher.int(hash); end`, so Crystal's
   Hash buckets with the program's own hash (same collisions as Ruby) and runs
   its side effects. Gated to program classes (`cr_rb_builtin_class_name`
   excludes a reopened Crystal builtin, whose own hasher must stand) and to
   non-Struct classes.

## Validation

* `test_hash_key_user_hash_only`: byte-identical to CRuby (was a KeyError crash).
* Manifest delta: 24 programs (22 changed, 2 NEW-EMIT) — every one of them was
  emitted and run through `crystal_corpus.sh`, with exactly three transitions
  against the baseline:
  - `test_hash_key_user_hash_only` **DIFF→PASS**
  - `test_cmethod_default_new_subclass` **REFUSED→PASS** (its
    `method 'class' is not in the Crystal subset` refusal came from a
    non-first `p` argument losing `class_render`)
  - `test_namespaced_class_named_like_builtin_module` **REFUSED→BUILDFAIL** (the
    same refusal hid a build error; a recorded exposure, not a PASS regression)
* **0 PASS regressions** across the 24; gate green (`JOBS=12`; ledger agree=107
  refuse=19 diverge=2).

Counts at HEAD: **PASS 1,569 expected / DIFF 32 expected / BUILDFAIL 284
expected / REFUSED 7,272**.

## Notes

* `test_hash_key_user_hash_only`'s inventory row stays until the driver's full
  run re-baselines (it is DIFF in the committed baseline); five rows are now
  owed for removal.
* The `hash(hasher)` overload is a *display/container* bridge, not a Ruby
  surface: a program calling `.hash` directly keeps the 0-argument method (the
  boxed `sp_box_send` arm already answers it).
