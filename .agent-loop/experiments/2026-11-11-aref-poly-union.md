# Iteration 906 — an index read on a poly/union receiver (sp_aref_any)

Item: `test/return_unify_int_vs_pointer` (baseline BUILDFAIL).

## Hypothesis (from the iteration-905 handoff)

`def f(value)` has an explicit early `return value` (an Int64) and an implicit
hash-literal tail, so the analyzer widens the method's return type and Crystal
infers `Hash(String, String) | Int64`. The read `r2["k"]` then stops at
`undefined method '[]' for Int64`. A helper `sp_aref_any(h : Hash, k) = h[k]?`
plus a catch-all raising Ruby's NoMethodError answers the program.

## Experiment

Emitted the program and hand-patched the read:

```
$ bin/spinel --target crystal prog.rb -S > prog.cr
$ grep -n 'r2' prog.cr
1739:puts(r2.not_nil!["k"])
```

Patched `r2.not_nil!["k"]` -> `sp_aref_any(r2.not_nil!, "k")` with

```
def sp_aref_any(h : Hash, k)
  h[k]?
end
def sp_aref_any(x, k)
  nil   # the raising arm needs SpNamedError, gated at emission
end
```

`crystal build --release` builds and the binary prints

```
true
-1
true
v
```

byte-identical to CRuby. Crystal resolves the union argument per member and
picks the Hash arm for the Hash runtime value, the generic arm otherwise.

## Implementation and the gate trap

Landing the arm ungated (any POLY/UNKNOWN receiver, String key) changed 14
programs and regressed SIX baselined PASSes:

- five were `ENV` reads (`ENV` is a POLY constant read and has its own
  `[]?`-with-nil path, which the new arm bypassed):
  `test_env_string_inference`, `test_env_nil_string_to_s`,
  `test_gc_str_major_interval`, `test_required_file_return_sugar_lines`,
  `test_share_strings_engine_fold_kind_index`;
- one was a BLOCK PARAMETER holding a Struct, read by member name
  (`test_struct_member_in_block`: `e__bp33["ms"]`), where the catch-all
  raised NoMethodError instead of the Struct read.

The arm is therefore restricted to a LOCAL receiver whose SINGLE write is a
CALL (`cr_local_write_call`, the shape whose return the analyzer widened),
which excludes both `ENV` and block parameters, and stays gated off any
program-defined `[]`.

## Result

Manifest delta is exactly five programs: the target (BUILDFAIL→PASS), three
baselined PASSes that reach the same helper (`test_multi_assign_poly_rhs`,
`test_nullable_hash_recv_bracket`, `test_nullable_poly_hash_arg_unbox`) and
`test_poly_recv_aset_poly_key`, which stays BUILDFAIL at a different seam
(`Hash(String, Int64 | String)#[]= key kind`). The 5-program subset reports
4 PASS / 1 BUILDFAIL, no regression. `crystal_agent_gate.sh` green.
