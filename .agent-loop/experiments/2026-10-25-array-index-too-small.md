# 2026-10-25 — `a[-n] = v` too-small index message

- Date: 2026-10-25 (iteration 13)
- Corpus key / file: `test_array_negative_index_too_small` (DIFF, fixable)
- Hypothesis: Ruby's array store on a too-negative index raises
  `IndexError("index -999 too small for array; minimum: -3")`; Crystal raises
  the same class with `"Index out of bounds"`. The test prints the message, so
  the text is the divergence. The array is left unchanged in both.
- Cheapest discriminating test: emit/build/diff the target, then measure the
  manifest blast radius.

## What already exists

The runtime has `sp_arr_idx_store` for **pinned/widened** arrays
(`Array(SpValue)`), which grows with nil and raises Ruby's exact message. The
test's `a = [1, 2, 3]` is a concrete `Array(Int64)`, so it takes the native
`[]=`. The message shape is therefore already known and can be reused.

## Options

1. Route every concrete array store through a new helper: correct for dynamic
   negative indices, but changes every array store in the corpus.
2. Check only stores at a **negative literal index**. Ruby's bound check needs
   the array's length at run time, so the check stays a helper, but the
   emission changes only where a literal negative index appears.

## Change

For a concrete (not pinned) array store whose index is a negative integer
literal, emit the receiver once and check before the native store:

```crystal
(__sp_is0 = a
sp_arr_idx_check(__sp_is0, -999_i64)
__sp_is0[-999_i64] = 99_i64)
```

with a helper appended only when used:

```crystal
def sp_arr_idx_check(a : Array(T), i : Int) : Nil forall T
  if i < 0 && i < -a.size
    raise IndexError.new("index #{i} too small for array; minimum: #{a.size > 0 ? -a.size : 0}")
  end
end
```

The native store is kept, so the element type and the assignment's value are
unchanged; a valid `a[-1] = 33` passes the check and stores normally.

## Result

- Target: DIFF → **PASS** (both `int:` and `str:` messages, arrays unchanged,
  the valid `-1` store still applies).
- Manifest changed for exactly two programs: the target and
  `test_array_index_gap`. The latter was BUILDFAIL and was re-run: it stays
  BUILDFAIL (its growth semantics are a separate gap), so no PASS moves.
- 2-file subset: 1 PASS, 1 BUILDFAIL (unchanged).

## Conclusion: keep

A one-arm check with a measured two-program blast radius, and it reuses the
message text already proven in `sp_arr_idx_store`. A dynamic negative index
still gets Crystal's message; routing all stores through the helper is the
operator-wide alternative, left as follow-up.
