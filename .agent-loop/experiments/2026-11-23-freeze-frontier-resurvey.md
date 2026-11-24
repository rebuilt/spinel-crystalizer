# 2026-11-23 — re-survey of the `freeze` / `frozen?` frontier (no source change)

## Question

The `## NEXT` candidate is Ruby's frozen-object model for a container.
Iteration 30 listed 20 programs whose ONLY obstacle was a `freeze`/`frozen?`
call. HEAD has since landed iteration 916 (a gated `FrozenError` + the `SpFrz`
identity registry + write-site checks for a user object), 917 (a statically
frozen String receiver: `cr_recv_is_frozen_string`, `concat`/`<<` inline with
Ruby's message) and 918 (Ruby's frozen bit on a container ELEMENT,
`sp_str_shovel_frz`). Do those 20 still stop there, and on what text?

## Command

```sh
for f in $(cat /tmp/opencode/it30-freeze.txt); do n=${f#test_}
  SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/$n.rb -S >/dev/null
done
```
plus the call lines of each program (`grep -n 'freeze\|frozen?'`).

## Result

**All 20 still refuse, each with `freeze`/`frozen?` as its ONLY obstacle.** The
reason text splits into three arms:

- `method 'freeze' is not available on this receiver (Crystal's Object has no
  such method)` — 7 programs (`array_concat_operand_order`,
  `array_concat_shared_operands`, `begin_rescue_array_body`,
  `cached_store_nilable_value`, `each_with_index_map_interp_handle`,
  `string_concat_multi_handle`)
- `method 'freeze' is not available on this receiver (Crystal has no freeze; a
  Hash is not frozen at runtime)` — 4 programs (`hash_dup_recursive_poly_param`,
  `merge_boxed_source_block_through_param`, `rbs_hash_return_box`,
  `struct_block_constant_init`)
- `method 'frozen?' is not available on this receiver (Crystal's Object has no
  such method)` — 8 programs (`boxed_matchdata_string`,
  `class_value_own_name_dispatch`, `dispatch_raise_arms_fallback_param`,
  `frozen_string_literal_pragma`, `share_poly_passthrough_literal`,
  `share_strings_fetch_block_key`, `share_strings_hash_key`,
  `toplevel_self_main`), plus `frozen? on a boxed value` (`spliced_tail_case_
  published_call`) and `a call on a class value ('C001.frozen?')`
  (`issue_2953`).

By receiver shape, ten are ARRAY/HASH literals or locals bound to one:

| program | the call |
| --- | --- |
| array_concat_operand_order | `z = [1].freeze`; `def ofrozen = [3].freeze` |
| array_concat_shared_operands | `a = [1, 2].freeze` |
| begin_rescue_array_body | `[1].freeze << 2` (twice, both rescued), `"x".freeze << "y"` |
| cached_store_nilable_value | `put_at([1, 2].freeze, [0], [5])` |
| each_with_index_map_interp_handle | `STAGES = %w[events emulate audio].freeze` |
| hash_dup_recursive_poly_param | `f = { "k" => 1 }.freeze; cl(f).frozen?` |
| merge_boxed_source_block_through_param | `frozen_into({…}.freeze, …)` |
| rbs_hash_return_box | a constant hash literal `}.freeze` |
| struct_block_constant_init | `}.freeze` inside a Struct block |
| string_concat_multi_handle | `d.freeze` / `f.freeze` on locals |

## Conclusion

`freeze`/`frozen?` is the largest single `only` bucket still open: 20 programs,
none of which hides a second obstacle. The cheapest coherent rung is the
container twin of what 917/918 already do for a String — `cr_recv_is_frozen_
string` proves an inline `<string>.freeze` or a local whose only write is one,
and the mutator emits Ruby's `FrozenError` inline; `SpFrz` is the by-`object_id`
identity registry a runtime answer goes through. Ten of the twenty are Array or
Hash literal shapes that that mechanism covers directly, and
`test_begin_rescue_array_body` is the exact program for `[1].freeze << 2` →
`FrozenError: can't modify frozen Array: [1]`.

Deliberately NOT part of the rung (each is its own model): `frozen?` on a boxed
value (the parked boxed-value dispatch), on a class value (the class-value
model), and on `self` at top level (`main`). `test_frozen_string_literal_pragma`
is not the literal case iteration 685 already answers: its five sites ask a
method's answer, an interpolation and a local, none of them a literal.
