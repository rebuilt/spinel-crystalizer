# `String#dup` emits the shared-mutable buffer (1 PASS, 3 exposures)

Date: 2026-11-02 (iteration 487). Item from STATE/BLOCKERS: the parked
mutable-string rung — "emit `String#dup` as `SpStr.new(recv)`".

## The gap

Ruby's `String#dup` is a MUTABLE copy; Crystal's answers an immutable `String`.
So `s = "hot".dup; s << "!"` kept the `String is immutable` refusal even though
the program's own value is mutable. Measured probe:

```
spinel-crystal-why: method '<<' is not available on this receiver (...)
spinel: d1.rb:2: ... (1 total outside the subset)
```

## Fix

An earlier candidate — emit `SpStr.new(recv)` for EVERY `dup`/`clone` on a
String — is manifest-wide and would hand back an SpStr to programs that treat the
copy as a String (`size`, `-`, `gsub` unions, ...). The emitter instead asks the
one question that matters at the binding site: is this LOCAL the receiver of a
String mutator anywhere in its scope? Only then does the mutable buffer exist in
the program's semantics. The new `cr_local_mutated_string` predicate covers the
mutator family (`<<`, `concat`, `[]=`, `replace`, `insert`, `clear`, the bang
forms, `setbyte`, `prepend`), and the write emits
`name = SpStr.new(<receiver>)`, registering the local in `spstr_locals` so every
later read dispatches through the mutator overloads.

## Measurement

Manifest delta is four programs, all REFUSED at the baseline:

```
test_strbuf_local_fresh_rewrite   REFUSED -> PASS
test_share_strings_boxed_puts     REFUSED -> BUILDFAIL
test_splat_gsub_runtime_length    REFUSED -> BUILDFAIL
test_string_mutation_plus         REFUSED -> BUILDFAIL
```

The three exposures are next seams, not the dup semantics: a `print_value`
parameter typed `(SpStr | String | Nil)` receiving an Integer; `String#gsub` with
a `Regex | String` union argument; and Ruby's unary minus on a String
(`p(-("minus"))`). The same trade iteration 478 rejected (2 PASS / 7 exposures)
now measured at 1 PASS / 3 exposures; landed because the change is sound and the
exposures are individually named, but recorded as a debt against M3.

Not done here: `map(&:dup)` / `dup` of an SpStr array still not tracked as
`Array(SpStr)`, and `SpStr#[]=` still lacks Ruby's out-of-range IndexError text —
both were part of the same parked rung.

Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD:
**PASS 1,431, DIFF 90 (2 fixable), BUILDFAIL 320, REFUSED 7,316**.
