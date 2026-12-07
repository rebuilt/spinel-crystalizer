# n309 — `key?` with a variable key on the boxed-key Hash carrier

Date: 2026-12-07 (iteration 23). Item source: the re-survey the handoff named.

## Survey

`scripts/crystal_buildfail_survey.sh .agent-loop/corpus/20261206-052722` — the
newest run with `logs/` — reports **118 BUILDFAIL programs in 118 distinct
first-error clusters**: no cluster of size 2. BUILDFAIL is a pure singleton
tail, so no rung lives there.

`/tmp/opencode/obs-names3.sh`'s per-name histogram (kept in
`/tmp/opencode/obs-names/`, produced with `bin/spinel.head` per the STATE trap)
is keyed on the `^spinel: ` line, so it is the FIRST-obstacle histogram. Re-keyed
on the obstacle SET (one `awk` over the same logs: a program counts under a
reason only when that reason is the ONLY distinct `spinel-crystal-why:` line)
the real `only` column is much smaller: 2,109 programs have exactly one
obstacle, and the `method 'X' is not in the Crystal subset` bucket splits to
`proc 34, Complex 28, class 25, method 19, ffi_func 18, define_method 10,
hash 7, encoding 5, b 5` — all parked value-model rungs — while

    Hash#key? on a boxed value        12   (sole obstacle)
                                      124  (obstacle appears in the set)

is the largest bucket whose subject has a direct Ruby-semantics answer. Its 12
programs: `empty_hash_nonscalar_key`, `empty_hash_param_default`,
`hash_nil_key_caller_local` and nine `hash_nil_key_method_answer*` variants.

## What the refusal is

`src/codegen_crystal.c:46936` refuses `key?` on a receiver
`cr_node_is_spvalue()` reports, EXCEPT a receiver pinned to the boxed KEY hash
(`cr_recv_pin_kind == 2`, i.e. the local/ivar emits as `Hash(SpValue, SpValue)`)
with a LITERAL non-Float key, which takes the plain `key?`→`has_key?` rename.
So the refusal today covers (a) a genuinely boxed `SpValue` receiver, (b) a
VARIABLE key on the pinned carrier, (c) a Float key.

The comment says the variable-key shape was measured once as "1 PASS for 8
programs that crash where CRuby answers: the parked out-of-range index read".
That read has since landed (n597/n571/n606/n887), and the CURRENT logs say 12
programs carry this reason ALONE — the measurement is stale.

## Facts measured before writing the arm

1. A pinned carrier is a real Crystal `Hash(SpValue, SpValue)` and
   `has_key?` with a raw key compiles and answers through `SpValue`'s own
   `hash`/`==` — probed (`/tmp/opencode/i23/p2.cr`, byte-identical to CRuby for
   an Integer and a nil key).
2. **That protocol is Ruby's `==`, not Ruby's `eql?`**: hand-patching the same
   file to `h.has_key?(1.0)` over a hash storing key `1` prints `true` while
   CRuby answers `false` (`{1 => 1}.key?(1.0)`). So the variable-key arm must
   NOT be the plain rename — a variable key may hold a Float at run time and no
   static gate sees it.
3. `sp_eql(a, b)` (gated on `uses_eql`) already unwraps `SpValue`/`SpBox` and
   compares with Ruby's `eql?` including the numeric-class strictness, so it is
   exactly the key test Ruby uses. `sp_hash_key_eq` (the `fetch` family's
   helper) is the same rule for a TYPED hash; `sp_eql` is the boxed one, and it
   also content-compares Array/Hash keys — which `has_key?` does NOT (an `SpBox`
   compares by identity), so the scan is more faithful than the literal path,
   not less.

## The rung

