# A nil-receiver index read — measured and reverted (it would create a DIFF)

Date: 2026-11-01 (iteration 460). Frontier: the survey tail's nilable-hash
cluster (`undefined method '[]?' for Nil`, two programs).

## Question

`test_nil_hash_param_boxed_as_nil` fails at

```ruby
box = [nil, { "k" => "v" }]
p box[1]["k"]        # CRuby: "v"
```

with `undefined method '[]?' for Nil (compile-time type is (Hash(...) | Nil))`:
`box[1]` is a mixed-literal read typed `poly`, so its emitted value is the union
`Hash | Nil` and the index cannot apply.

## Measurement

- `box[1]` is a `CallNode []` whose receiver is a local bound to the literal, so
  `cr_value_emitted_union` (which only looks through an ArrayNode receiver)
  answers 0; a literal-through-local check is needed.
- With that check, emitting `(box[1]).not_nil!["k"]?` builds and the program
  then runs to the next seam: `a["content-type"]` on an empty hash raises
  Crystal's `KeyError` where Ruby's `Hash#[]` answers nil. That is the known
  Hash-miss nil-boundary gap, not part of this fix.

Manifest delta of the assert was 4 programs; the targeted run gave

```
test_poly_int_bitops_auto_unify          PASS     -> PASS
test_bundle_classd_19                    BUILDFAIL -> BUILDFAIL
test_hash_each_store_beside_appending_aset BUILDFAIL -> BUILDFAIL
test_nil_hash_param_boxed_as_nil         BUILDFAIL -> DIFF
```

## Conclusion

Reverted. The change turns a BUILD error into a program that runs and writes
WRONG output (Ruby's nil for a Hash miss vs Crystal's KeyError), i.e. a new DIFF,
and the contract allows only PASS gains or named refusals from an emission
change. Completing the program needs the Hash-miss nil boundary (the read must
be `[]?` with the method's return typed nilable), which is a representation rung
of its own.

No source change, no PASS move; tree back at HEAD, build and manifest check
green. The nil-boundary family stays the frontier: the Hash-miss read
(`Hash#[]` answering nil) under a poly/unknown receiver is the next thing to
measure.
