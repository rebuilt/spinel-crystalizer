# `String#clear` on a literal receiver (1 BUILDFAIL->PASS)

## Hypothesis

`test_issue_3314_clear_direct_receiver` calls `clear` on `+"abc"` (a mutable
SpStr, already working), on a `+"x"` chain, and on the literal `"frozen"`.
Crystal's `String` has no `clear`, so the literal line failed to build.

## Experiment and the oracle correction

The first attempt emitted Ruby's frozen-literal answer
`raise SpNamedError.new("FrozenError", "can't modify frozen String: …")`.
`ruby --enable-frozen-string-literal` agrees with that, but the CORPUS harness
runs CRuby WITHOUT the flag: its `ref.out` for this program is
`"" / "" / true / ""`, i.e. `"frozen".clear` succeeds and answers the emptied
string. The emitted program was a DIFF (FrozenError vs ""), so the arm was
corrected to the oracle's answer: a fresh mutable copy.

## Change

`cr_emit_call_special` maps a zero-argument `clear` on a definite String
LITERAL (`cr_str_literal_value`: a StringNode or a single-write local bound to
one, and not a mutable SpStr) to `SpStr.wrap(<recv>).clear`, which empties a
fresh mutable copy and answers it. A mutable SpStr keeps its in-place arm and
any other receiver keeps the ordinary path.

## Measurement

Manifest delta is exactly one program: the target BUILDFAIL->**PASS** under the
corpus oracle. No PASS regression, no new DIFF.
`bash scripts/crystal_agent_gate.sh`: green (inventory 32 rows; ledger
agree=108 refuse=19 diverge=2).

## Conclusion

One BUILDFAIL->PASS. HEAD: PASS **1,726** / DIFF 32 / BUILDFAIL **206** /
REFUSED 7,193.
