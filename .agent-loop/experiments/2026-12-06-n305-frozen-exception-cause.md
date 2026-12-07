# n305 — `freeze` / `frozen?`: what the 27-program bucket really contains, and the frozen-exception rung that landed

Date: 2026-12-06. HEAD at start: `04124f6ee` (n304).

## Census

`SPINEL_CRYSTAL_WHYS=1` over all 9,159 programs, aggregated by FIRST obstacle
(`/tmp/exp/n305/sole19.tsv`, 2,112 sole-obstacle programs). The largest
single-name bucket is **27 programs** whose only refusal is
`method 'freeze'|'frozen?' is not available on this receiver`. Splitting those
27 by the receiver's analyzer kind (`/tmp/exp/n305/fz.txt`, `fr.txt`):

| receiver | n | shape |
|---|---|---|
| Array / Hash / Struct container | 10 | `x.freeze` then a mutation that must raise `FrozenError` |
| Exception (rescue var, `raise` operand) | 4 | `e.freeze` / `e.frozen?` / a raise that must not mutate |
| String / `String \| SpStr` | 13 | `frozen?` on a String or a mutable-String union, one `s << "t"` |

The container group needs the frozen-bit checks to land on every container
mutator (`<<`, `concat`, `store`, `delete`, `clear`, …) at once — a blanket
`SpFrz.check` wrap was already measured to cost PASSes, so it is not this turn's
item. The `String | SpStr` parameter group is unsound through the identity
registry: `SpFrz` keys a `Reference` by `object_id`, and Crystal's `String` is a
value type, so `s.frozen?` for equal contents is answered by the *other*
String's bit. That leaves the exception group.

## Why the exception group was refused at all

Iteration 916 built the frozen model (`SpFrz` identity registry, `freeze`/
`frozen?` call arms, mutation-site checks) but its arm is gated on
`ty_is_object(receiver)`, which names the program's own classes and the analyzer's
USER-object kinds; `TY_EXCEPTION` (18) is neither. So a builtin exception
instance — always a Crystal `Reference`, always reified, exactly like a user
object — had no frozen bit: `freeze` was a no-op, `frozen?` a hard `false`, and
both were refused by name.

## Experiment 1 (discarded): an identity forwarder for a user object

The turn opened with a different theory — that a user object passed *through* a
method (`def id(o); o; end; id(Box.new).freeze`) was invisible to the mutable-String-style
scans, and an identity-forwarding call returning its sole object parameter could
be resolved to the argument's class. A `cr_recv_is_obj_forward` predicate
(single-parameter callee, `cr_stmt_tail` body, `cr_read_names_local` on the
parameter, a distinct class per call site) was built and measured: **it fires on
0 of the 27 programs** — none of them routes its receiver through a forwarder.
Removed from the emitter; the code is in `/tmp/exp/n305/dead_cr_recv_is_obj_forward.txt`
and its effect on the emitted set was zero.

## Experiment 2: what CRuby actually does with a frozen exception

Probes in `/tmp/exp/n305/probes/` (each compared byte-for-byte against
`ruby` 4.0.9 and then against the built program):

```
crz5.rb  raise f, cause: "x"        f frozen, fresh   → TypeError "exception object expected"
         raise f                     f frozen, fresh   → f itself, frozen, no cause
crz6.rb  raise exc, cause: cc       f frozen, NEVER RAISED → itself, frozen, cause stays nil
         (exc had an implicit cause, then frozen)      → a COPY, unfrozen, cause "cc",
                                                        original keeps "pre"
         (exc had an explicit cause, then frozen)      → same: copy carries "cc"
crz7.rb  raise e (no cause kw)      frozen + already raised → a COPY, unfrozen, keeps "pre"
                                    frozen, fresh           → itself, no cause
crz3.rb  raise e, cause: nil        e unfrozen, no cause yet → cause nil
```

The discriminator is not "frozen ⇒ always copy": it is whether the object has
**already been raised** (observable as `sp_cause` being set, which the very first
raise stamps). Uniform rule adopted:

* a frozen exception that already carries a cause is re-raised as an **unfrozen
  copy** that keeps (or, with `cause:`, carries) that cause — the original keeps
  its own;
* a frozen exception that has never been raised is raised **as itself** and takes
  no implicit cause;
* `cause: <exc>` REPLACES, `cause: nil` **LEAVES** the cause (this is what
  `test/exception_explicit_cause_replaces` and `test/modifier_rescue_keeps_cause`
  measure; an earlier reading of mine — "`cause: nil` clears it", which the
  pre-existing `sp_raise_cause` implemented — is wrong and is a latent divergence
  for every program with `cause: nil`, frozen or not);
* the `cause:` type checks fire regardless of the frozen bit.

## What landed

