# 2026-11-02 — a parenthesised binding in value position (+3 PASS)

Iteration 489. Frontier probe started from STATE's top debt item (iteration
487's `String#dup` exposures) and re-measured the refusal frontier, because the
first item is a large rung.

## Why not the listed item (`String#gsub` with a `Regex | String` pattern)

Measured first, on the actual program and on a two-line probe:

    p "abcb".gsub(/b/).to_a

    Error: expected argument #1 to 'String#gsub' to be Hash(Char, _) or
           NamedTuple(T), not Regex

Ruby's blockless `gsub` answers an **Enumerator of the matches**, which the
backend does not model at all (Crystal's `gsub(pattern)` is the Hash/NamedTuple
form). Beside it the program needs the String-pattern block form (Crystal yields
a `Char`, Ruby the matched String), the arity errors
(`wrong number of arguments (given 3, expected 1..2)`), the bang forms and their
Enumerator, and only THEN the union-pattern dispatch STATE named. So the item as
written cannot produce a PASS on its own; it is a multi-rung program. Recorded
here and deferred rather than half-landed.

## Frontier re-measurement (repo tools, at HEAD `76bd3cceb`)

`crystal_buildfail_survey.sh` on run `20261102-063120`: 320 BUILDFAIL, all
clusters of size 2–3 (the `hh[k] = v` family is the largest and lives in the
UNCONDITIONAL `sp_hash_store_any` helper, so it needs a full-run validation —
parked). `crystal_obstacle_survey.sh`: 7,318 refused, 2,420 sole-obstacle; the
top `only` buckets are the parked representation rungs (the method-name long
tail 540, exception classes 175, class-body statements 158, poly ivars 149,
immutable-String `<<` 91, lambda/proc 82).

Two generic-node buckets were small enough to triage: `SplatNode` (21) is the
splat-into-fixed-arity-builtin model, and `LocalVariableWriteNode` (14) is an
ASSIGNMENT reaching an expression position the value-path gate excluded. The
gate (`cr_emit_expr`, `NK_LocalVariableWriteNode`) deliberately claims only a
call ARGUMENT or a parenthesised statement value; three shapes were measured:

| piece | result over the 14-program `LocalVariableWriteNode` subset |
|-------|------------------------------------------------------------|
| assignment CHAINS (`n1 = n2 = n3 = 0`) | 1 new DIFF (`test_cached_element_literal_eq` — its gap-store/out-of-range nil reads diverge, a nil-extension seam the refusal hid) |
| control predicates (`while (l = gets)`, `if (m = re.match(s))`) with a `!(x = v).nil?` truthiness spelling (probed: Crystal narrows `x` in the branch) | 1 PASS + 1 EXITDIFF + 2 new DIFFs (the `regexp` dialect's `^`/`$` line anchors) |
| **a parenthesised binding in an ARGUMENT or as a wider assignment's value** | **3 PASS, 0 DIFF, 0 EXITDIFF** |

The first two pieces create hidden divergences (forbidden) and were reverted;
only the third landed.

## Change

1. The local-write value gate accepts a parenthesised binding whose wrapper
   stands in an argument list (`s << (s = +"b")`) or as the value of a wider
   local/ivar/global assignment (`$g = (t = s)`) — Ruby's answer is the assigned
   value in every one of those positions.
2. `cr_scan_globals` (the pre-pass that decides a global's slot type) looks
   through that parenthesised binding, and knows a local read whose OWN single
   AST write is a mutable String (`cr_scan_local_spstr_value`) — the pre-pass
   runs before emission, so the tracking sets are still empty there. Without it
   `$g = (t = s)` kept a `String?` slot and the emitted setter rejected the
   `SpStr`.
3. `cr_scan_is_spstr` answers for a global read whose slot is the
   `String | SpStr` union, so a method that receives it is marked
   `String | SpStr` (the existing parameter-marking machinery) instead of a
   plain `String`.

## Result

Manifest delta is EXACTLY three programs, all REFUSED at the baseline, all
gains: `test_string_receiver_snapshot_copy`, `test_string_global_after_mutations`
and `test_string_global_identity_after_mutations` REFUSED→**PASS**. The
14-program subset reports 3 PASS, 11 still REFUSED, no BUILDFAIL, no DIFF. No
other program's emission changed at all (the manifest check lists only the three
NEW-EMIT rows).

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
exactly those three rows, DIFF inventory unchanged, ledger agree=107 refuse=19
diverge=2).

Expected at HEAD: **PASS 1,435**, DIFF **90**, BUILDFAIL **316**, REFUSED
**7,313**.

## Dead ends recorded

- Assignment CHAINS and control-predicate bindings: sound spellings, but each
  exposes a semantic gap behind the refusal (nil-extension element reads; the
  regexp `^`/`$` line-anchor dialect) and a new DIFF is not landable. They stay
  refused until those rungs land.
- A compound assignment in value position (`(n += 1)..3`) was implemented and
  measured: 0 PASS and 2 REFUSED→BUILDFAIL exposures (`test_case_array_range_arm`
  then needs the Range/`case` arm; `test_string_prepend_operand_order` needs
  multi-argument `SpStr#prepend`), so it was dropped rather than raising the
  BUILDFAIL count for nothing.
