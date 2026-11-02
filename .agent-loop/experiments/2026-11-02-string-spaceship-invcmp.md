# 2026-11-02 — CRuby's `rb_invcmp` for `String#<=>` with a foreign operand (+1 PASS)

Iteration 501. Frontier item (1): `test_string_cmp_object_operand`, the program
that documents CRuby's reverse-comparison protocol.

## Ruby's rules (from the test's own comments, re-probed)

    "abc" <=> m            # m's class defines <=>: it compares itself with the
                           # string and the answer is NEGATED ("abc" <=> WithCmp
                           # -> 0, "abd" <=> WithCmp -> -1)
    "abc" <=> Bare.new     # no <=> on the operand -> nil
    "abc" <=> Conv.new     # to_str coercion first: "abc" <=> "abd" -> -1
    "abc" <=> Seven.new    # 7 (not -1/0/1) is normalised by rb_cmpint -> -1
    "abc" < Bare.new       # ArgumentError: comparison of String with Bare failed

Crystal's `String#<=>` takes only a String and `String#<` only a String, so all
of it is a build error today.

## Change

Two gated helpers, arm-selected in `cr_emit_binop_call`:

- `sp_str_cmp_other(x : String, y) : Int32?` — tries `y.to_str`, else asks the
  operand's `<=>` and negates the normalised answer, nil when the operand has no
  `<=>`/answers nil, and Ruby's ArgumentError when the answer is not an Integer.
- `sp_cmp_str_fail(x : String, y) : Bool` — the guaranteed raise for an ORDERED
  comparison with a definite non-String operand, rendering the operand by VALUE
  for the immediate kinds and by class name otherwise (CRuby's `cmp_failed`).

Both arms only fire for a definite non-String operand; a poly/unknown operand is
left alone (it may be a String at run time), and the known-scalar matrix keeps
its static nil fold.

## Measured trap

`p(:s <=> id(Seven.new))` emitted `sp_str_cmp_other(:s.to_s(), ...)` and answered
-1 where Ruby answers nil: a SYMBOL comparison is desugared to a String one
(`:s <=> y` arrives as `:s.to_s <=> y`), so the rewritten receiver was read as a
String. The arm now skips a `to_s` call whose receiver is a SymbolNode, and the
line answers nil as Ruby does.

## Result

`test_string_cmp_object_operand` BUILDFAIL→**PASS**, byte-identical on all 17
lines (the rescued message included). Manifest delta is EXACTLY that one
program — the two helpers fire nowhere else in the corpus.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
that one row, DIFF inventory unchanged, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,448**, DIFF **90**, BUILDFAIL **316**, REFUSED
**7,303**.
