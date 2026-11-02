# The zero-argument `String.new` rung lands, with its two co-dependencies

Date: 2026-11-01 (iteration 474). Frontier: the parked `String.new` rung —
iteration 473 re-measured it as the highest-leverage item (it unblocks the
chained-shovel slice and a share of the 102-program `String mutators` bucket).

## What landed (all pieces measured separately before)

1. **Zero-argument `String.new` is an empty MUTABLE String** — `SpStr.new("")`.
   Crystal's `String.new()` is immutable, so every later `<<`/mutator was a
   silent no-op on it.
2. **The empty-literal element pin treats a mutable string as its own element
   kind**: a pushed value that is an SpStr (or a local whose single write is a
   fresh mutable String — asked through the write's VALUE, because the name sets
   are filled in emission order) makes the declared element `TY_STRBUF`, which
   `cr_array_elem_type` now spells `SpStr`. The two declaration sites use
   `cr_array_elem_type` for that kind instead of `cr_map_type`.
3. **A plain String pushed into such an array is wrapped**: `cr_recv_is_spstr_array`
   also answers for a local whose empty-literal pin resolved to a mutable string,
   which routes the push through the existing `SpStr.wrap(...)` arm.
4. **A String mutator answers its receiver** (`cr_value_is_spstr`): a chained
   shovel `u << 100 << 101` has an SpStr value.
5. **A forwarding parameter is a mutable String**: the call-site marking in
   `cr_scan_spstr_params` runs to a fixpoint, and a same-name fallback marks the
   caller's parameter when the callee is a MODULE singleton method reached
   through its constant (`Page.body_into(io)`). The fallback is restricted to a
   module constant receiver: the unrestricted form marked a parameter in
   `test_primitive_eq_user_class` and turned a baselined PASS into a DIFF
   (measured while bisecting).
6. **`String#bytes`** on a mutable-String receiver goes through a gated
   `sp_str_bytes`.

## Measurement (manifest delta: 31 programs)

```
DIFF    -> PASS   4
REFUSED -> PASS   7
```

Eleven gains and **no PASS regression and no other move**:

`test_i1027`, `test_map_block_string_new_join`, `test_mutable_str_into_str_array`,
`test_byref_param_name_group`, `test_chain_append_captured_strbuf`,
`test_gc_str_major_interval`, `test_issue203_string_new`,
`test_strbuf_shovel_chain_value`, `test_string_append_chain_long`,
`test_string_plain_mutator_result_mutation`, `test_string_append_binary_safe`
(the last one needed the `bytes` helper).

## Result

Expected at HEAD: **PASS 1,416**, DIFF **89** (3 fixable), BUILDFAIL **314**,
REFUSED **7,338**. The gate is green (manifest over 9,159 programs, inventory,
ledger agree=107 refuse=19 diverge=2). Because the runtime/emitter surface is
wide (a `String.new` receiver now changes type everywhere it appears), the
driver's next FULL corpus run must confirm the counts and re-baseline; the
targeted subset above covers every program whose captured emission moved.
