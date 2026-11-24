# 2026-11-23 — iteration 30: the exception-catch bucket, measured three ways

## The item

Re-survey turned up one bucket larger than every non-parked item: the rescue
clause that names a Ruby exception class the emitter DECLARES but never raises.

```
189  the exception class 'X' has no Crystal equivalent to catch: the emitter
     builds that class at its own raise sites, but the exception a builtin
     operation raises is not Ruby's class at every site  (first obstacle: 271)
 22  the exception class 'X' has no Crystal equivalent: Crystal 1.21 defines only
     Exception, ArgumentError, IndexError, KeyError, RuntimeError, ...
```

169 programs have it as their SOLE obstacle (list:
`/tmp/opencode/it30-exc-sole.txt`, kept as the named target set). The split by
name (the survey collapses names to `'X'`, so this had to be rebuilt from the
per-program `SPINEL_CRYSTAL_WHYS` logs): NoMethodError 94, TypeError 46,
NameError 20, RangeError 9.

The root cause is real: `cr_exception_name` declares `class NoMethodError <
NameError`, `class TypeError < Exception`, `class RangeError < Exception` in the
prelude (the `rb_exc_*` flags), but every builtin raise site builds
`SpNamedError.new("NoMethodError", msg)` instead, so a clause that names the
declared class catches nothing. The code comment at `cr_exc_declared_class`
records iteration 964's measurement of the naive claim: 17 gains, 42 wrong
answers, refused.

## Hypothesis

