# Self-returning iterators with a conditional break (`test_valued_break_recv`)

Date: 2026-11-02 (iteration 483). Item from STATE: `cr_emit_self_return_wrap`
declines the whole call when the block contains any `break`, so the no-break path
answered nil where Ruby answers the receiver.

## Semantics being modelled

Ruby's self-returning element iterators (`each`, `each_with_index`, `times`,
`upto`, `reverse_each`, ...) answer:

- the BREAK value when the block breaks (`break 9` -> 9, bare `break` -> nil), and
- the RECEIVER when it never breaks.

Crystal's `each` answers the break value but nil when it did not break, so the
call's value alone cannot distinguish "broke with nil" from "did not break".
Rewriting `tap` (the wrap used for break-free blocks) also cannot express a
break, which is why the emitter skipped the whole call before.

## Model

The call is emitted as

```crystal
(t = recv; hit = false; v = t.each { |x| ...; hit = true; break 9 }; hit ? v : t)
```

The receiver is evaluated once into a temp, and the block's own `break` sites set
`hit` first (the NK_BreakNode arm records it when the break's nearest enclosing
block is the wrapped one; a break inside a nested block or a `while`/`until`/`for`
that meets those first is left alone). Probed against CRuby on all three shapes
(valued break, no break, bare break) before implementing.

Three gates keep the wrap from widening a caller's type or changing existing
answers:

1. **always-breaks**: when the block's body ends in a `break`, the plain spelling
   already answers the break value, so the call is left alone. This is what
   `test_valued_break_deep` needs: `deep(n)` is `[1,2,3].each { |x| break
   deep(n-1)+1 }` and the receiver arm must not appear in its type (measured
   PASS->BUILDFAIL without this gate: `Int64#+` rejects `Array(Int64) | Int64`).
2. **concrete type**: when the analyzer committed to a non-poly type for the
   call, the receiver arm would contradict it -- skip.
3. **rendered value**: the union of the break value and the receiver is only safe
   where it is merely printed (`p`/`puts`/`print`/`pp`/`inspect` argument). A
   typed use (`sum += once()`) keeps the plain spelling, whose break value is
   what the analyzer's type already describes.

The same hit-flag form is used by the `each_with_index` enum passthrough
(iteration 482), which had the same nil-vs-receiver problem in value position.

## Result

Manifest delta is exactly two programs, both re-checked in a targeted run:

```
test_valued_break_recv   REFUSED (DIFF after iteration 482) -> PASS
test_block_next_value_join   unchanged answer (PASS -> PASS)
```

`test_valued_break_deep` returns to PASS (it had been PASS at the baseline), and
`test_object_array_walk_param` keeps its iteration-482 BUILDFAIL exposure.
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD:
**PASS 1,427, DIFF 90 (2 fixable), BUILDFAIL 317, REFUSED 7,323**.

Known limit recorded: a break whose value the surrounding code needs in a TYPED
position still gets the plain spelling, so its no-break path answers nil where
Ruby answers the receiver. Closing that needs the analyzer to type the call as
the union it really is (or a receiver/break tag in the value model), not an
emitter-local trick.
