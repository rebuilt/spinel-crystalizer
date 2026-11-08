# A Range built from a mixed-literal local's reads takes the selected element type (iteration 802)

## Hypothesis

`test_range_local_passed_to_call` writes `mixed = ["a", "c", 1, 3]` then
`r = mixed[0]..mixed[1]`. Crystal types `mixed[0]` as the element union
`Int64 | String`, so the Range carries that union and its own `each` fails to
compare (`Int64#<` on `Int64 | String`). Ruby's read is exactly the element,
so the Range is `Range(String, String)`.

## Experiment

```
bin/spinel --target crystal test/range_local_passed_to_call.rb -S > p.cr
crystal build --release -o p p.cr
```

Error inside Crystal's `Range#each`: `expected argument #1 to 'Int64#<'
... not (Int64 | String)`. Hand-patching the three bounds to
`mixed[0].as(String)..mixed[1].as(String)` (and the integer pair to
`.as(Int64)`) builds and answers byte-identically to CRuby. So the only seam
is the missing cast on a Range bound read.

## Change

`cr_range_bound_cast` (called from the `NK_RangeNode` arm) casts a bound that
is a literal-index `[]` read of a MIXED array literal held in a local whose
single write is that literal, when `cr_local_literal_array` finds no direct
mutator AND every read of the local is the receiver of a plain `[]` read (no
alias can be handed to a callee). The index-read arm already casts an INLINE
literal read, so this covers only the local shape.

## Measurement

- manifest delta: exactly 2 programs -- `test_range_local_passed_to_call`
  (BUILDFAIL->PASS, byte-identical to CRuby) and `test_range_poly_elem_ends`,
  which stays BUILDFAIL at its next seam (run through the corpus harness:
  one PASS, one BUILDFAIL, no other move);
- `bash scripts/crystal_agent_gate.sh`: green (inventory 32 rows; ledger
  agree=108 refuse=19 diverge=2).

## Conclusion

One BUILDFAIL->PASS, no PASS regression, no new DIFF. HEAD: PASS **1,712** /
BUILDFAIL **216** / REFUSED 7,197.
