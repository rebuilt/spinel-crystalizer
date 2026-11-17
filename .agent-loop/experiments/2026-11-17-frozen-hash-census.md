# 2026-11-17 — The Hash half of the frozen-container census (measured, no source change)

## Hypothesis

Item (n3b) claimed the bucket
`Crystal has no freeze; a Hash is not frozen at runtime` (handed over as
10 first / 4 sole) was the last sizeable coherent rung of the frozen census,
and that its four sole programs were PASS candidates reachable by one of

(a) narrowing `cr_scan_container_freeze` from its one PROGRAM-WIDE `unchecked`
    flag to a per-RECEIVER proof, or
(b) two smaller pieces (`frozen?` answered for a literal whose only write is
    `<hash literal>.freeze`, and a `merge!` arm taking a block/impure operand
    in Ruby's order).

## Measurements

### 1. The bucket today, per program (instrumented `cr_scan_container_freeze`)

The scan's vetoes were printed per node (`SPINEL_CRYSTAL_FRZDBG`, a temporary
env-gated `fprintf`, reverted). The receiver type is the analyzer's `ty_name`.

| program | freeze receiver | vetoes that fired |
|---|---|---|
| `test_hash_dup_recursive_poly_param` | `str_int_hash` (local `f`) | a `frozen?` read on a `poly` receiver (`cl(f).frozen?`); the three `[]=` are on `poly` receivers and are skipped by the scan |
| `test_merge_boxed_source_block_through_param` | `poly_poly_hash` (literal) | `merge!` on a `poly_poly_hash` receiver WITH A BLOCK (the scan skips the `poly`-typed `obj.merge!` calls entirely) |
| `test_rbs_hash_return_box` | `str_poly_hash` (constant `CONF`) | `BOXED_KEYS[...] = "boxed"` — a `[]=` on an unrelated `poly_poly_hash` constant |
| `test_struct_block_constant_init` | `sym_poly_hash` (Struct-block constant) | a SYNTHESISED `<<` on an `int_array` (node id >= `nt->orig_lo`), i.e. a compiler-internal temp, not the user's hash |

So the handoff's "10 first" is now 3 first-obstacle programs over the 360
`grep -l freeze test/*.rb` programs (iteration 5's Regexp row and the Array
rungs took the rest), and the four sole programs are still the only ones whose
ONLY why is the Hash freeze.

### 2. What the four sole programs do once the freeze emits

Each was emitted with the relevant veto disabled (one experiment at a time) and
built:

| program | after the freeze emits | verdict |
|---|---|---|
| `test_hash_dup_recursive_poly_param` | DOES NOT BUILD: `d[:y] = 9` is emitted against an `SpStr` receiver (`SpStr#[]=` takes Int/Range/Regex/String, not Symbol) — the boxed `arg.dup` is typed as a mutable String, the immutable/mutable String model, not freeze | not a gain |
| `test_merge_boxed_source_block_through_param` | DOES NOT BUILD even with the `.freeze` removed from the source: Crystal's `Hash#merge!` block must answer the receiver's value kind (`expected block to return Int64, not Array(Int64)`) — the boxed `sp_hash_merge_any` family, a separate rung | not a gain |
| `test_rbs_hash_return_box` | next why is `a lambda/proc (-> {} / lambda / proc)` (the parked lambda/proc rung, 84 programs) | still REFUSED |
| `test_struct_block_constant_init` | builds and prints `4 / true / false / 32`, but CRuby 4.0.9 raises `NameError: uninitialized constant Line::FLAGS` (exit 1) — the program has no `.expected` and its oracle is the NameError, so the program is a DIVERGENCE candidate, not a PASS | not a gain |

Conclusion: **no PASS is reachable from the container-freeze work alone.** Each
of the four sole programs lands on a different, already-parked representation
seam.

### 3. The wider family (36 programs whose why names the Hash freeze)

Counted per program (`grep -c spinel-crystal-why` over `SPINEL_CRYSTAL_WHYS=1`
logs of all 360 programs that mention `freeze`):

