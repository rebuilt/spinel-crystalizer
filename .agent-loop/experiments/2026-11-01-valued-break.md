# 2026-11-01 — a valued break through a method's tail iterator (1 PASS)

## Item

`test_valued_break_deep`:

```ruby
def once
  [1, 2, 3].each { |x| break x * 10 if x == 2 }
end
sum = 0
10.times { sum += once }
```

Crystal infers the method's type as `Int32 | Nil` for an iterator whose block
contains a conditional `break <value>` (the no-break path is modelled with Nil),
so `sum += once` did not compile even though the runtime answer is the break
value (20). `deep`/`climb` hit the same shape recursively.

## Change

`cr_call_valued_break` recognises a call to a user method whose body tail is a
call with a block containing a `break <non-nil value>` (the value's analyzer
kind is not Nil/Unknown). In operand position, `cr_emit_operand_nn` appends
`.not_nil!`: Ruby's iterator answers the break value when it breaks and the
receiver otherwise (never nil for a non-nil break value), so the assertion is
exact and removes Crystal's spurious Nil arm. The helper walks the block subtree
structurally, so a break nested in an `if` is found.

## Result

Manifest delta is exactly 1 program: `test_valued_break_deep`
BUILDFAIL→**PASS**, byte-identical to CRuby on all five lines (including the
40-deep recursion and the 50-deep relay chain). No other emission moved, so no
baselined PASS could regress; no new DIFF. Agent gate green; ledger agree=107
refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,367**, BUILDFAIL 338, REFUSED 7,347.
