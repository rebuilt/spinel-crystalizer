# A chained shovel's value is an SpStr — measured and reverted

Date: 2026-11-01 (iteration 473). Frontier: the `String mutators on an immutable
String` bucket (102 sole-obstacle programs).

## Question

`test/append_codepoint_empty_literal.rb` line 12 is `u << 100 << 101`: the
OUTER `<<` has the inner call as its receiver, and the analyzer types that inner
call as a String read, so the emitter refused the outer append
("Crystal's String is immutable and has no <<"). Ruby's String mutators answer
their RECEIVER, so the inner value is the same mutable buffer.

## Prototype (reverted)

`cr_value_is_spstr` now answers 1 for a CallNode named `<<`/`concat` whose own
receiver is a definite SpStr (`cr_value_is_spstr`/`cr_read_is_spstr`) — the
mutator answers its receiver. The program's `<<` refusal disappears (its next
obstacle is `append_as_bytes`).

Manifest delta 9 programs; targeted run:

```
test_strbuf_shovel_chain_value            REFUSED -> PASS
test_string_append_chain_long             REFUSED -> PASS
test_string_plain_mutator_result_mutation REFUSED -> PASS
test_string_append_binary_safe            REFUSED -> BUILDFAIL
test_chain_append_captured_strbuf         REFUSED -> DIFF
test_gc_str_major_interval                REFUSED -> DIFF
test_issue203_string_new                  REFUSED -> DIFF
```

## Why it degrades

The three DIFFs (and the build error) are all programs whose base value is
`String.new`: the emitter spells a ZERO-ARGUMENT `String.new` as Crystal's
immutable `String.new()` (iteration 446 measured the fix and its two
degradations; iterations 447/457/470 parked the rung). So the chained append
emits `sp_mut_shovel(<plain String>, …)`, which takes the `(x, y) : SpStr?`
overload and silently does nothing — `test_issue203_string_new` prints an empty
line where CRuby prints `hello`.

## Conclusion

Reverted; no source change, no PASS move. The predicate is sound for a real
SpStr base (three gains measured), but it cannot land before the parked
zero-argument `String.new` rung: until that lands, `cr_value_is_spstr` claims
SpStr for a value the emitter spells as an immutable String, and every such
chain silently loses the mutation. Land the two together, with the
`Array(SpStr)` pin, and validate on a loop-owned full run.

The same diagnostic applies to the rest of the `String mutators` bucket (102
sole-obstacle): a share of its programs is blocked by that same `String.new`
spelling, so the parked rung is now measurably the highest-leverage item.
