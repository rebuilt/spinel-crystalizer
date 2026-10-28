# 2026-10-28 — the container-poly ivar declaration breaks on reference identity

## Hypothesis

Iteration 169 measured the poly-ivar refusal family as 40 scalar-poly /
**30 container-poly** and recorded the container half as the cheaper next
rung: an ivar whose analyzer kind is `TY_POLY_ARRAY` / `TY_STR_POLY_HASH` /
`TY_SYM_POLY_HASH` / `TY_INT_ARRAY_ARRAY` / `TY_FLOAT_ARRAY_ARRAY` cannot be
spelled by `cr_map_type`, and the empty-literal pin (`cr_ivar_empty_pin`) never
reaches it because the first write is a non-empty literal or a variable. Emit
the boxed spelling (`Array(SpValue)`, `Hash(String, SpValue)`, …) and convert the
stored value, and those programs should emit.

## What the 30 programs actually are

`SPINEL_CRYSTAL_IVAR_DEBUG=1` at the declaration site (printing `ty_name()` and
the pin answer) over the 30-program list:

| analyzer kind | programs |
|---|---|
| `poly_array` | **15** |
| `int_array_array` | 3 |
| `sym_poly_hash` | 2 |
| `str_poly_hash` | 2 |
| `class` | 2 |
| `str_range`, `regex`, `range`, `mutex`, `method`, `float_array_array` | 1 each |

So 23 programs are genuinely "container ivar", the rest are unrelated kinds that
happen to hit the same refusal.

## Prototype A — declaration only (no write conversion)

Decl emit `Array(SpValue)` / `Hash(K, SpValue)` / `Array(Array(Int64))` for those
kinds, leave the writer alone:

```sh
bash scripts/crystal_corpus.sh /tmp/exp/ivar/cont.txt /tmp/exp/ivar/run-decl 12
```

**2 PASS / 2 DIFF / 19 BUILDFAIL / 7 REFUSED.** The build failures are exactly
the write-side type mismatches the declaration creates:

```
instance variable '@rows' of T_map_range_recv_array_block_C must be Array(SpValue), not Array(Array(Int64))
instance variable '@m' of Store must be Array(SpValue), not Array(Int64 | String)
instance variable '@h' of C must be Hash(String, SpValue), not Hash(String, Int64 | String)
```

plus two read-boundary mismatches (`expected argument #1 to 'Table#add' to be
Array(Int64), not Array(SpValue)`) and two pre-existing `untyped` emissions.

## Prototype B — declaration + element-wise conversion, literal writes only

Added a conditionally emitted `sp_poly_elems(a : Array(T)) : Array(SpValue)` /
`sp_poly_hash(h : Hash(K, V)) : Hash(K, SpValue)` pair and converted the stored
value, gated on **every write of that ivar being a container literal** so the
copy cannot be observed through an alias (a fresh literal has none):

**0 PASS / 1 DIFF / 9 BUILDFAIL / 20 REFUSED.** The gate excludes the two
prototype-A PASSes (their writes are parameters, not literals), and what is left
is the long tail: `undefined method '<<' for SpValue`, a nilable `Array(String)`
parameter receiving `Array(SpValue)`, `SpValue` reaching `Array(Meth)#<<`, and a
`String#>=` on a boxed value.

Prototype B also exposed a bug worth recording: choosing the converter by
`cr_ivar_type(g, name)` at the write site disagrees with the decl's
`ci->ivar_types[i]` (one program got `sp_poly_hash` around an array literal), so
any landed version must ask one question in one place.

## Why the naive form cannot be landed even at prototype A's 2 PASS

`test_case_when_typed_eq_identity` is the aliasing canary:

```ruby
plog = []
pa = P.new(1, plog)        # @log = log   (the caller's array)
def ==(o); @log << :peq; ... end
```

Ruby arrays are references: `@log` and `plog` must stay the same object. A
per-write `sp_poly_elems(@rhs)` copies, so the append through `@log` stops
reaching `plog` — a silent divergence, which is exactly the DIFF prototype A
measured. The only sound form widens the **source** container too (the caller's
local, the parameter, every alias), i.e. the full poly-container representation
the emitter deliberately deferred in P21 (`cr_map_type` comments
"P21 keeps this non-concrete here on purpose").

## Conclusion — reverted

Both prototypes are reverted (`git checkout src/codegen_crystal.c`;
`bin/spinel` rebuilt from the committed sources). Recorded in BLOCKERS #32: the
rung needs container-wide widening (locals, parameters, and their call-site
types), not an ivar-only declaration. No source change and no counts move:
PASS 994, DIFF 71, BUILDFAIL 305, REFUSED 6,563 expected against the adopted 969
baseline.
