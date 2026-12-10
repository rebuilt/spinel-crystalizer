# Loop state

claim: pass=2732 diff=38 exitdiff=2 buildfail=129 refused=6258 measured=20261210-113031

## NEXT

**HEAD (driver iteration 2 ADOPTION of run `20261210-113031`; HEAD is n318, verdict-neutral)
— MEASURED AND ADOPTED: 2,732 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 129 /
REFUSED 6,258.** n317 is verdict-neutral but rewrote the whole manifest: it
names Ruby's error where the backend already had Ruby's text — the 18 sites that raise
`undefined method 'x' for y` (14 in `src/crystal_runtime.h` — `sp_box_get`/`sp_box_set`/
`sp_box_arity`/`sp_box_send` + its generated arities/`sp_box_respond_to`/the `super` and
call-value fallbacks — plus 4 in the emitter) raise `NoMethodError` instead of
`ArgumentError`, and the prelude declares `class NameError < Exception` +
`class NoMethodError < NameError` once (Crystal has no `StandardError`; the three piecemeal
declaration sites defer to it; a program class of either name wins). Because the runtime
block is in every program, **all 2,901 emitted programs re-emit** — the manifest diff is
2,901 rows rewritten and **none added or removed**, i.e. 0 verdicts move — and that is
exactly what the driver's two runs at `05bf8b50c` report: the FULL run `20261209-035254`
(kind=full, dirty=0) and the adopted delta `20261210-113031` agree on **all 9,159
verdicts**, so the rewritten manifest is re-measured end to end and the weekly backstop
is current.
Measured with a HEAD build beside it (`/tmp/opencode/n317`): the 95 baselined PASS programs
that rescue `ArgumentError|NoMethodError|NameError|StandardError|Exception` → **95 PASS**;
14 `poly_dispatch`/`dynamic_send`/`boxed_send` PASSes + 11 canaries → **25 PASS**; the 111
programs that would gain from opening the rescue clause → **0 emit** (the claim is still
refused; its measurement is the NEXT ITEM's sibling and BLOCKERS 2026-12-09). Phase n317.
ADOPTED (driver iteration 2): `test/crystal_corpus_baseline.txt` now carries the loop-owned
delta run `20261210-113031` (`kind=delta`, `head=05bf8b50c` = HEAD, `dirty=1` — the
rewritten baseline itself, no source path — Crystal 1.19.1 / CRuby 4.0.9, 9,159 programs).
It was rewritten in place, same keys, same order, statuses straight from `results.txt`,
and verified BEFORE writing (both files' key columns identical at 9,159 rows;
`git diff --numstat` exactly 6/6). Those six rows are exactly the steps that landed after
run `20261207-023402` (2,727 PASS): **5 PASS gains** — n312 `test_system_as_block_tail` +
`test_tail_system_p_value` and n314 `test_issue_2892` + `test_issue_3165` REFUSED→PASS,
n313 `test_raise_boxed_cause` BUILDFAIL→PASS — and n312's one recorded REFUSED→BUILDFAIL
exposure `test_system_splat_kernel_receiver` (`Process.wait`, measured worth 0 PASS).
**0 PASS regressions**, 0 new DIFF, so the inventory stays clean at 38 rows (0 fixable,
31 structural, 7 environmental). Manifest 2,901 emitted / 6,258 refused;
2,732 + 38 + 2 + 129 = 2,901 ✓ (n312 moved three programs from refused to emitted; n313
moved 23 hashes inside the emitted set; n314 moved two refused programs in; n315 and n317
changed no verdict).
**Clock:** the newest `kind=full` run is `20261209-035254` (2026-12-09, `head=05bf8b50c`
= HEAD, dirty=0) — **31h old of the 168h limit** — and it reproduces the adopted delta's
9,159 verdicts EXACTLY (0 differing rows), so the weekly cache backstop is current and the
next full run is due around 2026-12-16. `crystal_status.sh --check` is green with
`measured=20261210-113031`; the driver measures again at 10 emitter commits or 20h.

**Canary set:** the dyn-send name `case` (`src/codegen_crystal.c`, `cr_emit_dyn_send`)
changed text this phase, so ANY later edit there must re-run the twelve programs whose
manifest hash moved: `attr_op_write_method_value`, `raise_only_method_value`,
`range_index_anything_receiver`, `send_dead_code`, `send_local_literal_names` + its
`_begin`/`_case`/`_logic`/`_rescue_modifier`/`_sequence` siblings,
`send_name_past_1024_receiver_names` (all PASS) and `str_param_borrow` (BUILDFAIL).
**Three format traps cost time this turn and are cheap to avoid:** `results.txt` and
`test/crystal_corpus_baseline.txt` are `STATUS name` — `$1` is the verdict, `$2` the key,
so a reversed join returns NOTHING and looks like a clean run; `scripts/crystal_corpus.sh`
wants list entries shaped `test/<name>.rb` (a bare name or a `.rb`-less path REFUSES
everything — and so does a DOUBLE prefix: `printf 'test/%s.rb' test/foo` makes
`test/test/foo` and reports a phantom `test_test_foo REFUSED`); and inside `v = case … end`
an arm's error text must not read `v`
(`can't use variable name inside assignment to variable`). **A fourth, n317:** an A/B of two
compilers' refusal output must NOT compare stderr — the `[spinel-crystal] classes=…
unsupported=N` summary line counts the reasons, so it changes whenever a reason is dropped
and every program looks "changed". Compare the **emitted byte count on stdout** (a refusal
writes 0 bytes): `/tmp/opencode/n317/flips.sh` does exactly that and gave the true 111/563.

**LANDED (n318, 2026-12-10): the boxed `to_i`/`to_f` of a Time answers Ruby's epoch value —
verdict-neutral at HEAD, one census arm closed.** The handoff's premise ("`sp_to_i_any` has
no `Time` arm") was wrong: the overloads are in the emitter's prelude behind
`uses_to_i_time`/`uses_to_f_time`, set only where `cr_expr_may_time` proves a call site's
receiver is a Time, and that proof cannot follow a block parameter over a mixed array
literal — `SpValue::Raw` has no `Time` member, so a Time arrives only as a Crystal union
member. `cr_program_has_time` (a cached `TY_TIME` node scan, `CrGen.has_time`) is now the
gate: sound because Ruby's Time always answers `to_i`/`to_f`, and a program `class Time`
that overrides them is already refused by name. Manifest delta **exactly one row**
(`test_harness_batch_2453_2456`, BUILDFAIL before and after), 2,901 emitted / 6,258 refused
on both sides, so no baselined PASS can move and **HEAD stays 2,732 / DIFF 38 / EXITDIFF 2
/ BUILDFAIL 129 / REFUSED 6,258**. The gain belongs to the parked claim: with a clause-open
build (`bin/spinel.nme`) over the 111-flip list the census reads **16 PASS / 20 DIFF /
75 BUILDFAIL** (was 15/21/75) — `test_boxed_to_i_nomethod` DIFF→PASS byte-identical
(`experiments/2026-12-10-boxed-to-i-time-arm.md`).

**NEXT ITEM (n319): the census's biggest remaining rung — the `ptr_array` nil-element
READ/STORE family (5 of the 20 DIFFs).** The specimens are
`test_ptr_array_nil_elem_read_{begin,case,elsif_ladder}` and
`test_ptr_array_nil_elem_store_{begin,case}` (all REFUSED at HEAD, all DIFF under the open
claim: `/tmp/opencode/n317/run111/results.txt` vs `/tmp/opencode/n318/run111/results.txt`
is the A/B). Read one with `SPINEL_CRYSTAL_WHYS=1` and diff its `res`/`err` under the two
binaries to see the exact Crystal error, then hand-patch the emitted `.cr` before touching
the emitter — the family is one shape (an index read/store on an array whose element type
cannot hold the value Ruby stores: nil in a `Pointer(...)`-backed or typed slot), so a
single arm should close all five. **The trap n317 recorded still applies: an arm turns a
RAISING path into an ANSWER, so measure every arm over all programs that mention the
method, not only over the census list**, and the re-entry test for the parked claim
(BLOCKERS 2026-12-09) is **≥20 of the 111 flip programs PASS with 0 DIFF** — 16 today, so
the four rungs after this one (boxed `step` 2, `dynamic_send` 2, `sp_box_send`'s
Symbol/Struct/flatten/each_line arms 5) each count only if they land without a DIFF.
Regenerate the flip list with `SPINEL_CRYSTAL_WHYS=1` plus the emit-byte-count A/B in
`/tmp/opencode/n317/flips.sh` (compare **stdout** bytes, never stderr: the
`unsupported=N` summary line makes every program look changed); the clause-open build is
`src/codegen_crystal.c`'s `cr_exc_declared_class` (~19848) with
`!sp_streq(n, "NoMethodError") &&` dropped, built to `bin/spinel.nme` (a copy OUTSIDE bin/
refuses every program), and restore the source from a saved copy before the gate.
`test/crystal_corpus_baseline.txt` and the `claim:` line still CARRY the adopted run
`20261210-113031` (2,732 PASS), so a gain measured by the next turn is credited against
that number and stays uncredited until the driver's next run lands it.

**Frontier (census re-run at n317, full 9,159 — `/tmp/opencode/i28/census.sh <list>
<outdir> [jobs]`, env `SPINEL_CRYSTAL_WHYS=1`, one row per why; the n317 raw logs and the
sole-obstacle aggregation are in `/tmp/opencode/sole/`; **6,258 refused / 2,101 sole**).**
Largest sole buckets at n317, all parked with a measurement except where noted: 173
instance variable with a poly/unknown type (n311), **111 `rescue NoMethodError` (the
boxed-arm census above — 563 programs carry the reason in total)**, 83 lambda/proc literal,
81 pattern matching, 67 integer value outside Crystal's Int64, 56 `'<<'` on an
immutable String (the mutability model), 55 `rescue TypeError` (same wall as NoMethodError:
the coercion seams raise Ruby's TypeError text under ArgumentError), 15 `frozen?` + 12 `freeze` on a poly/union or
`String | SpStr` receiver (the emitted-union member list; n307's fence explains why
the identity registry cannot answer a union String), 9 `Thread#join(timeout)`
(Fiber), 8 `Time#localtime` (Crystal's Time is immutable), 7 `to_sym` from a
run-time String, 7 `respond_to?` (the class-value/whitelist tails), 6 `Time.utc`
7th argument, 6 `strftime` directives, 5 `trap`, 5 `GC.stat`, 5 `const_get`, and
the `proc`/`lambda`/`method`/`define_method`/`alias_method`/`class` name family
(the parked proc/Method/class-value rungs). Un-parked and cheap to probe: `insert`
padding (above), `GC.stat` (a fixed Hash of runtime counters — but the numbers are
not reproducible, so it is likely a refusal-only item), `trap` (naming a Signal
handler; Crystal has `Signal.trap`, but a program that TRAPS cannot be observed by
the corpus — also likely refusal-only).
**ONE writer in this tree** (`pgrep -af agent_loop.sh` at the n294 turn: pid 3268828
on this checkout; the other live loop, pid 3666608, works in
`/home/nelson/workspace/ruby/spinel/vss3d`). Re-check before editing — an earlier
n288 session lost its in-progress `src/codegen_crystal.c` edit to a concurrent
writer. Two measured traps about BUILDING, both cheap to fall into: (a) `make`'s
status is lost behind a `| grep`, so a FAILED build leaves a STALE `bin/spinel`
that emits the previous rung's spelling — check the binary's mtime, not the
pipeline's exit code; (b) a copy of the binary made OUTSIDE `bin/` cannot find
`builtins/enumerable.rb` and therefore REFUSES EVERY PROGRAM — at n294 a census
built from `SPINEL=/tmp/.../spinel.head` reported "all 2,862 emitted programs
changed" and was pure artifact. Copy the other build to `bin/spinel.head` (bin/ is
gitignored) and re-check that the emitted `.cr` of one program is non-empty.

**ADOPTED (iteration 25): run `20261207-023402` is the baseline at HEAD.** A loop-owned
delta run off `20261206-085205` (`kind=delta`, `head=230710f3e`, `dirty=0`, Crystal
1.19.1 / CRuby 4.0.9): **2,727 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 129 / REFUSED
6,263** over 9,159 programs, **0 regressions**; its 30 transitions are exactly n301–n310
(19 PASS gains + 11 recorded exposures — the full list is in the status header above).
`test/crystal_corpus_baseline.txt` was rewritten in place from `results.txt` (30 rows,
order and `%-11s %s` format preserved, key set unchanged), `crystal_corpus_gate.sh`
reads "2727 PASS baselined, 0 regressions", `crystal_diff_inventory.sh` is rc 0 at 38
classified rows, and `.agent-loop/ADOPT` is removed. No emission changed, so the
manifest is untouched at 2,896 emitted / 6,263 refused.

**EARLIER ADOPTION (n296): run `20261206-052722`.**
Run `20261206-052722`
(kind=delta, `head=b138dc7f6`, dirty=0, Crystal 1.19.1 / CRuby 4.0.9) was the
baseline until n299: **2,705 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED
6,296** over 9,159 programs, **0 regressions** against the 2,692 run
`20261205-124328`, its 13 forward steps exactly the ten emitter commits n284–n295
(10 REFUSED→PASS, 3 BUILDFAIL→PASS). Inventory clean at **38 rows** (0 fixable,
31 structural, 7 environmental), 0 owed; manifest 2,863 emitted / 6,296 refused.
Corpus runs live in `.agent-loop/corpus/<run>/`, NOT `/tmp` — a `/tmp/crystal-run`
search finds nothing. `crystal_status.sh --check` is green with
`measured=20261206-085205`; the driver runs the next measurement at 10 emitter
commits or 20h from it. **(Historical — superseded by the iteration-25 adoption
above.)** n296 adopted
`20261206-085205`** (a loop-owned delta run off `20261206-052722`, kind=delta,
dirty=2 because the measured binary carried n297+n299's emitter change): **2,708
PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 119 / REFUSED 6,292**, 4 forward
transitions and **0 regressions**; `test/crystal_corpus_baseline.txt` carried its
verdicts, the inventory is clean at **38 rows** (0 fixable, 31 structural, 7
environmental) and `crystal_status.sh --check` is green with no warning.

**LANDED (n297): `String#b` is `SpStr.new((recv).to_s)`** — the fresh MUTABLE
buffer, chosen because Ruby's `b` answer is unfrozen and Crystal's
`String#dup` is frozen (probed), and this file already models a mutable String
as `SpStr`. One predicate, `cr_str_b_spstr` (`src/codegen_crystal.c:4662`),
answers both the emission arm and `cr_value_is_spstr`, so an unclaimed `b` keeps
its named refusal: zero args, no block, no safe-nav, a `TY_STRING`/`TY_STRBUF`
receiver, no program method of the name, and the receiver's literal BYTES
ASCII-only (`cr_str_bytes_all_ascii`, `:4618`) — because `"é".b` must read
bytes and no `SpStr` spelling shows that. **There is no `Integer#b`: CRuby
4.0.9 answers `undefined method 'b' for an instance of Integer`; the handoff's
`5.b == "101"` came from a different Ruby, so do not "fix" this later.** Result:
2 REFUSED→PASS, 2 REFUSED→BUILDFAIL exposures, 17-program manifest delta (the
six `b` programs + eleven that emit the gated `sp_pack` block, whose `'C'`/`'n'`
arms now mask to the directive width as CRuby does), 0 PASS regressions, 0 new
DIFF, gate green (agree 178 / refuse 18 / diverge 0). **HEAD: 2,707 PASS / DIFF
38 / EXITDIFF 2 / BUILDFAIL 120 / REFUSED 6,292** (2,867 emitted). The two
exposures are the cheap follow-ups, each ONE rung: `encoding` on an SpStr
(`test_encoding_inspect_binary`; the emitted error is "this expression restricts
the type of variable to String, but it has a chance of holding another type" —
n861's `SpEncoding` already names BINARY) and `sp_getbyte_any` for a
`String | SpStr` receiver (`test_index_opw_local_recv_root`). Full measurement
record: `experiments/2026-12-06-string-b-rung.md`.

**LANDED (n299): `encoding` on a value read out of a FRESH array literal.** The
static walk `cr_str_enc_name` (:42521) gained one arm and one flag: a
constant-index read of a literal array (`e = ["".b, 1][0]`, how these programs
spell a union-typed value) answers the SELECTED element's encoding, because
nothing else holds that literal so nothing can mutate it first; Ruby's negative
index is adjusted by the literal length. The arm is claimed only under a new
`held` flag, set when the walk arrives through the LOCAL READ the fold replaces
(`cr_str_enc_name_h(g, wv, depth + 1, 1)` in the local arm): folding
`<recv>.encoding` emits no receiver, so an inline `p ["a", 1][0].encoding` keeps
its named refusal instead of dropping the literal's own evaluation. Result:
**1 BUILDFAIL→PASS** (`test_encoding_inspect_binary`, byte-identical to CRuby),
manifest delta **exactly one program**, 0 PASS regressions over a 27-program
encoding/`b` subset (21 PASS / 4 REFUSED / 2 BUILDFAIL, every held verdict held),
0 new DIFF. Record: `experiments/2026-12-06-encoding-on-fresh-literal-read.md`.
The four programs whose SOLE obstacle is `encoding` are four DIFFERENT rungs,
none of them this one: `encoding_ascii_compatible` (the parked union-member
dispatch), `poly_string_encoding` (the poly dispatch + `h["k"].encoding`),
`string_empty_constructor_encoding` (`klass = String; klass.new` — the class
value), `string_plus_encoding_ascii_only_binary` (`+` choosing between two
operands' encodings). `encoding` is therefore exhausted as a bucket.

**LANDED (n300): `map(&:size)` answers an Integer** — 0 PASS, a latent
divergence closed. Crystal's `size`/`length`/`count`/`bytesize` are `Int32`
where Ruby's are Integers, and inside the parser's `&:sym` desugar
(`{ |_spx| _spx.size }`) that answer IS the block's value, so Crystal infers
`Array(Int32)` for the map where the rest of the program is Int64 — `@h =
[0, 0, 0]` rejects `@h = xs.map(&:size)`. `cn_spx_size_name` recognises the
desugar's own `_spx` parameter and `cr_emit_expr_raw` wraps such a call in
`(<expr>).to_i64`, frame-flagged by `in_spx_size`. Manifest delta **exactly 8
programs**, all run: **7 baselined PASSes held, 1 BUILDFAIL held** — 0 PASS
gained or lost, 0 new DIFF, gate green (agree 178 / refuse 18 / diverge 0),
inventory clean at 38 rows, counts unchanged at HEAD = the adopted run. Record:
`experiments/2026-12-06-index-opw-three-rungs.md`.

**LANDED (n301): `recv[key] op= v` binds receiver and key into temps before the
RHS** — `test_index_opw_local_recv_root` BUILDFAIL→PASS, byte-identical to live
CRuby 4.0.9 and to its `.expected`. The arm (in `cr_emit_stmt`'s
`NK_IndexOperatorWriteNode` case) claims the CONCRETE form — single index, no
op-assign flag, no safe-nav, and a LOCAL or IVAR receiver — and emits
`__spixrN = <recv>; __spixkN = <key>; __spixrN[__spixkN] = <op>(__spixrN[__spixkN],
<rhs>)` (`g->tmp_seq++` for numbering, no nesting guard needed: the read is
inside the RHS expression, where a nested compound index takes its own temps and
`cr_stmt_has_compound_index_write` has no arm for this node kind). Ruby's order
is thus literal: the receiver VALUE, then the key, then the RHS. The
frozen-container case now rides the same temps (`__spixrN.tap { SpFrz.check(…) }`),
which retired n300's "read spelled twice" restriction. A **CALL** receiver keeps
Crystal's spelling: probed, Crystal evaluates each subexpression exactly once
there (`k called` then `m called`), so only the ORDER differs and Ruby's own
answer depends on it. **The `String | SpStr` marking n300 parked landed in this
same commit** (`cr_str_mul_shape_ok` shared by emission and scan, the `*` arm in
`cr_value_is_spstr`, the `b` + `*` arms in `cr_scan_is_spstr_d`, the frame bound
on `CrGen.mul_spstr_depth`) — measured alone it turned the target's BUILDFAIL
into a DIFF (`[10, 25, 30, 1000]` against CRuby's `[10, 20, 30, 1000]`).
Manifest delta **16 programs** (13 compound-index users + the marking's
re-spellings), re-run through the corpus harness: **14 PASS / 2 BUILDFAIL**
against 13/3 in the baseline — the target the only transition, **0 regressions,
0 new DIFF**. Full gate green (**agree=178, refuse=18, diverge=0**, inventory
clean at 38 rows, `crystal_status.sh --check` PASS; the ledger's `expect_agree`
row for the target is what took agree from 177 to 178). **HEAD: 2,709 PASS / DIFF
38 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED 6,292 expected** (the ledger still
carries the measured 2,708 run `20261206-085205`; 2,867 emitted). Record:
`experiments/2026-12-06-index-opw-receiver-snapshot.md`.

**MEASURED AND DISPROVED (n302): a UNION or BOXED arithmetic operand.** The item
n301 queued was worked first and does NOT pay: the hand-patched `sp_add_dyn`
spelling does clear both build errors (`Int64#+` against `Int64 | String` and
against `SpValue`), but each named target then stops on further unrelated seams —
three for `test_index_opw_local_hash_recv_root` (`Hash(String, Int32)#size` —
Crystal resolves `size` to `Array#size` — then `[].to_h` on `Array(SpValue)`,
then a `Symbol | Hash(SpValue, SpValue)` key), two for
`test_poly_each_struct_elsewhere`. 0 PASS for a whole new runtime dispatch, so it
was NOT landed; the validated spelling and the per-target seam tables are in
`.agent-loop/experiments/2026-12-06-union-boxed-binop-measured.md`, for the rung
that lands the arithmetic family together with the parked boxed-container model.

**LANDED (n302): `@x ||= v` on a CLASS instance variable** — 2 REFUSED→PASS. The
value arm of `cr_emit_expr_raw` claims `NK_InstanceVariableOrWriteNode` (the
statement switch's `default:` delegates, so one arm covers both positions) and
spells `(@x ||= <value>)`, which is exactly Ruby's semantics on a slot Crystal
types as nil-admitting: read the slot, assign and answer the value only when that
read is falsy. A class method, `main`'s ivar and an instance_eval/exec block are
already named refusals (the shared `cr_refuse_ivar_context` / `cr_tl_ivar_ctx`
gates). The kind tested is the SLOT's declared type (`cr_ivar_type`), never the
NODE's analyzer type: the node type joins the read's nil, so even `@seen ||=
false` reads POLY there while its slot is Bool. Refused by name: a container
carrier (`cr_ivar_carrier_ty` — POLY, UNKNOWN, POLY_ARRAY, STRBUF, the poly
hashes: `||=` cannot preserve Ruby's container identity, and a boxed `false` is
truthy in Crystal where Ruby re-assigns), an empty container literal as the value
(the pin spells from the node type), a mutable-String (SpStr) value, no `freeze`
call in the program, and `cr_ivar_compound_written` — a compound `op=` write to
the same ivar while its slot is nilable and not TY_INT, which is exactly the
condition under which the emitter routes a plain `@x op= y` through
`sp_nilint_op`. A blunt "any compound write" gate left `test_ivar_conditional_nil`
(`@n ||= 10` then `@n += 1`) refused — an Integer slot the nil-tolerant helper
already handles; mirror the emitter, do not guess.
**Measured:** the sole-obstacle survey (exactly ONE distinct why per refused
program, run against the pre-change binary) names **7** programs blocked on this
node — `test_ivar_conditional_nil` and `test_yield_inline_arg_caller_context` go
REFUSED→PASS byte-identical to CRuby; the other five keep an honest named refusal
and the arm now prints the REASON instead of the bare node kind:
`test_issue_3210`/`test_issue_3219`/`test_share_self_call_past_plan_handle` (the
poly/unknown slot), `test_hash_or_write_getter_redirect` (`@c ||= {}`, the empty
container pin), `test_float_ivar_unset_by_ctor_reads_nil` (the compound write).
Descriptive whys cost no emission (the manifest is byte-identical after the
message refactor) and make the next survey readable. Probes and the join trap are in
`experiments/2026-12-06-ivar-or-write-rung.md`. Manifest delta is exactly
those 2 programs (2,869 emitted / 6,290 refused); a 122-program `||=`-shaped
subset re-run through the corpus harness reports exactly those 2 transitions,
**0 PASS regressions, 0 new DIFF**; full gate green (agree=178 refuse=18
diverge=0). **HEAD expects 2,711 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 118 /
REFUSED 6,290.**
**Measured Crystal fact (the reason the compound gate exists):** Crystal NEVER
narrows a nilable ivar after `@x ||= v`, `@x = @x || v`, `@x = 1.5 if @x.nil?` or
a temp round-trip, so `@sum ||= 1.5` beside `@sum += x` cannot compile no matter
how the `||=` is spelled — the only general spelling is a boxed slot plus Ruby
truthiness.

**LANDED (n303): `@x ||= v` where the SLOT is the boxed (POLY) carrier** — 1
REFUSED→PASS. The slot is already `SpValue?` and the plain write into it stores
`sp_box(v)`, so the `||=` asks **Ruby** truthiness and re-boxes, spelled as a
ternary so Ruby's laziness survives (the value is evaluated only when the read is
falsy; the ivar read the taken branch repeats has no side effect):
`(sp_truthy_opt(@x) ? @x : (@x = sp_box(v)))`, with n239's gated `sp_truthy_opt`.
Only `TY_POLY` is claimed — a CONTAINER carrier (`TY_POLY_ARRAY`, the poly
hashes, the mutable-String handle) has no nil to test, because its declared
initial value is an empty container or `uninitialized`, not Ruby's `nil`: a
four-slot probe shows the POLY slots reproducing CRuby and `@arr ||= [1]` on the
`Array(SpValue)` carrier not. The shared "poly/unknown" refusal is split so each
remaining case names its own reason (a slot carrier that is not the boxed value,
including `TY_UNKNOWN`; and a value with no concrete Crystal type, whose write
would store a box inside the boxed slot). Manifest delta EXACTLY one program
(`test_issue_3210`; 2,870 emitted / 6,289 refused), byte-identical to CRuby
4.0.9; the 282-program `||=` subset re-runs at 7 PASS / 2 BUILDFAIL / 273
REFUSED, where six of those PASSes and both BUILDFAILs are programs the committed
manifest already emitted with an UNCHANGED hash (the n297–n302 debt the next
delta run pays), `test_issue_3219` stays refused at `to_sym` and
`test_share_self_call_past_plan_handle` at this arm's SpStr-value refusal. 0 PASS
regressions, 0 new DIFF, gate green (agree=178 refuse=18 diverge=0, inventory 38
rows). `experiments/2026-12-06-boxed-ivar-or-write.md`. **HEAD expects 2,712 PASS
/ DIFF 38 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED 6,289.** Two DIFFs stay queued
behind the frontier: `test_comparator_block_arity` (Crystal's qsort order for an
incomparable pair, row in the inventory) and `test_dir_entries_children` (Dir
child order, currently not a measured DIFF so it needs no row).

**LANDED (n304): the value-position `uniq!` temp — swapped printf arguments.**
`cr_emit_call_special`'s `uniq!` value-position arm took its two `buf_printf`
temps in the wrong order and emitted
`(__spub0 = a; __spub0 = __spubn1.size; __spub0.replace(sp_uniq_eql(__spub0));
__spub0.size == __spubn1 ? nil : __spub0)` — it READ the declared-length temp
before declaring it and assigned the receiver temp from a variable that does not
exist, so `crystal build` died with `undefined local variable or method
'__spubn1' for top-level`. The sibling `.uniq!` arm a few lines below (the one
the baselined PASS `test_array_set_ops_large` uses) already had it right and
served as the intended-shape proof, so the fix is an argument swap: `nn` (the
fresh saved-length temp) is assigned first and read as the receiver's original
size, `tn` (the receiver temp) is assigned from it and answered.
`test/poly_array_uniq_bang_dups` — the program the driver assigned — stays
REFUSED one construct earlier, on `method 'hash' is not in the Crystal subset`
(n298 measured and reverted that allowlist: 0 PASS, 5 PASS→BUILDFAIL, 2
PASS→DIFF). Deleting only its `def hash` proves the fix: the same file emitted
by the PREVIOUS binary is the build error above, the one emitted now builds,
and the two lines that still differ — the hash-less program prints `2000`/`K10`
under CRuby and `13`/`K12` from the built binary, where the real target prints
`13`/`K12` — are the `c.size`/`c.last` of a `Key` array whose `uniq` CRuby
decides with the `hash`+`eql?` PAIR and `sp_uniq_eql` decides with `eql?` alone:
the `hash` rung, not this arm, whose own `c.uniq!` line already answers `nil`
in both. It is not corpus-dead in the n300/n558 sense: a
hand-written program that reaches the arm four times (mixed array literal,
value-position `uniq!`, no user `eql?`/`hash`) builds and prints
byte-identical to CRuby, covering both Ruby answers — the receiver when
something was removed, `nil` when nothing was, plus `r.equal?(a)`. No emitted
program's bytes changed (the manifest is byte-identical at 2,870 emitted) and no
baselined PASS is touched; counts stay n303's.
`experiments/2026-12-06-uniq-bang-temp-args.md`.

**MEASURED PRE-EXISTING (n303): a boxed slot holding a boxed `nil` reads truthy.**
The STORE keeps `sp_box(nil)` where Ruby's slot would be `nil`, so `!!@k` prints
`true` where CRuby prints `false`. Proved NOT this arm's doing with a program that
has no `||=` in it at all (`exp3/probe3.rb`: `@k = v` with `v` nil, then `!!@k`).
Same trade-off `cr_local_is_boxed_spvalue` records for locals, and why the
boxed-slot `[]`-family stayed refused at n272. Cheap refinement if a program ever
needs it: store a literal `nil` argument as the slot's own `nil`; the general fix
is the boxed-slot model (nil as a carrier state).

**n305 LANDED the frozen-EXCEPTION rung** (`ty_is_object()` excludes
`TY_EXCEPTION`, so iteration 916's `SpFrz` registry never covered builtin
exceptions): `freeze`/`frozen?` on a `TY_EXCEPTION` receiver through `SpFrz`,
plus Ruby's raise semantics — a frozen exception that already carries a cause is
re-raised as an unfrozen copy, a frozen-but-unraised one is raised as itself, and
an explicit `cause:` no longer clears an existing cause (a latent divergence,
same for `cause: nil`). **4 REFUSED→PASS** (`test_exception_freeze`,
`test_exception_explicit_cause_replaces`,
`test_frozen_exception_no_implicit_cause`, `test_modifier_rescue_keeps_cause`)
over a 16-row manifest delta, 0 regressions across the 698 programs that mention
`freeze`/`frozen?`/`cause`. See
`experiments/2026-12-06-n305-frozen-exception-cause.md` and phase n305. Measured
residual of that census: **24** programs — 3 Hash freezes, 8 Array-literal/self
freezes, 13 `frozen?` reads on a poly or union receiver.

**RECONCILED (iteration 20, the turn that committed n305).** n305's work was
sitting UNCOMMITTED; the full gate was re-run over it (green: build, refusal,
manifest 2,874 emitted / 6,285 refused of 9,159, inventory 38 rows, ledger
agree=178 refuse=18 diverge=0) and a 36-program subset through the corpus
harness — the whole 16-row manifest delta, every uncredited gain since the
measured run, and the frozen/cause canaries — reports **exactly 8 forward
transitions and 0 regressions**: n301 `test_index_opw_local_recv_root`
BUILDFAIL→PASS, n302 `test_ivar_conditional_nil` +
`test_yield_inline_arg_caller_context` and n303 `test_issue_3210` plus n305's
four REFUSED→PASS, while `test_raise_boxed_cause` holds BUILDFAIL and the four
still-refused freeze programs hold REFUSED. The `claim:` line therefore carries
**HEAD's honest count `pass=2716 diff=38 exitdiff=2 buildfail=118 refused=6285`**
(measured run `20261206-085205` at 2,708 + those 8), which the manifest confirms
from the other side: 2,716 + 38 + 2 + 118 = 2,874 emitted and 6,285 refused.
n305's own note had written `pass=2712 refused=6288`, which double-counted (it
reproduced n303's HEAD and left n301–n303's three gains uncredited); the driver's
next run should read **2,716**. Also corrected here: three canary names in the
handoff do not exist in the corpus — `test_object_frozen_attrset`,
`test_raise_cause_nil_and_self_cycle` and `test_raise_cause_type_errors` have no
`test/*.rb` and no baseline row; the live equivalents used instead are
`test_object_freeze_flag` + `test_freeze_user_object` +
`test_user_value_object_freeze` (916's model) and `test_exception_circular_cause`
(n180's circular-cause check, which held PASS here).

**MEASURED AND REVERTED (n306): the frozen-container Ruby-order argument rung.**
The HASH item above was built differently from the plan above — the piece that
looked writable was the ARGUMENT ORDER (`a << (a << 2)` on a frozen `a` grows `a`
before `FrozenError`): temps for receiver and argument, `SpFrz.check`, the call
re-emitted through `g->frz_subs`. Probes byte-identical to CRuby. It bought
**0 PASS** and **4 REFUSED→BUILDFAIL** (`array_frozen_delete_clear`,
`each_with_index_map_interp_handle`, `obj_array_self_ref_walk`,
`poly_from_typed_array_widen_root` — each on a DIFFERENT parked rung), so it was
reverted and the family parked. The census that killed it is the reusable part:
of 377 programs mentioning `freeze`/`frozen?`, **33** emit a container-freeze
refusal and only **3** carry it alone, and their vetoes are NOT the argument order
— `[]=` with `recv-kind=42` (`rbs_hash_return_box`), `merge!` on the boxed hash
(`merge_boxed_source_block_through_param`), a `freeze` inside a Struct block
(`struct_block_constant_init`). Re-entry condition and the crash fact
(`cr_emit_expr` gets `-1` for an absent subexpression — key a substitution on the
id, never on a non-`NULL` slot) are in
`experiments/2026-12-06-frozen-container-ruby-order-temps.md` and the BLOCKERS row
of the same date. Do not re-derive either.

**LANDED (n307): `frozen?` on the provably frozen receivers.** The `File::` String
constants (`cr_file_const_frozen_str`, `src/codegen_crystal.c:59035`), the Strings
`ENV` copies out and freezes (`cr_recv_is_env_hash` `:59059` +
`cr_env_copy_frozen` `:59079` — the analyzer lowers `ENV.to_h`, `ENV.assoc` and
`ENV.rassoc` all to the receiverless `__env_to_h` call, so the recognizer reads the
CALL NAME, never a receiver node), and the run-time KIND test for a `String | SpStr`
conditional (`cr_frozen_kind_test` `:59294`, arm `:62218`, emitting `(w).is_a?(String)`).
**2 REFUSED→PASS** (`test_file_string_consts_frozen`, `test_env_pair_frozen_reads`),
manifest 2,874 → 2,876 emitted with no `-` row. Kept but CORPUS-DEAD: the
boxed-receiver fold — stubbing it regenerates an identical manifest (0-line diff),
probe-verified by hand-patching the emitted `.cr` (iteration 680's precedent).
REVERTED: a general single-write-local hop inside `cr_str_frozen_static` (that
function is also the mutability/`clone` scan's oracle — the hop flipped the canary
`test_share_strings_hash_transform_params` PASS→REFUSED), and keying `NilUseTally` by
READ NODE (`x reads=7 safe=6` became `reads=10 safe=7`: `nreads` counts VISITS and
`cr_mark_narrowed_reads` bumps `nsafe` per visit, so both sides must be re-keyed in
one step — the parked `Index out of bounds` cluster is NOT a tally bug alone). What
is left of the `frozen?` family: `ENV.fetch(k, <unfrozen default>)`, block-parameter
taint for `ENV.each`, `find`/`compact`/`select`/`slice`/`values_at` propagation, the
7 String-returned-or-parameterised reads (the `String | SpStr` shared-handle model)
and the 13 poly/union reads (the parked emitted-union member list).
`experiments/2026-12-06-frozen-static-receivers.md`.

**LANDED (n308): `Array#bsearch` / `#bsearch_index` with a block — 2 REFUSED→PASS**
(`test_array_bsearch_find_any`, `test_bsearch_find_any_mixed`), manifest 2,876 → 2,878
emitted with no `-` row. Crystal's `bsearch` is find-minimum-only and demands `Int32`,
so `cr_emit_bsearch_array` (`src/codegen_crystal.c:45058`) emits the gated
`sp_bsearch_val` / `sp_bsearch_idx` helpers (`:81805`) that reproduce CRuby 4.0.9's
protocol, measured over a 12,852-case sweep with zero mismatches: each answer is
classified on its own (no sticky mode) — Number `0` is the hit, NEGATIVE searches the
LOWER half, POSITIVE the higher (so `x <=> key` only answers when the walk lands on the
key: `[0,4,7,10,12].bsearch { |x| x <=> 12 }` is `nil`), `true` records the candidate
and searches lower, `false` AND `nil` search higher, NaN is ArgumentError, anything else
`TypeError: wrong argument type X (must be numeric, true, false or nil)` (hence
`rb_exc_type`). **The block may not leave the caller's frame:** the helper captures it
and Crystal rejects `break`/`return`/`yield`/`super` at the CALL SITE ("can't return
from captured block, use next", "can't use `yield` inside a proc literal or captured
block"), so `cr_block_jumps_out_of_frame` (`:45049`) refuses the whole call for a block
containing any of `break, yield, return, super, ForwardingSuper, redo, retry`; `next` is
fine. Gating only on `break` made `test_array_bsearch_forwarded_and_boxed`
(`def fwd(&blk) = [1,2,3].bsearch(&blk)`) exactly that BUILDFAIL — the widened gate
keeps it an honest refusal, so n308 lands with ZERO new exposures. A parameter-bound
array IS claimed (proved by the reduced `/tmp/opencode/n308/part2.rb`). Validation:
37-program subset 27 PASS / 9 REFUSED / 1 BUILDFAIL, 12 forward transitions, 0
regressions; full gate green, `agree=180` (two `expect_agree_file` rows pin the
targets). `experiments/2026-12-06-array-bsearch.md`.

**Assigned next item: the exact NAMES behind `method 'X' is not in the Crystal
subset`** — the biggest sole-obstacle bucket (454 masked). This turn re-ran the
census per name over all 9,159 programs (`/tmp/opencode/obs-names3.sh`, logs kept in
`/tmp/opencode/obs-names/`; STATE's trap applies — a binary copied OUTSIDE `bin/`
refuses every program, so use `bin/spinel.head`):

    proc 106  Complex 53  class 49  method 46  ffi_func 23  b 23  encoding 21
    define_method 20  alias_method 17  hash 13  native_lib 11  lambda 11
    system 10  String 10  private 10  force_encoding 10  class_eval 10  lazy 9
    bsearch 8  ffi_source 8  append_as_bytes 8  bytesplice 7  unpack 6  to_r 6
    pack 6  swapcase 5  rotate 5  reject! 5  Hash 5  ffi_buffer 5  eval 5

`ffi_*`/`native_lib`/`eval`/`class_eval` are outside the subset by design;
`proc`/`lambda`/`method`/`define_method`/`alias_method` are the parked
proc/Method/class-value rungs (phase 30's `->`/`lambda` claim is the template, but
Ruby's `proc` is the NON-lambda — check `lambda?`/`arity`/`parameters` before
believing a PASS). The largest name with a DIRECT Crystal equivalent, so the
cheapest first probe, is **`Array#bsearch` (8 sole-obstacle programs)**: Crystal has
`bsearch`, but Ruby's block may answer `true`/`false`/`nil` (find-minimum mode) where
Crystal's must answer `Int32`, so the rung is a gated normalization of the block's
answer plus both modes' return shapes — probe CRuby's find-any and find-minimum
answers FIRST, and remember a `nil` block answer is not the same as `false` in
find-any mode. Runners-up in the same "Crystal already has it" class: `rotate` (5),
`swapcase` (5), `reject!` (5), `upcase!` (4), `insert` (4), `merge!` (4),
`instance_variables` (4) — but `swapcase` (n220), `rotate!`/`reverse!` (294) and
`merge!` already landed for SOME receiver kinds, so read each program's exact refusal
text before writing an arm: the hold-outs are most likely poly/union receivers, i.e.
the parked member-list rung, and may be dead.

**Canary (do not break):** `test_share_strings_rule_locals`,
`test_issue_3004` (`frozen?` static), `test_object_freeze_flag` +
`test_freeze_user_object` + `test_user_value_object_freeze` (916's model — the
handoff's `test_object_frozen_attrset` does not exist),
`test_string_concat_value_snapshot` (917), `test_iter_elem_handed_to_appender`
(918), `test_raise_boxed_cause` (BUILDFAIL at its next seam),
`test_exception_circular_cause` (n180's circular-cause check must keep its
answer — the handoff's `test_raise_cause_nil_and_self_cycle` /
`test_raise_cause_type_errors` do not exist), and n305's four:
`test_exception_freeze`, `test_exception_explicit_cause_replaces`,
`test_frozen_exception_no_implicit_cause`, `test_modifier_rescue_keeps_cause`.

**Fence.** Do NOT emit a placeholder for a construct outside the subset — a
construct that cannot be translated is a named refusal. `frozen?` on a
`String | SpStr` UNION parameter (a `freeze` call anywhere widens 15 `sp_str*`
parameters and `String#center` refuses a frozen receiver, so the union reaches
`s.frozen?`) cannot use the identity registry: Crystal's `String` is a Value
compared by CONTENTS, so two distinct frozen literals of equal text make
`reference_object_id(s)` collide — the answer would be unsound. Do not re-add
`ty_is_string` to the container-freeze allowlist (`cr_container_freeze_ty`,
line 10927).

**Dead ends (measured — do not retry).** The **identity forwarder** for
`ty_is_object` receivers (`cr_recv_is_obj_forward`; `x.freeze` as
`begin __spfrz = x; SpFrz.freeze(__spfrz); __spfrz end`) — **corpus-dead:
0 of the 27** sole-obstacle `freeze`/`frozen?` programs has that shape (every
object-shaped one already defines its own `freeze`); the code is preserved at
`/tmp/exp/n305/dead_cr_recv_is_obj_forward.txt`. **`freeze` on a
frozen-by-literal String** — the `String#*`/`.freeze`/`.<<` idiom is the parked
immutable-String mutability model. **`class << obj`** (singleton class).
**`super` with no method in `Object`** (9). **`Integer#[]=`**. Also parked: the
union-member dispatch (the emitter does not know an emitted union's MEMBERS —
those 13 poly/union `frozen?` reads are that item), the boxed-container model,
and `detailed_message`'s class name.

## History (per-iteration log, newest first)
Adoption turn (driver iteration 2, 2026-12-10 -- run `20261210-113031` adopted, **2,732 PASS**, no source change): what was owed was the un-committed re-baseline -- `test/crystal_corpus_baseline.txt` already carried the run's verdicts but sat dirty in the tree. Verified BEFORE committing: both files read into per-key maps over all 9,159 rows, identical key set, identical key order, 0 mismatching statuses; and independently against the previously committed baseline, which gives **5 PASS gains** (n312 `test_system_as_block_tail` + `test_tail_system_p_value` and n314 `test_issue_2892` + `test_issue_3165`, all REFUSED->PASS, plus n313 `test_raise_boxed_cause` BUILDFAIL->PASS), **0 PASS regressions** and exactly one forward non-PASS move, n312's recorded `test_system_splat_kernel_receiver` REFUSED->BUILDFAIL (`Process.wait`, measured worth 0 PASS). `crystal_corpus_gate.sh` reads "2732 PASS baselined, 0 regressions"; `crystal_diff_inventory.sh` is rc 0 at 38 classified rows (0 fixable, 31 structural, 7 environmental). The FULL gate is green over the tree (build, refusal, manifest **2,901 emitted / 6,258 refused** of 9,159, inventory, ledger **agree=180 refuse=18 diverge=0**). One correction to the handoff's clock note, found while adopting: the driver had ALSO run the weekly FULL measurement -- `20261209-035254`, kind=full, head=05bf8b50c = HEAD, dirty=0 -- and it agrees with the adopted delta on **all 9,159 verdicts**, so n317's whole-corpus manifest rewrite is re-measured end to end, the 168h cache backstop is current at 31h, and no full run is due before about 2026-12-16. The counts close from both sides: 2,732 + 38 + 2 + 129 = 2,901 = the emission manifest's emitted count, and 6,258 refused. No source changed, so the manifest and the inventory are untouched. HEAD therefore EQUALS the adopted run and the `## NEXT` item is unchanged (n318, the boxed-helper ARM census beginning with `sp_to_i_any`'s Time arm). The `claim:` line now reads `measured=20261210-113031` -- its counts were already correct -- and `.agent-loop/ADOPT` is removed.
Adoption turn (driver iteration 25, 2026-12-07 -- run `20261207-023402` adopted, **2,727 PASS**, no source change): the loop-owned delta run off `20261206-085205` (`kind=delta`, `head=230710f3e` = HEAD, `dirty=0`, Crystal 1.19.1 / CRuby 4.0.9, 9,159 programs) reads **2,727 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 129 / REFUSED 6,263**, its recorded corpus gate at 0 regressions and its inventory at 38 classified rows (0 fixable, 31 structural, 7 environmental). `test/crystal_corpus_baseline.txt` is re-baselined IN PLACE from its `results.txt`: the key set and key order are unchanged and the two files are byte-identical apart from the 30 moved rows -- verified BEFORE writing, by diffing both files with the transition names excluded (empty diff) -- so the copy preserves the `%-11s %s` format and `git diff --numstat` is exactly 30/30. Its 30 transitions are exactly the un-credited forward steps of n301-n310: **19 PASS gains** (18 REFUSED->PASS plus `test_index_opw_local_recv_root` BUILDFAIL->PASS) and n310's **eleven REFUSED->BUILDFAIL exposures**, every name listed in the status header above, and **0 regressions**. The arithmetic closes from both sides: 2,727+38+2+129 = 2,896 = the manifest's emitted count, and 6,263 = 6,292 - 18 - 11. No emitter commit has landed since `230710f3e`, so HEAD EQUALS the adopted run and the `## NEXT` item is unchanged (the poly/unknown instance-variable slot). The `claim:` line now reads `measured=20261207-023402` and `.agent-loop/ADOPT` is removed. **Clock for the driver:** the newest `kind=full` run is still `20261130-193614` (2026-11-30) at **151h of the 168h limit**, so the cache backstop becomes due within about a day and the next run should be full; a delta still qualifies for a re-baseline because its cache key carries the toolchain fingerprint and `env.txt` matches HEAD's build (`crystal-status --check` accepts it: "newest full run is 151h old (limit 168h) ok"), so this adoption stands.
Iteration of the 2026-12-07 run, phase n310 (the poly-array INSTANCE-VARIABLE slot; **7 REFUSED->PASS**): the assigned item was the 122-program `TY_POLY`/`TY_POLY_ARRAY` ivar-slot bucket, classified first with a temporary `CR_DBG_IVAR` print -- 56 `TY_POLY` (the parked boxed-slot model), 22 `TY_POLY_ARRAY`, 12 `TY_POLY_ARRAY` that also report an unsafe nilable use, the rest scattered over 12 kinds (record in `experiments/2026-12-07-poly-array-ivar-carrier.md`). EXPERIMENT 1 DISPROVED the obvious rung: relaxing `cr_ivar_empty_pin`'s `cr_ivar_set_targeted` guard for a `TY_POLY_ARRAY` initial value emits 49 more programs and answers 11 PASS / **8 DIFF** / 30 BUILDFAIL -- the boxed carrier is built ELEMENT-WISE, so `@log = log` (a parameter, an attr writer, a Struct/Data ctor member) turns Ruby's one object into two and a later mutation is lost through the other name. `cr_ivar_set_targeted` therefore stays. EXPERIMENT 2 landed the safe slice: `cr_ivar_writes_all_fresh` proves EVERY `@name = value` in the program evaluates to a fresh `NK_ArrayNode` (or nil), through a parenthesised sequence -- a literal, `[String].new`, `Set#to_a`, `x.map/to_a/dup/uniq/sort/...` -- so the copy IS Ruby's object, and the pin OR-s it with the targeted-store branch. Manifest delta exactly 30 programs = 18 newly-emitted + 12 that gained the `SpValue` name arm. EXPERIMENT 3 was needed to land it: those 18 pass a boxed SYMBOL as the dyn-send name and died `:op_read is not a symbol nor a string`, so the name `case` takes a `when SpValue` arm (unwrapped through a bound temp -- Crystal rejects reading the variable inside its own assignment, so the error text cannot read `v`). All 30 re-ran through the corpus harness: 18 PASS / 12 BUILDFAIL, **0 DIFF**, and the 12 changed hold their baseline verdicts (11 PASS + `str_param_borrow`'s held BUILDFAIL). Gains: `box_unbox_local_assign_cond`, `index_store_stmt_receiver_first_poly`, `inherited_ivar_late_widen_layout`, `ivar_array_foreign_push_shapes`, `ivar_array_pushed_via_singleton`, `send_arm_nullable_number`, `send_name_from_container`. 11 REFUSED->BUILDFAIL exposures recorded in `## NEXT`; 6 arg-write PASS shapes stay refused because freshness must be asked at the CALL SITES, per instantiation. Gate green, agree=180, manifest 2,896 emitted. HEAD expects **2,727 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 129 / REFUSED 6,263**.
Iteration of the 2026-12-06 run, phase n307 (`frozen?` on the receivers the emitter can PROVE frozen; **2 REFUSED->PASS**): `File::SEPARATOR`/`PATH_SEPARATOR`/`NULL` are frozen String constants (`cr_file_const_frozen_str`, guarded against a program's own or a lexical `File`); Ruby COPIES OUT of `ENV` and freezes the copy, so `ENV[k]`, `ENV.fetch(k)`, `ENV.delete(k)`, `ENV.to_h[k]` and an `ENV.to_a` pair element answer true while `ENV.assoc(k)[0]`/`ENV.rassoc(v)[0]` are the SUPPLIED object and recurse (`cr_recv_is_env_hash` + `cr_env_copy_frozen`; the analyzer lowers `ENV.to_h`/`assoc`/`rassoc` to the receiverless `__env_to_h` call, so the recognizer keys on the call NAME); and a `String | SpStr` conditional whose arms answer different `frozen?` values is a run-time KIND test `(<recv>).is_a?(String)` (`cr_frozen_kind_test`), which replaces a static branch fold that measured a ZERO-program delta. Manifest 2,874 -> 2,876 emitted with no `-` row (no already-emitted text moved); the 299-program `frozen?`/`ENV` subset moves 52/3/244 -> 55/3/241 -- the two targets plus `test_exception_freeze`, which is n305's credit and must not be counted again (HEAD is 2,718, not 2,719). Kept corpus-dead (0-line manifest delta, probe-verified): the boxed-receiver fold. Reverted: a general local hop in `cr_str_frozen_static` (it doubles as the mutability/`clone` scan's oracle; the hop flipped `test_share_strings_hash_transform_params` PASS->REFUSED) and a node-keyed `NilUseTally` (`reads=7 safe=6` -> `reads=10 safe=7` -- both sides count VISITS). Two process traps this turn cost real work, both already in STATE and both re-hit: a `git checkout src/codegen_crystal.c` issued to revert ONE probe DISCARDED the whole uncommitted rung (restored from `/tmp/opencode/cg.n21.keep` -- commit the rung BEFORE probing further), and a census run from a binary copied to `/tmp` reported 9,155 identical refusals (use `bin/spinel.head`). That census, per exact method name, is the next item's frontier map. Full gate green (`agree=178 refuse=18 diverge=0`, inventory 38 rows). `experiments/2026-12-06-frozen-static-receivers.md`.
Iteration of the 2026-12-06 run, phase n306 (MEASURED AND REVERTED -- the frozen-container Ruby-order argument rung, 0 PASS for 4 exposures; also the turn that re-landed n306's own lost record): the previous session built the rung (receiver+argument temps, `SpFrz.check`, the call re-emitted through a substitution table), probed it byte-identical to CRuby, and died before committing, so this turn first restored its record, then measured it: a full-corpus `SPINEL_CRYSTAL_WHYS=1` census says 377 programs mention `freeze`/`frozen?`, 33 emit a container-freeze refusal, and 3 carry it alone -- none blocked by argument order, so the manifest delta was exactly four REFUSED->BUILDFAIL programs on four different parked rungs and zero PASS. Reverted (tree at `eec2ba6d8`'s source), gate green (`agree=178 refuse=18 diverge=0`, manifest 2,874/6,285). Kept as work product: the census, the three named vetoes that are the family's real re-entry condition, the `cr_emit_expr(-1)`/`buf_puts(NULL)` SEGFAULT trap (41 keyword-splat programs), and the frontier table (`experiments/2026-12-06-frontier-histogram.md`) including the survey's masked-name inflation. Next item assigned: `frozen?` on the statically frozen receivers (ENV copies, `File::SEPARATOR`/`PATH_SEPARATOR`/`NULL`).
Iteration of the 2026-12-06 run, phase n305 (the frozen EXCEPTION: `freeze`/`frozen?` on a builtin exception plus Ruby's raise semantics; **4 REFUSED->PASS**, the identity-forwarder rung MEASURED CORPUS-DEAD and removed): `ty_is_object()` excludes `TY_EXCEPTION`, so iteration 916's `SpFrz` identity registry never covered the builtin exception classes and `freeze`/`frozen?` on one refused by name (the `gone[]` table). The rung is two pieces. (1) A zero-argument `freeze`/`frozen?` call arm on a `TY_EXCEPTION` receiver emits `SpFrz.freeze(e)` / `SpFrz.frozen?(e)` (`sp_frz_rgn_opt`/`sp_frozen_rgn` when `cr_recv_is_nilable` makes the slot `T?`), gated on `has_freeze_call`, the condition that already emits the registry. (2) Ruby's raise rules, probed against live CRuby 4.0.9 (`/tmp/exp/n305/probes/`, three hypotheses disproved before the third held): a frozen exception that ALREADY carries a cause -- i.e. it has been raised -- is re-raised as an UNFROZEN copy (`e = e.dup if SpFrz.frozen?(e) && !e.sp_cause.nil?`) while the original keeps its own cause; a frozen exception never raised is raised AS ITSELF with no implicit cause (`&& !SpFrz.frozen?(e)` on the implicit stamp); and an explicit `cause:` (including `cause: nil`) no longer CLEARS an existing cause -- `e.sp_cause = c if !c.nil? && !c.same?(e)`, where the emitter's old `e.sp_cause = nil` was a latent divergence. The `cause:` TypeError and circular-cause checks fire regardless of the frozen bit and keep their answers. Gains are `test_exception_freeze`, `test_exception_explicit_cause_replaces`, `test_frozen_exception_no_implicit_cause`, `test_modifier_rescue_keeps_cause`, all four REFUSED->PASS byte-identical to CRuby 4.0.9. Manifest delta EXACTLY 16 rows: those four NEW-EMIT rows (**2,870 -> 2,874** emitted of 9,159) plus the twelve `sp_raise`/`sp_raise_cause` users whose prelude text changed; all sixteen re-ran through the corpus harness -- eleven hold PASS, `test_raise_boxed_cause` holds its BUILDFAIL. The 698 programs that mention `freeze`, `frozen?` or `cause` re-ran with the HEAD binary and the new one: 175/3/6/514 -> **179/3/6/510** (PASS/DIFF/BUILDFAIL/REFUSED), so the four moves are the ONLY transitions and an awk join against `test/crystal_corpus_baseline.txt` reports **0 PASS regressions, 0 new DIFF**. MEASURED AND REJECTED the same turn: an identity forwarder `cr_recv_is_obj_forward` for `x.freeze` on an `ty_is_object` receiver (code kept at `/tmp/exp/n305/dead_cr_recv_is_obj_forward.txt`) -- **0 of the 27** sole-obstacle `freeze`/`frozen?` programs have that shape, every object-shaped one already defines its own `freeze`; and `frozen?` on a `String | SpStr` union parameter through the identity registry, which is UNSOUND because Crystal's `String` is a Value compared by contents, so two distinct frozen literals of equal text collide in `reference_object_id`. Full gate green, inventory clean at 38 rows. HEAD reads **2,716 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED 6,285** (n305's own note said 2,712/119/6,288; iteration 20's reconciliation corrected it to HEAD's honest count -- the measured run 2,708 plus n301-n305's eight verified forward steps, confirmed by a 36-program corpus-harness subset with 0 regressions). NEXT: `freeze` on a Hash receiver -- lift `cr_container_mutator_name`'s veto by emitting the frozen check at the Hash mutator sites (see `## NEXT`).

Iteration of the 2026-12-06 run, phase n302 (`@x ||= v` on a class instance variable: 2 REFUSED->PASS; the union/boxed arithmetic operand MEASURED AND REJECTED): the assigned item was worked first and disproved -- a hand-patched `sp_add_dyn` kind dispatch does clear `Int64#+` against `Int64 | String` and against `SpValue`, but `test_index_opw_local_hash_recv_root` then stops on three unrelated seams (`Hash(String, Int32)#size`, where Crystal resolves `size` through `Array#size`; `[].to_h` against `Array(SpValue)`; a `Symbol | Hash(SpValue, SpValue)` key) and `test_poly_each_struct_elsewhere` on two, so the rung buys 0 PASS; the spelling and seam tables are in `experiments/2026-12-06-union-boxed-binop-measured.md`. A fresh sole-obstacle survey over the 6,292 refused programs (2,315 with ONE obstacle; the shipped survey script collapses quoted names to `'X'`, so the raw per-program `SPINEL_CRYSTAL_WHYS` logs were aggregated instead) put poly/unknown ivars first at 189, and `@x ||= v` was the cheapest claimable slice there: `cr_emit_expr_raw` now claims `NK_InstanceVariableOrWriteNode` for a declared class's ivar and spells `(@x ||= <v>)` in an instance method of a declared class (a class method, `main`'s ivar and an instance_eval/exec block stay the shared named refusals; the statement switch's `default:` delegates, so one arm covers both positions). Deciding gate: the SLOT's kind from `cr_ivar_type`, never the node's analyzer type -- the node type joins the read's nil, so `@seen ||= false` reads POLY. Refused by name: a container carrier (`cr_ivar_carrier_ty`: POLY, UNKNOWN, POLY_ARRAY, STRBUF, the poly hashes -- `||=` cannot keep Ruby's identity), an empty container literal value, a mutable-String value, `main`'s ivars, an instance_eval/exec block, and `cr_ivar_compound_written` (a compound `op=` on the same ivar while its slot is nilable and not TY_INT -- exactly the condition under which the emitter routes `@x op= y` through `sp_nilint_op`); the first version's blunt "any compound write" refused the baselined PASS `test_ivar_conditional_nil`, so the gate mirrors the emitter. Measured language fact behind the four stays-refused: Crystal never narrows a nilable ivar after `@x ||= v`, `@x = @x || v`, `@x = 1.5 if @x.nil?` or a temp round-trip, so `@sum ||= 1.5` beside `@sum += x` needs a boxed slot plus Ruby truthiness. Gains are `test_ivar_conditional_nil` and `test_yield_inline_arg_caller_context`, both byte-identical to CRuby 4.0.9; manifest delta EXACTLY those two NEW-EMIT rows (2,869 emitted / 6,290 refused); a 122-program `||=`-shaped subset re-run through the corpus harness reports exactly those two transitions -- **0 PASS regressions, 0 new DIFF** (the subset join must key on the test NAME: `results.txt` and the baseline are `STATUS name`, so sorting the raw line sorts by status and the join silently returns nothing). Full gate green (agree=178, refuse=18, diverge=0, inventory clean at 41 rows, `crystal_status.sh --check` green with the unchanged measured=20261206-085205 claim). HEAD expects **2,711 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED 6,290**. NEXT: `@x ||= v` where the SLOT is boxed -- Ruby truthiness plus `sp_box`, since boxed `false` is truthy in Crystal.
Iteration of the 2026-12-06 run, phase n299 (`encoding` on a fresh-literal read: +1 PASS) and the ADOPTION of run `20261206-085205`: the assigned item was censed before implementing (`experiments/2026-12-06-encoding-on-fresh-literal-read.md`) -- of the 78 programs whose emit log mentions `encoding`, exactly **one** has it as its ONLY obstacle, so the rung was written for that shape, not for the name. `cr_str_enc_name` (the static walk that answers `.encoding` for an immutable String, n861) learned one new hop: a constant-index read of an `ArrayNode` answers the selected literal element's own encoding, entered **only** through a new `held` flag that the single-write-LOCAL-READ recursion sets and every other entry point clears -- because folding `<recv>.encoding` emits no receiver, the INLINE `p ["a", 1][0].encoding` keeps its named refusal (probed: it still refuses, and the fold's `held=0` path is what keeps the baselined `test_string_beside_int_class_names` honest). Ruby's negative index is adjusted by the literal's length, a non-constant or non-integer index falls through to the refusal. Hand-patched `.cr` verified byte-identical to CRuby 4.0.9 BEFORE the emitter changed. Manifest delta **exactly one program**; a 27-program encoding/`SpEncoding` subset re-ran **21 PASS / 4 REFUSED / 2 BUILDFAIL** with the target the only move -- **0 PASS regressions, 0 new DIFF**. Full gate green (**agree=178, refuse=18, diverge=0**, inventory clean at 38 rows). The turn then RE-BASELINED: `crystal_corpus_delta.sh --prev .agent-loop/corpus/20261206-052722` over 12 jobs gave `20261206-085205` (kind=delta, 9,159 programs) at **2,708 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 119 / REFUSED 6,292**; `crystal-corpus-gate: PASS (0 regressions)`, its four transitions are exactly n297's two `b` gains + n299's `encoding` gain + the `test_index_opw_local_recv_root` REFUSED->BUILDFAIL exposure n297 recorded, and the inventory accepts its 38 DIFF programs (0 fixable). The run dir is archived in `.agent-loop/corpus/` (provenance says dirty=2: the measured binary carried the uncommitted n297+n299 emitter change), `history.tsv` carries its row, `test/crystal_corpus_baseline.txt` carries its verdicts and the `claim:` line reads `measured=20261206-085205`; `crystal_status.sh --check` is green with no warning. HEAD equals the adopted run. NEXT: `sp_getbyte_any` for a `String | SpStr` receiver (`test_index_opw_local_recv_root`, the exposure above, ONE rung), alternative the `__spubn1` emitter defect.
Iteration of the 2026-12-06 run, phase n298 (RECONCILIATION TURN -- measured and REVERTED, no source change lands): the tree arrived dirty with the `hash` item already half-written by the previous session -- one string `"hash"` in the `cr_builtin_ok` name allowlist (`src/codegen_crystal.c:21992`) plus the manifest delta that follows from it (the 7 census programs move from `-` refused to a hash). Re-built (rc=0, bin 07:38:45 > src 07:37:30, and `--target crystal` emits 55,748 bytes for `uniq_user_eql_hash`, so the verdict below is not the stale-binary artifact) and ran exactly those 7 through `crystal_corpus.sh` against live CRuby 4.0.9: **1 PASS / 4 DIFF / 2 BUILDFAIL**. The emission delta is only those 7 previously-REFUSED programs, so no baselined PASS could move, but four new DIFFs is four hidden divergences bought for one PASS and the contract forbids that. Measured causes, none of them a hash NUMBER: `uniq_user_eql_hash` DIFF (`Array#uniq` must dedupe by the USER's `eql?`+`hash` pair; Crystal's `Hash` uses `hash(hasher)`+`==`), `boxed_struct_hash_agrees` DIFF (boxed-Struct forwarding, the parked union-member seam), `hash_reader_dispatch` DIFF (output truncates: `no implicit conversion of nil into Integer` where CRuby prints `nil`/`9`/`true` -- the program's own `attr_reader :hash` / `def hash = @k * 2` is never dispatched), `sym_to_s_hash_key` DIFF (EMPTY output: `Missing hash key: "gamma"`, a String key built from `Symbol#to_s` not finding its entry), `env_full_surface` BUILDFAIL (`wrong number of arguments for 'ENV.fetch' (given 0, expected 1..2)` -- `hash` was never its blocker), and `poly_array_uniq_bang_dups` BUILDFAIL (`undefined local variable or method '__spubn1' for top-level` -- **an emitter defect in the `uniq!` value-position temp, reachable without `hash` and worth an item of its own**). Only `float_negative_zero_hash` is clean (CRuby answers `true` for `(-0.0).hash == (0.0).hash` and so does the plain `.hash`), and its arm cannot be the NAME: an allowlist entry grants the call on every receiver kind at once. REVERTED with `git checkout --` on both files, rebuilt (bin 07:59:51 > src 07:58:35), and re-checked that `test/uniq_user_eql_hash.rb` refuses by name again (`method 'hash' is not in the Crystal subset`) with the manifest back at **2,867 emitted / 6,292 refused**. Record: `experiments/2026-12-06-hash-allowlist-reverted.md` (verdict table, per-member rung each program actually needs). HEAD and the claim line are UNCHANGED at **2,707 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 120 / REFUSED 6,292** measured `20261206-052722`; `## NEXT` is re-pointed at n297's first exposure, `encoding` on a mutable String (`test_encoding_inspect_binary`), with `sp_getbyte_any` for a `String | SpStr` receiver as its twin and the `__spubn1` defect named.
Iteration of the 2026-12-06 run, phase n296 (ADOPTION TURN, no source change): the driver's delta run `20261206-052722` (kind=delta, head=b138dc7f6, dirty=0, Crystal 1.19.1 / CRuby 4.0.9, finished 05:29) is adopted -- `test/crystal_corpus_baseline.txt` re-baselined IN PLACE from its `results.txt` (keys and order verified identical first: `diff` of the two key columns is empty, 9,159 rows, 13 status rows rewritten), giving **2,705 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED 6,296**. Against the 2,692 baseline that is **0 regressions** and **13 forward steps**, and they are exactly the ten emitter commits since run `20261205-124328` (`4ed8462c6..b138dc7f6`): n284, n285, n288-n295, whose claimed gains sum to 13 (10 REFUSED->PASS: `class_body_singleton_class_of_const`, `cls_fact_super_builtin_answers_self`, `default_call_name_body_local`, `inlined_param_cell_binding`, `main_singleton_class_self_beside_object_method`, `range`, `rescue_binding_captured_local`, `singleton_class_visibility_def`, `super_freeze_object`, `toplevel_include_yield_value_tail`; 3 BUILDFAIL->PASS: `call_operand_conditional_in_order`, `call_operand_past_eighth_in_order`, `poly_blockless_map_enum`). `crystal-corpus-gate: PASS (2705 PASS baselined, 0 regressions)`; `crystal-diff-inventory: PASS (38 DIFF programs classified)` -- 31 structural, 7 environmental, **0 fixable**, **0 owed** (n293's `yield-value` row was recorded MOOT at n294 and never added; the surviving `yield-value` row `test_yield_receiver_builtin_itself_hash_and_case_methods` is still a DIFF). The `claim:` line now reads `measured=20261206-052722` and HEAD equals the adopted run. NEXT: `String#b` (and `Integer#b`) -- the binary-encoded copy; census first (six programs refuse on `b` alone).
Iteration of the 2026-12-06 run, phase n294 (`the raise-only block-tail arm stops at a nested block`, +1 PASS, a DIVERGENCE closed): the arm at `src/codegen_crystal.c:28498` appends a trailing `nil` so Crystal can infer a block whose tail is a call every path of which raises, and the deciding walk `cr_subtree_has_void_call` (`:27607`) descended through EVERY ref including the tail call's own `block` ref -- so a `raise` living inside a NESTED block made the tail look `TY_VOID` and the enclosing block answered `nil` where Ruby answers the call's value. Diagnosis proven before touching the emitter: `raises?` is NOT typed VOID (its emitted body answers `false`, or `true` from `rescue DbErr`), and hand-deleting the outer `nil` from the emitted `.cr` moved `test_toplevel_include_yield_value_tail` two lines closer to CRuby before stopping on the third statement (the same shape through `T.raises?`), i.e. one seam, two sites. The walk has exactly ONE caller (the arm) plus its own recursion, so the census of every block tail that reaches it is the emission delta of the one-line change over the corpus -- two manifests, generated with the pre-change binary copied to `bin/spinel.head`, joined on the name column: **five programs** (`test_ensure_keeps_string_raise_cause` 3 nils, `test_fail_diverges_like_raise` 1, `test_gc_roots_beyond_array` 11, `test_raise_only_method_more_positions` 1, `test_toplevel_include_yield_value_tail` 2) and EVERY dropped line follows a nested block's `end`/`end)`/`))`; 2,857 emitted programs are untouched, so iteration 675's own population survives (its canary is one of the five and still PASSes). Fix is the two-kind stop: `NK_BlockNode`/`NK_LambdaNode` return 0 (the nested block keeps ITS OWN `nil`, because the arm runs for it too); arguments, ternaries and `&&`/`||` chains are still walked, and a `&-> { raise }` is covered by the LambdaNode arm (no `NK_NumBlockNode` exists in this node table). `crystal_corpus.sh` over exactly those five: PASS 4 / DIFF 1 -- **1 REFUSED->PASS** (`test_toplevel_include_yield_value_tail`, byte-identical to live CRuby 4.0.9 AND to its pinned `.expected`), three baselined PASSes held, `test_gc_roots_beyond_array` holds its environmental oracle-drift DIFF, **0 PASS regressions, 0 new DIFF**, so n293's owed `yield-value` row is MOOT and was not added. Two census corrections handed forward: the other `yield-value` row `test_yield_receiver_builtin_itself_hash_and_case_methods` is NOT this family (its emission does not change; its missing `:Ab`/`"abc"`/`:ab`… lines are `capitalize`/`downcase`/`upcase`/`swapcase` with a String site beside a Symbol one = the parked emitted-union member list), and a binary copied outside `bin/` cannot find `builtins/enumerable.rb` and refuses everything, which produced a first, bogus census of "all 2,862 emitted programs changed". Manifest diff is exactly those five hashes (2,862 emitted / 6,297 refused, unchanged); full gate green (**agree=178, refuse=18, diverge=0**, inventory clean at 38 rows). See `experiments/2026-12-06-block-tail-nested-block-void.md` (probes, census table, per-program table). HEAD: **2,704 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED 6,297** (baseline still the measured 2,692 run `20261205-124328`, now 9 emitter commits old -- the driver runs at 10). NEXT: `private def self.x`/`protected`/`public` in a `class << X` body (the cheapest of n292's four `class << obj` rungs; refused today as `method 'private'`; three programs refused, and the target bundles five shapes so census before designing).
Iteration of the 2026-12-06 run, phase n293 (`an index read on a block-form call, dot-called`: +2 PASS, 1 REFUSED->DIFF at a pre-existing seam): the assigned bucket's premise was re-measured before implementing and both halves were wrong -- no program indexes a self-returning iterator (the receivers are `map`/`select`/`find`/`transform_keys`/`transform_values`/`Hash.new { }`, and `.first`/`.last` are the SAME node because the analyzer lowers them to this index read), and Crystal **1.19.1** (not 1.21, as iteration 231's comment said) parses `[10,20,30].map { |q| q }[1]` with the postfix on the call; what does not build is the emitter's own text, because `cr_emit_block` closes a `do` block with `end` AND A NEWLINE, so a line-initial `[` opens a new expression (`expecting token ')', not '['`). The spelling that builds was probed first: `... do |q| q end .[](1)` answers 20 and `.[]?(9)` answers nil, so `cr_emit_index_call` sets `blkix` for a `cr_node_is_blockcall` receiver and writes the dot call instead of the bracket pair (chosen over parenthesizing, which iteration 231 measured as BUILDING divergent programs). Claiming it for EVERY block call was measured before narrowing (refusal disabled): 0 PASS / 8 BUILDFAIL / 3 REFUSED over the 11 -- the VALUE was the blocker, not the refusal -- so `cr_idx_blk_value` claims only where the emitter already answers Ruby's value: the receiver call's own receiver is a literal Array/Range, the call's analyzer type is an array kind, the name is a materializing iterator (map/collect/select/filter/reject/filter_map/flat_map/collect_concat/grep/zip/sort/sort_by/compact/uniq/reverse/take_while/drop_while), `argc == 1` and no block on the read. That is exactly the gate that keeps the two load-bearing canaries refused (`test_issue_3235`'s `.first` on a LOCAL's map, `test_string_range_walk_upto`'s `.last` on a `to_a`'s map -- both non-literal receivers) plus `find { }[1]` (nilable) and the Hash transforms. 2 REFUSED->PASS byte-identical (`test_range`, `test_default_call_name_body_local`); manifest delta exactly 3 new-emit rows (2,859 -> 2,862 of 9,159, refusals 6,300 -> 6,297) so no other baselined verdict can move; 0 PASS regressions; gate green (agree=178, refuse=18, diverge=0, `crystal_status.sh --check` PASS). ONE REFUSED->DIFF: `test_toplevel_include_yield_value_tail` builds and raises `FAIL: raising block` where CRuby prints ok -- measured as a PRE-EXISTING seam the whole-program refusal was hiding (isolated to the program's first 34 lines with no index read, failing at `t1.cr:1888`), caused by `cr_emit_block`'s raise-only tail arm appending `nil` because `cr_subtree_has_void_call` walks every ref blind and counts a `raise` inside a NESTED block as the tail's own void value, making the block `(Bool | Nil)`. Its inventory row (key `test_toplevel_include_yield_value_tail`, family `yield-value`, disposition structural) is OWED at the next adoption -- adding it now fails `crystal_diff_inventory.sh` ("stale inventory row(s)"), verified. The 8 that still refuse carry the new reason text, so the bucket's histogram key changed. See `experiments/2026-12-06-index-read-block-call.md` (census table, 4 probes). HEAD: **2,703 PASS / DIFF 39 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED 6,297** (baseline still the measured 2,692 run `20261205-124328`). NEXT: that block-tail void-through-a-nested-block arm (a divergence, and it also owns the baselined `test_yield_receiver_builtin_itself_hash_and_case_methods`), alternative `singleton_class_visibility_def`.
Iteration of the 2026-12-06 run, phase n292 (`class << Const` reopens the type it names, +1 PASS; commit-and-verify turn): the previous session in this tree died with a COMPLETE step uncommitted, so this turn re-derived every claim of it before committing rather than trusting the working tree. Re-verified: clean `make -j` build (binary mtime checked, the pipeline-loses-status trap), the emitted `.cr` for the target builds `--release` and its output is byte-identical to live CRuby 4.0.9 AND to the pinned `.expected` (`before` / `in Ext's singleton class` / `after` / `:helped`), the manifest delta is exactly ONE new-emit row (`comm` of sorted manifests: `test_class_body_singleton_class_of_const` is the only added line and `-` its only removed line, 2,859 emitted of 9,159), the ivar guard fires on a hand-written `class << Reg; def self.count; @items.size; end; end` neighbour (`cr_node_has_kind`'s 4th argument is the STARTING depth, so the call passes 0 for the full 48-level walk), and one neighbour's status was proven to belong to n291 (emission-only revert + rebuild: `test_main_singleton_class_self_beside_object_method` already emitted at HEAD), so this rung's own gain is 1, not 2. The 171 programs that mention `class <<` re-run as PASS 11 / DIFF 1 (the baselined `test_ruby_engine_guarded_return`) / REFUSED 159 with exactly two moves, both REFUSED→PASS; full gate green (**agree=178, refuse=18, diverge=0**, inventory clean at 38 rows, `crystal_status.sh --check` PASS). HEAD: **2,701 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED 6,300** (baseline still the measured 2,692 run `20261205-124328`). NEXT: an index read on a `do … end` call (11 sole-obstacle programs, iteration 231's `end[...]` refusal) -- and this turn's probe corrects that item's premise: Crystal 1.21 parses `arr.map do |q| q end[0]` with the postfix on the CALL and answers what the parenthesized form answers (`b1.cr`/`b2.cr`), so parens are not the fix; `arr.each do |q| q end[0]` dies `undefined method '[]' for Nil` because Crystal's `Array#each` answers Nil where Ruby answers the receiver, so the item is the self-return-VALUE gate, not the parse.
Iteration of the 2026-12-06 run, phase n291 (`class << self` at the top level, +1 PASS): the assigned `class << obj` bucket was censed before implementing -- a temporary `SP_SCLASS_DBG` print at `cr_emit_stmt` consulting `mc_def_named("self")` / `mc_class_by_name` / `mc_class_singleton` for all 11 programs (reverted; `experiments/2026-12-06-class-singleton-top-level-self.md`) -- and that census DISPROVED the handoff's one-node-kind framing: 5 of the 11 have the `SingletonClassNode` in NO scope body (analyzer hoisting, iteration 517's blocker), 2 sit in a class body (`class C`; `class Float`, whose node never reaches `cr_emit_stmt` because `cr_cls_core_reopen_name` guards the core reopen) and 4 are top-level statements, 3 on `self` and one on the constant `File`. A direct Crystal probe (`class Object; def k; end`, then `Foo.new.k` -> `undefined method 'k' for Foo`) proved Ruby's rule -- a top-level `class << self` opens Object, so the method is visible on EVERY object -- is not expressible generally in either direction, so only the shape whose calls are all statically resolvable was claimed: `cr_emit_top_sclass`, gated on the receiver peeling to a `SelfNode` AND `mc_def_named(g->c, "self")` existing (the two agree exactly on the defs `mc_number_top` numbered `<name>__main<n>`; disagreeing means a class-body or hoisted def), body emitted def-by-def through the ordinary `cr_emit_method`, and refused BY NAME for a non-def body statement, a rescue operand or ensure body, a singleton `attr_*`, `defined?`, or any program calling `instance_eval`/`instance_exec` -- measured, not theoretical: `test_main_singleton_object_method` binds `h` inside `A.new.instance_eval { h }`, where Ruby answers `A#h` (40) and the bare-call rule would answer main's `h__main4` (30), so `cr_sclass_body_rebinds` keeps it refused rather than ship a wrong number. Two call-site seams came with it: the main-singleton rule in the method-name resolver fires only for a BARE call or an explicit `self` receiver (an explicit non-`self` receiver is a `class Object` lookup, which Crystal says is undefined), and a bare call on `Object.new` takes the main spelling when only a top-level def answers the name (`cr_recv_is_object_new`, declining a receiver-bound block, any class's own instance method of that name, and a receiver written `Object`); the unconditional `sp_obj_must_exist` helper was measured and REJECTED because it would re-emit all 615 programs carrying a top-level def. 1 REFUSED->PASS (`test_main_singleton_class_self_beside_object_method`, byte-identical to live CRuby: `k`, `main`, `k`, `main`), the 11-program bucket subset re-runs PASS 1 / REFUSED 10 with 0 regressions, manifest delta exactly one row refused -> emitted (**2,857 -> 2,858** of 9,159) so no baselined verdict can move, gate green (agree=178, refuse=18, diverge=0, inventory clean at 38 rows, `crystal_status.sh --check` PASS). A full `SPINEL_CRYSTAL_WHYS=1` re-emission at this HEAD (9,159 programs, ~2.5 min at `-P 12`) independently confirms **6,301** refusals and re-sizes the `class << obj` sole-obstacle bucket to **15** -- the 10 that stay refused plus 5 the n289/n290 rungs exposed -- and its whole sole-obstacle histogram is now in `## NEXT` (re-derived with the iteration-481 aggregation, so it is NOT comparable with the n289 first-obstacle numbers). HEAD: **2,700 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED 6,301** (baseline still the measured 2,692 run `20261205-124328`). NEXT: `class << self` in a class/module BODY and `class << <Constant>` -- 6 reachable programs of the 15, with the `attr_accessor` / body-constant / visibility-modifier / `class << Const` slices and the hand-patch experiment written out in `## NEXT`.
Iteration 5 of the 2026-12-06 run, phase n290 (`super` that reaches Ruby's `Object`: the `freeze` arm, +2 PASS; reconciliation turn): the previous session's uncommitted change was re-verified and committed -- build current, both targets re-run **PASS** in the corpus harness, four of the eleven neighbours re-checked as still refusing with the same why, and the full gate green (**agree=180**, refuse=18, diverge=0, manifest clean, inventory clean at 38 rows, `crystal_status.sh --check` PASS). `cr_super_ok` answers the new code 4 for a `def freeze` in a class with no written superclass whose call forwards nothing, and both `super` sites spell it `SpFrz.freeze(self)`: the n916 identity registry's `T -> T` is exactly Ruby's `Object#freeze` (freezes the receiver, answers it -- probed on live CRuby 4.0.9). The census that made the rung small is `experiments/2026-12-05-super-object-freeze.md`: the 13 sole-obstacle `super` programs are 2 `freeze`, 4 exception-class `initialize` (a reopened builtin's parent, or under a `message`/`to_s` override -- the n510 guard) and 7 each in another area, so `respond_to?`, `const_missing`, `inherited` and the two module-method shapes stay REFUSED **by decision** (answering `super` at `respond_to?` is the n41-43 builtin census for a COMPUTED name against one program). Load-bearing guards, each probed: `fwd == 0` (a forwarded argument is Ruby's `ArgumentError`), `!is_struct && !is_data` (a Crystal VALUE type is keyed by `hash` and the call would answer a COPY), `cr_exception_superclass(...) == NULL`, `!comp_class_is_module` (a module's `super` resolves at inclusion time), `!cr_chain_has_def_after(g, cur_class, "freeze")` (an included `freeze` is who Ruby calls; `cr_anc_after` answers -1 for a `prepend`) and `g->has_freeze_call` (the condition that emits `SpFrz`). 2 REFUSED->PASS byte-identically (`test_super_freeze_object`, `test_cls_fact_super_builtin_answers_self`), manifest delta exactly those two NEW-EMIT rows (**2,856 -> 2,858** emitted of 9,159 -- the 2,855/2,857 the handoff carried was one row low), 0 PASS regressions, 0 new DIFF. Also measured this turn: the other live `agent_loop.sh` (pid 3666608) belongs to `/home/nelson/workspace/ruby/spinel/vss3d`, so this tree has one writer. HEAD: **2,699 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED 6,302** (baseline still the measured 2,692 run `20261205-124328`). NEXT: `class << obj` (11 sole-obstacle programs, `NK_SingletonClassNode`), with the receiver-split census and the `fprintf` experiment written out in `## NEXT`.
Iteration 3 of the 2026-12-05 run, phase n289 (`proc { }` in the slot Ruby's nil init creates, +2 PASS): `cr_proc_local_uses_ok` refused any second write to a Proc local, so the idiomatic `pr = nil; pr = proc { ... }; pr.call(x)` refused although the emitter already spells every read of it `sp_nil_recv(pr, "call").call(...)` -- Ruby's exact `undefined method 'call' for nil`. An extra same-scope write is now skipped when its value node is `NK_NilNode`; a write of any other VALUE still refuses, because the slot would then hold two different Procs. The claim stays shape-gated on measurement: a temporary `SPINEL_PROC_ALL` switch pinning every receiverless `proc`/`lambda` literal (reverted) gave 4 PASS and 3 NEW DIFFs (`int_unbox_nil_sentinel`, `proc_return_nested_ensure`, `string_param_mutate_byref`: the mutable-String shared handle and a `return`-through-`ensure`). `test_inlined_param_cell_binding` and `test_rescue_binding_captured_local` REFUSED->PASS byte-identically, manifest delta exactly those two NEW-EMIT rows (2,855 emitted of 9,159), so no baselined verdict can move -- an unclaimed `proc` call refuses the whole program; 0 PASS regressions, 0 new DIFF (inventory clean at 38 rows), gate green (agree=178, refuse=18, diverge=0). The 34 that still refuse: 17 rest/optional/destructured block parameters, ~7 with no `.call` site to type them (the Proc-VALUE model), 2 top-level `return`, the rest the mutable-String handle / capture cells / `&proc` / boxed-poly dispatch; non-local jumps stay refused because Crystal's lambda `return` answers from the DEFINING method where Ruby's `proc { return }` returns from the CALLER's frame and raises `LocalJumpError` (probed). See `experiments/2026-12-05-proc-literal-sole-obstacle.md`. HEAD: **2,697 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED 6,304** (baseline still the measured 2,692 run `20261205-124328`). NEXT: a `super` that reaches Ruby's `Object` in a class with no written superclass (13 sole-obstacle programs; `initialize` x6 and `freeze` x2, both probed against CRuby 4.0.9). WARNING carried forward: two `scripts/agent_loop.sh` drivers are live in this tree (3268828, 3666608).
Iteration of the 2026-12-05 run, phase n288 (Ruby's blockless `map` Enumerator VALUE on an untyped receiver, +1 PASS): the value is a gated generic `struct SpEnumV(S)` carrying the SOURCE and the PENDING METHOD, with `sp_enum_elems` (`to_a`/`size`) and `sp_enum_each_op` (`each`, and the call's own block form) appended to the prelude under `uses_enum_value`; a shape classifier, `cr_enum_source_kind`, answers SOME (one concrete container: a literal, a single-write local, an index read of a literal or of a Hash literal whose values are arrays, a ternary of containers) versus OTHER (a union of shapes), because the SHAPE of the emitted value, not the analyzer type, decides which spelling compiles — the carrier arm takes either, the union BLOCK arm only OTHER, and the `tap` self-return wrap only SOME (which also closes the latent `h[:k].each { }`-in-value-position divergence: Crystal's `each` answers NIL); a boxed/poly carrier is excluded on purpose (a `cr_node_is_spvalue` gate regressed the baselined PASS `test_boxed_float_array_empty_sum`) and `map` on a CONCRETE array keeps its named refusal because Ruby's answer there is LAZY. `test_poly_blockless_map_enum` BUILDFAIL->PASS byte-identically to live CRuby 4.0.9 (16 lines), emission manifest delta exactly that ONE program (2,853 emitted, unchanged) so no other verdict can move, the 78-program enum/iterator subset re-run before and after shows exactly one transition — the target — with its three lazy-Enumerator neighbours still REFUSED and `test_int_step_blockless_enumerator` still BUILDFAIL, 0 PASS regressions, 0 new DIFF (inventory clean at 38 rows), gate green (agree=178, refuse=18, diverge=0). HEAD: **2,695 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED 6,306** (baseline still the measured 2,692 run `20261205-124328`). NEXT: `proc { }`, the largest sole-obstacle method-name bucket (36 programs measured with the current binary). WARNING carried forward: two `scripts/agent_loop.sh` drivers were live in this tree during this turn (pids 3268828 and 3666608) — the hazard that lost the earlier n288 session its edit; this turn's work is committed, so nothing is at risk now.
Iteration 7 of the 2026-12-05 run, phase n285 (a Struct/Data class with a `class` reopen is declared once, +1 PASS; reconciliation turn): the previous session's uncommitted change was re-verified (build, `crystal_emission_manifest.sh check`, the 7-program delta re-run, the full gate) and committed. Pass 1 declared the type twice for `Record = Data.define(...)` + `class Record` — the class-statement arm and the `NK_ConstantWriteNode`/`cr_struct_def_ci` arm wrote byte-identical blocks, so a CONSTANT in the reopen's body hit Crystal's `already initialized constant Record::NAMES` (duplicate methods are legal Crystal, which hid the family); `cr_toplevel_class_stmt_for` now makes the class statement the declaration of record and the factory arm writes nothing for it. `test_call_operand_conditional_in_order` BUILDFAIL->PASS byte-identically to live CRuby, manifest delta exactly 7 programs all re-run 7 PASS, 0 PASS regressions, 0 new DIFF, gate green (agree=178), status --check PASS. HEAD: 2,694 PASS / DIFF 38 / BUILDFAIL 119 / REFUSED 6,306 (baseline still the measured 2,692 run `20261205-124328`). NEXT (as written then): parenthesize the required-arity `raise ArgumentError` guard in value position (n284's residual, a latent emitter bug), canary `test_missing_positional_arg_warns`.
Measurement follow-up to n285 in the same iteration (no source change, no phase entry — nothing is emitted differently): the NEXT item above was measured and CLOSED as a no-op — `test/missing_positional_arg_warns` re-ran **PASS**, so n284's arity-guard BUILDFAIL was a scratch-run artifact and the bare guards are latent only. The blockless `map`/`collect` program was measured against live CRuby and is the new NEXT item with its full answer surface recorded (Ruby's Enumerator forwards the pending method to the block, so `<recv>.each` cannot answer it; a gated source+op value can). Counts unchanged at HEAD: 2,694 PASS / DIFF 38 / BUILDFAIL 119 / REFUSED 6,306.
Iteration 5 of the 2026-12-05 run, phase n284 (a bare call resolves against the calling scope, not `g->cur_class`, +1 PASS): `cr_value_may_nil_arg2`'s CallNode arm resolves a receiverless call through `cr_callee_scope(..., bare=1)`, whose bare arm needs `class_id == -1 || class_id == g->cur_class`, and `g->cur_class` names a class only while its own method bodies are emitted — so `cr_member_arg_may_nil`'s whole-table walk never saw the nil tail of `Setup.reu` for `new(reu: reu(size))` inside `def self.read` and the Data keyword ctor kept `reu : Int64`. New `cr_callee_scope_of_class(name, cid, from_cmethod)` answers a bare call from the scope the CALL NODE lives in (`comp_scope_of`), matching a scope on that class whose method kind matches the caller's; the cached answer is now context-independent. `test_call_operand_past_eighth_in_order` BUILDFAIL->PASS byte-identically to live CRuby, manifest delta exactly 2 programs both re-run (1 PASS / 1 BUILDFAIL held at `already initialized constant Record::NAMES`), 0 PASS regressions, 0 new DIFF, gate green (agree=178). HEAD: 2,693 PASS / DIFF 38 / BUILDFAIL 120 / REFUSED 6,306.
Adoption turn of the 2026-12-05 run (driver iteration 4): re-baselined `test/crystal_corpus_baseline.txt` in place from the loop-owned delta run `20261205-124328` (measured at the n283 HEAD `40fa6e995`, dirty=0; recorded corpus gate `PASS (2682 PASS baselined, 0 regressions)`, inventory clean) — 10 status rows, all forward (9 BUILDFAIL→PASS, 1 REFUSED→PASS), baseline now **2,692 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 121 / REFUSED 6,306**; phase entry `## Adoption: corpus run 20261205-124328` appended to `docs/internals/crystal-backend.md`; `.agent-loop/ADOPT` removed; claim line advanced to the run. HEAD equals the adopted run.
Iteration 35 of the 2026-12-05 run, phase n283 (a class method's name does not answer an instance reader, +1 PASS): `cr_callee_scope`'s `!bare` branch declines an `is_cmethod` scope (Ruby looks `obj.name` up on the object, and `Setup.reu` is reachable only as `Setup.reu`; the class-value route keeps `cr_callee_scope_of_node`), which stopped `read.reu` from emitting the class method's required-arity guard as its VALUE, and `cr_getter_answers_boxed_ivar` counts a Struct/Data member as assigned (`synth`) because the SYNTHESIZED constructor — not a user-written `initialize` — fills the slot, so a poly member's reader answers the box and the boxed `.sp_nil?`/`.truthy?` seam fires; `cr_ivar_assigned_in_init` itself is untouched (it feeds the n913 nilable-declaration decision); `test_cmethod_self_call_nullable_boxed` BUILDFAIL->PASS byte-identically to live CRuby, manifest delta exactly 3 programs all re-run (1 PASS / 2 BUILDFAIL held), 0 PASS regressions, 0 new DIFF, gate green (agree=178). HEAD: 2,694 PASS / DIFF 38 / BUILDFAIL 119 / REFUSED 6,306.
Iteration 34 of the 2026-12-05 run, phase n282 (exception message identity + a receiver-defined `equal?` dispatch, +1 PASS): `cr_exc_user_new_spstr` lets `C.new(<mutable String>)` for a user exception class with no `initialize` of its own pass the snapshot `((arg)).to_s` into Crystal's `Exception.new` (the build error was `expected argument #1 to 'AppErr.new' to be (String | Nil), not SpStr`), the synthesized `def message` for such a class without its own `to_s` answers the internal `@message` (else `sp_ruby_class_name(self)`) so two message reads are one object, `SpNamedError` gained the matching `def to_s : String` (Crystal renders through `to_s(io)` and answers a fresh String; probed), and `equal?` on a POLY/UNKNOWN or emitted-union receiver dispatches through an `if`/`elsif` `is_a?(K)` chain -- one arm per class owning `equal?` via the new `cr_class_own_defines`, capped at 24, `sp_ident` else arm -- so a program's own `equal?` runs where Ruby calls it; `test_exc_message_identity_user_equal` BUILDFAIL->PASS byte-identically, manifest delta 269 programs all re-run (250 PASS / 1 DIFF / 18 BUILDFAIL against 247 / 1 / 21; 0 PASS regressions, 0 new DIFF), of which `test_env_assoc_argument`/`test_env_rassoc_argument` were already fixed at HEAD by earlier phases (measured: they pass with the new `to_s` removed), gate green (agree=178). HEAD: 2,693 PASS / DIFF 38 / BUILDFAIL 120 / REFUSED 6,306.
Iteration 33 of the 2026-12-05 run, phase n281 (an `Array#delete` not-found block keeps the ARGUMENT's mutable-String handle, +1 PASS): `cr_delete_arg_keeps_handle` (the `delete` argument is a plain String literal and the enclosing top-level def has no parameter taken by a String mutator) plus the gated `sp_arr_delete_s(a, arg : SpStr) { }` helper (compares element and argument BY CONTENT, yields the handle on a miss) let the arm emit `SpStr.wrap("literal")` as the argument, so Ruby's contract — the block gets `obj` itself and a mutator on it is visible to the caller — holds; `test_fallback_block_gets_the_missing_key` BUILDFAIL->PASS byte-identically, manifest delta exactly that one program, 50-program subset 12 PASS / 38 REFUSED with the target and n280's program its only transitions, 0 PASS regressions, 0 new DIFF, new `delete_block_gets_argument` ledger case, gate green (agree=178). HEAD: 2,690 PASS / DIFF 38 / BUILDFAIL 123 / REFUSED 6,306.
Iteration 21 of the 2026-12-04 run, phase n270 (an append on a `SpStr?` element read of a REST parameter, +1 PASS): a new arm beside `cr_local_binds_bang_answer`'s emits `sp_str_shovel(sp_nil_recv(<t[k]?>, "<<"), arg)` for an element read of the enclosing top-level def's REST parameter when every call site resolving to that def (`cr_callee_scope`) puts a handle-or-nil value in the rest slot (`cr_recv_is_rest_handle_elem`; splat/forwarding arguments and optionals/posts/keywords after the rest refuse), and the value test (`cr_arg_handle_or_nil` + `cr_arg_bang_answer_spstr`) consults the PRE-PASS local fixpoint now kept on `CrGen.spstr_pre_locals`, because the emitter's `spstr_locals` is filled in emission order and a def body precedes the top-level bindings; `test_string_arg_sequence_bang` BUILDFAIL->PASS byte-identically, manifest delta exactly that one program, 6-program subset 5 PASS / 1 REFUSED (an unchanged baseline refusal), 0 PASS regressions, 0 new DIFF, gate green (agree=177). HEAD: 2,679 PASS / DIFF 38 / BUILDFAIL 133 / REFUSED 6,307.
Iteration 6 of the 2026-12-04 run, phase n256 (`.object_id` on a POLY/union receiver, +1 PASS): a POLY/UNKNOWN receiver's zero-argument `object_id` now routes through `sp_object_id_any`, an unrestricted run-time `case x when Nil/Bool/Int/Float/Symbol` with a generic `else` (reusing `sp_object_id` itself did NOT compile -- a union argument selects the unrestricted overload, and `Bool#object_id` does not exist); `sp_object_id_boxed(SpValue)`'s else arm uses it too, and the arms emit their receiver through the new `cr_emit_recv_nil_answer` because Ruby's `nil.object_id` is 4, not a NoMethodError (setting the ambient `nil_ok` instead leaked into nested index reads). `test_object_id_boxed_immediate` BUILDFAIL→PASS byte-identically over all 35 `object_id` programs (9 PASS / 26 REFUSED / 0 BUILDFAIL against 8/26/1, 0 PASS regressions, 0 new DIFF); manifest delta exactly 3 programs; gate green (agree=177). HEAD: 2,656 PASS / DIFF 38 (1 owed) / EXITDIFF 2 / BUILDFAIL 140 / REFUSED 6,323.
Iteration 4 of the 2026-12-04 run, phase n255 (Time calendar readers, `Time.new(year)`, `p <time>`, +1 PASS; the assigned `Hash#key?` item parked): `wday` -> `day_of_week.value.to_i64 % 7`, `yday` -> `day_of_year.to_i64`, `isdst`/`dst?` -> `zone.dst?`, `Time.new(<single integer>)` -> `sp_time_local(<year>, 1)`, and a `p`/`pp` Time argument triggers the gated `struct Time#inspect` reopen (CRuby's ` UTC`/` -0700` rendering); `test_bundle_misc_c_33` BUILDFAIL->PASS byte-identically, manifest delta exactly 4 programs, a 240-program time/date subset with exactly that one transition and no PASS regression, gate green. The `Hash#key?`-on-a-boxed-hash arm was measured first: 0 PASS, 3 REFUSED->DIFF + 8 REFUSED->BUILDFAIL (all the nil-flow `b = ints[i]` read plus two unrelated type seams), so it was reverted and parked in BLOCKERS. HEAD: 2,655 PASS / DIFF 38 (1 owed) / EXITDIFF 2 / BUILDFAIL 141 / REFUSED 6,323.
Iteration 3 of the 2026-12-04 run, phase n254 (the numeric predicate family, +4 PASS): `negative?`/`positive?` pass through to Crystal for a definite (and, like `zero?`, widened) numeric receiver, while `nonzero?` emits Ruby's self-or-nil through a one-temp ternary on a definite Integer/Float; 4 REFUSED→PASS byte-identically and 1 REFUSED→DIFF exposure (`test_int_min_plain_locals`, whose Float→Int `to_i` at -2^63 is the next, unrelated seam; its inventory row is owed), 0 PASS regressions over all 38 programs naming the three methods, manifest delta exactly those 5 programs, gate green. HEAD: 2,654 PASS / DIFF 38 (1 owed) / EXITDIFF 2 / BUILDFAIL 142 / REFUSED 6,323.
Iteration 2 of the 2026-12-04 run: ADOPTION of run `20261204-150030`, taken at the n252 HEAD `110a7fc77` (dirty=0). Its 10 changed rows since the n242 adoption (2,641 PASS) are the forward steps of phases n243–n252: eight REFUSED→PASS, one BUILDFAIL→PASS (`test_object_id_symbol_distinct`, n251) and one REFUSED→BUILDFAIL exposure at its next seam (`test_class_new_default_frozen_empty_hash_const`, n250). The baseline is re-baselined in place (same 9,159 keys and order), `crystal_corpus_gate.sh` PASS with 0 regressions, the inventory clean at 37 rows (30 structural, 7 environmental), and `.agent-loop/ADOPT` removed. HEAD equals the adopted run: 2,650 PASS / DIFF 37 / EXITDIFF 2 / BUILDFAIL 142 / REFUSED 6,328.
Iteration 63 of the 2026-12-03 run, phase n247 (IO instance readers, +1 PASS): gated `sp_rb_io_getc`/`sp_rb_io_readchar`/`sp_rb_io_getbyte`/`sp_rb_io_each_char` read the TEXT mode probed against CRuby 4.0.9 (a validated UTF-8 character returned as a String with the invalid/incomplete-sequence rules, nil at EOF; EOFError text; Integer-or-nil byte; String-yielding each_char with a tapped used value and a named refusal for a used break), all after a `closed?` check that raises the reopened `IOError`, and a `cr_mentions_binary_io` pre-pass keeps a binmode/"rb" program refused by name. `test/io_instance_read_surface` REFUSED→PASS byte-identically; manifest delta exactly 2 programs (the target and the baselined PASS `test_loop_yield_root`); 11-program subset 6 PASS / 5 REFUSED, 0 regressions, 0 new DIFF; gate green. See `experiments/2026-12-03-io-getc.md`. HEAD: 2,645 PASS / DIFF 37 / EXITDIFF 2 / BUILDFAIL 143 / REFUSED 6,332.
Iteration 62 of the 2026-12-03 run, phase n246 (IO#sysseek, 0 PASS): a gated `sp_io_sysseek(io, off, whence = IO::Seek::Set)` raises Ruby's `closed stream` on a closed handle, seeks and ANSWERS `pos`; the call arm claims a definite/proven IO receiver with an Integer offset and no whence or one of Ruby's three `SEEK_*` constants, and every other shape keeps a refusal whose text now names the un-modelled `NUM2OFFT` conversion. `test/io_instance_read_surface` moves REFUSED->BUILDFAIL because the handoff's "only obstacle" was wrong: the whys pass names only constructs the emitter knows it cannot spell, so `IO#getc`/`#readchar`/`#getbyte`/`#each_char` (absent from Crystal 1.19 or Char-typed) stayed latent. Manifest delta exactly that program (2,826 emitted); a 10-program subset is 6 PASS / 1 BUILDFAIL / 3 REFUSED against 6 PASS / 4 REFUSED, 0 PASS regressions, 0 new DIFF; gate green (agree=177). Residues recorded: Ruby's `sysseek for buffered IO` and its `Invalid argument @ rb_io_sysseek - <path>` text are not reproduced. See `experiments/2026-12-03-io-sysseek.md`. HEAD: 2,644 PASS / DIFF 37 / EXITDIFF 2 / BUILDFAIL 143 / REFUSED 6,333.
Iteration 61 of the 2026-12-03 run, phase n245 (IO reader poly positionals, IO#lineno, the IO paragraph/UTF-8 reader, +1 PASS): the IO line readers classify an unprovable positional at run time (`sp_rb_io_args1`/`sp_rb_io_args2`/`sp_rb_io_limit`), IO#lineno/#lineno= is a counter on the reopened `IO` incremented by the reader helpers (rewind/pos= reset it, a limit-0 answer does not), `File.readlines(path, "")` goes through the IO paragraph model, and `sp_rb_io_gets` reads one atomic UTF-8 character at a time with a lead/length validator, a character-boundary separator rule and a matched-only chomp; `test_io_lines_chomp_paragraph` REFUSED→PASS byte-identically, manifest delta exactly 3 programs, 4-program subset 4 PASS, 0 regressions (see `experiments/2026-12-03-io-poly-args-lineno.md`).
Iteration 60 of the 2026-12-03 run, phase n244 (String#each_line with a computed `chomp:` and a poly separator, +2 PASS): the String arm carries the `chomp:` value node through `cr_emit_chomp_bool` (literal booleans unchanged, else `sp_truthy`), sends a separator whose kind is not provable (POLY/UNKNOWN/emitted union/mutable String) through the gated `sp_rb_sep` runtime dispatch (String/SpStr/nil answer, else Ruby's `TypeError: no implicit conversion of X into String`; gated off a program-defined `to_str`), and normalizes a poly/unknown/emitted-union argument-form RECEIVER through the gated `sp_rb_each_line_str` (gated off a program-defined `each_line`). `test/each_line_separator_with_chomp` and `test/each_line_nil_separator_and_paragraph_chomp` REFUSED->PASS byte-identically; manifest delta is exactly those two programs, a 126-program family subset moves only those two (34 PASS), the n243 canaries hold, 0 regressions, 0 new DIFF, gate green. HEAD 2,643 PASS / DIFF 37 / EXITDIFF 2 / BUILDFAIL 142 / REFUSED 6,335 (2,824 emitted).

Iteration 59 of the 2026-12-03 run, phase n243 (IO#each_line/IO#readlines with separator, limit and `chomp:`, 0 PASS): the `each_line` argument arm decodes through `cr_io_read_args` and loops `sp_rb_io_gets` via the gated `sp_rb_io_each_line` (nil = rest, `""` = paragraph, lone Integer = limit, negative = no limit, limit 0 = Ruby's `invalid limit: 0 for each_line` before any read), taps a used value, keeps a named refusal for a used break, and accepts `cr_recv_reads_io`; `IO#readlines` with arguments goes through `sp_rb_io_readlines` (same decode, `invalid limit: 0 for readlines`); the chomp-only `each_line` keeps Crystal's native spelling but taps a used value. `sp_rb_para_chomp` now removes exactly the matched final `"\n\n"` pair (CRuby: `"a\nb\n\nc\n"` → `["a\nb", "c\n"]`). `test/io_lines_chomp_paragraph` drops from 12 obstacles to the single POLY `gets` separator and stays REFUSED; the manifest delta is exactly three re-emitted programs (all re-ran PASS); a 19-program line-reader subset holds 11 PASS / 8 REFUSED, 0 PASS regressions, 0 new DIFF; gate green. HEAD stays 2,641 PASS / DIFF 37 / EXITDIFF 2 / BUILDFAIL 142 / REFUSED 6,337. See experiments/2026-12-03-io-each-line-args.md.
Iteration 58 of the 2026-12-03 run: ADOPTION of run `20261203-184431`, taken at the n242 HEAD `176e6af5f` (dirty=0). Its 93 changed rows since the n221 adoption (2,572 PASS) are the forward steps of phases n222-n242: 69 REFUSED->PASS, 22 REFUSED->BUILDFAIL exposures, and 2 REFUSED->DIFF whose measured inventory rows are added (`test_optional_class_keyword_argument_hold`, nil-arg-param/structural: a nil top-level ivar argument asserted at a defaulted non-nilable parameter; `test_poly_recv_two_arg_slice`, poly-container/structural: `puts` on a poly answer prints an Array in inspect form where Ruby flattens it). The baseline is re-baselined in place (same 9,159 keys and order), corpus gate PASS 2,641 / 0 regressions, inventory clean at 37 rows (30 structural, 7 environmental), and the claim is corrected from the 2,642 estimate to the measured 2,641. `.agent-loop/ADOPT` removed. HEAD equals the adopted run.

Iteration 57 of the 2026-12-03 run, phase n242 (IO#gets/#readline separator, limit and `chomp:`, +1 PASS): `cr_recv_reads_io` proves an emitted IO the analyzer left poly (stdio constants, all-IO/mixed literal elements, `IO.pipe` ends, every write of a local, a method tail cast `[File.open(p), 0][0]`), `cr_io_read_args` is one shared Ruby argument decode (a lone Integer is the limit), and the gated `sp_rb_io_gets`/`sp_rb_io_readline` implement the probed CRuby reader (UTF-8-aware byte limit, separator included at the limit, limit 0 "" at EOF, nil separator reads the rest, chomp strips the matched separator and a `\r\n` for `\n`) plus `EOFError` and the `IO::EOFError`->`EOFError` name map. The zero-arg `IO#read` arm takes the predicate and `String#*` is a fresh mutable String (so `("q" * 3000).clear` works). `test/boxed_file_gets_args` REFUSED->PASS byte-identically, manifest delta exactly that program, 0 PASS regressions over a 404-program `.gets`/`readline`/`.read`/`.clear` subset, 0 new DIFF. Gate green. HEAD: 2,642 PASS / DIFF 37 / EXITDIFF 2 / BUILDFAIL 142 / REFUSED 6,336.


Iteration 56 of the 2026-12-03 run, phase n241 (the Kernel#warn keyword family, +5 PASS): one call-site arm (`cr_emit_warn_kw`) consumes a trailing keyword hash for bare `warn` (what `Kernel.warn` becomes after `desugar_kernel_recv`), evaluating every message into temps BEFORE the options decide what prints (a suppressed message still runs); `category:` gates through the gated `SpWarning` module (CRuby's four flags and defaults, `ArgumentError: unknown category: x` for an unknown name), `uplevel: 0` prefixes the lines with the stamped `warn_path`/`warn_line`, a forwarded `**opts` is evaluated and ignored (an inline `**{}` is not emitted), and splat messages/computed categories/non-zero uplevels stay refused by name. `cr_emit_warning_call` claims `Warning[]`/`[]=`/`warn` (aset answers the assigned value and stores its truthiness; `SpWarning.warn` writes with no newline of its own), and the gated `sp_warn_at`/`sp_warn_render` print the prefix by every `uplevel: 0` call that has a message argument, even one rendering nothing (probed). Bare `warn()` now emits `nil` instead of an empty line. Manifest delta exactly the five programs (2,821 emitted), all re-ran: 5 REFUSED->PASS byte-identical on stdout AND the `.err.expected` sidecar, 0 PASS regressions over the 38-program `Warning`/`warn` subset, 0 new DIFF. Gate green. HEAD: 2,641 PASS / DIFF 37 / EXITDIFF 2 / BUILDFAIL 142 / REFUSED 6,337.

Iteration 55 of the 2026-12-03 run, phase n240 (the rounding tie-break keyword, +8 PASS): a new call-site arm consumes a trailing `half:` for Float, Integer and Rational `#round` with a literal digit count, passing the mode through the gated `sp_round_mode` (Symbol/String, case-insensitive, nil = up, else ArgumentError); the helpers follow numeric.c/rational.c (scaled-product float ties below DBL_DIG, exact Int128 rational past it, exact integer/rational ties at ndigits <= 0), and `floor`/`ceil`/`truncate` reject the hash with CRuby's TypeError/ArgumentError after evaluating every operand. Two pre-existing divergences surfaced and were fixed: `sp_flt_digit` is now numeric.c's scaled-product ceil/floor/truncate (66471.846.ceil(3) is 66471.847, Int128 past DBL_DIG, Integer route at nd<=0) and `SpRational#floor(nd)`/`#ceil(nd)` answer the Integer at nd==0; guards use `tdiv` because C's frexp arithmetic truncates. Manifest delta 42 programs, all re-ran: 8 REFUSED->PASS (the seven rounding programs plus `test_truncate_module_method`), 0 PASS regressions, 0 new DIFF. Gate green. HEAD: 2,636 PASS / DIFF 37 / EXITDIFF 2 / BUILDFAIL 142 / REFUSED 6,342 (2,816 emitted).
Iteration 54 of the 2026-12-03 run, phase n239 (the plain REST parameter, +21 PASS): a def with a plain `*rest` (no post-rest, no kwrest beside it) writes `*__sprN` and opens its body with `rest = sp_rest(__sprN)`, a gated Tuple->Array materializer whose compile-time size branch keeps the EMPTY instantiation at `Array(Int64)` (`Tuple().to_a` is `Array(NoReturn)`; Crystal's `sum` there is `[]`, not Ruby's 0); a rest beside declared keywords emits natively, an anonymous `def f(*)` reads nothing, and post-rest / rest+kwrest stay refused. Call arguments at/after `rest_idx` are ELEMENTS of the rest (`cr_arg_in_rest` stands the per-parameter conversions down), and the keyword guard's positional upper bound is unbounded with Ruby's `expected N+` text. Fixed the two gaps the unblocked programs exposed: poly `to_i` helpers gained one arm per program class defining `to_i`, and a condition over a nilable boxed-ivar getter goes through the gated `sp_truthy_opt`; the `to_s(io)`/`inspect(io)` delegation now covers all-optional parameter lists. Manifest delta 48 programs, all re-ran: 21 REFUSED->PASS byte-identical, 12 baselined PASSes held, 0 PASS regressions, 0 new DIFF, 14 REFUSED->BUILDFAIL exposures. HEAD: 2,628 PASS / DIFF 37 / EXITDIFF 2 / BUILDFAIL 142 / REFUSED 6,350 (2,809 emitted).
Iteration 53 of the 2026-12-03 run, phase n238 (the keyword-rest parameter as one positional hash, +8 PASS): a named `**opts` def declares one positional `Hash(Symbol, SpValue)` and the body binds declared keywords out of it (missing-check, unbox by analyzer kind, boxed value when the type is unknown, kwrest = hash minus declared names); the keyword-hash arm emits the call's keywords as that value (fresh literal per pair, gated `sp_kw_hash` copy for `**h`, call-order merges, `**nil` nothing, non-Symbol keys refused); a kwrest callee skips the named-argument checks, keeps the positional count. Optional positional parameters before the kwrest are refused after the measured `event` mis-binding. The 614-program `**` surface re-ran: 8 REFUSED->PASS byte-identical, 0 regressions, 0 new DIFF/BUILDFAIL, manifest delta exactly those eight. HEAD: 2,607 PASS / DIFF 37 / EXITDIFF 2 / BUILDFAIL 128 / REFUSED 6,385 (2,774 emitted).
Iteration 52 of the 2026-12-03 run, phase n237 (a `**hash` call site into a method that declares keyword parameters, +3 PASS): the source is bound once into a temp and Ruby's binding is spelled inline -- missing keyword(s) in declaration order, then unknown keyword(s) in the hash's order with a non-Symbol key rendered by #inspect, then one named argument per declared keyword read out of the temp; a literal `**{k: v}` splat emits the named arguments in place (optional keywords free there), a runtime hash needs every keyword required, and the operand/positional operands must be pure reads. `TypeError` is not a Crystal class (gated helper pair + gated class), the raise lives in a method, and a statically-Nil operand needs the ternary shape. Emission delta exactly 3 programs; targeted run 3 REFUSED->PASS byte-identical (`test_issue_2885`, `test_kwargs_double_splat`, `test_sum_block_poly_elems_typed_param`), 0 PASS regressions, 0 new DIFF; the `**hash` reason is gone from the obstacle histograms. HEAD: 2,599 PASS / DIFF 37 / EXITDIFF 2 / BUILDFAIL 128 / REFUSED 6,393 (2,766 emitted).
Iteration 51 of the 2026-12-03 run, phase n236 (Ruby's keyword parameters as Crystal named parameters, +21 PASS): the def emitter spells `k:`/`k: default` as Crystal named parameters after a `*` (keyword-only, so a positional call is a binding error as in Ruby) with the `sp_missing_kwarg` NoReturn default raising Ruby's `missing keyword: :k` for a REQUIRED keyword; a literal `k: v` call site emits `k: v`; and `cr_emit_kw_call_guard` emits Ruby's own binding errors statically (wrong positional count with the `required keyword:` suffix and the `lo..hi` range, `missing keyword(s)` before `unknown keyword(s)`), claimed only for side-effect-free operands. A setter with a keyword parameter, a `*splat`, a `**hash`/computed key and a repeated key stay refused; rest/post/kwrest keep the old refusal. A Data/Struct keyword_init member argument that is a ternary is now parenthesized (latent build error, no already-emitted program changed). The 31-program emission delta re-ran in full: 21 REFUSED->PASS, 0 PASS regressions, 8 REFUSED->BUILDFAIL and 2 REFUSED->DIFF exposures (rows owed at the next adoption). HEAD: 2,596 PASS / DIFF 37 / EXITDIFF 2 / BUILDFAIL 128 / REFUSED 6,396 (2,763 emitted).
Iteration 50 of the 2026-12-03 run, phase n235 (the `each_index` index as Ruby's Integer, +1 PASS): the `&pr` handoff premise was disproved by measurement -- the analyzer's forwarded-callable desugar already rewrites `recv.m(&pr)` into a block calling the proc at every method `ty_block_yield` knows, so `map(&pr)`/`each(&pr)` already translated and `cr_proc_local_uses_ok` was not the blocker. The real seam was that Crystal's `each_index` yields Int32 where the analyzer types the block parameter (and the forwarded proc's parameter) as Ruby's Integer (Int64), so `cr_proc_lowered_call_ok` refused `each_index` by name. `cr_emit_block` now binds a one-parameter `each_index` block through `__spixN.to_i64` (the `array_new_idx` sibling) and that refusal is gone -- `test_each_index_forwarded_proc` REFUSED->PASS byte-identically, manifest delta 5 programs (the target plus four baselined PASSes with `each_index` blocks, all held), a 30-program subset moves only the target, 0 regressions, 0 new DIFF; re-emitting the 111-program bucket moves four programs out of the `proc` refusal with only the target changing status. See experiments/2026-12-03-proc-block-argument.md. The next-item survey splits the bucket: stored/escaping Proc values (5), `return`/`ensure` in the body (3), mutable-String handle (3), `&pr` at a non-iterator (2), Proc REST/POST and Proc KEYWORD parameters (no Crystal Proc form); the `keyword/rest parameters` family is 23 sole-obstacle and is the next item.
Iteration 49 of the 2026-12-03 run, phase n234 (a stored `chunk` Enumerator and its mixed-literal element, +1 PASS): a bare block-bearing `chunk` on a typed Array now emits the gated `sp_chunk(recv) { }` (the allowlist gate gained `cr_chunk_family_call(g, id, 1)`), and `.to_a` on a constant-index read of a mixed literal selecting a chunk-family call goes through the new gated `sp_enum_to_a_any` (an `Iterator(T)` overload answers Ruby's runs, the fallback raises Ruby's NoMethodError) -- `test/unknown_typed_enum_value` REFUSED->PASS byte-identically, manifest delta exactly that one program, 0 PASS regressions, 0 new DIFF. `p l[0].class` needed no fold (the runtime name shim already maps a Crystal Iterator to Enumerator). Measured in `experiments/2026-12-03-stored-chunk-enumerator.md`. The next-item survey re-measured the tail: the `proc` block-argument bucket is 111 first / 28 sole-obstacle, the `Encoding` gateway 19/1, the `localtime` family 2 sole (mutable-Time model), the `lazy` drop needs the nil-extension alias store.
Iteration 48 of the 2026-12-03 run, phase n233 (a chunk-family Enumerator's nil size, +1 PASS): the handoff's premise that `chunk_while`/`slice_when`/`slice_before`/`slice_after` already claimed their size was disproved by measurement (they emitted Crystal's lazy single-use Iterator, whose size is the chunk count and whose to_a is empty after a size read). Landed `cr_chunk_family_call` (block-bearing, zero-argument, typed-Array receiver, no user method; `chunk` only where the call is not emitted), a `.size`/`.length` read that evaluates the receiver and answers nil without emitting the block, and `cr_scan_chunk_enum_locals` (a single-write local whose same-scope reads are only zero-argument size/length/to_a/entries/count materializes as `(<call>).to_a`, with size reads folded to nil) -- `test/chunk_family_size_nil` REFUSED->PASS byte-identically to CRuby, 0 regressions, 0 new DIFF over a 38-program family subset, manifest delta exactly that one program (2,730 emitted); see experiments/2026-12-03-chunk-enum-size.md.
Iteration 47 of the 2026-12-03 run: ADOPTION of run `20261203-123245` (2,572 PASS / DIFF 35 / EXITDIFF 2 / BUILDFAIL 120 / REFUSED 6,430), taken at the n231 HEAD `33b0e6981` (dirty=0). Its 29 changed rows since the n221 adoption (2,544 PASS) are the forward steps of phases n222-n231: 27 REFUSED->PASS, `test_share_between_handle_bound` BUILDFAIL->PASS (n222) and one REFUSED->BUILDFAIL exposure (`test_integer_conversion_of_nilable`, n223). Baseline re-baselined in place (same 9,159 keys, same order), corpus gate PASS 2,572 / 0 regressions, inventory clean at 35 rows (28 structural, 7 environmental). No new DIFF, no inventory row owed. HEAD equals the adopted run.
Iteration 46 of the 2026-12-03 run, phase n231 (a block call as an `&&`/`||` operand, +1 PASS): the handed-off lazy parameter-source item was measured unreachable (single-kind parameters already work; `test/lazy_boxed_source.rb` keeps six non-lazy obstacles) and its three neighbour probes each stop at an unrelated seam, all reverted. Landed `cr_operand_is_block_call`/`cr_emit_operand_p`, which parenthesize a block-carrying CallNode when it is an operand of `&&`/`||` (Crystal cannot parse a binary operator after a `do ... end` block's `end` in the same parentheses) -- `test_while_hoist_skips_block` BUILDFAIL->PASS byte-identically to CRuby, 0 regressions, 0 new DIFF, manifest delta exactly that one program; see experiments/2026-12-03-lazy-param-source-and-block-operand.md.
Iteration 45 of the 2026-12-03 run, phase n230 (a middle `.lazy` over a FINITE stored lazy chain, +1 PASS): `cr_recv_lazy_stored_eager` recognises a local holding a FINITE lazy chain's EAGER Array, `cr_lazy_source` accepts a blockless window over it, and the materialized-window arm now takes that local (keeping `nil_ok` and appending `.to_a`) -- `test_issue_3324_lazy_var_each_cons_relazy` REFUSED->PASS byte-identically to CRuby, 0 regressions, 0 new DIFF, manifest delta exactly that one program (2,728 -> 2,729 emitted). The earlier `.lazy`-only attempt emitted `sp_nil_recv(s2, "each_cons")` and was reverted; both pieces are needed.
Iteration 44 of the 2026-12-03 run, phase n229 (a lazy `each_cons`/`each_slice` window on an ENDLESS chain, +3 PASS): a gated `class SpLazyWindow(T)` (`sp_lazy_cons`/`sp_lazy_slice`) gives the two blockless window stages the Iterator Crystal lacks (its Iterator windows require a block; the size is validated at construction like Ruby's, and a CLASS is needed because a struct holding the abstract `Iterator(T)` is a recursive type); `cr_endless_window_stage` plus the blockless-window arms in `cr_recv_endless_lazy`/`cr_lazy_endless_chain_ok`/`cr_lazy_endless_range`/`cr_lazy_chain_materializes` make a middle `.lazy` transparent, and the eager window-chain `.to_a` is skipped for an endless chain (it HUNG the built program). 3 REFUSED->PASS (`test_issue_3313_lazy_each_cons`, `test_issue_3318_lazy_each_cons_chain`, `test_issue_3323_lazy_var_each_cons`) over the 65-program `.lazy` subset measured against a pre-change binary (24 -> 27 PASS), 0 regressions, 0 new DIFF; manifest delta exactly those three programs. `test_issue_3324` line 4 (a middle `.lazy` over a FINITE stored chain) stays refused.
Iteration 42 of the 2026-12-03 run, phase n227 (a METHOD whose whole body is a Lazy value, +4 PASS): the def body emits the EAGER chain (`cr_lazy_def_of_top`/`cr_lazy_def_lazy`/`cr_lazy_method_tail_ok`, folded into `cr_lazy_claim_kind`), the analyzer's detached pre-inline call nodes are skipped by `cr_lazy_sites_force`, a spliced chain `.class` answers `Enumerator::Lazy`, and `sp_first_any` gains `Range#first` (`r.begin`). Gains: `test_lazy_crosses_variable_and_method`, `test_lazy_method_block_local`, `test_lazy_first_no_stage`, `test_issue_2994` REFUSED→PASS on the 30-program delta set, 0 regressions, 0 new DIFF; manifest delta 30 programs; gate green (agree=177 refuse=18 diverge=0). Parked: `Lazy#size`, a Hash-source pair stage, `force`/nested stored chains.
Iteration 41 of the 2026-12-03 run, phase n226 (`take`/`drop` as blockless lazy stages, an ARRAY-TYPED source, a Lazy held in a LOCAL, `take_while` stages, +5 PASS): a `drop` on an Array/Range/lazy-chain receiver is Crystal's `skip(n)`, an array-typed parameter or call value is a lazy source (fresh=0, so a direct `.lazy.to_a` over an aliased source still refuses), and a Lazy chain held in a local is claimed when every read of it forces the chain (the write emits the eager source, or `<source>.each` for an endless one, with `cr_recv_endless_lazy` resolving the local through the analyzer's `lazy_alias_chain`); `take_while` joins the stages and `cr_lazy_endless_range` accepts a `TY_RANGE`-typed value as an Iterator source. Gains: `test_enumerator_lazy`, `test_issue_2932`, `test_issue_3012`, `test_lazy_blockless_take_drop`, `test_lazy_endless_take_while` REFUSED→PASS over the 779-program family, 0 PASS regressions, 0 new DIFF; manifest delta exactly those five plus three intentional re-emissions; gate green (agree=177 refuse=18 diverge=0). Parked: a method-tail Lazy, `force`/nested-stored chains and the blockless `each_cons` endless programs.
Iteration 40 of the 2026-12-03 run, phase n225 (`take` on an iterator chain, lazy `drop_while`/`each_slice` stages, ENDLESS lazy sources, +7 PASS): the `take` arm now claims a blockless `each`-family receiver and a window/pairing chain as `<recv>.first(n).to_a` (Ruby's `take` is an Array; Crystal's `Iterator#first(n)` is lazy), closing the n224 exposure `test_int_min_range_iteration`; `cr_lazy_consumer` gains `drop_while`/`each_slice`/`each_cons`, the chain walk follows the analyzer's `__enum_<ruby>_<id>(recv, ...)` hop, `cr_translate_name` renames a direct `drop_while` to `skip_while` for Array/Range and lazy-chain receivers, and pair-shaped stages are gated to a sequence source; an ENDLESS Range is emitted as `<source>.each` with `.first?`/`.first(n).to_a` terminals when every consumer materializes; `.each.lazy` is looked through for the source and the eager emission reads the wrapper's receiver. Gains: `test_lazy_drop_while_each_slice`, `test_lazy_unfused_terminal`, `test_issue_2993`, `test_issue_2994`, `test_enum_terminal_chunk_zip_lazy`, `test_lazy_first_no_stage` REFUSED→PASS and `test_int_min_range_iteration` BUILDFAIL→PASS; 779-program subset, 0 PASS regressions, 0 new DIFF; manifest delta exactly those seven plus two neutral re-emissions; gate green. Parked: `issue_2932` (lazy chain stored in a local), the two `each_cons` programs (no blockless Iterator form), `lazy_blockless_take_drop` (parameter source).
Iteration 39 of the 2026-12-03 run, phase n224 (a finite Range as an eager `.lazy` source, +3 PASS): the re-survey (2,246 sole-obstacle) left the large families parked, so the 19 sole-obstacle `lazy` programs became the item. `cr_lazy_finite_range`/`cr_lazy_call_range_tail` accept a finite Range (and a zero-arg top-level method whose whole body is one) as the existing eager lazy model's source, with parentheses looked through; endless ranges and `Float::INFINITY` ends stay refused (materializing would hang). `test_lazy_range_local`, `test_lazy_range_method`, `test_lazy_nested_chain` REFUSED→PASS; `test_int_min_range_iteration` REFUSED→BUILDFAIL at the pre-existing `Iterator#take` lowering; 65-program `.lazy` subset, 0 PASS regressions, 0 new DIFF; manifest delta exactly 4; gate green. A `drop_while`/`each_slice` variant was measured and reverted (no gain, one more exposure).
Iteration 37 of the 2026-12-03 run, phase n222 (ordered comparisons with a mutable-String operand, +1 PASS): the assigned cluster is one program (the whole `… not SpStr` slot family is 8 across 7 seams). Landed `cr_cmp_strish`/`cr_cmp_mut_side` gating `<`/`>`/`<=`/`>=`/`<=>` on both sides being String-ish with at least one the mutable spelling, emitted as `<expr>.to_s`, plus `cr_emit_cmp_recv` for the `sp_cmp_str_fail`/`sp_str_cmp_other` receivers; `test_share_between_handle_bound` BUILDFAIL→PASS (the n221 exposure), `test_issue_3227_container` holds PASS, manifest delta exactly those two programs, 0 regressions, 0 new DIFF, gate green.
Iteration 36 of the 2026-12-03 run: ADOPTION of run `20261203-052425` (2,544 PASS / DIFF 35 / EXITDIFF 2 / BUILDFAIL 121 / REFUSED 6,457). Its 43 transitions are the n213–n221 commits (38 REFUSED→PASS, 5 REFUSED→BUILDFAIL, 1 REFUSED→DIFF); the DIFF is `test_ruby_engine_guarded_return`, added to the inventory as `fs-engine`/`environmental` (the emitted program reproduces Spinel's own `.expected` because `RUBY_ENGINE` is `"spinel"` and the fold drops the other branches, while the oracle CRuby answers `"ruby"`). Baseline re-baselined in place, corpus gate PASS 2,544 / 0 regressions, inventory clean at 35 rows.
Iteration 35 of the 2026-12-03 run, phase n221 (the `<<`-on-an-immutable-String bucket sized, the false refusals landed, +4 PASS): the sole-obstacle set is 62 programs; disabling the refusal over all 62 shows 15 emit correct Crystal already, 45 are genuine immutable Strings and one turns DIFF. Landed: `cr_flow_may_spstr` feeds the two local-write `spstr_maybe` registrations (a conditional with an SpStr arm), `cr_ret_param_mask`/`cr_call_ret_param_spstr` (a method answering one of its own `String | SpStr` parameters answers the SpStr it was handed, since Crystal instantiates a union restriction per argument type), `scrub!` answers its receiver (probed), and a chained `<<` rooted at an `SpStr` ivar; 4 REFUSED→PASS, 1 recorded REFUSED→BUILDFAIL exposure (`test_share_between_handle_bound`), 0 new DIFF; manifest delta exactly 7 programs, all re-run. Gate green.
Iteration 34 of the 2026-12-03 run, phase n220 (the class-object / `Method` bucket sized, the Method slice landed, +3 PASS): the refreshed sole-obstacle survey puts `method 'method'` at 4 and `method 'class'` at 10 corpus programs; the class half is six real class-object programs needing the parked class-VALUE model plus four render shapes each one seam short (Dir#seek/fileno, the top-level `self.label =` setter parsed as a local assignment, `Class#name` on a class value variable, a class value returned through a lambda) — a widened-`.class`-render probe made all four emit but gave three REFUSED→BUILDFAIL/DIFF steps and no PASS, so it was reverted. The landed Method slice: `public_method` binds, a String-literal receiver as stable, `[<bind>][0]` value resolution, and a pass-through identity method (`def id(x); x; end`) followed by an AST check; 3 REFUSED→PASS over the 218-program family, 0 regressions, 0 new DIFF; manifest delta exactly the three gains. Gate green.
Iteration 33 of the 2026-12-03 run, phase n219 (the static `frozen?` answers Ruby really gives, +2 PASS): `cr_str_fresh_unfrozen` (interpolated literal, `dup`, `+@` on a String, `to_s` on Integer/Float/Symbol/Rational/Complex; nil/true/false `to_s` are the frozen `""`/`"true"`/`"false"`), a Hash String-key element (`.keys[i]`) is frozen, `Symbol#name`/`Encoding#name` are frozen, `__FILE__` answers from the file pragma, the local arm follows a proven-unfrozen write when the program has no `freeze` call, and the bare-call tail walk follows `scope_ret_param` (fixing a latent false answer for `def s(x) = x` with a frozen argument). Measured over 471 `frozen?`/`freeze` programs: 2 REFUSED→PASS (`test_frozen_string_literal_pragma`, `test_share_strings_hash_key`), 0 PASS regressions, 0 new DIFF; manifest delta 3 (plus `test_nil_object_dup_clone`, whose `dup.frozen?` reads now answer the static false). Gate green. HEAD expects PASS 2,537 / DIFF 35 / EXITDIFF 2 / BUILDFAIL 120 / REFUSED 6,465 (2,694 emitted of 9,159).
Iteration 32 of the 2026-12-03 run, phase n218 (`StandardError` constant family, +11 PASS): `StandardError.new(msg)` emits the gated `SpNamedError.new("StandardError", msg.to_s)` (nil/omitted renders the class name; `SpNamedError#inspect(io)` renders `#<StandardError: x>`), `x.is_a?(StandardError)` folds a program-class receiver from its Ruby parent chain and dispatches a `TY_EXCEPTION` receiver through `sp_std_error?`, `cr_exception_superclass` attaches a REAL Crystal parent for a builtin exception base (`class X < RuntimeError` now inherits RuntimeError), and `cr_exc_builtin_chain` gives `Klass.ancestors`/`superclass` Ruby's ancestry above a builtin exception parent. Manifest delta 206 programs (all hash-only); 474 programs re-ran with 11 REFUSED→PASS, 1 REFUSED→BUILDFAIL, 0 PASS regressions, 0 new DIFF. Gate green. HEAD expects PASS 2,535 / DIFF 35 / EXITDIFF 2 / BUILDFAIL 120 / REFUSED 6,467 (2,692 emitted of 9,159).
Iteration 31 of the 2026-12-03 run, phase n217 (`Object.new` / `BasicObject.new` and `Hash#<=>`, +6 PASS, 1 new DIFF owed): a plain `Object.new` no longer refuses — `SpRbObject` gains Ruby's `#<Object:0x...>` `to_s`/`inspect` and `Object#<=>` (each skipped when the program defines that method on a reopened Object/Kernel, `cr_object_surface_named`), `BasicObject.new` emits `SpRbObject`'s sibling `SpRbBasicObject` with its Ruby class name, a gated `sp_box(v : SpRbObject)` fills a boxed carrier, and Ruby's `Hash#<=>` (`Object#<=>`) becomes a static `((h) == (other) ? 0 : nil)` plus a gated `sp_cmp_any` Reference arm for the poly-read pairs. Manifest delta exactly 14 programs; 6 REFUSED→PASS byte-identically, 3 REFUSED→BUILDFAIL exposures at each program's next seam, and 1 REFUSED→DIFF (`test_ruby_engine_guarded_return`, RUBY_ENGINE folds to "spinel" while the oracle is CRuby) whose `fs-engine`/`environmental` inventory row is owed at adoption. Gate green. HEAD expects PASS 2,524 / DIFF 35 / EXITDIFF 2 / BUILDFAIL 119 / REFUSED 6,479 (2,680 emitted of 9,159).
Iteration 30 of the 2026-12-03 run, phase n216 (a proc value passed to a method that only calls it): `cr_pproc_walk`/`cr_pproc_sites_procish` gate a unique top-level `def` whose required positional parameter is only `.call`ed (or forwarded to another such method), require every call site in the chain to hand a proc literal or a literal-bound local, and `cr_proc_param_spell` spells the literal's parameter types from the terminal `.call` arguments resolved through the entry call (`cr_pproc_actual_type`), with a fresh nested array literal spelled `Array(T)` when the analyzer left it TY_POLY_ARRAY. The binding-less spelling arm's `->` literal-node mis-read is fixed for the argument arm only after the wider fix measured `test_string_yield_captured_param` as a BUILDFAIL exposure. Manifest delta is exactly four programs, all REFUSED→PASS byte-identically, re-run as 4 PASS with the 65 baselined proc/lambda PASS programs holding. Gate green. HEAD expects PASS 2,518 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 116 / REFUSED 6,489 (2,670 emitted of 9,159).
Iteration 29 of the 2026-12-03 run, phase n215 (`Proc#source_location`): `cr_emit_proc_intro_call` folds a zero-argument `source_location` read to `["<file>", <line>_i64]` from an intro-pinned literal, a value-pinned one or an inline literal (parentheses peeled; a conditional receiver keeps its refusal), the read joins `cr_proc_intro_read_ok`, the name joins the scan's defines-it stand-down, and a program-defined `source_location` stands it down. An intro-claimed LAMBDA value had no `nil` spelling in `cr_emit_expr`, so that arm is new and gated on `proc_intro_live` (a literal with at least one LIVE accepted read) after two composition programs measured BUILDFAIL exposures from all-dead pins. Manifest delta is exactly the two targets, both REFUSED→PASS byte-identically; 875 proc-mentioning programs re-ran with 0 PASS regressions, no new DIFF, no exposure. Gate green. HEAD expects PASS 2,514 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 116 / REFUSED 6,493 (2,666 emitted of 9,159).
Iteration 28 of the 2026-12-02 run, phase n214 (`Proc#call` auto-splat): `cr_proc_lit_array` recognises a static Array literal argument; the pin counts one whose length equals the proc's arity as a full argument list (no nil padding, no nil-safety demand), refuses any other length and a one-argument site whose argument may be a run-time Array, and the emitter passes the elements one by one with `cr_proc_param_spell` reading each parameter's ELEMENT type (arity-gated — a one-parameter proc takes the whole array). Manifest delta is exactly `test_proc_call_array_autosplat` REFUSED→PASS byte-identically; 754 proc programs re-ran with 0 PASS regressions, no new DIFF, no exposure. Gate green. HEAD expects PASS 2,512 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 116 / REFUSED 6,495 (2,664 emitted of 9,159).
Iteration 27 of the 2026-12-02 run, phase n213 (a proc literal invoked where it stands): `cr_proc_inline_call` finds the `.call` site by RECEIVER (`cr_proc_recv_invokes`: the literal, a `to_proc` hop, or a conditional branch), because the analyzer drops the receiver parentheses and the parent map keeps the last ref; `cr_proc_cond_collect(check)` lets the parameter spelling walk the branches without asking their parameters; `cr_proc_method_tail_lit` resolves a top-level method whose whole body answers a proc literal. Manifest delta is exactly `test_proc_anon_dot_call` REFUSED→PASS byte-identically; 754 proc programs re-ran with 0 PASS regressions, no new DIFF, no exposure. Gate green. HEAD expects PASS 2,511 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 116 / REFUSED 6,496 (2,663 emitted of 9,159).
Iteration 26 of the 2026-12-02 run, phase n212 (a proc/lambda literal chosen by a CONDITIONAL):
`cr_cond_branch_tail`/`cr_proc_cond_branch`/`cr_proc_cond_collect` teach the pin the branch shapes (`IfNode`
with an else, `CaseNode`/`CaseMatchNode`, `BeginNode`+`RescueNode`, `RescueModifierNode`) under one flavour and
one arity, and `cr_proc_write_for` maps any pinned branch literal back to the conditional write. Manifest delta
is exactly the four targets, all REFUSED→PASS byte-identically (`test_block_arg_one_of_two_lambdas{,_begin,
_case,_rescue_modifier}`); `_case_in` keeps its pattern-matching refusal and `_logic` (an `&&`/`||` value typed
`Bool | Proc`) keeps its `lambda` refusal as the recorded next seam. 0 PASS regressions, no new DIFF, inventory
clean at 34 rows (28 structural, 6 environmental). HEAD expects PASS 2,510 / DIFF 34 / EXITDIFF 2 / BUILDFAIL
116 / REFUSED 6,497 (2,662 emitted of 9,159).

Iteration 25 of the 2026-12-02 run, phase n211 (ADOPTION of run
`20261202-220956`, taken at the n210 HEAD `84d10cdf1`, dirty=0): the baseline is
re-baselined in place (9,159 rows, same keys, same order), the claim line
re-points at the run, and `.agent-loop/ADOPT` is removed. Its 23 transitions are
exactly the unadopted forward steps n201–n210 (21 REFUSED→PASS, two
REFUSED→BUILDFAIL exposures); 0 PASS regressions, no new DIFF, inventory clean
at 34 rows (28 structural, 6 environmental). HEAD equals the adopted run: PASS
2,506 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 116 / REFUSED 6,501 (2,659 emitted of
9,159).

Iteration 24 of the 2026-12-02 run, phase n210 (a `when` label that IS a proc
literal): `cr_proc_when_subject` answers a subject case's predicate for a `when`
condition; `cr_proc_spell_subject` spells that subject's type as the label's
parameter (refusing a class subject — the method allowlist refuses `.class`
outside a print argument first — and a mutable-String subject);
`cr_proc_param_spell` uses it in the inline branch and in the bound-local read
walk, and the no-binding scan pins an inline label literal with exactly one
parameter. Manifest delta exactly one program; 511-program proc/lambda/case
subset with 0 regressions and no exposure.

Iteration 23 of the 2026-12-02 run, phase n209 (`Proc#===` calls the proc):
`cr_emit_call_special` emits `(recv).call(arg)` for a one-argument `===` on a
pinned proc; `cr_proc_local_uses_ok` accepts a `===` site and a subject-case
`when` label as call uses (one parameter only, no splat operand);
`cr_proc_param_spell` reads a `===` operand as the parameter's type; and
`cr_emit_case` lowers a proc-labelled case to an if/elsif chain over one
subject temp (`__spcqN`), keeping `===` for other labels and SpLM for Regexp
labels. `test_proc_case_eq` REFUSED->PASS, manifest delta exactly that
program, 0 regressions over 487 `*proc*`/`*lambda*`/`*closur*`/`*case*`
programs, gate green (agree=177 refuse=18 diverge=0). HEAD reads
**PASS 2,505 / DIFF 34 / BUILDFAIL 116 / REFUSED 6,502**.
Iteration 22 of the 2026-12-02 run, phase n208 (`Proc#to_proc` is the proc):
`cr_proc_to_proc_hop` sees through a zero-argument `to_proc` call, the two
proc-literal use scans and `cr_proc_receiver_literal` accept the hop (including
the analyzer's orphaned copy after its `&p.to_proc` -> `&p` rewrite), the
emitter spells the hop as the value and folds `lambda?` from the literal's
flavour; `test/proc_to_proc_self` REFUSED->PASS, manifest delta exactly that
program, 85 `to_proc` programs re-run with 0 regressions; gate green.


Iteration 21 of the 2026-12-02 run, phase n207 (`Symbol#to_proc` as a value):
`cr_sym_to_proc_target` follows a read's receiver to the analyzer's `stp_arity`
lambda and `cr_emit_proc_intro_call` folds `arity` → `-2` and `lambda?` → true,
with a scope-table guard for a program that defines `arity`/`lambda?`/`to_proc`
(which also fixes phase n206's dead class-table `class Proc` guard);
`test/issue_3097` and `test/issue_3053` REFUSED->PASS, manifest delta exactly
those two programs, 0 regressions over all 82 `to_proc` programs.

Iteration 20 of the 2026-12-02 run, phase n206 (static Proc introspection):
a proc/lambda literal whose every use is `arity`, `lambda?` or
`parameters.inspect` is never called, so it now emits `nil` and each read folds
to its literal (required count, flavour, and the exact `parameters` String);
`test/proc_introspection` REFUSED->PASS, manifest delta exactly one program, 0
regressions.

Iteration 19 of the 2026-12-02 run, phase n205 (Ruby's LENIENT `proc` arity): a
proc literal bound to a local (or alias) whose every read is a `.call` is now
claimed when a site passes fewer (pad nil) or more (evaluate-and-drop)
arguments than the literal's parameters, provided every omitted parameter is
nil-tolerant in the body; an omitted parameter is declared `(T)?`. One
transition over the 751-program proc/lambda subset:
`test_scalar_class_test_reads_nil` REFUSED->PASS. The two other admitted
programs stop at unrelated pre-existing seams (nullable_int operand; boxed
catch-nil unbox) and their pin is withheld. HEAD expects 2,500 PASS / DIFF 34 /
EXITDIFF 2 / BUILDFAIL 116 / REFUSED 6,507.

Iteration 18 of the 2026-12-02 run, phase n204 (the `filter_map` helper): a
gated `sp_filter_map` pair (generic `Array(T)`, plus `Array(SpValue)` for the
boxed carrier) behind `uses_filter_map`, claimed only for a POLY-element array
LITERAL receiver. `test_and_short_circuit_nil` REFUSED->PASS, a one-program
manifest delta; the other four sole-obstacle candidates each hit an unrelated
downstream seam and keep their named refusal (parked in
`experiments/2026-12-02-filter-map-helper.md`). HEAD expects 2,499 PASS / DIFF
34 / EXITDIFF 2 / BUILDFAIL 116 / REFUSED 6,508.

Iteration 13 of the 2026-12-02 run, phase n199 (the builtin-Method wrapper's
forward): the analyzer's synthesized `def __bam_N(__bam_r, ...) = __bam_r.<sym>(...)`
wrapper is emitted at its call site as the builtin call it forwards
(`cr_bam_wrapper` reads `bam_sym`/`bam_poly`/the single-call body/its
`__bam_r` receiver; the arm replaces the callee name with the body call's own
name, so `slice`->`[]` is honoured and the argument count rules apply), with
Ruby's `ArgumentError` emitted statically for a binop wrapper's wrong count.
Manifest delta exactly ONE program: `builtin_array_method_capture`
REFUSED->PASS, byte-identical to CRuby. 0 PASS regressions, 0 new DIFF; gate
green (agree=177 refuse=18 diverge=0). Declined: rest-parameter (variadic)
wrappers, `bam_poly`, accessor writes, splat sites. HEAD expects 2,485 PASS /
DIFF 34 / EXITDIFF 2 / BUILDFAIL 114 / REFUSED 6,524.


Last updated: 2026-12-01 (**iteration 13 -- ADOPTION of driver run
`20261201-003930`: PASS 2,366 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 96 / REFUSED
6,661, 0 regressions against the 2,342 baseline, clean 34-row inventory (28
structural, 6 environmental)**). `test/crystal_corpus_baseline.txt` is
re-baselined in place from the run's `results.txt` (9,159 rows, same keys, same
order, 31 changed status rows) and the claim line is re-pointed at the run, so
the drift resets to zero emitter commits. The 31 transitions are exactly the
forward steps the live `## NEXT` block records: 24 REFUSED->PASS and 7
REFUSED->BUILDFAIL, no PASS lost. The run is `kind=delta` at HEAD `6eb5e30aa`
with `dirty=0` and `COMPLETE`; its cache key includes the toolchain fingerprint,
so every reused verdict was measured by Crystal 1.19.1 and CRuby 4.0.9. Its
BUILDFAIL 96 is one below the projection of 97, and the emitted total
(PASS+DIFF+EXITDIFF+BUILDFAIL = 2,498) matches it exactly. No source changed, so
no manifest regeneration was owed; `.agent-loop/ADOPT` is removed. The NEXT item
(the immediate class allocators plus `Bool#!~`) is unchanged.

Last updated: 2026-11-26 (**iteration 98 -- ADOPTION of driver delta run
`20261126-074627`: PASS 2,303 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 84 / REFUSED
6,736, 0 regressions against the 2,296 baseline, inventory reconciled to a clean
34 rows (0 fixable, 28 structural, 6 environmental); gate green agree=133
refuse=17 diverge=0, manifest 2,423 emitted / 9,159**). No source changed, so no
manifest regeneration was owed and the emitter-commit drift resets to ZERO. The
run's inventory check had blocked adoption over one unclassified DIFF,
`test_tail_iter_receiver_more`, and its disposition was measured, not guessed:
the run's diff is the single line `-[3, 1, 2, nil, 9]` vs `+[3, 1, 2]`, and a
re-emit at HEAD shows `def grow` as `c = sp_nilable(all());
sp_arr_gap_store(c, c.size + 1, 9)` -- `sp_nilable` builds a COPY so the gap
store never reaches `@rows`, whose slot is `Array(Int64)` and could not hold
Ruby's nil pad anyway. That is BLOCKERS' 2026-11-26 seam 2, the parked
nil-extension element model; seam 1 (the combinator block form answering its
receiver) is phase n122's rung and is what turned this program's BUILDFAIL into
a DIFF. It enters the inventory as `nil-extension`/`structural`. The eight status
moves between the replaced baseline and the run are all forward and all already
known work: seven BUILDFAIL→PASS (`test_array_push_value_poly_elem`,
`test_builtin_class_const_call_skips_class_method`,
`test_enumerator_blockless_regroup`, `test_hash_boxed_with_nullable_user_hash`,
`test_rescue_modifier_empty_container`, `test_setter_value_poly_root`,
`test_string_conformance_wave2` -- phases n115-n123's uncredited gains) plus
`test_tail_iter_receiver_more` BUILDFAIL→DIFF. `test/crystal_corpus_baseline.txt`
is the run's `results.txt` (9,159 rows, key order identical to the file it
replaced), so the two names that had no baseline row before now have one (both
REFUSED). 84 BUILDFAIL rows remain and their live-at-HEAD count is unchanged
from iteration 96's full rebuild plus n123. See
`experiments/2026-11-26-adoption-20261126-074627.md`.

Last updated: 2026-11-26 (**iteration 96 -- phase n123, a blockless iterator VALUE fed to an eager
Enumerable step gets `.to_a`: +1 PASS, 0 regressions, 0 new DIFF; gate green
agree=132 refuse=17 diverge=0, manifest 2,423
emitted / 9,159, inventory clean at 33 rows with one row OWED at the next
adoption**). The claim line still names the adopted delta `20261125-221854` at
**PASS 2,296 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 92 / REFUSED 6,736**; HEAD
measures **PASS 2,303 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 84 / REFUSED 6,736**
-- derived, not projected: the 92 baseline BUILDFAIL rows were rebuilt live at
this HEAD (85 still fail, 6 are the n115-n121 gains, 1 is n122's DIFF) before
n123 moved one of the 85 to PASS, and n123's own emission delta is exactly 2
programs (the other stays BUILDFAIL at the parked
Rational gap). 9 emitter
commits of drift since the measured run (limit 10); the FULL backstop is due by
2026-11-28 (last full `20261121-030624`). See
`experiments/2026-11-26-lazy-enum-recv-window.md`.
`test/hash_boxed_with_nullable_user_hash.rb` BUILDFAIL->PASS byte-identical.
`total ^= x.hash()` emitted the operand raw and Crystal refuses
`Int64#^(Int32 | UInt64 | Nil)`; CRuby raises `TypeError: nil can't be coerced
into Integer` for `1 ^ nil` -- and for a Symbol, String, Array AND Float operand,
since the bitwise operators take no Numeric coercion -- which this program never
reaches. `cr_nil_arg_typeerror()` -> `sp_nil_arg(<expr>, "<text>")` already spells
that for the arithmetic operators, but `cr_operand_nilable` reports "not nilable"
because `cr_callee_scope()` resolves a callee only for a bare call or a
local-receiver call, and `cr_call_may_nil` is gated off operator names. A NEW
narrow predicate `cr_bitop_operand_may_nil` (an operand that is a
program-undefined call with no literal receiver, or a local/ivar read whose
writes include nil or whose type is poly/unknown) drives the arm on the
compound-assignment node only; the Int arms stay native and `cr_operand_nilable`
is untouched so no other operand churns. Manifest delta exactly ONE program; the
101 programs emitting a compound bit-op or a `.hash` call re-ran with 13 PASS and
the target the only transition. A `Tag.new(nil)` probe confirmed the nil arm exits
1 with an empty stdout and `nil can't be coerced into Integer (TypeError)`.

Last updated: 2026-11-26 (**iteration 87 -- ADOPTION of driver run
`20261125-221854`, measured at the iteration-86 HEAD `370a27be4`**): the
committed baseline is that run's `results.txt` -- **2,296 PASS / DIFF 33 /
EXITDIFF 2 / BUILDFAIL 92 / REFUSED 6,736** over 9,159 programs, same keys in
the same order, **11** status rows changed and **all of them BUILDFAIL->PASS**
(`crystal-corpus-gate: PASS (2296 PASS baselined, 0 regressions)`). The 11 are
exactly the work the previous adoption (`20261125-153319`, 2,285) predates:
n113's `test_poly_write_nilable_int_io_converted`, n114's
`test_map_bang_fresh_receiver` + `test_array_fresh_frozen_push`, and eight
BUILDFAIL->PASS the ledger had not yet credited
(`test_empty_hash_poly_keys`, `test_hash_default_proc_key`,
`test_hash_sort_by_key_rooted`, `test_issue_2876`,
`test_multi_assign_ivar_type`, `test_poly_str_hash_keys_boxed`,
`test_safe_nav_iter_stmt`, `test_string_boxed_local_iterator_element`). No
emitter change: manifest 2,423 emitted / 9,159 unchanged, inventory clean at 33
rows (0 fixable, 27 structural, 6 environmental), full gate green (ledger
agree=132 refuse=17 diverge=0), `crystal_status.sh --check` green. The
`claim:` line moves to `20261125-221854` with zero emitter commits of drift;
HEAD equals the adopted run and the next item is Item A,
`test_hash_boxed_with_nullable_user_hash`. The FULL backstop is approaching
(115h of the 168h limit elapsed; last full `20261121-030624`).


Last updated: 2026-11-26 (**iteration 86 -- phase n114, `String#scan` in value
position answers `Array(String)` when the pattern cannot capture: +2 PASS, 0
exposures, 0 regressions; gate green agree=132 refuse=17 diverge=0, manifest
2,423 emitted / 9,159, inventory clean at 33 rows**).
`test/map_bang_fresh_receiver.rb` and `test/array_fresh_frozen_push.rb`
BUILDFAIL->PASS byte-identical. The analyzer types a scan entry as the String
Ruby answers for a pattern with NO capture group, but every value-position
`scan` was spelled with `sp_scan_ruby`, whose answer is the
`String | Array(String | Nil)` capture-row union -- so a block over the result
bound that union and `/\A\d/.match?(s)` had no `sp_match_p` overload to land on.
`cr_scan_nocap_pattern()` already proves the fact and the BLOCK form already
uses it (`sp_scan_ruby_nocap`); the value form now takes the new gated
`sp_scan_ruby_str` -> `Array(String)`. Hand-patching the emitted `.cr` first
proved there is no second seam (Crystal's `Array(T)#map!` takes a block that
answers a wider type), and the alternative -- an untyped `sp_match_p` arm --
would have rewritten the unconditional prelude for every program and only moved
the union one call later. Manifest delta exactly the 25 programs that emit a
value-position `scan`; all 25 re-ran PASS (23 baselined PASSes held).

Last updated: 2026-11-25 (**iteration 85 -- phase n113, `IO#write` on a union
receiver tests with `is_a?(IO)`: +1 PASS, 0 exposures, 0 regressions; gate
green agree=132 refuse=17 diverge=0, manifest 2,423 emitted / 9,159, inventory
clean at 33 rows**). `test/poly_write_nilable_int_io_converted.rb`
BUILDFAIL->PASS byte-identical (`1`, `122`, `nil`). The handoff's approach --
one hand-written catch-all beside `sp_io_write(io : IO, s : String)` -- was
measured and DISPROVED: Crystal type-checks an untyped overload arm's BODY over
the WHOLE union, so `recv.write(arg.to_s)` dies on the `IO::FileDescriptor`
member (`must: IO, fixed: (IO | Int64)` for the `forall` spelling) even though
the per-member split picks the `IO` arm at run time. That corrects iteration
84's conclusion: per-member overload dispatch is safe only when the catch-all's
body is member-agnostic (`raise`, `sp_no_method_error`). What compiles is a
run-time test with the receiver and the argument each bound once --
`__spiow0.is_a?(IO) ? sp_io_write(__spiow0, __spioa0.to_s) :
__spiow0.write(__spioa0)` -- using the `sp_io_write` that already lives in the
unconditional runtime prelude, gated by a syntactic `cr_value_may_be_io` trace
because the emitter still does not know a union's members. Manifest delta
exactly the 2 programs that emit the shape: the target and the baselined PASS
`test_share_strings_class_value_builtin_io`, which held. The turn also re-measured
both `## NEXT` candidates at HEAD and wrote their real first errors into the new
block. See experiments/2026-11-25-io-union-write-runtime-dispatch.md. Counts at
HEAD: **PASS 2,295 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 93 / REFUSED 6,736**. A
FULL run is now due (114h of the 168h backstop).


Last updated: 2026-11-25 (**iteration 84 -- phase n112, an untyped arm makes
`String#insert` answer a MIXED union receiver: +1 PASS, 0 exposures, 0
regressions; gate green**). The turn's first act was re-measuring the handoff's
two items and disproving both: `test_hash_sort_by_key_rooted`,
`test_issue_2876`, `test_multi_assign_ivar_type` (the `<=>`-with-a-union-operand
cluster) and `test_hash_default_proc_key` (the `Hash#default(v)` setter) all
build and answer byte-identical to CRuby at HEAD. Rebuilding the frontier from
HEAD instead of the ledger gave 8 stale BUILDFAIL rows (all PASS) and 95
build errors, every one a singleton. `test_string_boxed_local_iterator_element`
(5 statements) died because `sp_mut_insert` had no arm for the `Int64` member of
`Int64 | SpStr`; a three-line probe showed Crystal selects overloads per union
member (so an untyped arm cannot steal a member a specific arm accepts), and the
raising arm that already ships for `sp_mut_prepend` is the precedent. Manifest
delta exactly the 8 `sp_mut_insert` users, all re-run: the target
BUILDFAIL->PASS byte-identical (`"<xy>"`) and seven baselined PASSes held;
experiments/2026-11-25-mixed-union-insert-overload.md. Counts at HEAD:
**PASS 2,294 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 94 / REFUSED 6,736**. The
STATE.md `## NEXT` block is now the canonical one the driver extracts (header
exactly `## NEXT`, at the top, closed by `## History`), so the next HANDOFF
quotes this item instead of a 2026-11-25 archive.


Last updated: 2026-11-25 (**iteration 83 — phase n111, `x.dup` joins the
fresh-array receivers: +1 PASS, 0 exposures, 0 regressions; gate green
agree=132 refuse=17 diverge=0, manifest 2,423 emitted / 9,159, inventory clean at
33 rows**). `test_array_fresh_frozen_push` BUILDFAIL→PASS byte-identical to CRuby:
`cr_recv_is_fresh_array` lists the calls whose array VALUE nothing else holds so a
foreign element is copied into the boxed carrier, and `dup` — Ruby's own
"answer a copy" — was missing, so `p "a b".split.dup.concat([1, :x])` emitted the
native `concat` and died in Crystal's `copy_from`. Both `Pointer#copy_from`
programs were re-verified at HEAD first (standing rule: an adopted BUILDFAIL row
can be a stale verdict); the other one is the parked callee-parameter widening,
measured this turn and NOT touched. `clone` stays out of the list on the
frozen-bit argument, and a program's own `dup` is still answered by the
`cr_any_method_named` branch ahead of it. Details:
`experiments/2026-11-25-dup-is-a-fresh-array.md`, phase n111.

Last updated: 2026-11-25 (**iteration 82 — phase n110, a mixed array literal read
through a local casts its HASH element to the literal's own type: +1 PASS, 0
exposures, 0 regressions; gate green agree=132 refuse=17 diverge=0, manifest 2,423
emitted / 9,159, inventory clean at 33 rows**). `test_poly_str_hash_keys_boxed`
BUILDFAIL→PASS byte-identical to CRuby: `h = hs[2]` out of a five-hash literal
carried Crystal's union of all five hash types, so `h.keys` was a union of arrays
and `sp_store_any` had no overload for a String beside `Array(Int64)`. Hand-patched
first: the ONE cast `.as(Hash(String, Int64 | String | Nil))` builds and answers all
eight lines exactly, so the rung was the cast and not the boxed-carrier lift the
handoff proposed (`sp_boxed_arr` is not even emitted there, and the prelude's
`sp_store_insert_any` is dead code spelling Ruby's `insert`, not `[]=`).
`cr_lit_hash_union_ty` spells the literal's own key/value unions and refuses any key
or value whose analyzer kind disagrees (a mutable `SpStr`, a Bignum);
`cr_local_never_escapes` keeps an alias, a call argument, a block pass or a `return`
from letting a callee swap the element. Manifest delta 5 programs, all re-run.
Details: `experiments/2026-11-25-hash-literal-element-cast.md`, phase n110.

Last updated: 2026-11-25 (**iteration 81 — phase n109, a POLY ivar whose DECLARED
slot is a concrete Hash answers `keys`/`values`: +1 PASS, 0 exposures, 0
regressions; gate green agree=132 refuse=17 diverge=0, manifest 2,423 emitted /
9,159, inventory clean at 33 rows**). `test_empty_hash_poly_keys` BUILDFAIL→PASS
byte-identical to CRuby: the evidence-free `@h = {}` pins the ivar to the boxed
carrier `Hash(SpValue, SpValue)` yet reads as POLY, so the boxed-dispatch arm gave
a Crystal Hash to `sp_send_any`, which takes only `SpValue`; `cr_ivar_read_slot_is_hash`
reads the declaration's own spelling through the emitted superclass chain and the
native call answers Ruby's. Probed first: a POPULATED boxed hash prints `["a", :b]`
through it, so the `Array(SpValue)` rendering is already Ruby-faithful. The turn
also measured and rejected the two handoff items (both two-rung, above) and three
more singletons whose first error is a different seam.
Details: `experiments/2026-11-25-poly-ivar-hash-slot-keys.md`, phase n109.

Last updated: 2026-11-25 (**iteration 80 — phase n108, `each_pair` on a receiver
whose class is not statically known, and `&.` keeps its nil skip: +1 PASS, 0
exposures, 0 regressions; gate green agree=132 refuse=17 diverge=0, manifest 2,423
emitted / 9,159, inventory clean at 33 rows**). `test_safe_nav_iter_stmt`
BUILDFAIL→PASS byte-identical to CRuby: Crystal spells Hash's pair iterator `each`
while a Struct's or a user class's own method is `each_pair`, so an unannotated
parameter (instantiated per call site) has no single spelling — `cr_each_pair_dispatch`
routes it through a gated `sp_each_pair` that answers the receiver as Ruby's
`each_pair` does, and under `&.` the call goes INSIDE the `try` so a nil receiver
still skips. The same turn found and fixed a latent bug: the poly `times` dispatch
was claimed for `x&.times`, whose generic arm raises `undefined method 'times' for
nil` where Ruby skips (no corpus program reached it — the baselined users all go
through the `try` form). The turn also DISPROVED both handoff items and three of the
survey's largest cluster as stale cached verdicts.
Details: `experiments/2026-11-25-each-pair-poly-and-safe-nav.md`, phase n108.


Last updated: 2026-11-25 (**iteration 79 — measured the `to be String, not SpStr`
family, NO source change, counts unchanged**): the hand-patch of
`test_hash_default_block_string_mutated` (widen `SpDefaultHash(K, String)` ->
`String | SpStr`, wrap the default block's computed value, route the mutator reads
through `sp_shovel_any`) builds and prints **6 of CRuby's 10 lines** — the four it
misses are the hash's DEFAULT, not its type: a boxed-carrier read is emitted
`(h[box(k)]? || SpValue.new(nil))`, and Crystal's `[]?` never runs a default block,
so `Log#add`'s `@by[k] << s` appends to a nil box. Shipping the widening alone is
therefore a DIFF, never a BUILDFAIL. The item is now the default-aware read that
n103's `sp_gsub_hash` miss arm already proves, which also retires
`cr_index_reads_param` (`test_poly_aref_hash_default`,
`test_sym_hash_default_through_poly_receiver`). `test_string_handle_initialize_arms`
confirmed parked with the class-value model. Gate green
(agree=132 refuse=17 diverge=0), manifest/inventory/status ledgers clean; `HEAD`
still expects **2,289 PASS / DIFF 33 / EXITDIFF 2 / BUILDFAIL 99 / REFUSED 6,736**.

Last updated: 2026-11-25 (**iteration 78 — `<=>` with a MAYBE-NIL reader operand,
phase n107, +1 PASS / 0 regressions / 0 new DIFF, 4-program manifest delta all
re-run PASS**): `test_multi_assign_ivar_type` BUILDFAIL→PASS byte-identically; the
step program is parked with its TIMEOUT argument, and the `SpStr`-into-`String`
slot family (5 programs) is the frontier. HEAD after this commit expects **2,289
PASS / DIFF 33 / EXITDIFF 2 / BUILDFAIL 99 / REFUSED 6,736** (manifest 2,423 emitted
/ 9,159); the claim line still records the adopted run `20261125-153319`
(2,285 / 33 / 2 / 103 / 6,736) and is now three emitter commits behind the tree.

Last updated: 2026-11-25 (**iteration 77 — `sort_by` with a MIXED array key uses
Ruby's comparator, phase n106, +2 PASS / 0 regressions / 0 new DIFF over the
376-program `sort` family, 2-program manifest delta**): the cluster's remaining
two members are Item A. HEAD after this commit expects **2,288 PASS / DIFF 33 /
EXITDIFF 2 / BUILDFAIL 100 / REFUSED 6,736** (manifest 2,424 emitted / 9,159);
the claim line still records the adopted run `20261125-153319` (2,285 / 33 / 2 /
103 / 6,736) and is now two emitter commits behind the tree.

Last updated: 2026-11-25 (**iteration 75 — ADOPTION of driver run
`20261125-153319`, measured at the iteration-74 HEAD**): 0 regressions against the
2,277 baseline over 18 status moves — 8 PASS gains (`test_poly_aref_hash_default`,
`test_sub_hash_default`, `test_sub_hash_default_interp`,
`test_sym_hash_default_through_poly_receiver`, `test_sym_int_hash_missing_key_nil`,
`test_lrama_features` REFUSED→PASS, `test_issue_3112` BUILDFAIL→PASS,
`test_poly_compare_recv_before_operand` DIFF→PASS), 9 REFUSED→BUILDFAIL exposures and
1 BUILDFAIL→DIFF — so `test/crystal_corpus_baseline.txt` is re-baselined in place (20
rows, two of them only column padding) and the claim line reads the adopted run:
**2,285 PASS / DIFF 33 / EXITDIFF 2 / BUILDFAIL 103 / REFUSED 6,736** (manifest 2,423
emitted / 9,159), with zero emitter commits of drift. The DIFF inventory is clean at
33 rows (0 fixable, 27 structural, 6 environmental). No emitter change this turn, so
the emission manifest and `docs/internals/crystal-backend.md` are untouched; the
measured cause of the new DIFF is in the experiment note.


Last updated: 2026-11-25 (**iteration 74 — the shared-body index read answers Ruby's
`Hash#[]`, phase n104, +2 PASS / 0 regressions / 0 new DIFF over the 153-program
`Hash.new` family, 2-program manifest delta**). HEAD after this commit expects
**2,284 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,737** (manifest
2,423 emitted / 9,159); the committed claim line still records the adopted run
`20261125-054408` (2,277 / 33 / 2 / 96 / 6,751) and is now ten emitter commits
behind the tree — the next adoption (a full or delta run) closes that drift with
n102/n103/n104's transitions. Note for the next person in this family: the
shared-body READ is Ruby-faithful now, so a program that STORES through a parameter
is the only one the boxed carrier still refuses — and it refuses by name instead of
crashing.

Last updated: 2026-11-25 (**iteration 73 — `Hash.new(default)` with a boxed VALUE
slot, phase n103, +2 PASS / 0 regressions / 0 new DIFF over the 19 sole-obstacle
programs, 6-program manifest delta**). HEAD after this commit expects **2,282 PASS
/ DIFF 32 / EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,739** (manifest 2,421 emitted /
9,159); the committed claim line still records the adopted run `20261125-054408`
(2,277 / 33 / 2 / 96 / 6,751) and the next adoption — a full or delta corpus run —
closes eight emitter commits of drift plus this rung's six transitions. The turn's
first probe (the boxed-KEY carrier `Hash(SpValue, SpValue)` for
`TY_POLY_POLY_HASH`) measured +0 PASS / 1 DIFF / 2 BUILDFAIL over the same 19 and
was reverted; the landable slice was the DECIDED-key/poly-value kinds, which
`cr_map_type` leaves non-concrete on purpose, so the claim spells them. The
measured trap worth remembering: un-refusing a program can turn a refusal into a
RUNTIME raise (a `Missing hash key` in a body shared across call sites), which no
subset of build/run verdicts on OTHER programs can predict — hence the
`cr_index_reads_param` veto rather than a landed EXITDIFF.

Last updated: 2026-11-25 (**iteration 72 — `Hash.new(default)` in value
position, phase n102, +2 PASS / 0 regressions / 0 new DIFF over the 153-program
`Hash.new` family, 10-program manifest delta**). The driver's handoff named the
17 sole-obstacle programs; the refusal arm (`cr_missing_method`, "Hash.new
(default) in value position (Crystal cannot infer the key type…)") rejected
`argc == 1` unconditionally, even where the analyzer had already back-propagated
the key kind. Two claim sites are needed because the analyzer resolves the LOCAL
of `counts = Hash.new(0)` to `TY_STR_INT_HASH` while leaving the CALL node
`TY_UNKNOWN` (debug print, since removed: `HND counts lt=24` /
`ARM id=3 callty=0`). Measurement 1 — the claim alone — gave **0 PASS and 2 new
DIFFs**, both the rung's own incompleteness: `puts counter["z"]` printed blank
because the missing-key read is the nil-answering `[]?`, and
`"hello".sub(/l/, Hash.new("?"))` printed `hello` because `sp_gsub_hash` (n842)
substitutes `""` for a key the hash does not have, Ruby's rule only for a hash
with NO default. Landing that would have shipped two hidden divergences for
nothing. Both pieces are in this commit (`default_hashes` is NAME-keyed, so any
binding shape is covered; the Hash reopen is now emitted for `uses_gsub_hash`
too because the `default` reader lives there), and measurement 2 over the same
153 programs reads PASS 13 / BUILDFAIL 5 / DIFF 0 / REFUSED 135. Note for the
next person in this family: a poly-typed hash (key kind never decided, e.g.
`test_sym_int_hash_missing_key_nil`, whose `c = Hash.new(0)` is only ever READ)
and the `default_proc`/`to_proc` faces stay refused on purpose.

Last updated: 2026-11-25 (**iteration 71 -- MEASUREMENT, NO SOURCE CHANGE: the driver's
Item C, `freeze`/`frozen?` on a POLY/union receiver, is NOT a missing dispatch. Probe 1
(`a = [+"s", 1][0]; p a.frozen?` / `b = [1, 2][0]; b.freeze; p b.frozen?, b`) emits at
HEAD and is byte-identical to CRuby -- a union read whose arms are already concrete
answers both names through the n684/n96 arms (SpStr answers them outright, an immediate
takes the no-op `freeze`); probe 2 (`a = [1, 2].freeze`) still refuses, and the reason is
`cr_scan_container_freeze`'s own veto, not an absent arm: that scan marks the program
unchecked for ANY `frozen?` read ("a cloned container's bit is not tracked here") and for
every container mutator that is not the compound store, because the frozen bit is not
enforced at a mutator. 10 of the 15 sole-obstacle programs freeze a container and then
mutate it inside `begin ... rescue => e; p e.class`, so a per-kind
`sp_freeze_any`/`sp_frozen_any` alone would make `a.concat`/`f.pop`/`f.shift` answer
where CRuby raises `FrozenError` -- ten REFUSED->DIFF steps, ten inventory rows, and ten
programs that still would not pass. Landed NOTHING: the tree is byte-identical to
`14b3ba59b` (the turn's own first edits were lost to a mid-turn tree reset and were not
re-applied, because this measurement disproves them). The three-piece unblock
(mutator-side `sp_frz_check` at the ~20 `cr_container_mutator_name` sites, the bit
across a method hop/`clone`, then the dispatch) is written up with the census and both
probes in `experiments/2026-11-25-freeze-on-union-receiver.md`. Census: 17 programs
still refuse on a `freeze`/`frozen?` line, 15 of them sole-obstacle, all baselined
REFUSED; `test_toplevel_self_main` left the family at n97 and `test_issue_3038`/
`test_issue_3131` name the IO outbuf, not the dispatch. Iteration 72 takes `Hash.new(default)`
in value position -- 17 sole-obstacle programs, three shapes, discriminating probe and
safety gate named in `## NEXT`, seven fresh emissions in `/tmp/exp/inc72/`.) -- **no
emitter change: `crystal_agent_gate.sh --fast` green at HEAD (manifest unchanged at
9,160 rows, DIFF inventory clean at 33 rows, `crystal_status.sh --check` PASS), no
corpus verdict moves, so HEAD still expects 2,279 PASS / DIFF 33 / EXITDIFF 2 /
BUILDFAIL 95 / REFUSED 6,750 and the `claim:` line stays on run 20261125-054408.**

Last updated: 2026-11-25 (**iteration 70 -- phase n100, `eql?` WITH A BOXED SIDE answers
RUBY'S `eql?`: three wrong emissions of one Ruby method, all closed with 0 corpus move.
Step 0 re-measured the handoff and found its premise already fixed -- `git log -S` names
`2033d487d` (n95) for the `sp_eql`/`sp_ident` SpBox hops, so the item was the CALL SITE:
the boxed CARRIER as receiver emitted `kept.eql?(kept)` (BUILDFAIL `undefined method
`'eql?' for Array(SpValue)`), a boxed ELEMENT read went to `sp_box_send` (run-time
NoMethodError for a method Ruby does define), and a boxed ARGUMENT reached the generic
`method 'eql?' is not in the Crystal subset` refusal -- CRuby answers true for all three
(`/tmp/exp/inc70/{s1,s2,s3}.rb`). The census was empty, like n95/n99: 41 of 2,409 emitted
programs call `.eql?`, none on an SpValue or a carrier; the four that pass `"eql?"` as a
NAME to `sp_box_send` are baselined PASS; `logs/*.build` holds no `eql` error. The runtime
half was MEASURED, not assumed: hand-patching an emitted prelude into a 12-shape harness
byte-identical to CRuby and then REVERTING each change isolated two real gaps --
`sp_eql(a : Array, b)` answered `false` unconditionally and Crystal selects it for
`[1,2].eql?(kept[0])`, and the `else` arm's Crystal `Hash#==` compares values with `==`, so
`{"a"=>1}.eql?({"a"=>1.0})` answered TRUE where Ruby says false; hence the argument unwrap
and a new `sp_eql_hash` (size, then each pair's KEY and VALUE with `eql?`). The call-site
arm sits after the `equal?` SpValue arm, gated on either side being boxed
(`cr_node_is_spvalue`/`cr_recv_boxed`) and standing down when the program defines `eql?`
anywhere (`cr_user_method_ok` + `cr_program_defines_method`: a box's analyzer kind does not
say which class it holds, and `sp_box_send` owns the per-class arms; the first version
called a `cr_class_answers_name` helper that does not exist and failed to link). Manifest
delta exactly the 39 `uses_eql` prelude users, 2,409 emitted / 6,750 refused unchanged,
the new arm firing on no corpus program; the 818-program run (all 804 equality/hash-family
keys + those 39) reports 283 PASS / 5 DIFF / 14 BUILDFAIL / 516 REFUSED with ZERO status
transitions, so **0 PASS, 0 regressions, 0 new DIFF**. The union-receiver refusal stays
honest: claiming it would need Ruby's `Range#eql?` AND `Range#hash` in `uniq` and Hash
keys, which `test_boxed_range_eql`, `test_boxed_range_eq_float_range` and
`test_hash_range_key` all exercise. Gate green, ledger `agree=132 refuse=17 diverge=0`.)


Last updated: 2026-11-25 (**iteration 69 -- phase n99, `==` ON A BOXED VALUE ASKS
RUBY'S EQUALITY, NOT CRYSTAL'S: the first of n95's three equality seams, and the
only silently-wrong one -- `kept[0] == x` over the boxed carrier emitted the native
`SpValue == Crash|Array` compare, for which Crystal's generic `Object#==(other)`
answers FALSE where CRuby answers true (probe table: true/true/false for
`kept[0] == x`, `x == kept[0]`, `kept[0] != x` against false/false/true at HEAD).
The census came first (a grep of the newest run's `work/*.cr` for a `==`/`!=` with
a nil-tolerant index read as an operand): 24 sites over 16 emitted programs, but
15 of the 16 read a CONCRETE carrier where the native compare is already Ruby's
answer -- exactly ONE corpus program hands a boxed `SpValue` to `==`,
`test_issue_3148`, whose wrong `false` makes an `unless` guard raise and its
`got.out` empty. The design question was answered against the obvious reuse:
`sp_cmp_any(a, b) == 0` is one line but Ruby defines `==` where it defines no
`<=>` (Hash, Struct, MatchData, any class with only `==`), so those pairs would
answer false where Ruby says true. `sp_val_eq` is its own dispatch in `sp_rel_any`
's shape -- unwrap each side once (n94's `raw`/`val` two lines, NOT
`responds_to?(:val)`, which hops a user class with a `val` reader), then the nil
pair, String/SpStr by `to_s`, one `if __x.is_a?(C) && __y.is_a?(C)` arm per
top-level program class taking the class's OWN `==` when the narrowed pair
satisfies its parameter (unannotated, or an object parameter naming the class or
an ancestor), a Struct's member equality, and `same?` for a class with no `==` in
its chain (Ruby's `Object#==` IS identity, which also drops Crystal's
ivar-comparing `Object#==(other : self)`), then Array/Hash/numeric/Symbol/Bool/Time
and finally `false` -- the answer the site emitted before, so no arm regresses
anything. Two exclusions: exception classes (so `sp_exc_eq` is not shadowed) and a
class whose written superclass is a builtin (its Ruby `==` is that class's). The
call-site gate is `cr_boxed_val_read` (an `SpValue`-emitting expression, or a
one-index read of a carrier `cr_recv_pin_kind` spells `Array(SpValue)`) plus
`!cr_user_method_ok`; hash carriers and mixed literals are out because they emit a
union of concrete elements. Measured: manifest delta EXACTLY 7 programs, and the
7-program run is 5 PASS / 1 DIFF / 1 BUILDFAIL -- four baselined PASSes held
(including n455/n491's `test_primitive_eq_user_class` canary),
`test_poly_compare_recv_before_operand` PASS as n94 recorded, `test_user_eq_hash_operand`
BUILDFAIL with the SAME `Expect.new(self)` error text the adopted run has, and
`test_issue_3148` still DIFF: both `==` guards stop firing and it dies one line
later on `first = arr[0_i64]` with `arr = []`, the parked past-the-end nil read, so
its inventory row moves `boxed-slot` -> `nil-extension` (structural, unchanged
disposition). **0 PASS, 0 regressions, 0 new DIFF**; gate green (manifest 2,409
emitted / 6,750 refused, inventory 33 rows with the one owed `fixable`, ledger
agree=132 refuse=17 diverge=0). HEAD still expects **2,279 PASS / DIFF 33 /
EXITDIFF 2 / BUILDFAIL 95 / REFUSED 6,750** and the claim line stays at the adopted
`20261125-054408`.

Earlier (**iteration 68 -- phase n98, THE STRUCT MEMBER WRITER CHECKS
THE FROZEN BIT WHERE IT WRITES: the previous turn's reading of the code it had just
landed found the defect -- the synthesized Struct `[]=` emitted
`"    SpFrz.check(self)\n"` BEFORE each `def []=(...)` signature, so the call sat in
the CLASS BODY, ran once against the class object, and the setter checked nothing. The
census came first (an awk pass over the run's `work/*.cr` for that line followed by a
`def []=(` line): EXACTLY five programs -- `test_issue_3078`, `test_issue_3119`,
`test_object_freeze_flag`, `test_poly_ivar_set_frozen`, `test_respond_to_send` -- ALL
baselined PASS, because a LITERAL key never reaches this method (`s[:a] = 9` is
rewritten to the attr writer, which carries its check inside its body). A COMPUTED key
does: `probe2.rb`'s three writes through a frozen Struct all stored silently --
`[9, 9]` where CRuby prints `[1, 2]` -- so it is a wrong answer, not a build error.
Where the check belongs was settled by a probe of CRuby's ORDER, not by prose:
`Struct#[]=` resolves the member/index FIRST, so `s[:zz] =` is `NameError: no member
'zz' in struct`, `s[9] =` is `IndexError: offset 9 too large for struct(size:2)` and
`s[-9] =` is `offset -9 too small`, and only a key that resolves reaches `FrozenError:
can't modify frozen S: #<struct S a=1, b=2>` -- which rules out the obvious one-line
fix (one statement above the `case` turns those misses into FrozenError). The Symbol
and String overloads now wrap each member arm (`when :a then (SpFrz.check(self);
@a = value)` -- the parenthesised sequence still answers the assignment, so the setter
still answers the stored value) and the Int64 overload takes one statement after the
two bounds raises; n96's boxed group wraps `@a = sp_box(value)` the same way, three
copies of the flag test became one `frz` per member-type group, and `ci->is_data` keeps
its exclusion (Ruby's `Data` has no `[]=`). Trap recorded: the `[]` READER emits the
same two bounds-raise lines as `[]=`, so an edit keyed on that text puts the check in
the reader (the hand patch did exactly that). Probes 1-3 -- every key shape and miss,
computed keys, a widened/boxed member -- are byte-identical to CRuby after the change.
Manifest delta EXACTLY 5 lines (the census programs), emitted/refused unchanged at
2,409 / 6,750. The affected family (all 95 emitted programs with a Struct `[]=` or an
`SpFrz.check(self)` line; 84 PASS / 11 BUILDFAIL last run) reports 85 PASS / 1 DIFF /
9 BUILDFAIL, and BOTH moves are n96's already-recorded ones (`test_issue_3112`
BUILDFAIL->PASS, `test_struct_block_anonymous_name` BUILDFAIL->DIFF) -- neither program
re-hashes here, so this phase's own transitions are ZERO. **0 PASS, 0 regressions.**
Gate green (build, refusal gate, manifest ok for 9,159 at 2,409 emitted / 6,750
refused, inventory 33 rows with the one owed `fixable`, ledger agree=132 refuse=17
diverge=0). HEAD still expects **2,279 PASS / DIFF 33 / EXITDIFF 2 / BUILDFAIL 95 /
REFUSED 6,750**; the claim line stays at the adopted `20261125-054408` until the driver
measures a new run, and the inventory moves that adoption owes are above.

Earlier (**iteration 67 -- phase n97, MAIN CARRIES A FROZEN BIT:
the assigned item was the per-kind `freeze`/`frozen?` dispatch for a POLY/union
receiver, 14 of the 922 sole-obstacle programs. The census came FIRST
(`experiments/2026-11-25-poly-freeze-dispatch.md`) and DISPROVED the plan: the
fourteen split into four sub-shapes and three of them need a fact the model does
not carry -- a container's bit must survive `clone` and drop on `dup` (which is
exactly why `cr_scan_container_freeze` vetoes the whole program, so the dispatch
would turn four REFUSEDs into DIFFs), a String's bit depends on provenance the
emitter does not track (`fzl`, `+@`, `MatchData#string`, a frozen receiver's
`to_s`) and `SpFrz.key` CONTENT-keys a plain String, and a `frozen?` in a program
with no `freeze` at all is already exact but reaches 0 corpus programs. Only the
fourth shape -- top-level `self` -- is exact today, and it was landed: `main` is the
synthesized `SpMain`, a Crystal `Reference` with no frozen state, so the prelude
reopens it with the bit in an ivar initialised to `false` (`frozen?` reads it,
`freeze` sets it and answers self, `dup` answers a fresh `SpMain` because Ruby's
`dup` drops the bit, `clone` answers a fresh one carrying it through a `protected
sp_frozen_set` because Crystal forbids `other.@iv = ...` -- the first build died on
`unexpected token: "="`), gated on `uses_main_object` and on the program defining
none of those four names. The call arm claims a zero-argument `freeze`/`frozen?`
whose receiver is a `SelfNode` ONLY where self IS main: no `self_subst` (an
`instance_eval` block's self is the receiver), `cur_class < 0`, `!in_type_body` (a
class body's self is the type). Manifest delta EXACTLY 20 lines -- the 19 programs
whose emission carries `SpMain` plus the new `test_toplevel_self_main` row -- 2,409
emitted / 6,750 refused, one program newly emitted. The corpus harness over the
25-program regression surface (every program whose last-run emission carried
`SP_MAIN = SpMain.new`, found by grepping the run's `work/*.cr` and mapping the keys
back through `crystal_corpus_list.sh`, plus the five that mention
`self.frozen?`/`self.freeze`/`self.dup`/`self.clone`): 14 PASS held byte-identical,
4 DIFF held, `test_struct_block_anonymous_name` BUILDFAIL->DIFF (n96's, row owed)
and `test_toplevel_self_main` REFUSED->**BUILDFAIL** -- it emits with
`unsupported=0` and dies in Crystal at its NEXT seam, `type must be Array(String),
not (Array(String) | Nil)` for `a = nil` after `a = []`, the parked nilable-local
model. **0 PASS, 0 regressions.** Gate green (build, refusal gate, manifest ok for
9,159 at 2,409 emitted / 6,750 refused, inventory 33 rows, difference ledger
agree=132 refuse=17 diverge=0). HEAD expects **2,279 PASS / DIFF 33 / EXITDIFF 2 /
BUILDFAIL 95 / REFUSED 6,750**; the claim line stays at the adopted
`20261125-054408` until the driver measures one, and the inventory moves that
adoption owes are spelled in the `## NEXT` block above.

Earlier (**iteration 66 -- phase n96, A STRUCT MEMBER THE TYPE MAP
CANNOT NAME STOPS SPELLING `untyped`: `cr_map_type` appends a placeholder and
returns 0 for a kind it cannot name -- INCLUDING `TY_POLY`, whose arm the comment
above promises but the switch does not have -- and three Struct sites called it
while ignoring the return: the synthesized `Struct.new` constructor, the three
member writers `[]=`, and `cr_struct_elem_types`, which appends its own `SpValue`
fallback ON TOP of the placeholder, so `include Enumerable(untypedSpValue)` is
that concatenation. Crystal 1.21 removed `untyped`, so it was never a type but a
parse error; n93 had already made the STORAGE right (`@x : SpValue` plus the
boxing attr writer), so only these spellings were wrong. Census first:
`grep -lw untyped` over the last run's 2,408 emitted programs gives EXACTLY four,
all BUILDFAIL. The design question -- who boxes the argument? -- was settled by a
probe, not prose: annotating the parameter `SpValue` (the shape of the hand-patched
`.cr` that reproduced CRuby's answer) pushes the box onto every CALL SITE, so a
constructed poly struct would fail `must be SpValue, not Int64`; an UNANNOTATED
parameter that boxes inside the assignment (`@b = sp_box(b)`, n93's writer shape)
compiles for a class that IS constructed and one that is never constructed
(`experiments/2026-11-25-struct-poly-member-untyped.md`). All three sites now take
that shape, and every concrete Struct emits byte-identically. Manifest delta
EXACTLY the four programs, emitted/refused unchanged at 2,408 / 6,751, and the
harness over them: `test_issue_3112` BUILDFAIL->**PASS** (byte-identical),
`test_struct_block_anonymous_name` BUILDFAIL->**DIFF**, two BUILDFAILs unmoved at
the parked class-value model (`undefined method '[]' for S.class`, and for
`Pair.class` inside a union of class values). **0 PASS regressions.** Gate green
(build, refusal gate, manifest ok for 9,159 at 2,408 emitted / 6,751 refused,
inventory 33 rows, difference ledger agree=132 refuse=17 diverge=0). HEAD expects
**2,279 PASS / DIFF 33 / EXITDIFF 2 / BUILDFAIL 94 / REFUSED 6,751**; the claim
line stays at the adopted `20261125-054408` until the driver measures one, and the
two inventory moves that adoption owes are spelled in the `## NEXT` block above.
Incidental find, NOT fixed here: the Struct member writers put their
`SpFrz.check(self)` on the line BEFORE the `def []=` signature, so the check runs
once in the class body and the setter checks nothing -- see the live `## NEXT`
item).

Earlier (**iteration 65 -- phase n95, THE BOXED EQUALITY SEAMS
UNWRAP THEIR `SpBox`: n94's hop, applied to `sp_eql` and the generic `sp_ident`,
both of which read `x.raw` and stop, leaving a CONTAINER box as a `SpBox` -- a
`Reference`, so Crystal's `Object#==` answers false for two equal contents and
`same.as(Int64)` in `sp_ident` raises `undefined method 'as' for ::SpBox`.
Measured BEFORE implementing: a census over the last run's 2,408 emitted programs
finds the helpers in exactly 106 and ZERO call sites that hand either one a known
`SpValue`; the probe `x = kept[0]; x.equal?(a[0])` shows the bug at the emitter
(answers false where CRuby answers true) and the fix in a hand-patched `.cr`
(CRuby's line). `sp_eql` now takes ONE unconditional unwrap per side above the
kind dispatch (`x = x.val if x.is_a?(SpBox)`, NOT `sp_dig_step`'s
`responds_to?(:val)`, which a program class that answers a `val` method would
satisfy), and its newly reachable `Array`/`Array` arm shares a new `sp_eql_arr`
with the typed overload instead of duplicating the element loop; `sp_ident`
unwraps unconditionally because its `same` test raises on an `SpBox` and
`SpValue.new(SpValue.new(v))` is not Ruby's `equal?` of a boxed read beside the
value it came from. Manifest delta **106 programs** -- exactly those -- and ALL
106 re-ran against the release oracle: 97 PASS, 8 BUILDFAIL, 1 DIFF, i.e. **0
transitions, 0 PASS regressions, 0 new DIFF, 0 new BUILDFAIL**. No corpus program
reaches the fixed path (`test_boxed_string_eql` /
`test_boxed_eql_heterogeneous_array` hand a Symbol to the helper, which lands in
the `obj` arm), so this is booked as a LATENT divergence closed, not a PASS gain.
Gate green (build, refusal gate, manifest ok for 9,159 at 2,408 emitted / 6,751
refused, inventory 33 rows, difference ledger agree=132 refuse=17 diverge=0). HEAD
still expects **2,278 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 96 / REFUSED
6,751**; the claim line stays at the adopted `20261125-054408` until the driver
measures one. MEASURED BUT NOT REACHED (data for a later turn; the live item is
the `## NEXT` block above) -- the equality family n95 measured but did NOT
reach -- three separate seams, each in a different home, with their probes and
exact errors in `experiments/2026-11-25-eql-ident-unwrap-spbox.md`: (1) the `==`
of a boxed read beside the value it came from -- `kept[0] == x` emits the NATIVE
`SpValue == Array` and answers false where Ruby answers true; that is an
EMISSION-SIDE arm gap (the `==` of a boxed read must route through `sp_eql`), and
the only one of the three that is a WRONG ANSWER rather than a build error, so
take it first; (2) `kept.eql?(other)` on the boxed carrier emits Crystal's native
`SpValue#eql?` and does not build (`expected argument not to be Nil`); (3)
`kept[0].eql?(x)` reaches `sp_box_send`, whose catch-all raises `undefined method
'eql?' for an instance of SpBox(Array(Int64))`. Probe each first: expect a small
manifest delta, and note that if no corpus program reaches the seam the step lands
as another 0-status latent closure -- weigh that against the parked frontiers in
BLOCKERS.md (the emitted-union member list, the boxed-container model, the
class-value / virtual-dispatch rung), which are larger rungs. The
`test_poly_compare_recv_before_operand` row STAYS in the inventory until the
adoption whose run shows the PASS (the committed baseline still records the
DIFF).** Earlier (**iteration 64 -- phase n94, THE BOXED COMPARE
UNWRAPS ITS `SpBox`: `sp_box(v : Array(T))` is `SpValue.new(SpBox.new(v))` -- a
CONTAINER box keeps its `SpBox` INSIDE `SpValue#raw`, a scalar box has none -- and
`sp_cmp_any` unwrapped `raw` and nothing else, so the pair it dispatched on was
ASYMMETRIC: a poly slot read answers the box, the reassignment expression that
overwrote that slot answers the bare container. The element-wise `Array` arm
exists and is correct; it never saw two arrays, and the fall-through `sp_cmp_user`
answered Ruby's nil for a pair with no `<=>` where `Array#<=>` answers `-1`. The
old dispatch tested the PAIR (both boxed / each alone) and recursed, a shape that
cannot express the asymmetry; the fix is ONE unconditional unwrap per side above
the kind dispatch (`x = x.raw if x.is_a?(SpValue)` then `x = x.val if
x.is_a?(SpBox)`), proven by patching the emitted file byte-identical to CRuby
first. **1 DIFF->PASS** (`test_poly_compare_recv_before_operand`, the one fixable
inventory row) over a **59-program** manifest delta -- exactly the programs that
emit the gated helper, emitted/refused unchanged at 2,408 / 6,751 -- and a
274-program run (the delta plus every `*cmp*`/`*eq*`/`*eql*`/`*spaceship*`
program): 125 PASS, 4 DIFF, 5 BUILDFAIL, 140 REFUSED, **0 PASS regressions, 0 new
DIFF, 0 new BUILDFAIL**. The inventory row STAYS (the committed baseline still
records the DIFF, so removing it now would read as an unclassified DIFF) and is
removed at the next adoption, where the count reads 2,278 / DIFF 32 / **0
fixable**. Item A for the next turn is the SAME hop in the sibling equality seams
(`sp_eql` unwraps neither side, the generic `sp_ident` stops at `raw`), after a
census and a hand-patch probe. Gate green (build, refusal gate, manifest ok for
9,159 at 2,408 emitted / 6,751 refused, inventory 33 rows, difference ledger
agree=132 refuse=17 diverge=0). HEAD expects **2,278 PASS / DIFF 32 / EXITDIFF 2
/ BUILDFAIL 96 / REFUSED 6,751**; the claim line stays at the adopted run until
the driver measures this one.** Earlier (**iteration 63 -- ADOPTION of corpus run
`20261125-054408`, no emitter change.** The loop-owned delta (prev
`20261124-202359`, 9,159 programs, Crystal 1.19.1 / ruby 4.0.9) reads **2,277 PASS /
DIFF 33 / EXITDIFF 2 / BUILDFAIL 96 / REFUSED 6,751** -- exactly the HEAD the n85-n93
notes predicted (+30 over the ledger, and the two rows the last two handoffs called
stale, `test_argf_line_with_nul` and `test_const_toplevel_include_from_bodies`, are
PASS here, so the ledger is no longer behind the tree on either).
`test/crystal_corpus_baseline.txt` is re-baselined IN PLACE from its `results.txt`:
same 9,159 keys in the same order, **35** status rows changed, all of them starting at
`REFUSED` (30 -> PASS, 4 -> BUILDFAIL, 1 -> DIFF), so `crystal-corpus-gate: PASS (2277
PASS baselined, 0 regressions)`. The four BUILDFAILs are n93's own exposures and all
one seam: a Struct member whose type `cr_map_type` cannot name spells the LITERAL
`untyped` into the synthesized `def initialize(@a : untyped, ...)`, which Crystal's
parser rejects outright -- and measured over the corpus those four are the ONLY
programs that emit the token. The DIFF is n93's other exposure, and its cause was
MEASURED before the row was written (`experiments/2026-11-25-adopt-20261125-054408.md`):
`sp_cmp_any` unwraps `SpValue#raw` but never the `SpBox` that `sp_box(v : Array(T))`
puts inside it, and the pair it is handed is ASYMMETRIC -- `SpBox(Array(Int64 |
String))` against the bare `Array(Int64 | String)` a reassignment expression answers --
so the element-wise `Array` arm never fires and the fall-through gives Ruby's nil where
`Array#<=>` gives `-1`. Unboxing the box on EACH side independently makes the program
byte-identical to CRuby (proved by patching the emitted file), so the row is
`boxed-slot` / **`fixable`** -- the honest disposition, and it puts HEAD back at ONE
fixable inventory row (33 rows: 1 fixable / 26 structural / 6 environmental; M2's box
stays checked because the milestone closed, but HEAD carries work again and item A is
that row). Inventory gate clean; the full gate is green (difference ledger agree=132
refuse=17 diverge=0, manifest ok for 9,159 at 2,408 emitted / 6,751 refused) and HEAD
equals the adopted run. The full backstop stays due 2026-11-28 (last full
`20261121-030624`).** Earlier (**iteration 62 -- phase n93, THE GENERATED ATTR WRITER BOXES INTO
ITS POLY SLOT: a POLY/UNKNOWN ivar already declares `SpValue` and the tracked write path boxes
into it, but the synthesized `def x=(v)` body was `@x = v` -- a raw argument stored into a
`SpValue` slot -- so `sp_unbox_as(@x, T).x = v` failed to type check and the `CR_POLY_IVARS == 0`
"reads safely" escape had to count that writer as a safe read. The writer now emits
`@x = sp_box(v)` and answers the ARGUMENT (Ruby's assignment expression is the argument's value,
which is why the carrier wants 14 more programs), and `cr_ivar_reads_safe` no longer claims the
writer. +12 REFUSED->PASS, 4 REFUSED->BUILDFAIL (all four at the `untyped` Struct-member
spelling -- the NEXT item), 1 REFUSED->DIFF (`test_poly_compare_recv_before_operand`; the
cause written here then -- "`sp_cmp_any` has no element-wise Array compare" -- was WRONG, the
arm exists: what it never sees is the `SpBox` around a boxed container operand, measured at
iteration 63), 0 PASS
regressions over the 124 programs re-run (111 PASS / 13 BUILDFAIL held); gate green agree=132
refuse=17 diverge=0, manifest ok for 9,159 at 2,408 emitted / 6,751 refused, inventory 32 rows.
HEAD reads 2,277 PASS / DIFF 33 / EXITDIFF 2 / BUILDFAIL 96 / REFUSED 6,751, and the
driver's run confirmed +30, adopted at iteration 63.** Earlier (**iteration 61 -- phase n92, `instance_variable_defined?`
on a slot plus `defined?(@ivar)`: Ruby asks "was this ivar EVER assigned", which
Crystal's ivars cannot see (an unset slot and a nil-assigned one are the same
value), so the call is claimed from the decision the emitter ALREADY keeps --
`nilable_ivars` -- as `true` for an always-assigned slot, `false` for one no class
in the chain declares, and `(!@x.nil?)` for the nilable slot, and that third arm is
taken only when no write can hand the ivar nil (a call, an index read, a literal
nil, an operator or `||`/`&&` value all keep the named refusal, and so does a class
method, where Crystal has no metaclass instance storage). The same probe showed
`defined?(@ivar)` answering the static `"instance-variable"` for a slot the program
may leave unset -- a real divergence -- so that read is dynamic for exactly that
state. +3 PASS (all REFUSED->PASS, byte-identical), 0 exposures, 0 regressions;
gate green agree=132 refuse=17 diverge=0, manifest ok for 9,159 at 2,391 emitted /
6,768 refused, inventory 32 rows. HEAD reads 2,265 PASS / DIFF 32 / EXITDIFF 2 /
BUILDFAIL 92 / REFUSED 6,768, the ledger still measured at `20261124-202359` with
nine emitter commits (n84-n92) on it -- the driver's next run is due and must
confirm +18.** The turn also re-read the frontier with the RIGHT filter (the
`-WHYS` log prints one line per obstacle KIND annotated `(N total outside the
subset)`, so "one `spinel:` line" is 6,767 programs while "ONE obstacle" is **922**
-- the last two handoffs' 2,141 and 1,717 figures were the wrong population) and
the corrected distribution is in the n92 phase entry. Earlier (**iteration 59 --
phase n90, `gets` answers Ruby's WHOLE LINE: Crystal's `gets` family CHOMPS the
line terminator by default and Ruby's never does, and the emitter only passed
`chomp: false` on its NON-nil-tolerant spelling, so every nil-tolerant read
(`p ARGF.gets`, a `rescue` clause, an `if`-predicate operand) silently lost the
newline: the arm now carries `chomp: false` on all three receiver spellings and
keeps `.not_nil!` only where nil is unsafe. 0 PASS, 0 regressions -- manifest delta
EXACTLY 2 programs, both PASS; gate green. Earlier still: iterations 55-58, phases
n86-n89, +9 PASS in all, are in the phase log. The handoff's `Hash#key?` item was
MEASURED AND REVERTED (0 PASS / 8 DIFF / 2 BUILDFAIL over its ten programs -- every
DIFF the parked out-of-range index read), and so was `Hash.new(default)` in a boxed
slot (25 programs whose SOLE obstacle is that construction: 1 PASS, 4 DIFF, 20
BUILDFAIL -- 15 of them `Hash(SpValue, SpValue)#[]=` refusing a plain key). Both
numbers, and the frontier re-survey, are in
`.agent-loop/experiments/2026-11-25-gets-chomp-false-and-two-measured-rungs.md`.
Earlier (**iteration 58 -- phase n89, the ASSIGNMENT CHAIN in
value position: `n1 = n2 = n3 = n4 = 0` nests, each inner write IS the outer one's
value, and Crystal reads the same right-associative expression, so the value arm of
a write now admits a DIRECT parent that is itself a plain write node (an
operator-assign and a MultiWrite still refuse -- the first routes the value through
the reader, the second destructures). No purity gate is needed: the value is
written once at its own position, never duplicated: +3 PASS, 0 exposures, 0
regressions; gate green agree=132 refuse=17 diverge=0, manifest ok for 9,159 at
2,387 emitted / 6,772 refused, inventory 32 rows; HEAD reads 2,261 PASS /
DIFF 32 / EXITDIFF 2 / BUILDFAIL 92 / REFUSED 6,772, the ledger still measured at
`20261124-202359` with six emitter commits on it.** All three gains were
REFUSED -> PASS and each was re-run: the target, `test_chained_ivar_write_call_rhs`
(the chain's rhs is a side-effecting call, answered once) and
`test_issue236_chain_empty_literal` (`@a = @b = {}` into two typed container
slots, shared object intact). A latent divergence n88's probe surfaced is RECORDED
and left alone: the ARGF / `$stdin` / bare `gets` arm emits `.gets()`, which in
Crystal CHOMPS the line terminator Ruby answers (`chomp: false` is Ruby's
reading), invisible to a corpus that runs both sides with `/dev/null`. Earlier
(**iteration 57 -- phase n88, `while (l = ARGF.gets)`: the loop tests the ASSIGNED
value, so the value lands in a temp that is tested before the local is assigned,
and every read of that local must sit inside the loop (a read after it crashes
Crystal's type visitor): +1 PASS, 0 exposures, 0 regressions, manifest 2,384
emitted / 6,775 refused**). Earlier
(**iteration 56 -- phase n86, a SPLAT into a CLASS
CONSTRUCTOR (`Track.new(*[3])`), and Ruby's `Time#zone` NAME: +1 PASS, 0 exposures,
0 regressions; gate green agree=132 refuse=17 diverge=0, manifest ok for 9,159 at
2,382 emitted / 6,777 refused, inventory 32 rows**). The `SplatNode` row n85 left in
`## NEXT` was a missing CALLEE, not a missing gate: `cr_call_args_spliced` learns the
parameter list from `cr_callee_scope_of_node`, which has nothing for `new` because a
constructor is not a scope -- so `cr_ctor_scope_of_new` now asks the class the
receiver names for its OWN or INHERITED `initialize` (the same `cr_ctor_scope_chain`
the `keyword_init` rung walks), and every gate the splice already had still applies
(no rest / keyword-rest / post-rest / keyword / forwarding parameter, no block beside
the splat). A class whose constructor the analyzer SYNTHESIZES is refused BY NAME: a
Struct's generated list -- whose `keyword_init: true` spelling this splice does not
produce -- would match the arity and bind wrong. Probes byte-identical to CRuby for a
plain and an inherited `initialize`; `def initialize(a, *rest)` and `Struct.new(:a)`
still refuse by name. The same program's last line then diverged on an UNRELATED
seam: Ruby's `Time#zone` is the zone's NAME ("UTC" / "PDT" / "PST", NIL for a Time at
a fixed UTC offset, which has none) where Crystal answers the whole
`Time::Location::Zone` and printed `Time::Location::Zone(UTC +00:00 (0s) STD)`, so a
gated `sp_time_zone` renders `z.name == t.location.name && z.name != "UTC" ? nil :
z.name` -- all five probed rows match CRuby (a fixed offset names its zone by the
offset text in Crystal, which is how the nil case is told apart). That receiver is a
UNION (`Time` beside a program object that OWNS `zone`) and the emitter cannot name a
union's members (the parked dispatch), so the helper's generic arm DELEGATES
(`x.is_a?(Time) ? sp_time_zone(x) : x.zone`): a member without the name fails to
compile there exactly as it does in the raw call emitted today, so non-Time answers
are preserved -- measured, the file's three program-object sites still print their
own `Int64`. Manifest delta is EXACTLY one row (`test_boxed_reader_named_like_time_method`,
un-emitted -> emitted): nothing else in 9,159 programs emits a `zone` call. The
216-program `.zone`/`new(*`/`Time.at` subset through the corpus harness moved on that
program ALONE, REFUSED -> PASS, 31 PASS / 1 BUILDFAIL / 184 REFUSED, 0 regressions.
HEAD reads **2,256 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 92 / REFUSED 6,777**; THREE
emitter commits (n84, n85, n86) sit on the measured ledger `20261124-202359`, newest
`kind=full` run `20261121-030624` (the 168-hour contract is due 2026-11-28, deltas
admissible until then). The measurement, the five-row zone table and the
delegating-generic-arm finding are in
`.agent-loop/experiments/2026-11-24-ctor-splat-and-time-zone.md`.)
