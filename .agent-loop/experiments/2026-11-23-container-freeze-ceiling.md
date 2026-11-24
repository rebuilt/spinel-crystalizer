# 2026-11-23 — iteration 33: `freeze`/`frozen?` on a CONTAINER receiver — measured ceiling, item is dead

Date: 2026-11-23 (iteration 33). HEAD at start: `7ef5c018c` (phase n65), clean.

## Hypothesis

The handoff's item: the 20-program `freeze`/`frozen?` bucket is the largest
remaining sole-obstacle class, and iteration 32's probe concluded "the emit arm
is missing" (`method 'freeze' is not available on this receiver` for `a =
[1].freeze`). Hypothesis: admitting the container TyKinds to the `obj`
predicate (and dropping the scan's `unchecked` veto) lands most of the bucket.

## Probe A — is the arm really missing?

`test/crystal_array_literal_freeze.rb` is the same shape and PASSes:

    $ cat test/crystal_array_literal_freeze.rb | head -5
    # spinel: int64
    a = [1, 2, 3].freeze
    puts a.frozen?
    ...
    $ grep array_literal_freeze test/crystal_corpus_baseline.txt
    test_crystal_array_literal_freeze PASS

So the model is complete: `cr_scan_container_freeze` (8754) +
`cr_container_freeze_ty` (8389) + `SpFrz` + the container `freeze` emit arm
(`cr_emit_call_special` 33301) + four mutation-check models
(`cr_frz_hash_mutator`, `cr_frz_index_store`, `cr_frz_static_array_mutator`,
`cr_frz_checked_mutator`). `test_issue_2018` (an `Array(String).freeze` +
`<<` + `FrozenError`) is also PASS. Iteration 32's conclusion was wrong: the
`cr_missing_method` refusal fires because the program sets
`g->cr_frz.unchecked`, not because the arm is absent.

## Probe B — what vetoes each program (FRZDBG instrumentation)

Instrumented the `frozen?`/`freeze` arm to print `what recv=... rt=<TyKind>
cty=<container kind>` and every veto site's method name, rebuilt, and ran the
20-program bucket. Every program's `rt` is a container kind (17 `TY_ARRAY`,
16 `TY_HASH`, 22 `TY_POLY_ARRAY`, 24 `TY_STR_INT_HASH`, 28/29/30 the poly
hashes) or `1` `TY_STRUCT` (`struct_block_constant_init`, which is additionally
excluded by `cr_inside_struct_new_block`):

| program | vetoes |
|---|---|
| array_concat_operand_order | 10 × `concat` (rt 19, 22) |
| array_concat_shared_operands | 4 × `concat` (rt 22) |
| array_freeze_literal_frozen | 1 × `flatten` |
| array_nested_flatten_bang | 1 × `flatten` |
| array_pattern_nested_flatten | 1 × `flatten` |
| begin_rescue_array_body | none (`has=0`) |
| cached_store_nilable_value | 2 × `[]=` (rt 20) |
| each_with_index_map_interp_handle | 1 × `<<` (rt 22) |
| enumerable_to_h_pattern_dup | 1 × `to_h` |
| hash_dup_recursive_poly_param | 1 × `frozen?` (its own read) |
| hash_flatten_compact_pattern | 1 × `flatten` |
| hash_pattern_merge_block_dup | 1 × `merge!` |
| hash_pattern_rassoc | 1 × `rassoc` |
| hash_rassoc_pattern | 1 × `rassoc` |
| hash_transform_values_pattern_dup | 1 × `transform_values` |
| merge_boxed_source_block_through_param | 1 × `merge!` (rt 30) |
| rbs_hash_return_box | 1 × `[]=` (rt 30) |
| rbs_rassoc_pattern_dup | 1 × `rassoc` |
| string_concat_multi_handle | none (`has=0`) |
| struct_block_constant_init | 1 × `values` + struct-block exclusion |

Two notes on the scan:
- `frozen?` itself sets `unchecked` ("a cloned container's bit is not
  tracked"). That is over-conservative: `SpFrz.freeze` stores into a `Set(UInt64)`
  keyed by `object_id`, so a `dup`/`clone` is a different object and correctly
  reads `false`. Relaxing it changes nothing in this bucket (each program is
  carried by its other veto).
- `begin_rescue_array_body` shows `has=0` for a real reason: all three of its
  freezes sit in EXPRESSION position — `r001 = (begin; a001 = [1].freeze; a001
  << 2; rescue FrozenError => e001; e001.class; end)` and
  `([1].freeze << 2 rescue $!.class)` — and `cr_scan_container_freeze` walks
  statement nodes, so a `freeze` inside an assignment's value or a modifier
  `rescue` body is never recorded. It over-refuses (no silent mutation gets
  through: the program stays REFUSED), and fixing the walk alone does not make
  this program pass (its `<<` on a `([1].freeze << 2)` chain is a separate
  shape).
- `string_concat_multi_handle` is not the container rung at all: it freezes a
  MUTABLE String (`d = +"d"; d.freeze; d.concat("e", "f")`) — the n58/n59
  String-mutability line. It lands in this survey bucket only because the
  histogram keys on the reason TEXT.

## Probe C — the ceiling, with every veto dropped

`unchecked`/`unchecked2` forcing + container kinds admitted to the `obj`
predicate (the maximum this item can buy), 20 programs, `crystal_corpus.sh`,
jobs 4:

    PASS 0   BUILDFAIL 5   DIFF 3   REFUSED 12      (baseline: 20 REFUSED)

The 3 DIFFs are the proof that a naive arm must not ship:

- `test_array_freeze_literal_frozen` — CRuby `can't modify frozen Array: [1,
  2]`, we print `can't modify frozen Array` (the `flatten!` model's text drops
  the inspect).
