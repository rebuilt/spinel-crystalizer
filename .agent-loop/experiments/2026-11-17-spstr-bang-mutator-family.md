# The remaining SpStr in-place String mutators (item (c))

Date: 2026-11-17 (driver iteration 1)

## Question

Item (c) of STATE's `## NEXT`: `squeeze!`/`lstrip!`/`rstrip!`/`delete!`/`tr!`/
`tr_s!`/`delete_prefix!`/`delete_suffix!` on a definite `SpStr`. The handoff
claimed only ONE single-obstacle program (`string_squeeze_empty_set`) and asked
to verify the multi-set `squeeze("")` question first.

## Measurement 1 — what the corpus actually stops on

For every program naming one of the nine mutators, the first `spinel-crystal-why`
line was collected at HEAD. The names are the FIRST obstacle of:

| program | first obstacle |
|---|---|
| `string_squeeze_empty_set` | `squeeze!` (2 sites) |
| `loop_size_hoist_mutators` | `chop!`, `delete!`, `delete!`, `lstrip!`, `rstrip!`, `squeeze!`, `tr!` (6 sites) |
| `string_delete_prefix_suffix_bang` | `delete_prefix!` x2, `delete_suffix!` x1 |
| `range_begin_end_polyarr_include_delete_bang` | `delete_prefix!`, `delete_suffix!` |
| `string_slice_bang_frozen` | `delete_prefix!` x2, `delete_suffix!` x2 |
| `issue_3227_bang_mutators` | `delete_prefix!` |
| `string_bang_mutators` | `delete!`, `tr!` |

So the family is worth up to seven programs, not one. The other programs that
mention these names stop earlier (`<<` on an unmodelled receiver, poly ivars,
lambda/proc, pattern matching) and are NOT claimed by this rung.

Negative result first: `squeeze("")` and the multi-SET `squeeze` semantics the
handoff worried about already agree. Proof: the non-bang half of
`string_squeeze_empty_set` (all 14 non-bang lines including `squeeze("", "a")`,
`squeeze("a", "")`, `squeeze("^a")` and `squeeze("^")`) was emitted and run with
the two `squeeze!` lines deleted — its output is exactly CRuby's. Crystal's
`String#squeeze` parses ranges and `^` like Ruby; only the lone `^` needs the
existing `\^` rewrite.

## Measurement 2 — CRuby's exact answers for the nine mutators

Probed on CRuby 4.0.9 (the corpus oracle). The non-obvious rules:

* `tr!`/`tr_s!` answer **nil iff no character was translated**, NOT "the text
  did not change": `"aab".tr!("a","a")` is `"aab"` (matched, text equal) and
  `"abc".tr!("z","y")` is nil.
* `delete!(*selectors)` takes the **intersection** of the selectors, not the
  union: `"hello".delete!("lo","o")` is `"hell"`; `"hello".delete!("l","o")`
  changes nothing (nil). Crystal's `String#delete(a,b)` ignores the extra
  arguments (`"hello".delete("l","o")` is `"hello"`), so the buffer cannot
  delegate a multi-selector delete to it.
* `delete_prefix!("")`/`"hello".delete_prefix!("zz")` are nil (text unchanged),
  `delete_prefix!("hel")` is the receiver.
* `chop!` on `""` is nil; on `"ab\r\n"` it drops both the `\r` and the `\n`.
* `squeeze!`/`lstrip!`/`rstrip!` are nil when the text did not change.

Also measured: `tr`/`tr_s` translation rules that Crystal's own `tr` does NOT
implement — `^` negation in the from-set (`"hello".tr("^aeiou",".")` is
`.e..o` in Ruby, `h.ll.` in Crystal), positional mapping (`a-y`→`b-z`), a
shorter to-set repeating its last char, an empty to-set deleting, `X-Y` ranges
and backslash escapes.

## Measurement 3 — a CRuby model, validated

A Ruby transcription of the planned algorithm (expand the set honouring
escapes and ranges; `^` complement; positional map; `tr_s` squeezes runs of
CHARs THAT CAME FROM THE TRANSLATION, which `"abca".tr_s("a","b") == "bbcb"`
pins) was compared with `String#tr`/`#tr_s` over 42 cases, including `^` with a
multi-char to-set, empty sets, a lone `^`, NUL bytes and UTF-8: **0 mismatches**.

The same algorithm written in Crystal (the exact SpStr reopen + SpTr module
this iteration emits) was then run against CRuby over 43 in-place operations
(the nine mutators, aliasing preserved): **byte-identical after two fixes that
the probe found** — the `tr!`/`tr_s!` nil rule above, and
`delete_prefix!("")` answering nil.

## Conclusion

The rung is: a gated `SpStr` reopen (cheap shape — `SpStr` itself is in the
unconditional prelude, so the methods go in `if (g->uses_spstr_bang_more)`) for
`chop!`, `squeeze!`, `lstrip!`, `rstrip!`, `delete!`, `delete_prefix!`,
`delete_suffix!`, `tr!`, `tr_s!`, plus a gated `SpTr` charset translator for
`delete!`/`tr!`/`tr_s!`. The emitter claims them only on a receiver the mutable
String model carries (`cr_value_is_spstr`) and only with literal charset
arguments; a definite immutable String keeps its named refusal (Crystal's
literal is frozen, Ruby's is mutable without the pragma — a guess would be a
divergence).

Note carried forward: the already-shipped `uses_spstr_prefix` reopen defines
`SpStr#delete(*others)` as a UNION over the selectors, where Ruby intersects
them. No corpus program reaches a two-selector non-bang `delete` on an `SpStr`
(the manifest delta of a fix would prove it), so it is left alone here and
recorded in STATE.
