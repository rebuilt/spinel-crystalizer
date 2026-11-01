# A stored blockless `select`/`reject` driven by `.with_index { }`

Date: 2026-11-01 (iteration 439; the emitter/desugar work landed in the
`checkpoint` commit `3a6e41265`, this note records the measurement and the
independent re-validation).

## Question

`test/stored_filter_enumerator_with_index.rb` stores a blockless stage call and
drives it later:

```ruby
h = { "a" => 1, "b" => 2, "c" => 3 }
e = h.select
p e.with_index { |kv, i| i.odd? }
p h.reject.with_index { |kv, i| i.zero? }
p h.send(:select).with_index { |kv, i| i.odd? }
a = [1, 2, 3, 4]
f = a.select
p f.with_index { |x, i| i.even? }
p a.reject.with_index(1) { |x, i| i == 2 }
```

CRuby answers:

```
{"b" => 2}
{"b" => 2, "c" => 3}
{"b" => 2}
[1, 3]
[1, 3, 4]
```

The emitted program was a BUILDFAIL: `h.select` / `a.select` with no block is
not a Crystal value (`Array#select` needs a block; a Hash has no `select`), so
the stage local could not be built. The desugar that lowers
`<walk>.with_index { }` into a counter-driven walk (`desugar_hash_iter_with_index`
in `src/analyze_desugar.c`) already existed for the direct (`h.select { }.with_index`)
and `to_a`/enum-hop forms, but it refused a receiver that is a LOCAL because it
only accepted a `CallNode` (and it treated an empty argument list as "has
arguments").

Note the desugar runs in the ANALYZER, so the change is shared with the C
backend and must not move the C corpus.

## Implementation (as landed in the checkpoint commit)

- `hwi_stored_value` resolves a receiver local that is written exactly once and
  read exactly once (at this node, name-wide counts) to the call it was bound
  from, through `ParenthesesNode`; anything else keeps the old path.
- The disqualifier is now "a non-empty argument list" rather than "any argument
  node", so `h.select` and the textual `h.send(:select)` rewrite (`h.select()`)
  both qualify.
- A STORED `select`/`filter`/`reject` over an Array/poly receiver joins the
  `single` (one-block-call-per-element) set; a direct one stays with the typed
  emitter at the call site.
- The stored local's initializer is dead after the rewrite (the value is a copy
  of the walk), so the write node's value becomes `NilNode`, which keeps the
  blockless stage from being emitted (and from running the receiver twice).
- `each` over a stored stage stays out (`if (!transform || recv_stored) continue`).

## Measurement

Cheapest discriminating program, as recorded by the checkpoint:

```sh
bin/spinel --target crystal test/stored_filter_enumerator_with_index.rb -S > p.cr
crystal build --release -o p.bin p.cr
ruby test/stored_filter_enumerator_with_index.rb > ref.out; ./p.bin > got.out
diff -u ref.out got.out
```

Result: byte-identical. The emitted body is the inline counter walk:

```crystal
h = { "a" => 1_i64, "b" => 2_i64, "c" => 3_i64 }
e = nil
p((_spwc18 = 0_i64
h.select() do |_spwk18, _spwv18|
  kv__bp20 = [_spwk18, _spwv18]
  i__bp20 = _spwc18
  _spwc18 = _spwc18 + 1_i64
  i__bp20.odd?()
end
).itself())
```

Independent re-validation at this HEAD (not trusting the checkpoint message):

```sh
grep -rlE '\.with_index' --include='*.rb' test | grep -v '\.expected' \
  | comm -12 - <(sort .agent-loop/corpus/20261101-050157/list.txt) > /tmp/wi2.txt   # 109 programs
bash scripts/crystal_corpus.sh /tmp/wi2.txt /tmp/opencode/subset-wi2 4
```

Every one of the 109 top-level `with_index` programs (the whole blast radius of
this desugar) was re-run: **exactly one status transition**,
`test_stored_filter_enumerator_with_index` BUILDFAIL→PASS, **0 PASS
regressions, 0 other moves**. `bash scripts/crystal_agent_gate.sh` is green
(build, refusal gate, manifest check, 105/105 inventory, difference ledger
agree=107 refuse=19 diverge=2). The emission manifest delta is exactly that one
row (its hash changed; it was already emitted). `make test` validates the shared
analyzer change against the C corpus.

## Conclusion

Landed. Expected at HEAD: **PASS 1,381**, BUILDFAIL 321, REFUSED 7,347 (the
next full run records it and the baseline is re-baselined there). The next
frontier items are the `Range#sort_by` enumerator and the remaining
concat element-type programs; the poly-hash store model stays parked in
`BLOCKERS.md` (boxed-hash model).
