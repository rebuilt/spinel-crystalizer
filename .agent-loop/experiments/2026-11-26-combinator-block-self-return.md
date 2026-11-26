# 2026-11-26 — iteration 95: the combinator block form answers its receiver

## Re-screen (turn start)

`awk '$1=="BUILDFAIL"{print $2}' .agent-loop/corpus/20261125-221854/results.txt |
sed 's/^test_/test\//; s/$/.rb/' > /tmp/subset.txt` (92 rows) →
`bash scripts/crystal_corpus.sh /tmp/subset.txt /tmp/screen 16` →
**86 BUILDFAIL / 6 PASS**, matching STATE's 86.
`bash scripts/crystal_buildfail_survey.sh /tmp/screen`: largest cluster is ONE
2-program pair (`Hash(…)#[]=` value kind — the parked mutable-String-identity
family); the other 84 are singletons.

## Candidates measured, and why each was left

* `test_struct_class_aref_arity_guard_scope` — first error `undefined method
  '[]' for S.class`. Hand-patched the emitted `.cr` with the Struct `[]`→`new`
  translation (nil-padded members) and the zero-argument `String#[]`
  `ArgumentError`; it BUILDS but dies on the program's FIRST line:
  `p(sp_poly_hash_index(str, 1_i64))` raises `undefined method '[]'` because
  `sp_poly_hash_index`'s String overload takes an `SpStr` KEY, not an Int, so a
  String receiver with an Integer index falls to the raising generic arm.
  Three independent seams (String/poly index, class-value `[]`, builtin arity) —
  not one rung. Left.
* `test_harness_batch_2453_2456` — `Time - <String | Time>`. Hand-patched a
  run-time `is_a?(Time)` dispatch: it BUILDS, and then fails at
  `sp_to_i_any` with `undefined method 'to_i' for an instance of Time::Span` —
  Crystal's `Time - Time` answers a `Time::Span`, so the union dispatch needs
  its own Float helper AND `sp_to_i_any` needs a `(Time | Float64)` arm,
  because Crystal resolves one overload for the whole union. Two rungs. Left.
* `test_poly_operator_param_held_classes` — `q + 1` with `q : (Int64 | String)`
  (a Hash-value index read, so not the mixed-literal arm iteration 922 added).
  Same union-operator shape, and the program repeats it for `Money | String`.
* `test_yield_receiver_builtin_array_hash_string_more_shared`,
  `test_combination_each_spread_value`, `test_hash_chunk_pair_params` — each is
  a *many-name* or *many-form* decisions program (15 method names; 10
  block-parameter spread shapes); the survey's single first error understates
  them by an order of magnitude. Left.

No live BUILDFAIL turned out to be one rung, so this turn takes the item the
handoff pre-authorises: the measured latent divergence in the combinator block
form.

## Hypothesis

Ruby's block-form combinatorial iterators (`combination`, `permutation`,
`repeated_combination`, `repeated_permutation`) answer the RECEIVER; the emitter
spells them `<recv>.combinations(n).each { }` and Crystal's `Iterator#each`
answers `Nil`, so any VALUE use prints `nil`. `repeated_permutation` on an array
receiver already carries the wrap (src/codegen_crystal.c 27035–27067, the
`__cr_rp%d` temp); the other three names fall through to the general arm at
42301–42337, which has none.

## Probe

```
$ cat /tmp/exp/comb/p2.rb
def all = [3, 1, 2].repeated_combination(1) { |q| q }
p all
$ ruby p2.rb
[[3], [1], [2]]
$ bin/spinel --target crystal p2.rb -S > p2.cr && crystal build --release -o p2.bin p2.cr
$ ./p2.bin
nil
```

Same for `combination`, `permutation` and the block form of `repeated_permutation`
reaching the 42301 arm (a POLY receiver).

## The change (exact diff, written before the edit)

`src/codegen_crystal.c`, the combinatorial arm (42304–42337).

OLD

```c
         !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0) &&
         !cr_any_method_named(g, name)) {
       cr_emit_recv(g, recv, b);
       if (comb0) {
```

NEW

