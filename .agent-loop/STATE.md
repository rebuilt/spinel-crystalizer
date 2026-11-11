# Loop state

Last updated: 2026-11-11 (iteration 897: `IO#read(nil)` reads the rest of the
stream — a gated `sp_io_read_may` arm — 1 BUILDFAIL→PASS)
Base commit: `d9f192324` (iteration 896; this commit adds 897)
Loop tooling (2026-11-10, this commit): the driver starts a FRESH session per
iteration and opens each turn with a HANDOFF block naming this file's `## NEXT`
item and the exact read ranges; the per-iteration status history moved to
`.agent-loop/state-archive.md`. Backend status is iteration 897.
Current milestone: **M3 — zero BUILDFAIL rows** (M1 closed at 1,047 PASS)
PASS **1,797** adopted from the driver's FULL run `20261110-091117` (taken at
the iteration-878 HEAD; `crystal_corpus_gate.sh` PASS with 0 regressions;
Crystal 1.19.1, the driver's PATH compiler). **1,816 at HEAD** (iterations 880,
881, 882, 883, 884, 885, 887, 888, 889, 890, 891, 892, 893, 894, 895, 896 and
897 landed after it; iteration 886
restored the two regressions the driver's run `20261110-191314` reported;
iteration 891 the nilable-Integer `case` and the nil-tolerant method-tail Array
read; iteration 892 `NilClass#rationalize`/`#to_r`; iteration 893 `to_str` on a
maybe-String receiver and the `String | SpStr` `prepend`/`insert` arms;
iteration 894 `bytesize` on a poly/union receiver and the runtime
String/Integer dispatch of a POLY append operand; iteration 895 a nil-tolerant
index read at a callee's receiver use; iteration 896 the class-name buffers are
sized and an oversize name is refused by name; iteration 897 `IO#read(nil)`
reads the rest of the stream through the gated `sp_io_read_may`); DIFF
**31** (0 fixable;
the inventory still carries the stale `test_nil_narrowing_flag_window` row,
removed at adoption); BUILDFAIL **160 at HEAD**; EXITDIFF 2; BUILDTIMEOUT 0;
REFUSED **7,150** (2,009 emitted). Corpus is
**9,159** programs. `test/crystal_corpus_baseline.txt` is re-baselined from run
`20261110-091117` (1,797 PASS) and is UNCHANGED since (no full run has been
adopted).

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
Take `test_bundle_file_a` (baseline BUILDFAIL): the freshest singleton of the
BUILDFAIL survey that looks like one seam — `File.binwrite(path, data)` has no
direct translation (`sp_io_write` covers the instance `write`, and the `sp_io_*`
helpers are all length/byte-oriented). Measure first:

```sh
bin/spinel --target crystal test/bundle_file_a.rb -S > /tmp/x/bf.cr
crystal build -o /tmp/x/bf.bin /tmp/x/bf.cr
```

and check whether the first error is only `binwrite` (then one gated helper
`sp_file_binwrite(path, data) : Int64` answering the byte count, beside
`sp_file_delete_many`) or a further seam. If it is multi-seam, park it and take
the next fresh singleton: `test_flock_nonblock_held` (`File::LOCK_EX`),
`test_comparator_block_arity` (Ruby's key-block arity for `sort`/`min`/`max`
plus an Int32 comparator), `test_block_local_shadow` (a Crystal name collision
in a block temp).

Fresh frontier measurement (2026-11-10, at the iteration-896 HEAD): of the 166
BUILDFAIL programs in run `20261110-215217`, **5 build now and 161 still fail**
(the run predates iterations 6–15). The still-failing first errors are dominated
by the parked families — Pointer `copy_from`, boxed-array/hash element kinds,
union-member dispatch — so the remainder is a singleton tail.
Already measured, do NOT re-measure (parked):
- `test_nilclass_bool_ops_conversions` is a FIVE-seam program (a nil-only local
  is pinned nilable so `to_a`/`to_h`/`to_c`/`&` all assert or fail, plus a
  `Complex` value the backend does not model) — see
  `experiments/2026-11-10-nilclass-bool-ops-parked.md`.
- `test_embedded_nul_promoted_handle` (the `Packed` stdlib-annotation
  collision) is NOT one seam: with `Packed` renamed to `Sp_Packed` by hand the
  next build error is `undefined method 'bytes' for SpStr` (the mutable-String
  model).
- `test_boxed_dir_io_names`, `test_string_hash_alias_block_param_store`,
  `value_leaves_logic`, `Pointer#copy_from`, the boxed-hash `[]=` key/value
  kinds and `test_dup_untyped_index_write_shape` are the parked >= 2 clusters
  (union-member list / boxed-container model / nil-extension).
- `test_ruby_version_value` is oracle drift (`RUBY_VERSION` patch level).

