# 2026-12-03 — the lazy parameter-source rung, and a block call as an `&&`/`||` operand

## Item as handed off

"A lazy chain whose SOURCE is a PARAMETER (`test/lazy_boxed_source.rb`, 11
`lazy` whys on one unknown receiver)": a runtime source materializer for a
parameter whose call sites disagree, evaluated once per chain.

## Measurements (at HEAD f249910b2 / 2,573 PASS)

### 1. Which parameter shapes already work

```
def f(o) = o.lazy.map { |x| x * 2 }.first(2)
p f([1,2,3])      # rc 0 — an Array-typed parameter is already a source
p f(1..3)         # rc 0 — a finite Range-typed parameter is already a source
p f(1..)          # rc 0 — an endless Range-typed parameter is already a source
p f({a: 1})       # rc 1 — Hash-typed: the analyzer wraps the receiver in to_a
p f([4,5,6].each) # rc 1 — Enumerator-typed
```

So the rung only helps a parameter whose call sites DISAGREE (the analyzer
collapses it to poly). Those are the 11 whys of `test/lazy_boxed_source.rb`.

### 2. Why that program cannot become a PASS with this rung

`SPINEL_CRYSTAL_WHYS=1 ... test/lazy_boxed_source.rb -S`, at HEAD and after a
parameter-source prototype, reports the same 17 whys, of which only 11 are
`lazy`. The other six are independent, larger seams:

- `Enumerator.new { |y| ... }` (the constant `Enumerator`, line 3);
- `LocalVariableOperatorWriteNode` (`y << (i += 1)`);
- `a side-effecting statement in a class/module body` (`class LazyCol`'s
  `include Enumerable`);
- `a yielding method ... on a poly (union) receiver` (the `LazyCol#each`
  against `lazy_two`'s poly parameter);
- two `NoMethodError` rescue clauses (the measured exception-catch rung,
  parked since iteration 964).

Fixing the parameter source alone leaves the program REFUSED at its first
remaining obstacle, so there is no corpus gain to be had from the whole rung
as specified. No source change was kept.

### 3. The three lazy neighbours, each measured end to end

| probe | emission | built program |
|---|---|---|
| a Hash `to_a`-wrapped source accepted (`{a:1}.lazy.map { |k,v| v }.to_a`) | emits, matches CRuby | `array_lazy_each_block` then crashes on `c[4] = 9` (Ruby pads with nil; the nil-extension rung) |
| blockless `with_index(10)` on an endless lazy chain | `(1..).each.with_index(10).first(2).to_a`, matches CRuby | `range_blockless_enumerators` stops at a pre-existing `Range#each_entry` BUILDFAIL |
| a safe-navigation link in the chain (`v&.lazy&.map&.first`) | emits, matches CRuby | `safe_nav_tap_then_nil` stops on `v&.then { } || 0` and then on the `then` nil guard |

Each turns a REFUSED program into a BUILDFAIL/DIFF at an unrelated seam, so all
three were reverted (no PASS, and a REFUSED->DIFF is not allowed).

## The landed change

While sizing the third probe the failing Crystal was:

```
p((sp_then(v)  do |_1|
  _1 * 2_i64
end || 0_i64))
```

Crystal cannot parse a binary operator directly after a `do ... end` block's
`end` inside the same parentheses; `(f(x) do ... end) || y` is the valid
spelling. The emitter always spells a user block with `do ... end`, so ANY
Ruby `x.any? { } && y` / `x.bsearch { } || z` operand was a Crystal syntax
error.

`cr_operand_is_block_call` / `cr_emit_operand_p` parenthesize an operand of
`&&`/`||` when it is a CallNode carrying a block. The added parentheses cannot
change a value; they only make the block call a single primary expression.

Measured over every corpus program whose source has `} ||` / `} &&`:
`while_hoist_skips_block` BUILDFAIL -> **PASS** (byte-identical to CRuby); the
other eight are REFUSED/… for independent reasons and unchanged. The emission
manifest names exactly `test_while_hoist_skips_block` (2,728 -> 2,729 emitted
programs).

**+1 PASS, 0 PASS regressions, 0 new DIFF.**

## Parked

`test/lazy_boxed_source.rb` stays refused: it needs the exception-catch rung,
the class-body `include` rung and `Enumerator` as a value before the parameter
source matters. `test/lazy_source_once.rb` (18 whys) and
`test/array_lazy_each_block.rb` (nil-extension) each need a different rung.