Catch the CARRIER and filter by NAME: emit the clause as
`rescue e : SpNamedError` plus a run-time guard
`raise e unless sp_exc_is(e, "NoMethodError")`, where `sp_exc_is` reads
`sp_exc_name(e)` (Ruby's name) and knows Ruby's ancestry
(`NoMethodError < NameError`). Then the clause body runs for exactly the
exception Ruby's clause catches, and an unmatched exception propagates.

## Probes (Crystal 1.19.1, `/tmp/exp/excg/`)

* `p1.cr` — the guard works, but a guarded clause that is the FIRST clause of a
  multi-clause chain SWALLOWS the later ones: a raised `ArgumentError` escaped
  uncaught instead of reaching `rescue e : ArgumentError`. So the arm is limited
  to a chain with exactly one clause (`consequent < 0`).
* `p3.cr` — widening the caught union to the stand-in Crystal raises in Ruby's
  place works and the name test orders correctly:

  ```
  caught NilAssertionError NoMethodError: Nil assertion failed
  caught2 TypeError: bad
  Unhandled exception: out (SpNamedError)      # a RangeError the clause does not name
  ```

## The three variants, measured over the same 169 programs

All 169 are REFUSED at HEAD, so any non-REFUSED row is a step whose inventory
consequence the next adoption would pay.

| variant | emitted clause type | PASS | DIFF | BUILDFAIL | REFUSED |
|---|---|---|---|---|---|
| A | `SpNamedError` only | 10 | 49 | 105 | 5 |
| B | A + stand-ins, but the binary had not relinked | 10 | 49 | 105 | 5 |
| C | `SpNamedError` + the declared Ruby classes + the stand-ins | **23** | **36** | 105 | 5 |

Variant C is the honest best form:

```crystal
rescue e : SpNamedError | NoMethodError | NilAssertionError
  raise e unless sp_exc_is(e, "NoMethodError")
```

with `sp_exc_name` gated to render Crystal's stand-ins by Ruby's name
(`NilAssertionError` → `NoMethodError`, `TypeCastError` → `TypeError`) so
`e.class` agrees. The A→C jump came from a discovery: the emitter ALREADY raises
the declared class with Ruby's exact message at the nil-receiver site —

```crystal
def sp_nil_recv(v, name : String)
  raise NoMethodError.new("undefined method '#{name}' for nil") if v.nil?
  v.not_nil!
end
```

— so the union has to name that class too, not just the carrier. That alone took
the gain from 10 to 23 (`test_array_each_nil_receiver_raises` prints
`undefined method 'each' for nil`, byte-identical to CRuby).

Every one of the 23 gains: `array_each_nil_receiver_raises`,
`array_unresolved_inspect_no_segv`, `attr_write_boxed_dispatch`,
`bare_const_compact_class_path_raises`, `begin_rescue_as_expression`,
`begin_unknown_const_tail`, `call_on_method_nil_result_stmt`,
`const_get_class_name`, `dig_multi_step_typeerror`,
`interpolated_inspect_under_subclass_overrides`, `issue_3060`,
`kernel_reopen_private_by_name`, `nil_narrowing_nil_typed_write`,
`poly_string_transform_foreign_receiver_raises`, `print_chr_range`,
`raise_class_value`, `rbs_array_seed_box_violation`, `start_with_regexp_value`,
`unresolved_into_typed_hash_slot`, `value_leaves_begin`,
`value_of_call_on_undefined_constant`, `void_call_interpolated`,
`void_tail_same_name_elsewhere`.

## Why it still fails: the bucket is the RAISE model, not the CATCH model

Of the 36 DIFFs, 11 print nothing at all (the program dies with an uncaught
exception) and 25 print a wrong value. Reading the diffs, the causes are the two
halves of a model the emitter does not have, and neither is the rescue clause:

1. **no raise where Ruby raises.** `const_computed_deferred_early` prints `1`
   where Ruby prints `uninitialized constant A`: the computed `const_get` answers
   a value. `const_self_ref_raises_name_error` prints `direct: no raise`.
   `issue_3066` never raises `can't iterate from NilClass`.
2. **a raise where Ruby does not.** `boxed_struct_size` prints four
   `NoMethodError`s where Ruby prints `2 2 2 3`: the union/poly dispatch's
   else arm raises for a Struct member the dispatch cannot answer — the parked
   emitted-union MEMBER LIST item. `boxed_to_i_nomethod` raises
   `undefined method 'to_i' for an instance of Time` where Ruby answers `5` —
   the same parked dispatch gap. `class_eval_text_call_before_def_raises` prints
   `not reached` where Ruby names the missing method.

A gate cannot separate the two halves statically: the emitter would have to know
whether ITS raise at a given site is the exception Ruby raises there, which is
the property these programs exist to test. And a further 105 programs move
REFUSED→BUILDFAIL (their next obstacle is unrelated), so the run trades 169 honest
refusals for 23 PASSes, 36 wrong answers and 105 build errors.

## Result

REVERTED, source unchanged at `61d8d0580`. Recorded against the parked
`rescue-catch spelling` item in BLOCKERS.md with its unblock: the raise-side
model (every site where Ruby raises NoMethodError/TypeError/NameError raises it
with Ruby's message — `sp_nil_recv` is the pattern — and no site raises where
Ruby answers a value), plus the emitted-union member list for the spurious-raise
half. The three pieces of variant C that are independently useful (the
one-clause-only probe result, `sp_exc_is`'s ancestry test, and the fact that
`sp_nil_recv` already raises Ruby's class with Ruby's message) are recorded here
so the rung can be rebuilt in one pass once the raise model lands.

This is the SIXTH measurement of the same rung (BLOCKERS.md rows of 2026-11-12
×2, 2026-11-13, 2026-11-21, 2026-11-22 — the last already records the
stand-in-union form's +13 PASS and its 8 baselined-DIFF cost). Two facts to
carry forward:

- Of those eight named baselined DIFFs, only `test_hoisted_arg_keeps_nil` and
  `test_loop_bounded_index_read` are still DIFF at HEAD; the other six have since
  become PASS, so the true cost of the union spelling today is those two rows
  plus this bucket's 36. Both are the nil-extension / out-of-range ELEMENT READ
  (`x[i]` past the end answers nil), whose canary is
  `test_array_literal_range_past_end` (a PASS since iteration 597).
- The gate is not the problem: `bash scripts/crystal_agent_gate.sh` is green at
  HEAD after the revert (agree=131 refuse=17 diverge=0, manifest, inventory 27
  rows clean). The next turn should land the out-of-range element read, which
  removes the named unblock for this rung AND for the two nil-extension
  inventory rows; the frozen/frozen? container rung (20 sole-obstacle programs)
  is the alternate.
