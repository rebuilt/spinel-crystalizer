# Loop state

Last updated: 2026-11-11 (iteration 900: `Array#fill` coerces a Symbol/Float
offset like Ruby, `sp_arr_fill_start` gains the truncating Float arm — 1
BUILDFAIL→PASS)
Base commit: `8a778d4cf` (iteration 899; this commit adds 900)
Loop tooling (2026-11-10, this commit): the driver starts a FRESH session per
iteration and opens each turn with a HANDOFF block naming this file's `## NEXT`
item and the exact read ranges; the per-iteration status history moved to
`.agent-loop/state-archive.md`. Backend status is iteration 899.
Current milestone: **M3 — zero BUILDFAIL rows** (M1 closed at 1,047 PASS)
PASS **1,797** adopted from the driver's FULL run `20261110-091117` (taken at
the iteration-878 HEAD; `crystal_corpus_gate.sh` PASS with 0 regressions;
Crystal 1.19.1, the driver's PATH compiler). **1,820 at HEAD** (iterations 880,
881, 882, 883, 884, 885, 887, 888, 889, 890, 891, 892, 893, 894, 895, 896, 897,
898, 899 and 901 landed after it, and iteration 900; iteration 886
restored the two regressions the driver's run `20261110-191314` reported;
iteration 891 the nilable-Integer `case` and the nil-tolerant method-tail Array
read; iteration 892 `NilClass#rationalize`/`#to_r`; iteration 893 `to_str` on a
maybe-String receiver and the `String | SpStr` `prepend`/`insert` arms;
iteration 894 `bytesize` on a poly/union receiver and the runtime
String/Integer dispatch of a POLY append operand; iteration 895 a nil-tolerant
index read at a callee's receiver use; iteration 896 the class-name buffers are
sized and an oversize name is refused by name; iteration 897 `IO#read(nil)`
reads the rest of the stream through the gated `sp_io_read_may`; iteration 898
Ruby's block-local nil reset through the flow-gated
`cr_emit_block_locals_reset`; iteration 899 a maybe-nil `sub`/`gsub`
argument through the gated `sp_str_sub_nil`; iteration 900
`Array#fill`'s Symbol/Float offset coercion and the truncating Float arm of
`sp_arr_fill_start`; iteration 901 a constant assigned inside a begin/rescue
body rides an emitter-local); DIFF
**31** (0 fixable;
the inventory still carries the stale `test_nil_narrowing_flag_window` row,
removed at adoption); BUILDFAIL **157 at HEAD**; EXITDIFF 2; BUILDTIMEOUT 0;
REFUSED **7,150** (2,009 emitted). Corpus is
**9,159** programs. `test/crystal_corpus_baseline.txt` is re-baselined from run
`20261110-091117` (1,797 PASS) and is UNCHANGED since (no full run has been
adopted).

Status (iteration 901 (loop 20), 2026-11-11): **a constant assigned inside a
lowered begin/rescue body rides an emitter-local (1 BUILDFAIL→PASS).**
`begin; FLAGS = 1 | 2 | (raise "constant operand"); rescue => e; puts
e.message; end` is valid Ruby (the raising RHS leaves the constant
unassigned) but Crystal refuses every dynamic constant declaration there
(`can't declare constant dynamically`). The `NK_ConstantWriteNode` arm now
emits `__spc_FLAGS = …` when the emitter is inside a begin body
(`g->in_begin_block`, set around both `NK_BeginNode` sites) AND the program
writes that name exactly once and reads it nowhere (`cr_const_only_write`, a
whole-node-table scan over Constant/ConstantPath reads and every constant
write kind); otherwise the old spelling (and its named build error) stays, so
nothing silently changes. `test/int_bitwise_raise_operand`
BUILDFAIL→**PASS** byte-identically; the manifest delta over 9,159 programs is
exactly that one program, and a 21-program `*const*` subset run shows no other
transition. Gate green. Counts at HEAD: **PASS 1,820 / DIFF 31 / EXITDIFF 2 /
BUILDFAIL 157 / REFUSED 7,150**. Recorded in
`experiments/2026-11-11-const-in-begin-body.md`.

