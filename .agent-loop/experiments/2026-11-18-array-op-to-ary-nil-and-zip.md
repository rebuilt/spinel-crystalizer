# Array operator `to_ary` conversions: the nil operand and `zip`

Item: the BUILDFAIL singleton `test_array_op_to_ary_typed` (`Array#zip` with a
wrapper type that answers `to_ary`).

## Hypothesis

The analyzer's `desugar_array_op_to_ary` already rewrites `+ - | & concat <=>`
operands that answer `to_ary`, but not `zip`'s operands. The program's first
build error is exactly that (`no overload matches Array(Int64)#zip with type W`).
Behind it there is a second seam: `[1] + pick(false)` (a `W | Nil` operand)
emits `sp_nil_recv(pick(false), "to_ary").to_ary` and raises **NoMethodError**,
where CRuby raises **TypeError: no implicit conversion of nil into Array**.

## Measurement

Hand-patched the emitted `.cr`:

```
[1_i64].zip(w.to_ary).map(&.to_a)
[1_i64] + ((__spa0 = pick(false)).nil? ? raise(TypeError.new("no implicit conversion of nil into Array")) : __spa0.to_ary())
```

Both together give output byte-identical to CRuby (`SAME`); either alone is
insufficient (the zip patch alone leaves the `NoMethodError` line).

## Landing

* `cr_arg_to_ary_mi()` (codegen_crystal.c) reuses the desugar's proof
  (`comp_implicit_to_ary_mi`, 0 params, Array answer) for each `zip` operand the
  desugar's single-argument shape does not reach; a nilable operand goes through
  the existing `sp_nil_arg` with Ruby's TypeError text.
* An `ary_conv` call node with a nilable receiver emits
  `sp_nil_arg(<operand>, "no implicit conversion of nil into Array").to_ary`
  instead of the generic `sp_nil_recv`, in `cr_emit_call`.

No analyzer change, so the C backend is untouched.

## Result

Manifest delta is exactly one program (`test_array_op_to_ary_typed`), which goes
BUILDFAIL -> PASS byte-identically. 60-program `to_ary`/`zip` subset: 12 PASS /
1 DIFF / 43 REFUSED / 4 BUILDFAIL, the target the only transition.
