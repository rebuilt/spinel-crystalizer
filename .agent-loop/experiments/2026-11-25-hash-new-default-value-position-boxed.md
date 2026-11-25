# 2026-11-25 — `Hash.new(default)` with a boxed VALUE slot (iteration 73)

## Setting

n102 landed the claim sites that work: a `Hash.new(d)` whose analyzer type (the
LOCAL's type at a declaration, the CALL's type in value position) names a
CONCRETE `Hash(K, V)` whose `V` is exactly the default's type, emitted as
`sp_hash_dflt(Hash(K, V).new, d)`. Everything else keeps the named refusal
"Hash.new(default) in value position (Crystal cannot infer the key type; only a
first-binding local is pinned concretely)" (the expression arm at
src/codegen_crystal.c:41130 plus the decl wedge at :49330).

Rebuilt at HEAD `329beb4d7` and re-surveyed the frontier from
`SPINEL_CRYSTAL_WHYS=1` logs over all 9,159 programs (scratch
`/tmp/opencode/n73/`: `logs/`, `obs/` per-program distinct obstacle sets,
`sole2.tsv` = programs with exactly ONE obstacle). 2,132 refused programs have a
single obstacle. **19 of them name this refusal** (the n102 note said 17 — two
more since, `test_cls_fact_hash_new_default` and
`test_hash_local_widened_past_initializer`).

## Probe 1 — the boxed KEY/VALUE carrier (`Hash(SpValue, SpValue)`)

Three edits (reverted): factor `cr_program_reads_proc_face` out of
`cr_hash_dflt_claim`; at the decl wedge, when `lt == TY_POLY_POLY_HASH` emit
`<name> : Hash(SpValue, SpValue) = sp_hash_dflt(Hash(SpValue, SpValue).new,
sp_box(d))`, pinned through `cr_pin_add_local(g, &g->poly_hashes, id, name)` (a
plain `nameset_add` is NOT enough — reads/stores consult the scope-keyed
`cr_pin_has`, :9504); the same at the value-position arm.

Measured over the 19: **16 REFUSED, 1 DIFF (`test_class_var_builtin_new`), 2
BUILDFAIL** → +0 PASS, so reverted. Correct on its own terms: a boxed KEY needs
Ruby's hash/eql? protocol (the parked model), and `h.default(v)` (SETTER) is not
defined by the reopen.

**The probe's stated reason was wrong and is corrected here.** It read the
analyzer kinds off a debug print of the `TyKind` INTEGER and mislabelled it:
counting `src/types.h` from `TY_UNKNOWN = 0` gives **28 = TY_SYM_POLY_HASH,
29 = TY_STR_POLY_HASH, 30 = TY_POLY_POLY_HASH** (not 30 = SYM_POLY). The
non-`TY_POLY_POLY_HASH` majority is therefore *not* "a concrete hash whose V
disagrees"; it is

| kind | sites | shape |
|---|---|---|
| `TY_INT_INT_HASH` (26) | 9 | `Hash.new(0)` with Integer keys — n102 already claims these; the program stops on its OTHER `Hash.new` |
| `TY_POLY_POLY_HASH` (30) | 5 | key kind never decided — the boxed-key model |
| `TY_SYM_POLY_HASH` / `TY_STR_POLY_HASH` (28/29) | 6 | **decided key, poly value** — the landable slice |
| array / enumerator kinds | 5 | an analyzer mis-type (`{a: 1}` reads back as `TY_INT_ARRAY_ARRAY`); not this arm |

## Probe 2 — decided key, boxed value (LANDED)

`cr_hash_dflt_claim` now spells the carrier itself for the two decided-key kinds:
`cr_map_type` deliberately leaves `TY_STR_POLY_HASH`/`TY_SYM_POLY_HASH`
non-concrete ("a literal emits its own element types"), but an EMPTY
`Hash.new(d)` carries no element type, so the claim writes
`Hash(String, SpValue)` / `Hash(Symbol, SpValue)` and sets `*boxed`, which
`dboxed` already carried at both call sites but which nothing could ever set —
that is why the boxed branch was dead (verified: zero calls reached it at HEAD).
Ruby's default of ANY kind fits the slot, boxed through `sp_box`. The store
boxes with it: the wedge registers the local in the name-keyed
`dflt_box_hashes` set and a `[]=` on it emits `h[k] = sp_box(v)`. The KEY keeps
its concrete, Crystal-comparable spelling, which is why an undecided
(`TY_POLY_POLY_HASH`) key stays refused.

Gate found the hard way — `cr_index_reads_param` (a whole-program scan: a
`[]`/`[]=` whose receiver is a local read naming some method's parameter).
Without it `test_poly_aref_hash_default` went REFUSED→**EXITDIFF**: its
`def lookup(recv, key) = recv[key]` is emitted ONCE and instantiated per call
site, so the default-preserving `[]` that answers Ruby's default for `h` raises
Crystal's `Missing hash key: "nope"` for the plain `e = {"k" => 1}`. A raise
CRuby does not raise is never landable, so the carrier is refused for a program
that reads a parameter by index. That veto costs one otherwise-claimable program
(`test_sym_hash_default_through_poly_receiver`) and is the honest half of the
rung; the unblock is one shared-body read that answers the default for a hash
that has one and nil for a hash that has not (`has_key?` / `[]` / `default`),
which would recover both.

## Measurement (the 19, emit → `crystal build --release` → run vs CRuby, and the
repo harness over the changed set)

before 19 REFUSED → after **2 PASS** (`test_sub_hash_default_interp`,
`test_sym_int_hash_missing_key_nil`), **4 BUILDFAIL**, 13 REFUSED. Manifest
2,415 → **2,421 emitted**: the delta is EXACTLY those six programs, so no
baselined PASS's emission moves at all. Each exposure is at its own next seam,
all parked families:

* `test_builtin_class_const_call_skips_class_method` — `undefined method 'sqrt'
  for Int.class` (class-value model);
* `test_cls_fact_hash_new_default` — `undefined method 'foo' for SpValue` (the
  boxed dispatch / class factory);
* `test_hash_default_block_string_mutated` — `expected argument #2 to
  'Hash(Symbol, String)#[]=' to be String` (a value-kind mismatch on a CONCRETE
  carrier, i.e. n102's shape, not this one);
* `test_hash_default_proc_key` — `wrong number of arguments for
  'Hash(SpValue, SpValue)#default'` (Ruby's `default(v)` setter).

`test_issue_2911` and `test_array_conditional_alias_widening` stay refused: their
`Hash.new(0)` locals are `TY_POLY_POLY_HASH` (keys are Arrays coming from
`product`), the boxed-key model.