Status (iteration 900 (loop 19), 2026-11-11): **`Array#fill` coerces a
Symbol/Float offset like Ruby (1 BUILDFAIL→PASS).**
`["a"].fill("z", :s)` fell through the `odd_fill` routing gate (whose offset
kinds listed nil/String/Strbuf/poly/Range/Float-range only) to Crystal's own
`fill`, which takes Ints, so the program failed to build. The gate now also
routes `TY_SYMBOL`, `TY_FLOAT` and `TY_STR_RANGE` starts (and
String/Strbuf/Symbol/Float/Range lengths) to `sp_arr_fill`, and
`sp_arr_fill_start` gained a truncating `when Float` arm with Ruby's
`RangeError` text for NaN/±Infinity (`class RangeError` is emitted when
`uses_arr_fill` is set). CRuby's rules were probed first and an 11-case probe
program agrees after the change. `test/array_fill_offset_check`
BUILDFAIL→**PASS**; the manifest delta is exactly the 8 `sp_arr_fill` programs
(6 PASS + 1 BUILDFAIL held there) and a targeted 8-program corpus run shows no
other transition. Gate green. Counts at HEAD: **PASS 1,819 / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 158 / REFUSED 7,150**. The assigned item,
`test_float_range_index_boxed`, was measured and PARKED: the reads can be done
with a run-time `is_a?(Range)` dispatch and a `to_int` normalizer, but the
store line `c[x] = [9]` (an `Int | Range` index into `Array(Int64)`) needs the
emitted-union member / boxed-container model, and the dispatch half alone buys
0 PASS. Recorded in `experiments/2026-11-11-array-fill-offset.md` and
`experiments/2026-11-11-float-range-index-parked.md`.

