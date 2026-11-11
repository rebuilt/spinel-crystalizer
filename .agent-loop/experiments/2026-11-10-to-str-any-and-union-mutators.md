# `String#to_str` on a maybe-String receiver, and the `String | SpStr` mutator arms

Iteration 893, 2026-11-10. Target: `test/string_prepend_boxed_arg` (baseline
BUILDFAIL).

## Hypothesis

The HANDOFF said the emitted `Buf#prepend(v)` body was
`sp_mut_prepend(@str, v.to_str())` and Crystal's `String` has no `to_str`.
Ruby's `String#to_str` answers the receiver itself, so a maybe-String receiver
needs a dispatch spelling. Two unknowns to measure:

1. does a two-overload helper (`String` arm = the receiver, generic arm =
   `v.to_str`) suffice, or does the generic return type have to be unannotated?
2. does the program then stop on a second seam (the ivar slot's emitted union)?

## Commands

```sh
bin/spinel --target crystal test/string_prepend_boxed_arg.rb -S > /tmp/exp/np/prog.cr
crystal build --release -o /tmp/exp/np/prog.bin /tmp/exp/np/prog.cr
ruby test/string_prepend_boxed_arg.rb > ref.txt
```

Baseline result: `Error: undefined method 'to_str' for String` at
`sp_mut_prepend(@str, v.to_str())`.

The emitted class declares `@str : String | SpStr` (the standard mutable-String
ivar spelling, `cr_ivar_is_spstr`), and `Buf#prepend(v)` is UNANNOTATED because
its two call sites disagree (a String and a Buf), so Crystal monomorphizes it
and the String instantiation is the one that fails.

## Hand-patched spellings measured

| spelling | result |
| --- | --- |
| `sp_to_str_any` with `: String` on the generic arm | build error: the generic arm's `v.to_str` is not a String (a `Buf#to_str` answers `String \| SpStr`) |
| same, generic arm unannotated | build error at `sp_mut_insert(@str, …)`: `expected argument #1 to be SpStr, not (SpStr \| String)` |
| + `sp_mut_prepend`/`sp_mut_insert` `String \| SpStr` arms (SpStr acts, String raises Ruby's NoMethodError) | byte-identical to CRuby |

The second finding was the surprise: without a union arm, `sp_mut_prepend`'s
GENERIC arm (`def sp_mut_prepend(s, x)` → raise NoMethodError) is the overload
Crystal picks for a `String | SpStr` receiver, so the program would have
compiled and printed the wrong answer. `sp_mut_insert` has no generic arm, which
is why it surfaced as a build error.

## Landed

- a `uses_to_str_any`-gated `sp_to_str_any(v : String) : String` /
  `sp_to_str_any(v)` pair, emitted when a zero-argument `to_str`'s receiver is
  `TY_STRING`, an unannotated poly parameter, or a maybe-SpStr read (a local in
  `spstr_maybe`, or a mutable-string ivar read);
- `sp_mut_prepend(s : String | SpStr, x)` and
  `sp_mut_insert(s : String | SpStr, i, other)` arms: the SpStr member mutates
  in place, the String member raises Ruby's NoMethodError.

A plain `TY_POLY`/`TY_UNKNOWN` receiver is deliberately NOT claimed: those may
carry a nil member, where the helper's generic arm would be a build error rather
than Ruby's NoMethodError.

## Measurement

Manifest delta is exactly 8 programs (the two helpers' users). All 8 re-run
through the corpus harness: 7 PASS / 1 BUILDFAIL, the target
`test_string_prepend_boxed_arg` BUILDFAIL→PASS byte-identically to CRuby and the
other BUILDFAIL (`test_string_boxed_local_iterator_element`) still at its next
seam. Zero PASS regressions, no new DIFF. Gate green.
