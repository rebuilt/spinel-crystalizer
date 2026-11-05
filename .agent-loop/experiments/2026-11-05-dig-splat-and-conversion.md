# A splatted `dig` + Ruby's index conversion and NoMethodError (4 REFUSED→PASS)

Date: 2026-11-05 (iteration 704).

## Frontier item

The `SplatNode` sole-obstacle bucket (23 programs) from the fresh obstacle
survey. The largest clean member is `array_dig_nested_index_conversion`, whose
ONLY refused construct was `p [[1]].dig(*keys)` — everything else already
emitted, but was never validated because the program was refused.

## Measurement

The `dig` arm emits `sp_dig(recv, key, …)` for Array/poly receivers, and a
splat argument fell through to the general walker (a bare `SplatNode`
refusal). Probing the semantics showed the helper was also NOT Ruby-faithful
for the rest of that program: its index conversion accepted Integers only
(Ruby goes through `Integer()`/`to_int`: a Float truncates, a user object's
`to_int` is called, and a String/Symbol/nil/true/false raises
`TypeError: no implicit conversion of <name> into Integer`, with nil's own
wording), and `nil.dig(…)` answered nil where Ruby raises NoMethodError (only
an INTERMEDIATE nil ends a dig as nil).

## Implemented

1. A `dig` call with a splat argument now collects every key — fixed and
   spread, in source order — into one array literal and calls
   `sp_dig_keys(recv, [a, *(b), c])` (Crystal's own splat call takes a Tuple
   only, not an Array).
2. The `uses_dig` helper block was made Ruby-faithful:
   - `sp_to_int_arg` (Integer/Float/`to_int`/nil wording/named class);
   - `sp_dig_step` (Array index via the conversion, Hash key, otherwise
     `TypeError: <class> does not have #dig method`);
   - `sp_dig_nm` raises Ruby's NoMethodError for a receiver that has no dig
     (`… for nil` / `… for an instance of String`), gated with
     `uses_no_method_error`;
   - the non-splat helper raises NoMethodError on such a receiver instead of
     returning nil, and the varargs recursion uses the nil-tolerant step.

## Result

`array_dig_nested_index_conversion`, `boxed_dig_splat_keys`,
`poly_recv_dig_splat` and `poly_value_dig_recv_hold` are all REFUSED→**PASS**,
byte-identical to CRuby (the first and the boxed one include the TypeError
messages and a `to_int` user object whose call prints `I`). Manifest delta:
8 programs (the 4 gains plus 4 dig-using programs that only changed spelling);
the targeted 8-program corpus run reports **8 PASS**, 0 regressions, no new
DIFF.

Gate: the full `crystal_agent_gate.sh` at `JOBS=12`.
