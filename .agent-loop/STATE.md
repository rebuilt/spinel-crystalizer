# Loop state

Last updated: 2026-10-28 (iteration 201: Float exponent pad measured, reverted)
Base commit: `da01054f1` (iteration 200: Time.at unit form, +1 PASS)
Current milestone: **M3 — zero BUILDFAIL rows** (M1 closed at 1,042 PASS)
PASS **1,042** adopted (run `20261028-163146`, at `c4f1fab9c`); DIFF 71
(0 fixable); BUILDFAIL 319; EXITDIFF 2; BUILDTIMEOUT 0; REFUSED 6,505
Status: **no source change; the Float exponent pad was measured and reverted.**
The only CRuby/Crystal float-rendering difference in a nine-float probe is the
one-digit exponent (`5.0e-07` vs `5.0e-7`). A `SpFlt` wrapper at the
`p`/`puts`/`print`/`pp` argument sites made the probe match, but the analyzer
types an expression `TY_FLOAT` even when its emitted type is `Float64 | Nil`
(so `SpFlt.new(nilable)` does not compile) and **10 baselined-PASS programs
regressed to BUILDFAIL** after the nilable field was added; it also cannot reach
a float nested in a container. Reverted; the honest fix is a Ruby-compatible
float renderer at the renderer/`SpValue` level (a value-model piece). Counts
unchanged: PASS 1,042 adopted (1,047 expected at HEAD), DIFF 71, BUILDFAIL 317,
REFUSED 6,502. **Stop retrying the call-site wrapper.**
Status (iteration 200): Time.at's unit form landed: +1 PASS, 0 DIFF.
`Time.at(sec, num, :unit)` scales the second argument by a literal unit
(`millisecond`/`msec` 1e6 ns, `microsecond`/`usec` 1e3, `nanosecond`/`nsec` 1,
`second`/`sec` 1e9) and emits `Time.unix_ns((sec).to_i64 * 1e9 + (num).to_i64 *
mult).to_local`; a non-literal unit and every uncovered shape are refused (which
restored `time_at_unit_form`/`time_to_f_nanosecond_count` to REFUSED rather than
BUILDFAIL). An unknown literal unit is `ArgumentError` with Ruby's text
(`unexpected unit: milliseconds`), but emitting it makes `time_at_unit_form` a
DIFF because the program also prints `to_f` and Crystal renders small floats as
`5.0e-7` where Ruby prints `5.0e-07` — a Float-renderer rung, recorded. 11
sole-obstacle programs: **5 PASS / 3 BUILDFAIL / 3 REFUSED, 0 DIFF**; the one
baselined-PASS `Time.at` caller still PASSes; manifest diff 3 programs, all
baselined REFUSED. The rejection canary now asserts the arm's own Time-shaped
refusal for `p Time.at(0, in: "+09:00")`. Expected adopted-relative counts:
**PASS 1,047**, DIFF 71, BUILDFAIL 317, REFUSED 6,502.
Status (iteration 199): the Time rung landed: +4 PASS, 0 DIFF.
Both halves together (iteration 191 had shown the constructor alone is
net-negative). `Time.at` sub-second forms: a Float literal's own decimal text
parsed to whole nanoseconds at compile time (a Float64 cannot round-trip
`1234567890.123456789`), a Float expression via `(f * 1e9).to_i64`, and
`Time.at(sec, usec)` with `.to_i64` casts (an Int32 times an Int64 literal stays
Int32 in Crystal and overflows); the keyword-offset form stays refused. The
surface adds `nsec`, `usec`, `sec`, `to_f`, and `round`/`floor`/`ceil` through
`sp_time_round` (whole-nanosecond arithmetic, Ruby's half-away-from-zero,
rebuilt with `Time.unix_ns(v).in(t.location)`), plus a `Time` arm in `sp_cmp_any`.
11 sole-obstacle programs: **4 PASS / 5 BUILDFAIL / 2 REFUSED, 0 DIFF**
(`issue_2865`, `issue_3089`, `sort_by_time_key`, `time_round_floor_ceil`). The 13
baselined-PASS programs mentioning `Time` and the 7 whose manifest entry changed
all still PASS. The rejection canary now asserts `Time.at(0, in: "+09:00")` (a
keyword hash in a positional position) since `Time.at(1.5)` translates — a
capability update, not a weakening. Expected adopted-relative counts:
**PASS 1,046**, DIFF 71, BUILDFAIL 317, REFUSED 6,503.
Status (iteration 198): full run `20261028-163146` adopted and re-baselined:
1,042 PASS, 0 regressions. PASS 1,042 / DIFF 71 / EXITDIFF 2 / BUILDFAIL 319 /
BUILDTIMEOUT 0 / REFUSED 6,505 over 7,939 programs; the corpus gate against the
1,039 baseline reports 0 regressions and the inventory classifies all 71 DIFFs.
**3 gained PASS** (`issue_3084`, `string_slice_bang_value`,
`receiver_before_arguments`), none lost; BUILDFAIL held at 319. The run is at
HEAD (`c4f1fab9c`) — no lag.
Status (iteration 197): no source change; the whole `eql?` rung was built and
still not landable. All four pieces were implemented — `eql?` always translates, the
helper unboxes an `SpValue` operand and compares Arrays element-wise with class
strictness, and `Array#uniq` routes through a new `sp_uniq_eql` — and the four
programs came out **4 DIFF, 0 PASS**: `uniq` through a POLY parameter still takes
the native path (`def u(a); a.uniq; end`), and Ruby's `Array#eql?` calls `to_ary`
on an operand, which the backend does not model. Refusing the poly shapes keeps
them BUILDFAIL but then the array programs cannot pass either. Reverted; counts
unchanged: PASS 1,039 adopted (1,040 expected at HEAD), DIFF 71, BUILDFAIL 319,
REFUSED 6,509. **Stop retrying this rung** until `uniq`/`eql?` have a poly
receiver path and `to_ary` coercion exists.
Status (iteration 196): no source change; the `eql?` guard was measured and
reverted.
Four BUILDFAIL programs still hit `undefined method 'eql?'`: two array ones (a
poly-typed parameter never reaches the helper because the arm keeps `equal?`'s
poly/boxed guards; Crystal defines `eql?` on nothing) and two Range ones
(`Int64 | Range` operand). Always translating plus SpValue unboxing turns all
four into DIFF (Ruby's `Array#eql?` is class-strict element-wise; `Array#uniq`
compares with `eql?`+hash so `[1.0, 1].uniq` keeps both); an Array arm leaves
only the `uniq` semantics and the boxed-mixed-literal Range read. The rung is
four pieces and none alone yields a PASS without a DIFF. Reverted; counts
unchanged: PASS 1,039 adopted (1,040 expected at HEAD), DIFF 71, BUILDFAIL 319,
REFUSED 6,509.
Status (iteration 195): two of the four new seams closed: +1 PASS, 1
BUILDFAIL→REFUSED.
`SpStr` carries only the mutators, so `String.new("abc").include?("b")` emitted
`includes?` on the SpStr and failed; `include?`, `index` and `rindex` now emit
`(recv).to_s` plus the string method on the backing String.
`test_receiver_before_arguments` PASSes. The emitted `Hash(SpValue, SpValue)`
needs boxed keys, so `dig`/`values_at` box every key on a pinned boxed hash
(`g.dig(nil)` passed a bare nil); `h.values_at(nil)` on a concrete
`Hash(Int64, Int64)` is refused by name (Ruby answers nil for the missing entry),
so `test_int_hash_nil_key_lookup` is REFUSED rather than BUILDFAIL. The other two
new seams are the parked parameter widening (`test_empty_hash_param_default`) and
nilable ivars (`test_hash_reader_as_key`). 41 baselined-PASS programs calling
`.dig(`/`.values_at(`/`.include?(`/`.index(`/`.rindex(` all still PASS; manifest
diff exactly 2 programs. Expected adopted-relative counts: **PASS 1,040**,
DIFF 71, BUILDFAIL 319, REFUSED 6,509.
Status (iteration 194): full run `20261028-154659` adopted and re-baselined:
1,039 PASS, 0 regressions. PASS 1,039 / DIFF 71 / EXITDIFF 2 / BUILDFAIL 321 /
BUILDTIMEOUT 0 / REFUSED 6,506 over 7,939 programs; the corpus gate against the
1,034 baseline reports 0 regressions and the inventory classifies all 71 DIFFs.
**5 gained PASS** (`array_slice_bang_bounds`, `array_slice_bang_out_of_range`,
`default_nil_param_with_str_return`, `infer_trailing_raise_return`,
`issue_3028`), none lost. Note the BUILDFAIL count rose by 4: those are
REFUSED→BUILDFAIL conversions from the `slice!`/`key?` rungs, which exposed their
next seam (M3 debt, not a regression). HEAD (`3595be73c`) adds
`String#slice!` (+2 measured), so the next run should read **1,041 / 71 / 2 /
320 / 0 / 6,513**.
Status (iteration 193): `String#slice!` on a mutable buffer: +2 PASS, 0 DIFF.
`String#slice!` removes part of the string in place and answers it; only a
mutable receiver (`SpStr` from `+"x"`/`String.new`; a literal is frozen in Ruby)
is claimed, through a copy-out/cut/rewrite helper family (`sp_str_bang_cut` plus
`_i`, `_2`, `_s` for a substring, `_r` for a Range). Dispatching must test the
argument **type**, not the node kind (a Range in a variable is a local read), and
a Regexp argument has no `to_i64`, so non-integer start/length pairs and
Regexp-only calls are refused by name. The 9 sole-obstacle `slice!` programs are
now **4 PASS / 5 REFUSED / 0 DIFF**; no baselined-PASS program calls `.slice!`.
Expected adopted-relative counts: **PASS 1,041**, DIFF 71, BUILDFAIL 320,
REFUSED 6,513.
Status (iteration 192): `Array#slice!` in place: +2 PASS, 0 DIFF.
`slice!` was refused for every Array receiver. Ruby removes the slice and answers
it (nil for an out-of-range start or a negative length), which the conditionally
appended `sp_slice_bang2(a, start, len)` / `sp_slice_bang_r(a, range)` pair
spells (copy the slice, then `delete_at` it). Three facts came from measurement:
a nilable `r.begin`/`r.end` does not narrow in a ternary (so `.try(&.to_i64)`
plus a `te` local), `slice!` must join the nil_ok hand-off list in `cr_emit_expr`
(or `p a.slice!(9, 2)` gets `.not_nil!` and raises), and `slice!` is a separate
mutating shape from the `slice` → `[]` mapping. 9 sole-obstacle programs: **2
PASS / 7 REFUSED / 0 DIFF** (`array_slice_bang_bounds`,
`array_slice_bang_out_of_range`); the String and poly-array forms stay refused;
no baselined-PASS program calls `.slice!`. Expected adopted-relative counts:
**PASS 1,039**, DIFF 71, BUILDFAIL 320, REFUSED 6,515.
Status (iteration 191): no source change; `Time.at` sub-second forms measured and
reverted.
`Time.unix_ns` covers `Time.at(float)`, `Time.at(sec, usec)` and a Float
expression (the literal's decimal text converts to whole nanoseconds at compile
time; `_i64` is needed on every integer), and a `Time` arm in `sp_cmp_any` makes
`sort_by` over instants exact. But the 11 sole-obstacle programs gave **0 PASS /
1 DIFF / 5 BUILDFAIL / 5 REFUSED**: each then stops on the **Time method
surface** the refusal had hidden (`to_f`, `floor`, `usec`, `round`, `eql?`, plus a
`sort_by!` path dying in Crystal's fiber stack pool). The unit of work is that
surface, not the constructor. Everything reverted; counts unchanged: PASS 1,034
adopted (1,037 expected at HEAD), DIFF 71, BUILDFAIL 320, REFUSED 6,517.
Status (iteration 190): full run `20261028-144336` adopted and re-baselined:
1,034 PASS, 0 regressions. PASS 1,034 / DIFF 71 / EXITDIFF 2 / BUILDFAIL 317 /
BUILDTIMEOUT 0 / REFUSED 6,515 over 7,939 programs; the corpus gate against the
1,020 baseline reports 0 regressions and the inventory classifies all 71 DIFFs.
26 baseline lines changed: **14 gained PASS** (the `eql?` eight, the
`then`/`yield_self` five, and `string_slice_range`) plus 12 other transitions;
none lost. HEAD (`08481d166`) is one commit ahead (`Hash#key?`, +3), so the next
run should read **1,037 / 71 / 2 / 320 / 0 / 6,517**.
Status (iteration 189): `Hash#key?` translates to `has_key?`: +3 PASS, 0 DIFF.
A rebuilt sole-obstacle method histogram has no free table rungs left. Ruby's
`Hash#key?` is `has_key?` exactly, and Crystal spells only the latter, so the
name is translated for hash receivers and the per-type refusal is removed. The
first measurement gave 3 PASS + 1 DIFF: `test_hash_range_key` diverges on a
*Range* key, because Ruby compares hash keys with `eql?`+hash while Crystal's
`has_key?` uses `==`+hash and the two disagree when the endpoint classes differ
(`(1..2).eql?(1..2.0)` false, `==` true); a narrow refusal for a Range argument
keeps that program REFUSED. Measured after the narrowing: **3 PASS / 1 REFUSED /
4 BUILDFAIL / 0 DIFF**; no baselined-PASS program calls `.key?`. `freeze` was
also measured as a no-op (9 PASS / 2 DIFF — both the frozen-state semantics), so
it stays parked behind a real frozen flag. Expected adopted-relative counts:
**PASS 1,037**, DIFF 71, BUILDFAIL 320, REFUSED 6,517.
Status (iteration 188): no source change; the array index-nil rung was built,
measured and reverted. The follow-up to 187 built `sp_slice2` (Ruby's `a[start, len]` nil +
truncation, probed on seven forms), the `slice` nil_ok hand-off, array Range
reads via `[]?`, and the array `slice` mapping. Each variant was blocked
differently: nilable only in nil-tolerant contexts leaves `x = a[4..]` raising
where Ruby answers nil (DIFF); nilable everywhere turns the baselined-PASS
`test_array_index_range_variable` (a range read through a parameter, returned)
into BUILDFAIL; literal-Range-only restores it and re-breaks the value-position
variable range. Ruby's `a[range]` never raises, so the faithful type is
`Array(T)?` and the missing fact is flow-sensitive — the same class as BLOCKERS
#22. Counts unchanged: PASS 1,020 adopted (1,034 expected at HEAD), DIFF 71,
BUILDFAIL 320, REFUSED 6,520.
Status (iteration 187): `String#slice` mapped onto the index read: +1 PASS, 0 DIFF.
`slice` was refused by name; Ruby's `String#slice` is the index read in every
form and the string index path already carries Ruby's nil answers, so a
`TY_STRING`/`TY_STRBUF` receiver now reuses `cr_emit_index_call` verbatim
(`slice!` and the Hash/Array forms stay refused). The array half was measured
and NOT landed: mapping it produced two REFUSED→DIFF programs
(`array_slice_start_oob_nil`, `array_literal_range_past_end`) whose binaries
crash, because `a[start, len]` and `a[range]` with a start outside `[-len, len]`
raise in Crystal where Ruby answers nil — that is the index path's semantics
(the plain `a[4, 1]` lines beside them have the same problem) and needs Ruby's
out-of-range nil on array Range reads plus a truncating `(start, len)` helper
gated on `g->nil_ok`. Measured: 9 sole-obstacle programs **1 PASS / 4 BUILDFAIL
/ 4 REFUSED, 0 DIFF**; the 64-program slice list **0 DIFF**; no baselined-PASS
program calls `.slice(`. Manifest diff 5 programs, all baselined REFUSED.
Expected adopted-relative counts: **PASS 1,034**, DIFF 71, BUILDFAIL 320,
REFUSED 6,520.
Status (iteration 186): full run `20261028-121459` adopted and re-baselined:
1,020 PASS, 0 regressions. PASS 1,020 / DIFF 71 / EXITDIFF 2 / BUILDFAIL 305 /
BUILDTIMEOUT 0 / REFUSED 6,541 over 7,939 programs; the corpus gate against the
1,015 baseline reports 0 regressions and the inventory classifies all 71 DIFFs.
6 baseline lines changed: 5 gained PASS (`int_element_alias_not_string`,
`string_alias_out_of_container`, `sort_by_array_key`,
`regexp_backref_ignorecase`, `regexp_named_backref`) and one
BUILDFAIL→REFUSED; none lost. HEAD (`a41aec6b0`) is four commits ahead; the
post-run work is verified by its own subsets (`eql?` +8, `then`/`yield_self`
+5), so the next run should read **1,033 / 71 / 2 / 316 / 0 / 6,524**.
Status (iteration 185): `then` / `yield_self` landed: +5 PASS, 0 DIFF.
Both were in the blanket refusal list; they now emit
`sp_then(x : T, &block : T -> U) : U forall T, U` (the block's value, where
Crystal's `tap` answers the receiver; `x : T` is required or Crystal reports
"undefined constant T"). Two shapes stay refused: a **blockless** `then` (an
Enumerator) and `then` on a **bare empty container literal** — the block body
types the literal and that inference does not reach a literal behind a call, and
emitting it made `test_empty_hash_key_through_tap` a REFUSED→DIFF. Measured:
**5 PASS / 3 REFUSED / 0 DIFF** over the candidates (`next_in_inner_loop_keeps_outer_value`,
`nil_receiver_tap_then`, `tap_void_receiver`, `then_block_always_breaks`,
`yield_tail_tap_value`); no baselined-PASS program contains `.then`/`.yield_self`;
manifest diff is those 5. Expected adopted-relative counts: **PASS 1,033**,
DIFF 71, BUILDFAIL 316, REFUSED 6,524.
Status (iteration 184): `eql?` landed: +8 PASS, 0 DIFF.
`eql?` was refused through the blanket name list; it now emits a conditionally
appended `sp_eql(a, b)` (`==` plus Ruby's numeric class strictness and a Range
arm comparing endpoints with `eql?` and the end exclusivity). The first
measurement exposed a latent divergence in iteration 172's `equal?`: Ruby makes
every string literal a distinct frozen String while Crystal interns them, so
`test_eql_equal` (two literal-derived strings) answered true where Ruby says
false. Two broad guards were rejected (3 and 2 baselined PASSes lost); the
landed rule refuses identity only between two **literal-derived** strings
(`cr_str_literal_value`), leaving every other shape alone. Measured: the
17-program `eql?` list is **8 PASS / 0 DIFF / 1 REFUSED / 8 BUILDFAIL**; the 7
baselined-PASS `equal?` callers all still PASS; the manifest diff is 16 programs,
none a baselined PASS. Expected adopted-relative counts: **PASS 1,028**, DIFF 71,
BUILDFAIL 316, REFUSED 6,529.
Status (iteration 183): no source change; three M3 candidates measured and reverted. (1) `Hash(K, V)#[]=` through `sp_hash_store_any` fails inside the
helper's generic `else` arm (the receiver is a union whose concrete hash arm
cannot hold the pair) — Ruby widens that hash, so the fix is in the analyzer and
the call site cannot refuse it. (2) `Exception#message` as a String
(`sp_exc_message`) builds all 3 programs and they then DIFF for independent
reasons (`time.cr` crash, `Dir` error text, NaN/nil sort answers) — a
BUILDFAIL→DIFF conversion. (3) Block auto-splat for an unknown yield row made
`test_issue_2930` PASS but regressed **6 baselined-PASS** programs (the
array-family proxy row does not describe what those calls yield), even after
letting the table row win (`agree=104` restored, regressions stayed). Counts
unchanged: PASS 1,015 adopted (1,020 expected at HEAD), DIFF 71, BUILDFAIL 316,
REFUSED 6,537.
Status (iteration 182): full run `20261028-102250` adopted and re-baselined:
1,015 PASS, 0 regressions. PASS 1,015 / DIFF 71 / EXITDIFF 2 / BUILDFAIL 311 /
BUILDTIMEOUT 0 / REFUSED 6,540 over 7,939 programs; the corpus gate against the
1,012 baseline reports 0 regressions and the inventory classifies all 71 DIFFs.
9 baseline lines changed: 3 gained PASS (`hash_update_multi_arg`,
`issue_3081`, `sort_mixed_type_raises`) and 6 BUILDFAIL→REFUSED from iteration
175's named refusals; none lost. HEAD (`48b8274fd`) is five commits ahead; the
post-run changes are verified by their own subsets (`sort_by_array_key` +1, the
numbered backreferences +2, `SpStr#equal?` +2, one hash-store refusal), so the
next run should read **1,020 / 71 / 2 / 316 / 0 / 6,537**.
Status (iteration 181): typed-hash stores of a foreign kind now name their refusal.
Ruby widens a hash on a foreign key/value; the emitted `Hash(K, V)` cannot hold
the pair, so Crystal rejected the store. A narrow predicate now refuses the
shape at the Ruby line: only the four fully-typed kinds
(`Hash(String|Int, String|Int)`), only when the receiver is not pinned/boxed and
not a poly hash parameter, with String-ish key/value accepted for a String side.
Measured over the 320-program BUILDFAIL list: **8 PASS / 0 DIFF / 7 REFUSED /
305 BUILDFAIL** (one BUILDFAIL→REFUSED). The 87 baselined-PASS programs
containing an index store all still PASS; manifest diff exactly 1 program.
**The poly-parameter widening STATE named was NOT attempted**: the parameter is
emitted unannotated and Crystal infers it from call sites, so the fix is the
whole poly-boundary representation (box at every call site, unbox every use, and
a container arm for `sp_box_send`) — see the experiment note. Expected
adopted-relative counts: **PASS 1,020**, DIFF 71, BUILDFAIL 316, REFUSED 6,537.
Status (iteration 180): `SpStr#equal?` identity: +2 PASS, manifest moves wholesale.
`test_int_element_alias_not_string` and `test_string_alias_out_of_container`
failed with `undefined method 'equal?' for SpStr` — the `equal?` arm declines a
boxed receiver, so the call emitted natively. `SpStr` now carries Ruby's
identity predicate (`same?` for another `SpStr`, false otherwise); the wrapper
*is* the mutable String's identity, so it is exact. Both PASS. Measured over the
320-program BUILDFAIL list: **8 PASS / 0 DIFF / 6 REFUSED / 306 BUILDFAIL**.
`CR_RUNTIME` is in every program, so the manifest moves wholesale by
construction (1,399 hash lines, no status flips — the iteration-166 trade). A
conditionally emitted `class SpStr` reopen does **not** work: the arm never fires
for these receivers, so the native call is emitted. Three neighbouring fixes were
measured and deliberately left: String methods on a union receiver
(`sub`/`split`, 7 programs), multi-argument `push` on a boxed carrier (arity
fixed with a `tap` fold but the next error is the container widening), and
`sp_send_any` on a specialized parameter — all three need the
emitted-union/container-widening fact (BLOCKERS #22/#32), which is now the
dominant M3 blocker. Expected adopted-relative counts: **PASS 1,020**, DIFF 71,
BUILDFAIL 317, REFUSED 6,536.
Status (iteration 179): Ruby's numbered `\k<...>` backreferences translate: +2 PASS.
PCRE2 reads `\k<...>` as a *named* reference only, so Ruby's absolute
(`\k<1>`) and relative (`\k<-1>`) numeric forms failed Crystal's regex
compiler. The literal rewriter now emits `\1` and `\g{-1}` respectively and
leaves `\k<name>` untouched (it already translated `\h`/`\H`).
`test_regexp_backref_ignorecase` and `test_regexp_named_backref` PASS. Measured
over the 320-program BUILDFAIL list: **6 PASS / 0 DIFF / 6 REFUSED / 308
BUILDFAIL**. No baselined-PASS program contains `\k<`, so the rewrite cannot
regress one; manifest diff exactly 2 programs. Expected adopted-relative counts:
**PASS 1,018**, DIFF 71, BUILDFAIL 317, REFUSED 6,536.
Status (iteration 178): `sort_by` lowered to Ruby's stable Schwartzian: +1 PASS.
Crystal's native `sort_by` compares keys with `<=>`, which a union key type has
no definition for (the failure lands in Crystal's `number.cr`). `sort_by` with a
block over an array receiver now emits `sp_sort_by_any(recv) { |e| key }` — a
conditionally appended lowering that maps each element to `{key, index, element}`
(key block once per element in input order), sorts with `sp_cmp_any` on the key
and the index as the stability tiebreak, then takes the elements. `sp_cmp_any`
gained an **Array arm** (element-wise, stop at the first difference: Ruby's
`Array#<=>`, the multi-key idiom). The trigger is every array receiver, not just
`poly_array`, because `sort_by { |s| [s.length, s] }` on an `Array(String)`
carries the union in the *key*. `test_sort_by_array_key` PASSes;
`test_array_sort_by_schwartzian` now stops at the boxed-container boundary
(`p(ident(Array(SpValue).new))`) instead of inside Crystal's stdlib. Measured
over the 320-program BUILDFAIL list: **4 PASS / 0 DIFF / 6 REFUSED / 310
BUILDFAIL**. The four baselined-PASS programs whose emission changed
(`amp_sym_in_string_literals`, `enum_window_of_window`, `sort_by_with_index`,
`str_array_sort_by`) were re-run and all still PASS; the one baseline DIFF in the
diff (`dir_handle_objects`) is still DIFF. Manifest diff 13 programs. Expected
adopted-relative counts: **PASS 1,016**, DIFF 71, BUILDFAIL 317, REFUSED 6,536.
Status (iteration 177): `<=>` across non-comparable scalar kinds folds to Ruby's nil: +1 PASS.
Ruby's `<=>` never raises and never fails to compile; for two scalar kinds that
cannot be compared (`:abc <=> "abc"`, `1 <=> "x"`), it answers nil, so the
emitter now folds the pair to the literal `nil` when both kinds are known and
scalar and not in a comparable pair (two numerics / the same scalar kind / two
arrays keep the native call). The first version folded every non-comparable pair
and turned 2 BUILDFAIL programs into DIFF — `test_object_spaceship_default`
(Ruby's `Object#<=>` is 0 for the same object) and `test_class_spaceship`
(`Module#<=>` is ancestry order) — so object and class kinds keep the native
call. `test_issue_3081` PASSes. Measured over the 320-program BUILDFAIL list:
**3 PASS / 0 DIFF / 6 REFUSED / 311 BUILDFAIL**. No baselined-PASS program
contains `<=>` at all, so the fold cannot regress one. Manifest diff exactly 1
program. Expected adopted-relative counts: **PASS 1,015**, DIFF 71,
BUILDFAIL 317, REFUSED 6,536.
Status (iteration 176): sorting a poly array now uses Ruby's comparator: +1 PASS.
`[1, "x", 2].sort` emits `sort { |a, b| sp_cmp_any(a, b) }` (conditionally
emitted helper: String/Symbol/numeric arms, `ArgumentError` naming both classes
for an incomparable pair), and a **discarded** `min`/`max` routes the same way
(a *used* one keeps its old emission). Two narrower forms were measured and
reverted: unconditional nilable min/max broke 2 baselined-PASS programs at their
use sites, and a non-nilable sort-then-first turned 4 PASS programs into DIFF on
the empty answer. `test_sort_mixed_type_raises` PASSes. Measured over the
320-program BUILDFAIL list: **2 PASS / 0 DIFF / 6 REFUSED / 312 BUILDFAIL**. The
affected PASS set was checked program by program (the 4 programs the earlier
variants touched all still PASS; `test_dir_handle_objects` stays DIFF). Manifest
diff exactly 5 programs. Expected adopted-relative counts: **PASS 1,014**,
DIFF 71, BUILDFAIL 317, REFUSED 6,536. The cluster's other program,
`test_array_sort_by_schwartzian`, fails in its own `<=>(other)` where `other` is
a widened union — a different rung.
Status (iteration 175): M3 tail — 2 named refusals, hidden DIFF removed.
The build-failure survey on the adopted run shows 320 BUILDFAILs, **273
singletons** (largest cluster 3), so M3 is a per-family tail. Two untranslatable
shapes are now refused by name: a **blockless `map` on a concrete Array** (Ruby
answers a lazy Enumerator; the backend's Enumerator is eager, and Crystal's
`Array#map` needs a block) — 2 programs — and **Ruby's raw binary IO**
(`sysread`/`syswrite`/`sysseek` and their outbuf protocol) — 1 program.
Re-running the 320-program list at HEAD also caught a **hidden BUILDFAIL→DIFF**
the adopted baseline cannot see: iteration 173's `Array.new(n)` →
`Array(Nil).new(n)` arm made `test_bundle_poly_b1` build, and its
`Array.new(3) == [nil,nil,nil]` compares `Array(Nil)` against the boxed RHS and
answers false where Ruby answers true; the arm produced no PASS anywhere, so it
is **reverted**. Measured over the 320: **1 PASS (`test_hash_update_multi_arg`,
the iteration-173 `Hash#update` fold, now verified), 0 DIFF, 6 REFUSED, 313
BUILDFAIL**. Manifest diff exactly 4 programs; emitted 1,402 → 1,399. The next
full run should read **1,013 / 71 / 2 / 317 / 0 / 6,536**.
Status (iteration 174): full corpus run adopted; M1 closed at 1,012 PASS.
Run `20261028-083539` (loop-owned, at `665198b27`; iteration 173's cluster
commit lands after it) reports **PASS 1,012 / DIFF 71 / EXITDIFF 2 /
BUILDFAIL 320 / BUILDTIMEOUT 0 / REFUSED 6,534** over 7,939 programs;
`crystal_corpus_gate.sh` against the previous 969 baseline: **0 regressions**,
`crystal_diff_inventory.sh`: 71 DIFFs classified. 43 programs gained, 0 lost.
`test/crystal_corpus_baseline.txt` re-baselined to that run (62 lines changed:
43 PASS, 19 BUILDFAIL→other; the four former BUILDTIMEOUTs are PASS). HEAD is
one commit ahead: the cluster arm makes `test_hash_update_multi_arg` PASS and
turns `test_array_new_copy` / `test_array_fill_string_alias` /
`test_array_fill_widen` into named refusals, so the next run should report
**1,013 / 71 / 2 / 317 / 0 / 6,536**.
Status (iteration 173): container-method cluster, +1 PASS, 2 BUILDFAIL→REFUSED.
Iteration 172's `equal?` rung exposed 14 BUILDFAILs; this iteration translated
what the emitter can spell and refused the rest by name. `Hash#update` with
several hash arguments now folds `merge!(a).merge!(b)` (Ruby 3.x takes many
hashes, `merge!` answers self) — `test_hash_update_multi_arg` PASS. `Array.new`
gained two arms: `Array.new(array)` → `array.dup` (a shallow copy with new
identity) and `Array.new(n)` with only a size → `Array(Nil).new(n)` when the
analyzer leaves no concrete array kind. Refused by name:
`Array#fill(value)` with a value of a different element kind (Ruby widens the
array; a typed Crystal Array cannot hold it) and `Array.new(arg)` whose argument
kind is unknown (copy vs size spellings differ). Measured over the 14:
**1 PASS / 2 REFUSED / 11 BUILDFAIL**. No baselined-PASS program mentions
`.fill(`, `.update(` or `Array.new(` (grep over the baseline keys), so no PASS
can regress from these arms. Manifest diff 7 programs (1 PASS, 3 hash→refused,
3 BUILDFAIL text changes); emitted 1,405 → 1,402. Expected adopted-relative
counts: **PASS 1006**, DIFF 71, BUILDFAIL 320, REFUSED 6,535. The 11 remaining
BUILDFAILs are the long tail listed in the experiment note; the two cheapest
are `File#sysread` and blockless `map` (both want a named refusal).
Status (iteration 172): `equal?` landed, +6 PASS, 0 DIFF.
`equal?` was in the blanket "Crystal's Object has no such method" refusal list;
it now emits a conditionally appended `sp_ident(a, b)` (`same?` for references,
class+value for immediates, so `1.equal?(1.0)` is false and `1.equal?("a")` does
not raise). Measured over the 23 sole-obstacle programs: **6 PASS / 14 BUILDFAIL
/ 3 REFUSED, 0 DIFF**. The arm keeps a receiver-type guard (concrete only, not
poly/unknown, neither side a boxed `SpValue`): without it `test_box_random_argf`
becomes a DIFF at `p w.map { |x| x.class }` (`Random::PCG32` vs `Random`), and
widening the `.class` gate to poly receivers then exposed `ARGF` rendering — a
separate item, reverted. The 14 BUILDFAILs are a **cluster of container-method
seams** the refusal had hidden (`Array#fill`, `Array(T).new(array)`, `<<` on a
typed array, `combinations`, blockless `map`, `#exception`, `Hash#update` without
a block, `File#sysread`, `.size` on a union, `unshift`, `equal?` on a union, read
before assignment) — the next rung. Manifest diff exactly 20 programs (6 PASS +
14 BUILDFAIL); emitted 1,385 → 1,405. Expected adopted-relative counts:
**PASS 1005**, DIFF 71, BUILDFAIL 321, REFUSED 6,534. NOTE the M3 count rises by
14 by design (REFUSED programs now name their real seam); M1 is primary.
Status (iteration 171): catch/throw landed, +5 PASS, 0 DIFF.
A conditionally emitted `SpThrow < Exception` carries the boxed tag and value;
`catch(:tag) { body }` emits `sp_catch(sp_box(:tag)) do ... end` (block value, or
the thrown value on a tag match, re-raise otherwise) and `throw :tag, v` emits
`raise SpThrow.new(...)`. Two narrowings keep it honest: a user method named
`catch`/`throw` wins, and a `throw` with no lexically enclosing `catch` stays
REFUSED (Ruby's `UncaughtThrowError` equality surface is not modelled — the
unprotected form measured as a DIFF in `test_issue_3098`). Measured over all 44
corpus programs mentioning either name: **5 PASS / 2 BUILDFAIL / 37 REFUSED, 0
DIFF** (`catch_depth_bounded`, `catch_throw_through_loop`, `nested_catch`,
`range_each_no_block_param`, `throw_method_block_value`). Manifest diff exactly
7 programs (the 5 PASS + `catch_throw_string_value` and `else_runs_ensure`);
emitted 1,378 → 1,385. Expected adopted-relative counts: **PASS 999**, DIFF 71,
BUILDFAIL 307, REFUSED 6,554. Remaining seams: `sum` on a boxed catch value,
and `return` inside `ensure` (Crystal forbids it).
Status (iteration 170): no source change; container-poly ivar declaration
measured and reverted (reference identity).
Iteration 170 measured the container-poly ivar half of that family (23 of the 30
programs are `poly_array` 15 / `int_array_array` 3 / `sym|str_poly_hash` 4).
Declaring the boxed spelling (`Array(SpValue)`, `Hash(K, SpValue)`) answers
**2 PASS / 2 DIFF / 19 BUILDFAIL** ungated, and **0 PASS / 1 DIFF / 9 BUILDFAIL**
when gated to literal writes (the gate excludes the two PASSes). The DIFFs are
reference identity — `@log = log` then `@log << x` must stay visible through
`log`, so an element-wise copy is unsound. Reverted; the rung needs
container-wide widening (locals, parameters and their call-site types).
Status (iteration 169): no source change; poly-ivar read-safety table
disproved (forced-safe ceiling 5 PASS / 5 DIFF / 30 BUILDFAIL).
Iteration 169 measured the boxed-ivar frontier (BLOCKERS #27's "per-operator
read-safety table"). Instrumenting `cr_ivar_reads_safe` showed the 70
single-reason poly-ivar programs split **40 scalar-poly** / **30 container-poly**
(`ty=22/23/29`, which need the declaration pin, not this predicate), and that no
binary operator is among the blockers (writers 11, `[]=` 7, `<<` 2, then a
one-each method tail). A forced-safe ceiling (`SPINEL_CRYSTAL_IVAR_FORCE`)
answers **5 PASS / 5 DIFF / 30 BUILDFAIL** for the 40 — so no read-safety
predicate can pay. Reverted; the unblock is the `SpValue` method surface plus
the boxed-container ivar declaration. See the experiment note.
Status (iteration 168): no source change; exception-class names measured,
not a rung.
Iteration 168 tested the exception-class frontier (1,412 programs name an
unmapped class; **166 are sole-obstacle**) by patching the prelude with Ruby's
24 missing exception classes + `Math::DomainError` and mapping the names to
themselves: **2 PASS / 20 DIFF / 100 BUILDFAIL / 43 REFUSED / 1 HANG**. Every
one of the 251 class mentions in those sources is in a `rescue` clause — there
is no raise-only subset — so the class exists to *catch* an operation error and
Crystal still raises Crystal's own class at that site. Reverted; the refusal
stands. Unblock = raise-site fidelity (nil receiver/foreign operand/overflow
raise the Ruby class) + conditional, non-shadowing emission (8 BUILDFAILs were
`superclass mismatch for class NoMethodError`, a user class of the same name).
Status (iteration 167): no source change; self.class rewrite measured, unsound.
Iteration 167 tested the `self.class` family (21 sole-obstacle programs) as a
static rewrite to the lexical class. It fired for 7 programs and produced
**0 PASS / 5 DIFF / 2 BUILDFAIL**, exposing that the premise is wrong: the
emitter DOES emit `class Child < Base` for simple shapes, so `self.class` is
dynamic (`bundle_classd_36` printed `BASE` where CRuby prints `CHILD`), and the
qualified class spelling inside a module is double-prefixed. Reverted;
`self.class` needs a real class-object model. See the experiment note.

Status (previous step): **the pack chain landed: +6 PASS, 1 recorded
REFUSED→BUILDFAIL.**
`Array#pack`/`String#unpack1` translate a literal format over pack `C n U m0` /
unpack `C` (uncovered directives are refused by name, which also closes a silent
`.pack` emit on a poly-array receiver); `sp_ruby_class_name` maps Crystal's
file/IO exception classes to Ruby's (`File::NotFoundError` → `Errno::ENOENT`),
which is an always-emitted helper, so the manifest moves wholesale by
construction and the 30 baselined-PASS programs mentioning `File`/`Dir`/`IO` were
re-run. Expected adopted-relative counts: PASS 994, DIFF 71, BUILDFAIL 305,
REFUSED 6,563. Run the gate as `JOBS=12` (see the tooling paragraph below).

Status (previous step): **`s[i..]` answers CRuby's nil (no PASS change).**
`sp_str_tail` (char-indexed, `String?`) serves a nil-tolerant endless-Range
String read; a nil-intolerant read keeps its type with `.not_nil!`. Manifest
diff exactly one baselined-DIFF program whose first line now agrees.
**Tooling: the difference ledger is FLAKY above ~12 jobs on this 24-core box**
(`--jobs 24` → agree=58/11 with bogus "does not compile"; `--jobs 12`/`8` →
agree=104). The gate is unchanged; run it as `JOBS=12 bash
scripts/crystal_agent_gate.sh`. Iteration 164's failure was this flake, not the
change below. Iteration 164 prototyped Ruby's nil-answering `s[i..]` (Crystal's
open-Range read raises IndexError where Ruby answers nil past the end):
`sp_str_tail` answered CRuby exactly on `s[9..]`→nil, `s[5..]`→"", `s[-3..]`
and a multibyte string, with a 1-program manifest diff. It was gated at
nil-tolerant reads only, but `scripts/crystal_difference_test.sh` reported
`agree=11` (from 104) with `string_at_out_of_bounds` failing to compile, so the
change was reverted. NOTE: the same ledger run FAILED again after the revert, on
the tree that was green 20 minutes earlier (the fast gate and the manifest check
pass, and an unrelated `> /tmp/opencode/led.log` redirect also failed), so the
ledger's failure looks environmental, not caused by the reverted change; it
needs a re-run before the next step is trusted. See BLOCKERS.md.
`String#strip`/`#lstrip`/`#rstrip` now trim Ruby's byte set
`"\0\t\n\v\f\r "` (Crystal's `strip` drops only whitespace, so a NUL
survived). Manifest diff exactly 3 programs, all baselined PASS, all preserved;
0 regressions, 0 gains on its own (`test_strip_nul` still needs `pack`, which is
parked behind four more seams). Iteration 162 implemented a working
`Array#pack`/`String#unpack1` port (pack `C n U m0 E`, unpack `C Q< B H`,
literal formats only; every answer verified against CRuby) and measured it on
the 9 programs it unblocks: **4 PASS but 4 DIFF + 1 BUILDFAIL**, each the
program's NEXT seam (embedded-NUL `split`, endless-range String index,
`to_s(16)` on a boxed integer, the `Errno::ENOENT` class name, `e.message`).
A REFUSED→DIFF cannot be inventoried before a full corpus run, so the port was
reverted and recorded in BLOCKERS.md; the four latent seams are now the
cheapest measured rungs.
`sp_shovel_boxed` (conditionally emitted — NOT a `crystal_runtime.h` edit, so
the manifest moves 39 programs, not 1,371) appends IN PLACE for an `SpStr` read
back out of a boxed container and delegates to the old `sp_scalar_send` String
arm otherwise; an `SpStr` receiver overload was needed too. `Array#insert` on a
boxed carrier is re-landed with the container-element/string guard.
Expected adopted-relative counts: PASS 988, DIFF 71, BUILDFAIL 304, REFUSED
6,570 (subset-measured; the next loop-owned full corpus run re-baselines).

**Loop infrastructure (2026-10-27):** the driver now starts a fresh
`ses_crystalizerloop_<timestamp>` session for each run; the old
`ses_crystalizerloop` is context-poisoned (the provider blocks after large tool
outputs). `LOOP_SESSION` still pins a session when resuming. Keep tool output
small — targeted reads, never a whole-file dump.

## Before iteration 1

The checkpoint commit was gated green (`GATE: green`): build, refusal gate,
emission manifest (7,939 programs / 1,346 emitted), and DIFF inventory (98 DIFFs
classified).

Five bootstrap turns failed before doing any work. Two were the agent model pin
being absent; the next three exposed a second problem: **a session stores its
own selected model**, and `ses_crystalizerloop` had been created with the
workspace default `iceman-contributor-free` (free, trains on request data, which
the workspace privacy policy rejects). Selecting the pinned agent does not
change a session's model, so the pin was ignored. Fixes:

- `.opencode/agents/crystalizer.md` pins
  `model: opencode-go/deepseek-v4.1-flash#high` (paid, non-training; probed OK);
- the driver resolves that pin from the agent file and passes `--model` on
  **every** turn (`LOOP_MODEL` still wins);
- the poisoned `ses_crystalizerloop` session was deleted, so the next turn
  creates a fresh session;
- `scripts/agent_loop.sh --dry-run` prints the resolved agent/model/session
  before any turn is spent;
- the driver exits 5 after 3 consecutive failed turns.

The tree must be clean before starting:

```sh
bash scripts/agent_loop.sh --dry-run
LOOP_MAX_ITERS=40 bash scripts/agent_loop.sh
```


## Baseline (committed state; re-baselined 2026-10-26, iteration 47)

```
PASS 918   DIFF 72 (0 fixable, 53 structural, 19 environmental)
BUILDFAIL 344   EXITDIFF 2   REFUSED 6603   (7,939 programs)
```

Adopted from `.agent-loop/corpus/20261027-072819` (driver run after iteration 40;
`corpus-gate: PASS (915 PASS baselined, 0 regressions)`). Previous baselines: 850
(checkpoint), 857, 860, 864, 867, 869, 874, 875, 879, 887, 892, 902, 905, 910,
915.

## Frontier queue (M3)

Rebuild the survey with:

```sh
bash scripts/crystal_buildfail_survey.sh .agent-loop/corpus/20261025-222042 2
```

The 389 BUILDFAILs' first errors: 140 `undefined method`, 116 expected-argument
type, 36 nil receiver, 78 other, 10 arity, 9 merge/cast. The largest individual
cluster is 4 and 306 are singletons, so the unit of work is a **rung** that
moves a family, not a single test:

1. ~~**Block-call receiver before a postfix** (3)~~ — **disproved at iteration
   42**: parenthesizing parses, but `test_issue_3235` then DIFFs (`-0.0` vs
   `0.0` for `(-0.0001).round(2)`) and `test_string_range_walk_upto` HANGs on
   `"a".."zzz"`. Keep the deliberate BUILDFAIL; only revisit with the round-sign
   fix and the long String-range walk together.
2. ~~**`to_h` helper type expression** (3)~~ — **done at iteration 42**
   (validating `sp_to_h`; +5 PASS including a REFUSED→PASS bonus).
3. **Real masgn vs block-parameter underfill** (2): the broad underfill path
   regressed 22 PASSes on synthetic block-parameter `MultiWriteNode`s; add the
   parent/role test and re-run that 40-program subset.
   `test_destructure_splat_underflow`, `test_massign_underfill_nil`.
4. **Singletons from malformed emission**: `test_class_named_like_native_class`
   (`class _Foo__Mutex`) and `test_gc_roots_beyond_array` (unbalanced `end`).
5. **P22 poly/nil boundary** — the umbrella for most `type:argument` and
   `nil receiver` errors; see `BLOCKERS.md` and the open questions below.
6. **Nil-extension gradient**: `test_array_gap_is_nil` (p/compact only) is the
   cheapest rung, then `test_zip_block_nil_elem`; arithmetic cases stay parked.
7. ~~**One-class hash value reads** (2)~~ — **done at iteration 83**: a local
   whose write emits a boxed hash element and a block binding over a pinned hash
   whose value parameter is a concrete class are unboxed (`sp_unbox_as`);
   `test_hash_one_class_values` PASS. The `_bounds` sibling stays BUILDFAIL
   (boxed values need dispatch), not this rung.
8. ~~**File class surface** (1 program, 5 seams)~~ — **done at iteration 84**:
   `File.join` (Ruby separator rule + Array flatten), `File.zero?`/`empty?`,
   `File.basename(p, ".*")`, `File.exists?`/`Dir.exists?` (NoMethodError in Ruby
   4.0) and `File::ALT_SEPARATOR` (nil). `test_file_path_predicates` PASS.
9. **`expecting token ')'` cluster** (3) — **re-measured at iteration 84**: still
   a trap; parenthesizing the index receiver newly builds `test_issue_3235`
   (wrong Float#round) and `test_string_range_walk_upto` (HANG). Needs the
   decimal-round port first. Keep the deliberate BUILDFAIL.
10. **`sum` family** (`zero for X.class`, 5) — **closed at iterations 85–86**
    except one: `sp_hash_sum` (+1 PASS, 1 REFUSED) and the boxed fold
    (`sp_add_any(SpValue, SpValue)`, +3 PASS: `test_sum_empty_block_body`,
    `test_sum_non_numeric_raises`, `test_empty_array_const`).
    `test_boxed_float_array_empty_sum` stays BUILDFAIL: a union receiver needs
    the emitted-union dispatch rung.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261028-163146` is adopted (PASS 1,042, 0 regressions, 71 DIFFs
classified) and it is at HEAD, so the baseline is exact.
## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

## Frontier queue v3 (rebuilt at iteration 159)

The sole-obstacle method histogram now reads `method` 36, `Rational` 29,
`proc` 27, `class` 21, `Complex` 15, `pack` 9, `instance_exec` 10, `catch` 8,
`chunk` 6, `lazy` 5. `Integer` (16 sole) and the whole `String#to_i` table are
closed. The parked representation rungs are unchanged (Proc/lambda, Method
objects, class objects, Rational/Complex, Regexp-as-class, poly dispatch, nilable
ivars, boxed array/hash stores, mutable strings, Enumerator).

## Next item

1. **The next loop-owned full corpus run** — it will verify and re-baseline
   994 / 71 / 305 / 6,563 (969 + 16 + 2 + 1 + 6) and show what the pack work
   left behind. Do not re-baseline from a subset.
2. ~~**Boxed-ivar per-operator read-safety table**~~ — **measured and disproved at
   iteration 169**. The 70 single-reason poly-ivar programs are 40 scalar-poly /
   30 container-poly; the scalar blockers are writers (11), `[]=` (7), `<<` (2)
   and a one-each method tail, never an operator. Forcing the predicate safe
   answers 5 PASS / 5 DIFF / 30 BUILDFAIL, so no table can land. See BLOCKERS #27
   and the experiment note.
3. ~~**Boxed-container ivar declaration**~~ — **measured and reverted at
   iteration 170**. The 23 container-poly programs answer 2 PASS / 2 DIFF /
   19 BUILDFAIL with an ivar-only boxed declaration, and 0 PASS / 1 DIFF /
   9 BUILDFAIL when gated to literal writes. The DIFFs are reference identity
   (`@log = log` then `@log << x` must be visible through `log`), so the rung
   needs container-wide widening of locals, parameters and call-site types.
   See BLOCKERS #32 and the experiment note.
5. ~~**`equal?`**~~ — **landed at iteration 172**: +6 PASS, 0 DIFF, 14
   REFUSED→BUILDFAIL via `sp_ident` (identity). Follow-up: the 14 BUILDFAILs are
   a container-method cluster (`Array#fill` with an SpStr start, `Array(T).new`
   given an Array, `<<` on a typed array with a boxed element, `combinations`,
   blockless `map`, `RuntimeError#exception`, `Hash#update` without a block,
   `File#sysread`, `.size` on a union, `unshift` with a converted element,
   `equal?` on a union receiver, read-before-assignment) — see next item.
6. **The container-method cluster** — **worked at iteration 173**: +1 PASS
   (`Hash#update` multi-arg / `Array.new(array)` / `Array.new(n)` arms) and 2
   BUILDFAIL→REFUSED (`Array#fill` with a foreign-kind value, `Array.new` with an
   unknown-kind argument). The 11 remaining BUILDFAILs, cheapest first:
   `File#sysread` and blockless `map` on an array (both want a named refusal —
   Ruby returns an Enumerator), then `unshift` with a converted element,
   `RuntimeError#exception`, `read before assignment to local`, `.size` on
   `Int64 | SpStr | String`, `combinations` on a union, and `equal?` on
   `Int64 | Random::PCG32` / `SpStr` (needs the emitted-union fact; a
   receiver-side SpStr guard was measured at -2 PASS).
7. **`.class` inside a block over a mixed container** (`p w.map { |x| x.class }`
   renders Crystal's `Random::PCG32`; routing through `sp_class_of` fixed that
   but exposed Crystal's `IO::ARGF` rendering, so it needs the ARGF render seam
   too). One program today (`test_box_random_argf`), 1-2 with the ARGF fix.
8. **`return` inside `ensure`** (`test_else_runs_ensure`, and any program whose
   first obstacle hides it) — Crystal rejects `return` in an `ensure` block
   ("can't return from ensure") while Ruby returns from the method, discarding
   the pending return/exception. The Crystal form is to assign the value to a
   slot and return it after the begin/ensure, so the unwinding still happens
   first.
9. **Mixed-literal widening to the boxed carrier** — `arr = [1, "two"]` emits
   `Array(Int64 | String)`, so a foreign store has no overload
   (`test_polyarray_insert_delete_at` is the canary). Note iteration 170's
   measurement: the ivar half of this family is sound only if the *source*
   container widens too.
10. ~~**Exception-class names**~~ — **measured and reverted at iteration 168**:
   166 sole-obstacle programs, +2 PASS but 20 DIFF and 100 BUILDFAIL. The
   classes exist only to catch operation errors (every mention is in a `rescue`
   clause), so the unblock is raise-site fidelity plus non-shadowing emission,
   not a name table. Note the backend already conditionally emits `TypeError`,
   `NoMethodError`, `NameError`, `RangeError`, `FloatDomainError` for its own
   raise sites — extend that set, not a blanket prelude.
11. **`e.message` on a rescue variable** (`bundle_file_a`, and the two parked
   programs from iteration 119) — parked because the assert makes three
   BUILDFAILs build and then DIFF.
12. **The refusal frontier is value-model work**: `Rational` 30 / `proc` 30 /
   `<<` on an immutable String 38 / `class` 21 / `Complex` 15 / `lambda` 10
   sole-obstacle programs each need a new representation (Method/Class objects,
   Proc, Rational/Complex, mutable strings, poly dispatch), plus the
   nilable-ivar ternary (159). Pick the one with a measurable single-program
   canary and prototype the VALUE MODEL in `/tmp` before touching the emitter.
13. Otherwise the next loop-owned full corpus run re-baselines 988 / 71 / 304 /
   6,570, and its survey decides the following rung.


## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

Adopt the driver's next full corpus run: the runtime edit moved every emitted
hash, so the manifest/ledger need a full run (966 → 972 PASS expected, M3 313 →
312). After that, re-run the survey — the boxed dispatch that just landed should
have absorbed the `undefined method 'name'/'|'` follow-ups, so the residual
clusters need a fresh look.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item — blocked

The dispatch rung is measured (+5 PASS, 0 PASS regressions) and blocked on a
boxed `String` append: `<<` on a boxed plain String has no `SpBox` arm, and the
targeted refusal costs a PASS. Its unblock is the mutable-string rung (track a
mutable String as SpStr through `dup`/`+`), recorded in BLOCKERS.md.

Everything else on the frontier needs one of the parked representation rungs
(union element reads, boxed-hash merge/store, nilable receivers, a real
Enumerator). No turn-sized item remains, and the driver's corpus runner still
cannot run (its process holds the pre-fix function), so M1/M3 cannot be
re-baselined from here.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The remaining boxed-ivar follow-ups (11) all need poly dispatch on a getter's
result — the parked `CR_POLY_DISPATCH` rung — not another read-safety predicate
(measured). Otherwise re-run the survey for a template-shaped cluster, and run the
driver's corpus cycle when it restarts (the runner race is fixed) to verify and
re-baseline 966 / 313 / 6,588.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The 12 REFUSED→BUILDFAIL follow-ups are the next task: a per-program unsafe-shape
scan (operand of a non-`+` binop, concrete method call on the boxed value, an
`initialize` that does not assign the boxed ivar) with
`test_array_new_poly_size`/`test_unset_ivar_param_boxes_nil` as canaries, so the
12 return to REFUSED with the 13 PASSes intact. Then run the driver's corpus
cycle (the runner race is fixed; expect a `--full` seed) and adopt it to
re-baseline 965 / 314 / 6,606.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The driver can produce a corpus run again. The next corpus cycle seeds `--full`
(no archive has `meta.tsv`), so adopt that run, add the two inventory rows
(`case_when_value_constant`, `str_array_include_nil_arg`) and land the ready
boxed-ivar relaxation (+13 PASS, 0 regressions). Then narrow its 12
REFUSED→BUILDFAIL cases with a per-program read-safety predicate.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item — the ready rung is blocked on a full corpus run

The boxed-ivar relaxation is measured and gated (+13 PASS, 0 regressions) but
cannot land because its two new DIFFs need inventory rows, which the inventory
check only accepts for programs that are DIFF in the ADOPTED baseline. So the
first thing the next iteration should do is look for a fresh full run
(`.agent-loop/corpus/*/results.txt` with a corpus-gate); if the driver still
cannot produce one ("outdir is not empty"), the loop is blocked on its tooling
and should say so rather than scoring the rung as landed.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The boxed-ivar rung is the largest lever (756 refusals) and is now measured:
implement the per-operator read-safety table, re-run the 25-program manifest
sweep, and require zero PASS regressions (canaries `test_array_new_poly_size`,
`test_unset_ivar_param_boxes_nil`). See BLOCKERS.md. The driver's full corpus run
is still needed to verify and re-baseline 952 / 302 / 6,612.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The refusal census says the remaining weight is not a template fix: 756
poly/unknown ivars (boxed-value model), 381 keyword/rest parameters (a language
feature), 261 poly-receiver calls (union dispatch). Each needs a designed
representation rung with its regression set measured first — see the parked
entries in `BLOCKERS.md`. Nearer-term, the `e.message` decision is parked and the
driver still owes a full corpus run to verify and re-baseline 952 / 302 / 6,612.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The Range surface is now covered end to end (size, take, first/last, min/max,
count, one-sided queries, bsearch for Integer and Float ranges). Remaining
BUILDFAILs are the parked value-model families plus the `e.message` decision
(BLOCKERS.md). Re-run the survey for the next template-shaped cluster; the
driver's full corpus run is still needed to verify and re-baseline
952 / 302 / 6,612.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The `e.message` assert is parked on the M2 decision (BLOCKERS.md). Remaining
BUILDFAILs are the bsearch-over-one-sided-ranges pair (`test_range_bsearch_beginless_endless`
and `_int32`) — a real algorithm port of CRuby's `range_bsearch` with Int64
bounds, which the 12 expected lines pin exactly — and the parked value-model
work. The driver's full corpus run is still needed to verify and re-baseline
950 / 304 / 6,612.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item — frontier status: BLOCKED on the value model

Every remaining cluster in the survey is value-model work, and each attempt has
a measured reason:

- **Union/poly receivers and element reads** (`a = cond ? [1] : "s"; a.each`,
  `x = [s, 0][0]; x.values_at(1.5)`, the parked `sub`/`split` cluster): need
  union dispatch or boxed values; the blanket forms regressed PASSes
  (iterations 8, 69, 81).
- **Boxed-hash merge/store widening** (`Hash(…) can't be merged`, `Hash#[]=`
  stores): needs the first-store ivar wedge / `Hash(SpValue, SpValue)`
  (BLOCKERS.md).
- **Nilable parameter/ivar receivers** (`(Block | Nil)#x`): the analyzer
  reports poly, so the read has no concrete type to assert.
- **A real Enumerator object** (blockless `map`/`select`/`each_pair`): a runtime
  class plus replay semantics; the `SpEnum` prototype needed union dispatch to
  finish (`test_poly_blockless_map_enum`).
- **`slice` → `[]`**: parked in BLOCKERS.md with the const-array Range-rule
  unblock.
- **Struct#values_at / Struct#[] with Float**: blocked on union receivers and
  poly ivars (iteration 116).

**Iteration 117 measurement:** the `Nil`-receiver family
(`test_bundle_classd_50`) was probed again — a bare `nil` write does not register
the `nilable_locals` pin because the top-level statement path does not run the
registration site, and the later write's analyzer type is poly (excluded by
design). Wiring the top-level path is the next concrete attempt, with the
manifest as the blast-radius check (see
`experiments/2026-10-27-nilable-local-nil-write.md`).

No turn-sized item remains that does not require a representation change. The
next steps are: (a) a deliberate prototype of union dispatch on a small PASS
subset with the regression set measured first, or (b) the driver's full corpus
run to verify and re-baseline 947 / 307 / 6,612 and then a fresh survey.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The MatchData surface is nearly closed: `named_captures`/`names`/symbol reads
work; the remaining MatchData refusals (`deconstruct_keys`, pattern matching)
are out of subset by design. Do not retry `slice` without the BLOCKERS unblock.
Otherwise re-run the survey and prefer (a) an exact-semantics helper or (b) a
named refusal. The driver's full corpus run is the point to verify and
re-baseline 947 / 307 / 6,612.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

`slice` is parked; do not retry it without the const-array Range rule (see
BLOCKERS.md). The named-capture SYMBOL gap is a clean, small seam on its own:
`md[:name]` must emit the String name for Crystal's `MatchData#[]`
(Int/Range/String only). Check whether any program reaches it without `slice`;
otherwise take the next survey cluster and prefer (a) an exact-semantics helper
or (b) a named refusal over the parked representation rungs. The driver's full
corpus run is the point to verify and re-baseline 946 / 307 / 6,613.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

Extend the constant-array out-of-range rule in `cr_emit_index_call`
(`cr_const_array_len` + `cr_index_upper_bound`) to a Range index whose start is
at or past the length, emitting `[]?`; then land the `slice` → `[]` mapping and
require zero new DIFFs and zero REFUSED→BUILDFAIL across the 22 slice programs.
That is the measured, concrete next step. Otherwise the rest is the parked
representation work. The driver's full corpus run is the point to verify and
re-baseline 946 / 307 / 6,613.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

`slice` remains the nearest known win: add `slice` to the nil-tolerance name set
(the list containing `[]`, `at`, `first`, `min`, `max`, `gets`, `nil?`,
`inspect`, `to_s`), then land the `slice` → `[]` mapping and require zero new
DIFFs across the 22 slice programs. Otherwise re-run the survey; the rest is the
parked representation work. The driver's full corpus run is the point to verify
and re-baseline 946 / 307 / 6,613.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

Add `slice` to the nil-tolerance name set (the list containing `[]`, `at`,
`first`, `min`, `max`, `gets`, `nil?`, `inspect`, `to_s`), then land the
`slice` → `[]` mapping and require zero new DIFFs across the 22 slice programs.
That is a concrete, measured next step. Otherwise the frontier is the parked
representation work. The driver's full corpus run is the point to verify and
re-baseline 944 / 309 / 6,613.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

`slice` is the nearest win: make the index arm's nilable decision fire for a
`slice` call (the same `g->nil_ok`/`nilable` logic `a[4..]` already uses), then
re-run the 22 slice programs and require zero new DIFFs before landing. Beyond
that the frontier is the same parked representation work. The driver's full
corpus run is the point to verify and re-baseline 944 / 309 / 6,613.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The Array index/coercion surface is now broad (values_at, fill, take, sum,
map!); the same treatment fits `Array#insert`/`slice` if a program needs them.
Otherwise re-run the survey and prefer (a) a helper with exact Ruby semantics or
(b) a named refusal over the parked representation rungs. The driver's full
corpus run is the point to verify and re-baseline 944 / 309 / 6,613.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The naming/refusal seams around the stdlib class table are settled. What is
left is dominated by representation work (poly element reads, boxed-hash
merge/store, nilable hash/array ivars, a real Enumerator object); each needs a
measured prototype before it can land, and the last three attempts at them
(`poly_recv_hash_dup`, the union `sub`/`split`, the blockless enumerator)
regressed PASSes and were reverted. Prefer, in order: (a) a program whose only
missing piece is a helper with exact Ruby semantics, (b) a named refusal for a
construct Crystal cannot express. The driver's full corpus run is the point to
verify and re-baseline 942 / 311 / 6,613.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The blockless/union `each_pair` family is settled (alias for a known Hash,
named refusal otherwise). The same treatment is available for the other
union-spelled names the survey still shows (`filter`/`select` on an unknown
receiver is already renamed; `each_byte`/`with_index` remain). Otherwise the
remaining frontier is the parked representation work (poly element reads, boxed
hash merge/store, nilable receivers, a real Enumerator object). The driver's
full corpus run is the point to verify and re-baseline 942 / 312 / 6,612.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The blockless-enumeration path is now the single most valuable seam: it emits
the Ruby name directly (`r.each_pair()`), it is why
`test_hash_enum_boxed_cmethod_namesake` and `test_poly_enumerator_iterate` stay
BUILDFAIL, and it is the same place a real Enumerator object would be emitted
(`test_poly_blockless_map_enum`). Read that path first; it is one function, not
a new representation. Otherwise re-run the survey. The driver's full corpus run
is the point to verify and re-baseline 942 / 315 / 6,609.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The Time surface is done. Re-run the survey; the remaining BUILDFAILs are the
parked representation rungs (union/poly receivers and element reads, boxed-hash
merge/store, nilable parameters, the Enumerator object) plus singletons.
`test_time_cmp_nilable_operand` stays REFUSED on its poly `<=>` operand (the same
poly-dispatch rung). The driver's full corpus run is the point to verify and
re-baseline 942 / 315 / 6,609.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The Time surface is closed for the corpus shapes: `Time#+`/`-` with a numeric
operand (`Time.now + timeout`) is the last Time seam and is what keeps
`test_time_cmp_nilable_operand` refused — a `+.seconds` emission would likely
finish it. Otherwise re-run the survey. The driver's full corpus run is the
point to verify and re-baseline 942 / 316 / 6,608.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

`test_time_compare_nontime` is the last Time program this rung touched: `t <=> 5`
and `t == 5` on a non-Time operand are valid Ruby (nil result / false / an
ArgumentError for `<`), and Crystal's `Time#<=>` accepts only a Time. A small
helper on the comparison arms is the next Time seam. Otherwise re-run the survey.
The driver's full corpus run is the point to verify and re-baseline
941 / 317 / 6,608.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The Time constructor surface is covered for numeric fields; the neighbours the
manifest touched (`test_time_compare_nontime`, `test_time_month_name_arg`,
`test_time_numeric_string_args`) keep their status and may be the next Time
spelling/validation seams. Otherwise re-run the survey and prefer a cheap
template or named refusal. The driver's full corpus run is the point to verify
and re-baseline 939 / 319 / 6,608.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

Skip `test_issue_3016` (poly element read, parked) and the union-receiver
families. The cheapest remaining shapes are spelling/coercion seams like the
last five iterations: re-run the survey and look for `wrong number of
arguments`/`undefined method` on a name Crystal *does* have under another
spelling. Otherwise the driver's full corpus run is the point to verify and
re-baseline 938 / 320 / 6,608.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

`test_issue_3016` is the last program this rung touched and still BUILDFAILs on a
later seam: re-emit it and check whether it is another Math shape or a new
family. Otherwise re-run the survey; the remaining BUILDFAILs are mostly the
parked representation rungs (union `sub`/`split`, block-call index parens,
boxed-hash merge/store, nilable parameters, the Enumerator object). The driver's
full corpus run is the point to verify and re-baseline 938 / 320 / 6,608.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

Re-run the survey. The cheap spelling/coercion seams are thinning out; remaining
BUILDFAILs are mostly representation work (union `sub`/`split`, block-call index
parens, boxed-hash merge/store, nilable parameters) or the Enumerator object.
`test_math_poly_arg_unbox` is the nearest neighbour of this rung: re-emit it and
see whether its next error is another Math seam. The driver's full corpus run is
the point to verify and re-baseline 937 / 321 / 6,608.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The line/char enumerator surface is now reachable; the same shape covers
`each_byte`/`each_char` chains if a program needs them. Otherwise re-run the
survey and prefer a cheap template fix or a named refusal over the parked
representation rungs (union `sub`/`split`, block-call index parens, boxed-hash
merge/store). The driver's next full-corpus run is the point at which the
current expected counts (936 / 322 / 6,608) should be verified and re-baselined.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

Re-run the survey. Remaining BUILDFAILs are mostly representation work (union
`sub`/`split`, block-call index parens, boxed-hash merge/store) or singletons
whose Crystal form genuinely differs (the outbuf, winsize, Time.parse family);
prefer another small named-refusal batch over a risky representation rung, and
keep an eye on the M1 re-baseline the driver will run.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

Re-run the survey and take the next cluster. The remaining BUILDFAILs are mostly
representation work (union `sub`/`split`, block-call index parens, boxed-hash
merge/store) or singletons. Prefer:
- `undefined method '<=> for Nil` / `'>=' for Nil` remainders (bsearch on a
  one-sided range) — the Range surface is already mostly covered;
- otherwise an honest refusal for a construct with no Crystal form at all
  (cheapest, and each one is a named line instead of a build error).

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The Range surface is now covered for size/take/first/last/min/max/count on
one-sided and Float-bounded ranges. Re-run the survey and take the next
template-shaped cluster; the remaining parked families (union `sub`/`split`,
block-call index parens, boxed-hash merge/store) need value-model work, and
`String#to_sym` on a run-time String is an honest-refusal candidate (the
safe-nav path bypasses `cr_missing_method`, so it must be refused there).

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The fill cluster is closed. Re-run the survey
(`bash scripts/crystal_buildfail_survey.sh .agent-loop/corpus/20261027-072819 2`)
and take the next cluster that is a template rather than a representation
problem: the remaining parked families (union `sub`/`split`, block-call index
parens, boxed-hash merge/store) all need value-model work. Candidates from the
last survey with a clean mechanism: `wrong number of arguments for
'Range(…)#select'` (blockless `select` on a Range must answer an Enumerator) and
`undefined method 'to_sym' for String` (a dynamic String cannot become a Symbol
at compile time — an honest refusal).

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The `Array(SpValue)` fill/`map!` family is now mostly closed; the next sibling is
`expected argument #1 to 'Array(…)#fill' to be SpValue, not String` (3 programs,
`test_array_fill_boxed_offsets` and neighbours): box a `fill` value when the
receiver is a pinned `Array(SpValue)`, then measure the Range-plus-length and
negative-start arms that program also tests. Re-run
`bash scripts/crystal_buildfail_survey.sh .agent-loop/corpus/20261027-072819 2`
first and confirm the cluster is still that shape.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The blockless-Enumerator arm is real work but blocked behind union-receiver
dispatch (`a = cond ? [1] : "s"; a.each` emits `Array(Int64) | String`), which
is the same rung as the parked `sub`/`split` cluster. Either prototype that
dispatch helper (String/Array arms, NoMethodError otherwise) on
`test_poly_blockless_map_enum` and the `poly_recv*` PASS set, or take the next
singleton cluster from the survey. Re-run
`bash scripts/crystal_buildfail_survey.sh .agent-loop/corpus/20261027-072819 2`
before choosing.

## M2 history (closed at iteration 41)

**Iteration 1 result: the 13 `core-semantics` rows do NOT share causes.** Each
was emitted/built/diffed against CRuby (`.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`)
and each has its own seam. **Iterations 1–7** closed `test_inject_symbol_op`
(block-argument operator fold), `test_integer_times_as_expr` (value-position
`times`), `test_class_ordering_unrelated_nil` (constant-folded three-valued
class ordering), `test_zip_block_unrelated_method` (zip block nil padding and
pair Array), `test_zip_range_stops_at_receiver` + `test_zip_range_word_ends`
(lazy infinite bounds + stdlib `zip?`), and `test_masgn_const_array_unless_index`
(out-of-range constant-array reads). **Iteration 9** closed
`test_hash_all_pattern` (Hash quantifier pair semantics); **iteration 10** closed
`test_string_clamp_ranges` (clamp bounds) and reclassified
`test_string_multiply_overflow` environmental (oracle drift); **iteration 12**
closed `test_array_mul_negative_raises` (literal negative count); **iteration
13** closed `test_array_negative_index_too_small` (store-index message);
**iteration 14** closed `test_str_clamp_range_var` (clamp exclusive-range
message); **iteration 15** closed `test_string_range_step_block` (non-positive
step); **iteration 17** closed `test_string_upto_and_range` (upto value +
numeric digit ranges); **iteration 18** closed `test_string_to_i_signed_minimum`
(to_i width); **iteration 19** reclassified
`test_string_inspect_nonprint_unicode` structural (Unicode category table);
**iteration 20** closed `test_format_interp_binary` (`format("%p", x)`);
**iteration 22** closed `test_float_step_to_a` (below-start step); **iteration
23** closed `test_file_reopen_closed` (reopen IOError); **iteration 24**
reclassified `test_int_elem_operand_order` structural (nil-extension); **iteration
25** reclassified `test_exception_backtrace_empty` environmental (oracle frames);
**iteration 27** closed `test_inspect` (puts flattening) and, as a bonus,
`test_puts_nested_inspect_container`; **iteration 28** closed
`test_matchdata_index_bounds` (negative group-only indexing); **iteration 29**
closed `test_issue_2926` (poly round); **iteration 30** closed
`test_issue_3067` (Float bsearch over IEEE bits); **iteration 32** reclassified
`test_inject_symbol_root` structural (nil-boundary); **iteration 33**
reclassified `test_format_binary` structural (formatter port); **iteration 34**
reclassified `test_loop_bounded_index_read` structural (nil-extension); **iteration
35** closed `test_builtins_integer_digits_reopen` (Integer→Int reopen);
**iteration 37** closed `test_at_exit_returns_proc` (Proc identity); **iteration
38** closed `test_send_setter_returns_method_value` (assignment-setter value);
**iteration 39** started M3 (scalar-RHS masgn: 2 BUILDFAIL→PASS); **iteration 40**
refused Symbol ranges / Symbol#succ by name (2 BUILDFAIL→REFUSED); **iteration
42** added the validating `sp_to_h` (+5 PASS). Iterations 6, 11, 16, 21, 31, 36
and 41 were full re-baselines; iteration 8 reclassified
`test_poly_recv_hash_dup` as structural (poly boundary boxing, measured
regressions — see `BLOCKERS.md`). **Iteration 41** adopted run
`20261025-222042` (**879 PASS**) and removed the last two inventory rows; M2 is
closed. Experiment notes for each iteration are in `.agent-loop/experiments/`.

A row that is genuinely structural was reclassified only with a written reason
in `BLOCKERS.md`, and then left the M2 count.

## Corpus re-baseline debt

None. Run `20261027-042755` is adopted (PASS 915, 0 regressions); the inventory
already matched (72 rows).

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- An **unbounded** dynamic index into a known-length constant array
  (`TABLE[i]` with i out of range) still raises instead of answering nil, since
  making every such read nilable (`T?`) would break in-range arithmetic. Next
  experiment: emit `[]?` only where the read is nil-tolerant (`g->nil_ok`,
  extended to `p`/`puts` arguments), keeping the concrete form elsewhere; a
  typed `at`-style helper or an explicit nil bit is the value-model question.
  Iteration 7 deliberately stopped at literal / `&`-bounded indices.
- A class held in a variable (`k = Dog; k < Cat`) still emits Crystal's native
  false for unrelated classes. Crystal 1.21 conditions **do** accept `Bool?`
  (probed), so a `sp_class_cmp(a, b) : Bool?` helper (strict `<`, reverse `<=`,
  else nil) is viable. Measured caveat: the existing target
  `test/class_value_ordering.rb` is REFUSED at line 5 (keyword/rest parameters),
  so it is unreachable until keyword args land; test the helper on a minimal
  probe first.
- Does a seedless symbol fold (`arr.inject(:+)`) over a possibly-empty receiver
  have to answer nil? Ruby does; Crystal's `reduce` raises. Iteration 32
  measured that `reduce?` fixes the empty answer but the call's `String`
  parameter rejects `String | Nil` (`CR_POLY_BOXED` is 0). Next experiment:
  compute the parameter type as the join of call-site argument types and emit
  `String?` when every use is nil-tolerant; full P22 boundary boxing is the
  fallback.

- The difference ledger prints `NOTE [diverge struct_member_name_error]: now
  AGREES with CRuby -- promote to expect_agree?`. The struct unknown-member path
  (iteration 45) answers NameError in the runtime, so promote that row to
  `expect_agree` in the next bookkeeping pass and confirm the ledger still passes.

## Next item

The Range surface is now closed for the measured shapes; the remaining
`Range(…)` errors in the survey are arity/`select`-specific singletons. Take the
blockless-Enumerator arm for a boxed/poly receiver (`test_poly_blockless_map_enum`:
`h[:k].map` with no block must answer an Enumerator whose `each` replays the
original method, `to_a` materializes it and `class` is `Enumerator`). That is a
runtime object plus an emitter arm; measure it on `poly_blockless_*` and every
program the manifest moves before landing.

## Recent iterations

| 158 | 2026-10-27 | iteration 8: Enumerator-class refusal | 1 BUILDFAIL→REFUSED, 0 regressions; gate green | 972 adopted (976 true) | `.class` on a blockless combinatorics call refused by name; a full Int64-safe port was measured (fixes the build but exposes the nil-extension crash as a DIFF) and reverted. |
| 157 | 2026-10-27 | iteration 7: union masgn/chars/combination | 3 PASS gained, 0 regressions; gate green | 972 adopted (976 true) | masgn targets join `union_locals`; `sp_chars_any`/`sp_len_any` for union-emitted receivers; Array combinatorics renamed to `...s`; two REFUSED→BUILDFAIL on Crystal's Int64 combinations bug. |
| 155 | 2026-10-27 | iteration 6: sixteenth full-corpus re-baseline | adopted run `20261027-184129`; 4 timeouts re-run PASS; gate green | **969** (973 verified) | 54 gains since 918; 4 BUILDTIMEOUT rows verified PASS at an 1800 s cap; inventory 71 rows (1 stale row removed). |
| 154 | 2026-10-27 | iteration 5: each_byte family on a union | 1 BUILDFAIL→PASS, 0 regressions; gate green | 975* expected | `sp_each_byte`/`sp_each_codepoint`/`sp_each_char`/`sp_each_line` (String arm → Array, NoMethodError otherwise, block over the Array); `test_poly_each_byte` PASS; manifest changed for 4 programs. *Expected count, not a re-baseline. |
| 152 | 2026-10-27 | iteration 3 (restarted): delta-runner outdir fix | no source change; script fix validated on stale/completed dirs; gate green | 974 expected | `crystal_corpus_delta.sh` now refuses only an outdir holding `results.txt`, not one a caller pre-created with a log; the "outdir is not empty" blocker is cleared for the next driver cycle. |
| 151 | 2026-10-27 | iteration 2 (restarted): ledger promotion | no source change; ledger agree=104 refuse=20 diverge=3; gate green | 974 expected | `struct_member_name_error` promoted from `expect_diverge` to `expect_agree` (the Struct [] path now raises the emitted `NameError` class, so the rescued class name matches CRuby); the ledger NOTE is gone. |
| # | date | item | result | PASS | notes |
|---|------|------|--------|------|-------|
| 1 | 2026-10-24 | bootstrap | provider error, no work | 850 | `iceman-contributor-free` blocked by workspace privacy policy |
| 2 | 2026-10-24 | bootstrap | provider error, no work | 850 | same; model pinned to `opencode-go/deepseek-v4.1-flash#high` |
| 3–5 | 2026-10-24 | bootstrap | provider error, no work | 850 | pinned agent still used the session's stored model; driver now passes `--model` every turn, stale session deleted |
| 6 | 2026-10-25 | iteration 1: `core-semantics` clustering + `inject(&:op)` fold | 2 PASS gained, 0 regressions; gate green | 852* | `inject_symbol_op` DIFF→PASS, `inject_symbol_to_proc` BUILDFAIL→PASS, `inject_symbol_root` BUILDFAIL→DIFF (empty positional fold). *Subset count, not a re-baseline; full corpus count still 850 until the driver's run. |
| 7 | 2026-10-25 | iteration 2: value-position `Integer#times` | 1 PASS gained, 0 regressions; gate green | 853* | `integer_times_as_expr` DIFF→PASS; manifest changed only the four value-position `times` sites, all re-run (2 PASS, 1 unchanged BUILDFAIL). *Subset count, not a re-baseline. |
| 8 | 2026-10-25 | iteration 3: three-valued `Class#<` fold | 1 PASS gained, 0 regressions; gate green | 854* | `class_ordering_unrelated_nil` DIFF→PASS; 291-file `class_*`/`module_*` subset showed exactly that transition; manifest changed only that program. *Subset count, not a re-baseline. |
| 9 | 2026-10-25 | iteration 4: zip block nil padding + pair Array | 1 PASS gained, 0 regressions; gate green | 855* | `zip_block_unrelated_method` DIFF→PASS; manifest changed exactly 3 programs, all re-run (`zip_block_tuples` PASS stays PASS, `zip_block_nil_elem` DIFF stays DIFF). *Subset count, not a re-baseline. |
| 10 | 2026-10-25 | iteration 5: lazy infinite bounds + `zip?` padding | 2 PASS gained, 0 regressions; gate green | 857* | `zip_range_stops_at_receiver` DIFF→PASS and `zip_range_word_ends` DIFF→PASS (bonus, structural row); manifest changed exactly 3 programs, all re-run. *Subset count, not a re-baseline. |
| 11 | 2026-10-25 | iteration 6: full-corpus re-baseline | adopted run `20261025-031447`; 0 PASS regressions; gate green | **857** | 7 verified gains + 2 BUILDFAIL→DIFF (`inject_symbol_root` expected; `poly_recv_hash_dup` stale-baseline build + pre-existing matchdata misdispatch, now filed fixable). Inventory 94 (27 fixable/51 structural/16 environmental). |
| 12 | 2026-10-25 | iteration 7: out-of-range constant-array reads | 1 PASS gained, 0 regressions; gate green | 858* | `masgn_const_array_unless_index` DIFF→PASS (literal and `i & k`-bounded indices take Crystal `[]?`); 38-file masgn/const-array subset shows only that transition; manifest changed only that program. *Subset count, not a re-baseline. |
| 13 | 2026-10-25 | iteration 8: `poly_recv_hash_dup` triage | reclassified structural; no source change; gate green | 857 | MatchData false positive on a user `match` confirmed, but the program then needs poly boundary boxing (`CR_POLY_BOXED` 0). A boxed poly-index prototype fixed it and regressed 4 PASSes (issue_2903, poly_recv_aref_box_arm, poly_recv_aref_str_key, struct_member_in_block), so it was reverted. |
| 14 | 2026-10-25 | iteration 9: Hash quantifier pattern semantics | 1 PASS gained, 0 regressions; gate green | 858* | `hash_all_pattern` DIFF→PASS; manifest changed for exactly 2 programs, the other (`count_uses_equality`, DIFF) unchanged. *Subset count, not a re-baseline. |
| 15 | 2026-10-25 | iteration 10: `String#clamp` bounds check | 1 PASS gained, 0 regressions; gate green | 859* | `string_clamp_ranges` DIFF→PASS; `string_multiply_overflow` reclassified environmental (CRuby 4.0.6 NoMemoryError oracle drift); manifest changed for 2 programs, the other re-ran PASS. *Subset count, not a re-baseline. |
| 16 | 2026-10-25 | iteration 11: second full-corpus re-baseline | adopted run `20261025-062345`; 0 PASS regressions; gate green | **860** | 3 transitions since the first re-baseline (masgn, hash_all_pattern, string_clamp); inventory 91 (22 fixable/52 structural/17 environmental). |
| 17 | 2026-10-25 | iteration 12: `Array#*` negative literal count | 1 PASS gained, 0 regressions; gate green | 861* | `array_mul_negative_raises` DIFF→PASS via a fold of the guaranteed raise; manifest changed for exactly that program. *Subset count, not a re-baseline. |
| 18 | 2026-10-25 | iteration 13: array store too-negative index message | 1 PASS gained, 0 regressions; gate green | 862* | `array_negative_index_too_small` DIFF→PASS via a hoisted pre-check + native store; manifest changed for 2 programs, the other (`array_index_gap`, BUILDFAIL) unchanged. *Subset count, not a re-baseline. |
| 19 | 2026-10-25 | iteration 14: String#clamp(Range) exclusive message | 1 PASS gained, 0 regressions; gate green | 863* | `str_clamp_range_var` DIFF→PASS; manifest changed for 3 programs, the 2 already-PASS clamp programs re-ran PASS; the other 2 string-range rows stay DIFF (separate seams). *Subset count, not a re-baseline. |
| 20 | 2026-10-25 | iteration 15: String-range step non-positive count | 1 PASS gained, 0 regressions; gate green | 864* | `string_range_step_block` DIFF→PASS via sp_str_range_step0 for literal non-positive counts; manifest changed only that program. *Subset count, not a re-baseline. |
| 21 | 2026-10-25 | iteration 16: third full-corpus re-baseline | adopted run `20261025-090550`; 0 PASS regressions; gate green | **864** | 4 transitions since the second re-baseline (array_mul, array_index, str_clamp, string_range_step); inventory 87 (18 fixable/52 structural/17 environmental). |
| 22 | 2026-10-25 | iteration 17: String#upto value + numeric digit ranges | 1 PASS gained, 0 regressions; gate green | 865* | `string_upto_and_range` DIFF→PASS; manifest changed for 4 programs, the 2 baselined PASSes re-ran PASS, 1 stayed BUILDFAIL. *Subset count, not a re-baseline. |
| 23 | 2026-10-25 | iteration 18: String#to_i width (Int64) | 1 PASS gained, 0 regressions; gate green | 866* | `string_to_i_signed_minimum` DIFF→PASS; to_i emission moved to to_i64. Manifest changed for 10 programs, all re-run (8 PASS stay PASS, 1 BUILDFAIL unchanged). *Subset count, not a re-baseline. |
| 24 | 2026-10-25 | iteration 19: `String#inspect` triage | reclassified structural; no source change; gate green | 866 (expected) | CRuby escapes Cc/Zl/Zp/Cs/Cn and prints Cf/Zs raw; Crystal's printable? set differs both ways and has no category API. Fix needs the 738-interval table from lib/regexp/re_prop.h + an inspect emission seam (BLOCKERS.md). |
| 25 | 2026-10-25 | iteration 20: `format("%p", x)` | 1 PASS gained, 0 regressions; gate green | 867* | `format_interp_binary` DIFF→PASS; manifest changed only that program; `format_binary` stays DIFF (needs a full `%b`/`%B` formatter). *Subset count, not a re-baseline. |
| 26 | 2026-10-25 | iteration 21: fourth full-corpus re-baseline | adopted run `20261025-113742`; 0 PASS regressions; gate green | **867** | 3 transitions since the third re-baseline (string_upto, string_to_i, format_interp); inventory 84 (14 fixable/53 structural/17 environmental). |
| 27 | 2026-10-25 | iteration 22: below-start `Integer#step` | 1 PASS gained, 0 regressions; gate green | 868* | `float_step_to_a` DIFF→PASS; manifest changed for 3 programs, the 2 baselined PASSes re-ran PASS. *Subset count, not a re-baseline. |
| 28 | 2026-10-25 | iteration 23: `File#reopen` closed handles | 1 PASS gained, 0 regressions; gate green | 869* | `file_reopen_closed` DIFF→PASS via sp_file_reopen + IOError subclass; manifest changed for 2 programs, the other (`issue_3131`, BUILDFAIL) unchanged. *Subset count, not a re-baseline. |
| 29 | 2026-10-25 | iteration 24: `int_elem_operand_order` triage | reclassified structural (nil-extension); no source change; gate green | 869 (expected) | The setup `a[3] = 2` needs a nil-gap array store; Crystal Array(Int64) cannot hold nil. Same representation gap as array_gap_is_nil/underfill/zip_block_nil_elem/loop_bounded (BLOCKERS.md). |
| 30 | 2026-10-25 | iteration 25: `exception_backtrace_empty` triage | reclassified environmental (oracle frames); no source change; gate green | 869 (expected) | Live CRuby returns real frame strings (`test/...:6:in <main>`); the C backend documents `[]`; Crystal prints its own `.cr` frames. Matching needs frame tracking (BLOCKERS.md). |
| 31 | 2026-10-25 | iteration 26: fifth full-corpus re-baseline | adopted run `20261025-142447`; 0 PASS regressions; gate green | **869** | 2 transitions since the fourth re-baseline (float_step, file_reopen); inventory 82 (10 fixable/54 structural/18 environmental). |
| 32 | 2026-10-25 | iteration 27: `puts` flattens arrays | 1 PASS + 1 bonus PASS, 0 regressions; gate green | 871* | `inspect` DIFF→PASS and `puts_nested_inspect_container` (structural DIFF) also PASS via sp_puts; manifest changed for exactly those 2 programs. *Subset count, not a re-baseline. |
| 33 | 2026-10-25 | iteration 28: negative MatchData index | 1 PASS gained, 0 regressions; gate green | 872* | `matchdata_index_bounds` DIFF→PASS via sp_matchdata_neg (groups-only negative range); manifest changed only that program. *Subset count, not a re-baseline. |
| 34 | 2026-10-25 | iteration 29: poly `.round(<=0)` | 1 PASS gained, 0 regressions; gate green | 873* | `issue_2926` DIFF→PASS via sp_round_neg (tag dispatch + ties-away); manifest changed only that program. *Subset count, not a re-baseline. |
| 35 | 2026-10-25 | iteration 30: Float `Range#bsearch` bit-level search | 1 PASS gained, 0 regressions; gate green | 874* | `issue_3067` DIFF→PASS via sp_bsearch_float (CRuby range_bsearch float branch); manifest changed for 2 programs, the other (`range_bsearch_float`) re-ran PASS. *Subset count, not a re-baseline. |
| 36 | 2026-10-25 | iteration 31: sixth full-corpus re-baseline | adopted run `20261025-171140`; 0 PASS regressions; gate green | **874** | 5 transitions since the fifth re-baseline (inspect, puts_nested, matchdata, round, bsearch); inventory 77 (6 fixable/53 structural/18 environmental). |
| 37 | 2026-10-25 | iteration 32: `inject_symbol_root` triage | reclassified structural (nil-boundary); no source change; gate green | 874 (baseline) | `reduce?` fixes the empty fold but the call-site `show(_, String)` rejects `String | Nil` (CR_POLY_BOXED 0); same rung as poly_recv_hash_dup (BLOCKERS.md). |
| 38 | 2026-10-25 | iteration 33: `format_binary` triage | reclassified structural (formatter port); no source change; gate green | 874 (baseline) | Crystal has no %B/flags/precision/two's-complement %b and a single-directive arm cannot pass the mixed formats; port lib/sp_cold.c sp_fmt_binary + a walking sp_sprintf (BLOCKERS.md). |
| 39 | 2026-10-25 | iteration 34: `loop_bounded_index_read` triage | reclassified structural (nil-extension + per-binding nil); no source change; gate green | 874 (baseline) | Append-at-size store prototype fixed the first crash; the read at length then needs per-binding nilability (same `v` reused across loops defeats the per-name tally). Reverted, BLOCKERS.md. |
| 40 | 2026-10-25 | iteration 35: Integer reopen → `struct Int` | 1 PASS gained, 0 regressions; gate green | 875* | `builtins_integer_digits_reopen` DIFF→PASS; manifest changed for 2 programs, the other (`yield_receiver_builtin_reopened`, BUILDFAIL) unchanged. *Subset count, not a re-baseline. |
| 41 | 2026-10-25 | iteration 36: seventh full-corpus re-baseline | adopted run `20261025-194611`; 0 PASS regressions; gate green | **875** | 1 transition (builtins_integer_digits_reopen); inventory 76 (2 fixable/56 structural/18 environmental). |
| 42 | 2026-10-25 | iteration 37: `at_exit` returns its Proc | 1 PASS gained, 0 regressions; gate green | 876* | `at_exit_returns_proc` DIFF→PASS via sp_at_exit_register; manifest changed for 8 at_exit/warn programs, all re-run (6 PASS, 1 EXITDIFF unchanged). *Subset count, not a re-baseline. |
| 43 | 2026-10-25 | iteration 38: assignment-setter value | 1 PASS gained, 0 regressions; gate green | 877* | `send_setter_returns_method_value` DIFF→PASS via call_is_setter_assign + a pure-RHS wrapper; manifest changed for 31 programs, all re-run (11 PASS, 16 BUILDFAIL unchanged). *Subset count, not a re-baseline. |
| 44 | 2026-10-25 | iteration 39: M3 start + scalar-RHS masgn | 2 PASS gained, 0 regressions; gate green | 877* | buildfail survey (393, long tail); scalar-RHS masgn emits per-target assignments; `multi_write_scalar_rhs` and `hash_to_h_block_one_param` BUILDFAIL→PASS; manifest changed for 3 programs. A broad masgn fix regressed 22 PASSes and was reverted. |
| 45 | 2026-10-25 | iteration 40: Symbol range / `Symbol#succ` refusals | 2 BUILDFAIL→REFUSED, 0 regressions; gate green | 877 (expected) | Crystal cannot create symbols at run time; enumerating a literal Symbol range and `Symbol#succ` on a Symbol are now named refusals. A poly-`succ` refusal regressed a PASS and was reverted. |
| 46 | 2026-10-26 | iteration 41: adopt the eighth full loop corpus run | re-baseline only; 0 regressions; gate green | **879** | Adopted `.agent-loop/corpus/20261025-222042`: PASS 879, DIFF 74 (0 fixable/56 structural/18 environmental), BUILDFAIL 389, EXITDIFF 2, REFUSED 6,595. Removed the `at_exit_returns_proc` and `send_setter_returns_method_value` rows; **M2 ticked**. |
| 47 | 2026-10-26 | iteration 42 (driver 1): `Array#to_h` validation | 5 PASS gained, 0 regressions; gate green | 884* | sp_to_h validates elements like Ruby (TypeError/ArgumentError texts) and dispatches for poly receivers; boxed/pair/user-class/hash_to_h_block BUILDFAIL→PASS and nonarray_elements REFUSED→PASS; 12-program subset 11 PASS. *Subset count, not a re-baseline. |
| 48 | 2026-10-26 | iteration 43 (driver 2): two measured refusals | no source change; gate green | 884 (expected) | Paren batch rejected (issue_3235 then DIFFs on Float#round sign; string_range_walk_upto HANGs); rn>0 underfill gate moves neither target. Both parked with unblocks. |
| 49 | 2026-10-26 | iteration 44 (driver 3): ARGF gets/readlines | 1 PASS gained, 0 regressions; gate green | 885* | `argf_reads_whole_lines` BUILDFAIL→PASS; gets is a maybe-missing read, nil-intolerant gets asserts, ARGF.readlines → gets_to_end.lines; manifest changed only that program. *Subset count, not a re-baseline. |
| 50 | 2026-10-26 | iteration 45 (driver 4): Struct values_at/dig/NameError | 2 PASS gained, 0 regressions; gate green | 887* | `struct_member_dynamic_key` and `struct_dig_missing_key` BUILDFAIL→PASS; struct [] unknown names raise NameError (runtime class), dig rescues to nil, values_at no-arg → []; 36-program subset keeps all 12 baselined PASSes. *Subset count, not a re-baseline. |
| 51 | 2026-10-26 | iteration 46 (driver 5): variadic Struct#dig | 1 PASS gained, 0 regressions; gate green | 888* | `struct_dig` BUILDFAIL→PASS (bracketed chain inside rescue nil); manifest changed only that program. *Subset count, not a re-baseline. |
| 52 | 2026-10-26 | iteration 47 (driver 6): ninth full-corpus re-baseline | adopted run `20261026-112922`; 0 PASS regressions; gate green | **887** | 8 transitions (to_h ×5 incl. REFUSED→PASS, ARGF gets, struct ×3); inventory 74 with **0 fixable** — M2 complete; M3 at 382 BUILDFAILs. |
| 53 | 2026-10-26 | iteration 48 (driver 7): poly-hash store + filter probes | no source change; gate green | 887 (baseline) | Store arm sees TY_POLY_POLY_HASH (declaration family needed for a refusal); filter→select correct but both programs then hit poly-block/map seams. Both recorded with unblocks. |
| 54 | 2026-10-26 | iteration 49 (driver 8): poly-hash store refusal | 2 BUILDFAIL→REFUSED, 0 regressions; gate green | 887 (baseline) | declaration literal families + pin-kind gate; `hash_mixed_key_writes` and `hash_poly_value_local` become named refusals; manifest changed only those 2. |
| 55 | 2026-10-26 | iteration 50 (driver 9): qualified class names | 1 BUILDFAIL→PASS, 0 regressions; gate green | 887 (baseline) | `test_class_named_like_native_class` PASS; `Sp<name>` spelling + path prefix for top-level path classes, emission depth threaded through `cr_emit_class`; manifest changed only that program; M3 380→379 expected. |
| 56 | 2026-10-26 | iteration 51 (driver 10): conditional return value | 1 BUILDFAIL→DIFF, 0 regressions; gate green | 887 (baseline) | `return (if … end)` parenthesized in `cr_emit_ctl_value`; `test_gc_roots_beyond_array` builds and its stdout equals the pinned `.expected`, but CRuby 4.0.6 raises SystemStackError at depth 7000 → environmental DIFF; manifest changed only that program; M3 379→378 expected; inventory row pending the next full run. |
| 57 | 2026-10-26 | iteration 52 (driver 11): corpora timeout triage | no source change; baseline unchanged; gate green | 887 (baseline) | run `20261026-141351` lost 22 PASS + 2 DIFF to BUILDTIMEOUT under load (16 cold builds, load 28/24 cores); 24-program re-run at 4 jobs / 1200 s cap recovered 22 PASS + same 2 DIFF; true state 888/75/378/6596; `gc_roots` inventory row still pending adoption. |
| 58 | 2026-10-26 | iteration 53 (driver 12): nil-gap array stores | 1 DIFF→PASS, 0 regressions; gate green | 889* expected | literal array + literal index past its length + nil-tolerant reads → `Array(T?)` with `sp_arr_gap_store`; `test_array_gap_is_nil` PASS; manifest changed for 3 programs (2 stay BUILDFAIL); inventory row removal pending adoption. *Expected count, not a re-baseline. |
| 59 | 2026-10-26 | iteration 54 (driver 13): call-bound nil arrays | 1 DIFF→PASS, 0 regressions; gate green | 890* expected | `sp_nilable` at a call-bound array + `zip` accepted as a nil-tolerant argument use; `test_zip_block_nil_elem` PASS; manifest changed for 3 programs (`issue_2946` PASS stays, `nil_narrowing_flag_window` BUILDFAIL stays). *Expected count, not a re-baseline. |
| 60 | 2026-10-26 | iteration 55 (driver 14): masgn real/parameter + literal splat | 2 BUILDFAIL→PASS, 2 BUILDFAIL→REFUSED, 0 regressions; gate green | 892* expected | `cr_masgn_real` via `__destr_*`/line 0; literal-RHS exact underfill and CRuby splat split; non-literal splat refused (was silently dropping rest/post targets); manifest 7 programs; block-param 23-file subset 5/5 PASS. *Expected count, not a re-baseline. |
| 61 | 2026-10-26 | iteration 56 (driver 15): recursive block expansion | 3 BUILDFAIL→REFUSED, 0 regressions; gate green | 892 (expected) | bare self-call carrying a yielding block to an `is_lowered_yield` scope refused by name; manifest changed only those 3; M3 374→371 expected. |
| 62 | 2026-10-26 | iteration 57 (driver 16): tenth full-corpus re-baseline | adopted run `20261026-170539`; 0 regressions; gate green | **892** | 8 transitions since 887 (5 PASS gains, 7 BUILDFAIL→REFUSED, gc_roots→DIFF); inventory 73 rows (0 fixable / 54 structural / 19 environmental); M3 at 371. |
| 63 | 2026-10-26 | iteration 58 (driver 17): non-literal masgn splitter | 2 PASS gained (1 DIFF, 1 BUILDFAIL), 0 regressions; gate green | 894* expected | `sp_masgn_at` (Tuple/Array/scalar overloads) + nil-tolerant per-target reads with `.not_nil!` for concrete uses; `multi_assign_array_underfill` PASS and `multi_assign_poly_rhs` PASS; manifest 19 programs, 3 PASS regressions caught and fixed by the Tuple overload. *Expected count, not a re-baseline. |
| 64 | 2026-10-26 | iteration 59 (driver 18): `out += v` union operand | 1 BUILDFAIL→PASS, 0 regressions; gate green | 895* expected | `+=` on a String local with a non-String operand → `sp_str_plus` (Ruby TypeError text) + `TypeError` class; `test_issue_2875` PASS; manifest changed only that program. *Expected count, not a re-baseline. |
| 65 | 2026-10-26 | iteration 60 (driver 19): String + call site + nil narrowing | 3 BUILDFAIL→PASS, 0 regressions; gate green | 898* expected | `+` with a non-String/call operand → `sp_str_plus`; nil-tested branch reads count as nil-safe (double-count bug caught by `array_get_index_ranges`, fixed); manifest 63 programs, all re-run. *Expected count, not a re-baseline. |
| 66 | 2026-10-26 | iteration 61 (driver 20): reopened class bodies | 4 BUILDFAIL→PASS, 2 →REFUSED, 0 regressions; gate green | 902* expected | `cr_emit_class` walks the emitting ClassNode body, not `ci->def_node`, so each reopening contributes its methods; manifest 8 programs, all BUILDFAIL. *Expected count, not a re-baseline. |
| 67 | 2026-10-26 | iteration 62 (driver 21): eleventh full-corpus re-baseline | adopted run `20261026-194838`; 0 regressions; gate green | **902** | 12 transitions since 892 (10 PASS gains, 2 BUILDFAIL→REFUSED); inventory 72 rows (0 fixable / 53 structural / 19 environmental); M3 at 360. |
| 68 | 2026-10-26 | iteration 63 (driver 22): poly-hash/union-name triage | no source change; gate green | 902 (baseline) | store/merge of a foreign K/V through a poly parameter and the union method-name split both need the boxed-value model; the ivar concrete-hash variant was prototyped and reverted (analyzer gives a poly hash kind); both parked in BLOCKERS.md. |
| 69 | 2026-10-26 | iteration 64 (driver 23): mutable-string/Struct-arms triage | no source change; gate green | 902 (baseline) | `map(&:dup)` SpStr tracking + SpStr#[]= error text and Struct dispatch arms for synthesized methods both need representation work; the Struct-arm skip was measured (builds, DIFFs on alloc-site) and reverted; parked in BLOCKERS.md. |
| 70 | 2026-10-26 | iteration 65 (driver 24): KeyError#key | 2 BUILDFAIL→PASS, 0 regressions; gate green | 904* expected | one-arg Hash#fetch/ENV.fetch miss → `sp_hash_fetch`/`sp_env_fetch` raising a reopened KeyError with Ruby's "key not found" text and `key`; manifest 6 programs (1 PASS stays PASS, 3 BUILDFAIL). *Expected count, not a re-baseline. |
| 71 | 2026-10-26 | iteration 66 (driver 25): IO gets chomp | 1 BUILDFAIL→PASS, 0 regressions; gate green | 905* expected | `f.gets` → `gets(chomp: false)` (+`.not_nil!` only when nil-intolerant), `readlines` → `each_line(chomp: false).to_a`, `gets` receives the print nil_ok; manifest changed only that program. *Expected count, not a re-baseline. |
| 72 | 2026-10-26 | iteration 67 (driver 26): twelfth full-corpus re-baseline | adopted run `20261026-225038`; 0 regressions; gate green | **905** | 3 transitions since 902, all BUILDFAIL→PASS (KeyError#key ×2, IO gets); inventory unchanged (72 rows, 0 fixable); M3 at 357. |
| 73 | 2026-10-26 | iteration 68 (driver 27): nilable receiver asserts | 2 BUILDFAIL→PASS, 0 regressions; gate green | 907* expected | `nilable_ivars`/`nilable_locals` + `cr_emit_recv` `.not_nil!` only when nil-intolerant; safe-nav marks its receiver nil-tolerant (regression caught and fixed); manifest 13 programs. *Expected count, not a re-baseline. |
| 74 | 2026-10-27 | iteration 69 (driver 28): union sub/split triage | no source change; gate green | 905 (baseline) | `sp_str_send2` prototype never fired (analyzer type String, emitted type a union from a mixed-literal index read); `cmp_two_elem` then crashes in Crystal's time.cr; parked in BLOCKERS.md. |
| 75 | 2026-10-27 | iteration 70 (driver 29): Struct dispatch arms | 2 BUILDFAIL→PASS, 0 regressions; gate green | 909* expected | arms only for emitted methods (skip `__` and a Struct's synthesized iterators) + reader arms (Struct/attr); manifest 140 programs, all re-run (83 PASS stay PASS). *Expected count, not a re-baseline. |
| 76 | 2026-10-27 | iteration 71 (driver 30): wrong-arity user call | 1 BUILDFAIL→PASS, 0 regressions; gate green | 910* expected | `cr_callee_scope_of_node` arity check → Ruby's `raise ArgumentError.new("wrong number of arguments (given N, expected M)")` at run time; manifest changed only that program. *Expected count, not a re-baseline. |
| 77 | 2026-10-27 | iteration 72 (driver 31): thirteenth full-corpus re-baseline | adopted run `20261027-014856`; 0 regressions; gate green | **910** | 5 transitions since 905, all BUILDFAIL→PASS (nilable receivers ×2, Struct arms ×2, wrong-arity); inventory unchanged (72 rows, 0 fixable); M3 at 352. |
| 78 | 2026-10-27 | iteration 73 (driver 32): blockless boxed step | 1 BUILDFAIL→PASS, 0 regressions; gate green | 911* expected | `sp_step1`/`sp_step2` per-arm dispatch (Range step vs Integer/Float limit) + `union_locals` (mixed-literal element reads); manifest 2 programs (the other stays BUILDFAIL: block form/`next`). *Expected count, not a re-baseline. |
| 79 | 2026-10-27 | iteration 74 (driver 33): lazy step | 1 BUILDFAIL→PASS, 0 regressions; gate green | 912* expected | `sp_step1_i`/`sp_step2_i` for the block form / `.next` / endless sources (`endless_sources`); Array helpers stay for finite mixed literals; manifest changed only that program. *Expected count, not a re-baseline. |
| 80 | 2026-10-27 | iteration 75 (driver 34): poly to_i | 1 BUILDFAIL→PASS, 0 regressions; gate green | 913* expected | `sp_to_i_base`/`sp_to_i_any` (Ruby-lenient String#to_i, ArgumentError for a base on a non-String); manifest 4 programs (2 PASS stay PASS). *Expected count, not a re-baseline. |
| 81 | 2026-10-28 | iteration 76 (driver 35): case-op options on unions | 2 BUILDFAIL→PASS, 0 regressions; gate green | 915* expected | `sp_case_op(x, name, *opts)`: String/Symbol arms raise ArgumentError, others NoMethodError, options evaluated in order; manifest changed only the two programs. *Expected count, not a re-baseline. |
| 82 | 2026-10-27 | iteration 77 (driver 36): fourteenth full-corpus re-baseline | adopted run `20261027-042755`; 0 regressions; gate green | **915** | 5 transitions since 910, all BUILDFAIL→PASS (boxed step ×2, poly to_i, case-op options ×2); inventory unchanged (72 rows, 0 fixable); M3 at 347. |
| 83 | 2026-10-28 | iteration 78 (driver 37): case-op0 on unions | 1 BUILDFAIL→PASS, 0 regressions; gate green | 916* expected | `sp_case_op0` for zero-arg upcase/downcase/capitalize (swapcase per char); non-String raises NoMethodError; manifest 16 programs, 9 PASS stay PASS. *Expected count, not a re-baseline. |
| 84 | 2026-10-28 | iteration 79 (driver 38): poly `+` | 1 BUILDFAIL→PASS, 0 regressions; gate green | 917* expected | `sp_add_any` (Int/Float/String/SpStr arms, TypeError otherwise); operand parens for block calls, `||` receiver excluded; 3 regressions caught by the 42-program subset and fixed. *Expected count, not a re-baseline. |
| 85 | 2026-10-28 | iteration 80 (driver 39): nilable operands | 1 BUILDFAIL→PASS, 0 regressions; gate green | 918* expected | `nilable_locals` covers rindex/index/find_index/find/detect; `cr_emit_operand_nn` asserts binop operands (nil tests excluded); manifest 7 programs, 3 PASS stay PASS. *Expected count, not a re-baseline. |
| 86 | 2026-10-28 | iteration 81 (driver 40): union sub/split retry | no source change; gate green | 918* expected | with `cr_value_emitted_union` the dispatch branch fires; Regex split captures differ from Ruby and two programs then need `String#<=` dispatch, so reverted and re-parked with narrower unblocks. |
| 87 | 2026-10-28 | iteration 82 (driver 1): fifteenth full-corpus re-baseline | adopted run `20261027-072819`; 0 regressions; gate green | **918** | 3 transitions since 915, all BUILDFAIL→PASS (case-op0, poly `+`, nilable operands); inventory unchanged (72 rows, 0 fixable); M3 at 344. |
| 88 | 2026-10-27 | iterations 1–3 (driver): provider blocks | no work, no tree change | 918 (baseline) | Turns ended with `Provider blocked the response` from `deepseek-v4.1-flash` after large tool outputs; recorded in BLOCKERS.md. |
| 89 | 2026-10-27 | iteration 83: one-class hash value reads | 1 BUILDFAIL→PASS, 0 regressions; gate green | 919* expected | `spvalue_locals` unboxes a local whose write emits a boxed hash element; `values`/`keys` chain over a pinned hash is pinned (ARRAY row); the HASH yield row applies only when the block binds a concrete class. `test_hash_one_class_values` PASS; the two programs the blanket attempt regressed stay PASS; `_bounds` stays BUILDFAIL; manifest changed exactly those 2. *Expected count, not a re-baseline. |
| 90 | 2026-10-27 | iteration 84: the File class surface | 1 BUILDFAIL→PASS, 0 regressions; gate green | 920* expected | 5 seams: `sp_file_join` (Ruby separator + Array flatten, boxed components keep Crystal's join), `sp_file_zero`, `sp_file_basename2`, `File.exists?`/`Dir.exists?` → `raise NoMethodError` (Ruby 4.0), `File::ALT_SEPARATOR` → nil. `test_file_path_predicates` PASS; a first cut regressed `test_file_join_poly_component` (`Int64 \| String` component) and was fixed by the generic arm. Manifest changed exactly 3 programs, all re-run PASS. *Expected count, not a re-baseline. |
| 91 | 2026-10-27 | iteration 85: Hash#sum from Ruby's Integer 0 | 1 BUILDFAIL→PASS, 1 BUILDFAIL→REFUSED, 0 regressions; gate green | 921* expected | `sp_hash_sum`/`sp_hash_sum0` with scalar-seed overloads: empty hash answers the seed, non-empty raises Ruby's TypeError (pairs are never added); an Array seed (which concatenates pairs) is refused by name. `test_hash_sum_no_block` PASS, `test_hash_sum_array_init` REFUSED; manifest changed exactly those 2; 6-program sum subset unchanged elsewhere. *Expected count, not a re-baseline. |
| 92 | 2026-10-27 | iteration 86: the sum family's block members | 3 BUILDFAIL→PASS, 0 regressions; gate green | 924* expected | `sp_add_any(SpValue, SpValue)` + `sp_coerce_name`, `sp_sum_boxed`/`sp_sum_seed_boxed`/`sp_sum_block` folding from `sp_box(0)`. Three regressions caught by the changed-program run and fixed by narrowings: Array seed (concat), user-object seed (its own `+`), analyzer-poly-but-emitted-concrete receivers. Manifest 48 programs, all re-run (exactly 3 status changes, all gains). *Expected count, not a re-baseline. |
| 93 | 2026-10-27 | iteration 87: name spellings (`filter`, `Value`) | 2 BUILDFAIL→PASS, 0 regressions; gate green | 926* expected | `filter`/`filter!` → `select`/`select!` in `cr_translate_name` (user methods keep the name); a user class named `Value` (Crystal stdlib struct) is emitted as `Sp_Value`, and the ConstantRead class reference follows. `test_object_truthy` and `test_block_value_cond_boxed` PASS; manifest 6 programs, all re-run, exactly two status changes, both gains. *Expected count, not a re-baseline. |
| 94 | 2026-10-27 | iteration 88: Range#take + infinite-end size | 1 BUILDFAIL→PASS + 1 DIFF→PASS, 0 regressions; gate green | 928* expected | `take`→`first` for a Range receiver; `sp_range_size` answers `Float64::INFINITY` for an endless/infinite-Float end (Crystal's size overflowed at `(1..Float::INFINITY)`). `test_range_size_infinite_local` and `test_range_unbounded_bounds` PASS; 6 changed programs re-run, the other 4 unchanged. Inventory row for the DIFF→PASS left until the next adopted run. *Expected count, not a re-baseline. |
| 95 | 2026-10-27 | iteration 89: one-sided Range queries | 1 BUILDFAIL→PASS, 0 regressions; gate green | 929* expected | `cr_one_sided_range` + Ruby's answers for a literal one-sided Range: `(..5).max`→end, `count`→Infinity, `first`/`min` on beginless and `last`/`max`/`minmax` on endless raise RangeError, `to_a` on beginless raises TypeError (`class RangeError` emitted on first use). Manifest changed for exactly that program. *Expected count, not a re-baseline. |
| 96 | 2026-10-27 | iteration 90: boxed symbol folds, delete blocks, flatten! | 2 BUILDFAIL→PASS, 0 regressions; gate green | 931* expected | `:op` folds over a pinned boxed array / bare `[]` / a Range go through `sp_reduce_sym` (narrow gate: four PASSing programs changed when broader); `sp_arr_delete` for `Array#delete(obj) { block }`; statement-position `flatten!` emits `(a = a.flatten)`. `test_array_fold_delete_flatten_rindex` and `test_str_array_delete_boxed_needle` PASS; manifest 3 programs, all re-run. The blockless-Enumerator arm was prototyped and reverted (needs union-receiver dispatch). *Expected count, not a re-baseline. |
| 97 | 2026-10-27 | iteration 91: map!/collect! onto a boxed array | 1 BUILDFAIL→PASS, 0 regressions; gate green | 932* expected | `sp_map_bang_boxed` stores `sp_box(yield a[i])` back into a pinned `Array(SpValue)` (Crystal's `map!` stores the raw tail). `test_map_bang_empty_receiver` PASS; manifest changed for exactly that program. *Expected count, not a re-baseline. |
| 98 | 2026-10-27 | iteration 92: Array#fill start coercion | 2 BUILDFAIL→PASS, 0 regressions; gate green | 934* expected | `sp_arr_fill` implements Ruby's fill start/length coercion (nil start 0, negative from the end, nil length to the end, Range+length → TypeError, other non-Int start → TypeError with its class) and boxes the value for `Array(SpValue)`. `test_array_fill_boxed_offsets` and `test_array_fill_range_arity` PASS; manifest 5 programs, all re-run (3 BUILDFAIL unchanged). *Expected count, not a re-baseline. |
| 99 | 2026-10-27 | iteration 93: Range#min(n)/max(n) | 1 BUILDFAIL→PASS, 0 regressions; gate green | 935* expected | `sp_range_min_n`/`sp_range_max_n`: max(n) descends, beginless min / endless max raise RangeError, Float-bounded ranges raise TypeError, Int-begin/Float-end min steps by one, general case first(n)/to_a.last(n).reverse. Manifest 2 programs, both re-run PASS. *Expected count, not a re-baseline. |
| 100 | 2026-10-27 | iteration 94: `to_sym` refusal | 2 BUILDFAIL→REFUSED, 0 regressions; gate green | 935* expected | `cr_missing_method` refuses `to_sym`/`intern` on any non-Symbol receiver ("Crystal cannot create a Symbol from a run-time String"); the first `TY_STRING`-only gate never fired for the safe-nav/poly sites. Manifest moves 2 programs to refused, both re-run. *Expected count, not a re-baseline. |
| 101 | 2026-10-27 | iteration 95: IO outbuf + winsize refusals | 3 BUILDFAIL→REFUSED, 0 regressions; gate green | 935* expected | `read`/`pread` with an outbuf on TY_IO (Ruby raises FrozenError, which Crystal has no class for) and `winsize` (io/console ioctl) are refused by name. Manifest moves 3 programs to refused, all re-run. *Expected count, not a re-baseline. |
| 102 | 2026-10-27 | iteration 96: take on a line enumerator | 1 BUILDFAIL→PASS, 0 regressions; gate green | 936* expected | `take(n)` on a blockless `each_line`/`each_char`/`each_byte` emits `first(n).to_a` (Crystal's iterator `first(n)` is lazy). `test_string_each_line_enum` PASS; manifest changed for exactly that program. *Expected count, not a re-baseline. |
| 103 | 2026-10-27 | iteration 97: Math.<fn> argument coercion | 1 BUILDFAIL→PASS, 0 regressions; gate green | 937* expected | `Math.<fn>` with a non-numeric first argument emits `sp_math_f`, which raises Ruby's `TypeError: can't convert <what> into Float` (nil/class naming) instead of an uncompilable `to_f64`. `test_math_fn_nil_typeerror` PASS; manifest 2 programs (`math_poly_arg_unbox` keeps BUILDFAIL on a later seam). *Expected count, not a re-baseline. |
| 104 | 2026-10-27 | iteration 98: Math.lgamma pair | 1 BUILDFAIL→PASS, 0 regressions; gate green | 938* expected | `Math.lgamma(arg)` emits `[Math.lgamma(sp_math_f(arg)), sp_lgamma_sign(...)]` (the argument evaluated once), matching Ruby's `[log\|Gamma\|, sign]`. `test_math_poly_arg_unbox` PASS; manifest 3 programs (`issue_3116` PASS stays, `issue_3016` keeps BUILDFAIL). *Expected count, not a re-baseline. |
| 106 | 2026-10-27 | iteration 100: Time constructor validation | 1 BUILDFAIL→PASS, 0 regressions; gate green | 939* expected | `sp_time_utc`/`sp_time_local` range-check month/day/hour/minute/second (ArgumentError), normalize an impossible day and roll a 60th second; `Time.new` with numeric fields uses the local zone. `test_issue_3099` PASS; manifest 4 programs, the other 3 unchanged. *Expected count, not a re-baseline. |
| 107 | 2026-10-27 | iteration 102: Time constructor coercion + mon/mday | 2 BUILDFAIL→PASS, 0 regressions; gate green | 941* expected | `sp_time_int`/`sp_time_month` accept numeric Strings and 3-letter month names (day defaults to 1, `argc >= 2`); `mon`/`mday` rename to `month`/`day` for TY_TIME. `test_time_numeric_string_args` and `test_time_month_name_arg` PASS; manifest 4 programs (`time_compare_nontime` keeps BUILDFAIL). *Expected count, not a re-baseline. |
| 108 | 2026-10-27 | iteration 103: Time vs non-Time comparison | 1 BUILDFAIL→PASS, 0 regressions; gate green | 942* expected | A TY_TIME receiver compared with a statically non-Time, non-poly operand answers Ruby (`false`/`nil`/ArgumentError) through `sp_time_eq_other`/`sp_time_cmp_nil`/`sp_time_cmp_fail`; unknown operands stay on the existing refusal (`test_time_cmp_nilable_operand` measured: catching them turned REFUSED into BUILDFAIL). Manifest changed for exactly 1 program. *Expected count, not a re-baseline. |
| 109 | 2026-10-27 | iteration 105: Time.parse refusal | 1 BUILDFAIL→REFUSED, 0 regressions; gate green | 942* expected | `Time.parse(str)` refused: Ruby's Date._parse reads free-form dates, Crystal needs a format, and the corpus oracle is live CRuby (an ISO-only reader measured as a wrong-answer DIFF). Manifest moves exactly that program. *Expected count, not a re-baseline. |
| 111 | 2026-10-27 | iteration 107: each_pair union refusal | 3 BUILDFAIL→REFUSED, 0 regressions; gate green | 942* expected | `each_pair` on a receiver whose class is unknown and whose program defines that name is refused (the Hash arm spells `each`), mirroring the `include?` policy. `hash_enum_boxed_cmethod_namesake`, `poly_enumerator_iterate` and `boxed_struct_names` REFUSED; manifest 3 programs. *Expected count, not a re-baseline. |
| 112 | 2026-10-27 | iteration 108: Regexp.union refusal | 1 BUILDFAIL→REFUSED, 0 regressions; gate green | 942* expected | `Regexp.union` is refused before the stdlib class table (a reopened `class Regexp` suppresses that row): Ruby wraps Regexp arguments in `(?-mix:)`, Crystal's Regex.union does not, and there is no Regexp class object. Manifest 1 program. *Expected count, not a re-baseline. |
| 113 | 2026-10-27 | iteration 109: Array#values_at coercion | 2 BUILDFAIL→PASS, 0 regressions; gate green | 944* expected | `sp_arr_values_at` with Int/Float/Range index overloads (Float truncation, Range beginless/endless/exclusive/negative, nil padding) and `sp_arr_fill(a, value, start : Range)`. `test_array_values_at_float_index` and `test_array_values_at_open_range` PASS; manifest 11 programs, all re-run (6 PASS, 1 DIFF unchanged). A global rename in the first cut broke four helpers and was reverted before landing. *Expected count, not a re-baseline. |
| 116 | 2026-10-27 | iteration 112: inject with a run-time operator | 2 BUILDFAIL→PASS, 0 regressions; gate green | 946* expected | `sp_reduce_op` takes the raw operator (Symbol passes, a String maps `+ - * / & \|`, anything else raises Ruby's TypeError with inspect) and Hash overloads fold `h.to_a`; the arm fires for any non-hash receiver. `inject_runtime_operator` and `poly_inject_runtime_operator` PASS; manifest 4 programs, all re-run PASS. *Expected count, not a re-baseline. |
| 119 | 2026-10-27 | iteration 115: MatchData named groups | 1 REFUSED→PASS, 0 regressions; gate green | 947* expected | `names` → `named_captures.keys` (refusal row removed); `md[:name]`/`md[sym]` → `sp_md_name` (IndexError for an unknown name, nil for a known-unmatched one, assert in a value position), restricted to a statically MatchData receiver (the poly heuristic turned `poly_recv_hash_dup` DIFF→BUILDFAIL). Manifest 19 programs, all re-run. *Expected count, not a re-baseline. |
| 121 | 2026-10-27 | iteration 117: nilable-local pin for bare `nil` | 2 BUILDFAIL→PASS, 0 regressions; gate green | 949* expected | The registration guard (`cr_value_maybe_nil`) only answered for a fixed call set, so a `nil` write never registered; it now registers directly, and `=~`/`!~` joined the nil-tolerant set (otherwise `nil_match_op_variable` regressed). `bundle_classd_50` and `inlined_ensure_tail_resource_idiom` PASS; manifest 6 programs, all re-run. *Expected count, not a re-baseline. |
| 122 | 2026-10-27 | iteration 118: nilable attr_reader assert | 1 BUILDFAIL→PASS, 0 regressions; gate green | 950* expected | `cr_recv_nilable_reader`: a zero-arg generated attr_reader of a nilable ivar asserts `.not_nil!` in a nil-intolerant receiver position (the ivar-read treatment applied through the reader). `test_inference_method_set` PASS; manifest changed for exactly that program. *Expected count, not a re-baseline. |
| 124 | 2026-10-27 | iteration 120: Range#bsearch over Integer ranges | 2 BUILDFAIL→PASS, 0 regressions; gate green | 952* expected | `sp_bsearch_range` with Int128 bounds implements Ruby's sequence search (beginless = Int64 min, endless = max, mode from the first value, nil in find-any stops); emitted for `bsearch` with a block on an Integer/unknown range. Both bsearch programs PASS; manifest 4 programs, all re-run PASS. *Expected count, not a re-baseline. |
| 130 | 2026-10-27 | iteration 126: boxed-ivar relaxation lands | 13 REFUSED→PASS, 0 PASS regressions, 0 new DIFFs; gate green | 965* expected | Dropped the `!has_init` gate on the `@x : SpValue` path, keeping two unsafe shapes refused (a boxed ivar as a `case` subject; a boxed argument to a String-array `include?`/`index`) — without them the change answered wrongly. 25 programs move: 13 PASS, 12 REFUSED→BUILDFAIL (recorded as follow-ups). *Expected count, not a re-baseline. |
| 131 | 2026-10-27 | iteration 127: to_s(base) on a boxed value | 1 PASS, 0 regressions; gate green | 966* expected | `x.to_s(base)` on a poly/boxed receiver emits `sp_to_s_base` (Integer renders in the base, everything else raises Ruby's ArgumentError). `test_poly_to_s_base_user_to_s` PASS; manifest changed for exactly that program. The other 11 boxed-ivar follow-ups are interprocedural (boxed value escapes through a getter) → poly dispatch. *Expected count, not a re-baseline. |
| 139 | 2026-10-27 | iteration 136: poly-ivar dispatch + boxed String `<<` | 6 PASS, 0 regressions on a 153-program subset; gate green | 972* expected | `cr_node_is_spvalue` now claims a poly ivar the class assigns (unassigned ivars stay `T?`), `cr_returns_spvalue` has the leaf fallback, a no-arg `sp_send_any` arm dispatches, and `sp_scalar_send` appends for a boxed plain String. Gains: `hash_one_class_values` (BUILDFAIL→PASS), `implicit_alloc_site_holder_{poly_array,shared_method,specialization}`, `poly_to_s_base_user_to_s`, `strbuf_object_return_boxed`. The runtime edit moves all 1,351 hashes by construction; the subset was every baselined-PASS program containing `<<` plus the rung's 19. *Expected count, not a re-baseline. |
| 141 | 2026-10-27 | iteration 138: Int64 ivar fed an Int32 size | 2 PASS, 0 regressions; gate green | 974* expected | An ivar write into an Int64 slot from a zero-arg `size`/`length`/`bytesize` appends `.to_i64` (Crystal answers Int32). `bundle_classd_46` REFUSED→PASS and `bundle_classd_14` BUILDFAIL→PASS; manifest changed for exactly 3 programs. *Expected count, not a re-baseline. |
| 147 | 2026-10-27 | iteration 149: Socket constant refusal | 1 BUILDFAIL→REFUSED, 0 regressions; gate green | 974 (expected) | The ConstantPathNode arm refuses a path rooted at `Socket` (the `cr_missing_const` row was never consulted for `when` conditions). Manifest moves exactly `case_when_builtin_value_const`. *No count change beyond the refusal. |
| 146 | 2026-10-27 | iteration 146: frontier consolidated | no source change; fast gate green | 974 (expected) | All remaining rungs are measured and blocked on the same two things: a runtime edit validated by a full corpus run (boxed `[]`'s `sp_send_any1` container fallback; `sp_unbox_sym`), or a parked representation rung (union element reads, boxed-hash merge/store, mutable strings, Enumerator). The driver still cannot run its corpus cycle. BLOCKERS.md holds each with its exact unblock. *No change. |
| 145 | 2026-10-27 | iteration 142: top-level `[]` arm attempt | no source change; fast gate green; emitter healthy | 974 (expected) | Added an args-aware `[]` arm to the top-level `sp_box_send` generator (scope scan + a prefix before the zero-argument guard). The emitter built but **segfaulted** on the target program, so the scan reads something unsafe; reverted at once. Next attempt: emit-only check after each edit, `def_node >= 0` before `nt_ref`, and a debug dump of the scanned param type. *No change. |
| 144 | 2026-10-27 | iteration 141: two boxed arm generators | no source change; fast gate green | 974 (expected) | With the typed-boundary unbox the program builds and reaches the runtime, which raises in `sp_box_send(SpBox(Idx), "[]", …)`: there are TWO arm generators — the top-level `sp_box_send` (zero-argument, from readers/writers) and the in-class `sp_send` (args-aware, `CR_POLY_DISPATCH`-gated). Only the second got the `[]` arm. The top-level generator needs the args-aware `[]` arm; four changes otherwise ready. *No change. |
| 143 | 2026-10-27 | iteration 140: re-verify the recent gains | no source change; 6/6 gains PASS at HEAD | 974 (expected) | `bundle_classd_14`, `bundle_classd_46`, `hash_one_class_values`, `implicit_alloc_site_holder_poly_array`, `poly_to_s_base_user_to_s` and `strbuf_object_return_boxed` all re-run PASS, so iterations 136–138 are intact. The boxed-`[]` rung's remaining piece (typed-boundary unbox of a dispatch result) is deferred: its anchor in the index arm differs from the patch script's assumption, and the group is inert without it. *No change. |
| 142 | 2026-10-27 | iteration 139: boxed `[]` dispatch + unbox gap | no source change; fast gate green | 974 (expected) | Three pieces measured: `[]` arms generated regardless of the dispatch macros; the self-escaping-initialize nilable declaration; a `sp_send_any1` index arm. The program then fails at the OUTER index (`Array(Int64)[SpValue]`), i.e. the dispatch result needs a typed-boundary unbox. Reverted as a group; the arms + call site are ready. *No change. |
| 140 | 2026-10-27 | iteration 137: boxed `[]` dispatch gap | no source change; fast gate green | 972 (expected) | The self-escaping-initialize nilable declaration builds the program but it then raises in `SpBox#[]` ("undefined method '[]'"): a boxed user struct's `[]` has no generated arm (the arms cover attr readers). Inert without that, so reverted; the next rung is the arm generator's method list. *No change. |
| 138 | 2026-10-27 | iteration 134: dispatch rung blocked | no source change; fast gate green | 966 (expected) | The measured dispatch rung (+5 PASS, 0 regressions) is blocked on one REFUSED→DIFF: `strbuf_object_return_boxed` appends to a boxed plain `String`, which needs the mutable-string representation (SpStr tracking, parked). BLOCKERS.md updated with the exact unblock. *No change. |
| 137 | 2026-10-27 | iteration 133: poly-ivar dispatch measured | no source change; fast gate green | 966 (expected) | The trigger was `cr_node_is_spvalue` not claiming a poly IVAR read: adding it (plus the `returns_spvalue` leaf and the call-site arm) gives **5 gains, 0 PASS regressions**, but 1 REFUSED→DIFF (`strbuf_object_return_boxed` dispatches `<<` on a boxed plain String — needs the mutable-string rung); a `<<` refusal costs `test_string_returned_arg_stored_unaffected` (PASS). Blocked on inventory + mutable strings. *No change. |
| 136 | 2026-10-27 | iteration 132: poly-dispatch prototype | no source change; fast gate green | 966 (expected) | The dispatch seam exists (`SpObject#sp_send` → `SpBox#sp_send` → `sp_box_send`); a `sp_send_any` call-site arm was prototyped and reverted because the trigger never fires: `cr_node_is_spvalue(record())` is false — `cr_scan_returns_boxed` rejects a method whose tail is a bare boxed ivar read (`cr_returns_spvalue` handled CallNodes only), and a leaf fallback did not help. Next probe: print `cr_ivar_type`/`cr_is_poly` for that read. *No change. |
| 135 | 2026-10-27 | iteration 131: verify the landings | no source change; all 14 landed gains re-run PASS | 966 (expected) | Re-ran every program gained since the last re-baseline (13 from the boxed-ivar relaxation + `to_s(base)`) under the current HEAD: **14/14 PASS**, so nothing regressed silently. The frontier remains the poly-dispatch rung, and the driver still cannot produce a corpus run (20261027-152045 failed the same way as the six before it: the running driver process keeps the pre-fix function). *No change. |
| 134 | 2026-10-27 | iteration 130: self-escape nilable declaration | no source change; fast gate green | 966 (expected) | Root cause of the `@lut` initialize failure: `sp_box(Idx.new(self))` fails because `self` escapes (same call from top level or with another instance builds). `cr_ivar_init_self_escape` makes the declaration `T?` and the program then builds, but `SpValue#[]` raises where Ruby calls the user's `Idx#[]` — REFUSED→DIFF, reverted. The remaining follow-ups all need poly DISPATCH. *No change. |
| 133 | 2026-10-27 | iteration 129: sp_box of a self-holding struct | no source change; fast gate green | 966 (expected) | Bisected the `@lut` initialize failure: `sp_box(0)` builds, `sp_box(Idx.new(self))` (a user struct holding a reference) fails, and a typed `Array(SpValue)` does not help. The trigger is the class's generated `sp_box(v : Idx)` overload / `SpBox(Idx)` instantiation, not the union or the literal; Crystal reports it at the initialize. Next probe recorded. *No change. |
| 132 | 2026-10-27 | iteration 128: union boxing probe | no source change; fast gate green | 966 (expected) | `@lut = sp_box([Idx.new(self), 0][0])` makes Crystal report "initialize doesn't explicitly initialize @lut", but the same shape compiles in isolation; the difference is the runtime's overload set, so the fix is likely widening a mixed literal holding a user class to `Array(SpValue)` (parked element-type rung). Repro recorded. *No change. |
| 129 | 2026-10-27 | iteration 125: corpus-run race fix (tooling) | tree clean, fast gate green; no backend change | 952 (expected) | `agent_loop.sh` piped the corpus runner through `tee "$out/delta.log"`, creating a file inside the run dir before the runner's "outdir is not empty" check — every corpus run since 11:51 died there (6 archives). The log is now `"$out.log"` (sibling); a manual delta invocation got past the check and started its (full) seed run. No backend change. |
| 128 | 2026-10-27 | iteration 124: boxed-ivar rung ready, blocked | no source change; gate green | 952 (expected) | Clean re-measure of the `!has_init` relaxation: 13 REFUSED→PASS, **0 PASS regressions**, 12 REFUSED→BUILDFAIL, 2 REFUSED→DIFF; both earlier canaries PASS (the iteration-122 reading was wrong). Gate green. Not landed: the 2 new DIFFs cannot be inventoried because `crystal_diff_inventory.sh` rejects rows for programs that are not DIFF in the committed baseline — needs a full corpus run. Parked in BLOCKERS.md. *No change. |
| 126 | 2026-10-27 | iteration 122: boxed-ivar rung measured | no source change; fast gate green | 952 (expected) | Dropping the `!has_init` gate moves 25 programs: 12 REFUSED→PASS, 2 PASS→REFUSED, 2 REFUSED→DIFF, 8 REFUSED→BUILDFAIL. The read-safety predicate needs a per-operator table (boxed operands: `sp_add_any` ok, `Float64#*` not) before it can land; canaries recorded. Parked in BLOCKERS.md. *No change. |
| 127 | 2026-10-27 | iteration 123: boxed-ivar per-operator table | no source change; fast gate green | 952 (expected) | The per-operator read-safety table (`+` allowed, other binops refuse) changed NO transitions (same 12 gains / 2 PASS regressions / 2 DIFF / 8 BUILDFAIL); excluding Struct classes did not restore the canaries. Both canaries are multi-class files where a DIFFERENT class takes the new boxed path; a per-class diagnostic is needed next. *No change. |
| 125 | 2026-10-27 | iteration 121: refusal-family survey | no source change; fast gate green | 952 (expected) | Counted the refusal families (756 poly/unknown ivar, 448 class-body statements, 381 keyword/rest params, 261 poly-receiver calls). A class-body constant-receiver call allowance was implemented and reverted: it is inert (the manifest changed for 0 emitted programs; the sample program refuses at its next statement). *No change. |
| 123 | 2026-10-27 | iteration 119: `e.message` assert triaged | no source change; fast gate green | 950 (expected) | Crystal's `Exception#message` is `String?`; an assert makes 3 BUILDFAILs build but each then DIFFs (a stdlib time.cr crash, Dir order, and `sort_block_nil_answer`'s `min` 0 vs 1). Landing it re-opens M2 with a fixable row → parked in BLOCKERS.md as a milestone decision. *No change. |
| 120 | 2026-10-27 | iteration 116: Struct values_at / Float index | no source change; fast gate green | 947 (expected) | A generated Struct#values_at worked for simple cases but the program's `[s, 0][0]` receiver is `Int64 \| S` (union dispatch, parked) and the change touched every Struct body for no PASS gain; `Struct#[]` with a Float is refused at Struct.new (poly ivars). Both reverted. *No change. |
| 118 | 2026-10-27 | iteration 114: `slice(regexp)` explored | no source change; fast gate green | 946 (expected) | The narrow `String#slice(regexp[, group])` lowering was implemented and reverted: the program then hit a SYMBOL named-capture read (`c[pattern, :ver]` → `[:ver]?` on MatchData) and needs more shapes. General `slice`→`[]` parked in BLOCKERS.md with three measurements. *No change. |
| 117 | 2026-10-27 | iteration 113: slice `[]?` provenance | no source change; fast gate green | 946 (expected) | Third `slice`→`[]` attempt with a debug print: `g->nil_ok` is **0** at `a.slice(4..).nil?`, so the nilable rule cannot fire; the plain `a[4..].nil?` `[]?` comes from the CONST-ARRAY out-of-range rule, which has no Range handling. Reverted (it also turned 2 REFUSED into BUILDFAIL). *No change. |
| 115 | 2026-10-27 | iteration 111: slice nil-tolerance | no source change; fast gate green | 944 (expected) | `a.slice(4..).nil?` emits the raising index form while `a[4..].nil?` gets `[]?`: the nil-tolerant context is keyed on a method-name set that lacks `slice`. Mapping re-applied with `was_slice` + Range nilable, still 2 DIFF; reverted. *No change. |
| 114 | 2026-10-27 | iteration 110: slice triage | no source change; gate green | 944 (expected) | `slice`→`[]` for Array/String measured over the 22 refused programs: 1 PASS, 2 DIFF (out-of-range nil answers), 17 unchanged. A REFUSED→wrong-DIFF conversion is not landable, so it was reverted; the fix belongs in the index arm's nilable decision. *No change. |
| 110 | 2026-10-27 | iteration 106: Hash#each_pair → each | no PASS change, 0 regressions; gate green | 942 (expected) | `cr_translate_name` renames `each_pair` for a Hash/pinned-hash receiver (exact alias). Manifest 1 program (`test_poly_enumerator_iterate` stays BUILDFAIL on a later seam); `test_hash_enum_boxed_cmethod_namesake` is unaffected because the blockless path emits the raw name. *No count change. |
| 105 | 2026-10-27 | iteration 99: lgamma element read triage | no source change; gate green | 938 (expected) | `r[0].finite?` on a `[Float64, Int32]` pair is a poly element read. Tuple form and literal-index-for-poly both measured and reverted; needs element types through the local or `sp_send` dispatch (parked). *No change, no re-baseline. |
