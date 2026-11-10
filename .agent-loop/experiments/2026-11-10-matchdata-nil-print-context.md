# 2026-11-10 — MatchData reads nil in a print context; `$~.size`

Item: M3, iteration 845. Frontier item (2): Ruby's nil answer for a MatchData
index on a non-participating group (which also unblocks `$~.size`).

## Measured oracle (CRuby 4.0.9)

- `m[2]` on a non-participating group is nil, and so is a `to_a` entry; Crystal's
  `MatchData#[]` raises for it. The emitter already used the `[]?` form in a
  nil-tolerant context, but a read inside an array/hash literal handed to
  `p`/`puts`/`print` was not recognised as nil-tolerant.
- `$~.size` is Ruby's named-group-only count (a pattern with named groups
  counts only those plus the whole match).

## Change

- `cr_in_print_context` walks a read's parents through array/hash literals to a
  `p`/`puts`/`print`/`pp` argument list; the MatchData index arm treats such a
  read as nil-tolerant (`m.not_nil![i]?`), exactly Ruby's nil-for-an-unmatched
  group. Other contexts keep their `[]` + assert.
- `$~.size`/`$~.length` route to a gated `SpLM.size` implementing Ruby's
  named-group rule (raising Ruby's NoMethodError when no match ran).

## Result

`test_regexp_matchdata_caps` REFUSED→**PASS**, byte-identical to CRuby (20
lines: the group/position reads, `to_a`/`captures`, the unmatched-group rows
and the `$~` block). Manifest delta is 2 programs; `test_regexp_quoted_named_group`
(already PASS) re-emitted at its print-context reads and still PASSes. No PASS
regression, no new DIFF.

Counts at HEAD: PASS **1,762**, DIFF 32, EXITDIFF 2, BUILDFAIL 198, REFUSED
**7,165** (9,159 programs).
