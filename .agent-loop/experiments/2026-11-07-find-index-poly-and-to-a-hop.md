# find_index through a poly receiver, and the Hash to_a hop (1 REFUSED->PASS)

`test_find_index_miss_own_def` (a REFUSED->BUILDFAIL exposure at iteration 804)
defines `Box#find_index` but also calls the BUILTIN on arrays and a hash, and
passes arrays/hashes to `def go(o) = o.find_index(7)`.

## Experiments

Emitted and built: `undefined method 'find_index' for Array(Int64)` at the
`go` call, where `o` is poly. Hand-probing a `case` dispatch (Array -> `index`,
Hash -> pair map then `index`, else NoMethodError) built but the Hash pair
lookup `h.find_index([:a, 1])` answered nil: the Enumerable passthrough
(`analyze_desugar.c`, `enum_via_to_a_name`) lowers a Hash's `find_index` to
`h.to_a.find_index(obj)`, and Crystal's `Hash#to_a` yields {k, v} TUPLES, which
never equal Ruby's [k, v] Array. Probed that `h.map { |k, v| [k, v] }.index(obj)`
answers 0 for the matching pair.

## Change

- `cr_emit_call_special` emits `h.to_a` as
  `(h).map { |k, v| [k, v] }` when its PARENT call is `find_index` (the
  passthrough's hop); a general Hash#to_a change would move many programs.
- A one-argument `find_index` on a POLY/unknown receiver (no program method of
  the name) emits a single-evaluation `case` — Array -> `index`, Hash -> pair
  map then `index`, else Ruby's NoMethodError naming the runtime class.

## Measurement

Manifest delta is exactly one program: the target REFUSED->**PASS**,
byte-identical to CRuby (all fourteen lines, including the matching Hash pair
and the identity answer). No PASS regression, no new DIFF.
`bash scripts/crystal_agent_gate.sh`: green (inventory 32 rows; ledger
agree=108 refuse=19 diverge=2).

## Conclusion

One REFUSED->PASS (and the iteration-804 exposure closed).
HEAD: PASS **1,720** / DIFF 32 / BUILDFAIL **212** / REFUSED **7,193**.
