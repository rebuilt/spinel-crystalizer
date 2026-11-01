# 2026-11-01 — `concat` with a nilable array operand (1 PASS)

## Item

`test_array_concat_nil_operand`:

```ruby
def maybe_array(b)
  b ? [3] : nil
end
a = [1]
x = maybe_array(false)
begin
  a.concat(x)
rescue => e
  p e.class
end
p a
```

Crystal infers `x : Array(Int64)?` from the method's nil branch, so
`a.concat(x)` has no overload for the union. Ruby raises TypeError for the nil
argument and answers the receiver.

The two sibling concat programs (`test_array_concat_boxed_numeric_reads`,
`test_array_concat_boxed_symbol`) pass an array of another element kind and need
the receiver widened to the boxed carrier; they stay BUILDFAIL.

## Change

`cr_local_write_call` resolves the call a local's single write in its scope is
bound from; `cr_local_write_may_nil` asks the analyzer's own tail-nil walk
(`an_tail_answers_nil`) and the method's nil fact (`ret_obj_may_nil`). The
one-argument blockless `concat` on an array receiver now emits an explicit nil
guard:

```crystal
(x.nil? ? (raise TypeError.new("no implicit conversion of nil into Array"))
        : (a).concat(x))
```

The non-nil arm keeps the raw concat, so an operand whose array arm does not
match the receiver's element type still keeps its honest build error instead of
silently mis-appending. `TypeError` is emitted under a gated flag, as the other
helpers do.

## Result

Manifest delta is exactly 1 program: `test_array_concat_nil_operand`
BUILDFAIL→**PASS**, byte-identical to CRuby (the rescue prints `TypeError`, and
`a` is unchanged). No other emission moved; no PASS regression; no new DIFF.
Agent gate green; ledger agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,383**, BUILDFAIL 322, REFUSED 7,347. The
remaining concat element-type programs need the array widening, not this guard.
