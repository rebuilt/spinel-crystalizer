# 2026-11-10 — a foreign-kind `param[i] = v` store boxes the caller's array literal

Item: the mixed-kind container STORE cluster from the BUILDFAIL survey of run
`20261110-091117`. Three programs share one first error, all in the
unconditional `sp_hash_store_any` fallback:

```
In ...:251:13
 251 | hh[k] = v
Error: expected argument #2 to 'Array(Int64)#[]=' ... not String
```

(`test_array_aset_boxed_index_widens`, `test_hash_store_via_local_from_param_element`,
`test_string_hash_alias_block_param_store`)

## Hypothesis

The store is emitted as `sp_hash_store_any(recv, k, v)`, whose generic overload
falls through to `hh[k] = v`; that arm cannot type-check for a receiver union
that holds a typed `Array(Int64)`/`Hash(Symbol, String)`. Crystal cannot widen
a container in place, so the widening must happen at the CALLER: the array/hash
literal that becomes the parameter has to be emitted as the boxed carrier
(`Array(SpValue)` / `Hash(SpValue, SpValue)`), exactly as iteration 703/709's
`cr_lit_push_needs_lift` does for a literal receiver and iteration 534's
`cr_scan_hash_arg_boxing` does for a hash handed to a widening parameter.

## Experiment (array slice)

Emit `test/array_aset_boxed_index_widens.rb`:

```sh
bin/spinel --target crystal test/array_aset_boxed_index_widens.rb -S > a.cr
```

`def put(h, i : Int64, v)` is emitted untyped in `h`/`v` and its body is
`sp_hash_store_any(h, i, (if sp_box(v) == 0_i64; h = nil; end; v))`. The five
call sites pass `[1,2]`+String, `[1,2]`+Float, `[1,2]`+Int, `[1.5,2.5]`+String,
`["a","b"]`+Int.

Hand-patched the four mismatching call sites to
`([sp_box(1_i64), sp_box(2_i64)] of SpValue)`:

```
crystal build --release -o a2.bin a2.cr   # builds
diff -u ref2.out got2.out                 # AGREES (byte-identical)
```

So per-call-site boxing of the literal is sufficient and exact: the fourth call
`put([1,2], 0, 3)` keeps its concrete `Array(Int64)` and still builds.

## Experiment (hash slice)

`test/hash_store_via_local_from_param_element.rb`: hand-boxing only the inner
`:attrs` literal (`{ :attrs => { sp_box(:x) => sp_box("1") } }`) does NOT
build — `undefined method '[]=' for Symbol`, because the receiver of the store
is `block[:attrs]`, a union `Symbol | Hash(SpValue, SpValue)`, and the generic
fallback's `else hh[k] = v` is compiled for the whole union. The hash slice
therefore needs the outer literal boxed as well plus an unboxing read — the
parked boxed-container model. Deferred.

## Conclusion

Land the array slice: a pre-pass that boxes a FRESH array literal argument when
the callee stores a value of a different concrete kind into `param[i]`, gated on
the value resolving to a callee parameter whose call-site type has a concrete
spelling that matches no element of the literal. Two call sites whose kinds
agree are untouched, so no currently-building program changes shape.