- `test_hash_pattern_merge_block_dup` — CRuby raises `RuntimeError: can't
  mutate on tag: :d`, we answer `d` (a Hash mutation the model does not see).
- `test_hash_pattern_rassoc` — CRuby raises `RuntimeError: can't mutate on tag:
  :r`, we print `["a", 1]` (a `replace` mutation the model does not see).

That is exactly the failure mode the goal forbids: not a refusal but a silent
wrong answer. The 5 BUILDFAILs are programs that now build and stop at their
unrelated next seam:

- `array_concat_operand_order`, `array_concat_shared_operands`:
  `expected argument #1 to 'Array(Int64 | String)#concat' to be
  Enumerable(T) or Indexable(T), not (Array(Int64) | T)` — the parked
  emitted-union member list (`d.each { |x| r.concat(x) }` with `d` a mixed
  literal).
- `cached_store_nilable_value`: `expected argument #2 to 'Array(Int64)#[]='
  to be Int64, not (Int64 | Nil)` — the parked nil-extension/nil-flow model.
- `each_with_index_map_interp_handle`: `undefined method '<<' for String`.
- `merge_boxed_source_block_through_param`: `expected block to return
  Array(Int64), not Int64` — the boxed-container model.

## Conclusion

The item as assigned is **dead**: 0 PASS for 5 exposures and 3 new DIFFs. The
bucket is not one rung; it is 20 programs whose sole *recorded* obstacle is a
container `freeze`, behind which each hides an unrelated defect (the union
member list, nil extension, the boxed-container model, an `inspect`-bearing
FrozenError text). The 12 that stay REFUSED are refused by the `unchecked`
veto, which the three DIFFs show is doing real work: it refuses a program whose
mutation sites the four models do not cover rather than emitting an unchecked
freeze.

## Probe D — why `flatten!` produced no FrozenError at all

    $ cat /tmp/exp/fztext.rb
    a = [1, 2]
    b = a.freeze
    begin; b.flatten!; rescue => e; puts e.class; puts e.message; end
    # CRuby:  FrozenError / can't modify frozen Array: [1, 2]

With the vetoes dropped, the emitted program is

    b = SpFrz.freeze(a)
    begin
      (b = b.flatten)          # <- the bang lowering: no check, no in-place write
    rescue e

`flatten!` is not in `cr_container_mutator_name`, so the scan neither covers it
nor vetoes it, and the emitter's generic bang lowering turns it into a
rebinding `b = b.flatten`: no `FrozenError` is raised at all. The same shape
covers any in-place Array/Hash method outside that name list (`flatten!` and
friends). It is currently masked because any program that actually exercises it
is refused — but the next rung that relaxes the veto would ship it as a silent
wrong answer.

## Cheapest unblock, in order

1. Make the scan's mutator list exhaustive over Ruby's in-place Array/Hash
   methods (`flatten!`, `map!`, `compact!`, `uniq!`, `sort!`, `rotate!`,
   `keep_if`, `delete_if`, `shift`, `pop`, `replace`, `store`, `delete`,
   `transform_values!`, ...) and set `unchecked` for a call of one on a
   container the four models do not check. That is honesty work: it turns
   today's silent bang-lowering into a named refusal, and it shrinks the bucket
   rather than growing it, so it needs a `.freeze`-subset run to prove no PASS
   is refused.
2. Answer the FrozenError message with the receiver's inspect at every check
   site (`can't modify frozen Array: [1, 2]`).
3. Only then relax the vetoes, and only for the programs whose mutation surface
   is fully modelled.

Nothing in this bucket is a freeze rung on its own; the freeze programs sit on
the union-member list, the nil-extension model, the boxed-container model, and
the bang-lowering of in-place methods.
