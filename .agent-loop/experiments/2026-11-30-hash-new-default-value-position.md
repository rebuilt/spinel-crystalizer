# Hash.new(default) in value position (n148)

## Census bucket (11 sole-obstacle programs)

Refusal reason at HEAD: `Hash.new(default) in value position (Crystal cannot
infer the key type; only a first-binding local is pinned concretely)`.

Instrumented `cr_hash_dflt_claim` with `CR_DBG_HD=1` to print the TyKind the
caller passes at each claim site:

```
array_conditional_alias_widening  id155 t=50(TY_POLY)  id160 t=30(TY_POLY_POLY_HASH)
class_var_builtin_new             id16  t=30
empty_hash_method_return          five ids, t=0 (TY_UNKNOWN) -- all method tails
hash_fetch_block_int_min          id2351 t=50
hash_local_widened_past_initializer id16 t=0
hash_merge_boxed_argument         id130 t=30
hash_new_default_local_beside_object_arg id57/id77 t=50 (wedge claim fails, generic decl emits the call with t=0)
hash_new_default_proc             id29 t=50, and the program reads default_proc anyway
hash_param_boxed_arg_by_reference id28 t=50
hash_return_backprop_polypoly     id4  t=30
issue_2911                        id3/id33 t=30 (Array keys -> poly_poly)
```

Key facts:
- t=0 (`TY_UNKNOWN`) at a method tail: the analyzer did resolve the *def's*
  return (RBS says `Hash[String, String]` for `mk_str`), but the CALL node in
  the body stays untyped. The C backend boxes it as PolyPolyHash
  (`sp_PolyPolyHash_new_with_default`).
- t=30 (`TY_POLY_POLY_HASH`) is the boxed-key boxed-value carrier the Crystal
  backend already spells `Hash(SpValue, SpValue)`.
- t=50 (`TY_POLY`) means the local itself is a boxed union; representing a
  Hash default there is a value-model question, not a spelling.

## Experiment A: allow TY_POLY_POLY_HASH in cr_hash_dflt_claim

Patch: in `cr_hash_dflt_claim`, when `t == TY_POLY_POLY_HASH` spell
`Hash(SpValue, SpValue)` and set vboxed=1 (so the caller wraps the default in
`sp_box`). Then emit each t=30 program and `crystal build` it.

Result: TBD (recorded after the run).

## Experiment B: method-tail Hash.new(default) from the def's return type

Patch: in the value arm of `cr_emit_call_special`, when the call's own type is
TY_UNKNOWN and the call is its def's tail, pass `comp_scope_of(...)->ret`
instead of the node type to `cr_hash_dflt_claim`.

Result: TBD (recorded after the run).

## Experiment A result: poly-poly is NOT closeable cheaply

With `TY_POLY_POLY_HASH` allowed (spelling `Hash(SpValue, SpValue)` and boxing
the default), all four t=30 programs EMIT, and the crystal build results are:

- `hash_return_backprop_polypoly`: build fails at `x[1] += 2.5`
  (`expected argument #1 to 'Hash(SpValue, SpValue)#[]=' to be SpValue, not
  Int64`). The compound-index arm requires `cr_recv_pin_kind == 0` and the local
  is not pinned boxed; even with a pin it would refuse, and the boxed store
  needs `sp_hash_store_any` plus a boxed `sp_add_any`.
- `issue_2911`: same error with an `Array(Int64)` key. `sp_box([0, 0])` cannot
  type-check because `SpValue::Raw` has no Array member — the parked
  boxed-container model.
- `hash_merge_boxed_argument`: `Hash(SpValue, SpValue)#default(key)` overload
  resolution fails (the one-argument `default` arm passes a bare key).
- `class_var_builtin_new`: builds, but prints `nil` for `h.new(9)[:missing]`
  (the nil-tolerant read bypasses the default) and `"Int"` for
  `Integer.name` — a DIFF, so emitting it is worse than the refusal.

Conclusion: reverted. The t=30 family needs the boxed-container value model
(one emitted spelling per boxed hash with boxed-operand store/read, and an
Array key that can be boxed), not a claim-typing change.

## Experiment B result: method tails are the cheap slice

`cr_hash_dflt_ctx_ty` substitutes the enclosing def's `Scope.ret` when the
call's own type is `TY_UNKNOWN` and the call is the method's TAIL (directly or
as the sole operand of a tail `return`). That alone makes all five refusals in
`test_empty_hash_method_return` emit; the only remaining difference from CRuby
was `puts b["miss"]` printing a blank line (nil), because the nil-tolerant read
emits Crystal's `[]?`, which BYPASSES the default block.

Second piece: `cr_call_returns_dflt_hash` follows a local's single write to a
zero-argument call whose resolved callee's body tail is `Hash.new(default)`
(value or block), and `cr_local_default_hash` answers true for such a local, so
the nil-tolerant read keeps the raising `[]` and answers Ruby's default
(probe: `sp_hash_dflt(Hash(String, Int64).new, 0)[ "miss" ]` is 0, `[]?` is nil).

Manifest delta is exactly two programs (target PASS + `hash_local_widened_past_initializer`
REFUSED→BUILDFAIL at its union-key store); 102-program `Hash.new(` subset shows
exactly those two transitions, 0 regressions. Ledger case
`hash_new_default_method_tail` added.
