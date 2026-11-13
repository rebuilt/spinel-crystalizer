# Dir#path answers a fresh String (iteration 967)

## Hypothesis

Iteration 966 left `dir_path_copy_identity` refused because Ruby's `Dir#path`
returns a NEW String on every call while the emitter spelled the call plainly.
The claim to test: a gated `sp_str_fresh(s) = String.build { |io| io << s }`
reproduces Ruby's answer for identity (`equal?`) and for `frozen?`, since
Crystal's immutable String `dup`/`clone` are identity and cannot copy.

## Measurements

Probe (`/tmp/exp/dirpath/probe.cr`, Crystal 1.21):

```
d = Dir.open(".")
d.path.same?(d.path)                                    # true   (same object)
String.build { |io| io << d.path }
      .same?(String.build { |io| io << d.path })        # false  (distinct)
d.close; d.path                                         # "."  (no IOError)
Dir.new(".").path                                       # "."
```

CRuby 4.0.9 oracle for `test/dir_path_copy_identity.rb`:

```
[false, false]      # a.equal?(b), a.frozen?
[".", "."]
false               # d.to_path.equal?(d.to_path)
false               # x = [d, 1][0]; x.path.equal?(x.path)
"."
false               # after close
"."
```

The unpatched emitter answered `true` at all four identity sites: Crystal hands
back the stored object, so `sp_ident(d.path(), d.path())` is true. `to_path` is
a name translation to `path` (`cr_translate_name`, before the call-special
arms), and `x = [d, 1][0]` folds to `x = d`, so `cr_local_folded_elem_ty`
already answers TY_DIR for it (the same gate the Dir `entries`/`pos=` arms use).

## Result (landed)

Three pieces:

1. a gated `sp_str_fresh(s : String) : String` (`String.build { |io| io << s }`),
   emitted only when used (`g->uses_str_fresh`);
2. an emitter arm in `cr_emit_call_special` for `path`/`to_path` on a TY_DIR
   receiver (or a local that folds to one), spelling
   `sp_str_fresh(<recv>.path)`, gated off a program method of the name;
3. `cr_str_frozen_static` answers `false` for such a read — directly or through
   a local whose only write is one (`cr_is_dir_path_call`) — but only when the
   program contains no `freeze` call: a local written once from `d.path` could
   be frozen afterwards, and answering "unfrozen" there would be wrong. (The
   String-literal arm already carries the same `!g->has_freeze_call` guard.)

Hand-checked first: the emitted `.cr` was built and diffed against CRuby
(`IDENTICAL`) before the helper was landed.

Manifest delta is exactly 4 programs: `test_dir_path_copy_identity` (new
emission, REFUSED→PASS) plus `test_boxed_dir_io_names`, `test_dir_handle_objects`
and `test_issue_3250` (re-emitted, all held their status). A 219-program subset
(every `test/dir_*` file, every corpus program mentioning `Dir`, and iteration
966's eight frozen? gains) reads 33 PASS / 2 BUILDFAIL / 184 REFUSED with exactly
one transition: the target. The `SpStr#[]=` value forms are untouched, as
instructed.

## Residual (the next item)

`string_conformance_batch6` needs BOTH halves: the `SpStr#[]=` VALUE forms
(`u[0,2] = v`, `w["bc"] = v`, a Range index — Crystal's `[]=` answers an IO,
and the wrapper must answer the assigned argument with receiver, key and value
evaluated once in Ruby's order) and `f = -s0; f.frozen?` — a `-@` result read
through a local, which `cr_str_frozen_static` does not follow yet (the `-@`
answer itself is `true`, so generalising the local arm for the true answers is
safe; only a guessed `false` needs the `freeze` guard).
