# 2026-12-02 — `__enum_*` passthrough: object arrays, tally, partition, flat_map (phase n203)

## Hypothesis

The synthesized-helper passthrough (`cr_enum_passthrough`) refuses every
`__enum_<name>__<n>` call whose receiver or name it does not list. The
sole-obstacle census (`/tmp/exp/bam-value/sole.tsv`, rebuilt from
`SPINEL_CRYSTAL_WHYS=1` over all 9,159 programs) names 37 programs whose ONLY
obstacle is such a call: `any?`/`all?` (6), `each_with_index` (5),
`partition` (3), `tally` (2), `flat_map` (2), `filter_map` (5), plus
singletons (reduce, minmax, min_by, take_while, group_by, find, cycle,
find_index, to_a, chain, `__to_enum_run`). Two concrete gaps:

1. the element-yielding gates use `ty_is_array`, which EXCLUDES a monomorphic
   object array (`ty_is_obj_array`), although the receiver is still a Crystal
   `Array(T)`;
2. `tally` and `partition` are absent from the name list. Crystal's
   `Array#tally` answers a native `Hash(T, Int32)` (the runtime's reopened
   `Hash#inspect` already renders Ruby's `{1=>2}` text), and Crystal's
   `partition` answers a Tuple where Ruby answers a two-element Array.

`flat_map` is present in Crystal and (probed) applies Ruby's rule: an Array
answer spreads one level, any other answer is one element.

## Instrumented probe (receiver kinds)

A temporary `fprintf` in `cr_enum_passthrough` printed `recv_ty` for every
sole-obstacle program. TyKind numbers: 19 INT_ARRAY, 22 POLY_ARRAY, 24
STR_INT_HASH, 28 SYM_POLY_HASH, 10 RANGE, 12 STR_RANGE, 48 ENUMERATOR, 50
POLY, 1000000 OBJ_ARRAY(Body).

Relevant: `comparable_eq_boxed` any? on OBJ_ARRAY; `issue_3144` all? on
OBJ_ARRAY; `issue_3243`/`next_value_each_index` all? on ENUMERATOR;
`int_array_tally` INT_ARRAY, `poly_array_tally` POLY_ARRAY;
`issue_2991` partition on SYM_POLY_HASH; `range_enumerable_blocks` RANGE;
`enumerable_reopen_beside_class_defining_builtin_name` INT_ARRAY;
`class_value_subclasses`/`poly_numeric_div_remainder` flat_map on POLY_ARRAY;
`object_array_element_receiver` each_with_index on OBJ_ARRAY.

## First implementation: widen everything, then measure

All four gates (quantifiers, each_with_index, find_index, drop_while) were
widened to `ty_is_obj_array`, the ranges to `TY_STR_RANGE`, quantifiers also
to `TY_ENUMERATOR`; `tally` (Array), `partition` (Array/Range/obj/Hash),
`flat_map` (Array/Range) were added.

A 15-program `scripts/crystal_corpus.sh` run: **6 PASS, 1 DIFF, 7 BUILDFAIL,
1 REFUSED**.

| program | result | measured next seam |
|---|---|---|
| comparable_eq_boxed | PASS | — |
| issue_3144 | PASS | — |
| int_array_tally | PASS | — |
| poly_array_tally | PASS | — |
| range_enumerable_blocks | PASS | — |
| enumerable_reopen_beside_class_defining_builtin_name | PASS | — |
| object_array_element_receiver | **DIFF** | `each_with_index` over OBJ_ARRAY emits a dynamic `step` on the block element (runtime NoMethodError) |
| class_value_subclasses | BUILDFAIL | receiver `c.subclasses` on a class-value parameter |
| poly_numeric_div_remainder | BUILDFAIL | `ring.first` is nilable |
| issue_3243 / next_value_each_index | BUILDFAIL | `all?` on `Enumerator(Array(Int64))` (no `all?` on the runtime Enumerator; pair Arrays do not auto-splat) |
| range_object_face / string_range_walk_answer | BUILDFAIL | `each_entry` / `String#pred` |
| srange_hop_find_index | BUILDFAIL | a NATIVE `find_index` on `Range(String,String)` |

Conclusion: a mapping that fires while the program's real next seam is
unrelated turns an honest refusal into a build error, which this item's rule
forbids. Narrowed:

- quantifiers keep the obj-array widening (the only measured gain);
- each_with_index/find_index/drop_while stay at `ty_is_array || TY_RANGE`
  (the obj-array each_with_index DIFFs; the others have no measured gain);
- no `TY_STR_RANGE`/`TY_ENUMERATOR` extension (each exposes a later seam);
- `tally` only for `ty_is_array`;
- `partition` only for `ty_is_array || TY_RANGE`, with `.to_a` appended at the
  call site and a block containing `break` kept refused (Ruby answers the
  break value, which `.to_a` would corrupt);
- `flat_map` NOT added: both corpus targets stop at an unrelated seam, and no
  program gains from the mapping alone.

## Final measurement

Manifest delta is exactly NINE programs (`NEW-EMIT`, reviewed): the six PASSes
above plus three more programs the widening reaches —
`test_block_param_shadow`, `test_partition_boxed_predicate`,
`test_raise_only_method_value` — all PASS on a 3-program run. All nine are
REFUSED->PASS, byte-identical to CRuby. 0 PASS regressions, 0 new DIFF,
0 BUILDFAIL exposures. `scripts/crystal_agent_gate.sh` green (difference
ledger agree=177 refuse=18 diverge=0; inventory 34 rows, 0 fixable).

## Probe for the queued `filter_map` slice (next item)

Crystal has `compact_map` (drops nil only) and no `filter_map`, so a helper is
needed. Probed in `/tmp/exp/enum/fm.cr`:

```crystal
def sp_filter_map(a : Array(T), &block : T -> U) forall T, U
  r = [] of U
  a.each do |x|
    v = block.call(x)
    r << v unless v.nil? || v == false
  end
  r
end
```

matches CRuby for an Integer/`:nil` answer, a String/`false` answer and an
Array/`nil` answer. The five sole-obstacle `__enum_filter_map__0` programs have
receiver kinds POLY_ARRAY (2), INT_ARRAY (2) and POLY (1, which may be a Hash at
run time and should keep its refusal unless a run-time arm is justified).
