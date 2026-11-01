# 2026-11-01 — a boxed-array call site widens its callee parameter (3 PASS)

## Hypothesis

`test_typed_array_into_mutated_poly_param`:

```ruby
def grow(out) = out.concat([1.5, 2.5])
def blank = Array.new(0, 0)
o = blank
grow(o)
```

The analyzer already knows the chain: `blank` carries `ret_poly_array_pin` and
`o` carries `LocalVar.poly_array_pin` (its value reaches a parameter an element
write widened, #4480). The Crystal emitter honoured the local pin (iteration
408) but still emitted `Array.new(0, 0)` concrete, so `grow`'s untyped parameter
specialised to `Array(Int64)` and `concat([1.5, 2.5])` failed inside Crystal's
`Array#concat`. `grow`'s parameter itself is never annotated, and an
`Array(SpValue)` receiver needs `sp_concat_any`.

## Change

1. `Array.new(size, default)` inside a method with `ret_poly_array_pin` (or whose
   own node is `TY_POLY_ARRAY`) is emitted as the boxed carrier
   `Array(SpValue).new(n, sp_box(default))`. The guard is a SCALAR default: the
   first cut also boxed `Array.new(2, [])`, producing an `Array(SpValue)` whose
   slots were `SpValue` and regressing the baselined PASSes
   `test_array_new_container_default` and `test_array_new_fill_rooted`
   (`sp_shovel_any` received an `SpValue`); the scalar guard restores them.
2. A new pre-scan, `cr_scan_poly_array_params`, marks a user-method parameter
   `"scope@name"` when EVERY visible call site hands it a value the emitter
   builds boxed (`cr_boxed_array_src`: a `poly_array_pin` local, a local bound
   to one, a method/`Array.new` with `ret_poly_array_pin`). A mixed call-site
   set is left alone, because an explicit `Array(SpValue)` annotation would
   reject the concrete callers.
3. `cr_emit_param_ann` spells such a parameter `Array(SpValue)`, and
   `cr_recv_pin_kind` reports it as a boxed array, so its `concat`/push arms use
   `sp_concat_any`/the boxed store.

## Result

Manifest delta is 6 programs:

- `test_typed_array_into_mutated_poly_param` BUILDFAIL→**PASS**
  (byte-identical to CRuby: `[1.5, 2.5]`);
- `test_typed_array_kept_by_ivar_into_boxed_param_store` and
  `test_typed_array_kept_by_ivar_into_mutated_param` REFUSED→**PASS**;
- `test_poly_splice_float_array_keeps_integer` BUILDFAIL→**REFUSED** (the
  parameter widens, and the splice shape is named instead of a build error);
- `test_array_new_fill_rooted` (baselined PASS) and
  `test_array_param_push_beside_user_shift` (iteration 408 PASS) keep their
  PASSes.

No baselined PASS changed status; no new DIFF. Agent gate green; ledger
agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,346**, BUILDFAIL 344, REFUSED 7,362.
