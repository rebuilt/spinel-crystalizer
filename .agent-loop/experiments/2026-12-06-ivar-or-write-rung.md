# 2026-12-06 — `@x ||= v` on a class instance variable (n302)

## Hypothesis

`@x ||= v` inside a class was refused (`InstanceVariableOrWriteNode` outside the
subset) although the emitted class already declares the slot nil-admitting and
Crystal's own `||=` has Ruby's semantics: read the slot, assign and answer the
value only when the read is falsy. If the only obstacle is the missing arm, one
arm in `cr_emit_expr_raw` (value position; the statement switch's `default:`
delegates to it) should turn the sole-obstacle programs green.

## Sizing the population

The shipped `scripts/crystal_obstacle_survey.sh` collapses a quoted name to
`'X'`, so it cannot size a node-kind bucket. `/tmp/opencode/n302/rawsurvey.sh`
aggregates the per-program `SPINEL_CRYSTAL_WHYS=1` logs without that collapse,
and a stricter variant counted programs whose refusal log holds **exactly one**
distinct why (`/tmp/opencode/n302/sole.sh`, run once per binary over the full
9,159-program list, ~20 s at 14 jobs):

| binary | sole obstacle = `InstanceVariableOrWriteNode` |
| --- | --- |
| `bin/spinel.head` (n301) | 7 |
| new | 5 (2 now emit) |

The seven: `float_ivar_unset_by_ctor_reads_nil`, `hash_or_write_getter_redirect`,
`issue_3210`, `issue_3219`, `ivar_conditional_nil`,
`share_self_call_past_plan_handle`, `yield_inline_arg_caller_context`.

## Probes

1. **Does Crystal narrow a nilable ivar through `||=`?** No — and not through any
   spelling that would let the emitter dodge the problem:

   | shape | Crystal after it |
   | --- | --- |
   | `@x ||= 1.5` then `@x += 1` | error, `nil` still in the type |
   | `@x = @x \|\| 1.5` | same |
   | `@x = 1.5 if @x.nil?` | same |
   | `t = @x.nil? ? 1.5 : @x; @x = t` | same |

   So `@sum ||= 1.5; @sum += x` has no compiling spelling short of a boxed slot
   plus Ruby truthiness. The emitter already spells a compound write to a
   **nilable Integer** slot nil-tolerantly (`sp_nilint_op`), which is why
   `@n ||= 10; @n += 1` (an Integer slot) compiles and must NOT be refused.

2. **Gate ordering matters.** Testing the node's analyzer type instead of the
   slot's declared kind reports POLY for `@seen ||= false` (the type joins the
   read's nil) and refuses the wrong programs. `cr_ivar_type(name)` is the slot.

3. **Refusal text.** The unclaimed path originally called
   `cr_kind_why(...)`, printing the bare node kind. Naming the reason costs no
   emission (the manifest is byte-identical before and after the refactor) and
   makes the next survey bucket readable:
   `test_issue_3210`, `test_issue_3219`, `test_share_self_call_past_plan_handle`
   → "an instance variable with a poly/unknown type …";
   `test_hash_or_write_getter_redirect` → the empty-container pin;
   `test_float_ivar_unset_by_ctor_reads_nil` → the compound write.

4. **A top-level `@x ||= v`** (`/tmp/opencode/n302/tl_orw.rb`) still refuses with
   the shared "a top-level instance variable: Crystal's main has no object to
   hold it", so the rung is class-ivars only.

## Result

`crystal_corpus.sh` over the seven candidates: **2 PASS / 5 REFUSED**, both PASS
byte-identical to CRuby 4.0.9, no BUILDFAIL. A 122-program `||=`-shaped subset
reports exactly those two transitions and nothing else — 0 PASS regressions, 0
new DIFF. Manifest delta is exactly the two newly emitted programs
(2,869 emitted / 6,290 refused).

**Trap for the next join:** `results.txt` and the baseline are `STATUS  name`, so
`sort results.txt` orders by STATUS. Keying a `join` on the raw line silently
returns an empty diff — an "all clear" that measured nothing. Sort on the name
column (`awk '{print $2" "$1}'`) instead.

## Follow-up

A POLY (boxed) slot cannot ride `||=` at all: `SpValue.new(false)` is a truthy
Crystal object where Ruby's `||=` re-assigns `false`. The three poly/unknown
refusals need the boxed-slot rung — Ruby truthiness (`sp_or`'s question) plus
`sp_box` on the value — which is n303's item.
