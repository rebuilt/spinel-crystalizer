# 2026-11-11 — `test/poly_writer_builtin_default` (a union setter with a Hash member)

## Hypothesis

The item's emitted program failed with
`undefined method 'default=' for Hash(SpValue, SpValue) (compile-time type is
(DefaultOwner | Hash(SpValue, SpValue)))` at
`counted_default(t).default=(next_value())`. The existing poly-setter dispatch
(iteration 341) needs three extensions: a CALL receiver (bound once), Ruby's
setter VALUE rule when the argument is not a pure read, and a builtin `Hash`
arm for `default=` — plus the two reads `user.default` and
`builtin[:missing]`, which a Crystal union cannot answer without a dispatch.

## Measurements

`bin/spinel --target crystal test/poly_writer_builtin_default.rb -S` then
`crystal build` reproduced the reported error. With `CR_DBG` (a temporary
`fprintf` keyed on the call name) the receiver's static kind is **TY_POLY for
both the setter and the `default` read** — the emitter has no member list, so a
dispatch must name its arms itself.

Hand-patched emitted `.cr` experiments (all in `/tmp/exp/pwd`):

1. Crystal has NO `Hash#default=` (`undefined method 'default=' for
   Hash(SpValue, SpValue)`); a reopened `class Hash(K, V)` adding
   `@sp_def`, `@sp_def_set : Bool = false`, `sp_default=` (which also sets
   `@block` so Crystal's own `[]` answers the default) and `default : V?`
   compiles and works. `Hash(K, SpValue)` is the boxed carrier, so the writer
   needs a boxing overload.
2. Crystal's `o.x = v` answers the WRITER'S return value, not the argument
   (probed: `def x=(v); :foo; end` → `p(a.x = 5)` prints `:foo`). Ruby answers
   `v`. The existing `cr_emit_expr` wrappers cover a local receiver; a CALL
   receiver needs the argument bound after the receiver and answered.
3. Ruby's evaluation order is receiver, argument, writer — `$order` must read
   `rvw`. A `.tap` wrapper (argument first) would have printed `vrw`, so the
   argument is bound into a temp after the receiver temp.
4. A `when Hash` arm in a `case` over a union that has NO Hash member compiles
   (the arm narrows to `NoReturn` and its body is not instantiated), so the
   Hash arm needs no "the union holds a Hash" evidence — the parked
   union-member model is not required for this item.
5. `sp_aref_any(h : Hash, k)` answers `h[k]?`, which IGNORES the default; a
   `has_key?`-first form (`h.has_key?(k) ? h[k]? : h.default`) is behaviourally
   identical for every program that never sets one.

The full hand patch (all five pieces) was byte-identical to CRuby.

## Result

Landed in `src/codegen_crystal.c`:

- the poly-setter arm accepts an `NK_CallNode` receiver: it binds
  `__spsetrN = <recv>` once and spells every arm through it, and in VALUE
  position binds `__spsetvN = <arg>` after the receiver and answers it;
- the same arm gains a `when Hash` arm for `default=` only
  (`sp_hash_default_set`, gated by `uses_hash_default`);
- a new `default` arm: `argc == 0`, `name == "default"`, `srt == TY_POLY`, at
  least one program class answering `default` — a per-class `case` plus the
  Hash arm, else Ruby's NoMethodError;
- the `sp_aref_any` poly index read accepts a SYMBOL key (a boxed receiver's
  key must be boxed, so it also sets `uses_hash_default`), and the runtime
  gains the `Hash` reopen plus `sp_hash_default_set` overloads.

Manifest delta: exactly two programs — the target (BUILDFAIL→**PASS**) and
`test_nullable_poly_hash_arg_unbox` (Symbol-keyed `sp_aref_any`, re-run
byte-identical). A 28-program `default=`/poly-writer subset reports one
transition, the target, with no other status change.

Residual: `Hash#default` on a `Hash.new(4)`-style hash still answers nil
(our `@sp_def_set` is only set by the writer); no corpus program both
constructs a static default and reads `default` after only writing it through
this arm.