```c
         !cr_user_method_ok(g, name, comp_ntype(g->c, recv), 0) &&
         !cr_any_method_named(g, name)) {
       /* Ruby's BLOCK form answers the RECEIVER while Crystal's `each` answers
          nil, so a value use binds the receiver once and answers it after the
          iteration -- the same `repeated_permutation` wrap the Array arm above
          uses. A block that can `break` keeps the plain spelling: Ruby answers
          the break value out of the call there (n121's rule). */
       int combw = block >= 0 && g->cur_ctx.value &&
                   !cr_node_has_kind(g->nt, block, NK_BreakNode, 0);
       char combt[48];
       if (combw) {
         snprintf(combt, sizeof combt, "__crcb%d", g->tmp_seq++);
         buf_printf(b, "(%s = ", combt);
         cr_emit_recv(g, recv, b);
         buf_printf(b, "; %s", combt);
       } else {
         cr_emit_recv(g, recv, b);
       }
       if (comb0) {
```

OLD

```c
       if (block >= 0) {
         buf_puts(b, ".each");
         cr_emit_block(b, g, block, 0, recv, name);
       }
       return 1;
     }
   }
   /* The class of a blockless combination/permutation: Ruby answers an
```

NEW

```c
       if (block >= 0) {
         buf_puts(b, ".each");
         cr_emit_block(b, g, block, 0, recv, name);
         if (combw) buf_printf(b, "; %s)", combt);
       }
       return 1;
     }
   }
   /* The class of a blockless combination/permutation: Ruby answers an
```

## Result

**LANDED (phase n122).** One measured refinement to the sketch above: the
`combw` gate needed `ty_is_array(comp_ntype(g->c, recv))` as well. Without it the
wrap fired on `test/combination_each_spread_value`'s `b = [[3, 1, 2], 1][0]`,
whose analyzer type is `(Array(Int64) | Int64)`; the wrap cannot make
`.combinations` resolve on that union, so it only renamed the error
(`undefined method 'combinations' for Int64 (compile-time type is (Array(Int64) |
Int64))`) — the build error the program already had. The landed condition:

```c
      int combw = block >= 0 && g->cur_ctx.value &&
                  ty_is_array(comp_ntype(g->c, recv)) &&
                  !cr_node_has_kind(g->nt, block, NK_BreakNode, 0);
```

* Probe: `combination` / `permutation` / `repeated_combination` with a block now
  print `[3, 1, 2]` three times, **byte-identical to CRuby** (before: `nil` ×3),
  with `p a.repeated_permutation(1) { |x| x }` agreeing too.
* Emission manifest delta: exactly **2 programs** —
  `test_combination_each_spread_value`, `test_tail_iter_receiver_more` (both put
  one of these calls in value position).
* Re-run of those two plus the 30 programs naming the four methods: 9 PASS /
  1 DIFF / 1 BUILDFAIL / 19 REFUSED, **0 PASS regressions**. The only move
  against the committed baseline is `test_tail_iter_receiver_more`
  **BUILDFAIL→DIFF**: its value-position lines now print real arrays and its
  last line (`c[c.size + 1] = 9` through a method-tail receiver) is the parked
  nil-extension gap store — CRuby `[3, 1, 2, nil, 9]`, we `[3, 1, 2]`. Its
  inventory row is OWED at the next adoption (the committed baseline still calls
  it BUILDFAIL, so `crystal_diff_inventory.sh` is clean at 33 rows today).
* `test_combination_each_spread_value` stays BUILDFAIL on the union receiver and
  the nine block-parameter spread shapes — the parked union-member rung.
* **No PASS credited.** The rung closes a latent divergence whose corpus members
  are all one parked seam away (phases 734 / 742 are the same shape). Gate
  **green**: refusal gate, manifest 2,423 emitted / 9,159, inventory 33 rows,
  difference ledger agree=132 refuse=17 diverge=0.
* HEAD therefore reads **2,302 PASS / DIFF 34 / EXITDIFF 2 / BUILDFAIL 85 /
  REFUSED 6,736** measured live (the committed baseline: 2,296 / 33 / 92).
* Process note: the working tree was restored to HEAD mid-turn (the recurring
  hazard) and both hunks had to be re-applied from this note before the
  measurement above — the note's role as the transcript worked as intended.