Status (iteration 899 (loop 18), 2026-11-11): **a maybe-nil `sub`/`gsub`
argument raises Ruby's TypeError (1 BUILDFAIL→PASS).** `attr_accessor :name`
gives a `String?` ivar, so `config.name` is emitted `String?` and
`"app".sub(config.name, config.name)` had no Crystal overload
(`expected argument #1 to 'String#sub' to be String, not (String | Nil)`).
Ruby raises TypeError at exactly that call, so a definite-String receiver's
two-argument `sub`/`gsub` with a maybe-nil argument now goes through the gated
`sp_str_sub_nil` (CRuby's order: the REPLACEMENT's conversion first — "no
implicit conversion of nil into String" — then the pattern's — "wrong argument
type nil (expected Regexp)"). `cr_arg_maybe_nil_string` claims only a static
`TY_STRING` argument, so a Regexp pattern, a mutable SpStr argument and a
user-reopened `sub` keep their path. `test/issue_3198`
BUILDFAIL→**PASS** byte-identically to CRuby; the manifest delta is exactly
that program and the 254-program `.sub(`/`.gsub(` subset re-ran 36 PASS / 5
BUILDFAIL / 213 REFUSED with that one transition and no regression. Gate
green. Counts at HEAD: **PASS 1,818 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 158 /
REFUSED 7,150**. The assigned item,
`test_int_step_blockless_enumerator`, was measured and PARKED: five hand
patches make it build but it then needs an `SpIntEnum` value (a single-use
Crystal `Iterator` cannot answer Ruby's re-iterable, labelled Enumerator).
Recorded in `experiments/2026-11-11-nilable-sub-gsub-and-int-enumerator.md`.

Status (iteration 898 (loop 17), 2026-11-11): **a block-local read before its
first write is declared nil (1 BUILDFAIL→PASS).** Ruby's `|x; sum|` declares a
block-local that is a FRESH slot reset to nil on every invocation, and a name
first assigned inside a block is the same (`[1, 2].each { |i| x = i if i == 1;
p x }` prints `1` then `nil`). Prism lists both in the block's scope (`locals` =
parameters + first-assigned-inside) and the analyzer renames a colliding one
(`sum` → `sum__bp7`) in lock-step. Crystal blocks share the enclosing scope, so
the renamed name was never declared and a self-referential write did not parse:
`total__bp24 = (total__bp24 || 0) + x` → "can't use variable name
'total__bp24' inside assignment to variable 'total__bp24'". A new
`cr_emit_block_locals_reset` emits `<name> = nil` at the top of the block body,
gated by `cr_reset_needed_walk` to the shapes that need it (a read before the
first write, a read inside the value of a write to itself, and the implicit read
of `x op= v`/`x ||= v`/`x &&= v`). A blanket declaration was measured and
rejected: 130 programs moved and nine baselined PASSes regressed with "variable
'r' already declared", because the write arm already emits a typed declaration
for a pinned empty literal (`r : Array(Symbol) = [] of Symbol`). With the flow
gate the manifest delta is 11 programs and only the target moves.
`test/block_local_shadow` BUILDFAIL→**PASS** byte-identically to CRuby; the
other ten changed programs re-ran 10 PASS / 1 BUILDFAIL, no status change. Gate
green, no new DIFF. Counts at HEAD: **PASS 1,817 / DIFF 31 / EXITDIFF 2 /
BUILDFAIL 159 / REFUSED 7,150**. Recorded in
`experiments/2026-11-11-block-local-reset.md`.

Status (iteration 897 (loop 16), 2026-11-11): **`IO#read(nil)` reads the rest of
the stream (1 BUILDFAIL→PASS).** Ruby's `read(nil)` consumes the rest of the
stream and answers `""` at EOF (probed on a file after a partial read and on a
pipe), where the emitted call routed every length through
`sp_io_read(io : IO, n : Int)`, so a literal nil, `n = nil` and the block
parameter `len` of `[nil, 3].each` (analyzer `TY_POLY`, `nullable_int` set) did
not build. `cr_arg_may_emit_nil` decides whether the EMITTED length may be nil
(a literal nil, the `nullable_int`/`obj_may_nil` facts, or a local whose single
write is a nil literal — the shape typed POLY), and that call goes through the
gated `sp_io_read_may(io : IO, n : Int?) : String?` (`gets_to_end` for nil,
`sp_io_read` otherwise), emitted only for a program that needs it. The block has
to sit AFTER the body: the flag is set while the body is emitted, so a header
placement silently emitted nothing (measured). `test_file_read_nil_length`
BUILDFAIL→**PASS** byte-identically to CRuby; manifest delta exactly that one
program; a targeted run over the 160 `.read`/`readpartial` programs reports 18
PASS / 1 BUILDFAIL / 141 REFUSED with that program the ONE status change, 0
regressions, no new DIFF. Gate green. Counts at HEAD: **PASS 1,816 / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 160 / REFUSED 7,150**. Recorded in
`experiments/2026-11-11-io-read-nil-length.md`.

Status (iteration 896 (loop 15), 2026-11-10): **a class name is not truncated —
the name buffers are sized and an oversize name is refused by name (1
BUILDFAIL→PASS).** `test_long_class_name_methods` has a 700-byte class; the
declaration went through a 512-byte buffer (emitting a 511-byte name) and its
synthesized `sp_box` helper's parameter through a 256-byte one, so the file
defined a truncated constant while the `p(Longer…)` use sites named the whole
name and `crystal build` failed with `undefined constant`. `CR_CLASSNAME_CAP`
(1,024 bytes) now sizes every buffer that receives an emitted class name (49
sites), and the formatters set `cr_cn_overflow` — including for a chain deeper
than the 16-entry walk — so `cr_emit_class` refuses a name that does not fit
instead of truncating it. The 700-byte target BUILDFAIL→**PASS** byte-identically
to CRuby (`7`, `21`, `8`); manifest delta exactly that one program; a 5-program
subset reports 3 PASS / 2 REFUSED (both at their baselined status), 0
regressions. Gate green. Counts at HEAD: **PASS 1,815 / DIFF 31 / EXITDIFF 2 /
BUILDFAIL 161 / REFUSED 7,150**. Recorded in
`experiments/2026-11-10-long-class-name-cap.md`.

Status (iteration 895, 2026-11-10): **a nil-tolerant index read at a callee's
receiver use (1 BUILDFAIL→PASS).** The handoff's
`test_nilclass_bool_ops_conversions` measured as a five-seam program (a nil-only
local is pinned nilable, so `to_a`/`to_h`/`to_c`/`&` all assert or fail, plus a
`Complex` value the backend has no model for) and is parked in
`experiments/2026-11-10-nilclass-bool-ops-parked.md`. The survey's singleton tail
gave `test_paren_arg_fresh_element_shared`, whose one seam is an argument like
`show((n += 1; x.lines[0]))`: the paren's tail read is the nil-tolerant `[]?`
(correct — Ruby answers nil for a miss) but the callee's unannotated parameter
is monomorphized `String | Nil`, so the body's `r.length` does not compile.
`cr_body_uses_local_recv` (a parameter used as a method RECEIVER, skipping the
NilClass surface and safe navigation) plus `cr_arg_is_index_read` (a
single-index `[]` read, looking through a parenthesised sequence to its tail)
now assert at the call, the same trade-off iteration 885 accepted. Manifest
delta exactly 16 programs, all re-run: the target BUILDFAIL→PASS
byte-identically, `test_string_append_boxed_integer` BUILDFAIL→PASS (894's
stale baseline row), 14 unchanged. Zero PASS regressions, no new DIFF. Gate
green. Counts at HEAD: **PASS 1,814 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 162 /
REFUSED 7,150**. Recorded in `experiments/2026-11-10-nil-index-arg-assert.md`.

Status (iteration 885, 2026-11-10): a maybe-nil CALL argument at a definite
parameter asserts (`cr_arg_needs_nn`; 2 BUILDFAIL→PASS). The full paragraph is
in `docs/internals/crystal-backend.md` (iteration 885) and
`experiments/2026-11-10-issue-3211-maybe-nil-arg.md`; the hash-local item it
measured is parked in `BLOCKERS.md` (2026-11-10).

Status (iteration 894, 2026-11-10): **`bytesize` on a union receiver and Ruby's
rule for a POLY `<<`/`concat` operand (1 BUILDFAIL→PASS).**
`test_string_append_boxed_integer`'s `bytes_of(s)` has one unannotated
parameter whose call sites disagree (a String literal and a boxed hash read), so
the instantiation is `(Int64 | String)` and Crystal's `bytesize` exists only on
String: a new arm beside the union `size`/`length` dispatch claims a
zero-argument `bytesize` on a `TY_POLY`/`TY_UNKNOWN` receiver and emits an inline
`case` (String → `.bytesize`, SpStr → `.to_s.bytesize`, else Ruby's
NoMethodError). Building it exposed the rest of issue #4425 — a POLY append
operand is a String at one call site and a boxed Integer at another, so
`cr_emit_str_append_arg` now routes it through the gated `sp_str_append_any`
(runtime String/SpStr/Char/Int dispatch, Ruby's `TypeError: no implicit
conversion of <class> into String` for the rest). Manifest delta exactly four
programs, all re-run: the target BUILDFAIL→PASS byte-identically, one held
BUILDFAIL and two held PASSes. Zero PASS regressions, no new DIFF. Full
paragraph in `docs/internals/crystal-backend.md` (iteration 13 / 894) and
`experiments/2026-11-10-bytesize-union-and-poly-append.md`.

Status (iteration 893, 2026-11-10), superseded: **`String#to_str` on a maybe-String receiver
and the `String | SpStr` mutator arms (1 BUILDFAIL→PASS).** The emitted
`Buf#prepend(v)` body was `sp_mut_prepend(@str, v.to_str())` and Crystal's
`String` has no `to_str`, because `prepend`'s two call sites disagree (a String,
a `Buf`), so the method is unannotated and the String instantiation is the one
that failed. A zero-argument `to_str` whose receiver is a definite `String`, an
unannotated poly parameter, or a maybe-SpStr read now emits the gated
`sp_to_str_any(v)` (`String` arm = the receiver, unannotated generic arm =
`v.to_str`); a plain poly/unknown receiver is not claimed, since a nil member
would make the generic arm a build error instead of Ruby's NoMethodError.
Measuring exposed a latent second seam: the mutable-string ivar slot is emitted
`String | SpStr`, and `sp_mut_prepend`'s GENERIC arm (raise NoMethodError) is the
overload Crystal picks for that union — so the program would have compiled and
printed the wrong answer (`sp_mut_insert`, with no generic arm, surfaced it as a
build error). Both helpers gain an `s : String | SpStr` arm that mutates the
SpStr member in place and raises Ruby's NoMethodError for a plain String.
Manifest delta is exactly the 8 programs that emit those helpers, all re-run
(7 PASS / 1 BUILDFAIL): the target BUILDFAIL→PASS byte-identically and
`test_string_boxed_local_iterator_element` stays at its next seam; zero PASS
regressions, no new DIFF. Full paragraph in
`docs/internals/crystal-backend.md` (iteration 893) and
`experiments/2026-11-10-to-str-any-and-union-mutators.md`.

Status (iteration 892, 2026-11-10), superseded: **`NilClass#rationalize` and
`#to_r` (1 BUILDFAIL→PASS).** Ruby answers `Rational(0, 1)` for both, printed
`(0/1)` by `p`; Crystal's `Nil` has neither, so `test_nil_rationalize_variable`
failed to build at `nil.rationalize`. A zero-argument `rationalize`/`to_r` on a
receiver that is `TY_NIL` OR `cr_expr_definite_nil` now emits
`sp_rat_make(0, 1)`. Manifest delta exactly two programs, the target gaining
PASS byte-identically; a maybe-nil receiver from a user METHOD tail still
asserts (the larger Rational value model, no corpus program reaches it). Full
paragraph in `docs/internals/crystal-backend.md` (iteration 892) and
`experiments/2026-11-10-nil-rationalize.md`.

Status (iteration 891, 2026-11-10): **a nilable-Integer `case` and a nil-tolerant
method-tail Array read (1 BUILDFAIL→PASS).** `test_case_nilable_int_subject`
cases on `@op`, declared `Int64?`. Integer labels already agreed (`0_i64 === nil`
is false); only the RANGE labels failed to build, because Crystal's `Range#===`
is `includes?` -> `cover?` -> `value >= begin` and `>=` does not exist on Nil.
CRuby answers `(2..8) === nil` as false (probed). `cr_emit_case` now lowers such
a case (nilable Integer subject + at least one Range condition) to an if/elsif
chain over one temp: a range condition is
`(<range>).includes?(__spcnN || 0_i64) && __spcnN.is_a?(Int64)` (the range is
still evaluated before the test, as Ruby's condition expression is), a `nil`
label is `__spcnN.nil?`, anything else keeps `(<cond>) === __spcnN`; a program
that reopens Integer with an ordered comparison keeps the native spelling. That
alone compiled but the program crashed at `def fetch(i); @code[i]; end` for
`i = 7`/`100` (Ruby answers nil), so `cr_scope_tail_read_nil_ok` gives a
dynamic-index Array read that is its method's TAIL the `[]?` form, only when
EVERY call site stores the answer into a slot the emitter already declares
nilable (`cr_store_target_nilable`: a `T?` ivar or a nil-pinned local) — a call
site used any other way, or an unresolved same-named call on a poly/unknown
receiver, keeps the concrete read. One trap measured and corrected: a call whose
parent is a `StatementsNode` is NOT a dropped value (a method body is one), and
accepting it widened `N#n = @vals[0]` and broke two baselined PASSes. Manifest
delta is exactly the target, which goes BUILDFAIL→PASS byte-identically to CRuby;
the 5-program targeted subset reports 5 PASS. Counts at HEAD: **PASS 1,810 /
DIFF 31 / EXITDIFF 2 / BUILDFAIL 167 / REFUSED 7,149**. Recorded in
`experiments/2026-11-10-nilable-int-case-and-tail-read.md`.

Status (iteration 890, 2026-11-10): **blockless `index`/`rindex`/`find_index` —
the Enumerator value (1 BUILDFAIL→PASS).** Ruby's `a.index` with no argument and
no block answers an `Enumerator` over the receiver's elements (in reverse for
`rindex`, whose `each` still answers the ORIGINAL index of the last match), so
`e = a.index`, `a.index.to_a`, `a.rindex` and `a.find_index.size` needed a value
that Crystal's zero-argument-less `Array#index` cannot give. The stored
`e.each { }` was already right (the analyzer rewrites it to `a.index { }` on the
source). New `cr_blockless_enum_idx`/`cr_local_binds_blockless_enum_idx` (the
predicate peels the parenthesised `(__enum_src_N = recv; …index)` sequence the
analyzer wraps the stored value in), an arm at the top of
`cr_emit_call_special` emitting `SpIndexEnum.new(recv, <reverse>, "<name>")`,
Ruby's `nil` for `size`/`length` on it, `Enumerator` for its `.class`, and a
`uses_index_enum`-gated prelude class. Manifest delta is exactly the target,
which goes BUILDFAIL→PASS; a hand-patched `.cr` was byte-identical to CRuby
first. Counts at HEAD: **PASS 1,809 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 168 /
REFUSED 7,149**. Recorded in
`experiments/2026-11-10-array-index-blockless-enum.md`.

Status (iteration 889, 2026-11-10), superseded: **`first(n)`/`last(n)` — the Hash and Nil arms
(1 BUILDFAIL→PASS).** `test_poly_first_last_n` passes a
`Hash(String, Int64) | Nil` value as an ARGUMENT to the gated `sp_arr_head`
helper, so the maybe-nil RECEIVER path never applies and Crystal instantiates the
untyped parameter with the union, where `first` has no `nil` member. The helper
text is now a `case a`: `sp_arr_head` answers a Hash's `[k, v]` pairs
(`Enumerable#first`) and raises Ruby's `undefined method 'first' for nil`;
`sp_arr_tail` raises Ruby's `… for nil` / `… for an instance of Hash` (a first
attempt gave the tail a Hash arm answering the pairs, which the CRuby probe
disproved — `Enumerable` has no `last`). The emit site also sets
`uses_no_method_error` so the class is defined. Manifest delta is exactly the 21
programs that emit the helper; all 21 re-run (18 PASS / 3 BUILDFAIL) with the
target the only transition. Counts at HEAD: **PASS 1,808 / DIFF 31 / EXITDIFF 2 /
BUILDFAIL 169 / REFUSED 7,149**. Recorded in
`experiments/2026-11-10-first-last-count-arms.md`.

