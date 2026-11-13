# `Data.define` as an immutable value type (iteration 27)

## Hypothesis

Ten programs refuse on `the constant 'Data' (Crystal 1.21 has no Data.define)`
as their SOLE obstacle. The analyzer already models `Name = Data.define(:x, :y)`
as a user class with `is_struct` and `is_data` set and no member writer
(`register_struct_members`, analyze_scope.c:2455), so the emitter only has to
stop declining it (`cr_struct_def_ci` returned -1 for `is_data`) and carry a
Data-specific surface. Ruby's Data differs from Struct in four ways a
reference-type Crystal class cannot answer by accident:

- value equality (`==`/`eql?`/`hash` member-wise) — a plain class compares by
  identity, silently wrong for `{ P.new(1,2) => "a" }[P.new(1,2)]`;
- frozen by construction, and through `dup`/`clone`/`with`;
- no writer, no `[]`/`[]=`, and NO `#dig`;
- `inspect`/`to_s` render `#<data P x=1, y=2>`.

## Measurement (CRuby 4.0.9 as the oracle)

```
P = Data.define(:x, :y); a = P.new(1, 2)
a == P.new(1,2)                # true     (value equality)
a.eql?(P.new(1,2))             # true
a.hash == P.new(1,2).hash      # true
a.members                      # [:x, :y];  P.members  # [:x, :y]
a.to_h                         # {x: 1, y: 2}
a.deconstruct                  # [1, 2]
a.deconstruct_keys([:x])       # {x: 1};  (["x"]) => {"x" => 1}
a.with(x: 5)                   # #<data P x=5, y=2>;  a.with.equal?(a) => false
a.inspect / a.to_s             # "#<data P x=1, y=2>"
a.frozen?                      # true
a.dup.equal?(a)                # false, and a.dup.frozen? => true
a.clone(freeze: false).frozen? # true
a[:x] / a.x = 3                # NoMethodError both
P.new(1)                       # ArgumentError "missing keyword: :y"
P.new(x: 1, y: 2)              # #<data P x=1, y=2>
[P.new(2)].dig(0, :x)          # TypeError "P does not have #dig method"
P.new(2).dig(:x)               # NoMethodError "undefined method 'dig' for an instance of P"
{h: P.new(2)}.dig(:h, :x)      # TypeError "P does not have #dig method"
```

`dig` is the subtle half: the SAME absence produces NoMethodError through a
direct call and TypeError through a container, because `Array#dig`/`Hash#dig`
test `respond_to?(:dig)`. A Struct in the same positions answers its member
(`[S.new(3)].dig(0, :v)` => 3, `S.new(3).dig(:zz)` => nil, `S.new(3).dig(:v,0)`
=> TypeError).

## Result

- `cr_struct_def_ci` returns the class for `is_struct` (Data included); Pass 2
  then suppresses the verbatim `Data.define(...)` write, which is what made the
  `Data` constant read refuse.
- Data surface in `cr_emit_class`: positional AND keyword constructors, `members`
  (instance + class), `to_h`, `deconstruct`, `deconstruct_keys` (the Struct
  helper, extracted to `cr_emit_struct_deconstruct_keys`), `with(**changes)`,
  member-wise `==`/`eql?`/`hash(hasher)`, `#<data P …>` inspect/to_s, no writer,
  and NO `dig` method.
- A poly member is the boxed `SpValue` carrier (`cr_ivar_slot_type`) and its
  call-site argument is boxed through `sp_box` (idempotent for SpValue).
- `frozen?` on a Data receiver is static `true`.
- Data's direct `dig` joins the generic `sp_dig` arm; `sp_dig_step` gained a
  `responds_to?(:dig)` arm so a Struct's own `dig` is reachable from a
  container, while Data (which has none) gets Ruby's TypeError.
- Structs now emit `dig(k)`/`dig(k, *rest)` and `deconstruct`, both gated on
  usage scans (`has_dig_site`, `uses_struct_deconstruct_vals`).

Verified: 13 REFUSED→PASS (the ten targets plus `data_define`,
`data_value_eq_container`, `struct_data_inspect`, `const_reopened_class_value`,
`issue_2973`), 0 PASS regressions over 769 targeted programs (every file
mentioning `Struct.new`/`deconstruct`/`.dig(`/`Data.define`/`frozen?`).

## Dead ends and exposures (measured, do not re-measure)

- Emitting `dig(*args)` that raises NoMethodError on the Data class was WRONG:
  `sp_dig_step` then saw `responds_to?(:dig)` and produced NoMethodError where
  Ruby answers TypeError. The method must not exist.
- A Data member named after a surface method (`Data.define(:to_s)`,
  `test_reader_named_after_builtin`) is refused by name: Ruby answers the
  member, and the emitted stringifier/identity shortcuts would shadow it.
- REFUSED→BUILDFAIL exposures at each program's next seam:
  `data_ctor_nil_member_call_arg`, `data_ivar_set_value_gc`,
  `puts_shared_member_reader`, `string_ivar_sequence_value` (a nil write into a
  `String | SpStr` ivar — the mutable-String nil model),
  `struct_member_arg_rooted` (the pair-Enumerator materialization makes
  `Array(T | U)`, so a destructured block parameter loses its type; a Tuple pair
  would fix it but changes every materialized `each_with_index` value's inspect).
- REFUSED→DIFF exposure: `boxed_comparable_builtin_default` — the poly relop
  dispatch (`sp_rel_any`) has no arm for a class that includes Comparable and
  inherits a builtin `<=>` (`Numeric#<=>` answers nil, so Ruby raises
  ArgumentError; the helper's fallthrough raises NoMethodError). An inventory
  row is owed at the next adoption.
