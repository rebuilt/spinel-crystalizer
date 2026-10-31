# `while (x = expr)` as an assignment predicate (iteration 314)

## Hypothesis

The sole-obstacle survey lists `LocalVariableWriteNode` for 13 programs; the
first is `while (l = ARGF.gets)`. Ruby assigns and tests truthiness, while
Crystal's while needs a Bool and the assignment answers the value, so the shape
can be rewritten as an unconditional loop whose first statement is the
assignment and which breaks unless it is truthy (`while true; l = ...; break
unless l; ...; end`) — the local is declared in the enclosing scope, so it
survives the loop exactly as in Ruby.

## Result

The rewrite works: a probe (`while (l = i < 3 ? "x#{i}" : nil)`) prints
`x0 x1 x2` then `nil`, byte-identical to CRuby. But its only corpus effect is

```
REFUSED -> EXITDIFF  test_argf_line_with_nul
```

a program whose ARGF/stdin model diverges independently (our binary exits
non-zero where CRuby exits 0). No PASS, and EXITDIFF is a worse status than the
honest refusal, so the arm is reverted.

Also checked in passing: Crystal 1.21 DOES have `until` (probed), so the
`until` emission is not a latent gap.

## State

No source change; the tree is byte-identical to `e0a03290b` and the counts hold
at **PASS 1,209**, DIFF 58, BUILDFAIL 347, REFUSED 6,323.