Status (iteration 888, 2026-11-10), superseded: **Time's Rational-valued readers and Time
element reads (2 BUILDFAIL→PASS).** The BUILDFAIL survey's last un-parked
cluster. Two gaps: the Time field arms require a statically Time receiver, and
an element read of a container literal (`a001[0]`, `h003[:k]`) is `TY_UNKNOWN`,
so even `tv_sec` (long spelled `to_unix`) never fired there — the new
`cr_time_lit_all`/`cr_expr_is_time_elem` accept such a read, gated on EVERY
element of the literal being `TY_TIME`; and `to_r`/`subsec` answer a Rational,
which Crystal has no type for, so the `uses_time_rational`-gated prelude
appends a small `SpRational` (`inspect` `(n/d)`, `to_s` `n/d`) with
`sp_rat_make`/`sp_time_to_r`/`sp_time_subsec` (Integer 0 for a whole second, as
Ruby 4.0 answers). Both targets were hand-patched byte-identical to CRuby
first. Manifest delta is exactly 3 programs (the two targets and
`test_time_in_container`, whose `b[0].to_f` now takes the field arm; re-run,
still byte-identical). Gate green. Counts at HEAD: **PASS 1,807 / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 170 / REFUSED 7,149**. Recorded in
`experiments/2026-11-10-time-rational-readers.md`.

