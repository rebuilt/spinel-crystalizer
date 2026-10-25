# 2026-10-25 — constant-Array reads outside their literal length

- Date: 2026-10-25 (iteration 7)
- Corpus key / file: `test_masgn_const_array_unless_index` (DIFF, fixable)
- Hypothesis: the only wrong reads in the target are reads of a constant Array
  initialised with an array literal at an index outside its length. Ruby answers
  nil; the emitter sends them to Crystal `[]`, which raises `IndexError`.
  `[]?` is exactly Ruby for the out-of-range case AND still counts a negative
  index from the end (`a[-1]?` is the last element), so the fix is to use the
  nilable read precisely where the index can be out of range. A literal index
  is decidable from the literal's length; the test's helper
  `def at(i) = LUT[i & 3]` is not literal but is bounded (0..3) and exceeds the
  length (3), so it needs the same treatment. An unbounded dynamic index
  (`TABLE[i]`) must keep the concrete read: widening every lookup would make
  in-range arithmetic nilable and break working programs.

## Standalone evidence

```crystal
a = [4_i64, 8_i64, 16_i64]
a[5]    # IndexError            Ruby: nil
a[5]?   # nil                   Ruby: nil
a[-1]?  # 16                    Ruby: 16   (Crystal's []? does count from the end)
```

The previous emission (`p(LUT[0]?, LUT[1], LUT[2], LUT[-1], LUT[5])`) shows the
`?` only on the first `p` argument: `nil_ok` is set once per output call and
cleared by the first argument's `cr_emit_expr`, so a nil-tolerant read is not a
reliable mechanism for this test. Both out-of-range reads must be nilable on
their own.

## Change

Two small helpers in `src/codegen_crystal.c`, used at the top of the index arm:

- `cr_const_array_len` — the element count of a top-level `NAME = [...]` when
  it is written exactly once and never mutated anywhere in the program (any
  bang method, `<<`/push/concat/`[]=`/fill/pop/... disqualify it). Scanning the
  node table is cheap and keeps a stale length from being trusted.
- `cr_index_upper_bound` — the inclusive upper bound of a **non-negative**
  bounded index: a literal, or `x & k` with a non-negative literal mask k
  (two's complement clears every bit above k; negative operands included).
  Other shapes are unbounded.

When the receiver is a constant Array of static length `n` and the index is a
literal outside `[-n, n)` or a bounded expression whose upper bound is `>= n`,
emit `recv[idx]?` (with `nil_ok` cleared for the operands). Everything else
keeps its existing emission.

## Result

- Target: DIFF → **PASS** (all 17 lines, including `at(3) == nil`).
- 38-file `masgn*` / `*const*array*` subset: 3 PASS, 1 DIFF
  (`loop_bounded_index_read`, unchanged structural gap), 34 REFUSED; the only
  transition against the baseline is the target.
- Emission manifest changed for **exactly one** program: the target. No other
  emitted program has an out-of-range literal or `&`-bounded constant-array
  read, so the fix cannot move them.

## Conclusion: keep

The static-length proof is conservative (single literal write, no mutation) and
the index proof is narrow, which is exactly why the blast radius is one program.
The unaddressed shape is a genuinely unbounded dynamic index into a constant
array (`TABLE[i]` out of range): Ruby would answer nil, the emitter still
raises. Widening it is a value-model question (every read becomes `T?`), not a
one-line fix.

## Follow-up

`test_const_array_known_length_reads` is REFUSED for other constructs; if it
starts emitting, its dynamic reads are the next thing to look at.
