# 2026-11-02 — `Comparable#between?` (4 REFUSED→PASS, 2 exposures)

Iteration 492. Frontier: the M2 `fixable` DIFF row
(`test_array_pad_through_sequence_receiver`) was triaged and is NOT fixable by
the parenthesis alone — measured, see the dead end below — so the turn took the
largest cheap name rung instead: `between?` was a sole obstacle for three
programs and is Ruby's `Comparable#between?`.

## Measured dead end: the `array-index-semantics` DIFF row

The emitted program dies on the first `(lg(:a1); a)[i] = 7` with Crystal's
IndexError: the gap pre-pass (`cr_scan_gap_arrays`) only recognises a store whose
receiver is a bare LOCAL read, so a parenthesised SEQUENCE receiver never widens
the local to `Array(T?)`. Teaching it to look through the sequence fixes that
shape, but the program's third case is `(lg(:h1); @a)[i] = v` on an IVAR, and
the backend has no nilable-IVAR gap model at all (`@a = [1]` stays
`Array(Int64)`), which the probe reproduced independently. So the row needs two
representation pieces, not a parenthesis: it stays `fixable` with this note.

## Landed: `Comparable#between?`

Ruby's `between?(min, max)` is `self >= min && self <= max` AFTER evaluating the
receiver and then both bounds; Crystal's `Comparable` has no `between?` at all
(measured: `undefined method 'between?' for Money/String`), which is why the
name sat in the refusal bucket. The emitter now spells it through a gated
`sp_between?` helper:

    def sp_between?(x, lo, hi) : Bool
      raise ArgumentError.new("comparison of #{sp_ruby_class_name(x)} with nil failed") if lo.nil?
      return false unless sp_cmp_any(x, lo.not_nil!) >= 0
      raise ArgumentError.new(...) if hi.nil?
      sp_cmp_any(x, hi.not_nil!) <= 0
    end

The compares go through the existing `sp_cmp_any` (Ruby's `<=>` semantics, and
its ArgumentError for an incomparable pair) rather than Crystal's `>=`, because
a bound can be a UNION at run time (`Int64 | String` from one local) which no
single `>=` overload accepts; the arguments are function arguments, so the
receiver-then-both-bounds evaluation order is Ruby's by construction. The nil
test is placed exactly where Ruby's compare would run, so the first compare's
`false` still short-circuits before the second bound's nil is looked at
(`"12".between?("z", nil)` is false, no raise). The arm fires for an
Integer/Float/String/Time receiver, a user class defining `<=>`, and a
POLY/unknown receiver when no program method is named `between?`.

## Result

Manifest delta is 8 programs: **4 REFUSED→PASS**
(`test_issue_2961`, `test_issue_3170`, `test_str_between_nil_bound`,
`test_time_between_clamp`), 2 REFUSED→BUILDFAIL exposures that simply move to
their next seam (`test_str_between_boxed_bound` → `String#clamp` with a union
bound; `test_time_operand_type_errors` → `Time + Time`), and 2 baselined PASSes
whose emitted call changed and still pass (`test_symbol_clamp`,
`test_matchdata_value_varargs_symstr`). The eight-program subset reports 6 PASS
and 2 BUILDFAIL, no DIFF.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
exactly those eight rows, DIFF inventory unchanged, ledger agree=107 refuse=19
diverge=2).

Expected at HEAD: **PASS 1,440**, DIFF **90**, BUILDFAIL **317**, REFUSED
**7,310**.