Status (iteration 887, 2026-11-10), superseded: **the nil-gap model on an
ALIASED local (1 DIFF→PASS).** `b = a.each_slice(2) { }` answers `a` ITSELF in Ruby and the
emitter already spelled that value `a.tap { … }`, but then wrapped it in
`sp_nilable(a)` — a COPY (`a.map { … }`) — so the gap store `b[5] = 9` grew the
copy while `a` kept three elements (`test_nil_narrowing_flag_window` printed
three booleans where CRuby prints six). A hand-patch proved the model first (the
widened ROOT `([1,2,3] of Int64?)`, the identity spelling and the existing
`sp_arr_gap_store` are byte-identical to CRuby). `cr_scan_gap_arrays` now follows
the alias: when a local's only write is a self-returning iterator call
(`cr_iter_returns_self`) with a block over a local whose own only write is an
array literal, the ROOT is pinned for the widened element type (its literal
decides `T?`) and the alias is pinned into `gap_arrays` (its store takes the gap
helper) and into the new `gap_aliases` set, which keeps its declaration the plain
identity instead of the copy; the hole is proven on the name the program writes
and the length comes from the root. `cr_gap_read_ok` gained the arms that make a
widened local's reads admissible: a self-returning block iterator's receiver is
the array itself, an array query (`size`/`length`/`empty?`) or nil predicate
(`is_a?`/`kind_of?`/`instance_of?`/`nil?`) on the value tolerates nil, and a
local element read recurses into the `[]` call's own consumption. One trap was
measured and corrected: the ivar element-read arm RETURNS its recursion, so
generalising it to locals intercepted `a[1] == nil` before the comparison arm and
turned the baselined PASS `test_user_eq_on_nil_slot` into a named refusal; the
local form therefore only ADDS an acceptance and falls through otherwise.
Manifest delta is exactly the target (2,009 emitted / 7,150 refused, totals
unchanged) and a 5-program gap-model subset (the target,
`test_user_eq_on_nil_slot`, `test_or_default_never_nil`,
`test_array_literal_range_past_end`, `test_massign_underfill_nil`) reports five
PASS. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,805 / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 172 / REFUSED 7,149**; the target's inventory row is
removed at adoption. Recorded in `experiments/2026-11-10-gap-alias-local.md`.