Emit `sp_hash_key_p(<recv>, <key>)` — a gated, receiver-evaluating scan
`h.each_key { |hk| return true if sp_eql(hk, k) }` — for a `key?` call whose
receiver is the pinned boxed-key carrier (pin kind 2, or a parameter the
poly-hash mark annotates `Hash(SpValue, SpValue)`), no block, no safe-nav, and
no program method of the name. The helper also sets `uses_eql`, so `sp_eql` is
in the prelude it needs. A genuinely boxed `SpValue` receiver and a Float
LITERAL key keep their named refusals (the carrier's own storage is what
collapses `1` with `1.0`, recorded above the arm, not this arm's answer).

## Whole-corpus sole-obstacle census (rebuilt this turn; regenerable)

Two commands, run from the repo root with the HEAD binary at `bin/spinel.head`:

    scripts/crystal_corpus_list.sh > /tmp/opencode/obs-names/list.txt
    SPINEL_CRYSTAL_WHYS=1 xargs -P "$(nproc)" -I{} bash -c \
      'n=$(echo "$1" | tr "/" "_" | sed "s/\.rb$//")
       bin/spinel.head --target crystal "$1" -S >/dev/null 2>/tmp/opencode/obs-names/$n.log' \
      {} < /tmp/opencode/obs-names/list.txt

then keep a program under a reason only when that reason is the ONLY
`spinel-crystal-why:` line in its log (the `^spinel: ` line is only the FIRST
reason — iteration 481's correction). 2,109 of 6,281 refused programs have
exactly one obstacle:

| sole obstacle | programs | status |
| --- | --- | --- |
| `method 'X' is not in the Crystal subset` | 308 | splits by name, below |
| the exception class `X` has no Crystal equivalent to catch | 200 | parked (raise-site fidelity) |
| **an instance variable with a poly/unknown type** | **122** | **not parked — the next item** |
| a lambda/proc (`-> {}` / `lambda` / `proc`) | 83 | parked (Proc value model) |
| pattern matching (`case ... in ...`) | 81 | outside the subset |
| an integer that overflows 64 bits | 67 | parked (promotion) |
| String `<<` on an immutable String | 56 | parked (mutable-String model) |
| a yielding method beside a poly-receiver call | 43 | parked (union-member dispatch) |
| a keyword-argument hash in a positional position | 42 | parked |
| a multi-assign with a non-local target | 36 | parked (index-store lowering) |
| a side-effecting class/module body statement | 35 | parked (the two-phase emission landed one slice at n525; these are the rest) |
| `SplatNode` | 32 | mixed |
| the `method` sub-names | | proc 34, Complex 28, class 25, method 19, ffi_func 18, define_method 10, hash 7 (parked, n298), encoding 5, b 5 (no `Integer#b` in CRuby 4.0.9), eval 4, class_eval 4, system 3, pack 3, lazy 3, insert 3, equal? 3, caller 3, bsearch 3 (mined at n308), alias_method 3 |
| the catch bucket's classes | | NoMethodError 111, TypeError 55, NameError 23, RangeError 11 |

The poly/ivar bucket's first 40 programs: `an_value_dropped_logic`,
`an_value_dropped_rescue_mod`, `array_chained_push_widen`, `array_clone_poly`,
`array_concat_boxed_bulk`, `array_eq_to_ary_operand`,
`array_filled_by_callee_beside_user_shift`, `array_splice_widen`,
`array_sum_user_coerce`, `array_unshift_recv_root`, `attr_writer_beside_io`,
`bare_new_in_class_method_nil_int_arg`, `block_param_reassigned_other_class`,
`boxed_array_block_mutator_live`, `boxed_class_name_beside_instance_name`,
`boxed_num_array_cross_kind`, `boxed_reader_nil_arm_alias`,
`boxed_recv_class_set_binding`, `boxed_struct_aset_hash_box`,
`boxed_user_exception_accessors`, `box_unbox_local_assign_cond`,
`bundle_classd_05`, `bundle_classd_35`, `case_when_typed_eq_identity`,
`case_when_value_constant`, `class_new_arity`,
`class_object_dispatch_arg_once`, `class_value_chained_cmethod`,
`cls_fact_merge_into_receiver`, `cmethod_self_and_default`,
`coerce_operator_param`, `comparable_non_numeric_cmp_called`,
`data_with_poly_member_coerce`, `dead_call_binds_parameters`,
`dispatch_arm_fills_rest`, `dispatch_arm_rest_takes_argument`,
`dispatch_arm_roots_operands`, `enumerable_reopen_redefines_builtin`,
`exception_uncaught_own_message`, `flatten_splices_to_ary`.

## Result — DISPROVED, no source change landed

The arm was written exactly as described above (flag `uses_hash_key_p`, the
positive emission before the refusal, the gated `sp_hash_key_p` prelude helper)
and measured. `make -j bin/spinel` built clean; `bash scripts/crystal_corpus.sh
/tmp/opencode/keyq-files.txt /tmp/opencode/keyq-run 6` over the twelve targets:

    BUILDFAIL 8   DIFF 4   (of 12, all REFUSED at HEAD)  ->  0 PASS

So the bucket buys **zero PASS** and pays four NEW DIFFs (a program that builds
and prints a different answer is a worse state than an honest refusal) plus
eight BUILDFAILs. Per-program next seam, from the build logs:

- 6 of the 12: `expected argument #2 to 'first_seen' to be Int64, not
  (Int32 | Int64)` — the mixed array literal argument, where one element is the
  out-of-range index read;
- `test_hash_nil_key_caller_local`: `expected argument #1 to
  'Hash(SpValue, SpValue)#[]=' to be SpValue, not Int64` — the carrier store
  beside that same read;
- `test_empty_hash_param_default`: `expected argument #1 to 'sp_send_any' to be
  SpValue, not (Array(SpValue) | Array(St…)`;
- the four DIFFs crash at run time: three `Index out of bounds (IndexError)`
  (`b = [5, 6][ARGV.size + 7]` — Ruby answers nil, so the parked out-of-range
  read is STILL the blocker, the n597/n606/n887 rungs covered the ivar/gap
  forms, not a dynamic index on a literal), and `test_empty_hash_nonscalar_key`
  with `Missing hash key: [1, 2]`.

The stale measurement in the refusal's comment was right: this bucket is three
further rungs deep (the out-of-range literal read, the mixed-literal argument
type, the boxed carrier store), not one.

The arm was then narrowed to the shape that changes NO status — a LITERAL
non-Float key on the pinned carrier, which HEAD already emits as `has_key?` —
to check whether it closed a latent divergence worth landing on its own. It is
not: the emission delta is exactly two programs (`test_hash_empty_literal_alias_key`,
`test_issue_3028`), both a Symbol key, both still PASS, and the divergent key
kinds cannot reach it at all — a `Range`, `Array` or `Hash` literal key is
refused by `cr_node_is_literal` before the arm (`/tmp/opencode/i23/probe4.rb`,
`probe5.rb` refuse at HEAD and with the arm), and a Float key stays refused on
purpose because the carrier's own `[]=`/`[]` key with Ruby's `==`, so making
only `key?` strict would disagree with the storage the program already built.
Landing it would add a prelude helper and two manifest rows to close nothing.

Source and manifest reverted (`git checkout`), `bin/spinel` rebuilt from HEAD and
byte-identical to the `bin/spinel.head` snapshot. Recorded in
`.agent-loop/BLOCKERS.md`.