```
1  test_hash_dup_recursive_poly_param          <- the four sole programs
1  test_merge_boxed_source_block_through_param
1  test_rbs_hash_return_box
1  test_struct_block_constant_init
2  test_class_body_constant_bare_new           freeze + `.class` (class-value model)
2  test_hash_merge_bang_boxed_argument         freeze + TypeError catch (parked mapping)
2  test_issue_3119                             freeze + freeze  (see §4)
2  test_merge_boxed_source_block_order_to_hash freeze + poly ivar (164)
2  test_poly_poly_hash_rehash_hook             freeze + widened hash store (boxed container)
3  test_hash_filter_bang_return               freeze + Hash#reject! not in the subset
3  test_hash_merge_variants                   freeze + `__enum_flat_map__0`
3  test_poly_length_dynamic_class             freeze + union `length`
4  test_class_new_default_frozen_empty_hash_const  freeze + container `frozen?`
...
```

Every single program is a `freeze` plus a different parked seam. The bucket is a
long tail wearing one label, which is why the `first` count looked like a rung.

### 4. The one coherent sub-rung it does name

`test/issue_3119.rb` (the only program in the family whose whys are the Hash
freeze twice and nothing else) needs three pieces together:

```
1  r = (begin; h = {a: 1}.freeze; h[:b] = 2; rescue FrozenError => e; e.receiver; end)   # => {a: 1}
3  h2 = { "k" => 1 }.freeze
4  r2 = begin; h2.delete("k"); rescue FrozenError => e; e.receiver.equal?(h2); end       # => true
7  s = S.new(1).freeze
8  r3 = begin; s.a = 2; rescue FrozenError => e; e.receiver.equal?(s); end               # => true
```

- **(i) a plain `[]=` frozen check.** The scan vetoes every `[]=`, and the
  emitter's `[]=` arm (`cr_emit_call_special`, "index write") has no
  `SpFrz.check`; the check would have to run after the key and value are
  evaluated (Ruby's order), so only effect-free operands could be claimed.
- **(ii) `FrozenError#receiver`.** Every frozen raise is
  `FrozenError.new("can't modify frozen …")` and the emitted `class FrozenError`
  has no `receiver` at all — measured on a minimal program: emission succeeds
  and Crystal fails with `undefined method 'receiver' for FrozenError`, i.e.
  today that shape is a BUILDFAIL, not a refusal. Answering it needs the raised
  object recorded at EVERY raise site (`SpFrz.check`, the statically frozen
  Array raise, `sp_str_shovel_frz`, the user writers), which is a gated runtime
  field plus the accessor.
- **(iii)** the Struct-member frozen write (`s.a = 2`) — already modelled by
  iteration 916's `SpFrz.check(self)` in generated writers.

That is a multi-piece rung, not a one-turn item, and (ii) alone moves no corpus
program (all 14 programs that both freeze and read `.receiver` are REFUSED
earlier for other reasons).

## Command summary

```sh
# the per-program veto census (instrumented scan, env-gated, reverted)
SPINEL_CRYSTAL_FRZDBG=1 bin/spinel --target crystal test/<prog>.rb -S

# the bucket over every program that mentions freeze
grep -l freeze test/*.rb | xargs -P16 -I{} bash -c 'SPINEL_CRYSTAL_WHYS=1 \
  bin/spinel --target crystal {} -S >/dev/null 2>log/$(basename {}).log'

# each sole program with one veto disabled, then
crystal build --release -o prog.bin prog.cr && ./prog.bin
```

## Conclusion

The experiment DISPROVES the plan: the Hash-freeze bucket has no PASS in it.
The four sole programs are four distinct parked seams (mutable-String index
store, boxed `merge!` block value kind, lambda/proc, an oracle `NameError`), and
the wider family is `freeze` + one parked rung each. No source change was
landed; the measurement-only patch that disabled the `[]=` veto was reverted
(it would let a store mutate a frozen container silently).

The only coherent sub-rung the bucket names is the three-piece
**frozen-container store + `FrozenError#receiver`** rung (§4), whose target is
`test/issue_3119` and whose pieces are recorded in `BLOCKERS.md` so the frontier
does not re-derive them.
