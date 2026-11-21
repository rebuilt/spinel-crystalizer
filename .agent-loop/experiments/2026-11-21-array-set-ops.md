# 2026-11-21 — Ruby's eql?-based Array set operations (phase n24)

Item: the driver's (3) — `intersect?`, `&`, `-`, `|` (and the named
`union`/`difference`/`intersection`) compare with `Object#eql?`; Crystal's
native ops compare with `==`, and a rename alone moves
`test_poly_array_set_eql` REFUSED→DIFF.

## Measured before editing

1. **CRuby's answer** (`/tmp/exp/n24set/ref.rb`, probe `probe_set.cr`, and the
   emitted `got.txt` byte-identical to it). Ruby's rule is Hash-key equality:
   `1.eql?(2.0)` and `1.eql?(true)` are false, so

   ```
   [1, 2, "y"] - [2.0]      # => [1, 2, "y"]     (Crystal: [1, "y"])
   [1, 2] & [2.0]           # => []              (Crystal: [2])
   [1, 2] | [2.0]           # => [1, 2, 2.0]     (Crystal: [1, 2])
   [1, 2].intersect?([2.0]) # => false           (Crystal: true)
   ```

   and every set op with a NON-array operand raises
   `TypeError: no implicit conversion of <Class> into Array` (`to_ary` is not
   defined on Integer/String/Symbol), for all six spellings.
2. **Neither `eql?` nor `==` alone is Ruby's `eql?` over the values this
   backend emits** (`/tmp/exp/n24set/eqlq.cr`): a Crystal `struct` answers
   `eql?` by IDENTITY while Ruby's `Struct#eql?` is value-based, and Crystal's
   `Object#eql?` is identity for every reference. So the helper's fallback is
   `a == b` — never worse than the `==` the native op it replaces used — and
   the arms where `==` and Ruby's `eql?` disagree get their own rule: numeric
   (`a.class == b.class && a == b`, which is what makes `1`/`1.0` and
   `1`/`true` distinct), String/SpStr compared by content, and Array compared
   element-wise (`sp_set_eql_ary`, Ruby's `Array#eql?`), with `SpValue`
   unwrapped to its `raw` first. A Bignum needs no arm: an integer literal
   past 64 bits is already refused by name, so Int64 is the only boxed integer
   kind.
3. **The prelude's `sp_eql` cannot be reused**: it carries
   `def sp_eql(a : Array, b) : Bool; false; end`, which Crystal binds for every
   Array-first pair, so an array element would never match. The rung therefore
   adds its own `sp_set_eql` family under `uses_ary_set_ops`.
4. **Crystal has no `Array#union` at all** in 1.19 or 1.21 (`union`/`difference`
   /`intersection` are absent; `intersect?` exists since 1.19 and takes
   `Array(T)`, so `Array(Int64)#intersect?(Array(String))` does not compile) —
   hence the fold instead of a rename.
5. **The driver's item (1) is dead** — `"abc".count(<union>)`: no corpus
   BUILDFAIL reaches it (0 of the 103 BUILDFAIL programs mention `count` as
   their first error), so `sp_count0` gains nothing without a named program.
   Not landed, per the handoff's instruction.

## Implementing

Gated prelude block (`uses_ary_set_ops`, emitted after the `uses_delete_any`
block): `sp_set_eql`/`sp_set_eql_ary`/`sp_set_has` plus
`sp_ary_minus`/`sp_ary_and`/`sp_ary_or`/`sp_ary_intersect_q` (each `forall T`
over the RECEIVER's element type, so `Array(T) - Array(U)` keeps `Array(T)`)
and a `_any` twin per op that answers Ruby's `NoMethodError` for a non-array
receiver through `sp_nmethod_recv_name`. `cr_emit_ary_set_fold` emits Ruby's
left-to-right evaluation of every argument (a temp per step, the receiver
parenthesized so a `do…end` block receiver stays inside the argument list).
Two arms claim the call: `cr_emit_binop_call` for `-`/`&`/`|` (before the
class-value `<=>` arm) and `cr_emit_call_inner` for the named spellings
(before `cr_missing_method` and the subset allowlist).

## Measured while implementing

* A receiver whose **emitted** type is a union (`pick(true)` of
  `[1,2] : String`) is `cr_value_emitted_union`, not an array kind, and takes
  the `_any` twin; the typed helper instantiated against that union is the
  build error `undefined method 'intersect?' for Array(Int64) (compile-time
  type is (Array(Int64) | String))`.
* Claiming the NAME takes it out of the subset allowlist's way, so an operand
  the fold cannot type (a POLY argument, an empty literal pinned to the boxed
  carrier) must be refused where the arm declined, or the call goes out
  verbatim and the program turns REFUSED→BUILDFAIL. That is what
  `test_poly_array_intersect` and `test_array_set_ops_poly_operand` measured.
* `test_array_set_ops`'s real blocker is NOT the set ops: `def as(x)` is
  Crystal's pseudo-method — probed in `/tmp/exp/n24set/pm1.cr`/`pm2.cr`:
  `Error: 'as' is a pseudo-method and can't be redefined`, in a class body too
  and for `as?`. It joins the `def !` refusal, which turns
  `test_str_array_uniq` and `test_array_set_ops_poly_operand` BUILDFAIL→REFUSED
  as well.

## Result

Manifest delta is exactly 11 programs: the 3 targets
(`test_array_set_ops_to_ary_operand`, `test_bundle_array_d`,
`test_poly_array_set_eql`) newly emitted and **REFUSED→PASS**, two
BUILDFAIL→REFUSED (`test_array_set_ops_poly_operand`, `test_str_array_uniq`),
and six baselined PASSes re-emitted and held (`test_array_empty_and_pattern`,
`test_array_op_to_ary_typed`, `test_bundle_array_b`,
`test_fold_nonempty_array_seed`, `test_lvar_reassigned_in_operand`,
`test_poly_map_receiver_rooted`). 0 DIFF, 0 regressions.

Residual, named: a non-Array operand keeps the refusal (Ruby's `to_ary`
protocol is its own rung), a program class that answers one of these names
keeps its own dispatch (the typed path asks the receiver's class, the `_any`
path cannot), and `test_array_set_ops` is refused for its `def as` instead of
its set operations.