Status (iteration 886, 2026-11-10), superseded: baseline restore of the two
oracle-drift regressions (`Math.lgamma`'s negative-pole sign, `sp_lgamma_sign`
now `return -1 if f == x`; Ruby 4.0.9 answers -1 at every negative integer pole
including -0.0). Full paragraph in `docs/internals/crystal-backend.md`
(iteration 886) and `experiments/2026-11-10-lgamma-sign-baseline-restore.md`.

## NEXT
Take `test_array_fill_incompatible` (baseline BUILDFAIL): its first line,
`p [1, 2, 3, 4, 5].fill("x", 1, 2)`, reaches Crystal's native
`Array(Int64)#fill` (error: `expected argument #1 to 'Array(Int64)#fill' to be
Int64, not String`) because the `odd_fill` gate routes only offsets/lengths,
not a VALUE whose kind differs from the element type. Ruby mixes the value in
and the array's contents become mixed; the expected answer is
`[1, "x", "x", 4, 5]`, and the file's five lines cover the positional span, a
Range span, an all-compatible typed fill, an IN-PLACE local fill (`a.fill("y",
2, 1)` then `p a`) and a `%w[]` fill.

Measure first (cheapest discriminating probe in `/tmp/exp/arrfill/`):
1. What the emitter emits for each of the five lines today (grep the `.cr`).
2. Whether iteration 880's fresh-array widening vocabulary
   (`cr_recv_is_fresh_array` / `uses_widen_boxed` / `sp_boxed_arr`) can carry
   the RESULT: a boxed `Array(SpValue)` with `sp_box`ed literals, filled by a
   new gated `sp_arr_fill_boxed` (Ruby's value can be any kind, so the store
   must box or the carrier must be `SpValue`). That is expected to settle the
   three literal-receiver lines.
