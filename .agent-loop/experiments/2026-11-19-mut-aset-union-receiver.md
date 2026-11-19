# 2026-11-19 — the `String | SpStr` receiver on the index-write helpers

## Item

`## NEXT` (phase n5b) names one program: `test/string_ivar_reader_alias.rb`.
Phase n5b made `c.name` (a reader over a mutable-string ivar) a definite
mutator receiver, so the `[]=` arm now fires, but the emitted call does not
type check:

```
In a.cr:1818:17
 1818 | sp_mut_aset(c.name(), 0_i64, "X")
Error: expected argument #1 to 'sp_mut_aset' to be SpStr, not (SpStr | String)
Overloads are:
 - sp_mut_aset(s : SpStr, start : Int, length : Int, v)
 - sp_mut_aset(s : SpStr, i : Int, v)
 - sp_mut_aset(s : SpStr, pat : String, v)
 - sp_mut_aset(s : SpStr, r : Range, v)
```

The ivar slot for a mutable String is emitted `String | SpStr` (a mutable
String beside an immutable one), and the reader returns the slot, so the value
CRYSTAL holds is already Ruby's same object — only the helper's overload set is
too narrow. Iteration 893 landed exactly this arm on `sp_mut_prepend`/
`sp_mut_insert`; this rung applies it to the four `sp_mut_aset` shapes (the
single integer index with Ruby's bounds check, the (start, length) pair, the
String key, the Range).

## Hypothesis H1 — the union arm alone is enough

Hand-patched the emitted `.cr` with the four `s : String | SpStr` overloads,
each dispatching `s.is_a?(SpStr)` and raising Ruby's NoMethodError for the
immutable arm (the sibling shape). Result: **still a build error**, one line
later — and the error names a latent bug, not this program:

```
1854 | raise NoMethodError.new("undefined method '[]=' for an instance of String")
Error: undefined constant NoMethodError
```

## Hypothesis H2 — the gated helpers that raise NoMethodError do not declare it

`class NoMethodError < NameError` is emitted by a gate over a hand-written list
of `uses_*` flags (`uses_step`, `uses_step_iter`, `uses_to_i_any`,
`uses_case_op`, `uses_len_any`, `uses_sum_any`, `uses_no_method_error`). The
mutable-String blocks that RAISE it — `uses_mut_aset` (once its union arm
lands), `uses_mut_insert` (893), `uses_mut_prepend`/`uses_mut_prepend_n`
(792) — are not in that list. Every program that emits one of those blocks and
does not otherwise need the class is a build error waiting for its union arm to
be reached: 893's `sp_mut_insert(s : String | SpStr, …)` arm raises a constant
this program never declares.

Fix: add the four flags to that gate. Probe that a duplicate declaration is
harmless where the other site also fires (Crystal reopens a class whose
superclass matches):

```
$ printf 'class NameError < Exception\nend\nclass NameError < Exception\nend\n' > dup.cr
$ crystal build --release -o dup.bin dup.cr   # builds
```

## Result

Both pieces together: the hand-patched file builds and runs **byte-identical to
CRuby** (and matches the pinned `.expected`):

```
$ bin/spinel --target crystal test/string_ivar_reader_alias.rb -S > a.cr
$ crystal build --release -o a.bin a.cr        # after the two patches
$ ruby test/string_ivar_reader_alias.rb > ref.out; ./a.bin > got.out
$ diff -u ref.out got.out                      # identical
```

The program's other mutators were already carried: `upcase!` through
`sp_mut_upcase`'s untyped arm, `<<` through `sp_mut_shovel`'s, `insert` through
893's `String | SpStr` arm (which needed H2, not a new overload).

## Blast radius

The union overloads can only be selected where the existing `SpStr` overloads
do not type check, i.e. only in a program that today BUILDFAILs — a baselined
PASS cannot change resolution. The class declaration is new text for every
program that emits one of the four gated blocks and does not already declare the
class, so the manifest re-hashes that population: **11 of 9,159 programs**
(emitted/refused split unchanged at 2,278 / 6,881 — nothing newly emitted or
refused). All 11 re-ran through the corpus harness:

```
$ bash scripts/crystal_corpus.sh /tmp/opencode/exp-n6/subset.txt \
      /tmp/opencode/exp-n6/subset 4
BUILDFAIL 3   PASS 8      (programs: 11)
```

against 7 baselined PASS / 2 BUILDFAIL / 2 REFUSED: **the target
`test_string_ivar_reader_alias` moves to PASS** (byte-identical), the seven
baselined PASSes hold, and the three BUILDFAILs stay at their own next seam:

| program | next error |
| --- | --- |
| `test_dup_untyped_index_write_shape` | `undefined method '[]' for Int64` |
| `test_string_boxed_local_iterator_element` | `sp_mut_insert` ARGUMENT is `(Int64 | SpStr)` |
| `test_array_const_aset_reaches_no_user_aset` | `Array(String)#[]=` takes String, not SpStr |

No new DIFF. Ledger: a new `expect_agree` case
`mutable_string_reader_index_write` pins the shape (the probe above, verified
byte-identical to CRuby first).

## The one shape this rung does NOT reach

The 2-argument `[]=` with a **String or Range key in STATEMENT position** keeps
its native spelling (`VALUE position goes through the helper … the statement
form keeps the native spelling`), so on a union receiver it is still

```
Error: undefined method '[]=' for String (compile-time type is (SpStr | String))
```

Routing that statement arm through the helper is a separate emitter-site
decision (the helper arms it needs are now in place); measured here as
`c.name["z"] = "Q"` at statement level, and left for its own rung.

## The sibling that is NOT this rung

`test/array_const_aset_reaches_no_user_aset` (`LAST[0_i64] = s` storing an
`SpStr` into `Array(String)`) is the parked mutable-String VALUE model for a
container store — a different rung, unchanged here.
