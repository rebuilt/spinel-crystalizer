# A masgn whose RHS is a union of array types, and `next` in a predicate block

Date: 2026-10-29 (iteration 236)
Frontier item: STATE "Next item" #0, the runtime gap exposed by iteration 234 —
`test_ewi_map_next_boxed_value` answered `NilAssertionError`.

## Hypothesis

After the nil-argument widening let the program build, it crashed at
`v = sp_masgn_at(__sp_mw2, 1).not_nil!`. Two separate causes could be at work:
the helper, or the `.not_nil!` the masgn arm appends.

## Experiment 1 — the helper

`def pick(s); _, v = s ? [0, s] : [1, nil]; ... end` emits

```crystal
__sp_mw2 = if s
  [0_i64, s]
else
  [1_i64, nil]
end
v = sp_masgn_at(__sp_mw2, 1).not_nil!
```

The two branches are array literals of different element types
(`Array(Int64 | String)` and `Array(Int64 | Nil)`), so Crystal types the `if`
as a UNION of array types. `sp_masgn_at` has overloads for `Tuple(*T)` and
`Array(T)` (both generic) plus a scalar fallback; a union of arrays matches
neither generic, so the scalar fallback answered `i == 0 ? x : nil` — every
element past the first was nil, independent of the runtime value. A debug print
confirmed `v` was nil even for `pick("t")`.

Fix: the fallback dispatches on `x.is_a?(Indexable)` (an Array at run time,
including a union of arrays). Probed that Crystal's `String`, `Hash` and `Range`
are NOT `Indexable`, so Ruby's "anything else is one scalar" half is unchanged.

## Experiment 2 — the `.not_nil!`

With the helper fixed, `pick(nil)` still asserted: the masgn arm appends
`.not_nil!` to every target that `cr_target_all_nil_safe` does not prove
nil-tolerant. The target is read only as the value of `next v` inside a
`select` block, and `cr_gap_read_ok` had no arm for that: the read's parent is
an `ArgumentsNode` (kind `NK_NONE`, type string `"ArgumentsNode"`) whose parent
is the `NextNode`.

Fix: `cr_gap_read_ok` returns 1 for a read that is the argument of a `next`
inside a block handed to a PREDICATE iterator (`select`, `reject`, `filter`,
`any?`, `all?`, `none?`, `one?`, `find`, `detect`, `count`) — those consume the
block value for its truthiness, so nil is the answer "false". A `next` under
map/collect feeds the element type and stays unsafe. The arm had to sit BEFORE
the existing `ArgumentsNode` → p/puts branch, which returned 0 first (the first
cut was unreachable and changed nothing — caught by rebuilding the probe).

With both, the program's output is byte-identical to CRuby.

## Experiment 3 — the corpus

The emission manifest delta is 22 programs: one NEW-EMIT and 21 CHANGED (every
program that emits `sp_masgn_at` sees the helper text change). Corpus run over
all 22 vs the adopted baseline: **+1 PASS** (`test_ewi_map_next_boxed_value`),
0 PASS lost, no DIFF and no status change anywhere else.

## Conclusion

Landed. Expected at HEAD: **PASS 1,111**, DIFF 73, BUILDFAIL 336, REFUSED
6,417. `test_ewi_map_next_boxed_value` moves from the "expected DIFF" list of
the next adoption to the PASS list.
