# 2026-11-02 — `test_share_strings_boxed_puts` lands (+1 PASS)

Iteration 500. Frontier item (1): the last pieces of the rendering program, which
had been open since iteration 491's prune. Four pieces, each measured:

## 1. `dup` of a `||` default is the mutable buffer

`str = (value || TEXT).dup` followed by `str.gsub!` — the dup-to-SpStr binding arm
required a receiver whose TYPE is TY_STRING, and the analyzer leaves
`(value || TEXT)` poly, so the mutable handle was never created and
`str.gsub!("...")` was a build error (`undefined method 'gsub!' for String`). The
arm now also accepts the `||` DEFAULT shape: Crystal's `||` drops the Nil arm, so
with a String on one side the emitted value IS a String (`cr_dup_or_stringish`).
Measured trap: widening the arm to ANY poly receiver turned
`test_dup_untyped_index_write_shape` into a BUILDFAIL (`SpStr.new(node)` where the
value is an `Array(SpValue)`), so only the `||` shape is claimed.

## 2. A method whose tail is that buffer answers an SpStr

`puts copy_text(...)` must use Ruby's trailing-newline rule, which needs the call
in `spstr_returns`. The pre-pass's rewrite set never sees the binding, so the
returns scan now also asks the emitter's own dup rule: a tail LOCAL whose write
is a `dup`/`clone` of a String-ish value that the scope then MUTATES is the
mutable buffer.

## 3. A render-only parameter drops its `String | SpStr` mark instead of refusing

`print_value(7)` was refused by iteration 491's prune. When EVERY use of the
parameter in the body is a mere RENDER (the single receiverless argument of
`puts`/`print`/`p`/`pp`), the mark is dropped WITHOUT a refusal: the untyped
parameter monomorphizes per call site, which is exactly what Ruby's dynamic
typing does. Otherwise the refusal stands.

## 4. `puts` on such a parameter asks `sp_puts_val`

An untyped parameter can be instantiated with an SpStr, and Crystal's generic
`puts` would add a newline where Ruby's suppresses it. The gated `sp_puts_val`
has an `SpStr` arm (`puts(x.to_s)`) and a generic arm, so each monomorphization
picks the right rule (an Integer prints `7`, a String/nil print as puts does).

## Result

`test_share_strings_boxed_puts` BUILDFAIL→**PASS**, byte-identical on all 13
lines. Manifest delta is EXACTLY that one program; the five-program subset (every
program whose emission changed along the way) reports 2 PASS (the gain plus the
held `test_issue_2946`), 1 REFUSED (back to its baseline status) and 2
pre-existing BUILDFAILs.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
that one row, DIFF inventory unchanged, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,447**, DIFF **90**, BUILDFAIL **317**, REFUSED
**7,303**.
