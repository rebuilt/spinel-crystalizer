# Hash.new(default) in VALUE position — re-measure at the n172 tree

Item (iteration 29, phase n172): the census bucket "Hash.new(default) in value
position" (8 sole) plus the analyzer's `__hash_new_default` helper (4 sole).

Prior measurement (n148, `2026-11-30-hash-new-default-value-position.md`) found:
- t=30 (`TY_POLY_POLY_HASH`) → spelling `Hash(SpValue, SpValue)` emits but does
  not BUILD for the key kinds these programs store (Int / Array keys need the
  boxed-container model);
- t=50 (`TY_POLY`) → the local is a boxed union: value-model question;
- t=0 at a method tail → landed at n148 via the def's return type.

## Instrumentation (temporary, removed before landing)

`CR_DBG_HD=1` printed the TyKind at the decl wedge and the value-position arm,
and the parent node kind at the synthesized-helper refusal. At HEAD:

```
program                                  site            t / ctx
array_conditional_alias_widening         id155, 160      50 / 30  (ctx unknown)
hash_fetch_block_int_min                 id2351          50
hash_merge_boxed_argument                id130           30
hash_new_default_local_beside_object_arg id57, 77        50
hash_param_boxed_arg_by_reference        id28            50
hash_return_backprop_polypoly            id4             30
hash_new_default_proc                    id29            50
issue_2911                               id3, 33         30
```

So the eight VALUE-position programs are still the parked models: `t=50` is a
local the analyzer typed as a boxed union (a conditional alias, a hash handed to
a user method that stores, a default-only hash whose only evidence is reads), and
`t=30` is the boxed KEY carrier (`x[1] += 2.5`, `counts[[0,0]] += 1`). n148
measured both; this turn only confirms they are unchanged. They are NOT touched
by the landed arm.

The four `__hash_new_default` programs are the SAME node, one desugar later:
`expand_literal_splat_args` (src/analyze.c) renames a `Hash.new`/`Hash.new(d)`
written in an ARGUMENT position or as an optional parameter's default, and the
Crystal emitter's `name[0]=='_'` synthesized-helper block refused the name. The
desugar leaves the `Hash` constant receiver in place and keeps the arguments.

## Landed (src/codegen_crystal.c, the `__hash_new_default` arm)

- `argc == 0`: the empty carrier. The context names it when it can (an optional
  parameter's own analyzer type), then the parameter's own body stores
  (`cr_param_stored_kv`), else the boxed `Hash(SpValue, SpValue).new` in an
  argument position -- the same spelling a bare `Hash.new` in value position
  already emits.
- `argc == 1`: Ruby's default through `sp_hash_dflt(<K, V>.new, <default>)`,
  whose reopen answers the default for a missing key AND `default`. K/V come
  from the callee parameter's concrete hash kind (`cr_arg_param_hash_ty`) or the
  optional parameter's own body stores; otherwise the boxed carrier takes the
  default boxed.
- `cr_param_stored_kv` (new): K from the first `h[k]`/`h[k] = v`/`h[k] op= v`
  use of the parameter inside THAT def, V from the default's kind (the compound
  store's operand kind must agree, so `Hash.new(0.0)` + an Integer stays
  refused), or from a plain `h[k] = v` store when there is no default.

Measured, hand-emitted and built one at a time:

| program | before | after |
|---|---|---|
| `test_array_store_empty_container_widens` | REFUSED | **PASS** |
| `test_hash_new_param_default` | REFUSED | **PASS** |
| `test_hash_respond_to_to_hash` | REFUSED | **PASS** |
| `test_hash_new_default_empty` | REFUSED | BUILDFAIL |

`hash_new_default_empty` now emits (its `p Hash.new(0)` is the boxed carrier)
and stops on a pre-existing seam the refusal had hidden: `e = Hash.new` binds a
local the analyzer typed POLY, so `puts e.size` was already lowered to
`sp_send_any(e, "size")`, whose argument must be an `SpValue` while the wedge
spells `e` as `Hash(SpValue, SpValue)`. That is the boxed-local dispatch model,
not this rung -- recorded as an exposure, not folded in.

Manifest delta is exactly those four programs (2,557 → 2,561 emitted / 6,598
refused of 9,159). Ledger case `hash_new_default_off_a_first_binding` added
(AGREE; agree=166 refuse=18 diverge=0).