3. The IN-PLACE line needs the LOCAL's declared element type widened at its
   binding (the fresh-literal `a = [...]` plus the later `a.fill("y", …)`),
   which is the same scan `cr_scan_array_store_boxing` does for `[]=`; measure
   whether extending it to a `fill` with a foreign value is enough or needs
   the boxed-container model.
Expected gain 1 BUILDFAIL→PASS if all five lines land; if the in-place half
needs the boxed-container model, park the whole rung with the measurement
(no partial emission change that leaves a wrong answer) and take
`io_sync_assign_value` next (its own measurement first: the assignment's VALUE
answer, a `public_send(:sync=)` dispatch, and a boxed receiver — likely
multi-seam).

> Measured and PARKED at iteration 900: `test_float_range_index_boxed` needs
> the emitted-union member / boxed-container model for its `c[x] = [9]` line
> (an `Int | Range` index into `Array(Int64)`); the read half alone buys
> nothing — see BLOCKERS.md and
> `experiments/2026-11-11-float-range-index-parked.md`.
> Measured and PARKED at iteration 899: `test_int_step_blockless_enumerator`
> needs an `SpIntEnum` value model (a Crystal `Iterator` is single-use and
> unlabelled, so `next`/`peek`/`size`/`to_a`/the `#<Enumerator: …>` label all
> diverge once the five build seams are hand-patched) — see BLOCKERS.md.

