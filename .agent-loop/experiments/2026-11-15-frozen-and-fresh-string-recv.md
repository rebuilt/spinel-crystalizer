# 2026-11-15 — a frozen / fresh String receiver for `slice!` (item (b))

Target: `test/string_slice_bang_two_arg_nonvar_recv` (REFUSED, 3 sites).
CRuby 4.0.9 oracle answers:

```
can't modify frozen String: "abc"
can't modify frozen String: "abc"
"bc"
"ab"
```

## Probe 1 — when does `String#slice!` raise FrozenError?

`/tmp/nix-shell.arlqqm/opencode/exp/frzs/probe.rb`, run under
`# frozen_string_literal: true`:

| receiver / args | CRuby 4.0.9 |
| --- | --- |
| `"abc".slice!(1,2)`, `(9,2)`, `(-9,2)`, `(1,0)`, `(1,-1)`, `(3,2)` | `FrozenError: can't modify frozen String: "abc"` |
| 1-arg `(1)`, `(9)`; String arg hit/miss; Regexp hit/miss; Range hit/miss | same FrozenError |
| `(true ? "abc" : "def").slice!(1,2)` | same FrozenError (the taken branch's inspect) |
| `(+"abc").slice!(1,2)` | `"bc"` |
| `"x".dup.concat("abc").slice!(1,2)` | `"ab"` |

**Conclusion:** the mutability check runs BEFORE any index/length validation —
every argument kind and every out-of-range index answers the same
`FrozenError`, so a frozen-proof receiver needs no argument analysis at all.
A `dup`/`+` value is unfrozen and mutates normally.

## Probe 2 — which sites refuse today, and why

`SPINEL_CRYSTAL_WHYS=1` per-site: `"abc".slice!(1,2)`, the frozen ternary and
`"x".dup.concat("abc").slice!(1,2)` each give
`String#slice! on a receiver the mutable-String model does not carry`; the
`+"abc"` ternary already emits `sp_str_slice_bang2(SpStr.wrap("abc"), …)`.

## Probe 3 — the discriminating hand-patched build (the design answer)

Emitted a program that carries the `SpStr` + `sp_str_slice_bang*` prelude
(`(+"xabc").slice!(1, 2)`), then hand-patched the four target statements in:

```crystal
(begin; __spfz1 = "abc"; __spfz2 = 1_i64; __spfz3 = 2_i64;
 raise FrozenError.new("can't modify frozen String: #{__spfz1.inspect}"); end)
…
p sp_str_slice_bang2(SpStr.wrap("x".dup() + "abc"), 1_i64, 2_i64)
```

`crystal build` + run: byte-identical to CRuby's four lines.

**The trap this probe found:** the first patch spelled the receiver exactly as
the emitter does today, `"x".dup().concat("abc")`, and Crystal 1.21 answers

```
Error: undefined method 'concat' for String
```

i.e. the emitter's existing `concat`-on-an-immutable-String spelling is
un-buildable Crystal (a latent BUILDFAIL of the parked immutable-String model).
Because the value is FRESH nothing else holds, Ruby's `concat` there is the
VALUE `recv + arg`, which is spellable — that is the second piece.

## Design (two gates, both already-available oracles)

* `cr_str_frozen_static(g, recv, 0) == 1` already answers "definitely frozen"
  for a String literal the magic comment froze (the `fzl` flag Prism records),
  a single-write local, `freeze`, `-@`, `MatchData#string` and a bare call's
  proven tail — a superset of iteration 917's `cr_recv_is_frozen_string`, and
  used only by the new arm so its three existing users keep their gate. It has
  no conditional arm: `cr_recv_is_frozen_str_value` adds "every String branch
  of an if/ternary is proven frozen" (a missing `else` means nil → NoMethodError,
  so an `if` without an `ElseNode` is not claimed).
* `cr_str_value_is_fresh(g, id, 0)`: a String object no other name holds — a
  mutable String literal, `String.new`, `dup` (and `clone` only of a value not
  proven frozen, since `clone` copies the frozen bit), a conditional whose arms
  are all fresh, and a `concat` over a fresh value. NEVER a local: another name
  holds it. `comp_ntype == TY_STRING` on every node of the chain keeps the
  emitted spelling a Crystal String (never a `String | SpStr` union the
  `SpStr.wrap` overloads cannot take).
