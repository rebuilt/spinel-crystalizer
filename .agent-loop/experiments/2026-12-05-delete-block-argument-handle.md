# The delete-block argument keeps its mutable handle (2026-12-05, n281)

Item: `test/fallback_block_gets_the_missing_key`, the last BUILDFAIL singleton
whose only Crystal error is `undefined method '<<' for String` at

```ruby
names = %w[ann bob]
p names.delete("bob") { |n| n << "?" }
```

Ruby's `Array#delete(obj) { |x| }` calls the block only on a MISS and hands it
`obj` ITSELF, so a block that mutates its parameter mutates the argument object.
The emitted block parameter was Crystal's immutable `String`.

## Hypotheses

1. A copy-append inside the block (`sp_str_shovel`, answers a new String) makes
   the corpus program pass — but only because in that program `"bob"` IS present
   and the block never runs. The contract case (miss + mutation) would diverge.
2. Handing the block the shared mutable handle (`SpStr`) is Ruby's object, so a
   miss mutation is visible through the block's own value and through any other
   binding of the same object.

## Measurements

Hand-patched the emitted `.cr` for the target with a content-comparing helper
plus `SpStr.wrap("bob")` as the argument: **byte-identical to CRuby** (52 lines).

`/tmp/opencode/exp1/probe_b.rb` — the contract the handoff asked for (miss +
mutation visible, hit + mutator never runs, a non-mutator block keeps the plain
spelling), emitted with the landed arm and run against CRuby 4.0.9:

```
p s.delete("q") { |v| v << "?" }   -> "q?"    (miss: block gets the argument)
p s                                -> ["a"]
p u.delete("b") { |v| v.concat("c") } -> "bc" (miss, `concat`)
p t.delete("z") { |v| [v, v.upcase] }  -> ["z", "Z"] (no mutator -> plain path)
p g.delete("m") { |v| v.upcase! }      -> "m"  (HIT: block never runs)
p k.delete("y") { |v| v << "!" }       -> "y"; k -> ["x"]
```

Hypothesis 1 was rejected without testing further: it cannot answer `"q?"` for
the miss case, and it silently discards the mutation.

The helper's element comparison must be CONTENT, not `a[i] == obj`: with an
`SpStr` argument and a `String` element, Crystal's `String#==` answers false for
EVERY element, the found case becomes a miss, and `"bob"` prints as `"bob?"`.
The landed helper tests `e.is_a?(SpStr)` / `e.is_a?(String)` and compares the
`SpStr` (which defines `==` for both), so a non-String element simply misses, as
Ruby's `element == argument` does for `"q"` against an Integer.

`fzl` is NOT the frozen-literal pragma. Guarding the arm on
`nt_int(arg, "fzl")` turned the target's emission back into the plain spelling,
because Spinel freezes every literal as its own policy (the comment at the
`cr_node_file_freezes_lits` header says so). The per-file fact is
`cr_node_file_freezes_lits`; with it, a `# frozen_string_literal: true` file
keeps the plain spelling (`fz.rb`: CRuby raises `FrozenError`, the emitted
`SpStr` would have mutated — an honest BUILDFAIL instead):

```
$ ruby fz.rb            -> FrozenError
$ bin/spinel --target crystal fz.rb -S | grep sp_arr_delete
p((sp_arr_delete(a, "q") do |v|     <- untouched, so it stays a build error
```

## Landed form

`cr_delete_arg_keeps_handle(g, block, arg, recv)` gates the new `sp_arr_delete_s`
spelling on: a plain `NK_StringNode` argument whose FILE does not freeze
literals (the one argument shape nothing else can hold — a local or a call would
become a COPY and lose the mutation its caller sees), a block with exactly one
required parameter, EVERY call on that parameter a method the runtime `SpStr`
mutates through (`<<`, `concat`, `prepend`, `insert`, `clear`, `replace`, `[]=`,
`succ!`, the six bang readers, `sub!`, `gsub!` — so the body still type-checks
against the handle; `swapcase!`/`slice!`/`tr!` are excluded because `SpStr` has
no such method, and wrapping would only move the error), and an array whose
element type spells `String` or `SpStr`.

## Result

Target **BUILDFAIL->PASS**, byte-identical. Emission manifest delta is exactly
that one program (all 9,159 checked, twice: before and after the `fzl`
correction). 50-program subset (every `delete`-with-block program, the
`share_strings`/`handle_shape`/`hash_default_block_string_mutated` canaries and
the bsearch set): 12 PASS / 38 REFUSED, the only two moves versus the baseline
being this gain and n280's — 0 PASS regressions, 0 new DIFF. Ledger gains the
`delete_block_gets_argument` case: **agree=178**, refuse=18, diverge=0; gate
green. HEAD now expects **2,690 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 123 /
REFUSED 6,306**.

Residual (not this item): an `a = []` receiver keeps the plain spelling because
its element type is not provable (`cr_array_elem_type` answers nothing for an
empty literal), so a miss-with-mutation there stays a build error; and a local
or call argument that the block mutates stays a build error for the same
honest reason — the handle would be a copy.