Fresh frontier measurement (2026-11-11, iteration 900, over the 158 BUILDFAIL
rows of the adopted baseline): the sub-4 clusters are the `sp_box` kind
overload (4: `class_object_dispatch_order`, `issue_3187`, `regexp_hash_flags`,
`time_cmp_nilable_operand` — Time/class-value boxing, all parked on the
class-value / `SpValue` Raw union rungs), `Array(Int64)#<<` with a foreign kind
(2), `Hash#[]=` key/value kinds (5), `Pointer#copy_from` (2, the
`Array#concat` boxing family). The rest are singletons. Other measured
candidates for the following iterations, each needing its own measurement:
`io_sync_assign_value` (multi-seam), `hash_dig` (multi-seam: static key-kind
mismatch, no-dig TypeError, single key evaluation).
Already measured, do NOT re-measure (parked):
- `test_float_range_index_boxed`, `test_nilclass_bool_ops_conversions`,
  `test_embedded_nul_promoted_handle` (`Packed` + mutable-String model),
  `test_int_step_blockless_enumerator` (`SpIntEnum`).
- `test_boxed_dir_io_names`, `test_string_hash_alias_block_param_store`,
  `value_leaves_logic`, `Pointer#copy_from`, the boxed-hash `[]=` key/value
  kinds and `test_dup_untyped_index_write_shape` are the parked >= 2 clusters
  (union-member list / boxed-container model / nil-extension).
- `test_ruby_version_value` is oracle drift (`RUBY_VERSION` patch level).
