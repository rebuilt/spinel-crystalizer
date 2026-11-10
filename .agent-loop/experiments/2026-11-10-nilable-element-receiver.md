# 2026-11-10 — a nilable element receiver and a user `[]` tail

Item: M3, iteration 866. Frontier: the `Hash | Nil` family of the BUILDFAIL
survey (`test_nil_hash_param_boxed_as_nil`).

## Measured shape

```ruby
class Registry
  def initialize = @h = {}
  def [](k) = @h[k]          # Ruby answers nil for a missing key
end
box = [nil, { "k" => "v" }]
p box[1]["k"]                # element 1 is the hash: Ruby "v"
p a["content-type"]          # user []; Ruby nil on a miss
r[:a] ||= 1                  # ||= on a user [] whose tail is a Hash read
```

Three wrong spellings, all in the nil boundary:

1. `box[1]["k"]` emitted `box[1_i64]["k"]?`: the receiver `box[1]` is a POLY
   index read whose emitted Crystal type is `Hash | Nil`, and Crystal has no
   `[]?` on nil. Ruby raises NoMethodError on a nil receiver, so the receiver is
   now asserted (`.not_nil!`) when it is a POLY index read that is not boxed.
2. `def [](k) = @h[k]` emitted `@h[k]` (KeyError on a miss). A Hash read that is
   the tail of a USER `[]` method now takes the `[]?` form — Ruby's nil for a
   missing key. The rule is scoped to `[]`: widening any other method's return
   type changed its callers (a first, broader version regressed
   `test_arg_assigned_in_sequence`, `test_hash_one_class_values` and
   `test_index_or_write_user_recv`).
3. `r[:a] ||= 1` on a user `[]` then passed an `SpValue?` to the boxed `sp_or`,
   which only accepted `SpValue`. The unconditional prelude gains nullable
   overloads of `sp_or`/`sp_and` (nil takes the fallback / stays nil), the exact
   Ruby answer for `nil ||=` / `nil &&=`.

## Result

`test_nil_hash_param_boxed_as_nil` BUILDFAIL→**PASS** (all 14 lines), and
`test_index_or_write_user_recv` (the first version's regression) holds PASS
byte-identically.

The `sp_or`/`sp_and` overloads live in `src/crystal_runtime.h`, i.e. the
UNCONDITIONAL prelude: every one of the 2,003 emitted programs re-emits, so the
manifest delta is the whole emitted set and the next full corpus run must
re-baseline. A 42-program subset (the source-rule deltas plus the `||=` /
hash / index programs) reports the target as the only transition with no PASS
regression; the gate is green.

Counts at HEAD: PASS **1,784**, DIFF 32, EXITDIFF 2, BUILDFAIL **185**, REFUSED
**7,156** (9,159 programs).