* `src/codegen_crystal.c` call arm: `freeze` / `frozen?` with zero arguments on a
  `TY_EXCEPTION` receiver (no program method of the name, no block) emit
  `SpFrz.freeze(x)` / `SpFrz.frozen?(x)`; a nilable receiver takes the gated
  `sp_frz_rgn_opt` / `sp_frozen_rgn` pair, which answers Ruby's NilClass arm
  (`nil.freeze` is nil, `nil.frozen?` is true) before consulting the registry.
  The arm is gated on `g->has_freeze_call`, which is exactly the condition under
  which the registry is emitted, so it adds no new prelude to any other program.
* `sp_raise` / `sp_raise_cause` gained the frozen rule above (copy vs. itself) and
  the corrected `cause: nil` answer. Both are gated: a program without `freeze`
  emits the pre-existing spelling, so only the 12 programs that read `cause`
  AND can freeze re-emit.
* `uses_frz_opt_rgn` is the new flag for the nilable pair.

## Measurement

`bash scripts/crystal_corpus.sh` over the 698 programs that mention
`freeze`, `frozen?` or `cause`, HEAD binary (`bin/spinel.head`) against the new
one:

```
        PASS  DIFF  EXITDIFF  BUILDFAIL  REFUSED
HEAD     175     3         0         6       514
new      179     3         0         6       510
```

Transitions are exactly those four programs (514 − 510 = 4, 179 − 175 = 4), all
REFUSED→PASS, and each is
byte-identical to CRuby:
`test_exception_explicit_cause_replaces`, `test_exception_freeze`,
`test_frozen_exception_no_implicit_cause`, `test_modifier_rescue_keeps_cause`.
0 baselined PASSes lost, 0 new DIFFs, 0 new BUILDFAILs.

`scripts/crystal_emission_manifest.sh generate` changes exactly **16 rows**:
those four plus the twelve `sp_raise`/`sp_raise_cause` users
(`test_exception_cause`, `test_exception_cause_ensure_reraise`,
`test_exception_cause_safe_nav_message{,_override}`, `test_exception_circular_cause`,
`test_exception_reraise_not_own_cause`, `test_issue_2990`, `test_raise_boxed_cause`,
`test_raise_cause_nil_through_ensure`, `test_raise_cause_nullable_float`,
`test_ensure_keeps_string_raise_cause`, `test_exception_accessor_dispatch_same_name`),
all re-run through the corpus harness: eleven hold PASS,
`test_raise_boxed_cause` holds its BUILDFAIL.

Against the last measured full run (`20261206-085205`: 2,708 PASS / 38 DIFF /
2 EXITDIFF / 119 BUILDFAIL / 6,292 REFUSED), the four transitions are all
corpus programs, so HEAD's ledger reads **2,712 PASS / DIFF 38 / EXITDIFF 2 /
BUILDFAIL 119 / REFUSED 6,288** (emitted 2,870 → 2,874, refused 6,289 → 6,285). Two more programs the
census did not count — `test_raise_frozen_exception_stays_frozen` and
`test_raise_frozen_exception_with_cause` — are not in
`scripts/crystal_corpus_list.sh` (no such `test/` file at HEAD), so the
probes that pinned the frozen-raise semantics live in the experiment directory,
not the corpus.

## Residual, measured after the rung (24 of the 27 still refuse on freeze/frozen?)

Re-running the WHYS census over the 24 programs the rung did not take, each still
names exactly one `freeze`/`frozen?` site, in two distinct refusal arms:

* **`a Hash is not frozen at runtime`** — 3 programs:
  `merge_boxed_source_block_through_param`, `rbs_hash_return_box`,
  `struct_block_constant_init`. Crystal's `Hash` IS a `Reference`, so the
  identity registry is sound here (unlike a String): `SpFrz.freeze(h)` plus a
  check at the store/`delete`/`clear` sites is the whole rung, and it is the next
  item.
* **`Crystal's Object has no such method`** — the other 21:
  10 container freezes (`array_concat_operand_order`,
  `array_concat_shared_operands`, `array_frozen_delete_clear`,
  `begin_rescue_array_body`, `cached_store_nilable_value`,
  `each_with_index_map_interp_handle`, `obj_array_self_ref_walk`,
  `string_concat_multi_handle` + the 3 hash ones above counted separately) whose
  receiver is an Array or a user object, and 13 `frozen?` reads on a
  `TY_POLY`/union receiver (`boxed_encoding_symbol_name`,
  `boxed_matchdata_string`, `class_value_own_name_dispatch`,
  `dispatch_raise_arms_fallback_param`, `env_frozen_reads`,
  `env_pair_frozen_reads`, `file_string_consts_frozen`, `share_engine_const_arm`,
  `share_literal_answer_through_calls`, `share_literal_return_chain`,
  `share_poly_passthrough_literal`, `share_strings_fetch_block_key`,
  `string_arg_conformance`). The union/poly group is the parked emitted-union
  member list; `env_*` additionally reads `ENV`, whose frozen answer is static
  and belongs with it.
