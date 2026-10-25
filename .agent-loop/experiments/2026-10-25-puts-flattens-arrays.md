# 2026-10-25 — Kernel#puts flattens arrays

- Date: 2026-10-25 (iteration 27)
- Corpus key / file: `test_inspect` (DIFF, inspect:generic)
- Hypothesis: one rendering seam; the diff shows which.
- Cheapest discriminating test: emit/build/diff the target.

## Evidence

Everything matched except the `puts` calls on arrays at the end:

```
Ruby:          puts [1, 2, 3]   ->  1\n2\n3
Crystal:       puts [1_i64,2_i64,3_i64] -> [1, 2, 3]
```

Ruby's `Kernel#puts` **flattens** Array arguments recursively and prints each
element on its own line (`nil` element prints an empty line); Crystal's `puts`
prints the Array's `to_s`/inspect on one line. This is the documented
"`Kernel#puts` does not flatten nested arrays" divergence.

The bare `puts []` emitted `puts(Array(SpValue).new)` — its analyzer type is
`TY_UNKNOWN` (an empty literal), so the arm also accepts an `ArrayNode` by node
kind, not just by static type.

## Change

`puts` with exactly one statically-Array (or array-literal) argument emits
`sp_puts(arg)`, a helper appended only when used:

```crystal
def sp_puts(a : Array) : Nil
  a.each do |e|
    if e.is_a?(Array)
      sp_puts(e)
    elsif e.nil?
      puts
    else
      puts e
    end
  end
end
```

A user-defined `puts` keeps its call.

## Result

- Target: DIFF → **PASS** (all 51 lines).
- Manifest changed for exactly two programs: the target and
  `test_puts_nested_inspect_container` (a baselined **DIFF** in the
  `puts-inspect-containers / structural` family) — it now **PASSes too**, a
  bonus beyond M2.
- 2-file subset: 2 PASS.

## Follow-up

`puts` on a *poly* array whose element is a boxed nested Array (SpValue/SpBox)
is not flattened by `sp_puts` (the `is_a?(Array)` test misses the box); the
test's shapes are concrete. Also `puts` with several array arguments keeps the
generic multi-arg path.
