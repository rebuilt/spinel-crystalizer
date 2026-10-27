# 2026-10-27 — inject/reduce with a run-time operator name

Items: `test_inject_runtime_operator` (`'Array(Int64)#reduce' is expected to be
invoked with a block`) and `test_poly_inject_runtime_operator`
(`expected argument #2 to 'sp_reduce_sym' to be Symbol, not String`).

## Measurement (CRuby 4.0.6)

```
[1,2,3].inject(:+)      # 6
[1,2,3].inject("*")     # 6   -- a String names the operator too
[1,2].inject(5)         # TypeError: 5 is not a symbol nor a string
[1,2].inject(nil)       # TypeError: nil is not a symbol nor a string
{ a: 1 }.inject(:+)     # [:a, 1]  -- one element: the pair itself
```

Crystal's `reduce` needs a block; the backend's `sp_reduce_sym` takes a Symbol
only, and the arm that used it was gated to boxed/poly arrays and to Symbol-typed
arguments.

## Change

The arm now fires for any non-hash receiver and any non-literal-Symbol operator,
and emits `sp_reduce_op`, which converts the operator first: a Symbol passes
through, a String maps `+ - * / & |` to the symbol, and anything else raises
Ruby's TypeError with `v.inspect` ("5 is not a symbol nor a string"). Hash
overloads fold `h.to_a` (the pairs), so `{a: 1}.inject(:+)` is the pair.

## Result

- `test_inject_runtime_operator`: BUILDFAIL → PASS.
- `test_poly_inject_runtime_operator`: BUILDFAIL → PASS.
- Manifest 4 programs, all re-run PASS (`inject_symbol_variable`,
  `issue_2939` unchanged). Gate green.
