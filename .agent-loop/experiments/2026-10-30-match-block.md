# `String#match` / `Regexp#match` with a block (iteration 320+1)

## Hypothesis

Ruby's `str.match(re) { |m| ... }` and `re.match(str) { |m| ... }` yield the
MatchData and answer the BLOCK's value, or nil when the pattern does not match
(the block never runs). Crystal's `match` takes no block at all — the build
fails with `'String#match' is not expected to be invoked with a block, but a
block was given` — but its answer is already `MatchData?`, so `.try` is the
exact rewrite: skip the block on a miss, answer nil.

## Experiment 1 — does `do ... end` bind to `.try`?

The blocker is Crystal's block-binding rule: `do ... end` binds to the
LEFTMOST call in the expression, so appending `.try` to the emitted
`"foobar".match(/(o+)/) do |m| ... end` would hand the block back to `match`
(the current failure). Probe (`/tmp/exp/matchblock/t1.cr`):

```crystal
p(("foobar".match(/(o+)/)).try do |m|
  m[1].upcase
end)
```

Result: builds and prints `"OO"` / `nil`. Parenthesising the receiver makes
`.try` the leftmost call, so the block binds to it.

## Experiment 2 — full Ruby semantics on the two corpus shapes

`p1.rb` is the body of `test/string_match_block.rb`; `p2.rb` the interesting
half of `test/match_block_builds_value.rb` (`def wrap(s) = s.match(/(c)/) { |m|
[:y, m] }`, the `n += 1` counter block, the multi-statement `body` method).
Both emit, build and are byte-identical to CRuby (`diff -u ref.out got.out`
empty) once the arm emits `(<recv>).match(<arg>).try do |m| ... end`. The block
parameter's existing `.not_nil!` reads are harmless inside `try` (`Object#
not_nil!` is the identity) and even `[:y, m]`'s MatchData inspect agrees.

## Result

The arm (one `if` in `cr_emit_call`, before the generic receiver form) changes
exactly three emissions, all of which were BUILDFAIL:

| program | before | after |
|---|---|---|
| `test_string_match_block` | BUILDFAIL | PASS |
| `test_match_block_builds_value` | BUILDFAIL | PASS |
| `test_regexp_match_block` | BUILDFAIL | PASS |

Targeted corpus run over exactly those three: PASS 3/3. No new DIFF, no
manifest entry outside the three. Expected at HEAD: **PASS 1,221**,
BUILDFAIL 347.
