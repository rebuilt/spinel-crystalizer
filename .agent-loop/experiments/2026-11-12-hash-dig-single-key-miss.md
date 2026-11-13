# `Hash#dig` single key: Ruby answers nil on a miss, Crystal raises KeyError

Item: `test_dup_untyped_index_write_shape` was assigned (the `undefined method
'[]' for Int64` cluster). It was measured and PARKED (see below); the turn then
worked the next singleton, `test_hash_dig`.

## Part 1 — the assigned item is the boxed-container model

Hypothesis (from the handoff): the rung is Ruby's `Integer#[]` bit protocol.

Commands:

```sh
bin/spinel --target crystal test/dup_untyped_index_write_shape.rb -S > /tmp/e.cr
crystal build --release -o prog.bin prog.cr
# hand patch: copy = node.dup  (the emitter spells copy = SpStr.new((node).to_s))
crystal build --release -o prog2.bin prog2.cr
```

Result:

- HEAD emits `copy = SpStr.new((node).to_s)` for `copy = node.dup` (both methods),
  i.e. the `dup`-to-SpStr arm claims a POLY parameter because `[]=` counts as
  String-mutation evidence in `cr_local_mutated_string`.
- With that misdetection hand-patched to `copy = node.dup`, the FIRST call site
  (`build([], 0)` whose empty literal is the boxed `Array(SpValue)`) fails at

  ```
  Error: expected argument #2 to 'Array(SpValue)#[]=' to be SpValue, not (Int64 | SpValue)
  ```

  before any `[]`-for-Int64 error is reached.

Conclusion: `Integer#[]`/`Integer#[]=` alone cannot compile this program. Ruby's
`copy[0] = v` on a poly receiver widens the container in place, which Crystal's
typed containers cannot do; the program needs the boxed-CONTAINER value model
(`copy` is either a boxed Array carrier or a boxed Hash carrier depending on the
runtime source, and the store boxes into it). Parked in BLOCKERS.md with a
hand-patch-sized unblock.

## Part 2 — `test_hash_dig` (landed)

Hypothesis: Crystal's `Hash#dig` is not Ruby's `Hash#dig` in two ways — it takes
only the receiver's own key kind at compile time, and it RAISES `KeyError` on a
miss where Ruby answers nil. The emitter routes an Array/poly receiver's dig
through the Ruby-faithful `sp_dig`, but a Hash receiver with one argument keeps
Crystal's native call.

Commands:

```sh
bin/spinel --target crystal test/hash_dig.rb -S > hash_dig.cr
crystal build --no-codegen hash_dig.cr
#   Error: expected argument #1 to 'Hash(Symbol, Int64)#dig' to be Symbol, not String
python3: replace every `X.dig(...)` in the emitted file by `sp_dig(X, ...)`
crystal build -o hd3.bin hd3.cr && ./hd3.bin | diff -u test/hash_dig.rb.expected -
#   IDENTICAL (rc 0)
```

Result: with every Hash `dig` through `sp_dig` the program is byte-identical to
CRuby. Along the way the patch also fixed `miss.dig(:nope)`, which raised
`KeyError` under the native spelling (`{ a: { b: 1 } }.dig(:nope)` must answer
nil).

Conclusion: route a plain (non-boxed) Hash receiver's single-key `dig` through
`sp_dig` as well; the `sp_hash_dig_at` arm for a mismatched key kind keeps its
path. Residual risk measured next: `sp_dig` answers `V?`, so a program that uses
`h.dig(k)` in a non-nilable position may now fail to build — measured over every
`.dig` program below.
