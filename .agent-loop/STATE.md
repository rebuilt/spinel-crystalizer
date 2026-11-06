# Loop state

Last updated: 2026-11-06 (iteration 785: instance_variable_set dispatch — 5 gains)
Base commit: `9e378e36a` (iteration 784)
Current milestone: **M3 — zero BUILDFAIL rows** (M1 closed at 1,047 PASS)
PASS **1,696** adopted from `20261106-085643` (a delta over `20261106-073033`
that ran its 16 emission-changed programs; its 9 gains are exactly iterations
780–783: `test_string_param_or_arm_handle`, the four
`instance_variable_get` programs, the two engine-constant programs and the two
mutable-`dup`/index-store programs, plus two recorded REFUSED→BUILDFAIL
exposures). **1,701 at HEAD** (785 +5 after the run); DIFF
**32** (0 fixable, 26 structural / 6 environmental, **0 rows owed**; the run's
DIFF set matches the inventory exactly); BUILDFAIL
**223 at HEAD**; EXITDIFF 2; BUILDTIMEOUT 0; REFUSED **7,196 at HEAD**. Corpus
is **9,159** programs.

Status (iteration 785, 2026-11-06): **`instance_variable_set` over a class's
declared ivars (5 gains).**
`test_boxed_receiver_aliases` and siblings call `instance_variable_set(:@x, v)`
on a user-class receiver; Crystal's ivars are static and private. A pre-scan
records every literal-Symbol set (`g.ivar_set_names`) and marks the matching
declared ivar nilable when the value is a nil literal (the declaration consults
that set). Every emitted non-Struct class with such an ivar gets
`def sp_ivar_set(name : Symbol, val : SpValue) : SpValue` — a case unboxing
`val` to the slot's type (nilable slots take `(val.raw.nil? ? nil : …)`) and
answering `val`; top-level free overloads call it and a generic overload raises
NoMethodError. The call site emits `sp_ivar_set(recv, sym, sp_box(value))` only
for a receiver that may be a USER OBJECT, so a definite String/SpStr/container
keeps its previous refusal (the C backend's per-handle ivar table is not
modelled; `test_builtin_value_ivar_set` was measured to become a DIFF without
this gate). `x = x` on an already-bound local is emitted as a no-op. Manifest
delta 12 programs, all re-run: 5 gains (`test_boxed_receiver_aliases` and
`test_poly_ivar_fetch_block` BUILDFAIL→PASS;
`test_instance_variable_set_value_class`,
`test_issue_3227_reflection_reads` and `test_ivar_set_literal_nil_and_poly`
REFUSED→PASS) plus two recorded REFUSED→BUILDFAIL exposures; the rest held. No
PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest, inventory PASS at
32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,701
expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 223 expected / REFUSED 7,196**.
Recorded in `experiments/2026-11-06-ivar-set-dispatch.md`.

Status (iteration 784, 2026-11-06): **adopted driver run `20261106-085643`**
(delta over `20261106-073033`, ran 16 emission-changed programs;
`crystal_corpus_gate.sh` PASS with 1,696 PASS baselined, 0 regressions;
`crystal_diff_inventory.sh` PASS with the run's 32 DIFF programs matching the 32
inventory rows). Its transitions are exactly iterations 780–783:
`test_string_param_or_arm_handle`; `test_computed_ivar_get_direct`,
`test_computed_ivar_get_poly`, `test_computed_ivar_get_self`,
`test_poly_ivar_get_nil_bool`; `test_ruby_revision`,
`test_symbol_id2name_ruby_desc_minmax`; `test_issue_3172`,
`test_string_index_write_boxed` (all →PASS), plus the two recorded
REFUSED→BUILDFAIL exposures (`test_dup_untyped_index_write_shape`,
`test_ivar_reflection_object_wide_super`). Baseline and HEAD are both **PASS
1,696 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 226 / REFUSED 7,203**. Fast gate green
(`JOBS=12`). (The per-iteration BUILDFAIL/REFUSED arithmetic in 780–783 drifted
by two against the driver run; the run's counts are the adopted truth.)

Status (iteration 783, 2026-11-06): **mutable-String `dup` as a call argument
and a String|SpStr index store (2 gains).**
`test_issue_3172` fails on `f("hot".dup)` with `word[0] = "z"` and on
`c = word.dup; c[i] = "z"`. Three seams were measured: the mutability scan only
recognised `dup` of an already-SpStr receiver (Ruby's `dup` of a literal is
mutable); the marked `String | SpStr` parameter still received the immutable
`"hot".dup()` argument; and an index store on `String | SpStr` fell into the
generic `sp_hash_store_any`, whose `else` arm does not compile for String. The
fixes: `cr_scan_is_spstr_d` treats `dup`/`clone` of a String/StrBuf as mutable;
`cr_emit_arg1` passes `SpStr.new(<recv>)` for a dup argument of a marked
parameter; an index store on a may-be-SpStr receiver goes through
`sp_spstr_store_or` before the poly-hash-param arm (SpStr stores in place, an
immutable String raises the frozen message, Hash/Array keep
`sp_hash_store_any`, nil raises NoMethodError); and the local `dup`-to-SpStr
binding accepts a POLY parameter receiver (`SpStr.new((recv).to_s)`) when the
local is mutated. Manifest delta 5 programs, all re-run: `test_issue_3172`
BUILDFAIL→**PASS** and `test_string_index_write_boxed` REFUSED→**PASS**,
byte-identical to CRuby; one recorded REFUSED→BUILDFAIL exposure
(`test_dup_untyped_index_write_shape`); two held. No PASS regression, no new
DIFF. Gate green (`JOBS=12`; manifest, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,696 expected / DIFF 32
/ EXITDIFF 2 / BUILDFAIL 224 expected / REFUSED 7,205**. Recorded in
`experiments/2026-11-06-mutable-dup-arg-and-store.md`.

Status (iteration 782, 2026-11-06): **the RUBY_* engine constants a program
reads are defined once, gated on use (2 BUILDFAIL→PASS).**
`test_symbol_id2name_ruby_desc_minmax` (`undefined constant RUBY_DESCRIPTION`)
and the sibling `test_ruby_revision` failed because the Crystal emitter defined
none of the engine constants the C backend answers. A pre-scan collects the
`RUBY_*`/`RUBY_PATCHLEVEL` names the program READS and does not itself write
(`g.engine_consts`), and the helper section emits one Crystal constant per
collected name with the C backend's values. `RUBY_VERSION`/`RUBY_ENGINE_VERSION`
are deliberately skipped: this host's oracle Ruby is 4.0.6 while the C backend's
`SP_RUBY_VERSION` is 4.0.7, and a program that PRINTS the value
(`test_ruby_version_value`) was measured to turn from BUILDFAIL into an
oracle-drift DIFF, so it keeps its BUILDFAIL. Manifest delta exactly 2 programs,
both re-run: the two targets BUILDFAIL→**PASS**, byte-identical to CRuby. No
PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest, inventory PASS at
32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,694
expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 224 expected / REFUSED 7,207**.
Recorded in `experiments/2026-11-06-engine-constants.md`.

Status (iteration 781, 2026-11-06): **`instance_variable_get` through a
per-class reader and a union overload (4 gains).**
`test_poly_ivar_get_nil_bool` calls `instance_variable_get(:@flag)` on a `K | S`
union; Crystal's ivars are private, so no common method exists. Ruby's semantics
were measured first: the ivar answers when set (nil when unset), and a STRUCT's
members are NOT ivars (`S.new(1).instance_variable_get(:@flag)` is nil while
`K.new(false)` answers false). Crystal's overload resolution DOES dispatch on a
union argument member by member (verified), so: a pre-scan sets
`g.uses_ivar_get` before class emission; every emitted non-Struct class with
ivars (own or non-Struct ancestors) gets
`def sp_ivar_get(name : Symbol) : SpValue` — a case over its ivar names
answering `sp_box(@ivar)`, `SpValue.new(nil)` otherwise; top-level free
overloads `sp_ivar_get(v : <Class>, name : Symbol)` call that reader and a
generic `sp_ivar_get(v, name : Symbol)` answers nil for every other kind. The
call site emits `sp_ivar_get(recv, sym)`. Manifest delta 7 programs, all
re-run: 4 gains — `test_computed_ivar_get_direct` and
`test_computed_ivar_get_self` (REFUSED→PASS), `test_computed_ivar_get_poly` and
`test_poly_ivar_get_nil_bool` (BUILDFAIL→PASS) — plus one recorded
REFUSED→BUILDFAIL exposure (`test_ivar_reflection_object_wide_super`);
`test_poly_ivar_fetch_block` (needs `instance_variable_set` on a dynamic name)
and `test_poly_ivar_slice_bound` held BUILDFAIL. No PASS regression, no new
DIFF. Gate green (`JOBS=12`; manifest, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,692 expected / DIFF 32
/ EXITDIFF 2 / BUILDFAIL 226 expected / REFUSED 7,207**. Recorded in
`experiments/2026-11-06-ivar-get-dispatch.md`.

Status (iteration 780, 2026-11-06): **`<<` through a hash/array element that may
be a mutable String or nil (1 BUILDFAIL→PASS).**
`test_string_param_or_arm_handle` fails on
`h = { k: (s || nil) }; h[:k] << "!"` with a `String | SpStr` parameter: the
element read's Crystal type is `SpStr | Nil`, where Ruby appends through the
shared handle and raises `NoMethodError: undefined method '<<' for nil` for nil.
A first attempt widened the GENERAL `cr_value_may_spstr`
(parens/statements/`||`/SpStr parameters); that changed 54 programs and
regressed 5 PASSes (e.g. `test_issue_3227_container`, where `[a, "z", 1]` makes
`1 << x` a bit SHIFT) plus two DIFFs, so it was narrowed. A dedicated
`cr_shovel_recv_may_spstr` recognises the exact receiver shape — an index read of
a local whose only write is a hash/array literal whose values are all
stringish/Nil in the emitted union (a non-string scalar element declines) and at
least one value may be a mutable String (through parens/statements and
`||`/`&&`, with a `String | SpStr` parameter arm). The `<<` is emitted as a
single-evaluation `case`: `when Nil` raises Ruby's NoMethodError, else
`sp_str_shovel(value, arg)`. Manifest delta 2 programs, both re-run: the target
BUILDFAIL→**PASS**, byte-identical to CRuby;
`test_string_returned_arg_stored_unaffected` held PASS. No PASS regression, no
new DIFF. Gate green (`JOBS=12`; manifest, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,688 expected / DIFF 32
/ EXITDIFF 2 / BUILDFAIL 229 expected / REFUSED 7,208**. Recorded in
`experiments/2026-11-06-shovel-maybe-spstr-element.md`.

Status (iteration 779, 2026-11-06): **adopted driver run `20261106-073033`**
(delta over `20261106-063737`, ran 231 emission-changed programs;
`crystal_corpus_gate.sh` PASS with 1,687 PASS baselined, 0 regressions;
`crystal_diff_inventory.sh` PASS with the run's 32 DIFF programs matching the 32
inventory rows). Its transitions are exactly the 4 measured gains of iterations
775, 776, 777 and 778, with no exposures or regressions:
`test_poly_dispatch_hash_param_variant`, `test_boxed_dir_inspect`,
`test_nil_free_method_version`, `test_sleep_return_value` (all
BUILDFAIL→PASS). Baseline and HEAD are both **PASS 1,687 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 230 / REFUSED 7,208**. Fast gate green (`JOBS=12`).

Status (iteration 778, 2026-11-06): **Kernel#sleep answers the Integer seconds
slept (1 BUILDFAIL→PASS).**
`test_sleep_return_value` fails on `sleep(0) + 5` / `sleep(0.0)`: Ruby's
`Kernel#sleep` returns the Integer number of seconds slept (measured:
`sleep(0)` → 0, `sleep(0.0)` → 0, `sleep(0.1)` → 0, `sleep(1.0)` → 1), while
Crystal's `sleep` returns Nil. A one-argument `sleep` with no block — bare or
through a `Kernel`/`::Kernel` receiver — is now emitted as `sp_sleep(arg)`. The
helper sleeps for `arg.seconds`, measures with `Time.instant`, answers the
truncated elapsed seconds, raises `ArgumentError: time interval must not be
negative` for a negative duration and `TypeError: can't convert X into time
interval` for a non-Number. Manifest delta 2 programs, both re-run: the target
BUILDFAIL→**PASS**, byte-identical to CRuby; `test_sleep_poly_arg` held PASS.
No PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest, inventory PASS
at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,687
expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 230 expected / REFUSED 7,208**.
Recorded in `experiments/2026-11-06-sleep-return-value.md`.

Status (iteration 777, 2026-11-06): **a compound arithmetic assignment on a
nilable Integer ivar answers Ruby's nil semantics (1 BUILDFAIL→PASS).**
`test_nil_free_method_version` fails on `@timer -= @rate`: the emitter declares
a nilable ivar `@timer : Int64?` but emits the compound form unchanged, which
Crystal rejects on the nilable left side. The method's other operations already
insert `.not_nil!`; at runtime only the FIRST one (before `reset`) meets nil,
where CRuby answers `NoMethodError: undefined method '-' for nil` (class and
message are both printed), and `.not_nil!` would raise NilAssertionError with a
different message. The `InstanceVariableOperatorWriteNode` arm now expands a
compound `+ - * / % &` on a NILABLE `TY_INT` ivar to
`@x = sp_nilint_op(@x, val, "op")`; the helper raises Ruby's NoMethodError for a
nil receiver (`nil & 7` is the coerced `TypeError: nil can't be coerced into
Integer` instead), Ruby's TypeError for a nil operand, and otherwise answers the
Integer arithmetic with floor division for `/`. Manifest delta exactly one
program: the target BUILDFAIL→**PASS**, byte-identical to CRuby. No PASS
regression, no new DIFF. Gate green (`JOBS=12`; manifest, inventory PASS at 32
rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,686
expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 231 expected / REFUSED 7,208**.
Recorded in `experiments/2026-11-06-nilable-ivar-opassign.md`.

Status (iteration 776, 2026-11-06): **a method Dir does not define raises
Ruby's NoMethodError instead of failing the build (1 BUILDFAIL→PASS).**
`test_boxed_dir_inspect` calls a method Dir does not define inside a rescue and
prints the message; Crystal refused to build, while Ruby answers
`NoMethodError: undefined method 'no_such_method' for an instance of Dir`
(verified against the system Ruby). Every other line already worked (the Dir
read from a mixed array, the typed `#<Dir:PATH>` inspect, `class Dir`, the
array/hash renders, the close/rmdir tail). `cr_dir_known_method` lists Ruby's
Dir own methods plus the Enumerable/Object surface it inherits; a call on a
Dir-typed receiver (directly, or through a local whose single write folds to the
selected element — `cr_local_folded_elem_ty`, since `d = [h, 0][0]` is emitted
`d = h`) whose name is not a program method and not in that list is emitted as
`raise SpNamedError.new("NoMethodError", "undefined method '<name>' for an
instance of Dir")`. Manifest delta exactly one program: the target
BUILDFAIL→**PASS**, byte-identical to CRuby. No PASS regression, no new DIFF.
Gate green (`JOBS=12`; manifest, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD: **PASS 1,685 expected / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 232 expected / REFUSED 7,208**. Recorded in
`experiments/2026-11-06-dir-undefined-method.md`.

Status (iteration 775, 2026-11-06): **one-argument boxed dispatch, boxed Integer
readers, and boxed comparisons (1 BUILDFAIL→PASS).**
`test_poly_dispatch_hash_param_variant` raised at run time ("undefined method
'walk' for an instance of SpBox(Branch)"): the per-class boxed dispatch had arms
only for zero-argument methods. `cr_emit_sp_box_send_overload` now also emits
one-argument arms for a method with exactly one REQUIRED positional parameter
whose analyzer type has a box→value spelling (scalar unbox functions, a user
class via `sp_unbox_as(args[0], Class)`, or poly containers `Array(SpValue)` /
`Hash(K, SpValue)`), with a per-arm `args.size` check; zero-arg arms keep the old
global guard when a class has no one-arg arm, so most existing programs emit
byte-identically. Two additive runtime gaps were closed: a boxed
`length`/`size`/`bytesize`/`ord` call is unboxed to Int64 unless a program
method of that name exists, and `sp_send_any` answers those readers for a boxed
String/Symbol raw; `sp_cmp_any` unwraps `SpValue` operands before its kind
dispatch. Manifest delta 227 programs, ALL re-run: the target BUILDFAIL→**PASS**,
byte-identical to CRuby (walk dispatch, Integer sum, sorted boxed keys); the
other 226 held. No PASS regression, no new DIFF. Gate green (`JOBS=12`;
manifest, inventory PASS at 32 rows, ledger agree=108 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,684 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 233
expected / REFUSED 7,208**. Recorded in
`experiments/2026-11-06-one-arg-boxed-dispatch.md`.

Status (iteration 774, 2026-11-06): **adopted driver run `20261106-063737`**
(delta over `20261106-054403`, ran 4 emission-changed programs;
`crystal_corpus_gate.sh` PASS with 1,683 PASS baselined, 0 regressions;
`crystal_diff_inventory.sh` PASS with the run's 32 DIFF programs matching the 32
inventory rows). Its transitions are exactly the 4 measured gains of iterations
769, 770, 772 and 773, with no exposures or regressions:
`test_boxed_range_user_iterator`, `test_boxed_split_regexp_limit`,
`test_issue_2924`, `test_poly_str_delete_chain` (all BUILDFAIL→PASS). Baseline
and HEAD are both **PASS 1,683 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 234 / REFUSED
7,208**. Fast gate green (`JOBS=12`).

Status (iteration 773, 2026-11-06): **a selected ARRAY literal read is cast
when it is a call's receiver (1 BUILDFAIL→PASS).**
`test_boxed_range_user_iterator` fails on `[[5, 6], "x"][0].map { |v| v + 1 }`:
the inline mixed-literal read casts scalar/object/hash elements, but a selected
ARRAY literal was left uncast because the first attempt also cast a LOCAL's
selected array, which built `test_combination_each_spread_value` and exposed its
`combination`/`permutation` self-return DIFF. `cr_fresh_literal_elem_ty` now
casts a selected ArrayNode when the index READ is directly a CallNode's receiver
(its parent is that call) and the call is not `combination`/`permutation`/
`repeated_combination`/`repeated_permutation`; a read bound to a local stays
uncast. Manifest delta exactly one program: the target BUILDFAIL→**PASS**,
byte-identical to CRuby (the user `Bag#each/#map`, Range `each/map/select`,
endless range, and the mixed-array `map`). No PASS regression, no new DIFF. Gate
green (`JOBS=12`; manifest, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD: **PASS 1,683 expected / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 234 expected / REFUSED 7,208**. Recorded in
`experiments/2026-11-06-inline-array-elem-cast.md`.

Status (iteration 772, 2026-11-06): **an empty `[]` returned beside a method's
object-array tail takes that class (1 BUILDFAIL→PASS).**
`test_poly_str_delete_chain`'s `Texture.load_all` answers `[]` early
(`return [] unless data`) and a two-element Texture array at its tail. The early
return emitted `Array(SpValue).new`, so Crystal typed the method's return as
`Array(SpValue) | Array(Texture)`, the caller's `.each` block bound the element
as `SpValue`, and `t.name` had no receiver type. The analyzer's return pin gives
nothing here, so `cr_ret_empty_array_class` takes the class from the method's
TAIL literal: an empty ArrayNode that is a `return` argument in a method whose
body tail is a non-empty ArrayNode with every element the same user class is
emitted `Array(<class>).new`. Manifest delta 2 programs, both re-run: the target
BUILDFAIL→**PASS**, byte-identical to CRuby (including the nil-stripping
`delete`/`upcase`/`map(&:name)` chain); `test_poly_dispatch_hash_param_variant`
held BUILDFAIL (its remaining seam is one-argument boxed dispatch). No PASS
regression, no new DIFF. Gate green (`JOBS=12`; manifest, inventory PASS at 32
rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,682
expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 235 expected / REFUSED 7,208**.
Also measured and reverted: unboxing a boxed `.length`/`.size` answer (it
altered only `test_poly_dispatch_hash_param_variant`, which stays BUILDFAIL).
Recorded in `experiments/2026-11-06-empty-return-object-array.md`.

Status (iteration 771, 2026-11-06): **adopted driver run `20261106-054403`**
(delta over `20261106-044122`, ran 82 emission-changed programs;
`crystal_corpus_gate.sh` PASS with 1,679 PASS baselined, 0 regressions;
`crystal_diff_inventory.sh` PASS with the run's 32 DIFF programs matching the 32
inventory rows). Its transitions are exactly the 7 measured gains of iterations
764–767, with no exposures or regressions:
`test_boxed_range_percent`, `test_poly_append_reader_no_args`,
`test_poly_binop_arm_fills_default`, `test_poly_reader_box_key`,
`test_safe_nav_array_returning`, `test_step_noarg_boxed_recv`,
`test_user_method_shared_builtin_name` (all BUILDFAIL→PASS). Post-run
iterations 769 (+1) and 770 (+1) put HEAD at **PASS 1,681 / DIFF 32 / EXITDIFF 2
/ BUILDFAIL 236 / REFUSED 7,208**. Fast gate green (`JOBS=12`).

Status (iteration 770, 2026-11-06): **a multi-assign from a call whose body is
one array literal takes the element types (1 BUILDFAIL→PASS).**
`test_issue_2924` does `total, chosen = k` and `s, n = pair`, where `k`/`pair`
are zero-argument methods whose whole bodies are array literals. The
non-literal-RHS multiple-assignment arm reads each target through
`sp_masgn_at`, whose answer is the array's element union, so `chosen.sum` and
`s.upcase` had no single receiver type. `cr_call_literal_array` resolves a
zero-argument self/bare call to a user method whose single body expression is an
ArrayNode; every in-range target of a MIXED literal is then emitted
`sp_masgn_at(tmp, i).as(T)` instead of the union plus `.not_nil!`.
`cr_masgn_elem_cast` maps a scalar kind directly, wraps an array element's
mapped kind in `Array(…)`, reads a nested array literal's own element type
(`cr_lit_array_ty`) when the analyzer left it poly, and uses a hash literal's own
key/value kinds. Manifest delta exactly one program: the target
BUILDFAIL→**PASS**, byte-identical to CRuby (`5`, `[[1, 2, 3], [4, 5, 6]]`, `9`,
`"A"`, `8`). No PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest,
inventory PASS at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,681 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 236 expected /
REFUSED 7,208**. Recorded in
`experiments/2026-11-06-masgn-call-literal-cast.md`.

Status (iteration 769, 2026-11-06): **a regexp `split` on a mutable-String
element read from a mixed array (1 BUILDFAIL→PASS).**
`test_boxed_split_regexp_limit` reads `s = [+"a1b22c333d", 1][0]` through
`sp_mut_index` (value `Int64 | SpStr`) and splits with a REGEXP separator; the
regexp-split arm required a definite `TY_STRING` receiver, so the call fell to
`s.split(...)` on the union. The union-dispatch model already used for split
with a STRING separator now covers the regexp separator too: a
single-evaluation `case` over the receiver with `when String` / `when SpStr`
(`.to_s`) arms calling `sp_regex_split`, and an else arm raising Ruby's
NoMethodError through `SpNamedError`. Manifest delta exactly one program: the
target BUILDFAIL→**PASS**, byte-identical to CRuby (all split forms, limits
2/-1/0, captures, `//`, regexp local). No PASS regression, no new DIFF. Gate
green (`JOBS=12`; manifest, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD: **PASS 1,680 expected / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 237 expected / REFUSED 7,208**. Recorded in
`experiments/2026-11-06-regexp-split-union.md`.

Status (iteration 768, 2026-11-06): **adopted driver run `20261106-044122`**
(a delta run over `20261106-005648`, whose prelude change re-ran all 1,950
emitted programs; `crystal_corpus_gate.sh` PASS with 1,672 PASS baselined, 0
regressions; `crystal_diff_inventory.sh` PASS with the run's 32 DIFF programs
matching the 32 inventory rows). Transitions vs the old baseline: **12
BUILDFAIL→PASS** (`test_boxed_range_iterators`, `test_boxed_symbol_id2name_user`,
`test_class_const_defined`, `test_exception_accessor_dispatch_same_name`,
`test_members_reopened_builtin_cmethod`, `test_object_method_poly_receiver`,
`test_poly_face_nilable_param`, `test_poly_string_length_chars`,
`test_poly_struct_long_class_name_aset`, `test_poly_walk_array_kinds`,
`test_split_nil_poly_receiver`, `test_string_split_empty_separator_limit`) and
**4 REFUSED→BUILDFAIL exposures** (`test_boxed_split_regexp_limit`,
`test_paren_arg_fresh_element_shared`,
`test_share_strings_boxed_fresh_array_element_arg`,
`test_symbol_id2name_ruby_desc_minmax`). No PASS regression. The two passes
recorded as "latent" at 762–763 (`test_split_nil_poly_receiver`,
`test_boxed_range_iterators`) were already inside this run, so the HEAD count is
reconciled to **1,679** (**764 +1, 765 +4, 766 +1, 767 +1** after the run):
PASS **1,679**, DIFF **32**, EXITDIFF **2**, BUILDFAIL **238**, REFUSED
**7,208**. Fast gate green (`JOBS=12`).

Status (iteration 767, 2026-11-06): **a zero-argument `step` on a numeric union
is one typed endless iterator (1 BUILDFAIL→PASS).**
`test_step_noarg_boxed_recv` takes `n = pick(0)` (an `Int64 | Float64` union),
so Crystal's zero-argument `step` produces two StepIterator instantiations and
`.lazy` has no single receiver type — and Crystal's Iterator has NO `lazy`
method at all (measured: `(1..).step(1).lazy` fails even for one type). A
zero-argument `step` on a poly/union receiver now emits `sp_step0(recv)`: a
`SpStep0` class including `Iterator(Int64 | Float64)` whose `next` walks by one,
whose `size` is `Float64::INFINITY` (Ruby's Enumerator#size) and whose `take(n)`
materializes Crystal's lazy `first(n)`. `.lazy` on a zero-argument `step` call
is emitted as identity (Crystal's `Iterator#map` is already lazy). Manifest
delta exactly one program: the target BUILDFAIL→**PASS**, byte-identical to
CRuby (`[3, 4, 5]`, `Infinity`, `[6, 8]`, `[3, 4]`, `3`, `4`, `[1.5, 2.5,
3.5]`). No PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest,
inventory PASS at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,681 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 237 expected /
REFUSED 7,208**. Recorded in
`experiments/2026-11-06-zero-arg-step-iterator.md`.

Status (iteration 766, 2026-11-06): **Range#% is Range#step, with Ruby's
coercion errors (1 BUILDFAIL→PASS).**
`test_boxed_range_percent` takes a Range out of a mixed array and applies `%`.
CRuby's answers were captured first: `%` is `step` (a negative step → `[]`), a
zero step raises ArgumentError `"step can't be 0"`, and a String/nil step raises
TypeError `"… can't be coerced into Integer"`. Crystal's `Range#step` answers
the same values but raises `"Zero step size"` and does not compile a String/nil
step. The receiver reaches the emitter as a TY_POLY union in two shapes whose
Crystal value is already a Range: a local whose single write is the folded
`[(1..10), 5][0]` read (`cr_local_folded_range`, related to a block's read by
subtree containment) and the inline `[(1...10), 5][0] % 3` read
(`cr_fresh_read_range`). Both now emit `sp_range_pct(recv, arg)`, which raises
Ruby's two TypeError texts and `step can't be 0` and otherwise answers
`Range#step(n).to_a`. Manifest delta exactly one program: the target
BUILDFAIL→**PASS**, byte-identical to CRuby (all twelve lines, error classes and
messages included). No PASS regression, no new DIFF. Gate green (`JOBS=12`;
manifest, inventory PASS at 32 rows, ledger agree=108 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,680 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 238
expected / REFUSED 7,208**. Recorded in
`experiments/2026-11-06-range-percent-step.md`.

Status (iteration 765, 2026-11-06): **the plain-class local-literal cast rung:
SpStr hash keys and boxed equal? (4 BUILDFAIL→PASS).**
`test_poly_reader_box_key`'s two seams: (1) `env[node.name]` missed because the
reader is emitted `String | SpStr` while the analyzer types it String; Crystal's
`Hash#[]?` is UNTYPED, hashes the SpStr identically and compares it by identity,
where Ruby compares content. A hash index read with a String-ish key now converts
a run-time SpStr with `to_s` through a single-evaluation `case`. (2)
`kept[2].equal?(...)` on a boxed receiver routed `.equal?` through the boxed
dispatch, which has no arm and raised at run time; it now goes through
`sp_ident`, which sees through one boxed side. With those, the local-literal
cast accepts every user-object element (the structural-mutation guard stays).
Manifest delta 77 programs, ALL re-run: 4 BUILDFAIL→**PASS**
(`test_poly_append_reader_no_args`, `test_poly_binop_arm_fills_default`,
`test_poly_reader_box_key`, `test_user_method_shared_builtin_name`), the other
73 held; no PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest,
inventory PASS at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,679 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 239 expected /
REFUSED 7,208**. Recorded in
`experiments/2026-11-06-plain-class-local-cast-rung.md`.

Status (iteration 764, 2026-11-06): **`.first`/`.last` of a known-empty array
literal is nil at emission time (1 BUILDFAIL→PASS).**
`test_safe_nav_array_returning` writes `empty = []` (emitted
`Array(SpValue).new`) and `empty.first&.keys`; Crystal type-checks the
safe-navigation block body even though the array is empty, so `v.keys` on
`SpValue` fails to build. `cr_emit_call_special` folds zero-argument
`first`/`last` to `nil` when the receiver is an inline empty ArrayNode or a
local whose only write is an empty array literal (`cr_local_literal_array`
already refuses a local indexed-into or structurally mutated in the same
scope). Manifest delta 3 programs, all re-run: the target BUILDFAIL→**PASS**,
byte-identical to CRuby; `test_array_first_last_empty` and
`test_string_alias_accessor_read` held PASS. No PASS regression, no new DIFF.
Gate green (`JOBS=12`; manifest, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD: **PASS 1,675 expected / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 243 expected / REFUSED 7,208**.

Measured but NOT landed this turn: a mutable-`SpStr` hash-key read misses
(`h[s.name]` → nil; Crystal's untyped `Hash#[]?` hashes the SpStr identically
but compares by identity). A runtime `case key when SpStr then key.to_s else
key end` fixes the minimal repro, but the manifest delta was ZERO corpus
programs. It is the prerequisite for widening iteration 763's local-literal
cast to plain-class elements (measured 3 gains but exposed
`test_poly_reader_box_key` as a DIFF whose `node.name` key travels through a
UNION receiver reader, which the narrow detection misses; it also dies on a
boxed `equal?`). Recorded in
`experiments/2026-11-06-empty-array-first-last-fold.md`.

Status (iteration 763, 2026-11-06): **a Struct element read from a
literal-assigned local carries its own type (1 BUILDFAIL→PASS).**
`test_poly_struct_long_class_name_aset` writes
`rows = [WidgetMeasurement.new(1, 2), {0 => 0}]` and reads `rows[0].width`.
`cr_fresh_literal_elem_ty` now resolves a local whose ONLY write is an
ArrayNode (`cr_local_literal_array`) and casts a constant-index read to the
selected element's type. Gated to a local never indexed-into or structurally
mutated in the same scope (`[]=`, `<<`, `push`, `pop`, `delete`, `fill`,
`map!`, `sort!`, ...) and to a STRUCT element: widening to every user-object
element measured four gains but newly exposed `test_poly_reader_box_key` as a
DIFF (it builds for the first time; its boxed `node.name` arm answers
differently and then dies on `equal?`). Manifest delta 2 programs, both
re-run: the target BUILDFAIL→**PASS**, byte-identical to CRuby, and
`test_poly_append_reader_no_args` held BUILDFAIL. No PASS regression, no new
DIFF. Gate green (`JOBS=12`; manifest, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). `test_boxed_range_iterators` was measured as a
LATENT PASS at the base commit. Counts at HEAD: **PASS 1,674 expected / DIFF
32 / EXITDIFF 2 / BUILDFAIL 244 expected / REFUSED 7,208**. Recorded in
`experiments/2026-11-06-local-literal-struct-read-cast.md`.

Status (iteration 762, 2026-11-06): **`Object.new` is a Reference subclass when
the program reopens Object (1 BUILDFAIL→PASS).**
`test_object_method_poly_receiver` reopens Object with `kind`/`tag` and then
instantiates it; Crystal's `Object` is abstract and cannot be instantiated, and
a direct subclass fails on the abstract `==`/`to_s(io)`. `class SpRbObject <
Reference` compiles, IS an Object (`is_a?(Object)` true) and inherits the
reopened Object instance methods. The no-argument `Object.new` is emitted as
`SpRbObject.new()` (appended only when used) ONLY when the program declares a
`class Object` body; widening it unconditionally was measured to turn three
REFUSED programs into DIFFs (`test_issue_3017`,
`test_poly_object_default_render`, `test_ruby_engine_guarded_return`), which
print/compare/reflect a bare `Object.new`. Manifest delta exactly one program:
the target BUILDFAIL→**PASS**, byte-identical to CRuby; no PASS regression, no
new DIFF. Gate green (`JOBS=12`; manifest, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). This turn also measured
`test_split_nil_poly_receiver` as a LATENT PASS at the base commit (its emission
did not change in 757–761); it was baselined BUILDFAIL. Counts at HEAD: **PASS
1,672 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 246 expected / REFUSED
7,208**. Recorded in `experiments/2026-11-06-object-new-reference-subclass.md`.

Status (iteration 761, 2026-11-06): **a fresh-literal read of a HASH element
casts to the literal's own type (1 BUILDFAIL→PASS).**
`test_exception_accessor_dispatch_same_name` reads
`h = [{a: 1, b: 2}, 0][0]` and calls `h.key(2)` / `h.invert`; a selected hash
literal was left union-typed because the analyzer calls a symbol-keyed hash
poly (`TY_SYM_POLY_HASH`). `cr_lit_hash_ty` infers the Crystal type of a hash
literal whose keys and values are all one concrete literal kind
(`Hash(Symbol, Int64)`), and `cr_fresh_literal_elem_ty` casts the selected
element for such a literal. A selected ARRAY literal is explicitly left uncast:
widening to any element whose `cr_map_type` succeeds was measured to turn
`test_combination_each_spread_value` into a new DIFF and to lose that gain.
Manifest delta 2 programs, both re-run: the target BUILDFAIL→**PASS**,
`test_boxed_count_value` held BUILDFAIL; no PASS regression, no new DIFF. Gate
green (`JOBS=12`; manifest, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2); after a comment-only cleanup the regenerated manifest is
byte-identical and the fast gate green. Counts at HEAD: **PASS 1,670 expected /
DIFF 32 / EXITDIFF 2 / BUILDFAIL 247 expected / REFUSED 7,208**. Recorded in
`experiments/2026-11-06-hash-literal-element-cast.md`.

Status (iteration 760, 2026-11-06): **Symbol#id2name is to_s, through a
fresh-literal cast (1 BUILDFAIL→PASS).** `test_boxed_symbol_id2name_user` reads
`[:sym, Named.new][0].id2name`. `Symbol#id2name` is Ruby's symbol name and
Crystal spells it `to_s`; the translate rule now fires for a definite
`TY_SYMBOL` receiver OR a fresh-array-literal constant-index read whose
selected element is a SymbolNode (`cr_fresh_read_symbol`) — that read is
emitted `.as(Symbol)` even though the analyzer types it a union. A program
class's own `id2name` keeps its method through the user-method gate. Manifest
delta 2 programs: the target BUILDFAIL→**PASS**, byte-identical to CRuby, plus
one recorded REFUSED→BUILDFAIL exposure
(`test_symbol_id2name_ruby_desc_minmax`). No PASS regression, no new DIFF. Gate
green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD: **PASS 1,669 expected / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 248 expected / REFUSED 7,208**. Recorded in
`experiments/2026-11-06-symbol-id2name.md`.

Status (iteration 759, 2026-11-06): **a literal `if`/ternary predicate folds at
emission time (2 BUILDFAIL→PASS).** `test_poly_face_nilable_param` calls its
helpers with `true ? {...} : nil`; keeping the conditional specialized each
callee on a union (`Hash|Nil#key` had no arm). `cr_emit_if` now folds a pure
LITERAL predicate (True/False/Nil/Integer/Float/String/Symbol; 0 is truthy)
with two measured guards: the DISCARDED branch must contain no variable write
(`x = "set" if false; p x` still declares `x` as nil — dropping it broke
`test_issue_3295`), and in a VALUE position the taken branch must be a single
expression (`test_if_expr_multi_stmt_body` lost its value otherwise). The fold
exposed a latent infinite recursion in `cr_emit_if_folded`'s `elsif` arm (it
called itself with the same node, hanging `test/alias_under_modifier.rb`); it
now calls `cr_emit_if`. `Hash#key(value)` on a Hash/poly/unknown receiver goes
through the gated `sp_hash_key` (first key whose value `==` the argument, nil
on a miss). Manifest delta 13 programs, all re-ran:
`test_poly_face_nilable_param` and `test_poly_string_length_chars`
BUILDFAIL→**PASS**, no PASS regression, no new DIFF. Gate green (`JOBS=12`;
manifest PASS, inventory PASS at 32 rows, ledger agree=108 refuse=19
diverge=2). Counts at HEAD: **PASS 1,668 expected / DIFF 32 / EXITDIFF 2 /
BUILDFAIL 248 expected / REFUSED 7,209**. Recorded in
`experiments/2026-11-06-literal-predicate-fold.md`.

Status (iteration 758, 2026-11-06): **a fresh-literal read casts CLASS-VALUE
elements (1 BUILDFAIL→PASS).** `test_members_reopened_builtin_cmethod` reads
`[Room.new(7), Room, 0][1]`, statically `Room.class`, but the literal's union
(`Int64 | Room | Room.class`) had no arm for the Struct's `self.members`. The
element is not side-effect-free (`Room.new`), so the pure-fold cannot drop it,
but the constant-index cast is exact: `cr_fresh_literal_elem_ty` now casts a
`TY_CLASS` element to the metaclass its constant names
(`<emitted class>.class`, peeled through parentheses). Manifest delta exactly
ONE program: the target BUILDFAIL→**PASS**, byte-identical to CRuby. No PASS
regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS
at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS
1,666 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 250 expected / REFUSED
7,209**. Recorded in
`experiments/2026-11-05-fresh-literal-class-value-cast.md`.

Status (iteration 757, 2026-11-06): **`split` on a union receiver dispatches at
run time (2 PASS).** `test_split_nil_poly_receiver` (`v = pick(true);
v.split(nil)`) emitted a raw `.split` on `(Int64 | String)` — the analyzer
types `v` String while Crystal infers the method's union — and the union arm
was a named refusal. It is now a runtime `case` (String/SpStr arms call
`sp_ruby_split`, else a named NoMethodError), with the receiver, separator and
limit bound to temps BEFORE the dispatch in Ruby's order; a parenthesised
side-effecting separator is peeled to its tail for the nil/String test. A
length/size arm for the same pick-style shape (`cr_len_recv_pickish`) inlines a
`case` of `sp_len_any`, else NoMethodError. `sp_ruby_split` learned Ruby's
EMPTY-separator rule (chars; a trailing empty field for a negative limit or a
positive limit past the character count; `limit == 1` is the whole string); the
first version used a local named `out`, a Crystal keyword, and broke the
prelude's parse. Measured first with a broad length gate: 48 changed programs
with 11 PASS→DIFF regressions (specific size arms preempted), so the gate is
the narrow pickish one. The manifest changes for every emitted program (1,950)
because `sp_ruby_split` is unconditional prelude; validated over all 170
`.split` users (33 baselined PASSes held) and the 48-program union set. Gains:
`test_split_nil_poly_receiver` BUILDFAIL→**PASS**,
`test_string_split_empty_separator_limit` REFUSED→**PASS**; three recorded
REFUSED→BUILDFAIL exposures. Gate green (`JOBS=12`; manifest PASS, inventory
PASS at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS
1,665 expected / DIFF 32 / EXITDIFF 2 / BUILDFAIL 251 expected / REFUSED
7,209**. Recorded in `experiments/2026-11-05-split-union-dispatch.md`.

Status (iteration 756, 2026-11-06): **run `20261105-233409` adopted (1,660
PASS).** The driver's delta run at the iteration-753 HEAD confirms **PASS 1,660
/ DIFF 32 / EXITDIFF 2 / BUILDFAIL 251 / REFUSED 7,214** over 9,159 programs,
and `crystal_corpus_gate.sh` reports PASS (1,660 baselined, 0 regressions). Its
nine transitions are exactly iterations 749–753 (`const_computed_deferred`,
`external_singleton_def`, `const_defined_deferred_early`,
`const_defined_bare_in_class_method`, `module_const_defined`,
`singleton_deep_paren_class_receiver`, `singleton_deep_paren_receiver`,
`singleton_parent_object_poly_dispatch` BUILDFAIL/REFUSED→PASS and
`case_when_matcher_any_subject` BUILDFAIL→DIFF). The baseline is re-baselined
in place from the run; the DIFF inventory removes the stale
`test_class_own_to_s_inspect_display` row and adds the owed
`test_case_when_matcher_any_subject` row (method-version, structural), leaving
**32 classified rows: 0 fixable, 26 structural, 6 environmental, 0 owed**.
Iterations 754–755 landed after the run (1 REFUSED→PASS, 2 BUILDFAIL→PASS), so
HEAD expects **PASS 1,663 / DIFF 32 / BUILDFAIL 249 / REFUSED 7,213**. Gate
green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). No source change, no experiment note.

Status (iteration 755, 2026-11-06): **folding a fresh array literal read at a
constant index (2 BUILDFAIL→PASS).** `def box(x) = [x, 1].first` and
`r = [2..5, 1][0]` emitted the literal's UNION type, so `each`/`map` did not
compile. The class-value fold arm was extended: every DISCARDED element must be
side-effect-free (`cr_fresh_pure`: literals, reads, constants, ranges/arrays of
those), and the SELECTED element (parentheses peeled) must be a Range literal,
a read, or a constant, then emitted as-is so the expression takes its own type.
Measured first without a selected-kind restriction: 59 changed programs, 3
gains and 3 new DIFFs (a concrete Hash/String/Array handed to arms that own
Ruby semantics only on the union spelling); excluding those kinds and then
`ArrayNode` (a concrete array's `.each` self-return) left exactly two gains.
Manifest delta 22 programs, all re-ran: `test_boxed_range_iterators` and
`test_poly_walk_array_kinds` BUILDFAIL→**PASS**, no PASS regression, no new
DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,664 expected / DIFF
32 / EXITDIFF 2 / BUILDFAIL 258 expected / REFUSED 7,204**. Recorded in
`experiments/2026-11-05-fresh-literal-fold-pure.md`.

Status (iteration 754, 2026-11-05): **`o.class.const_defined?` folds from the
object's static class (1 REFUSED→PASS).** `test_class_const_defined` was
REFUSED at `o.class` used as an ARGUMENT (the class shim only runs in a render
context; the generic `.class` spelling hits the allowlist). The literal
`const_defined?` arm now accepts a zero-argument `class` call on a user-object
receiver, takes `ty_object_class(<obj>)` as the query class, and folds through
the same `cr_const_visible` table (class chain + Object, String or Symbol
name). Manifest delta exactly ONE program: the target REFUSED→**PASS**,
byte-identical to CRuby (`true,false,true,true,true`). No PASS regression, no
new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows,
ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,662 expected /
DIFF 32 / EXITDIFF 2 / BUILDFAIL 260 expected / REFUSED 7,204**. Recorded in
`experiments/2026-11-05-const-defined-class-value.md`.

Status (iteration 753, 2026-11-05): **a literal `const_defined?` on a class
constant (2 REFUSED→PASS).** `test_const_defined_bare_in_class_method` and
`test_module_const_defined` ask `const_defined?` with literal Symbols from a
module/class body, a class method, or a class-constant receiver
(`A.const_defined?(:X)`), including the inherited case (`Sub.a?` for
`Base::A`). `cr_const_visible(g, ci, sym, call_id)` answers yes when the leaf
occurs as a literal constant write in the class chain (through the emitted
ancestors) or as a top-level constant write/class/module declaration; an
in-class-body call honours source order (the write must precede it), while a
call inside a method sees the finished class. `const_defined?` with a literal
Symbol/String on a bare/self receiver (query class `g->cur_class`) or a
class-constant receiver (parentheses peeled) now folds to `true`/`false`; the
computed-name runtime table from iteration 751 is unchanged. Manifest delta 2
programs, both gains, byte-identical to CRuby. No PASS regression, no new DIFF.
Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,661 expected / DIFF
32 / EXITDIFF 2 / BUILDFAIL 260 expected / REFUSED 7,205**. Recorded in
`experiments/2026-11-05-const-defined-class-constants.md`.

Status (iteration 752, 2026-11-05): **a singleton def on a parenthesised CLASS
receiver (1 BUILDFAIL→PASS).** `test_singleton_deep_paren_class_receiver`
defines singleton methods on the class object `ParenClassReceiver` from a
parenthesised top-level receiver, from `def (self)` in its own body, and from
inside ANOTHER class body. The iteration-749 wrapper only saw a bare
ConstantRead receiver, and the nested form became `def self.from_other` of the
host (reopening the target inside the host would define the NESTED class).
`cr_def_recv_peel` unwraps the Parentheses/Statements chain of a def receiver
so Pass 1's constant-receiver test sees the class however it is written, and
`cr_emit_class`'s body loop emits a def whose peeled receiver is a DIFFERENT
program class inside an ABSOLUTE reopening (`class ::OtherKlass`). Manifest
delta exactly ONE program: the target BUILDFAIL→**PASS**, byte-identical to
CRuby (`1, 9, 2, 16, 10`). No PASS regression, no new DIFF. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD: **PASS 1,659 expected / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 260 expected / REFUSED 7,207**. Recorded in
`experiments/2026-11-05-class-receiver-singleton-def.md`.

Status (iteration 751, 2026-11-05): **positional `const_defined?` over
top-level constants (1 BUILDFAIL→PASS).**
`test_const_defined_deferred_early` has `def Object.present(name) =
const_defined?(name)` called before and after `A = 1`; Ruby answers from the
constants defined AT THAT POINT, while Crystal constants are compile-time. A
gated runtime flag table for the program's TOP-LEVEL literal constants
(`SpConstDef`: class variables plus get/set accessors, since Crystal has no
`$globals`), initialised false in the prelude and set true by the constant's
own Pass-2 statement, backs `sp_const_defined(n : Symbol)`. The fold fires only
when every literal-named program constant is top-level
(`cr_consts_all_top_level`), the call is bare/self or on a receiver constant
named `Object`, and the enclosing class is the program top level or the builtin
`Object` — a broader first gate emitted two class-constant programs that then
DIFFed, so the context check was tightened. Manifest delta exactly ONE
program: `test_const_defined_deferred_early` BUILDFAIL→**PASS**, byte-identical
to CRuby (`false`, `true`). No PASS regression, no new DIFF. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD: **PASS 1,658 expected / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 261 expected / REFUSED 7,207**. Recorded in
`experiments/2026-11-05-const-defined-positional.md`.

Status (iteration 750, 2026-11-05): **object-singleton classes and boxed
respond_to? (2 BUILDFAIL→PASS, 1 new DIFF).** `def (obj).m` gives the analyzer
a synthesized `<Host>__sg_N` class; the object was constructed as
`ParenReceiver__sg_2.new()` but no such class was declared, and the singleton
def was a bare top-level `def answer`. The emitter now declares every
synthesized `*__sg_*` class with a def after Pass 1, defers a top-level
`def (obj).m` to Pass 2 (emitted at the statement's position inside
`class <sg-class>`), and routes `respond_to?(:literal)` on a boxed value
through the gated `sp_respond_any` (unbox an SpBox, normalise an `__sg_`
runtime class name to its host, answer from an emitted per-class table of
instance defs/readers/writers plus the host's singleton methods through the
ancestor chain). `test_singleton_deep_paren_receiver` and
`test_singleton_parent_object_poly_dispatch` BUILDFAIL→**PASS**;
`test_case_when_matcher_any_subject` BUILDFAIL→**DIFF** because Crystal hoists
type bodies, so `def M.===` is visible to the `case` written before it (the
METHOD-VERSION family; its inventory row is owed at adoption, since the gate
rejects a row for a program the committed baseline still calls BUILDFAIL). No
PASS regression. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32
rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,657
expected / DIFF 32 (1 row owed) / EXITDIFF 2 / BUILDFAIL 262 expected /
REFUSED 7,207**. Recorded in
`experiments/2026-11-05-object-singleton-classes.md`.

Status (iteration 749, 2026-11-05): **a top-level `def Klass.m` and the
program-constant `const_get` (2 BUILDFAIL→PASS).**
`test_const_computed_deferred` has `def Object.read(name) = const_get(name)`;
Pass 1 emitted it as a bare `def self.read` at the top level (main's
metaclass), and `const_get` saw a computed Symbol. Pass 1's top-level `DefNode`
arm now wraps a def whose scope has a `class_id` and whose receiver is a
CONSTANT naming that program class (or a builtin reopened class) in
`class <emitted>` / `module <emitted>`; a def on an object's singleton
(`def M.===`) keeps the old path (measured: wrapping those moved
`case_when_matcher_any_subject` BUILDFAIL→DIFF). `const_get(:LITERAL)` folds to
the constant's emitted spelling (`cr_const_get_literal`); a computed name goes
through the gated `sp_const_get(n : Symbol) : SpValue`, one arm per
literal-named program constant (qualified through its class where it sits) and
NameError otherwise. Manifest delta 3 programs, all gains:
`test_const_computed_deferred` and `test_external_singleton_def`
BUILDFAIL→**PASS**, byte-identical to CRuby; `test_const_defined_deferred_early`
kept BUILDFAIL. No PASS regression, no new DIFF. Gate green (`JOBS=12`;
manifest PASS, inventory PASS at 32 rows with the stale `display` row, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,655 expected / DIFF
31 / EXITDIFF 2 / BUILDFAIL 264 expected / REFUSED 7,207**. Recorded in
`experiments/2026-11-05-singleton-def-and-const-get.md`.

Status (iteration 748, 2026-11-05): **absolute class declarations and the Dir
union measured (no source change).** (1) `test_compact_class_path_same_leaf`'s
`class Top::Foo` inside `module M`: Crystal accepts `class ::Top::Foo` in
place, but the body's lexical constant (`LIM` → `M__LIM` at the definition
site) is then out of scope; hand-editing both builds past that and stops on a
third seam — a 3-segment constant path whose middle is a collision-renamed
class (`X::Foo::LIM` emitted `Foo::X__Foo::LIM`), which the iteration-746
two-segment fix does not cover. The rung needs absolute declarations +
lexical-constant qualification through the physical enclosing module +
multi-segment const-path mapping. (2) Extending the iteration-737
fresh-literal cast to `TY_DIR` narrows `d = [Dir.open(p), 0][0]` to `Dir`, but
the Dir/IO translation arms key on `comp_ntype` (still `Dir | Int64`), so
`to_path`/`read`/`tell` are not rewritten — the parked union-member gap. Both
probes reverted; gate green (`--fast`). Counts unchanged: **PASS 1,653 /
DIFF 31 / EXITDIFF 2 / BUILDFAIL 264 / REFUSED 7,209**. Recorded in
`experiments/2026-11-05-abs-decl-and-dir-union-measured.md`.

Status (iteration 747, 2026-11-05): **Struct-block `define_method` under
literal conditions (1 REFUSED→PASS).** A Struct block's `define_method`
produced no methods at all (the analyzer registers no def and the emitter
dropped the block body). `cr_emit_struct_defines` now walks the block with a
static condition evaluator (`cr_struct_static_pred`: True/False/Nil/Integer/
Float and literal containers), follows `elsif`/`else`, and synthesizes
`def <name>; <one-expression body>; end` for each live
`define_method(:name) { expr }`; a literal-symbol each whose name and body are
the block parameter defines one method per symbol answering that Symbol. A
condition that is NOT statically known is a named refusal (defining or not
would silently pick a branch). Synthesized names go into `struct_defs` so the
`respond_to?` fold answers for them; bodies are emitted with `g->cur_class` set
to the Struct class so member readers resolve.
`test_struct_block_define_method_cond` REFUSED→**PASS**, byte-identical to
CRuby; `test_struct_block_define_method_cond_unused` keeps its refusal
(runtime ENV condition). Manifest delta exactly ONE program; no PASS
regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS
at 32 rows with the stale `display` row, ledger agree=108 refuse=19
diverge=2). Counts at HEAD: **PASS 1,653 expected / DIFF 31 / EXITDIFF 2 /
BUILDFAIL 264 expected / REFUSED 7,209**. Recorded in
`experiments/2026-11-05-struct-block-define-method.md`.

Status (iteration 746, 2026-11-05): **a constant path resolved to a class
outside its parent (1 REFUSED→PASS).** `test_class_header_alias_other_scope`
has `module M; A = Foo; end; p M::A.equal?(Foo)`; the analyzer resolves `M::A`
to the top-level class `Foo`, but the path emitter kept the written parent `M`
and printed the resolved class's own name, emitting `M::Foo` (no such
constant). `cr_emit_const_path` now checks a two-segment path whose leaf
resolves to a user class: when the class does NOT sit under the parent's
emitted name it emits the class's own emitted name; a path whose parent really
is the class's namespace keeps the existing walk. Manifest delta 2 programs:
the target REFUSED→**PASS**, byte-identical to CRuby; 
`test_compact_class_path_same_leaf` moved to its next seam (`class Top::Foo`
inside `module M`, needing a hoisted cross-namespace declaration). No PASS
regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS
at 32 rows with the stale `display` row, ledger agree=108 refuse=19
diverge=2). Counts at HEAD: **PASS 1,652 expected / DIFF 31 / EXITDIFF 2 /
BUILDFAIL 264 expected / REFUSED 7,210**. Recorded in
`experiments/2026-11-05-alias-const-path.md`.

Status (iteration 745, 2026-11-05): **a fresh literal's `unshift` and
Comparable's respond_to? (1 REFUSED→PASS).** The first `respond_to?` exposure,
`test_array_empty_and_pattern`, stopped at `Array(Int64)#unshift` given `nil`:
the push-lift covered `<<`/`push`/`append` only, and the store path cannot
insert at the front. A fresh non-empty literal whose element type cannot hold
an `unshift`/`prepend` argument is now the boxed carrier with a native
`unshift(<boxed args>)` (evaluation order preserved). The same program asks
`respond_to?(:<)`/`:between?` on a class that `include Comparable` and defines
`<=>`; `cr_class_answers_method` now answers the Comparable surface
(`<`, `<=`, `>`, `>=`, `==`, `between?`, `clamp`) when
`cr_class_includes_comparable` finds the include in the class body (any
reopening). Manifest delta 2 programs: `test_array_empty_and_pattern`
REFUSED→**PASS**, byte-identical to CRuby; `test_concat_value_unheld_receiver`
held BUILDFAIL. No PASS regression, no new DIFF. Gate green (`JOBS=12`;
manifest PASS, inventory PASS at 32 rows with the stale `display` row, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,651 expected / DIFF
31 / EXITDIFF 2 / BUILDFAIL 264 expected / REFUSED 7,211**. Recorded in
`experiments/2026-11-05-array-unshift-nil-comparable.md`.

Status (iteration 744, 2026-11-05): **`respond_to?` on a concrete user object
folds from the method table (3 REFUSED→PASS).** Instead of the class-VALUE
rung, the per-name refusal remainder's `respond_to?` bucket got its bounded
slice: `respond_to?` was refused wholesale, but on a `ty_is_object` receiver
with a literal Symbol argument the answer is static.
`cr_emit_call_special` now folds it through `cr_class_answers_method` (the
emitted ancestor chain's instance defs, `readers[]`, `writers[]` for both `m`
and `m=`, plus the synthesized Struct member surface); a program-defined
`respond_to?` wins and a poly/class/builtin receiver keeps the existing path.
Manifest delta 7 programs, all REFUSED→emitted; the subset re-ran with **3
REFUSED→PASS** (`test_class_eval_string_static`,
`test_class_header_alias_between_headers`,
`test_class_header_alias_chain`) and four recorded REFUSED→BUILDFAIL exposures
(`test_array_empty_and_pattern`, `test_class_header_alias_other_scope`,
`test_compact_class_path_same_leaf`, `test_struct_block_define_method_cond`).
No PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows with the stale `display` row, ledger agree=108
refuse=19 diverge=2). Counts at HEAD: **PASS 1,650 expected / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 264 expected / REFUSED 7,212**. Recorded in
`experiments/2026-11-05-respond-to-concrete-object.md`.

Status (iteration 743, 2026-11-05): **class-value raise and rescue-variable
dispatch measured and reverted (no source change).** Two prototypes: (1)
`raise <class-value>, msg` as an if-chain over the program's exception
subclasses comparing the metaclass (`case … when Klass` matches instances,
not metaclasses, so an if-chain is the working form); (2) a user method on the
rescue variable as an `is_a?` chain over the classes that define it. Piece 1
alone moved 3 programs and regressed one baselined PASS
(`rescue_arms_share_a_name`); pieces 1+2 moved 23 programs and regressed 7
PASSes, because the builtin exception methods (`message`/`to_s`/`inspect`/
`backtrace`) are already answered by existing arms and the new `is_a?`/`as`
chain changed their dispatch and rendering. Both were reverted; the tree is at
the iteration-741 HEAD. The unblock is the full class-VALUE model
(`SpClassName` is the emitted representation for a stored class value:
`test_poly_set_backtrace` fails at `SpClassName#new`, and
`string_handle_initialize_arms` needs a runtime `.new` over a class-value
array), with the rescue-variable dispatch deferring to every builtin-exception
arm. Gate green (`--fast`) after the revert. Counts unchanged: **PASS 1,647 /
DIFF 31 / EXITDIFF 2 / BUILDFAIL 260 / REFUSED 7,219**. Recorded in
`experiments/2026-11-05-class-value-raise-measured.md`.

Status (iteration 742, 2026-11-05): **value-position ivar size conversion (no
status move).** `string_handle_initialize_arms`'s `def initialize(s) = (@n =
s.size)` is an ivar write in VALUE position; the statement arm already appends
`.to_i64` for an Int64 ivar fed a zero-argument `size`/`length`/`bytesize`
(Crystal answers Int32), the value-position arm did not. It now applies the
same predicate. Measured first and REVERTED on the frontier's `share_stub`
item: recognising a base stub's bare call as an SpStr through an override and
widening the base setter with its override produced a program that still
raised the base stub at run time (Crystal bound the setter overload to the
un-widened override) — a BUILDFAIL→CRASH transition; it needs the
class-value/virtual-dispatch rung. Manifest delta 3 programs, all re-ran with
no status change (`test_primitive_eq_user_class` held PASS; both class-value
programs kept BUILDFAIL one seam further). Gate green (`JOBS=12`; manifest
PASS, inventory PASS at 32 rows with the stale `display` row, ledger agree=108
refuse=19 diverge=2). Counts unchanged: **PASS 1,647 / DIFF 31 / EXITDIFF 2 /
BUILDFAIL 260 / REFUSED 7,219**. Recorded in
`experiments/2026-11-05-ivar-size-value-pos.md`.

Status (iteration 741, 2026-11-05): **Ruby's two-argument slice on a mutable
String (1 REFUSED→PASS).** `handle_shape_r11` reads `s[0, 10]` on `s =
+"abc"`; the emitter spelled it `s.[](0, 10)` and SpStr has only a
one-argument `[]`. A new arm next to the one-argument `sp_mut_index` arm emits
`sp_mut_slice(recv, i, n)` for a definite mutable String (the index-call helper
uses the same arm for a translated `slice(start, len)`), with the helper gated
by `uses_mut_slice`: nil for a negative length or a start outside
`[-len, len]`, else the character slice (Ruby's `String#[]` and Crystal's
`String#[]?` agree on charcount). Manifest delta exactly ONE program:
`test_handle_shape_r11_poly_mutate_alloc_arg` REFUSED→**PASS**, byte-identical
to CRuby. No PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest
PASS, inventory PASS at 32 rows with the stale `display` row, ledger agree=108
refuse=19 diverge=2). Counts at HEAD: **PASS 1,647 expected / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 260 expected / REFUSED 7,219**. Recorded in
`experiments/2026-11-05-mut-str-slice.md`.

Next item, evidence-ordered: (1) the union-MEMBER model (parked in BLOCKERS):
the `split` slice shows the pattern — a per-kind `case` with the typed arm's
own spelling and a NoMethodError else; the next candidates are
`Int64|Range#map`, `Hash|Nil#key`, `Dir|Int64#path` and the two iterator
`lazy`; (2) a CONCRETE array's `combination`/`permutation`
`.each { }` value position after the nil-extension gap store: the self-return
was implemented and REVERTED (with `ArrayNode` folding it moved
`test_tail_iter_receiver_more` BUILDFAIL→DIFF on `c[c.size+1] = 9` and bought
no PASS); (3) `test_compact_class_path_same_leaf`'s three
pieces (absolute declaration, lexical-constant qualification, multi-segment
const-path mapping); (3)
a general compile-time `define_method` (the analyzer registers no def; the
Struct-block literal-condition fold is a first slice) and the class-macro
family (86 programs mention define_method); (3) the class-VALUE model as ONE rung (measured
pieces are in `experiments/2026-11-05-class-value-raise-measured.md`): an
`SpClassName`-backed `.new`/`set_backtrace`/`backtrace` surface (so
`test_poly_set_backtrace`'s `klass.new msg` works), a runtime `.new` over a
class-value ARRAY (`ks[i].new(t)` must accept String|SpStr in every arm —
`string_handle_initialize_arms`), and a rescue-variable dispatch that DEFERS to
every builtin-exception arm (`test_raise_class_value_user_method`); the
`share_stub_raise_target_handle` virtual-dispatch seam is adjacent; (2) the
value-identity half of
the mutable-String VALUE model (the ivar `Hash(String, String)` receiving a
`String | SpStr` parameter; after widening, the generic `sp_hash_store_any`
else arm for a concrete hash arm of a union receiver); (4) the bound-method VALUE model (134 programs);
(5) a compile-time `define_method`; (6) the METHOD-VERSION family (11 DIFF
rows); (7) `value_leaves_logic` / `nested_while_shared_header`; (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc,
Time#to_a and `Time#to_r`; (9) the per-name refusal remainder (`<<` 147,
`respond_to?` 58); (10) the sibling-namespace compact path
(`compact_path_ancestor_parent`) needs a hoisted class-declaration pass;
(11) the BUILDFAIL frontier (260 — re-run the survey for the next singleton).

Status (iteration 740, 2026-11-05): **a boxed Array(SpValue) keeps
mutable-String handles raw (1 REFUSED→PASS).**
`test_paren_string_store_element_handle` stores `(+"a")`, a conditional
mutable String and `t.dup` into `w = Array.new(5)`, then mutates the elements
through a block. Three gaps: `cr_recv_pin_kind` recognised `Array.new` as the
boxed carrier only with ZERO arguments (one-argument `Array.new(n)` is
`sp_arr_new(n, SpValue.new(nil))` too); the generated `sp_box(v : SpStr)`
wrapped in `SpBox(SpStr)` although `SpValue::Raw` already includes `SpStr`, so
`sp_shovel_boxed`'s in-place arm never saw it; and a boxed store used a bare
`sp_box(<value>)`, boxing `t.dup` as an immutable String copy. The pin now
accepts one-argument `Array.new` when its type is not concrete,
`sp_box(v : SpStr)` is `SpValue.new(v)`, and the boxed-array store goes through
`cr_emit_boxed`, which spells `String#dup`/`#clone` (through the value's
parentheses/statements wrappers) as `SpStr.new(<recv>)`. Manifest delta 22
programs, all re-ran PASS; the only new transition is
`test_paren_string_store_element_handle` REFUSED→**PASS**, byte-identical to
CRuby. No PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows with the stale `display` row, ledger agree=108
refuse=19 diverge=2). Counts at HEAD: **PASS 1,646 expected / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 260 expected / REFUSED 7,220**. Recorded in
`experiments/2026-11-05-boxed-array-spstr-elements.md`.

Next item, evidence-ordered: (1) the value-identity half of the mutable-String
VALUE model (the ivar `Hash(String, String)` receiving a `String | SpStr`
parameter; after widening, the generic `sp_hash_store_any` else arm for a
concrete hash arm of a union receiver); (2) `handle_shape_r11`'s SpStr
`[start, len]` index and `handle_shape_r11`/`share_stub` next seams;
(3) `share_stub_raise_target_handle` (a base stub that raises and a subclass
override returning SpStr: the base call's result must be SpStr for the
override's setter, and the setter's ivar must keep the handle);
(4) `string_handle_initialize_arms` (runtime `.new` over a class-value array,
class-value `raise`, value-position ivar `.to_i64`); (5) the class-value
`.new` / raise surface (`test_raise_class_value_user_method`,
`test_poly_set_backtrace`); (6) the bound-method VALUE model (134 programs);
(7) a compile-time `define_method`; (8) the METHOD-VERSION family (11 DIFF
rows); (9) `value_leaves_logic` / `nested_while_shared_header`; (10) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc,
Time#to_a and `Time#to_r`; (11) the per-name refusal remainder (`<<` 147,
`respond_to?` 58); (12) the sibling-namespace compact path
(`compact_path_ancestor_parent`) needs a hoisted class-declaration pass;
(13) the BUILDFAIL frontier (260 — re-run the survey for the next singleton).

Status (iteration 739, 2026-11-05): **an SpStr-returning user method keeps its
handle through a receiver call (5 PASS).** `test_handle_shape_r20...` pushes
`px.pick(s) << …` into `outs = []`; `outs` stayed `Array(String)` and the
push failed `Array(String)#<< to be String, not SpStr`. `cr_pushed_spstr` asks
`cr_value_is_spstr` about the argument, but that walk stopped at a
`ParenthesesNode`'s `StatementsNode` body and never consulted `spstr_returns`
for a call WITH a receiver (`px.pick(s)`). `cr_value_is_spstr` now answers
through a `StatementsNode` (its last statement) and, for a receiver call, asks
`spstr_returns` for the resolved callee (`cr_callee_scope`), falling back to
"every same-name scope is marked" when a poly receiver resolves to none (the
scan key is the method name; the old `recv < 0` test missed the qualified
spelling). No new runtime helper. Manifest delta 10 programs, all re-ran with
**5 new PASS**: `test_handle_shape_r12_poly_result_used`,
`test_handle_shape_r18_poly_chain_concat_one`,
`test_share_strings_prepend_override`, `test_string_array_append_value`
REFUSED→**PASS** and `test_handle_shape_r20_poly_arg_alloc_gc`
BUILDFAIL→**PASS**; no PASS regression, no new DIFF; two recorded exposures
(`test_handle_shape_r11_poly_mutate_alloc_arg`,
`test_paren_string_store_element_handle`) REFUSED→BUILDFAIL at their real next
seams. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows with the
stale `display` row, ledger agree=108 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,645 expected / DIFF 31 / EXITDIFF 2 / BUILDFAIL 260 expected /
REFUSED 7,221**. Recorded in
`experiments/2026-11-05-spstr-return-through-receiver.md`.

Next item, evidence-ordered: (1) the two SpStr exposures' next seams
(`test_handle_shape_r11_poly_mutate_alloc_arg`,
`test_paren_string_store_element_handle`) and the value-identity half of the
mutable-String VALUE model (the ivar `Hash(String, String)` receiving a
`String | SpStr` parameter — the next seam there is the generic
`sp_hash_store_any` else arm for a concrete hash arm of a union receiver);
(2) `share_stub_raise_target_handle` / `string_handle_initialize_arms` SpStr
call shapes (the latter needs a runtime `.new` over a class-value array, plus
class-value `raise` and the value-position ivar `.to_i64`); (3) the class-value
`.new` / raise surface (`test_raise_class_value_user_method` needs per-class
exception `.new`/raise dispatch and a rescue-variable user-method dispatch;
`test_poly_set_backtrace`); (4) the bound-method VALUE model (134 programs);
(5) a compile-time `define_method`; (6) the METHOD-VERSION family (11 DIFF
rows); (7) `value_leaves_logic` / `nested_while_shared_header`; (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc,
Time#to_a and `Time#to_r`; (9) the per-name refusal remainder (`<<` 147,
`respond_to?` 58); (10) the sibling-namespace compact path
(`compact_path_ancestor_parent`) needs a hoisted class-declaration pass;
(11) the BUILDFAIL frontier (260 — re-run the survey for the next singleton).

Status (iteration 738, 2026-11-05): **the SpStr parameter-marking loop reaches
its fixpoint (2 PASS).** `test_handle_shape_r14_poly_in_method` forwards a
mutable String through `def bump(px, s) = px.pick(s) << "!"`; `bump`'s `s`
widened to `String | SpStr` but `PA#pick`'s `t` stayed `String`, so the call
did not build. The call-site marking loop in `cr_scan_spstr_params` documents a
FIXPOINT (a forwarding parameter is marked one round after the parameter it
forwards to) but was `for (pass = 0; pass < 1; pass++)` with `pass_changed`
declared inside the body — it ran once, so a call scanned before the call that
marks its argument's local never saw the mark. The bound is now 8 (the loop
already breaks on an unchanged pass). Manifest delta exactly 2 programs, both
gains, byte-identical to CRuby: `test_handle_shape_r14_poly_in_method`
BUILDFAIL→**PASS** and `test_string_identity_return_param` REFUSED→**PASS**;
no PASS regression, no new DIFF, no emitted program lost. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows with the stale `display`
row, ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,640
expected / DIFF 31 / EXITDIFF 2 / BUILDFAIL 258 expected / REFUSED 7,228**.
Recorded in `experiments/2026-11-05-spstr-param-fixpoint.md`.

Next item, evidence-ordered: (1) the value-identity half of the mutable-String
VALUE model — the ivar `Hash(String, String)` receiving a `String | SpStr`
parameter (the next seam there is the generic `sp_hash_store_any` else arm for
a concrete hash arm of a union receiver) and the `handle_shape_r20` /
`share_stub_raise_target_handle` / `string_handle_initialize_arms` SpStr call
shapes; (2) the class-value `.new` / raise surface
(`test_raise_class_value_user_method` needs a class-value `.new`/raise
per-class dispatch over the program's exception classes, plus a rescue-variable
user-method dispatch; `test_poly_set_backtrace`); (3) the bound-method VALUE
model (134 programs); (4) a compile-time `define_method`; (5) the
METHOD-VERSION family (11 DIFF rows); (6) `value_leaves_logic` (arrays
returned through `&&`/`||` flowing into a mutating parameter) /
`nested_while_shared_header` (dynamic gap store); (7) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc,
Time#to_a and `Time#to_r`; (8) the per-name refusal remainder (`<<` 147,
`respond_to?` 58); (9) the sibling-namespace compact path
(`compact_path_ancestor_parent`) needs a hoisted class-declaration pass;
(10) the BUILDFAIL frontier (258 — re-run the survey for the next singleton).

Status (iteration 737, 2026-11-05): **a fresh mixed literal read at a constant
index casts object elements too (1 BUILDFAIL→PASS).** The recorded union
`[]`/`[]=` seam (`boxed = [OtherContainer.new, 1].first; boxed["k"] ||=
+"Lin"`) is closed at the RECEIVER's creation instead of by per-kind dispatch:
`cr_fresh_literal_elem_ty` already casts a fresh mixed-literal read at a
proven in-range constant index to the selected element's type, but only for
scalar elements; the gate now also admits a user OBJECT element. The index is
in range, so the read is exactly that element and the cast is exact, giving
the local the concrete class its bracket read/write answers. Manifest delta 15
programs (every fresh mixed literal with an object element read at a constant
index); all 15 re-ran: 6 PASS held, 9 kept their BUILDFAIL, and the only
transition is `test_hash_each_store_beside_appending_aset` BUILDFAIL→**PASS**,
byte-identical to CRuby. No PASS regression, no new DIFF. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows with the stale `display`
row, ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,638
expected / DIFF 31 / EXITDIFF 2 / BUILDFAIL 259 expected / REFUSED 7,229**.
Recorded in `experiments/2026-11-05-fresh-literal-object-cast.md`.

Next item, evidence-ordered: (1) the value-identity half of the mutable-String
VALUE model — the ivar `Hash(String, String)` receiving a `String | SpStr`
parameter, where the generic `sp_hash_store_any` else arm must take the value
(after that program's own @h widening); (2) the class-value `.new` / raise
surface (`test_raise_class_value_user_method`, `test_poly_set_backtrace`;
`test_string_handle_initialize_arms` additionally needs `raise k, msg` and the
value-position ivar `.to_i64` for a size read); (3) the bound-method VALUE
model (134 programs); (4) a compile-time `define_method`; (5) the
METHOD-VERSION family (11 DIFF rows); (6) `value_leaves_logic` /
`nested_while_shared_header`; (7) the `Time.parse`/`rfc2822`/`httpdate` class
parsers, Time#localtime/#utc, Time#to_a and `Time#to_r`; (8) the per-name
refusal remainder (`<<` 147, `respond_to?` 58); (9) the sibling-namespace
compact path (`compact_path_ancestor_parent`) needs a hoisted class-declaration
pass; (10) the BUILDFAIL frontier (259 — re-run the survey for the next
singleton).

Status (iteration 736, 2026-11-05): **a concrete hash dup'd into a widened
slot gets the boxed carrier (2 BUILDFAIL→PASS).** `merged =
m.path_params.dup` (Hash(String, String)) followed by `merged["x"] = 1` makes
the analyzer widen the local's slot to `TY_STR_POLY_HASH`
(`Hash(String, SpValue)`), but the init kept the concrete hash the `.dup`
answers, so the store (routed to the generic `sp_hash_store_any`) could not
type-check. The local statement-write arm now emits that shape as
`sp_str_hash_to_poly((<expr>).dup)` (a copy, so it does not alias the source),
with a more specific `sp_hash_store_any(Hash(String, SpValue), k, v)` that
keeps the String key and boxes the value; both helpers are emitted only behind
`uses_str_hash_to_poly`, so no other program's text changes. The fully boxed
`TY_POLY_POLY_HASH` twin was already handled by the same arm. Manifest delta
exactly 2 programs, both gains: `test_str_poly_hash_dup_widen` and
`test_str_poly_hash_dup_widen_from_int` BUILDFAIL→**PASS**, byte-identical to
CRuby; no PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows with the stale `display` row, ledger agree=108
refuse=19 diverge=2). Counts at HEAD: **PASS 1,637 expected / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 260 expected / REFUSED 7,229**. Recorded in
`experiments/2026-11-05-dup-hash-poly-slot.md`.

Next item, evidence-ordered: (1) the value-identity half of the mutable-String
VALUE model (the ivar `Hash(String, String)` receiving a `String | SpStr`
parameter — after widening, the generic `sp_hash_store_any` else arm must take
the value; and the union `[]`/`[]=` on an object-or-int receiver needs
per-kind dispatch); (2) the class-value `.new` / raise surface
(`test_raise_class_value_user_method`, `test_poly_set_backtrace`;
`test_string_handle_initialize_arms` additionally needs `raise k, msg` and the
value-position ivar `.to_i64` for a size read); (3) the bound-method VALUE
model (134 programs); (4) a compile-time `define_method`; (5) the
METHOD-VERSION family (11 DIFF rows); (6) `value_leaves_logic` /
`nested_while_shared_header`; (7) the `Time.parse`/`rfc2822`/`httpdate` class
parsers, Time#localtime/#utc, Time#to_a and `Time#to_r`; (8) the per-name
refusal remainder (`<<` 147, `respond_to?` 58); (9) the sibling-namespace
compact path (`compact_path_ancestor_parent`) needs a hoisted class-declaration
pass; (10) the BUILDFAIL frontier (260 — re-run the survey for the next
singleton).

Status (iteration 735, 2026-11-05): **blockless Range#each next/peek/rewind (1
BUILDFAIL→PASS).** `e = (1..).each; e.next; e.peek; e.rewind` hit Crystal's
`Range::ItemIterator`, which has no peek/rewind and whose `next` returns the
`Iterator::Stop` sentinel instead of raising `StopIteration`. An endless range
cannot be materialized, so the emitter now wraps a local whose ONLY reads are
the zero-argument `next`/`peek`/`rewind` receivers in the runtime
`SpIterRange`, which holds the RANGE: `take_next` converts
`Iterator::Stop` into Ruby's StopIteration, `next` buffers-then-delegates,
`peek` fills the buffer without consuming, and `rewind` re-creates the
iterator from the range. `cr_range_iter_local` leaves every other use on the
native iterator. `test_issue_3229` BUILDFAIL→**PASS**, byte-identical to CRuby;
manifest delta exactly ONE program; no PASS regression, no new DIFF. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows with the stale `display`
row; the difference ledger ran separately and PASSed, agree=108 refuse=19
diverge=2). Counts at HEAD: **PASS 1,635 expected / DIFF 31 / EXITDIFF 2 /
BUILDFAIL 262 expected / REFUSED 7,229**. Recorded in
`experiments/2026-11-05-range-iterator-peek-rewind.md`.

Next item, evidence-ordered: (1) the value-identity half of the mutable-String
VALUE model (the ivar `Hash(String, String)` receiving a `String | SpStr`
parameter; the union `[]`/`[]=` on an object-or-int receiver); (2) the
class-value `.new` / raise surface (`test_raise_class_value_user_method`,
`test_poly_set_backtrace`; `test_string_handle_initialize_arms` additionally
needs `raise k, msg` and the value-position ivar `.to_i64` for a size read);
(3) the bound-method VALUE model (134 programs); (4) a compile-time
`define_method`; (5) the METHOD-VERSION family (11 DIFF rows);
(6) `value_leaves_logic` / `nested_while_shared_header`; (7) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc,
Time#to_a and `Time#to_r`; (8) the per-name refusal remainder (`<<` 147,
`respond_to?` 58); (9) the sibling-namespace compact path
(`compact_path_ancestor_parent`) needs a hoisted class-declaration pass;
(10) the BUILDFAIL frontier (262 — re-run the survey for the next singleton).

Status (iteration 734, 2026-11-05): **narrowed hash-value mutation predicate
(no status move).** `cr_hash_values_mutated` marked a hash's values mutable
when its `each` block contained ANY call named `[]`/`[]=` (both are in the
SpStr-mutator list) — including a store into ANOTHER hash — so
`source = { "field" => "Ada" }` was emitted Hash(String, SpStr) beside a
`target` that stayed Hash(String, String). The predicate now finds the block's
VALUE parameter and counts only a mutator call whose receiver is that
parameter. Manifest delta 7 programs, re-ran in full: 6 PASS held, 1 kept its
BUILDFAIL — no transition, no PASS regression, no new DIFF. Measured next
seams for the value-identity half: the union `[]`/`[]=` on
`(Int64 | OtherContainer)` and an ivar `Hash(String, String)` storing a
`String | SpStr` parameter. Gate green (`JOBS=12`; manifest PASS, inventory
PASS at 32 rows with the stale `display` row, ledger agree=108 refuse=19
diverge=2). Counts unchanged: **PASS 1,634 / DIFF 31 / EXITDIFF 2 / BUILDFAIL
263 / REFUSED 7,229**. Recorded in
`experiments/2026-11-05-hash-values-mutated-narrow.md`.

Next item, evidence-ordered: (1) the value-identity half of the mutable-String
VALUE model, starting from the two measured seams above (the ivar
`Hash(String, String)` receiving a `String | SpStr` parameter, and the union
`[]`/`[]=` on an object-or-int receiver); (2) the class-value `.new` / raise
surface (`test_raise_class_value_user_method`, `test_poly_set_backtrace`,
`test_string_handle_initialize_arms`'s runtime `ks[i].new(t)` switch must pass
a plain String to String constructors); (3) the re-iterable enumerator value
(`peek`/`rewind`; `test_issue_3229`, a lazy wrapper over a Crystal iterator);
(4) the bound-method VALUE model (134 programs); (5) a compile-time
`define_method`; (6) the METHOD-VERSION family (11 DIFF rows);
(7) `value_leaves_logic` / `nested_while_shared_header`; (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc,
Time#to_a and `Time#to_r`; (9) the per-name refusal remainder (`<<` 147,
`respond_to?` 58); (10) the sibling-namespace compact path
(`compact_path_ancestor_parent`) needs a hoisted class-declaration pass;
(11) the BUILDFAIL frontier (263 — re-run the survey for the next singleton).

Status (iteration 733, 2026-11-05): **parenthesised assignment values feed the
mutable-String scans (3 PASS).** First bounded slice of the mutable-String
VALUE model. `cr_scan_spstr_params` — the pre-pass that widens a `String`
parameter receiving a mutable handle to `String | SpStr` — asks
`cr_scan_is_spstr` per argument; that walk already unwrapped a
ParenthesesNode but not the `StatementsNode`/`LocalVariableWriteNode` pair a
parenthesised binding produces, so `pair(x = +"l")` emitted `SpStr` against a
`String` parameter and failed to build. The scan now answers through a
StatementsNode (its last statement) and a LocalVariableWriteNode (its assigned
value) — the value shapes the statement emitter already accepts since 489.
Manifest delta exactly 3 programs, all gains, byte-identical to CRuby:
`test_paren_call_fresh_string_value` and `test_strbuf_write_as_arg`
BUILDFAIL→**PASS**, `test_string_inline_yield_sequence_tail` REFUSED→**PASS**;
no PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows with the one stale `display` row, ledger agree=108
refuse=19 diverge=2). Counts at HEAD: **PASS 1,634 expected / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 263 expected / REFUSED 7,229**. Recorded in
`experiments/2026-11-05-spstr-parenthesised-value.md`.

Next item, evidence-ordered: (1) the rest of the mutable-String VALUE model
(the Hash-value identity cluster:
`test_hash_each_store_beside_appending_aset`,
`test_hash_each_value_into_mutable_string_param`,
`test_string_hash_alias_block_param_store`,
`test_string_hash_key_block_param_store`; the measured 714 blocker is that a
value mutated through a hash must be the SpStr HANDLE); (2) the class-value
`.new` / raise surface (`test_raise_class_value_user_method`,
`test_poly_set_backtrace`); (3) the re-iterable enumerator value
(`peek`/`rewind`; `test_issue_3229`); (4) the bound-method VALUE model (134
programs); (5) a compile-time `define_method`; (6) the METHOD-VERSION family
(11 DIFF rows); (7) `value_leaves_logic` / `nested_while_shared_header`;
(8) the `Time.parse`/`rfc2822`/`httpdate` class parsers,
Time#localtime/#utc, Time#to_a and `Time#to_r`; (9) the per-name refusal
remainder (`<<` 147, `respond_to?` 58); (10) the sibling-namespace compact path
(`compact_path_ancestor_parent`) needs a hoisted class-declaration pass;
(11) the BUILDFAIL frontier (263 — re-run the survey for the next singleton).

Status (iteration 732, 2026-11-05): **Hash#merge conflict-block widening (1
BUILDFAIL→PASS).** Crystal's `Hash#merge(other) { |k,old,new| }` requires the
block to answer `V | W`, and its stdlib wrapper cannot even express `V != W`;
Ruby widens the result hash to whatever the block answers. A one-argument
`merge` with a block now goes through the gated `sp_hash_merge_any` when the
concrete receiver/argument hash kinds disagree or the block tail answers a
third kind: the result is the boxed `Hash(SpValue, SpValue)` Ruby's widened
hash is, while the block is still called on the receiver's and argument's own
typed values so its body type-checks unchanged. A same-kind merge with a
same-kind block keeps the native spelling (no other program's text changes).
`test_hash_merge_block_value_widens_user_merge` BUILDFAIL→**PASS**,
byte-identical to CRuby; manifest delta exactly ONE program; no PASS
regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS
at 32 rows with the one stale `display` row, ledger agree=108 refuse=19
diverge=2). Counts at HEAD: **PASS 1,631 expected / DIFF 31 / EXITDIFF 2 /
BUILDFAIL 265 expected / REFUSED 7,230**. Recorded in
`experiments/2026-11-05-hash-merge-block-widen.md`.

Next item, evidence-ordered: (1) the mutable-String VALUE model; (2) the
class-value `.new` / raise surface (`test_raise_class_value_user_method`,
`test_poly_set_backtrace`); (3) the re-iterable enumerator value
(`peek`/`rewind`; `test_issue_3229`); (4) the bound-method VALUE model (134
programs; the narrow Hash#to_proc shape is done); (5) a compile-time
`define_method`; (6) the METHOD-VERSION family (11 DIFF rows);
(7) `value_leaves_logic` / `nested_while_shared_header`; (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc,
Time#to_a and `Time#to_r`; (9) the per-name refusal remainder (`<<` 147,
`respond_to?` 58); (10) the sibling-namespace compact path
(`compact_path_ancestor_parent`) needs a hoisted class-declaration pass;
(11) the BUILDFAIL frontier (265 — re-run the survey for the next singleton).

Status (iteration 731, 2026-11-05): **a class's own self.to_s/self.inspect in
every display form (1 DIFF→PASS).** `puts`/`print`/a prefixed interpolation
render a class value through the metaclass's `to_s(io : IO)`, and `p`/array/
hash inspect through `inspect(io : IO)`; a program's no-arg `self.to_s` /
`self.inspect` overrides neither, so Ruby's `Store as text` and
`#<Base family>` printed as `Store` / `Base`. `cr_emit_method` already emitted
the delegating IO sibling for instance methods; it now does the same for class
methods, and when a class overrides only `self.to_s` and has no `self.inspect`
in its class-method chain it also emits `def self.inspect : String; name; end`
with the IO form (Crystal's default class inspect would otherwise follow the
`to_s(io)` override; Ruby's Module#inspect is independent). A subclass keeps an
inherited inspect. `test_class_own_to_s_inspect_display` DIFF→**PASS**,
byte-identical to CRuby; manifest delta exactly 2 programs, the other
(`test_issue_3285_singleton_name_override`) held PASS; no PASS regressions, no
new DIFF, no emitted/refused set change. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows — removing the stale `display` row before the full
run re-baselines fails the gate, so it is left for adoption — ledger agree=108
refuse=19 diverge=2). Counts at HEAD: **PASS 1,630 expected / DIFF 31 (0
fixable; 1 stale row) / EXITDIFF 2 / BUILDFAIL 266 expected / REFUSED 7,230**.
Recorded in `experiments/2026-11-05-class-own-to-s-inspect.md`.

Next item, evidence-ordered: (1) the boxed merge-block value model
(`sp_hash_merge_any`; `test_hash_merge_block_value_widens_user_merge`);
(2) the mutable-String VALUE model; (3) the class-value `.new` / raise surface
(`test_raise_class_value_user_method`, `test_poly_set_backtrace`);
(4) the re-iterable enumerator value (`peek`/`rewind`; `test_issue_3229`);
(5) the bound-method VALUE model (134 programs; the narrow Hash#to_proc shape
is done); (6) a compile-time `define_method`; (7) the METHOD-VERSION family
(11 DIFF rows); (8) `value_leaves_logic` / `nested_while_shared_header`;
(9) the `Time.parse`/`rfc2822`/`httpdate` class parsers,
Time#localtime/#utc, Time#to_a and `Time#to_r`; (10) the per-name refusal
remainder (`<<` 147, `respond_to?` 58); (11) the sibling-namespace compact path
(`compact_path_ancestor_parent`) needs a hoisted class-declaration pass;
(12) the BUILDFAIL frontier (266 — re-run the survey for the next singleton).

Status (iteration 730, 2026-11-05): **Hash#assoc/#rassoc + narrow Hash#to_proc
(3 PASS).** `test_polypoly_hash_assoc_to_proc` first failed on
`h.merge!(foo: :bar)` into the boxed default-proc hash: the argument is a
`KeywordHashNode`, whose emitter ignored the boxed marking. `cr_mark_hash_box`
and the KeywordHashNode arm now box key and value, and the merge scan treats
the keyword hash as a literal. `sp_assoc_any`/`sp_rassoc_any` gained Hash
overloads with `sp_assoc_eql` (Ruby's `eql?`: Integer matches any Crystal
integer width, Float only Float, SpValue compares a raw operand); the gate
accepts a concrete hash receiver and the poly gate says a Hash may be behind
it. The narrow `Hash#to_proc` shape — a local whose only write is
`HASH.to_proc` and whose every read is `.call(k)` or a `&local` argument — is
emitted as the hash, with lookups through `sp_hash_proc_call`; other uses keep
the parked Proc value model. Manifest delta 5 programs, the whole subset 5 PASS
with exactly three transitions:
`test_polypoly_hash_assoc_to_proc` BUILDFAIL→**PASS**,
`test_hash_flatten_rassoc_compact` and `test_int_hash_nil_or_boxed_key`
REFUSED→**PASS**; no PASS regression, no new DIFF. The first version's shared
`sp_eql` missed `h.assoc(j)` (Int32 index vs Int64 key) and was replaced by
`sp_assoc_eql`. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32
rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,629
expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 266
expected / REFUSED 7,230**. Recorded in
`experiments/2026-11-05-hash-assoc-to-proc.md`.

Next item, evidence-ordered: (1) the boxed merge-block value model
(`sp_hash_merge_any`; `test_hash_merge_block_value_widens_user_merge`);
(2) the mutable-String VALUE model; (3) the class-value `.new` / raise surface
(`test_raise_class_value_user_method`, `test_poly_set_backtrace`);
(4) the re-iterable enumerator value (`peek`/`rewind`; `test_issue_3229`);
(5) the bound-method VALUE model (134 programs; the narrow Hash#to_proc shape
is now done); (6) a compile-time `define_method`; (7) the METHOD-VERSION family
(11 DIFF rows); (8) the class-display row `test_class_own_to_s_inspect_display`;
(9) `value_leaves_logic` / `nested_while_shared_header`; (10) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (11) the per-name refusal remainder (`<<` 147,
`respond_to?` 58); (12) the sibling-namespace compact path
(`compact_path_ancestor_parent`) needs a hoisted class-declaration pass;
(13) the BUILDFAIL frontier (266 — re-run the survey for the next singleton).

Status (iteration 729, 2026-11-05): **Ruby-faithful emitted names for
collision-renamed classes (2 PASS).** `test_compact_class_path_namespace`'s
`class WebPush::Connections` (renamed by qualify_colliding_classes because
`Connections`/`HTTP` also exist elsewhere) was declared inside `module WebPush`
under its full flattened name, so Crystal saw `WebPush::WebPush__Connections`;
the `include`, the `is_a?` path and every constant path were undefined. The
naming model now emits Ruby's path: `cr_emitted_seg` contributes only the leaf
relative to its parent, in the declaration and in `cr_emitted_class_name`;
every class-index type position uses the emitted name; a constant path/read
whose leaf is a flattened nested class short-circuits; `include` names the
RESOLVED module absolutely (`include ::M`); a superclass in a nested declaration
is absolute (`< ::Foo`); `cr_exception_operand` answers the user class's Ruby
name; and a detached class-body statement is tied to the DECLARATION node that
recorded it (a reopen no longer replays another reopen's statements).
`cr_emit_parent` trusts the lexical link when its Ruby path prefixes the
class's, else the longest registered prefix (a compact path resolved through a
superclass ancestor); the first version trusted the name prefix only and
regressed two PASSes, caught by the targeted subset. A sibling-namespace
compact path is now a named refusal. Two gains, byte-identical to CRuby:
`test_compact_class_path_namespace` BUILDFAIL→**PASS** and
`test_nested_bundled_name_lexical` REFUSED→**PASS**. Manifest delta 52
programs, all collision/naming/exception-name users; the whole 52-program
subset re-ran 43 PASS / 9 BUILDFAIL with exactly those two transitions — no
PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory
PASS at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,626 expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 267 expected / REFUSED 7,232**. Recorded in
`experiments/2026-11-05-compact-class-path-naming.md`.

Next item, evidence-ordered: (1) `assoc`/`rassoc` on a boxed HASH with
`Hash#to_proc`; (2) the boxed merge-block value model (`sp_hash_merge_any`);
(3) the mutable-String VALUE model; (4) the class-value `.new` / raise surface
(`test_raise_class_value_user_method`, `test_poly_set_backtrace`); (5) the
re-iterable enumerator value (`peek`/`rewind`; `test_issue_3229`); (6) the
bound-method VALUE model (134 programs); (7) a compile-time `define_method`;
(8) the METHOD-VERSION family (10 DIFF rows); (9) the class-display row
`test_class_own_to_s_inspect_display`; (10) `value_leaves_logic` /
`nested_while_shared_header`; (11) the `Time.parse`/`rfc2822`/`httpdate` class
parsers, Time#localtime/#utc, Time#to_a and `Time#to_r`; (12) the per-name
refusal remainder (`<<` 147, `respond_to?` 58); (13) the sibling-namespace
compact path (`compact_path_ancestor_parent`) needs a hoisted class-declaration
pass; (14) the BUILDFAIL frontier (267 — re-run the survey for the next
singleton).

Status (iteration 728, 2026-11-05): **mixed boxed/direct local writes (1
BUILDFAIL→PASS).** The 727 item: `it = Item.new(-1); it = h["k9"]` emitted
`it.n()` on `(Item | SpValue)`. The analyzer types the local POLY and
`CR_POLY_LOCALS` is 0, so the emitted type is the union of the written values;
the earlier plan (unbox the read to the class) cannot work because the READ is
POLY too. Instead, at the TOP of the `NK_LocalVariableWriteNode` statement arm,
the writes are scanned: when SOME write is a boxed container read and EVERY
other write is a direct value of ONE common object class, the local joins
`poly_elems` (calls dispatch) and a new `box_write_locals` set, and every direct
write of such a local is emitted as `sp_box(value)` — the slot is one SpValue on
both paths. `test_hash_one_class_value_unbox` BUILDFAIL→**PASS**, byte-identical
to CRuby; manifest delta exactly ONE program; no PASS regressions, no new DIFF.
Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,624 expected / DIFF 32
(0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 268 expected / REFUSED
7,233**. Recorded in
`experiments/2026-11-05-mixed-write-local-boxing.md`.

Next item, evidence-ordered: (1) the naming model for a top-level `class A::B`
beside nested module paths (`test_compact_class_path_namespace`); (2)
`assoc`/`rassoc` on a boxed HASH with `Hash#to_proc`; (3) the boxed merge-block
value model (`sp_hash_merge_any`); (4) the mutable-String VALUE model; (5) the
class-value `.new` / raise surface (`test_raise_class_value_user_method`,
`test_poly_set_backtrace`); (6) the re-iterable enumerator value
(`peek`/`rewind`; `test_issue_3229`); (7) the bound-method VALUE model (134
programs); (8) a compile-time `define_method`; (9) the METHOD-VERSION family (10
DIFF rows); (10) the class-display row `test_class_own_to_s_inspect_display`;
(11) `value_leaves_logic` / `nested_while_shared_header`; (12) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (13) the per-name refusal remainder (`<<` 147, `respond_to?`
58); (14) the BUILDFAIL frontier (268 — re-run the survey for the next
singleton).

Status (iteration 727, 2026-11-05): **mixed-write local unbox measured, nothing
landed (no source change).** `test_hash_one_class_value_unbox` (`it =
Item.new(-1); it = h["k9"]; p it.n`) emits `it : Item | SpValue` and a typed
`it.n()`; the `spvalue_locals` unbox registration requires a SINGLE write.
Relaxing it to "every write is a boxed read or a direct value of the local's
class" plus a union-tolerant `sp_unbox_as_or` helper did not fire, because the
registration sits late in the `NK_LocalVariableWriteNode` arm and the boxed-read
write takes an earlier branch (the dup/SpStr/hash-first-binding paths return
before it). The measured next step is to scan the writes at the TOP of the arm
(before those returns) — not completed before the turn ended. Tree at HEAD. Gate
green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts unchanged: **PASS 1,623 at HEAD / DIFF 32 (0
fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 269 / REFUSED 7,233**. Recorded
in `experiments/2026-11-05-mixed-write-local-unbox.md`.

Next item, evidence-ordered: (1) the mixed-write local unbox with the scan at the
TOP of the write arm (the measured patch); (2) the naming model for a top-level
`class A::B` beside nested module paths (`test_compact_class_path_namespace`);
(3) `assoc`/`rassoc` on a boxed HASH with `Hash#to_proc`; (4) the boxed
merge-block value model (`sp_hash_merge_any`); (5) the mutable-String VALUE
model; (6) the re-iterable enumerator value (`peek`/`rewind`;
`test_issue_3229`); (7) the bound-method VALUE model (134 programs); (8) a
compile-time `define_method`; (9) the METHOD-VERSION family (10 DIFF rows); (10)
the class-display row `test_class_own_to_s_inspect_display`; (11)
`value_leaves_logic` / `nested_while_shared_header`; (12) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (13) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (14) the per-name refusal remainder (`<<` 147, `respond_to?`
58); (15) the BUILDFAIL frontier (269 — re-run the survey for the next
singleton).

Status (iteration 726, 2026-11-05): **run `20261105-142040` adopted (1,622
PASS).** The driver's delta run at the iteration-724 HEAD confirms **PASS 1,622
/ DIFF 32 / EXITDIFF 2 / BUILDFAIL 269 / REFUSED 7,234** over 9,159 programs,
and `crystal_corpus_gate.sh` reports PASS (1,622 baselined, 0 regressions). Its
nine transitions are exactly iterations 722–724:
`test_include_constant_path` and `test_reader_over_inherited_def_same_leaf`
REFUSED→PASS with `test_compact_class_path_namespace` REFUSED→BUILDFAIL (722);
`test_splat_typed_scalar_into_builtin` BUILDFAIL→PASS (723);
`test_array_dig_splat_trailing_keys`, `test_dig_splat_receiver_order`,
`test_dig_with_splat_keys` REFUSED→PASS and `test_hash_dig_into_array`
BUILDFAIL→PASS (724). Iteration 725's `test_dig_recv_hold_rest` REFUSED→PASS
landed after the run, so HEAD expects **1,623 PASS / BUILDFAIL 269 / REFUSED
7,233**. The baseline is re-baselined IN PLACE with those nine rows; the DIFF
inventory is clean at **32 classified rows: 0 fixable, 26 structural, 6
environmental**. Gate green (`JOBS=12`; manifest PASS, inventory PASS, ledger
agree=108 refuse=19 diverge=2). No experiment note (no source change).

Next item, evidence-ordered: (1) the naming model for a top-level `class A::B`
beside nested module paths (`test_compact_class_path_namespace`); (2)
`assoc`/`rassoc` on a boxed HASH with `Hash#to_proc`; (3) the boxed merge-block
value model (`sp_hash_merge_any`); (4) the mutable-String VALUE model; (5) the
re-iterable enumerator value (`peek`/`rewind`; `test_issue_3229`); (6) the
bound-method VALUE model (134 programs); (7) a compile-time `define_method`;
(8) the METHOD-VERSION family (10 DIFF rows); (9) the class-display row
`test_class_own_to_s_inspect_display`; (10) `value_leaves_logic` /
`nested_while_shared_header`; (11) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (12) the `Time.parse`/`rfc2822`/`httpdate` class
parsers, Time#localtime/#utc, Time#to_a and `Time#to_r`; (13) the per-name
refusal remainder (`<<` 147, `respond_to?` 58); (14) the BUILDFAIL frontier
(269 — re-run the survey for the next singleton).

Status (iteration 725, 2026-11-05): **struct `dig` with a run-time member (1
REFUSED→PASS).** The 724 exposure's next seam was the STRUCT dig arm's bracketed
chain (`recv[k0][k1]`), which cannot compile when the struct's `[]` answers the
UNION of its members' types. A member named by a LITERAL symbol is now read
through its own getter (`recv.a`, the concrete member type); a member named at
RUN TIME (or a literal member followed by an index) is walked through
`sp_dig_step`, which dispatches on the value's own kind at run time, inside the
arm's `begin … rescue nil`. `sp_dig_step` also unboxes an intermediate
(`x.raw` for an SpValue, `x.val` for an SpBox) — a struct member read out of the
generic `[]` arrives as an SpValue holding an SpBox. `test_dig_recv_hold_rest`
REFUSED→**PASS**, byte-identical to CRuby (all seven loops print 0). Manifest
delta 17 programs (every `dig` user shares the helper text plus the struct
arms); the targeted 17-program run reports 15 PASS with the others at their
baseline status — no PASS regressions, no new DIFF. Gate green (`JOBS=12`;
manifest PASS, inventory PASS at 32 rows, ledger agree=108 refuse=19
diverge=2). Counts at HEAD: **PASS 1,623 expected / DIFF 32 (0 fixable; 0 rows
owed) / EXITDIFF 2 / BUILDFAIL 269 expected / REFUSED 7,233**. Recorded in
`experiments/2026-11-05-struct-dig-runtime-member.md`.

Next item, evidence-ordered: (1) the naming model for a top-level `class A::B`
beside nested module paths (`test_compact_class_path_namespace`); (2)
`assoc`/`rassoc` on a boxed HASH with `Hash#to_proc`; (3) the boxed merge-block
value model (`sp_hash_merge_any`); (4) the mutable-String VALUE model; (5) the
re-iterable enumerator value (`peek`/`rewind`; `test_issue_3229`); (6) the
bound-method VALUE model (134 programs); (7) a compile-time `define_method`;
(8) the METHOD-VERSION family (10 DIFF rows); (9) the class-display row
`test_class_own_to_s_inspect_display`; (10) `value_leaves_logic` /
`nested_while_shared_header`; (11) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (12) the `Time.parse`/`rfc2822`/`httpdate` class
parsers, Time#localtime/#utc, Time#to_a and `Time#to_r`; (13) the per-name
refusal remainder (`<<` 147, `respond_to?` 58); (14) the BUILDFAIL frontier
(269 — re-run the survey for the next singleton).

Status (iteration 724, 2026-11-05): **splatted `dig` on a plain Hash receiver (5
PASS, 1 exposure).** The `dig` helper arm only took Array/poly/unknown
receivers, so `hash_receiver.dig(*(print "K"; …; [:key, 1]))` fell to Crystal's
own `Hash#dig`, whose argument walker cannot take a spread. The gate now also
accepts a HASH receiver with a splat argument when the hash is NOT the boxed
carrier (`cr_recv_pin_kind != 2`) — `sp_dig_keys`/`sp_dig_step` already walk a
Hash by key, with the same fixed-keys-then-spread split. Five gains,
byte-identical to CRuby: `test_array_dig_splat_trailing_keys`,
`test_dig_splat_receiver_order`, `test_dig_with_splat_keys` REFUSED→PASS and
`test_hash_dig_into_array` BUILDFAIL→PASS. Manifest delta 7 programs: the gains,
one recorded REFUSED→BUILDFAIL exposure (`test_dig_recv_hold_rest`, next seam a
union receiver read) and one re-emission at its baseline status. No PASS
regressions, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS
at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,622
expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 270
expected / REFUSED 7,233**. Recorded in
`experiments/2026-11-05-dig-splat-hash-receiver.md`.

Next item, evidence-ordered: (1) the union receiver read
(`test_dig_recv_hold_rest`: `undefined method '[]' for Int64
(Array(String) | Int64)`); (2) the naming model for a top-level `class A::B`
beside nested module paths (`test_compact_class_path_namespace`); (3)
`assoc`/`rassoc` on a boxed HASH with `Hash#to_proc`; (4) the boxed merge-block
value model; (5) the mutable-String VALUE model; (6) the re-iterable enumerator
value (`peek`/`rewind`; `test_issue_3229`); (7) the bound-method VALUE model
(134 programs); (8) a compile-time `define_method`; (9) the METHOD-VERSION
family (10 DIFF rows); (10) the class-display row
`test_class_own_to_s_inspect_display`; (11) `value_leaves_logic` /
`nested_while_shared_header`; (12) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (13) the `Time.parse`/`rfc2822`/`httpdate` class
parsers, Time#localtime/#utc, Time#to_a and `Time#to_r`; (14) the per-name
refusal remainder (`<<` 147, `respond_to?` 58); (15) the BUILDFAIL frontier
(270 — re-run the survey for the next singleton).

Status (iteration 723, 2026-11-05): **static size fold (1 BUILDFAIL→PASS).** The
splat desugar emits one arm per argument count; when the spread is statically
empty the only live arm is count 0, but Crystal still type-checks the dead arms,
and one passes a boxed empty-array element to `Array#first`. Iteration 722 could
not find the arm because Prism spells the comparison `length` (printed as
`.size()` later). `cr_emit_if` now folds a statically decided predicate
(`cr_static_cmp`): `==`/`!=` between `<container>.size`/`.length` (parentheses
unwrapped via `cr_peek`) and an integer literal, where the container is a
splat-free array/hash literal of PURE elements or an empty container constructor;
the taken branch is emitted alone. `test_splat_typed_scalar_into_builtin`
BUILDFAIL→**PASS**, byte-identical to CRuby; manifest delta exactly ONE program;
no PASS regressions, no new DIFF. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,617 expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 270 expected / REFUSED 7,238**. Recorded in
`experiments/2026-11-05-static-size-fold.md`.

Next item, evidence-ordered: (1) the naming model for a top-level `class A::B`
beside nested module paths (`test_compact_class_path_namespace`, the 722
exposure); (2) `assoc`/`rassoc` on a boxed HASH with `Hash#to_proc`; (3) the
boxed merge-block value model (`sp_hash_merge_any`); (4) the mutable-String VALUE
model; (5) the re-iterable enumerator value (`peek`/`rewind`;
`test_issue_3229`); (6) the bound-method VALUE model (134 programs); (7) a
compile-time `define_method`; (8) the METHOD-VERSION family (10 DIFF rows); (9)
the class-display row `test_class_own_to_s_inspect_display`; (10)
`value_leaves_logic` / `nested_while_shared_header`; (11) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (12) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (13) the per-name refusal remainder (`<<` 147, `respond_to?`
58); (14) the BUILDFAIL frontier (270 — re-run the survey for the next
singleton).

Status (iteration 722, 2026-11-05): **qualified `include A::B` (2 REFUSED→PASS,
1 exposure).** `cr_include_decl` refused a `ConstantPathNode` argument (the leaf
alone is ambiguous; the analyzer's transplant used the flat name), so a whole
class body with `include A::B` was refused. It now emits `include <full path>`
through a new `cr_emit_const_path_text` (walking the parent chain), which names
exactly the module the analyzer resolved; builtin mixins keep their handling.
`test_include_constant_path` and `test_reader_over_inherited_def_same_leaf`
REFUSED→**PASS**, byte-identical to CRuby; a `module A; module B; …; class C;
include A::B` probe prints "hi" in both. Manifest delta 3 programs: the gains
plus one recorded REFUSED→BUILDFAIL exposure
(`test_compact_class_path_namespace`, whose next seam is the naming model for a
top-level `class A::B` declaration vs a nested module path). No PASS regressions,
no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows,
ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,616 expected /
DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 271 expected / REFUSED
7,238**. Recorded in `experiments/2026-11-05-qualified-include.md`.

Next item, evidence-ordered: (1) the CALL-splat path for builtins
(`first(*nil)`, `fetch(*k)`): the dead size-arms of a statically empty splat are
still type-checked — a peephole was measured this turn (the arm predicate's
`.size` receiver is not the literal the emitter prints, so the fold missed; see
the note in STATE's history) — the arm needs the boxed element unboxed at the
builtin's parameter type instead; (2) the naming model for a top-level
`class A::B` beside nested module paths (`test_compact_class_path_namespace`);
(3) `assoc`/`rassoc` on a boxed HASH with `Hash#to_proc`; (4) the boxed
merge-block value model; (5) the mutable-String VALUE model; (6) the re-iterable
enumerator value (`peek`/`rewind`; `test_issue_3229`); (7) the bound-method VALUE
model (134 programs); (8) a compile-time `define_method`; (9) the METHOD-VERSION
family (10 DIFF rows); (10) the class-display row
`test_class_own_to_s_inspect_display`; (11) `value_leaves_logic` /
`nested_while_shared_header`; (12) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (13) the `Time.parse`/`rfc2822`/`httpdate` class
parsers, Time#localtime/#utc, Time#to_a and `Time#to_r`; (14) the per-name
refusal remainder (`<<` 147, `respond_to?` 58); (15) the BUILDFAIL frontier
(271 — re-run the survey for the next singleton).

Status (iteration 721, 2026-11-05): **run `20261105-131626` adopted (1,614
PASS).** The driver's delta run at the iteration-720 HEAD confirms **PASS 1,614
/ DIFF 32 / EXITDIFF 2 / BUILDFAIL 270 / REFUSED 7,241** over 9,159 programs,
and `crystal_corpus_gate.sh` reports PASS (1,614 baselined, 0 regressions). Its
nine transitions are exactly iterations 717–720: six REFUSED→PASS
(`test_hash_dispatch_missing_cells`, `test_sym_int_hash_merge`,
`test_array_assoc_rassoc`, `test_poly_array_assoc`,
`test_typed_array_assoc_nil` from 717/719) plus
`test_splat_poly_in_array_literal` BUILDFAIL→PASS (720), and three recorded
REFUSED→BUILDFAIL exposures (`test_hash_merge_block_value_widens_user_merge`,
`test_polypoly_hash_assoc_to_proc`, `test_splat_typed_scalar_into_builtin`). The
baseline is re-baselined IN PLACE with those nine rows; the DIFF inventory is
clean at **32 classified rows: 0 fixable, 26 structural, 6 environmental**. Gate
green (`JOBS=12`; manifest PASS, inventory PASS, ledger agree=108 refuse=19
diverge=2). No experiment note (no source change).

Next item, evidence-ordered: (1) the CALL-splat path for builtins
(`first(*nil)`, `fetch(*k)`): its arms read the splat array's element as an
SpValue when the source was poly/nilable — the measured next seam of
`test_splat_typed_scalar_into_builtin`; (2) `assoc`/`rassoc` on a boxed HASH with
the boxed merge argument and `Hash#to_proc`; (3) the boxed merge-block value
model (`sp_hash_merge_any`); (4) the mutable-String VALUE model (the `Hash#[]=`
cluster's prerequisite); (5) the re-iterable enumerator value (`peek`/`rewind`;
`test_issue_3229`); (6) the bound-method VALUE model (134 programs; measured: 385
`.call` + 51 `&` sites); (7) a compile-time `define_method` (needs an
analyzer-synthesized scope; measured); (8) the METHOD-VERSION family (10 DIFF
rows); (9) the class-display row `test_class_own_to_s_inspect_display`; (10)
`value_leaves_logic` / `nested_while_shared_header` (nil-extension / `__enum_`
link); (11) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (12) the `Time.parse`/`rfc2822`/`httpdate` class
parsers, Time#localtime/#utc, Time#to_a and `Time#to_r`; (13) the per-name
refusal remainder (`<<` 147, `respond_to?` 58); (14) the BUILDFAIL frontier
(270 — re-run the survey for the next singleton).

Status (iteration 720, 2026-11-05): **poly/nilable array-literal splat (1
BUILDFAIL→PASS).** A CALL splat expands to an array literal `[*(k)]`, and
Crystal's `*scalar` does not compile. The literal-splat arm now distinguishes: a
definite non-nil SCALAR source becomes the one-element literal `[e]` (Ruby's `*3`
is `3`); a poly/unknown or nilable source goes through the new gated
`sp_splat_list` helper (Array answers itself, Nil answers `[] of NoReturn`, any
other `T` answers `[e]`, with Crystal resolving the union at run time); an array
source keeps `*(e)`. `test_splat_poly_in_array_literal` BUILDFAIL→**PASS**,
byte-identical to CRuby; manifest delta 4 programs (the gain, the 719 exposure
`test_splat_typed_scalar_into_builtin` still BUILDFAIL at `first(*nil)`, and two
splat programs re-ran at their baseline status); no PASS regressions, no new
DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,614 expected / DIFF 32
(0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 271 expected / REFUSED
7,240**. Recorded in `experiments/2026-11-05-poly-splat-list.md`.

Next item, evidence-ordered: (1) the CALL-splat path for builtins
(`first(*nil)`, `fetch(*k)`): its arms read the splat array's element as an
SpValue when the source was poly/nilable — the measured next seam of the 719
exposure; (2) `assoc`/`rassoc` on a boxed HASH with the boxed merge argument and
`Hash#to_proc`; (3) the boxed merge-block value model (`sp_hash_merge_any`);
(4) the mutable-String VALUE model (the `Hash#[]=` cluster's prerequisite);
(5) the re-iterable enumerator value (`peek`/`rewind`; `test_issue_3229`);
(6) the bound-method VALUE model (134 programs; measured: 385 `.call` + 51 `&`
sites); (7) a compile-time `define_method` (needs an analyzer-synthesized scope;
measured); (8) the METHOD-VERSION family (10 DIFF rows); (9) the class-display
row `test_class_own_to_s_inspect_display`; (10) `value_leaves_logic` /
`nested_while_shared_header` (nil-extension / `__enum_` link); (11) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (12) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (13) the per-name refusal remainder (`<<` 147, `respond_to?`
58); (14) the BUILDFAIL frontier (271 — re-run the survey for the next
singleton).

Status (iteration 719, 2026-11-05): **`Array#assoc`/`#rassoc` (3 REFUSED→PASS, 1
exposure).** The emitter refused the pair search by name although the runtime
already carried `sp_assoc_any`/`sp_rassoc_any` for POLY receivers; probes showed
the helper is exactly Ruby's rule for a concrete array too (it skips a non-Array
element, compares the pair's FIRST/second element with `==`, so like-typed and
mixed pairs both match). The refusal became an emission through the helper
(`uses_poly_any_receivers`) for one argument and no block without a user method.
The rejection gate's stale `expect_refuse "Array#assoc"` pin was removed and the
construct moved to the difference ledger as `expect_agree "array_assoc_rassoc"`
(agree=108 refuse=19 diverge=2). `test_array_assoc_rassoc`,
`test_poly_array_assoc` and `test_typed_array_assoc_nil` REFUSED→**PASS**,
byte-identical to CRuby; manifest delta 4 programs (the gains plus one recorded
REFUSED→BUILDFAIL exposure, `test_splat_typed_scalar_into_builtin`); no PASS
regressions, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS
at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD: **PASS 1,613
expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 271
expected / REFUSED 7,241**. Recorded in
`experiments/2026-11-05-array-assoc-rassoc.md`.

Next item, evidence-ordered: (1) `assoc`/`rassoc` on a boxed HASH together with
the boxed merge argument (the measured pair; `sp_assoc_any` is Array-only) and
`Hash#to_proc`; (2) the boxed merge-block value model (`sp_hash_merge_any`);
(3) the mutable-String VALUE model (the `Hash#[]=` cluster's measured
prerequisite); (4) the re-iterable enumerator value (`peek`/`rewind`;
`test_issue_3229`); (5) the bound-method VALUE model (134 programs; measured:
385 `.call` + 51 `&` sites); (6) a compile-time `define_method` (needs an
analyzer-synthesized scope; measured); (7) the METHOD-VERSION family (10 DIFF
rows); (8) the class-display row `test_class_own_to_s_inspect_display`; (9)
`value_leaves_logic` / `nested_while_shared_header` (nil-extension / `__enum_`
link); (10) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (11) the `Time.parse`/`rfc2822`/`httpdate` class
parsers, Time#localtime/#utc, Time#to_a and `Time#to_r`; (12) the per-name
refusal remainder (`<<` 147, `respond_to?` 58); (13) the BUILDFAIL frontier
(271 — re-run the survey for the next singleton).

Status (iteration 718, 2026-11-05): **keyword-hash follow-ups measured, nothing
landed (no source change).** (1) The 717 exposure
`test_polypoly_hash_assoc_to_proc` was measured with a boxed MERGE ARGUMENT arm
(`h.merge!({ sp_box(:foo) => sp_box(:bar) })`): the merge error is gone and the
next seam is `undefined method 'assoc' for Hash(SpValue, SpValue)` (Ruby's
`Hash#assoc` has no Crystal form; `sp_assoc_any` handles Arrays only), so the
manifest delta was that one still-BUILDFAIL program — reverted; the argument
boxing belongs to the same rung as `assoc`/`rassoc` on a boxed hash. (2)
`hash_merge_block_value_widens_user_merge` needs the parked boxed merge-block
value model (`sp_hash_merge_any` over Hash(SpValue, SpValue) with a boxed block
result). (3) `Hash.new(default)` in value position (53 programs, 24 sole) needs
key-kind back-propagation from every read — the boxed-default-hash rung the
constructor's comment already names. (4) `File.read(path, encoding:)`,
`gsub(re, hash)` and `Process.spawn(..., out:)` each have a further unrelated
seam, so gating the keyword-hash emission to them would only create exposures.
Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,610 / DIFF 32 (0
fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 270 / REFUSED 7,245**. Recorded
in `experiments/2026-11-05-keyword-hash-followups.md`.

Next item, evidence-ordered: (1) `assoc`/`rassoc` on a boxed hash TOGETHER with
the boxed merge argument (the measured pair; one rung); (2) the boxed merge-block
value model (`sp_hash_merge_any`); (3) the mutable-String VALUE model (the
`Hash#[]=` cluster's measured prerequisite); (4) the re-iterable enumerator value
(`peek`/`rewind`; `test_issue_3229`); (5) the bound-method VALUE model (134
programs; measured: 385 `.call` + 51 `&` sites); (6) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (7) the
METHOD-VERSION family (10 DIFF rows); (8) the class-display row
`test_class_own_to_s_inspect_display`; (9) `value_leaves_logic` /
`nested_while_shared_header` (nil-extension / `__enum_` link); (10) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (11) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (12) the per-name refusal remainder (`<<` 147, `respond_to?`
58); (13) the BUILDFAIL frontier (270 — re-run the survey for the next
singleton).

Status (iteration 717, 2026-11-05): **positional keyword-argument hash on a Hash
receiver's merge (2 REFUSED→PASS, 2 exposures).** The refusal survey's
`keyword-argument hash in a positional position` bucket (110 programs) had no
walker case. Emitting EVERY positional keyword hash as its Symbol-keyed Hash
literal was measured first: **1 PASS and ~40 REFUSED→BUILDFAIL** exposures (File
options, `Process.spawn`, `gsub(re, hash)`, IO args, …), so that trade was
refused and the emission gated. `cr_emit_expr` now converts the node ONLY when
the enclosing call is a `merge`/`update`/`merge!` on a HASH receiver (found
through the ArgumentsNode parent). `test_hash_dispatch_missing_cells` and
`test_sym_int_hash_merge` REFUSED→**PASS**, byte-identical to CRuby; manifest
delta 4 programs (the two gains plus two recorded REFUSED→BUILDFAIL exposures —
`test_hash_merge_block_value_widens_user_merge` and
`test_polypoly_hash_assoc_to_proc`), no PASS regressions, no new DIFF. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,610 expected / DIFF 32 (0
fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 270 expected / REFUSED 7,245**.
Recorded in
`experiments/2026-11-05-positional-keyword-hash-merge.md`.

Next item, evidence-ordered: (1) the two exposures' next seams
(`hash_merge_block_value_widens_user_merge`: the boxed merge-block value;
`polypoly_hash_assoc_to_proc`), and the other positional keyword-hash shapes
with the same gating discipline (`gsub(re, hash)`, File/IO options); (2) the
mutable-String VALUE model (the measured blocker for the `Hash#[]=` cluster);
(3) the re-iterable enumerator value (`peek`/`rewind`; `test_issue_3229`); (4)
the bound-method VALUE model (134 programs; measured: 385 `.call` + 51 `&`
sites); (5) a compile-time `define_method` (needs an analyzer-synthesized scope;
measured); (6) the METHOD-VERSION family (10 DIFF rows); (7) the class-display
row `test_class_own_to_s_inspect_display`; (8) `value_leaves_logic` /
`nested_while_shared_header` (nil-extension / `__enum_` link); (9) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (10) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (11) the per-name refusal remainder (`<<` 147, `respond_to?`
58); (12) the BUILDFAIL frontier (270 — re-run the survey for the next
singleton).

Status (iteration 716, 2026-11-05): **run `20261105-120946` adopted (1,608
PASS).** The driver's delta run at the iteration-715 HEAD confirms **PASS 1,608
/ DIFF 32 / EXITDIFF 2 / BUILDFAIL 268 / REFUSED 7,249** over 9,159 programs,
and `crystal_corpus_gate.sh` reports PASS (1,608 baselined, 0 regressions). Its
transitions are exactly iterations 712, 713 and 715, all gains:
`test_hash_one_class_values_bounds` BUILDFAIL→PASS (boxed-element dispatch),
`test_hash_arg_through_sequence` BUILDFAIL→PASS (widening hash argument via a
method's answer) and `test_push_onto_fresh_typed_array` REFUSED→PASS (fresh
builtin-array receiver widening). The baseline is re-baselined IN PLACE with
those three rows; the DIFF inventory is clean at **32 classified rows: 0
fixable, 26 structural, 6 environmental**. Gate green (`JOBS=12`; manifest PASS,
inventory PASS, ledger agree=107 refuse=19 diverge=2). No experiment note (no
source change).

Next item, evidence-ordered: (1) the mutable-String VALUE model (a stored value
shared as an SpStr handle, mutation visible through the hash) — the measured
blocker for the whole `Hash#[]=` cluster (three DIFFs otherwise); (2) the
re-iterable enumerator value (`peek`/`rewind` source re-evaluation;
`test_issue_3229`); (3) the `update`-block translation; (4) the bound-method
VALUE model (134 programs; measured: 385 `.call` + 51 `&` sites); (5) a
compile-time `define_method` (needs an analyzer-synthesized scope; measured);
(6) the METHOD-VERSION family (10 DIFF rows); (7) the class-display row
`test_class_own_to_s_inspect_display`; (8) `value_leaves_logic` /
`nested_while_shared_header` (nil-extension / `__enum_` link); (9) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (10) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (11) the per-name refusal remainder (`<<` 147, `respond_to?`
58); (12) the BUILDFAIL frontier (268 — re-run the survey for the next
singleton).

Status (iteration 715, 2026-11-05): **fresh builtin-array receiver widening (1
REFUSED→PASS).** `cr_fresh_call_push_lift` widens a brand-new array a builtin
call just built when a pushed argument is foreign: the store path emits
`(<call>).map { |e| sp_box(e) }` (or `sp_box(e.to_i64)` for `String#bytes`,
whose Crystal elements are UInt8) before the `tap { sp_store_any }` store.
Nothing else observes such an array, so the widening is exact. Iteration 709's
version was corpus-neutral because it required zero call arguments (so
`scan(re)` missed) and one pushed argument; both restrictions are gone, and the
`bytes` element arm is new. `test_push_onto_fresh_typed_array`
REFUSED→**PASS**, byte-identical to CRuby; manifest delta 2 programs (the gain
plus `test_concat_value_unheld_receiver`, a neutral re-emission that re-ran
BUILDFAIL); targeted 4-program run clean, no new DIFF. Gate green (`JOBS=12`;
manifest PASS, inventory PASS at 32 rows, ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,608 expected / DIFF 32 (0 fixable; 0 rows
owed) / EXITDIFF 2 / BUILDFAIL 268 expected / REFUSED 7,249**. Recorded in
`experiments/2026-11-05-fresh-call-push-lift.md`.

Next item, evidence-ordered: (1) the mutable-String VALUE model (a stored value
shared as an SpStr handle, mutation visible through the hash) — the measured
blocker for the whole `Hash#[]=` cluster (three DIFFs otherwise); (2) the
re-iterable enumerator value (`peek`/`rewind` source re-evaluation;
`test_issue_3229`); (3) the `update`-block translation; (4) the bound-method
VALUE model (134 programs; measured: 385 `.call` + 51 `&` sites); (5) a
compile-time `define_method` (needs an analyzer-synthesized scope; measured);
(6) the METHOD-VERSION family (10 DIFF rows); (7) the class-display row
`test_class_own_to_s_inspect_display`; (8) `value_leaves_logic` /
`nested_while_shared_header` (nil-extension / `__enum_` link); (9) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (10) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (11) the per-name refusal remainder (`<<` 147, `respond_to?`
58); (12) the BUILDFAIL frontier (268 — re-run the survey for the next
singleton).

Status (iteration 714, 2026-11-05): **`Hash#[]=` cluster re-measured, nothing
landed (no source change).** (1) `cr_hash_values_mutated` counted ANY
`cr_spstr_mutator` call in a hash's each-block, and that list contains `[]`/`[]=`
— so a store into ANOTHER hash made the iterated hash's values mutable Strings.
The corrected receiver-narrowed scan is right but **corpus-neutral** (7 programs
re-emit, no status moves; the target then fails at union dispatch). Excluding
`[]`/`[]=` alone was also neutral (4 programs). (2) A scan that widens a
non-empty hash literal from a later foreign `[]=` store (`options = {dirs: []}`;
`options[:name] = v`) was implemented and measured over 12 programs: NO PASS
gain and THREE DIFF downgrades (`test_hash_poly_value_local` REFUSED→DIFF,
`test_string_hash_alias_block_param_store` and
`test_string_hash_key_block_param_store` BUILDFAIL→DIFF), each blocked on
mutable-String IDENTITY (`options[:dirs] << "x"` must be visible through the
hash, so the stored value must be an SpStr handle, not a copy). (3)
`test_range_local_passed_to_call` needs a run-time Range-kind dispatch (union
ends make Crystal's `Range#each` macro non-comparable). All patches reverted;
the tree is at HEAD. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32
rows, ledger agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,607 /
DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 268 / REFUSED 7,250**.
Recorded in `experiments/2026-11-05-hash-store-cluster-measured.md`.

Next item, evidence-ordered: (1) the mutable-String VALUE model (a stored value
shared as an SpStr handle, mutation visible through the hash) — the measured
blocker for the whole `Hash#[]=` cluster (three DIFFs otherwise); (2) a fresh
builtin-array receiver's widening (needs `String#bytes`'s `Array(UInt8)` element
arm); (3) the re-iterable enumerator value (`peek`/`rewind` source
re-evaluation; `test_issue_3229`); (4) the `update`-block translation; (5) the
bound-method VALUE model (134 programs; measured: 385 `.call` + 51 `&` sites);
(6) a compile-time `define_method` (needs an analyzer-synthesized scope;
measured); (7) the METHOD-VERSION family (10 DIFF rows); (8) the class-display
row `test_class_own_to_s_inspect_display`; (9) `value_leaves_logic` /
`nested_while_shared_header` (nil-extension / `__enum_` link); (10) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (11) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (12) the per-name refusal remainder (`<<` 147, `respond_to?`
58); (13) the BUILDFAIL frontier (268 — re-run the survey for the next
singleton).

Status (iteration 713, 2026-11-05): **widening hash argument via a method's
answer (1 BUILDFAIL→PASS).** The survey's largest `Hash#[]=` cluster needs a
hash passed to a widening parameter boxed where it is BUILT.
`cr_scan_hash_arg_boxing` already followed a parenthesised sequence and boxed a
literal argument (measured), but `st((lg(:b); mkhash))` — the value is a METHOD's
answer — was ignored because `cr_mark_hash_box` handles only a HashNode or a
local. The scan now follows a zero-argument bare call whose callee body TAIL is
a hash literal and marks that literal (the answer and the argument are the same
object, so the callee's stores must see the boxed spelling). Manifest delta
exactly ONE program; `test_hash_arg_through_sequence` BUILDFAIL→**PASS**,
byte-identical to CRuby, and the targeted 3-program run leaves the two sibling
`Hash#[]=` programs unchanged — no regressions, no new DIFF. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,607 expected / DIFF 32 (0
fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 268 expected / REFUSED 7,250**.
Recorded in `experiments/2026-11-05-hash-arg-method-answer.md`.

Next item, evidence-ordered: (1) the rest of the `Hash(…)#[]=` cluster — keys and
values widened on a boxed hash whose RECEIVER is a parameter/ivar with a
concrete spelling (measured siblings: `test_hash_store_boxed_returns`,
`test_hash_each_store_beside_appending_aset`, `test_string_hash_alias_block_param_store`,
`test_array_aset_boxed_index_widens`); (2) a fresh builtin-array receiver's
widening (needs `String#bytes`'s `Array(UInt8)` element arm); (3) the
re-iterable enumerator value (`peek`/`rewind` source re-evaluation;
`test_issue_3229`); (4) the `update`-block translation; (5) the bound-method
VALUE model (134 programs; measured: 385 `.call` + 51 `&` sites); (6) a
compile-time `define_method` (needs an analyzer-synthesized scope; measured);
(7) the METHOD-VERSION family (10 DIFF rows); (8) the class-display row
`test_class_own_to_s_inspect_display`; (9) `value_leaves_logic` /
`nested_while_shared_header` (nil-extension / `__enum_` link); (10) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (11) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (12) the per-name refusal remainder (`<<` 147, `respond_to?`
58); (13) the BUILDFAIL frontier (268 — re-run the survey for the next
singleton).

Status (iteration 712, 2026-11-05): **boxed-element dispatch landed (1
BUILDFAIL→PASS).** Iteration 710's three measured patches were landed together:
(1) `cr_recv_pin_kind` treats a zero-argument `values`/`keys` on a pinned boxed
hash as an array of SpValues (so `@h.values()[0].n` dispatches); (2)
`cr_recv_boxed` treats a `fetch` on a pinned boxed hash as the stored SpValue
(`h.fetch("x").n` dispatches); (3) a local bound from such a read whose analyzer
type is POLY/UNKNOWN is registered in `poly_elems` so calls dispatch (the
existing `spvalue_locals` registration covers a user-class-typed read), with
mutable Strings excluded — the first version dispatching `SpStr` handles
regressed `test_bang_result_through_shared_handle` and
`test_string_alias_out_of_container`, caught by the targeted subset before
landing. `test_hash_one_class_values_bounds` BUILDFAIL→**PASS**, byte-identical
to CRuby; manifest delta 3 programs (the gain plus two unchanged BUILDFAILs);
targeted 3-program run clean, no new DIFF. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows, ledger agree=107 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,606 expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 269 expected / REFUSED 7,250**. Recorded in
`experiments/2026-11-05-boxed-element-dispatch-landed.md`.

Next item, evidence-ordered: (1) a fresh builtin-array receiver's widening (needs
`String#bytes`'s `Array(UInt8)` element arm); (2) the re-iterable enumerator
value (`peek`/`rewind` source re-evaluation; `test_issue_3229`); (3) the
`update`-block translation; (4) the bound-method VALUE model (134 programs;
measured: 385 `.call` + 51 `&` sites); (5) a compile-time `define_method` (needs
an analyzer-synthesized scope; measured); (6) the METHOD-VERSION family (10 DIFF
rows); (7) the class-display row `test_class_own_to_s_inspect_display`; (8)
`value_leaves_logic` / `nested_while_shared_header` (nil-extension / `__enum_`
link); (9) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (10) the `Time.parse`/`rfc2822`/`httpdate` class
parsers, Time#localtime/#utc, Time#to_a and `Time#to_r`; (11) the per-name
refusal remainder (`<<` 147, `respond_to?` 58); (12) the BUILDFAIL frontier
(269 — re-run the survey for the next singleton).

Status (iteration 711, 2026-11-05): **run `20261105-110100` adopted (1,605
PASS).** The driver's delta run at the iteration-710 HEAD confirms **PASS 1,605
/ DIFF 32 / EXITDIFF 2 / BUILDFAIL 270 / REFUSED 7,250** over 9,159 programs,
and `crystal_corpus_gate.sh` reports PASS (1,605 baselined, 0 regressions). Its
two delta programs are exactly iterations 708–709, both gains:
`test_const_path_array_push_widens` BUILDFAIL→PASS (constant container widening)
and `test_array_push_lift_root` REFUSED→PASS (multi-argument push lift). The
baseline is re-baselined IN PLACE with those two rows; the DIFF inventory is
clean at **32 classified rows: 0 fixable, 26 structural, 6 environmental**. Gate
green (`JOBS=12`; manifest PASS, inventory PASS, ledger agree=107 refuse=19
diverge=2). No experiment note (no source change).

Next item, evidence-ordered: (1) the boxed-element method surface as ONE rung —
a single "emits an SpValue" predicate (builtin reads: values/keys yes, fetch
no — it unboxes), the local-bound-from-boxed-read registration, and the unbox
decision at the later call, all keyed off it (the measured patches are in
`experiments/2026-11-05-boxed-element-dispatch-measured.md`); (2) a fresh
builtin-array receiver's widening (needs `String#bytes`'s `Array(UInt8)` element
arm); (3) the re-iterable enumerator value (`peek`/`rewind` source
re-evaluation; `test_issue_3229`); (4) the `update`-block translation (blocked on
(1)); (5) the bound-method VALUE model (134 programs; measured: 385 `.call` + 51
`&` sites); (6) a compile-time `define_method` (needs an analyzer-synthesized
scope; measured); (7) the METHOD-VERSION family (10 DIFF rows); (8) the
class-display row `test_class_own_to_s_inspect_display`; (9) `value_leaves_logic`
/ `nested_while_shared_header` (nil-extension / `__enum_` link); (10) a
class-value `.new` surface for exceptions (`test_poly_set_backtrace`); (11) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (12) the per-name refusal remainder (`<<` 147, `respond_to?`
58); (13) the BUILDFAIL frontier (270 — re-run the survey for the next
singleton).

Status (iteration 710, 2026-11-05): **boxed-element dispatch measured, nothing
landed (no source change).** The frontier's top item was measured on
`test_hash_one_class_values_bounds` and found to be THREE coupled facts behind
one error: (1) a zero-argument `values`/`keys` on a pinned boxed hash answers an
array of SpValues — adding that arm to `cr_recv_pin_kind` makes
`@h.values()[0].n` emit `sp_send_any(…)` correctly (patch recorded); (2)
`h.fetch(…)` is a DIFFERENT shape, because the fetch path already UNBOXES to the
analyzer type, so it must not be claimed as boxed; (3) a local bound from a boxed
index read (`v = h[k]`) holds the SpValue and needs the `poly_elems`
registration, but that registration shares `cr_recv_boxed` with the fetch-unbox
decision and re-opens `w.not_nil!.n`. Landing the pieces separately regresses a
path the other relies on, so the correct fix is one "this expression emits an
SpValue" predicate with the fetch exception, plus the local registration. All
patches were reverted; the tree is at HEAD. Gate green (`JOBS=12`; manifest
PASS, inventory PASS at 32 rows, ledger agree=107 refuse=19 diverge=2). Counts
unchanged: **PASS 1,605 / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 270 / REFUSED 7,250**. Recorded in
`experiments/2026-11-05-boxed-element-dispatch-measured.md`.

Next item, evidence-ordered: (1) the boxed-element method surface as ONE rung —
a single "emits an SpValue" predicate (builtin reads: values/keys yes, fetch
no — it unboxes), the local-bound-from-boxed-read registration, and the unbox
decision at the later call, all keyed off it (the measured patches are in the
note); (2) a fresh builtin-array receiver's widening (needs
`String#bytes`'s `Array(UInt8)` element arm); (3) the re-iterable enumerator
value (`peek`/`rewind` source re-evaluation; `test_issue_3229`); (4) the
`update`-block translation (blocked on (1)); (5) the bound-method VALUE model
(134 programs; measured: 385 `.call` + 51 `&` sites); (6) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (7) the
METHOD-VERSION family (10 DIFF rows); (8) the class-display row
`test_class_own_to_s_inspect_display`; (9) `value_leaves_logic` /
`nested_while_shared_header` (nil-extension / `__enum_` link); (10) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (11) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (12) the per-name refusal remainder (`<<` 147, `respond_to?`
58); (13) the BUILDFAIL frontier (270 — re-run the survey for the next
singleton).

Status (iteration 709, 2026-11-05): **multi-argument push/append lift (1
REFUSED→PASS).** `test_array_push_lift_root`'s `[ints.first, 2].push("y", "z")`
took neither iteration 703's lift nor the store path because both were gated on
one argument. `cr_lit_push_needs_lift` now takes `(argv, argc)` and checks every
pushed argument against the literal's element types (splats skipped), and both
the store-path condition and the lift emission drop the `argc == 1` gate;
`append` takes the same route only on this widening shape. Measured first and
REVERTED: a lift for a FRESH builtin-call receiver (`"1 2".split << 3`) is
corpus-neutral and exposed `test_push_onto_fresh_typed_array` at
`String#bytes`, so it was dropped. The target is REFUSED→**PASS**,
byte-identical to CRuby (200 iterations of the GC-rooted multi-arg forms);
manifest delta exactly ONE program; the targeted 4-program run keeps every other
baseline status, no new DIFF, no exposure. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows, ledger agree=107 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,605 expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 270 expected / REFUSED 7,250**. Recorded in
`experiments/2026-11-05-multi-arg-push-lift.md`.

Next item, evidence-ordered: (1) the boxed-element method surface (`sp_send` on
a value read from a widened `Array(SpValue)`) — the measured blocker that holds
the container-element widening (one PASS and ten exposures) and most remaining
dispatch failures; (2) a fresh builtin-array receiver's widening (measured:
corpus-neutral alone; needs `String#bytes`'s `Array(UInt8)` element arm and the
`[(…).split << 3]` chain); (3) the re-iterable enumerator value (`peek`/`rewind`
source re-evaluation; `test_issue_3229`); (4) the `update`-block translation
(blocked on (1)); (5) the bound-method VALUE model (134 programs; measured: 385
`.call` + 51 `&` sites); (6) a compile-time `define_method` (needs an
analyzer-synthesized scope; measured); (7) the METHOD-VERSION family (10 DIFF
rows); (8) the class-display row `test_class_own_to_s_inspect_display`; (9)
`value_leaves_logic` / `nested_while_shared_header` (nil-extension / `__enum_`
link); (10) a class-value `.new` surface for exceptions (`test_poly_set_backtrace`);
(11) the `Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc,
Time#to_a and `Time#to_r`; (12) the per-name refusal remainder (`<<` 147,
`respond_to?` 58); (13) the BUILDFAIL frontier (270 — re-run the survey for the
next singleton).

Status (iteration 708, 2026-11-05): **constant array/hash widening (1
BUILDFAIL→PASS).** `test_const_path_array_push_widens` emitted `L = ["a"]` and
`sp_store_any(H::L, 64)` with `Array(String)` (no matching overload), and
`H::T[:s] = "v"` with `Hash(String, Int64)`. New `cr_const_push_widens` /
`cr_const_hash_widens` / `cr_const_init_value` scan the program for stores on a
constant by LEAF name (bare read and `H::L` path): a foreign pushed element
boxes the constant's array literal, a foreign `[]=` kind marks its hash literal
with the existing `cr_mark_hash_box`, and `cr_recv_pin_kind` reports the
constant as the boxed carrier (falling THROUGH when neither matches so the
existing empty-literal constant pin still applies — the first measurement
returned 0 there and regressed `test_empty_array_const` and
`test_gc_str_major_interval`; caught by the targeted subset and fixed before
landing). The target is BUILDFAIL→**PASS**, byte-identical to CRuby; manifest
delta exactly ONE program; the targeted 4-program run reports **4 PASS**, 0
regressions, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS
at 32 rows, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,604
expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 270
expected / REFUSED 7,251**. Recorded in
`experiments/2026-11-05-constant-container-widening.md`.

Next item, evidence-ordered: (1) the boxed-element method surface (`sp_send` on
a value read from a widened `Array(SpValue)`) — the measured blocker that holds
the container-element widening (one PASS and ten exposures) and most remaining
dispatch failures; (2) the same lift for a non-literal fresh push receiver
(`("1 2".split << 3)`) and the multi-argument push arm; (3) the re-iterable
enumerator value (`peek`/`rewind` source re-evaluation; `test_issue_3229`);
(4) the `update`-block translation (blocked on (1)); (5) the bound-method VALUE
model (134 programs; measured: 385 `.call` + 51 `&` sites); (6) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (7) the
METHOD-VERSION family (10 DIFF rows); (8) the class-display row
`test_class_own_to_s_inspect_display`; (9) `value_leaves_logic` /
`nested_while_shared_header` (nil-extension / `__enum_` link); (10) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (11) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (12) the per-name refusal remainder (`<<` 147, `respond_to?`
58); (13) the BUILDFAIL frontier (270 — re-run the survey for the next
singleton).

Status (iteration 707, 2026-11-05): **frontier re-measured, nothing landed (no
source change).** (1) The container-element widening from iteration 705 was
re-applied and re-measured over its twelve changed programs: **1
REFUSED→PASS** but **ten REFUSED→BUILDFAIL** exposures and one REFUSED→DIFF,
with ten DIFFERENT first seams (the boxed-element `sp_send` surface, `collect!`
on `Array(Array(Int64))`, `peek` on a Hash iterator, a union `merge`,
`sp_str_mul` with Int64, a nilable index into `Array(SpValue)`, `permutation`,
…), so it was reverted again — the widening cannot land before the
boxed-element dispatch. (2) `test_string_multiply_overflow`: CRuby 4.0.6 raises
NoMemoryError for `"x" * (1 << 60)` (its "string size too big" text is the C
backend's), so the deliberate `error-message-text` difference stands. (3) The
Time-container, Dir-NoMethodError and `+s`-identity singletons were triaged:
each needs a larger rung (poly-array element typing + Rational, a complete Dir
method allowlist, or mutable-String identity). (4) The next bounded candidate is
recorded with evidence: CONSTANT array widening (`H::L = ["a"]; H::L << 64`),
the constant counterpart of iteration 703's fresh-literal lift. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=107 refuse=19
diverge=2). Counts unchanged: **PASS 1,603 / DIFF 32 (0 fixable; 0 rows owed) /
EXITDIFF 2 / BUILDFAIL 271 / REFUSED 7,251**. Recorded in
`experiments/2026-11-05-boxed-container-retriage.md`.

Next item, evidence-ordered: (1) the boxed-element method surface (`sp_send` on
a value read from a widened `Array(SpValue)`) — the measured blocker that holds
the container-element widening (one PASS and ten exposures) and most remaining
dispatch failures; (2) CONSTANT array widening from a pushed element
(`test_const_path_array_push_widens`, measured); (3) the same lift for a
non-literal fresh push receiver (`("1 2".split << 3)`) and the multi-argument
push arm; (4) the re-iterable enumerator value (`peek`/`rewind` source
re-evaluation; `test_issue_3229`); (5) the `update`-block translation (blocked on
(1)); (6) the bound-method VALUE model (134 programs; measured: 385 `.call` + 51
`&` sites); (7) a compile-time `define_method` (needs an analyzer-synthesized
scope; measured); (8) the METHOD-VERSION family (10 DIFF rows); (9) the
class-display row `test_class_own_to_s_inspect_display`; (10) `value_leaves_logic`
/ `nested_while_shared_header` (nil-extension / `__enum_` link); (11) a
class-value `.new` surface for exceptions (`test_poly_set_backtrace`); (12) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc, Time#to_a
and `Time#to_r`; (13) the per-name refusal remainder (`<<` 147, `respond_to?`
58); (14) the BUILDFAIL frontier (271 — re-run the survey for the next
singleton).

Status (iteration 706, 2026-11-05): **run `20261105-094653` adopted (1,603
PASS).** The driver's delta run at the iteration-705 HEAD confirms **PASS 1,603
/ DIFF 32 / EXITDIFF 2 / BUILDFAIL 271 / REFUSED 7,251** over 9,159 programs,
and `crystal_corpus_gate.sh` reports PASS (1,603 baselined, 0 regressions). Its
twelve delta programs carry eight status changes against the previous baseline,
exactly iterations 702–705: `test_array_local_append_prepend_widen`,
`test_bundle_int_a`, `test_array_dig_nested_index_conversion`,
`test_boxed_dig_splat_keys`, `test_poly_recv_dig_splat`,
`test_poly_value_dig_recv_hold` and `test_subjectless_when_truthiness` →
**PASS**, plus `test_ptr_array_push_poly_value` BUILDFAIL→REFUSED (iteration
702's exposure, now honestly refused again). The baseline is re-baselined IN
PLACE with exactly those eight rows; the DIFF inventory is clean at **32
classified rows: 0 fixable, 26 structural, 6 environmental**. Gate green
(`JOBS=12`; manifest PASS, inventory PASS, ledger agree=107 refuse=19
diverge=2). No experiment note (no source change).

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch (691's poly `count` else arm), boxed-store,
boxed-merge-block and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (2) the boxed-element
method surface for a CONTAINER pushed into an array (iteration 705 measured: the
carrier itself works and one program passes, but the ten graded readers need
`sp_send` on boxed elements first); (3) the fresh obstacle survey's remaining
`SplatNode` member (`f.printf(…, *a)` — Crystal's printf macro cannot take a
runtime argument list) and the same lift for a non-literal fresh push receiver
(`[*a].append("s")`, `("1 2".split << 3)`); (4) the `update`-block translation
(measured, blocked on (1)); (5) the bound-method VALUE model (134 programs;
measured: 385 `.call` + 51 `&` sites); (6) a compile-time `define_method` (needs
an analyzer-synthesized scope; measured); (7) the METHOD-VERSION family (10 DIFF
rows); (8) the remaining class-display row `test_class_own_to_s_inspect_display`;
(9) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (10) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (11) the `Time.parse`/`rfc2822`/`httpdate` class
parsers, Time#localtime/#utc and Time#to_a; (12) the per-name refusal remainder
(`<<` 147, `respond_to?` 58); (13) the BUILDFAIL frontier (271 — re-run the
survey for the next singleton).

Status (iteration 705, 2026-11-05): **subjectless `case` truthiness (1
REFUSED→PASS).** `subjectless_when_truthiness` was refused on its
`case; when *l2` splat, but measuring the rest showed a hidden gap: a subjectless
case was emitted as `case nil when <cond>`, where Crystal's `===` answers false
for a true condition. `cr_emit_case` now emits a subjectless case as an
if/elsif chain testing each when condition for Ruby TRUTHINESS in source order
(a when with several conditions is their `or`): literal conditions fold
(`cr_lit_truthiness`, plus empty array/hash literals → true), a splat condition
takes the arm when any item is truthy (`(expr).any? { |w| sp_truthy(w) }`), and
everything else goes through the new `sp_truthy` helper (Bool answers itself,
Nil false, every other Object true; gated on `uses_truthy_pred`).
`subjectless_when_truthiness` REFUSED→**PASS**, byte-identical to CRuby. Manifest
delta exactly ONE program (`NEW-EMIT`), no new DIFF, no exposure, **0
regressions**. Measured this turn and REVERTED: widening an empty-array push of
a CONTAINER element to the boxed carrier — it gained `test_empty_array_push_container_elem`
but turned ten other REFUSED programs into BUILDFAIL exposures and one into a
DIFF (the boxed-element method surface), so the trade was refused. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,603 expected / DIFF 32 (0 fixable; 0 rows
owed) / EXITDIFF 2 / BUILDFAIL 271 expected / REFUSED 7,251**. Recorded in
`experiments/2026-11-05-subjectless-case-truthiness.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch (691's poly `count` else arm), boxed-store,
boxed-merge-block and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (2) the boxed-element
method surface for a CONTAINER pushed into an array (measured this turn: the
carrier itself works and one program passes, but the ten graded readers need
`sp_send` on boxed elements first); (3) the fresh obstacle survey's remaining
`SplatNode` member (`f.printf(…, *a)` — Crystal's printf macro cannot take a
runtime argument list) and the same lift for a non-literal fresh push receiver
(`[*a].append("s")`, `("1 2".split << 3)`); (4) the `update`-block translation
(measured, blocked on (1)); (5) the bound-method VALUE model (134 programs;
measured: 385 `.call` + 51 `&` sites); (6) a compile-time `define_method` (needs
an analyzer-synthesized scope; measured); (7) the METHOD-VERSION family (10 DIFF
rows); (8) the remaining class-display row `test_class_own_to_s_inspect_display`;
(9) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (10) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (11) the `Time.parse`/`rfc2822`/`httpdate` class
parsers, Time#localtime/#utc and Time#to_a; (12) the per-name refusal remainder
(`<<` 147, `respond_to?` 58); (13) the BUILDFAIL frontier (271 — re-run the
survey for the next singleton).

Status (iteration 704, 2026-11-05): **splatted `dig` + Ruby-faithful
conversion (4 REFUSED→PASS).** The fresh obstacle survey's `SplatNode`
sole-obstacle bucket led to `array_dig_nested_index_conversion`, whose only
refused construct was `[[1]].dig(*keys)`. A `dig` with a splat now collects
every key — fixed and spread, in source order — into one array literal and calls
`sp_dig_keys(recv, [a, *(b), c])` (Crystal's splat call takes a Tuple only). The
`uses_dig` helper block was also made Ruby-faithful: `sp_to_int_arg` implements
the `to_int` protocol (Integer/Float truncation, a user `to_int`, the nil
wording and the named-class TypeError), `sp_dig_step` uses it for Array indices
and raises `TypeError: <class> does not have #dig method` otherwise, and
`sp_dig_nm` raises Ruby's NoMethodError for a receiver with no dig (only an
INTERMEDIATE nil ends a dig as nil). Manifest delta 8 programs;
`array_dig_nested_index_conversion`, `boxed_dig_splat_keys`,
`poly_recv_dig_splat` and `poly_value_dig_recv_hold` are REFUSED→**PASS**
byte-identical to CRuby, and the targeted 8-program corpus run reports **8
PASS**, **0 regressions**, no new DIFF. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows, ledger agree=107 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,602 expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 271 expected / REFUSED 7,252**. Recorded in
`experiments/2026-11-05-dig-splat-and-conversion.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch (691's poly `count` else arm), boxed-store,
boxed-merge-block and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (2) the fresh obstacle
survey's remaining `SplatNode` members (`f.printf(…, *a)` and
`case; when *l2`), the same lift for a non-literal fresh push receiver
(`[*a].append("s")`, `("1 2".split << 3)`) and the multi-argument push arm —
measured, all still REFUSED; (3) the `update`-block translation (measured,
blocked on (1)); (4) the bound-method VALUE model (134 programs; measured: 385
`.call` + 51 `&` sites); (5) a compile-time `define_method` (needs an
analyzer-synthesized scope; measured); (6) the METHOD-VERSION family (10 DIFF
rows); (7) the remaining class-display row `test_class_own_to_s_inspect_display`;
(8) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (9) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (10) the `Time.parse`/`rfc2822`/`httpdate` class
parsers, Time#localtime/#utc and Time#to_a; (11) the per-name refusal remainder
(`<<` 147, `respond_to?` 58); (12) the BUILDFAIL frontier (271 — re-run the
survey for the next singleton).

Status (iteration 703, 2026-11-05): **fresh-literal push lift (1
BUILDFAIL→PASS).** `p [1, 2].push("x")` emitted
`[1_i64, 2_i64].tap { |t| sp_store_any(t, "x") }`, and `sp_store_any` has only
`Array(SpValue)` and `Array(T), x : T` overloads, so a concrete `Array(Int64)`
receiving a String matched neither. `cr_lit_push_needs_lift` now detects a
non-empty literal (no splat element) whose mapped element types do not include
the argument's mapped type (or whose argument has no concrete spelling), and the
store path emits the literal as the boxed carrier
`([sp_box(e0), …] of SpValue)`, so Ruby's run-time widening happens and the
`Array(SpValue)` overload is chosen; element evaluation order is unchanged.
`test_bundle_int_a` BUILDFAIL→**PASS**, byte-identical to CRuby; manifest delta
exactly ONE program, **0 regressions**, no new DIFF and no exposure. Same-type
pushes are untouched. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32
rows, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,598
expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 271
expected / REFUSED 7,256**. Recorded in
`experiments/2026-11-05-fresh-literal-push-lift.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch (691's poly `count` else arm), boxed-store,
boxed-merge-block and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (2) the same lift for a
NON-literal fresh receiver (`[*a].append("s")`, `("1 2".split << 3)`) and the
multi-argument push arm (`[a, 2].push("y", "z")`) — measured, all still
REFUSED; (3) the `update`-block translation (measured, blocked on (1)); (4) the
bound-method VALUE model (134 programs; measured: 385 `.call` + 51 `&` sites);
(5) a compile-time `define_method` (needs an analyzer-synthesized scope;
measured); (6) the METHOD-VERSION family (10 DIFF rows); (7) the remaining
class-display row `test_class_own_to_s_inspect_display`; (8) the SAME `__enum_`
link for `value_leaves_logic` / `nested_while_shared_header`; (9) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (10) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc and
Time#to_a; (11) the per-name refusal remainder (`<<` 147, `respond_to?` 58);
(12) the BUILDFAIL frontier (271 — re-run the survey for the next singleton).

Status (iteration 702, 2026-11-05): **one-argument `Array#append` follows
`push` (1 REFUSED→PASS, 1 exposure).** Iteration 686 gated the `append`→`push`
translation to two or more arguments because the one-argument forms exposed
five failures. Re-measured, the decisive seam is the BOXED-STORE arm's
receiver-name map: it renamed `prepend`→`unshift` but left `append` spelled
`append` (Crystal has no such method), and the emitter's own name-keyed SCANS
(`cr_find_pushed_elem` and the related push scans) did not list `append`, so a
typed literal pushed a foreign value with `append` was never widened to the
boxed carrier. The map now spells `append`→`push`, and every push/`<<`/`unshift`
name-keyed scan also accepts `append`; the EMISSION arms are otherwise
untouched, so an `append` whose push-shaped receiver the push arm does not cover
keeps the named refusal. `test_array_local_append_prepend_widen`
REFUSED→**PASS**, byte-identical to CRuby. Manifest delta exactly TWO programs:
that PASS plus one recorded REFUSED→BUILDFAIL exposure
(`test_ptr_array_push_poly_value`, whose push form fails identically — verified
by replacing its `append` line with `push`); the other three measured programs
stay REFUSED. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows,
ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,597 expected /
DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 272 expected /
REFUSED 7,256**. Recorded in
`experiments/2026-11-05-array-append-one-arg.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch (691's poly `count` else arm), boxed-store,
boxed-merge-block and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (2) the one-argument
`Array#append` RESIDUAL: the parameter/local lift form
(`test_array_push_lift_root`), the splat-literal form
(`test_array_push_lift_splat`) and `test_push_onto_fresh_typed_array` — all
refused because the push arm itself does not cover those shapes; (3) the
`update`-block translation (measured, blocked on (1)); (4) the bound-method
VALUE model (134 programs; measured: 385 `.call` + 51 `&` sites); (5) a
compile-time `define_method` (needs an analyzer-synthesized scope; measured);
(6) the METHOD-VERSION family (10 DIFF rows); (7) the remaining class-display
row `test_class_own_to_s_inspect_display`; (8) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (9) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (10) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc and
Time#to_a; (11) the per-name refusal remainder (`<<` 147, `respond_to?` 58);
(12) the BUILDFAIL frontier (272 — the `20261105-035440` survey's largest
cluster is 3 (`Hash(…)#[]=` key kind), then singletons dominated by `#[]=`
key/value kinds and `Array(SpValue)` stores — the boxed container model of (1)).

Status (iteration 701, 2026-11-05): **run `20261105-071355` adopted (1,596
PASS).** The driver's full corpus run at the iteration-700 HEAD confirms **PASS
1,596 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 271 / REFUSED 7,258** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,596 baselined, 0
regressions). Its four transitions against the previous baseline are exactly
iterations 696–700: `test_splat_builtin_predicate_family` (REFUSED→PASS),
`test_object_spaceship_default` (BUILDFAIL→PASS), `test_sort_by_bool_key`
(BUILDFAIL→PASS) and `test_hash_flatten_depth` (REFUSED→PASS). The baseline is
re-baselined IN PLACE with exactly those four rows; the DIFF inventory is clean
at **32 classified rows: 0 fixable, 26 structural, 6 environmental**. Gate
green (`JOBS=12`; manifest PASS, inventory PASS, ledger agree=107 refuse=19
diverge=2). No experiment note (no source change).

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch (691's poly `count` else arm), boxed-store,
boxed-merge-block and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (2) the one-argument
`Array#append` remainder (5 measured exposures) and the `update`-block
translation (measured, blocked on (1)); (3) the bound-method VALUE model (134
programs; measured: 385 `.call` + 51 `&` sites); (4) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (5) the
METHOD-VERSION family (10 DIFF rows); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (8) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (9) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc and
Time#to_a; (10) the per-name refusal remainder (`<<` 147, `respond_to?` 58);
(11) the BUILDFAIL frontier (271 — the `20261105-035440` survey's largest
cluster is 3 (`Hash(…)#[]=` key kind), then singletons dominated by `#[]=`
key/value kinds and `Array(SpValue)` stores — the boxed container model of (1)).

Status (iteration 700, 2026-11-05): **`Hash#flatten(depth)` (1
REFUSED→PASS).** Iteration 688 measured that Ruby's `Hash#flatten(depth)` IS
`to_a.flatten(depth)` and reverted a `.flatten`-chained spelling because a
negative depth ("flatten completely") has no bounded Crystal spelling. The
emitted form is now `(recv.to_a.map { |kv| [kv[0], kv[1]] })` followed by one
`flat_map { |e| e.is_a?(Array) ? e : [e] }` round per literal depth level (0
levels = the pairs array), and Crystal's full `.flatten` for a negative depth.
`flat_map` was probed to flatten one level on a union containing an Array and on
the nested pairs array, so no boxed carrier is needed; a NON-literal depth is
refused by name (the round count must be static). Manifest delta exactly ONE
program (`test_hash_flatten_depth`, NEW-EMIT) and its seven `p` lines are
byte-identical to CRuby; **0 PASS regressions**, no new DIFF. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,596 expected / DIFF 32 (0
fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 271 / REFUSED 7,258**. Recorded
in `experiments/2026-11-05-hash-flatten-depth.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch (691's poly `count` else arm), boxed-store,
boxed-merge-block and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (2) the one-argument
`Array#append` remainder (5 measured exposures) and the `update`-block
translation (measured, blocked on (1)); (3) the bound-method VALUE model (134
programs; measured: 385 `.call` + 51 `&` sites); (4) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (5) the
METHOD-VERSION family (10 DIFF rows); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (8) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (9) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc and
Time#to_a; (10) the per-name refusal remainder (`<<` 147, `respond_to?` 58);
(11) the BUILDFAIL frontier (271 — the `20261105-035440` survey's largest
cluster is 3 (`Hash(…)#[]=` key kind), then singletons dominated by `#[]=`
key/value kinds and `Array(SpValue)` stores — the boxed container model of (1)).

Status (iteration 699, 2026-11-05): **`sort_by!` through the Ruby comparator +
Bool/nil `<=>` (1 BUILDFAIL→PASS).** `test_sort_by_bool_key`'s
`b.sort_by! { |x| false }` failed inside Crystal's stdlib `sort_by!`
(`undefined method '<=>' for Bool`). `sort_by!` with a block on an Array now
emits `sp_sort_by_bang_any(recv) { … }`, which sorts a fresh array with the
existing stable `sp_sort_by_any` lowering and `replace`s the receiver's
contents (identity, aliases and the self-answer all hold; Ruby's `sort_by` is
stable, Crystal's stdlib one is not). `sp_cmp_any` gained the Bool arm (0 for
equal values, the cmp_failed ArgumentError otherwise — Ruby's Object#<=>) and
the two-nil arm, and `sp_cmp_user` renders `true`/`false`/`nil` on the right by
inspect. `cr_emit_binop_call` also spells a Bool-pair `<=>` in VALUE position as
`(recv == arg ? 0 : nil)`. Manifest delta 40 programs (the shared comparator
prelude plus the `sort_by!` route); a 40-program targeted corpus run reports 36
PASS / 4 BUILDFAIL with the target the ONLY status change against the baseline
(BUILDFAIL→PASS) — **0 PASS regressions**, no new DIFF. Gate green (`JOBS=12`;
manifest PASS, inventory PASS at 32 rows, ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,595 expected / DIFF 32 (0 fixable; 0 rows owed) /
EXITDIFF 2 / BUILDFAIL 271 expected / REFUSED 7,259**. Measured residual: Crystal's
`sort` calls the comparator in the opposite operand order from CRuby's on a
two-element receiver, so an incomparable pair's error message names the operands
reversed (recorded in the note; no corpus program prints one through the new
arms). Recorded in `experiments/2026-11-05-sortby-bang-noncomparable-keys.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch (691's poly `count` else arm), boxed-store,
boxed-merge-block and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (2) the one-argument
`Array#append` remainder (5 measured exposures) and the `update`-block
translation (measured, blocked on (1)); (3) the bound-method VALUE model (134
programs; measured: 385 `.call` + 51 `&` sites); (4) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (5) the
METHOD-VERSION family (10 DIFF rows); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (8) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (9) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc and
Time#to_a; (10) `Hash#flatten`'s negative depth; (11) the per-name refusal
remainder (`<<` 147, `respond_to?` 58); (12) the BUILDFAIL frontier (271 — the
`20261105-035440` survey's largest cluster is 3 (`Hash(…)#[]=` key kind), then
singletons dominated by `#[]=` key/value kinds and `Array(SpValue)` stores — the
boxed container model of (1)).

Status (iteration 698, 2026-11-05): **Ruby's Object#<=> fallback (1
BUILDFAIL→PASS).** `test_object_spaceship_default` (`o <=> o`, `o <=> C.new`,
`o <=> D.new`) emitted a native `<=>`, which Crystal's Object does not define.
`cr_emit_binop_call` now emits Ruby's Object#<=> rule for a pair of user objects
whose class defines no `<=>` of its own: `(recv == arg ? 0 : nil)` when the
classes match or either defines `==`, and the static `nil` when the classes
differ and neither does (Ruby's Object#== is identity there). CRuby probe:
`Object#<=>` answers 0 for `self == other` and nil otherwise (verified with a
class whose `==` is always true). Manifest delta exactly ONE program,
byte-identical to CRuby, **0 PASS regressions**, no new DIFF. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,594 expected / DIFF 32 (0
fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 272 expected / REFUSED 7,259**.
Recorded in `experiments/2026-11-05-object-spaceship-default.md`. (The
`test_sort_by_bool_key` singleton is NOT this fix: it fails inside Crystal's
stdlib `sort_by!`, which needs a Comparable key — a separate seam.)

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch (691's poly `count` else arm), boxed-store,
boxed-merge-block and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (2) a `sort_by`/`sort_by!`
whose block answers a NON-Comparable key (Bool, Array, a user object) must route
through the `sp_sort_by_any` helper (Ruby's comparator), not Crystal's stdlib
`sort_by!` (`test_sort_by_bool_key`, one measured singleton); (3) the
one-argument `Array#append` remainder (5 measured exposures) and the
`update`-block translation (measured, blocked on (1)); (4) the bound-method VALUE
model (134 programs; measured: 385 `.call` + 51 `&` sites); (5) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (6) the
METHOD-VERSION family (10 DIFF rows); (7) the remaining class-display row
`test_class_own_to_s_inspect_display`; (8) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (9) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (10) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc and
Time#to_a; (11) `Hash#flatten`'s negative depth; (12) the per-name refusal
remainder (`<<` 147, `respond_to?` 58); (13) the BUILDFAIL frontier (272 — the
`20261105-035440` survey's largest cluster is 3 (`Hash(…)#[]=` key kind), then
248 singletons dominated by `#[]=` key/value kinds and `Array(SpValue)` stores —
the boxed container model of (1)).

Status (iteration 697, 2026-11-05): **run `20261105-055305` adopted (1,592
PASS).** The driver's delta run at the iteration-695 HEAD (`910b7f96a`) confirms
**PASS 1,592 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 274 / REFUSED 7,259** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,592 baselined, 0
regressions). Its two delta programs are `test_hash_value_p` (692's alias,
**REFUSED→PASS**) and `test_splat_builtin_predicate_family` (694's exposure,
still BUILDFAIL at that HEAD; iteration 696 turned it into a PASS afterwards).
The baseline is re-baselined IN PLACE with exactly ONE row
(`test_hash_value_p` REFUSED→PASS); the splat row is deliberately left REFUSED
because the run's BUILDFAIL state predates 696, so HEAD reads PASS 1,593 /
BUILDFAIL 273 / REFUSED 7,259. The DIFF inventory is clean at **32 classified
rows: 0 fixable, 26 structural, 6 environmental**. Gate green (`JOBS=12`;
ledger agree=107 refuse=19 diverge=2). No experiment note (no source change).

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch (691's poly `count` else arm), boxed-store,
boxed-merge-block and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (2) the one-argument
`Array#append` remainder (5 measured exposures) and the `update`-block
translation (measured, blocked on (1)); (3) the bound-method VALUE model (134
programs; measured: 385 `.call` + 51 `&` sites); (4) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (5) the
METHOD-VERSION family (10 DIFF rows); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (8) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (9) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc and
Time#to_a; (10) `Hash#flatten`'s negative depth; (11) the per-name refusal
remainder (`<<` 147, `respond_to?` 58); (12) the BUILDFAIL frontier (273 — the
`20261105-035440` survey's largest cluster is 3
(`Hash(…)#[]=` key kind mismatch), then 248 singletons: the `#[]=` key/value
kind clusters and `Array(SpValue)` stores are the bulk — mostly the boxed
container model of (1)).

Status (iteration 696, 2026-11-05): **Hash arity table + splat-expanded `split`
limit (1 REFUSED→PASS).** Iteration 694's recorded pair was landed together: (1)
`cr_emit_call` emits Ruby's `ArgumentError: wrong number of arguments (given N,
expected X)` for a Hash receiver whose call count is outside the name's own Ruby
arity (`[]`/`key?`/`has_key?`/`include?`/`member?`/`delete`/`key`/`value?`/
`has_value?` exactly 1, `fetch` 1..2), because the splat desugar widens a name's
arity across the classes that spell it (`delete` is String#delete's "1+" too);
and (2) the `String#split` arm now emits Ruby's `TypeError` for a String/mutable
String/Symbol/nil limit (`no implicit conversion of <class> into Integer`, the
nil wording special-cased) and truncates a Float limit with `.to_i64`, since
Ruby's limit goes through `to_int`. Manifest delta exactly ONE program
(`test_splat_builtin_predicate_family` **REFUSED→PASS**), byte-identical to
CRuby (both exit 0), **0 PASS regressions**, no new DIFF. Gate green (`JOBS=12`;
manifest PASS, inventory PASS at 32 rows, ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,593 expected / DIFF 32 (0 fixable; 0 rows owed) /
EXITDIFF 2 / BUILDFAIL 274 expected / REFUSED 7,258**. Recorded in
`experiments/2026-11-05-hash-arity-table-split-limit.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch (691's poly `count` else arm), boxed-store,
boxed-merge-block and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (2) the one-argument
`Array#append` remainder (5 measured exposures) and the `update`-block
translation (measured, blocked on (1)); (3) the bound-method VALUE model (134
programs; measured: 385 `.call` + 51 `&` sites); (4) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (5) the
METHOD-VERSION family (10 DIFF rows); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (8) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (9) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc and
Time#to_a; (10) `Hash#flatten`'s negative depth; (11) the per-name refusal
remainder (`<<` 147, `respond_to?` 58); (12) the BUILDFAIL frontier (274 — re-run
the survey for the next singleton).

Status (iteration 695, 2026-11-05): **run `20261105-035440` adopted (1,591
PASS).** The driver's delta run at the iteration-689 HEAD confirms **PASS 1,591 /
DIFF 32 / EXITDIFF 2 / BUILDFAIL 273 / REFUSED 7,261** over 9,159 programs, and
`crystal_corpus_gate.sh` reports PASS (1,588 baselined, 0 regressions). Its four
transitions are exactly iterations 686–687: `test_array_push_multi_arg`,
`test_hash_replace_variants` and `test_hash_transform_keys_bang` REFUSED→PASS
plus 687's recorded REFUSED→BUILDFAIL exposure
(`test_hash_block_valued_next`). Iteration 692 (`Hash#value?` → `has_value?`) and
its exposure landed after this run's HEAD, so HEAD expects **PASS 1,592 /
BUILDFAIL 274 / REFUSED 7,259**. The baseline is re-baselined IN PLACE (four
changed status rows, order and row count unchanged); the DIFF inventory is
already clean at **32 classified rows: 0 fixable, 26 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No
experiment note (no source change).

Next item, evidence-ordered: (1) the splat-expanded `split` limit type check
(Ruby's TypeError for a non-Integer limit) TOGETHER with the measured-correct Hash
arity table — the pair turns `test_splat_builtin_predicate_family` into a PASS;
(2) the re-iterable / boxed-container VALUE rungs — the fact behind every
remaining dispatch (691's poly `count` else arm), boxed-store, boxed-merge-block
and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (3) the one-argument
`Array#append` remainder (5 measured exposures) and the `update`-block
translation (measured, blocked on (2)); (4) the bound-method VALUE model (134
programs; measured: 385 `.call` + 51 `&` sites); (5) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (6) the
METHOD-VERSION family (10 DIFF rows); (7) the remaining class-display row
`test_class_own_to_s_inspect_display`; (8) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (9) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (10) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc and
Time#to_a; (11) `Hash#flatten`'s negative depth; (12) the per-name refusal
remainder (`<<` 147, `respond_to?` 58); (13) the BUILDFAIL frontier (273 — re-run
the survey for the next singleton).

Status (iteration 694, 2026-11-05): **Hash per-name arity table for the
splatted-builtin raises — measured and reverted (no source change).**
Iteration 693's correction was implemented: each Hash name's own Ruby arity
decides (`[]`/`key?`/`has_key?`/`include?`/`member?`/`delete`/`key`/`value?`/
`has_value?` exactly 1, `fetch` 1..2), with Ruby's `ArgumentError` emitted for a
call outside its range. Manifest delta: exactly ONE program
(`test_splat_builtin_predicate_family`), and the eleven PASS→DIFF regressions of
693 are GONE (the table fixed them as predicted) — but the target still moves
REFUSED→BUILDFAIL and stops at its next seam
(`expected argument #3 to 'sp_ruby_split' to be (Int64 | Nil), not String`), so no
gain and one exposure ⇒ reverted. The arity table must land TOGETHER with the
splat-expanded `split` limit type check (Ruby's TypeError) so the program reaches
PASS. Gate green (`--fast`; manifest PASS, inventory PASS at 32 rows, ledger
agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,592 expected / DIFF 32
(0 fixable; 0 rows owed) / BUILDFAIL 274 expected / REFUSED 7,259**. Recorded in
`experiments/2026-11-05-hash-arity-table.md`.

Next item, evidence-ordered: (1) the splat-expanded `split` limit type check
(Ruby's TypeError for a non-Integer limit) TOGETHER with the measured-correct Hash
arity table — the pair turns `test_splat_builtin_predicate_family` into a PASS;
(2) the re-iterable / boxed-container VALUE rungs — the fact behind every
remaining dispatch (691's poly `count` else arm), boxed-store, boxed-merge-block
and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (3) the one-argument
`Array#append` remainder (5 measured exposures) and the `update`-block
translation (measured, blocked on (2)); (4) the bound-method VALUE model (134
programs; measured: 385 `.call` + 51 `&` sites); (5) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (6) the
METHOD-VERSION family (10 DIFF rows); (7) the remaining class-display row
`test_class_own_to_s_inspect_display`; (8) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (9) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (10) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc and
Time#to_a; (11) `Hash#flatten`'s negative depth; (12) the per-name refusal
remainder (`<<` 147, `respond_to?` 58); (13) the BUILDFAIL frontier (272 — re-run
the survey for the next singleton).

Status (iteration 693, 2026-11-05): **Hash wrong-arity raises for a splatted call
— measured, REGRESSED, reverted (no source change).**
`test_splat_builtin_predicate_family` fails at compile time where Ruby raises at
run time: a splatted `Hash#delete(*[a, b])` / `Hash#[](*[a, b])` expands to two
arguments and Crystal's own methods reject the extra one. An arm emitting Ruby's
`ArgumentError` for a Hash receiver whose `delete`/`[]`/`fetch`/`key?` call had a
count other than one was measured and the first subset run reported **ELEVEN
PASS→DIFF regressions** plus two REFUSED→BUILDFAIL exposures — `fetch(key,
default)` legitimately takes two arguments and the blanket rule misfired on
shapes the emitting paths already lower. Reverted immediately (never land a
regression). The next attempt must key on a per-name ARITY TABLE (Ruby's
`[]`/`key?` are 1, `fetch` is 1..2, `delete` is 1), not a blanket count. Gate
green (`--fast`; manifest PASS, inventory PASS at 32 rows, ledger agree=107
refuse=19 diverge=2). Counts unchanged: **PASS 1,592 expected / DIFF 32 (0
fixable; 0 rows owed) / BUILDFAIL 274 expected / REFUSED 7,259**. Recorded in
`experiments/2026-11-05-hash-arity-raises.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch (iteration 691's poly `count` else arm),
boxed-store, boxed-merge-block and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (2) a per-name ARITY TABLE
for the splatted-builtin raises (693's measured correction —
`[]`/`key?` 1, `fetch` 1..2, `delete` 1) so `test_splat_builtin_predicate_family`
can proceed past its `split`-limit type error; (3) the one-argument
`Array#append` remainder (5 measured exposures) and the `update`-block
translation (measured, blocked on (1)); (4) the bound-method VALUE model (134
programs; measured: 385 `.call` + 51 `&` sites); (5) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (6) the
METHOD-VERSION family (10 DIFF rows); (7) the remaining class-display row
`test_class_own_to_s_inspect_display`; (8) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (9) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (10) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc and
Time#to_a (needs the boxed carrier); (11) `Hash#flatten`'s negative depth; (12)
the per-name refusal remainder (`<<` 147, `respond_to?` 58); (13) the BUILDFAIL
frontier (272 — re-run the survey for the next singleton).

Status (iteration 692, 2026-11-05): **`Hash#value?` is `has_value?` (1
REFUSED→PASS, 1 exposure).** Ruby's `Hash#value?(v)` IS `Hash#has_value?(v)`,
which Crystal defines — a pure alias (20 programs name it). The Hash `value?`
refusal entry was removed and `cr_translate_name` maps `value?` → `has_value?`
for a hash receiver with no user method of the name (probe: `{a: 1,
b: 2}.value?(2)` → true, `value?(3)` → false, identical to CRuby). Manifest delta
2 programs: `test_hash_value_p` **REFUSED→PASS** plus one recorded
REFUSED→BUILDFAIL exposure (`test_splat_builtin_predicate_family`, which then
fails at a two-argument `Hash#delete`), **0 PASS regressions**. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,592
expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 274 expected
/ REFUSED 7,259**. Recorded in `experiments/2026-11-05-hash-value-alias.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch (including iteration 691's poly `count`
else arm), boxed-store, boxed-merge-block and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (2) the one-argument
`Array#append` remainder (5 measured exposures), the `update`-block translation
and `test_splat_builtin_predicate_family`'s two-argument `Hash#delete` (all
measured); (3) the bound-method VALUE model (134 programs; measured: 385 `.call`
+ 51 `&` sites); (4) a compile-time `define_method` (needs an
analyzer-synthesized scope; measured); (5) the METHOD-VERSION family (10 DIFF
rows); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (8) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (9) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc and
Time#to_a (needs the boxed carrier); (10) `Hash#flatten`'s negative depth; (11)
the per-name refusal remainder (`<<` 147, `respond_to?` 58); (12) the BUILDFAIL
frontier (272 — re-run the survey for the next singleton).

Status (iteration 691, 2026-11-05): **a poly `count` dispatched in a `case`
measured and reverted (no source change).** `test_poly_string_count_object_count`
needs a runtime dispatch for a zero-argument `count` on a poly receiver whose
program defines its own `Object#count`: String/mutable-String arms raise Ruby's
ArgumentError (iteration 680's arm), Array/Hash arms are the size, and everything
else answers the program's own method. A `case` emitted at the CALL SITE (so the
else arm could name the program's method) fired correctly, but the else arm
`count()` does not resolve: the program's `class Object; def count = …; end` is
emitted as an instance method inside a `class Object` reopen, not a top-level
function, and a receiver-typed call in the else arm hits the same wall (no common
`count` on the union). Reverted; the shape needs the boxed/kind dispatch
(`sp_box_send`). Gate green (`--fast`; manifest PASS, inventory PASS at 32 rows,
ledger agree=107 refuse=19 diverge=2). Counts unchanged from iteration 690:
**PASS 1,588 adopted / 1,591 expected at HEAD / DIFF 32 (0 fixable; 0 rows owed) /
BUILDFAIL 272 adopted (273 expected) / REFUSED 7,265 adopted (7,261 expected)**.
Recorded in `experiments/2026-11-05-poly-count-dispatch.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch (including the poly `count` else arm),
boxed-store, boxed-merge-block and enumerator failure measured so far
(669/670/677/678/680/682/683/689/691/649/633/636/646); (2) the one-argument
`Array#append` remainder (5 measured exposures) and the `update`-block
translation (measured, blocked on (1)); (3) the bound-method VALUE model (134
programs; measured: 385 `.call` + 51 `&` sites); (4) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (5) the
METHOD-VERSION family (10 DIFF rows); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (8) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (9) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, Time#localtime/#utc and
Time#to_a (a heterogeneous 10-field array — needs the boxed carrier); (10)
`Hash#flatten`'s negative depth; (11) the per-name refusal remainder (`<<` 147,
`respond_to?` 58); (12) the BUILDFAIL frontier (272 — re-run the survey for the
next singleton).

Status (iteration 690, 2026-11-05): **run `20261105-023427` adopted (1,588
PASS).** The driver's delta run at the iteration-684 HEAD (`e3d73c4b3`) confirms
**PASS 1,588 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 272 / REFUSED 7,265** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,586 baselined, 0
regressions). Its two transitions are exactly iteration 684
(`test_frozen_string_global_survives_gc`, `test_string_dedup_frozen_self`, both
REFUSED→PASS); iteration 686 (multi-argument `Array#append`) and 687
(`Hash#replace` with matching K/V) landed AFTER this run's HEAD and are still to
be confirmed — expected at HEAD: **PASS 1,591 / BUILDFAIL 273 / REFUSED 7,261**.
The baseline is re-baselined IN PLACE (two changed status rows, order and row
count unchanged); the DIFF inventory is already clean at **32 classified rows: 0
fixable, 26 structural, 6 environmental**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). No experiment note (no source change).

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch, boxed-store, boxed-merge-block and
enumerator failure measured so far (669/670/677/678/680/682/683/689/649/633/636/646);
(2) the one-argument `Array#append` remainder (5 measured exposures) and the
`update`-block translation (measured, blocked on (1)); (3) the bound-method VALUE
model (134 programs; measured: 385 `.call` + 51 `&` sites); (4) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (5) the
METHOD-VERSION family (10 DIFF rows); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (8) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (9) the
`Time.parse`/`rfc2822`/`httpdate` class parsers and Time#localtime/#utc; (10)
`Hash#flatten`'s negative depth; (11) the per-name refusal remainder (`<<` 147,
`respond_to?` 58 — measured as risky/needing the value model); (12) the BUILDFAIL
frontier (272 — re-run the survey for the next singleton).

Status (iteration 689, 2026-11-05): **`Hash#update` with a block as `merge!`
implemented, measured and reverted (no source change).** Ruby's `Hash#update` IS
`merge!` (the conflict block is `|key, old, new|` in both languages — probed;
Crystal's own `update` yields only the old value), so the block form was
translated to `merge!` in `cr_translate_name`; the probe matched CRuby exactly.
Manifest delta 3 programs, all emitted and run: **zero gains** — the target
(`test_hash_block_valued_next`, 687's exposure) then fails at
`argument #2 of yield expected to be SpValue, not (Int64 | SpValue)` (the boxed
merge-block value model) and the second program exposes a new seam, so three
downgrades and no PASS ⇒ reverted. The translation is exact but cannot land
before the value-model rung. Gate green (`--fast`; manifest PASS, inventory PASS
at 32 rows, ledger agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,591
/ DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 273 / REFUSED
7,261**. Recorded in `experiments/2026-11-05-hash-update-block.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch, boxed-store, boxed-merge-block and
enumerator failure measured so far (669/670/677/678/680/682/683/689/649/633/636/646);
(2) the one-argument `Array#append` remainder (5 measured exposures) and
`test_hash_block_valued_next` / the `update`-block translation (measured, blocked
on (1)); (3) the bound-method VALUE model (134 programs; measured: 385 `.call` +
51 `&` sites); (4) a compile-time `define_method` (needs an analyzer-synthesized
scope; measured); (5) the METHOD-VERSION family (10 DIFF rows); (6) the remaining
class-display row `test_class_own_to_s_inspect_display`; (7) the SAME `__enum_`
link for `value_leaves_logic` / `nested_while_shared_header`; (8) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (9) the
`Time.parse`/`rfc2822`/`httpdate` class parsers and Time#localtime/#utc; (10)
`Hash#flatten`'s negative depth (measured: needs an explicit refusal or a
recursive helper); (11) the per-name refusal remainder (`<<` 147, `respond_to?`
58 — measured as risky/needing the value model); (12) the BUILDFAIL frontier (273
— re-run the survey for the next singleton).

Status (iteration 688, 2026-11-05): **`Hash#flatten` implemented, measured and
reverted (no source change).** Ruby's `Hash#flatten(depth = 1)` answers its
`[key, value]` pairs flattened; Crystal's `Hash#to_a` yields Tuples (which
`Array#flatten` does not descend) and its `flatten` takes no depth argument
(probed), so the emission was the pairs array with `.flatten` chained `depth`
times for a literal depth (the probe matched CRuby at depths 0/1/2). Manifest
delta: exactly ONE program — `test_hash_flatten_depth`, REFUSED→BUILDFAIL,
because its `h.flatten(-1)` (flatten completely) has no bounded Crystal spelling
and fell through. The other `Hash#flatten`-refusing programs never reach the arm,
so no gain and one exposure; reverted. Conclusion recorded: `Hash#flatten` needs
either an explicit refusal of the negative depth or a small recursive helper.
Gate green (`--fast`; manifest PASS, inventory PASS at 32 rows, ledger agree=107
refuse=19 diverge=2). Counts unchanged: **PASS 1,591 / DIFF 32 (0 fixable; 0 rows
owed) / EXITDIFF 2 / BUILDFAIL 273 / REFUSED 7,261**. Recorded in
`experiments/2026-11-05-hash-flatten-measured.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch, boxed-store and enumerator failure
measured so far (669/670/677/678/680/682/683/649/633/636/646); (2) the
one-argument `Array#append` remainder (5 measured exposures) and
`test_hash_block_valued_next` (687's exposure); (3) the bound-method VALUE model
(134 programs; measured: 385 `.call` + 51 `&` sites); (4) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (5) the
METHOD-VERSION family (10 DIFF rows); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (8) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (9) the
`Time.parse`/`rfc2822`/`httpdate` class parsers and Time#localtime/#utc (Ruby
mutates the receiver; Crystal's Time is immutable); (10) `Hash#flatten`'s negative
depth (measured: needs an explicit refusal or a recursive helper); (11) the
per-name refusal remainder (`<<` 147, `respond_to?` 58 — measured as
risky/needing the value model); (12) the BUILDFAIL frontier (273 — re-run the
survey for the next singleton).

Status (iteration 687, 2026-11-05): **`Hash#replace` with matching K/V goes
through a helper (2 REFUSED→PASS, 1 exposure).** Ruby's `Hash#replace(other)`
swaps the receiver's CONTENTS in place and answers the receiver; Crystal's Hash
has no such method (10 programs first-refused on it). `sp_hash_replace`
(`h.clear; other.each { |k, v| h[k] = v }; h`, one K/V pair) is exact: the
receiver's identity and aliases stay valid and it answers the receiver. The Hash
`replace` refusal now stands only when the single argument does not share the
receiver's analyzer type, and a matching `replace` routes through the gated
helper. Manifest delta 3 programs: `test_hash_replace_variants` and
`test_hash_transform_keys_bang` **REFUSED→PASS**, plus one recorded
REFUSED→BUILDFAIL exposure (`test_hash_block_valued_next`), **0 PASS
regressions**. Gate green (`JOBS=12`; the first run reported the documented
difference-test flake — `GATE FAIL: difference ledger` — and the re-run with
`--jobs 12` passed, agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,591
expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 273
expected / REFUSED 7,261**. Recorded in
`experiments/2026-11-05-hash-replace.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch, boxed-store and enumerator failure
measured so far (669/670/677/678/680/682/683/649/633/636/646); (2) the
one-argument `Array#append` remainder (5 measured exposures) and
`test_hash_block_valued_next` (687's exposure); (3) the bound-method VALUE model
(134 programs; measured: 385 `.call` + 51 `&` sites); (4) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (5) the
METHOD-VERSION family (10 DIFF rows); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (8) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (9) the
`Time.parse`/`rfc2822`/`httpdate` class parsers and Time#localtime/#utc; (10) the
per-name refusal remainder (`<<` 147, `respond_to?` 58 — measured as
risky/needing the value model); (11) the BUILDFAIL frontier (273 — re-run the
survey for the next singleton).

Status (iteration 686, 2026-11-05): **a multi-argument `Array#append` is `push`
(1 REFUSED→PASS).** `append` was refused by the container table with the
self-contradictory message `Crystal spells Array#append `push`` — the emitter
knew the translation but refused it, because the push arm's boxed/lifted receiver
machinery came later. Translating EVERY `Array#append` was measured first: 7
programs moved with one REFUSED→PASS and FIVE REFUSED→BUILDFAIL exposures (the
one-argument receivers still hit lifted/boxed shapes the push arm does not
cover). The change therefore gates the translation to the MULTI-argument form
(`argc >= 2`), where Ruby's `append(a, b, …)` and Crystal's `push(a, b, …)` agree
exactly: `cr_missing_method` keeps the named refusal below two arguments and
`cr_translate_name` maps `append` → `push` for an Array/object-array receiver with
two or more. Manifest delta exactly 1 program
(`test_array_push_multi_arg` REFUSED→PASS), **0 regressions**, no exposures. Gate
green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,589 expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 272 /
REFUSED 7,264**. Recorded in
`experiments/2026-11-05-array-append-multi-arg.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch, boxed-store and enumerator failure
measured so far (669/670/677/678/680/682/683/649/633/636/646): the receiver pin
must see through a getter call, a union's members must be carried beside
`cr_value_emitted_union`, `cr_call_may_nil` needs a chain-wide bare callee
lookup, and a stored enumerator needs its SOURCE (for `rewind`/`peek`/inspect);
(2) the one-argument `Array#append` remainder (5 measured exposures: the push
arm's lifted/boxed receiver shapes); (3) the bound-method VALUE model (134
programs; measured: 385 `.call` + 51 `&` sites, needs the value not a rewrite);
(4) a compile-time `define_method` (needs an analyzer-synthesized scope;
measured); (5) the METHOD-VERSION family (10 DIFF rows); (6) the remaining
class-display row `test_class_own_to_s_inspect_display`; (7) the SAME `__enum_`
link for `value_leaves_logic` / `nested_while_shared_header`; (8) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (9) the
`Time.parse`/`rfc2822`/`httpdate` class parsers and Time#localtime/#utc; (10) the
per-name refusal remainder (`<<` 147, `respond_to?` 58 — measured as
risky/needing the value model); (11) the BUILDFAIL frontier (272 — re-run the
survey for the next singleton).

Status (iteration 685, 2026-11-05): **`"lit".frozen?` answers from the literal's
frozen flag (corpus-neutral, probe-verified).** Iteration 480's static `frozen?`
arm answers `true` for the immediate kinds and `false` for every other kind once
the program has no `freeze` call, but EXCLUDED a String receiver because the
`# frozen_string_literal: true` pragma was thought invisible; it is not — Prism
records it per literal in the node's `fzl` flag. A `NK_StringNode` receiver now
answers from that flag (still gated on no `freeze` call), while any other String
value (computed, `dup`, `SpStr`) keeps its refusal. Manifest delta ZERO programs
(no corpus program asks a literal); kept as an exact answer, like 680's arm.
Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Counts unchanged:
**PASS 1,588 expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 272 / REFUSED 7,265**. Recorded in
`experiments/2026-11-05-string-literal-frozen.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch, boxed-store and enumerator failure
measured so far (669/670/677/678/680/682/683/649/633/636/646): the receiver pin
must see through a getter call, a union's members must be carried beside
`cr_value_emitted_union`, `cr_call_may_nil` needs a chain-wide bare callee
lookup, and a stored enumerator needs its SOURCE (for `rewind`/`peek`/inspect);
(2) the bound-method VALUE model (134 programs; measured: 385 `.call` + 51 `&`
sites, needs the value not a rewrite); (3) a compile-time `define_method` (needs
an analyzer-synthesized scope; measured); (4) the METHOD-VERSION family (10 DIFF
rows); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (7) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers, and Time#localtime/#utc (Ruby
mutates the receiver; Crystal's Time is immutable — a value-model rung); (9) the
`freeze` remainder (a mutable `SpStr` needs a frozen bit) and other per-name
refusals (`<<` 147, `respond_to?` 58 — both measured as risky/needing the value
model); (10) the BUILDFAIL frontier (272 — re-run the survey for the next
singleton).

Status (iteration 684, 2026-11-05): **`x.freeze` on an immutable String is a
no-op (2 REFUSED→PASS).** `freeze` was refused by the "not available on this
receiver" gate (84 programs name it); in this model an IMMUTABLE String cannot be
mutated in place (mutation goes through the mutable `SpStr` handle or is
refused), so the frozen bit is unobservable except through `frozen?`, and a
program containing a `freeze` call already gets `frozen?` refused for a
String/Range/Regexp receiver (iteration 480's split — the probe confirms it). A
zero-argument `freeze` on a definite immutable String/Integer/Float/Symbol
receiver (not an `SpStr`, not a user method) now emits its receiver unchanged; a
mutable `SpStr` receiver keeps the refusal (Ruby's `FrozenError` on a later
mutation is not modelled). Manifest delta exactly 2 programs, both
REFUSED→PASS (`test_frozen_string_global_survives_gc`,
`test_string_dedup_frozen_self`), **0 PASS regressions**, no exposures. Gate
green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,588 expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 272 /
REFUSED 7,265**. Recorded in `experiments/2026-11-05-freeze-noop.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch, boxed-store and enumerator failure
measured so far (669/670/677/678/680/682/683/649/633/636/646): the receiver pin
must see through a getter call, a union's members must be carried beside
`cr_value_emitted_union`, `cr_call_may_nil` needs a chain-wide bare callee
lookup, and a stored enumerator needs its SOURCE (for `rewind`/`peek`/inspect);
(2) the bound-method VALUE model (134 programs; measured to need the value, not a
rewrite; 385 `.call` + 51 `&` sites); (3) a compile-time `define_method` (needs an
analyzer-synthesized scope; measured); (4) the METHOD-VERSION family (10 DIFF
rows); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (7) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers; (9) the `freeze` remainder (a
mutable `SpStr` needs a frozen bit) and the other per-name refusals
(`respond_to?` 58 programs — a static fold is possible only for a concrete
receiver and a literal name, and the tables are approximations — measured as
risky); (10) the BUILDFAIL frontier (272 — re-run the survey for the next
singleton).

Status (iteration 683, 2026-11-05): **`Enumerator#peek` and the StopIteration
name measured and reverted (no source change).** `test_issue_3229` uses `next`,
`peek`, `rewind` and reports the exhausted iterator's class
(`p (g.next rescue $!.class)` → `StopIteration`). `peek` was implemented as a
gated helper (`def sp_enum_peek(it); it.next; end` — an iterator's state is its
STRUCT, so a by-value parameter answers the next element without consuming the
receiver) with a `TY_ENUMERATOR` arm, and the exhaustion name needed a
`"StopIteration"` case in `sp_ruby_class_name` (Crystal raises `Iterator::Stop`,
which the generic `…Iterator…`→Enumerator rule reported as "Enumerator"). Two
blockers: (1) `sp_ruby_class_name` is UNCONDITIONAL prelude, so the one-line
mapping changed every emitted program's hash (1,892 rows — a whole-corpus delta)
and needs its own `uses_…` gate; (2) `e.rewind` is the next seam
(`undefined method 'rewind' for Range::ItemIterator`) and needs the source
re-evaluated — the re-iterable enumerator value. With only `peek` the program
still cannot pass, so both were reverted. Gate green (`--fast`; manifest PASS,
inventory PASS at 32 rows, ledger agree=107 refuse=19 diverge=2). Counts
unchanged: **PASS 1,586 / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 272 / REFUSED 7,267**. Recorded in
`experiments/2026-11-05-enumerator-peek-and-stop.md`.

Next item, evidence-ordered: (1) the re-iterable / boxed-container VALUE rungs —
the fact behind every remaining dispatch, boxed-store and enumerator failure
measured so far (669/670/677/678/680/682/683/649/633/636/646): the receiver pin
must see through a getter call, a union's members must be carried beside
`cr_value_emitted_union`, `cr_call_may_nil` needs a chain-wide bare callee
lookup, and a stored enumerator needs its SOURCE (for `rewind`/`peek`/inspect);
(2) the bound-method VALUE model (134 programs; measured to need the value, not a
rewrite; 385 `.call` + 51 `&` sites); (3) a compile-time `define_method` (needs an
analyzer-synthesized scope; measured); (4) the METHOD-VERSION family (10 DIFF
rows); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (7) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers; (9) the BUILDFAIL frontier (272
— re-run the survey for the next singleton).

Status (iteration 682, 2026-11-05): **`obj.method(:m).call(args)` rewritten at
the call site — measured and reverted (no source change).** Frontier item (2) is
the first-class `method(:m)` value (134 corpus programs mention `.method(:`; 130
REFUSED); its corpus shapes are **385 `.call` sites** and **51 `&` sites**. A
call-site rewrite (`X.method(:lit).call(args)` → the direct dispatch `X.m(args)`,
block carried through; probe prints 8 like CRuby) was implemented and measured
over the manifest's 5 affected programs: **zero gains** — each also uses the
bound value another way (stored, passed, `&`-converted, `arity`/`name` read), so
the rewrite only exposed the next seam (four REFUSED→BUILDFAIL exposures, one
REFUSED→DIFF). Reverted; the shape counts and conclusion are recorded.
`method(:m)` needs the VALUE model (receiver + name + arity with
`call`/`to_proc`/`arity`). Gate green (`--fast`; manifest PASS, inventory PASS at
32 rows, ledger agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,586 /
DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 272 / REFUSED 7,267**.
Recorded in `experiments/2026-11-05-bound-method-call-rewrite.md`.

Next item, evidence-ordered: (1) the boxed-container / UNION MEMBER LIST rung —
the fact behind every remaining dispatch and boxed-store failure measured so far
(669/670/677/678/680/682/649/633/636/646): the receiver pin must see through a
getter call, a union's members must be carried beside `cr_value_emitted_union`,
and `cr_call_may_nil` needs a chain-wide bare callee lookup; (2) the
bound-method VALUE model (134 programs; measured to need the value, not a
rewrite; 385 `.call` + 51 `&` sites); (3) a compile-time `define_method` (needs an
analyzer-synthesized scope; measured); (4) the METHOD-VERSION family (10 DIFF
rows); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (7) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers; (9) the BUILDFAIL frontier (272
— re-run the survey for the next singleton).

Status (iteration 681, 2026-11-05): **run `20261105-014357` adopted (1,586
PASS).** The driver's delta run at the iteration-680 HEAD (`94c61037a`) confirms
**PASS 1,586 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 272 / REFUSED 7,267** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,583 baselined, 0
regressions). Its three transitions are exactly iteration 679, all
BUILDFAIL→PASS (`test_ivar_recv_before_call_arg`, `test_generator_element_cycle`,
`test_reader_operands_pure_read`); iteration 680's `String#count` arm is
corpus-neutral as recorded there. The baseline is re-baselined IN PLACE (three
changed status rows, order and row count unchanged); the DIFF inventory is
already clean at **32 classified rows: 0 fixable, 26 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No
experiment note (no source change).

Next item, evidence-ordered: (1) the boxed-container / UNION MEMBER LIST rung —
the fact behind every remaining dispatch and boxed-store failure measured so far
(669/670/677/678/680/649/633/636/646): the receiver pin must see through a getter
call, a union's members must be carried beside `cr_value_emitted_union`, and
`cr_call_may_nil` needs a chain-wide bare callee lookup; (2) a first-class
`method(:m)` VALUE (134 corpus programs mention `.method(:`; 130 are REFUSED);
(3) a compile-time `define_method` (needs an analyzer-synthesized scope;
measured); (4) the METHOD-VERSION family (10 DIFF rows — measured: the first
version's body and a class-body constant computed between versions both need real
version selection); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (7) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers; (9) the BUILDFAIL frontier (272
— re-run the survey for the next singleton).

Status (iteration 680, 2026-11-05): **a zero-argument `String#count` raises
Ruby's ArgumentError (corpus-neutral, probe-verified).** Crystal's own
`String#count` does not COMPILE with no arguments (its stdlib body calls
`in_set?()`; the compiler rejects it inside `string.cr`), while Ruby raises
`ArgumentError: wrong number of arguments (given 0, expected 1+)` — so `"…".count`
was a compiler-crash-shaped BUILDFAIL. The 0-argument `count` arm
(Array/Hash/Range → `.size`) gained the String/mutable-String case, emitting the
same raise with Ruby's exact class and text (probed byte-identical). Manifest
delta ZERO programs: the corpus's zero-argument `count` sites all sit on
POLY/union receivers (whose String arm still needs the per-kind dispatch,
`test_poly_string_count_object_count`). The arm is kept because it removes a real
mistranslation for a construct Ruby answers at run time. Gate green (`JOBS=12`;
manifest PASS, inventory PASS at 32 rows, ledger agree=107 refuse=19 diverge=2).
Counts unchanged: **PASS 1,586 expected / DIFF 32 (0 fixable; 0 rows owed) /
EXITDIFF 2 / BUILDFAIL 272 expected / REFUSED 7,267**. Recorded in
`experiments/2026-11-05-string-count-zero-args.md`.

Next item, evidence-ordered: (1) the boxed-container / UNION MEMBER LIST rung —
the fact behind every remaining dispatch and boxed-store failure measured so far
(669/670/677/678/680/649/633/636/646): the receiver pin must see through a getter
call, a union's members must be carried beside `cr_value_emitted_union`, and
`cr_call_may_nil` needs a chain-wide bare callee lookup; (2) a first-class
`method(:m)` VALUE (134 corpus programs mention `.method(:`; 130 are REFUSED);
(3) a compile-time `define_method` (needs an analyzer-synthesized scope;
measured); (4) the METHOD-VERSION family (10 DIFF rows — measured on
`test_method_version_name_clash` and `test_reduce_symbol_versions`: the first
version's body and a class-body constant computed between versions both need real
version selection); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (7) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers; (9) the BUILDFAIL frontier (272
— re-run the survey for the next singleton).

Status (iteration 679, 2026-11-05): **`Array.new(n) { |i| … }` binds its index
as an Integer (3 BUILDFAIL→PASS).** `200.times { |k| junk << Array.new(64) { |q|
q + k } }` emitted `Array.new(64_i64) do |q| q + k end` whose index is Crystal's
Int32 while Ruby's is an Integer (Int64 here), so the element arithmetic stayed
Int32 and the `Array(Array(Int64))` slot rejected the result.
`cr_emit_block` now emits the parameter through a temp (`__spaiN`) and binds the
real parameter as `i = __spaiN.to_i64` when the call is `Array.new` on the Array
constant. (The first version tested the array's ADDRESS, always true, which
blanked every block parameter — caught by building the target and fixed.)
Manifest delta 13 programs, all emitted and run: **three** BUILDFAIL→PASS
(`test_ivar_recv_before_call_arg`, `test_generator_element_cycle`,
`test_reader_operands_pure_read`), **0 regressions**. Gate green (`JOBS=12`;
ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,586 expected /
DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 272 expected / REFUSED
7,267**. Recorded in `experiments/2026-11-05-array-new-block-index.md`.

Next item, evidence-ordered: (1) the boxed-container / UNION MEMBER LIST rung —
the fact behind every remaining dispatch and boxed-store failure measured so far
(669/670/677/678/649/633/636/646): the receiver pin must see through a getter
call, a union's members must be carried beside `cr_value_emitted_union`, and
`cr_call_may_nil` needs a chain-wide bare callee lookup; (2) a first-class
`method(:m)` VALUE (134 corpus programs mention `.method(:`; 130 are REFUSED);
(3) a compile-time `define_method` (needs an analyzer-synthesized scope;
measured); (4) the METHOD-VERSION family (10 DIFF rows); (5) the remaining
class-display row `test_class_own_to_s_inspect_display`; (6) the SAME `__enum_`
link for `value_leaves_logic` / `nested_while_shared_header`; (7) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers; (9) the BUILDFAIL frontier (272
— re-run the survey for the next singleton).

Status (iteration 678, 2026-11-05): **a nilable getter's maybe-nil receiver —
two candidates measured, neither landed (no source change).** Both remaining
`undefined method '<<' for Nil` BUILDFAILs have a nilable receiver at a
non-nil-safe use (`errors().<< "…"` from an inherited lazy-init getter, and
`h[:k].<< "!"` from a hash element). (1) Widening `cr_emit_recv`'s maybe-nil
assert gate to array/object-array/hash and then `TY_POLY_ARRAY`/`TY_POLY` did not
help: the callee lookup for a BARE call to an INHERITED getter does not find the
callee scope, so `cr_call_may_nil` returns 0. (2) A lazy-init assert on the
getter's own tail read (`cr_body_lazy_inits` recognises `@n = <v> if @n.nil?`)
DID emit `@errors.not_nil!`, but the program's next error is the push into the
boxed element (`no overload matches 'Array(T)#<<(value : T)'`) because the
receiver is a CALL over a pinned `Array(SpValue)` and `cr_recv_pin_kind` cannot
see through a getter call. Manifest delta exactly one program, no status change;
both reverted. These need the boxed-element store seen through a getter call plus
a chain-wide bare-call callee lookup — the boxed-container model. Gate green
(`--fast`; manifest PASS, inventory PASS at 32 rows, ledger agree=107 refuse=19
diverge=2). Counts unchanged: **PASS 1,583 / DIFF 32 (0 fixable; 0 rows owed) /
EXITDIFF 2 / BUILDFAIL 275 / REFUSED 7,267**. Recorded in
`experiments/2026-11-05-nilable-getter-receiver.md`.

Next item, evidence-ordered: (1) the boxed-container / UNION MEMBER LIST rung —
the fact behind every remaining dispatch and boxed-store failure measured so far
(669/670/677/678/649/633/636/646): the receiver pin must see through a getter
call, a union's members must be carried beside `cr_value_emitted_union`, and
`cr_call_may_nil` needs a chain-wide bare callee lookup; (2) a first-class
`method(:m)` VALUE (134 corpus programs mention `.method(:`; 130 are REFUSED);
(3) a compile-time `define_method` (needs an analyzer-synthesized scope;
measured); (4) the METHOD-VERSION family (10 DIFF rows); (5) the remaining
class-display row `test_class_own_to_s_inspect_display`; (6) the SAME `__enum_`
link for `value_leaves_logic` / `nested_while_shared_header`; (7) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers; (9) the BUILDFAIL frontier (275
— re-run the survey for the next singleton).

Status (iteration 677, 2026-11-05): **`.lazy` on a step enumerator measured and
reverted; two-arg raise checked (no source change).** Crystal's iterators are
lazy already and `Iterator#lazy` does not exist (probed), so
`n.step.lazy.map { … }.first(2)` failed at the call. A candidate dropped `.lazy`
when the receiver is a `step` call; measured, the next error is a UNION-block
mismatch (`MapIterator(StepIterator(Int64, …), Int64, Float64).new …
Proc(Float64, Float64)`) — the receiver is a union of two StepIterator
instantiations and the block parameter carried one instantiation's element type,
i.e. the member-list problem. No gain (manifest delta exactly that program), so
it was reverted. Also verified that `raise ArgumentError, "boom"` already emits
`raise(ArgumentError.new("boom"))` and agrees with CRuby — the corpus's remaining
`wrong number of arguments for 'raise'` program is the parked class-value
surface. Gate green (`--fast`; manifest PASS, inventory PASS at 32 rows, ledger
agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,583 / DIFF 32 (0
fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 275 / REFUSED 7,267**. Recorded in
`experiments/2026-11-05-lazy-step-measured.md`.

Next item, evidence-ordered: (1) the emitted UNION MEMBER LIST — the missing fact
behind every dispatch rung measured so far (669/670/677/649/633/636/646): carry
the members beside `cr_value_emitted_union` and emit one `case` arm per member;
670 and 677 both confirm a blanket helper is not enough; (2) a first-class
`method(:m)` VALUE (134 corpus programs mention `.method(:`; 130 are REFUSED);
(3) a compile-time `define_method` (needs an analyzer-synthesized scope;
measured); (4) the METHOD-VERSION family (10 DIFF rows — the alias/version tests
pin "the definition in effect where it appears"); (5) the remaining class-display
row `test_class_own_to_s_inspect_display`; (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (7) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`, and the one remaining two-arg
`raise`); (8) the `Time.parse`/`rfc2822`/`httpdate` class parsers; (9) the
BUILDFAIL frontier (275 — re-run the survey for the next singleton).

Status (iteration 676, 2026-11-05): **run `20261105-005838` adopted (1,583
PASS).** The driver's delta run at the iteration-675 HEAD (`d3b76eeb0`) confirms
**PASS 1,583 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 275 / REFUSED 7,267** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,579 baselined, 0
regressions). Its five transitions are exactly iterations 672–675:
`test_while_tail_return_type`, `test_method_param_destructure`,
`test_issue_2930` and `test_raise_only_method_more_positions`
BUILDFAIL→PASS, plus iteration 673's recorded REFUSED→BUILDFAIL exposure
(`test_local_read_before_widen`). The baseline is re-baselined IN PLACE (five
changed status rows, order and row count unchanged); the DIFF inventory is
already clean at **32 classified rows: 0 fixable, 26 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No
experiment note (no source change).

Next item, evidence-ordered: (1) the emitted UNION MEMBER LIST — the missing fact
behind every dispatch rung measured so far (669/670/649/633/636/646), and the
route for `test_local_read_before_widen` (Integer bit read vs String character
read); note 670 measured that the union-only gate is neutral alone, so the member
list must come with a per-arm rewrite; (2) a first-class `method(:m)` VALUE (134
corpus programs mention `.method(:`; 130 are REFUSED); (3) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (4) the
METHOD-VERSION family (10 DIFF rows — the alias/version tests pin "the definition
in effect where it appears"); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (7) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers; (9) the BUILDFAIL frontier (275
— re-run the survey for the next singleton).

Status (iteration 675, 2026-11-05): **a block whose value is built from a
raise-only call answers nil (1 BUILDFAIL→PASS).**
`def version = raise(NotImplementedError, …)` is typed VOID (every path raises),
so `ms.map { |mm| mm.version.size + 1 }` emitted a block whose value Crystal
cannot type (`NoReturn`): `can't infer block return type`. Ruby never reaches
that value (the call raises), so any concrete type is faithful.
`cr_subtree_has_void_call` scans a whole subtree (single refs AND array
children) for a CallNode typed TY_VOID, and `cr_emit_block` appends a trailing
`nil` when the block's TAIL contains one. The rescue shapes are EXCLUDED
(`RescueModifierNode`/`RescueNode` in the tail) because a rescue tail answers the
rescue's value — appending nil there regressed `test_block_body_rescue` and
`test_block_tail_rescue_modifier` in the first measurement (both restored and
re-run PASS). Manifest delta 12 programs, all emitted and run: exactly one
transition — `test_raise_only_method_more_positions` **BUILDFAIL→PASS** — and
**0 PASS regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,583 expected / DIFF 32 (0 fixable; 0 rows
owed) / EXITDIFF 2 / BUILDFAIL 276 expected / REFUSED 7,266**. Recorded in
`experiments/2026-11-05-block-void-tail.md`.

Next item, evidence-ordered: (1) the emitted UNION MEMBER LIST — the missing fact
behind every dispatch rung measured so far (669/670/649/633/636/646), and the
route for `test_local_read_before_widen` (Integer bit read vs String character
read); note 670 measured that the union-only gate is neutral alone, so the member
list must come with a per-arm rewrite; (2) a first-class `method(:m)` VALUE (134
corpus programs mention `.method(:`; 130 are REFUSED); (3) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (4) the
METHOD-VERSION family (10 DIFF rows — the alias/version tests pin "the definition
in effect where it appears"); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (7) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers; (9) the BUILDFAIL frontier (276
— re-run the survey for the next singleton).

Status (iteration 674, 2026-11-05): **a 2+-parameter block over a poly receiver
auto-splats (1 BUILDFAIL→PASS).** `[[[1, 2], [3, 0]]].map { |r| r.reject { |a, b|
b == 0 } }` emitted `r.reject() do |a, b|` — `r` is a block parameter of the
outer `map`, so its analyzer type is TY_POLY, and Crystal's
`Array(Array(Int64))#reject` yields ONE value (the pair Array), so two
parameters are an error; Ruby auto-splats that element across them. The block
emitter already had this shape (`splat`: `do |__cr_elemN|` plus
`a, b = __cr_elemN`), but its condition asked `ty_block_yield(recv_ty, meth, …)`,
which answers nothing for a POLY receiver; the condition gained the POLY/UNKNOWN
case for the element-yielding iterators (`each`/`map`/`collect`/`select`/
`filter`/`reject`/`filter_map`) when the block has 2+ parameters. Manifest delta
9 programs, all emitted and run: exactly one transition —
`test_issue_2930` **BUILDFAIL→PASS** — and **0 PASS regressions**. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,582
expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 277
expected / REFUSED 7,266**. Recorded in
`experiments/2026-11-05-poly-block-autosplat.md`.

Next item, evidence-ordered: (1) the emitted UNION MEMBER LIST — the missing fact
behind every dispatch rung measured so far (669/670/649/633/636/646), and the
route for `test_local_read_before_widen` (Integer bit read vs String character
read); note 670 measured that the union-only gate is neutral alone, so the member
list must come with a per-arm rewrite; (2) a first-class `method(:m)` VALUE (134
corpus programs mention `.method(:`; 130 are REFUSED); (3) a compile-time
`define_method` (needs an analyzer-synthesized scope; measured); (4) the
METHOD-VERSION family (10 DIFF rows — the alias/version tests pin "the definition
in effect where it appears"); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (7) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers; (9) the BUILDFAIL frontier (277
— re-run the survey for the next singleton).

Status (iteration 673, 2026-11-05): **a splat multiple assignment from a
non-literal Array value (1 BUILDFAIL→PASS, 1 exposure).** `def rest3((a, *r));
[a, r]; end` emitted `a = __destr_…` (the whole array into `a`, `r` never
bound): the analyzer's destructuring desugar produced the right MultiWriteNode
(`lefts=[a]`, `rest=*r`), but the emitter's splat arm is gated on a LITERAL
array RHS and on `cr_masgn_real()`, which answers 0 for the synthesized
`__destr_*` parameter masgn, so the fallthrough emitted only the plain lefts. A
new case handles a splat assignment whose RHS is a non-literal Array VALUE (a
real masgn or the `__destr_*` source) with a rest and no post targets: the RHS is
evaluated once into a temp and Ruby's rule is emitted per element —
`a = __sp_mwN[0]?` (nil past the end), and
`r = __sp_mwN.size > 1 ? __sp_mwN[1..] : __sp_mwN[0, 0]`. Manifest delta exactly
2 programs: the target `test_method_param_destructure` **BUILDFAIL→PASS** and one
recorded REFUSED→BUILDFAIL exposure (`test_local_read_before_widen`, which the
same shape unblocked and which then fails at `undefined method '[]' for Int64`),
**0 PASS regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,581 expected / DIFF 32 (0 fixable; 0 rows
owed) / EXITDIFF 2 / BUILDFAIL 278 expected / REFUSED 7,266**. Recorded in
`experiments/2026-11-05-splat-masgn-value.md`.

Next item, evidence-ordered: (1) `test_local_read_before_widen`'s next seam
(`b3[0]` on an Int64 — a nilable/union read at an index store, the same family as
672's operand assert); (2) the emitted UNION MEMBER LIST — the missing fact
behind every dispatch rung measured so far (669/670/649/633/636/646); note 670
measured that the union-only gate is neutral alone, so the member list must come
with a per-arm rewrite; (3) a first-class `method(:m)` VALUE (134 corpus programs
mention `.method(:`; 130 are REFUSED); (4) a compile-time `define_method` (needs
an analyzer-synthesized scope; measured); (5) the METHOD-VERSION family (10 DIFF
rows — the alias/version tests pin "the definition in effect where it appears");
(6) the remaining class-display row `test_class_own_to_s_inspect_display`; (7)
the SAME `__enum_` link for `value_leaves_logic` / `nested_while_shared_header`;
(8) a class-value `.new` surface for exceptions (`test_poly_set_backtrace`); (9)
the `Time.parse`/`rfc2822`/`httpdate` class parsers; (10) the BUILDFAIL frontier
(278 — re-run the survey for the next singleton).

Status (iteration 672, 2026-11-05): **a maybe-nil method call asserts at an
arithmetic operand; a loop tail answers nil (1 BUILDFAIL→PASS).**
`def count_up(x); until false; return x * 2 if x > 3; x += 1; end; end` then
`puts count_up(1) + 10` failed with `undefined method '+' for Nil` — Crystal
types a loop tail `T | Nil` (the normal exit answers nil) while the analyzer's
shared-handle tail walk said the tail answers no nil. Two probes pinned the
halves: an explicit-nil tail DID assert at the operand, a `until` tail did not,
and no maybe-nil user-method CALL was asserted at a binop at all.
`cr_emit_operand_nn` is split (`cr_emit_operand_nn_cmp(..., cmp)`, the old name
kept as the `cmp = 0` wrapper) and its last resort is `cr_call_may_nil(g, id)` —
a user method whose tail may answer nil asserts at an arithmetic operand exactly
where Ruby raises NoMethodError, while a COMPARISON keeps the union (`x == nil`
is legal). `cr_call_may_nil` now also answers maybe-nil when the callee's body
TAIL is a `while`/`until` node (its normal exit is nil; a `break` value is the
only other answer). Manifest delta 44 programs (the operand assert is broad),
all emitted and run: exactly one transition — `test_while_tail_return_type`
**BUILDFAIL→PASS** — and **0 PASS regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,580 expected / DIFF 32
(0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 277 expected / REFUSED
7,268**. Recorded in
`experiments/2026-11-05-maybe-nil-operand-and-loop-tail.md`.

Next item, evidence-ordered: (1) the emitted UNION MEMBER LIST — the missing fact
behind every dispatch rung measured so far (669/670/649/633/636/646); note 670
measured that the union-only gate is neutral alone, so the member list must come
with a per-arm rewrite, not a blanket helper; (2) a first-class `method(:m)`
VALUE (134 corpus programs mention `.method(:`; 130 are REFUSED); (3) a
compile-time `define_method` (needs an analyzer-synthesized scope; measured);
(4) the METHOD-VERSION family (10 DIFF rows — the alias/version tests pin
"the definition in effect where it appears", so an alias needs the same version
selection); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (7) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers; (9) the BUILDFAIL frontier (277
— re-run the survey for the next singleton).

Status (iteration 671, 2026-11-05): **run `20261105-000407` adopted (1,579
PASS).** The driver's delta run at the iteration-670 HEAD (`b37dcdc0d`) confirms
**PASS 1,579 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 278 / REFUSED 7,268** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,575 baselined, 0
regressions). Its four transitions are exactly iterations 667–668, all
REFUSED→PASS (`test_string_byteslice`, `test_poly_byteslice_range`,
`test_source_encoding_binary_literal`, `test_slice_length_overflow`). The
baseline is re-baselined IN PLACE (four changed status rows, order and row count
unchanged); the DIFF inventory is already clean at **32 classified rows: 0
fixable, 26 structural, 6 environmental**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). No experiment note (no source change).

Next item, evidence-ordered: (1) the emitted UNION MEMBER LIST — the missing fact
behind every dispatch rung measured so far (669's render propagation, 670's
three gates, 649/633/636/646): carry the members beside
`cr_value_emitted_union` and emit one `case` arm per member; (2) a first-class
`method(:m)` VALUE (134 corpus programs mention `.method(:`; 130 are REFUSED);
(3) a compile-time `define_method` (needs an analyzer-synthesized scope;
measured); (4) the remaining class-display row
`test_class_own_to_s_inspect_display`; (5) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (6) the METHOD-VERSION
family (10 DIFF rows); (7) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (8) the `Time.parse`/`rfc2822`/`httpdate` class
parsers; (9) the BUILDFAIL frontier (278 — re-run the survey for the next
singleton).

Status (iteration 670, 2026-11-04): **union String-transform dispatch measured
in three gate variants, all reverted (no source change).** A zero-argument
String transform (`strip`/`lstrip`/`rstrip`/`upcase`/`downcase`/`capitalize`) on
a poly/union receiver routed through a runtime-`case` helper (`sp_str1_any`,
probed standalone to compile and dispatch even with neither arm in the static
type) was gated three ways: poly/unknown/union (20 programs, **two PASS→DIFF**
regressions), union-or-poly-SpStr (5 programs, the same
`test_poly_dispatch_mutated_string` regression) and union-only (3 programs, **no
transition at all**). All reverted. The poly gates regress because a
widened/`SpValue` receiver's own runtime method surface answers those names
today; the union-only gate is safe but buys nothing (Crystal's static union
dispatch already answers those shapes when every arm has the method). The
durable fix needs the emitted union's MEMBER LIST. Gate green (`--fast`;
manifest PASS, inventory PASS at 32 rows). Counts at HEAD unchanged: **PASS
1,579 expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 278 /
REFUSED 7,268**. Recorded in
`experiments/2026-11-04-union-string-transform-dispatch.md`.

Next item, evidence-ordered: (1) the emitted UNION MEMBER LIST — the missing
fact behind every dispatch rung measured so far (669's render propagation,
670's three gates, 649/633/636/646): carry the members beside
`cr_value_emitted_union` and emit one `case` arm per member; (2) a first-class
`method(:m)` VALUE (134 corpus programs mention `.method(:`; 130 are REFUSED);
(3) a compile-time `define_method` (needs an analyzer-synthesized scope;
measured); (4) the remaining class-display row `test_class_own_to_s_inspect_display`;
(5) the SAME `__enum_` link for `value_leaves_logic` / `nested_while_shared_header`;
(6) the METHOD-VERSION family (10 DIFF rows); (7) a class-value `.new` surface
for exceptions (`test_poly_set_backtrace`); (8) the
`Time.parse`/`rfc2822`/`httpdate` class parsers; (9) the BUILDFAIL frontier (278
— re-run the survey for the next singleton).

Status (iteration 669, 2026-11-04): **render propagation into a block measured
and reverted (no source change).** The non-render `.class` family (53 programs)
includes the common `p a.map { |x| x.class }`: the class-name shim is a DISPLAY
value and the block body sees `class_render = 0`. A candidate capturing
`g->cur_ctx.class_render` at the top of `cr_emit_call` (the children clobber
`cur_ctx`) and re-setting it around `cr_emit_block` for
`map`/`collect`/`each`/`select`/`reject`/`filter`/`flat_map`/`each_with_index`
made the probe print `[Float]` like CRuby, but its four-program manifest delta
produced NO gain (`test_boxed_tms_times` REFUSED→BUILDFAIL — it then fails at
Process::Tms `utime`) and one exposure, so it was reverted; the tree is at HEAD.
Three more dead ends are recorded: a compile-time `define_method` needs an
analyzer-side scope (the analyzer reports `methods=0`, so an emission arm cannot
make the call sites resolve), `nil << x` on a HASH-ELEMENT receiver needs the
parked nil-extension model (no assert site covers a hash element), and emitting
a raise for "a name that is neither a builtin nor a program method" is unsound
because the emitter's allowlist is deliberately incomplete. Gate green
(`--fast`; manifest PASS, inventory PASS at 32 rows, ledger agree=107 refuse=19
diverge=2 on the last full run). Counts at HEAD unchanged: **PASS 1,579 expected
/ DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 278 / REFUSED
7,268**. Recorded in
`experiments/2026-11-04-render-propagation-measured.md`.

Next item, evidence-ordered: (1) the boxed/kind dispatch model — the only route
for the BUILDFAIL survey's clusters (eleven `Hash(…)#[]=`/`sp_store_any`
operand-kind mismatches), the 16-method
`yield_receiver_builtin_array_hash_string_more_shared` row,
`test_poly_string_count_object_count`, the non-render `.class` family, and the
nil-element assert sites; its first measured sub-piece is the per-kind `case`
over a union's member list (`cr_value_emitted_union` already answers the
boolean); (2) a first-class `method(:m)` VALUE (134 corpus programs mention
`.method(:`; 130 are REFUSED); (3) a compile-time `define_method` (needs an
analyzer-synthesized scope; measured); (4) the remaining class-display row
`test_class_own_to_s_inspect_display`; (5) the SAME `__enum_` link for
`value_leaves_logic` (BUILDFAIL — the array-widening walk must follow `&&`/`||`
operands, an analysis rung) / `nested_while_shared_header` (DIFF); (6) the
METHOD-VERSION family (10 DIFF rows); (7) a class-value `.new` surface for
exceptions (`test_poly_set_backtrace`); (8) the `Time.parse`/`rfc2822`/`httpdate`
class parsers; (9) the BUILDFAIL frontier (278 — re-run the survey for the next
singleton).

Status (iteration 668, 2026-11-04): **an ARGV element's `to_i` reads past the
end as nil, then 0 (1 REFUSED→PASS).** Iteration 667 left
`test_slice_length_overflow` at REFUSED→DIFF because it starts with
`n = ARGV[0].to_i`: the corpus runs with no arguments, and the emitted
`sp_to_i_arg(ARGV[0], 10)` raised Crystal's IndexError where Ruby answers nil
(and `nil.to_i` is 0). The `String#to_i` arm now emits the ARGV element read
nil-tolerantly (`ARGV[i]?`) when the receiver is an `ARGV[i]` index read, and
`sp_to_i_arg` gains a `Nil` overload answering 0. The target now agrees with
live CRuby line for line (its pinned `.expected` assumes `n == INT64_MAX` — an
ARGV-dependent oracle drift; the corpus judge is the live run). Manifest delta
52 programs (the shared helper block only), all emitted and run: 44 PASS, 8
BUILDFAIL (their baseline statuses) and exactly one transition —
`test_slice_length_overflow` **REFUSED→PASS**, **0 regressions**, and the owed
inventory row is no longer needed. Gate green (`JOBS=12`; ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,579 expected / DIFF 32 (0
fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 278 / REFUSED 7,268**.
Recorded in `experiments/2026-11-04-argv-to-i-nil.md`.

Next item, evidence-ordered: (1) the boxed/kind dispatch model — the only route
for the BUILDFAIL survey's clusters (eleven `Hash(…)#[]=`/`sp_store_any`
operand-kind mismatches), for the 16-method
`yield_receiver_builtin_array_hash_string_more_shared` row, for
`test_poly_string_count_object_count`, and for the non-render `.class` family
(53 programs); (2) a first-class `method(:m)` VALUE (134 corpus programs mention
`.method(:`; 130 are REFUSED); (3) the remaining class-display row
`test_class_own_to_s_inspect_display`; (4) the SAME `__enum_` link for
`value_leaves_logic` (BUILDFAIL — the array-widening walk must follow `&&`/`||`
operands, an analysis rung) / `nested_while_shared_header` (DIFF); (5) the
METHOD-VERSION family (10 DIFF rows); (6) the local gap model's typed-read wall;
(7) a class-value `.new` surface for exceptions (`test_poly_set_backtrace`);
(8) the `Time.parse`/`rfc2822`/`httpdate` class parsers; (9) the BUILDFAIL
frontier (278 — re-run the survey for the next singleton).

Status (iteration 667, 2026-11-04): **`String#byteslice` through Crystal's
`byte_slice?` (3 REFUSED→PASS).** `byteslice` was refused by the allowlist (12
programs), so they emitted nothing. Ruby's forms were probed on the live oracle
(Ruby 4.0.6): a (start, count) pair or a Range slice exactly as Crystal's
`byte_slice?` does (same nil past the end), while the ONE-integer form is the
single byte at that index (`"hello".byteslice(1)` is `"e"`, nil out of range). A
definite-String receiver's `byteslice` with one or two arguments now emits
`recv.byte_slice?(a [, b])`, spelling the count as `, 1` for the single
non-Range argument. Manifest delta 4 NEW-EMIT programs, all run:
`test_string_byteslice`, `test_poly_byteslice_range` and
`test_source_encoding_binary_literal` **REFUSED→PASS**, plus
`test_slice_length_overflow` REFUSED→DIFF whose inventory row is **owed** to the
adoption iteration (the baseline still says REFUSED, so adding it now makes the
inventory check report a stale row; the cause is measured: `ARGV[0].to_i` with
no argument raises IndexError where Ruby answers nil — a nil-tolerant `ARGV[i]`
read plus `sp_to_i_arg(s : Nil, base)` fixes it). Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,578 expected / DIFF 33
expected (0 fixable; 1 row owed) / EXITDIFF 2 / BUILDFAIL 278 / REFUSED 7,268**.
Recorded in `experiments/2026-11-04-byteslice.md`.

Next item, evidence-ordered: (1) the adoption iteration must re-baseline and add
the owed `test_slice_length_overflow` row — landing the measured two-step fix
(nil-tolerant `ARGV[i]` + `sp_to_i_arg(s : Nil, base)`) first would remove the
exposure entirely; (2) the boxed/kind dispatch model — the only route for the
BUILDFAIL survey's clusters (eleven `Hash(…)#[]=`/`sp_store_any` operand-kind
mismatches), for the 16-method
`yield_receiver_builtin_array_hash_string_more_shared` row, for
`test_poly_string_count_object_count`, and for the non-render `.class` family
(53 programs); (3) a first-class `method(:m)` VALUE (134 corpus programs mention
`.method(:`; 130 are REFUSED); (4) the remaining class-display row
`test_class_own_to_s_inspect_display`; (5) the SAME `__enum_` link for
`value_leaves_logic` (BUILDFAIL — the array-widening walk must follow `&&`/`||`
operands, an analysis rung) / `nested_while_shared_header` (DIFF); (6) the
METHOD-VERSION family (10 DIFF rows); (7) the local gap model's typed-read wall;
(8) a class-value `.new` surface for exceptions (`test_poly_set_backtrace`); (9)
the `Time.parse`/`rfc2822`/`httpdate` class parsers; (10) the BUILDFAIL frontier
(278 — re-run the survey for the next singleton).

Status (iteration 666, 2026-11-04): **run `20261104-225924` adopted (1,575
PASS).** The driver's delta run at the iteration-665 HEAD (`61a3d0131`) confirms
**PASS 1,575 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 278 / REFUSED 7,272** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,571 baselined, 0
regressions). Its four transitions are exactly iterations 662–665, all
BUILDFAIL→PASS (`test_module_function_through_nested_include`,
`test_inherited_cmethod_self_call_override`, `test_step_nil_limit_boxed_recv`,
`test_time_require_alone_stays_native`). The baseline is re-baselined IN PLACE
(four changed status rows, order and row count unchanged); the DIFF inventory is
already clean at **32 classified rows: 0 fixable, 26 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No
experiment note (no source change).

Next item, evidence-ordered: (1) the boxed/kind dispatch model — the only route
for the BUILDFAIL survey's clusters (eleven `Hash(…)#[]=`/`sp_store_any`
operand-kind mismatches), for the 16-method
`yield_receiver_builtin_array_hash_string_more_shared` row, for
`test_poly_string_count_object_count`, and for the non-render `.class` family
(53 programs); (2) a first-class `method(:m)` VALUE (134 corpus programs mention
`.method(:`; 130 are REFUSED); (3) the remaining class-display row
`test_class_own_to_s_inspect_display`; (4) the SAME `__enum_` link for
`value_leaves_logic` (BUILDFAIL — the array-widening walk must follow `&&`/`||`
operands, an analysis rung) / `nested_while_shared_header` (DIFF); (5) the
METHOD-VERSION family (10 DIFF rows — the backend emits only the last `def`);
(6) the local gap model's typed-read wall; (7) a class-value `.new` surface for
exceptions (`test_poly_set_backtrace`); (8) the `Time.parse`/`rfc2822`/`httpdate`
class parsers (format strings needed); (9) the BUILDFAIL frontier (278 — re-run
the survey for the next singleton).

Status (iteration 665, 2026-11-04): **`Time.iso8601`/`Time.xmlschema` class
parsers (1 BUILDFAIL→PASS).** The instance formats were already emitted, but the
`require "time"` CLASS parsers had no arm, so `Time.iso8601("…")` emitted a
Crystal call that does not exist (`undefined method 'iso8601' for Time.class`).
`cr_call_remap` now emits `Time.parse_rfc3339(<arg>)` for
`Time.iso8601`/`Time.xmlschema` with one argument and no block (a program's own
class method of the name wins): Crystal's RFC 3339 parser reads the same text
the ISO 8601 dialect uses, offsets and fractional seconds included, and keeps
the string's own offset as Ruby does. Manifest delta exactly one program
(`test_time_require_alone_stays_native` **BUILDFAIL→PASS**); a 17-program
`iso8601`/`xmlschema` subset shows exactly that transition, **0 regressions**.
Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,575 expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 278 expected / REFUSED 7,272**. Recorded in
`experiments/2026-11-04-time-class-parsers.md`; the `Time.parse` / `rfc2822` /
`httpdate` class parsers remain (Crystal has no free-form or RFC 2822/HTTP-date
readers).

Next item, evidence-ordered: (1) the boxed/kind dispatch model — the only route
for the BUILDFAIL survey's clusters (eleven `Hash(…)#[]=`/`sp_store_any`
operand-kind mismatches), for the 16-method
`yield_receiver_builtin_array_hash_string_more_shared` row, for
`test_poly_string_count_object_count`, and for the non-render `.class` family
(53 programs); (2) a first-class `method(:m)` VALUE (134 corpus programs mention
`.method(:`; 130 are REFUSED); (3) the remaining class-display row
`test_class_own_to_s_inspect_display`; (4) the SAME `__enum_` link for
`value_leaves_logic` (BUILDFAIL — the array-widening walk must follow `&&`/`||`
operands, an analysis rung) / `nested_while_shared_header` (DIFF); (5) the
METHOD-VERSION family (10 DIFF rows — the backend emits only the last `def`);
(6) the local gap model's typed-read wall; (7) a class-value `.new` surface for
exceptions (`test_poly_set_backtrace`); (8) the `Time.parse`/`rfc2822`/`httpdate`
class parsers (format strings needed); (9) the BUILDFAIL frontier (278 — re-run
the survey for the next singleton).

Status (iteration 664, 2026-11-04): **a literal nil step limit takes the lazy
step form (1 BUILDFAIL→PASS).** The poly/union `step` arm has an EAGER helper
(`sp_step2`, a materialized Array) and a LAZY one (`sp_step2_i`, a Crystal Range
iterator); `int_or_float.step(nil, 3)` (Ruby's endless step) chose the eager
form, whose Float overload called `limit.to_f` on the nil limit. The arm now
takes the lazy form whenever the LIMIT argument is a literal `nil`, and
`sp_step2_i`'s Int/Float overloads return the endless iterator when the limit is
nil (a `limit : Nil` overload loses Crystal's overload resolution against the
unrestricted one — measured — so the check is in the body). Manifest delta
exactly 2 programs, both run: `test_step_nil_limit_boxed_recv`
**BUILDFAIL→PASS** and the baselined `test_boxed_endless_float_step` holding its
PASS, **0 regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,574 expected / DIFF 32 (0 fixable; 0 rows
owed) / EXITDIFF 2 / BUILDFAIL 279 expected / REFUSED 7,272**. Recorded in
`experiments/2026-11-04-step-nil-limit.md`, with three measured dead ends:
`const_defined?(variable)` (needs a runtime constant table with per-position
values; `def Object.present` itself does reopen Crystal's `Object` — probed), a
non-render `.class` inside a block (53 programs; the SpClassName shim is a
display value), and zero-arg `String#count` (Crystal's own stdlib cannot compile
it).

Next item, evidence-ordered: (1) the boxed/kind dispatch model — the only route
for the BUILDFAIL survey's clusters (eleven `Hash(…)#[]=`/`sp_store_any`
operand-kind mismatches), for the 16-method
`yield_receiver_builtin_array_hash_string_more_shared` row, for
`test_poly_string_count_object_count`, and for the non-render `.class` family;
(2) a first-class `method(:m)` VALUE (134 corpus programs mention `.method(:`;
130 are REFUSED); (3) the remaining class-display row
`test_class_own_to_s_inspect_display`; (4) the SAME `__enum_` link for
`value_leaves_logic` (BUILDFAIL — the array-widening walk must follow `&&`/`||`
operands, an analysis rung) / `nested_while_shared_header` (DIFF); (5) the
METHOD-VERSION family (10 DIFF rows — the backend emits only the last `def`);
(6) the local gap model's typed-read wall; (7) a class-value `.new` surface for
exceptions (`test_poly_set_backtrace`); (8) the BUILDFAIL frontier (279 — re-run
the survey for the next singleton).

Status (iteration 663, 2026-11-04): **a bare `filter` keeps the program's
method and a bare `select()` is qualified (1 BUILDFAIL→PASS).**
`p([to_s, filter, pick])` emitted `p([self.to_s(), select(), pick()])` — `filter`
renamed to Crystal's `select`, and a BARE `select()` parses as Crystal's
channel-`select` keyword (`unexpected token: "("`). Qualifying it then exposed
that the call and the `def self.filter` definition disagreed, and the
receiverless form still renamed because `cr_user_method_ok` was asked with
`bare = 0`. The bare-call arm now emits `self.select(...)` when the emitted name
is Crystal's `select` and the enclosing method's class chain defines the Ruby
name (singleton chain for a cmethod, instance chain otherwise), and the
`filter`/`filter!` translation asks with `recv < 0` and consults the named
class's singleton/instance chains for a CONSTANT (class value) receiver.
Manifest delta exactly one program
(`test_inherited_cmethod_self_call_override` **BUILDFAIL→PASS**); a 36-program
filter/select/cmethod subset shows exactly that transition, **0 regressions**.
Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,573 expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 280 expected / REFUSED 7,272**. Recorded in
`experiments/2026-11-04-bare-select-and-filter.md`. Three measured dead ends are
recorded there: `test_string_multiply_overflow` and
`test_float_pow_negative_fractional` are ORACLE-DRIFT rows (live CRuby answers
NoMemoryError and a Complex respectively — neither matches the pinned
`.expected`), and `test_poly_string_count_object_count` needs the per-kind
dispatch model.

Next item, evidence-ordered: (1) the boxed/kind dispatch model — the only route
for the BUILDFAIL survey's clusters (eleven `Hash(…)#[]=`/`sp_store_any`
operand-kind mismatches), for the 16-method
`yield_receiver_builtin_array_hash_string_more_shared` row, and now for
`test_poly_string_count_object_count`; (2) a first-class `method(:m)` VALUE (134
corpus programs mention `.method(:`; 130 are REFUSED); (3) the remaining
class-display row `test_class_own_to_s_inspect_display`; (4) the SAME `__enum_`
link for `value_leaves_logic` (BUILDFAIL — the array-widening walk must follow
`&&`/`||` operands, an analysis rung) / `nested_while_shared_header` (DIFF); (5)
the METHOD-VERSION family (10 DIFF rows — the backend emits only the last `def`;
`test_method_version_*` pin per-position versions); (6) the local gap model's
typed-read wall; (7) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (8) the BUILDFAIL frontier (280 — re-run the survey
for the next singleton).

Status (iteration 662, 2026-11-04): **`module_function` methods get their
instance copy (1 BUILDFAIL→PASS).** A `module_function` method was emitted only
as `def self.x`, but Ruby makes it BOTH a module method and a private instance
method: `module Formatting; include Labels; end` +
`class Registry; include Formatting; end` must see `short_label` through the
mixin chain, and with only the module-function half the include contributed
nothing (`undefined method 'short_label' for Registry`). `cr_emit_class`'s
module body loop now emits such a scope twice — the `def self.x` and an instance
copy (`s->is_cmethod` cleared for the second `cr_emit_method` and restored) —
whose bare calls resolve to the module's own instance methods as Ruby's did.
Manifest delta exactly 9 programs, all emitted and run: the target
(`test_module_function_through_nested_include`) **BUILDFAIL→PASS**, the eight
other `module_function`/`define_method` programs holding their status, **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,572 expected / DIFF 32 (0 fixable; 0 rows owed) /
EXITDIFF 2 / BUILDFAIL 281 expected / REFUSED 7,272**. Recorded in
`experiments/2026-11-04-module-function-instance-copy.md`.

Next item, evidence-ordered: (1) the boxed/kind dispatch model (the general form
of 649 and the 633/636/646 dead ends, and the only measured route for the
16-method `yield_receiver_builtin_array_hash_string_more_shared` worksheet row:
its receivers are the block-return union, so per-name arms cannot fire; the
BUILDFAIL survey's clusters are all this model — eleven programs of
`Hash(…)#[]=`/`sp_store_any` operand-kind mismatches); (2) a first-class
`method(:m)` VALUE (134 corpus programs mention `.method(:`; 130 are REFUSED);
(3) the remaining class-display row `test_class_own_to_s_inspect_display`;
(4) the SAME `__enum_` link for `value_leaves_logic` (BUILDFAIL — the
array-widening walk must follow `&&`/`||` operands, an analysis rung) /
`nested_while_shared_header` (DIFF); (5) `test_hoisted_arg_keeps_nil` (needs
nil-extension element reads + a nilable callee parameter); (6) the local gap
model's typed-read wall; (7) the method-version family (10 DIFF rows; needs a
version model — the backend emits only the last `def`); (8) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (9) the BUILDFAIL frontier
(281 — re-run the survey for the next singleton/cluster).

Status (iteration 661, 2026-11-04): **run `20261104-220316` adopted (1,571
PASS).** The driver's delta run at the iteration-660 HEAD (`6e1507804`) confirms
**PASS 1,571 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 282 / REFUSED 7,272** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,559 baselined, 0
regressions). Its twelve transitions are exactly iterations 653 and 655–660:
three REFUSED→PASS (`test_poly_sub_regexp_user_method_name`,
`test_cmethod_default_new_subclass`,
`test_namespaced_class_named_like_builtin_module`), five DIFF→PASS (the four
enumerator programs and `test_hash_key_user_hash_only`) and four BUILDFAIL→PASS
(`test_poly_gsub_str_arm`, `test_io_puts_print_binary`, `test_issue_3062`,
`test_dynamic_new_skips_modules`). The baseline is re-baselined IN PLACE (twelve
changed status rows, order and row count unchanged) and the five PASS-flipped
inventory rows are removed — the DIFF inventory is now **32 classified rows: 0
fixable, 26 structural, 6 environmental**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). No experiment note (no source change).

Next item, evidence-ordered: (1) the boxed/kind dispatch model (the general form
of 649 and the 633/636/646 dead ends, and the only measured route for the
16-method `yield_receiver_builtin_array_hash_string_more_shared` worksheet row:
its receivers are the block-return union, so per-name arms cannot fire); (2) a
first-class `method(:m)` VALUE (134 corpus programs mention `.method(:`; 130 are
REFUSED); (3) the remaining class-display row `test_class_own_to_s_inspect_display`
(the class-value object must carry the class and dispatch the program's own
`to_s`/`inspect`); (4) the SAME `__enum_` link for `value_leaves_logic`
(BUILDFAIL — measured: the array-widening walk must follow `&&`/`||` operands,
an analysis rung) / `nested_while_shared_header` (DIFF); (5)
`test_hoisted_arg_keeps_nil` (needs nil-at-an-argument + a nilable callee
parameter); (6) the local gap model's typed-read wall; (7) the method-version
family (10 DIFF rows); (8) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (9) the BUILDFAIL frontier (282 — re-run the survey
for the next cluster).

Status (iteration 660, 2026-11-04): **an included module's `initialize` is not
shadowed by the nil seed (1 BUILDFAIL→PASS).** `class Box; include Sized; end`
with `Sized#initialize(n)`, called as `Box.new(3)` through a class VALUE
(`[Box].map { |c| c.new(3).n }`, emitted as Crystal's metaclass array), failed
with `wrong number of arguments for 'Sp_Box.new' (given 1, expected 0)`: the
class carried the synthesized nil seed `def initialize; @n = nil; end` added for
a class with ivars but no `initialize` of its own, and that seed SHADOWED the
mixin's constructor. `cr_class_include_init` walks
`included_mods`/`prepended_mods` transitively and `synth_init` now requires that
no such module defines `initialize` (the mixin supplies it; the ivar stays
`T?`). Manifest delta exactly one program (`test_dynamic_new_skips_modules`
**BUILDFAIL→PASS**); a 190-program include/inheritance subset shows exactly that
transition, **0 regressions**. Gate green (`JOBS=12`; ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,571 expected / DIFF 32 expected
(0 fixable; 5 inventory rows owed for removal) / EXITDIFF 2 / BUILDFAIL 282
expected / REFUSED 7,271**. Recorded in
`experiments/2026-11-04-included-module-initialize.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,571
PASS / DIFF 32 / BUILDFAIL 282 / REFUSED 7,271**, and that adoption removes the
five PASS-flipped inventory rows; (2) the boxed/kind dispatch model (the general
form of 649 and the 633/636/646 dead ends, and the only route for the 16-method
`yield_receiver_builtin_array_hash_string_more_shared` worksheet row — measured
this iteration: its receivers are the block-return union, so per-name arms
cannot fire); (3) a first-class `method(:m)` VALUE (134 corpus programs mention
`.method(:`; 130 are REFUSED); (4) the remaining class-display row
`test_class_own_to_s_inspect_display` (the class-value object must carry the
class and dispatch the program's own `to_s`/`inspect`); (5) the SAME `__enum_`
link for `value_leaves_logic` (BUILDFAIL — measured: the array-widening walk
must follow `&&`/`||` operands, an analysis rung) / `nested_while_shared_header`
(DIFF); (6) `test_hoisted_arg_keeps_nil`; (7) the local gap model's typed-read
wall; (8) the method-version family (11 DIFF rows); (9) a class-value `.new`
surface for exceptions (`test_poly_set_backtrace`); (10) the BUILDFAIL frontier
(282 — re-run the survey for the next cluster).

Status (iteration 659, 2026-11-04): **a top-level qualified class declaration
opens its declaring module (1 REFUSED→PASS).** `class Text::Comparable` at the
top level (its `module Text` declared elsewhere) was emitted as
`class Text__Comparable` AFTER the module closed, while use sites spell
`Text::Text__Comparable` — the build error iteration 658's per-argument print
fix exposed (the program had been REFUSED by a later `p` argument). The
nested-in-a-body path already opened the declaring module for a qualified
`class D::Foo`; Pass 1's top-level loop now wraps the declaration in
`module <enclosing emitted name>` … `end` when the constant path is qualified
and the enclosing type is emitted (box/`sp_box_send` overloads stay at the top
level). Manifest delta exactly 3 programs, all emitted and run: the target
**REFUSED→PASS** with `test_class_named_like_builtin_module_path` and
`test_class_named_like_native_class` holding their PASSes, **0 regressions**;
the 658 exposure is gone. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,570 expected / DIFF 32 expected (0
fixable; 5 inventory rows owed for removal) / EXITDIFF 2 / BUILDFAIL 283
expected / REFUSED 7,271**. Recorded in
`experiments/2026-11-04-toplevel-qualified-class.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,570
PASS / DIFF 32 / BUILDFAIL 283 / REFUSED 7,271**, and that adoption removes the
five PASS-flipped inventory rows; (2) the boxed/kind dispatch model (the general
form of 649 and the 633/636/646 dead ends: a union's element kinds need one
branch per kind); (3) the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (String/Hash `clear`, Hash
`compact`/`to_a`/`entries`/`fetch_values`, Array-only
`concat`/`deconstruct`/`difference`/`intersection`/`to_ary`/`union`,
`flatten(n)`/`max(n)`/`min(n)`/`insert(n)` — helper work); (4) a first-class
`method(:m)` VALUE (134 corpus programs mention `.method(:`; 130 are REFUSED);
(5) the remaining class-display row `test_class_own_to_s_inspect_display` (the
class-value object must carry the class and dispatch the program's own
`to_s`/`inspect`); (6) the SAME `__enum_` link for `value_leaves_logic`
(BUILDFAIL) / `nested_while_shared_header` (DIFF); (7) `test_hoisted_arg_keeps_nil`
(needs nil-at-an-argument + a nilable callee parameter); (8) the local gap
model's typed-read wall; (9) the method-version family (11 DIFF rows); (10) a
class-value `.new` surface for exceptions (`test_poly_set_backtrace`); (11) the
BUILDFAIL frontier (283 — re-run the survey for the next cluster).

Status (iteration 658, 2026-11-04): **per-argument print context and a program
`hash` fed to Crystal's hasher (2 PASS: 1 DIFF→PASS, 1 REFUSED→PASS, plus one
REFUSED→BUILDFAIL exposure).** `cr_emit_call`'s output-helper arm set
`g->nil_ok`/`class_render` once before the argument loop, but every child
emission clears the flag, so every argument after the first lost Ruby's
nil-tolerant read — `p h[:missing]` emitted `h[:missing]?` while
`p 0, h[:missing]` emitted `h[:missing]` and raised KeyError; the flags are now
set per ARGUMENT. And a program's 0-parameter `def hash` was emitted as
`def hash()`, which Crystal's Hash never calls (it calls `hash(hasher)`), so it
never ran; a program class now also emits
`def hash(hasher); hasher.int(hash); end` (gated by
`cr_rb_builtin_class_name` so a reopened Crystal builtin keeps its own hasher,
and skipped for Structs), which buckets with the program's own hash and runs its
side effects. Manifest delta 24 programs, all emitted and run:
`test_hash_key_user_hash_only` **DIFF→PASS**,
`test_cmethod_default_new_subclass` **REFUSED→PASS**, and one recorded
REFUSED→BUILDFAIL exposure
(`test_namespaced_class_named_like_builtin_module`), **0 PASS regressions**. Gate
green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,569 expected / DIFF 32 expected (0 fixable; 5 inventory rows owed for
removal) / EXITDIFF 2 / BUILDFAIL 284 expected / REFUSED 7,272**. Recorded in
`experiments/2026-11-04-print-args-and-user-hash.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,569
PASS / DIFF 32 / BUILDFAIL 284 / REFUSED 7,272**, and that adoption removes the
five PASS-flipped inventory rows; (2) the boxed/kind dispatch model (the general
form of 649 and the 633/636/646 dead ends: a union's element kinds need one
branch per kind); (3) the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (String/Hash `clear`, Hash
`compact`/`to_a`/`entries`/`fetch_values`, Array-only
`concat`/`deconstruct`/`difference`/`intersection`/`to_ary`/`union`,
`flatten(n)`/`max(n)`/`min(n)`/`insert(n)` — helper work); (4) a first-class
`method(:m)` VALUE (134 corpus programs mention `.method(:`; 130 are REFUSED);
(5) the remaining class-display row `test_class_own_to_s_inspect_display` (the
class-value object must carry the class and dispatch the program's own
`to_s`/`inspect`); (6) `test_namespaced_class_named_like_builtin_module` (the
exposure above: `.class` of a namespaced user class in a print position); (7)
the SAME `__enum_` link for `value_leaves_logic` (BUILDFAIL) /
`nested_while_shared_header` (DIFF); (8) `test_hoisted_arg_keeps_nil`; (9) the
local gap model's typed-read wall; (10) the method-version family (11 DIFF
rows); (11) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (12) the BUILDFAIL frontier (284 — re-run the
survey for the next cluster).

Status (iteration 657, 2026-11-04): **blockless `select`/`reject` answers
Ruby's Enumerator (1 BUILDFAIL→PASS).** Ruby's blockless
`select`/`reject`/`find_all`/`filter` answers an Enumerator over the receiver's
own elements (until a block is given, its `each` re-runs the method, so `next`
walks every element and `class` is Enumerator); Crystal's
`Array#select`/`Range#select` refuse to be called without a block, so
`x = (1..3).select` was a build error. Crystal's blockless `each` iterator IS
that enumerator, so `cr_emit_call_special` emits `<recv>.each` for a blockless,
argument-less call on a concrete Array/object-array/Range with no user
override, and `cr_blockless_enum_sel` /
`cr_local_binds_blockless_enum_sel` make the `.class` arm answer
`SpClassName.new("Enumerator")` (the shape the blockless `Range#sort_by`
sibling already had). Manifest delta is exactly one program
(`test_issue_3062` **BUILDFAIL→PASS**); a 345-program
select/reject/find_all/filter subset shows exactly that one transition, **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,567 expected / DIFF 33 expected (0 fixable; 4
inventory rows owed for removal) / EXITDIFF 2 / BUILDFAIL 283 expected /
REFUSED 7,274**. Recorded in
`experiments/2026-11-04-blockless-select-enumerator.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,567
PASS / DIFF 33 / BUILDFAIL 283 / REFUSED 7,274**, and that adoption removes the
four enumerator inventory rows; (2) the boxed/kind dispatch model (the general
form of 649 and the 633/636/646 dead ends: a union's element kinds need one
branch per kind); (3) the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (String/Hash `clear`, Hash
`compact`/`to_a`/`entries`/`fetch_values`, Array-only
`concat`/`deconstruct`/`difference`/`intersection`/`to_ary`/`union`,
`flatten(n)`/`max(n)`/`min(n)`/`insert(n)` — helper work); (4) a first-class
`method(:m)` VALUE (134 corpus programs mention `.method(:`; 130 are REFUSED —
measured this iteration as the largest unstarted family); (5) the remaining
class-display row `test_class_own_to_s_inspect_display` (needs the class-value
object to carry the class and dispatch the program's own `to_s`/`inspect`); (6)
the SAME `__enum_` link for `value_leaves_logic` (BUILDFAIL) /
`nested_while_shared_header` (DIFF); (7) `test_hoisted_arg_keeps_nil` (needs
nil-at-an-argument + a nilable callee parameter); (8) the local gap model's
typed-read wall; (9) the method-version family (11 DIFF rows); (10) a
class-value `.new` surface for exceptions (`test_poly_set_backtrace`); (11) the
BUILDFAIL frontier (283 — re-run the survey for the next cluster).

Status (iteration 656, 2026-11-04): **the first-class Enumerator value — its
inspect label and a stored `with_index` (4 DIFF→PASS).** Ruby prints a
blockless `[1, 2, 3].each` as `#<Enumerator: [1, 2, 3]:each>`, but the
emitter's spelling of the chain is the SOURCE collection (a `tap` for a block
form), so `p v` printed the collection; and a stored enumerator's
`with_index { }` answered `nil` (Crystal's `Iterator#with_index`) where Ruby
answers the source receiver of its `each`. `cr_enum_value_src` walks block
forms of `reverse_each`/`each_slice`/`each_cons`/`each_entry` (and the two
desugar hops `enum_self_result` / `enum_recv` transparently) down to a
blockless `each`/`each_index`/`each_with_index` over a LITERAL array or range,
answering the source node and the `each`-family label; `cr_emit_enum_label`
renders a `p`/`puts`/`print` argument of that shape as
`SpClassName.new("#<Enumerator: " + <src>.inspect + ":<label>>")` (the
class-name shim writes its name for both `inspect` and `to_s`), emitting a
non-local chain first so its blocks still run; `cr_emit_with_index` emits
`(tmp = <src>; tmp.each_with_index(off) { … }; tmp)` for a local bound to one.
Manifest delta is exactly 4 programs, all **DIFF→PASS**
(`test_enumerator_block_returns_self`, `test_enumerator_each_entry_receiver`,
`test_enum_reverse_each_answer`, `test_enum_with_index_value`); a 291-program
`*enum*` run reports 27 PASS with the status diff exactly those four and **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,566 expected / DIFF 33 expected (0 fixable; 4
inventory rows owed for removal) / EXITDIFF 2 / BUILDFAIL 284 / REFUSED
7,274**. Recorded in `experiments/2026-11-04-enumerator-value-label.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,566
PASS / DIFF 33 / BUILDFAIL 284 / REFUSED 7,274**, and that adoption removes the
four enumerator inventory rows; (2) the boxed/kind dispatch model (the general
form of 649 and the 633/636/646 dead ends: a union's element kinds need one
branch per kind); (3) the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (String/Hash `clear`, Hash
`compact`/`to_a`/`entries`/`fetch_values`, Array-only
`concat`/`deconstruct`/`difference`/`intersection`/`to_ary`/`union`,
`flatten(n)`/`max(n)`/`min(n)`/`insert(n)` — helper work); (4) a first-class
`method(:m)` VALUE; (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (7) `test_hoisted_arg_keeps_nil`
(needs nil-at-an-argument + a nilable callee parameter); (8) the local gap
model's typed-read wall; (9) the method-version family (11 DIFF rows); (10) a
class-value `.new` surface for exceptions (`test_poly_set_backtrace`); (11) the
BUILDFAIL frontier (284; the largest first-error cluster is 3, so singleton
work).

Status (iteration 655, 2026-11-04): **IO#print/puts/close on a union receiver (1
BUILDFAIL→PASS).** `h = { 3 => File.open(path, "w"), 4 => "s" }` emits
`Hash(Int64, File | String)`, so `h[3]` has the union type and has neither
`print`, `puts` nor `close` as a single Crystal method. `cr_recv_is_io_hash_elem()`
recognises an `x[i]` read of a hash literal (or of a local bound to one, however
many times — the test re-binds `h` per block, which is why a single-write gate
did not fire) whose values mix a known IO stream with another kind; `print`/
`puts` on it route through `sp_io_print_any` / `sp_io_puts_any` (an `IO`
overload writes the stream — binary-safe, so the embedded NUL survives — and a
fallback repeats Kernel's own print/puts), and `close` through
`sp_io_close_any` (IO closes; anything else raises Ruby's NoMethodError). The
target is byte-identical to CRuby; the manifest delta is exactly that program
(so nothing else can move), the one-program corpus run is PASS, **0
regressions**, no new DIFF. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,562 / DIFF 37 (0 fixable; 0 rows owed) /
EXITDIFF 2 / BUILDFAIL 284 / REFUSED 7,274**. Recorded in
`experiments/2026-11-04-io-union-print.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,562
PASS / DIFF 37 / BUILDFAIL 284 / REFUSED 7,274**; (2) the boxed/kind dispatch
model (the general form of 649 and the 633/636/646 dead ends: a union's element
kinds need one branch per kind — the IO shape landed here is the narrow form);
(3) the RE-ITERABLE enumerator value: two `enumerator-values` DIFFs differ only
in the Enumerator `inspect` label (`#<Enumerator: 1..3:each>`) and the third
(`test_enum_with_index_value`) needs a stored enumerator's with_index to drain
and answer its source receiver — the emitter holds only the Crystal Iterator, so
it needs a source mapping (measured this iteration: the fold already knows the
source at the production site, so a `SpEnum`-at-the-fold rung is the shape); (4)
the remaining class-display row `test_class_own_to_s_inspect_display`;
(5) a first-class `method(:m)` VALUE; (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (7) `test_hoisted_arg_keeps_nil`
(needs nil-at-an-argument + a nilable callee parameter); (8) the local gap
model's typed-read wall; (9) the method-version family (11 DIFF rows); (10) a
class-value `.new` surface for exceptions (`test_poly_set_backtrace`); (11) the
BUILDFAIL frontier (284; the largest first-error cluster is 3, so singleton
work). Two measured dead ends this iteration: `test_yield_receiver_builtin_itself_hash_and_case_methods`
needs a run-time Symbol (Crystal cannot mint one: `:ab.capitalize` has no
spelling), and `test_time_year_zero_padded` needs a year above 9999 (Crystal's
Time rejects it).

Status (iteration 654, 2026-11-04): **the emitter's unbounded SpStr scan (15
crashes → named refusals, no PASS change).** Fifteen corpus programs segfaulted
the emitter instead of refusing (the runner logged them REFUSED with an empty
reason). `gdb` shows the same alternating stack on each: the pre-emission "is
this expression a mutable String?" scan recursed without a bound —
`cr_scan_is_spstr` → `cr_scan_call_returns_spstr_ivar` →
`cr_scan_ivar_written_spstr` → `cr_scan_is_spstr` — so a class whose readers are
written from each other (or the same shape inside a required `time`/`uri`/`date`
package) exhausted the process stack. The scan now threads a depth through a
`cr_scan_is_spstr_d` worker; past `CR_SCAN_DEPTH` (16) the answer is "not a
mutable String", the only answer a cyclic definition can support. The emission
manifest is **unchanged over all 9,159 programs**; each of the 15 now exits 1
with zero stdout and a named first obstacle. A 45-program targeted run (the 15
plus 30 baselined PASSes with mutable-string/scan names) reports 30 PASS / 15
REFUSED, **0 regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Counts at HEAD unchanged: **PASS 1,561 / DIFF 37 (0 fixable; 0 rows
owed) / EXITDIFF 2 / BUILDFAIL 285 / REFUSED 7,274**. Recorded in
`experiments/2026-11-04-emitter-stack-overflow.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,561
PASS / DIFF 37 / BUILDFAIL 285 / REFUSED 7,274**; (2) the boxed/kind dispatch
model (the general form of 649 and the 633/636/646 dead ends: a union's element
kinds need one branch per kind); (3) the RE-ITERABLE enumerator value: two
`enumerator-values` DIFFs differ only in the Enumerator `inspect` label
(`#<Enumerator: 1..3:each>`), the third (`test_enum_with_index_value`) needs a
stored enumerator's with_index to drain and answer its source receiver — the
emitter holds only the Crystal Iterator, so it needs a source mapping; (4) the
remaining class-display row `test_class_own_to_s_inspect_display` (needs
class-value display); (5) a first-class `method(:m)` VALUE; (6) the SAME
`__enum_` link for `value_leaves_logic` / `nested_while_shared_header`; (7)
`test_hoisted_arg_keeps_nil` (needs nil-at-an-argument + a nilable callee
parameter: the boundary model); (8) the local gap model's typed-read wall; (9)
the method-version family (11 DIFF rows; the backend emits only the last `def`);
(10) a class-value `.new` surface for exceptions (`test_poly_set_backtrace`);
(11) the BUILDFAIL frontier (285; largest first-error cluster 3, so singleton
work).

Status (iteration 653, 2026-11-04): **a Regexp pattern in the union
String-transform dispatch (2 PASS: 1 BUILDFAIL→PASS, 1 REFUSED→PASS).** A
poly-valued hash read emits the union `Int64 | String`, so `v.gsub(/re/, "_")`
had no single Crystal method; 640's `sp_strx_any` arm rejected every
non-plain-String argument. The arm now accepts a `TY_REGEX` argument in
position 0 for the two-argument `sub`/`gsub` form (Crystal's
`String#gsub(pattern : Regex, replacement : String)` expands the same
`\1`-style backreferences), and `sp_strx_any` gains the matching `a : Regex`
overloads (any non-String receiver raises Ruby's NoMethodError, the same
fallback the String overloads use). `test_poly_gsub_str_arm`
**BUILDFAIL→PASS** and `test_poly_sub_regexp_user_method_name`
**REFUSED→PASS**; manifest delta is exactly 4 programs (two baselined PASSes
gained only the overloads and re-run PASS), **0 regressions**, no new DIFF. Gate
green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,561 / DIFF 37 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 285 / REFUSED
7,274**. Recorded in `experiments/2026-11-04-union-regexp-gsub.md`.

Status (iteration 652, 2026-11-04): **run `20261104-183029` adopted (1,559
PASS).** The driver's delta run at the iteration-651 HEAD (`4cb537cb1`) confirms
**PASS 1,559 / DIFF 37 / EXITDIFF 2 / BUILDFAIL 286 / REFUSED 7,275** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,555 baselined, 0
regressions). Its four transitions are exactly iterations 648, 650 and 651, all
BUILDFAIL→PASS (`test_poly_string_aref_regexp`,
`test_poly_io_handle_methods`, `test_setter_value_nil_into_typed_writer`,
`test_nil_tested_recv_root`). The baseline is re-baselined IN PLACE (four
changed status rows, order and row count unchanged); the DIFF inventory was
already clean at **37 classified rows: 0 fixable, 31 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
No experiment note (no source change).

Next item, evidence-ordered: (1) the boxed/kind dispatch model (the general
form of 649 and the 633/636/646 dead ends: a union's element kinds need one
branch per kind); (2) the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (String/Hash `clear`, Hash
`compact`/`to_a`/`entries`/`fetch_values`, Array-only
`concat`/`deconstruct`/`difference`/`intersection`/`to_ary`/`union`,
`flatten(n)`/`max(n)`/`min(n)`/`insert(n)` — helper work); (3) the RE-ITERABLE
enumerator value (`enumerator-values` family, e.g. `test_issue_3229`); (4) the
remaining class-display row `test_class_own_to_s_inspect_display`; (5) a
first-class `method(:m)` VALUE; (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`; (7) `test_hoisted_arg_keeps_nil`;
(8) the local gap model's typed-read wall; (9) the method-version family (11
DIFF rows); (10) a class-value `.new` surface for exceptions
(`test_poly_set_backtrace`); (11) the BUILDFAIL frontier (286).

Next item, evidence-ordered: (1) the driver's next run should confirm **1,561
PASS / DIFF 37 / BUILDFAIL 285 / REFUSED 7,274**; (2) the boxed/kind dispatch
model (the general form of 649 and the 633/636/646 dead ends: a union's element
kinds need one branch per kind); (3) the RE-ITERABLE enumerator value
(`enumerator-values` family, e.g. `test_issue_3229`); (4) the remaining
class-display row `test_class_own_to_s_inspect_display`; (5) a first-class
`method(:m)` VALUE; (6) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (7) `test_hoisted_arg_keeps_nil`; (8) the local
gap model's typed-read wall; (9) the method-version family (11 DIFF rows; needs
a version model — the backend emits only the last `def`); (10) a class-value
`.new` surface for exceptions (`test_poly_set_backtrace`); (11) the BUILDFAIL
frontier (285).

Status (iteration 651, 2026-11-04): **a user-method CALL receiver asserts its
maybe-nil result (2 BUILDFAIL→PASS).** `def maybe(b) = b ? [1] : nil` makes
Crystal infer `T | Nil` for the call value; 648 asserted this for a local, but
a direct call receiver still emitted the raw union. `cr_call_may_nil(call)` now
runs in `cr_emit_recv` when the receiver's analyzer type is a user object and
appends `.not_nil!` (`s.set(x).name`, `parent.churn(arg)`). The first attempt
let `cr_local_write_may_nil()` accept a `CallNode`, which widened the concat nil
guard and reordered argument/receiver evaluation (3 PASS regressions); the
predicate was split out and the concat arm kept local-only. Manifest delta 32
programs; gains `test_setter_value_nil_into_typed_writer` and
`test_nil_tested_recv_root`, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,559 / DIFF 37 (0
fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 286 / REFUSED 7,275**. Recorded
in `experiments/2026-11-04-call-receiver-maybe-nil.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,559
PASS / DIFF 37 / BUILDFAIL 286 / REFUSED 7,275**; (2) the boxed/kind dispatch
model (the general form of 649 and the 633/636 dead ends); (3) the remaining
`yield_receiver_builtin_*` worksheet row; (4) the RE-ITERABLE enumerator value
(`enumerator-values` family, e.g. `test_issue_3229`); (5) the remaining
class-display row `test_class_own_to_s_inspect_display`; (6) a first-class
`method(:m)` VALUE; (7) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (8) `test_hoisted_arg_keeps_nil`; (9) the local
gap model's typed-read wall; (10) the method-version family (11 DIFF rows); (11)
a class-value `.new` surface for exceptions (`test_poly_set_backtrace`); (12)
the BUILDFAIL frontier (286).

Status (iteration 650, 2026-11-04): **an IO element of an array literal gets
the IO method surface (1 BUILDFAIL→PASS).** `box = [$stdout, $stderr];
box[0].putc 51` and `pair = [r, w]; pair[0].read` read an IO out of an array
literal, but the analyzer's TyKind for the element is not `TY_IO`, so the
IO-only arms did not fire (and the broad `TY_POLY` gate measured in 646
misroutes other poly receivers). `cr_recv_is_io_elem()` is a precise predicate
— an `x[i]` whose receiver resolves to an array literal whose elements are
known IO streams or statically `TY_IO` — added to the `putc`, `read` (both
arities) and `write` (one and many arguments) arms; `sp_io_putc` is the gated
helper (Integer codepoint or a String's first character, answering the
argument). The target is byte-identical to CRuby; manifest delta is 2 programs:
the target **BUILDFAIL→PASS** and `test_io_pipe_sync_write` holds its PASS, **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,557 / DIFF 37 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 288 / REFUSED 7,275**. Recorded in
`experiments/2026-11-04-io-element-gate.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,557
PASS / DIFF 37 / BUILDFAIL 288 / REFUSED 7,275**; (2) the boxed/kind dispatch
model (the general form of 649 and the 633/636 dead ends; a union's element
kinds need one branch per kind); (3) the rest of the maybe-nil return model (a
CALL receiver like `s.set(...)`); (4) the remaining `yield_receiver_builtin_*`
worksheet row; (5) the RE-ITERABLE enumerator value (`enumerator-values`
family); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) a first-class `method(:m)` VALUE;
(8) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (9) `test_hoisted_arg_keeps_nil`; (10) the local
gap model's typed-read wall; (11) the method-version family (11 DIFF rows); (12)
the BUILDFAIL frontier (288).

Status (iteration 649, 2026-11-04): **a plain union user-method dispatch
measured and reverted (no source change).** `test_user_method_shared_builtin_name`
calls `f2.replace("sel") { }` where `f2` is `Frag | String`; a raw-union arm
that tested `when Frag` and raised for everything else fixed the block call but
REGRESSED two baselined PASSes to DIFF
(`test_chain_append_captured_strbuf`, `test_inlined_method_celled_local`) and
exposed three BUILDFAILs as DIFF: a plain union may hold a builtin whose own
method is the right answer (`Array#replace` for `arrs[1].replace([3,4])`), and
the else arm raises instead. The dispatch must know the union's ELEMENT KINDS
(one branch per kind, the boxed/kind-dispatch model), not a single class-name
test. Reverted; tree at HEAD. Recorded in
`experiments/2026-11-04-union-user-method-dispatch-measured.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,556
PASS / DIFF 37 / BUILDFAIL 289 / REFUSED 7,275**; (2) an `is-an-io-element`
predicate (an index read of an array literal of IO constants, or an `IO.pipe`
pair element) to gate `putc`/`write`/`read` without the broad `TY_POLY` gate
that regressed two programs in 646 — a narrow path toward
`test_poly_io_handle_methods`; (3) the boxed/kind dispatch model (the general
form of 649 and the 633/636/646 dead ends); (4) the rest of the maybe-nil return
model (a CALL receiver like `s.set(...)`); (5) the remaining
`yield_receiver_builtin_*` worksheet row; (6) the RE-ITERABLE enumerator value
(`enumerator-values` family); (7) the remaining class-display row
`test_class_own_to_s_inspect_display`; (8) a first-class `method(:m)` VALUE;
(9) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (10) `test_hoisted_arg_keeps_nil`; (11) the local
gap model's typed-read wall; (12) the method-version family (11 DIFF rows); (13)
the BUILDFAIL frontier (289).

Status (iteration 648, 2026-11-04): **a maybe-nil user-method binding asserts
at a receiver read (1 BUILDFAIL→PASS).** `cr_local_write_may_nil()` already
recognised a local whose single write is a bare call to a user method whose
tail may answer nil (`def maybe(b) = b ? io : nil`), but it was only consulted
for an array `concat` argument. Crystal infers such a local as `T | Nil` while
the analyzer typed the call concretely, so a receiver read (`s.puts`) had no
method on Nil. The function now accepts a WRITE node as well as a read, and the
first-binding rule that marks pop/shift/read/wait_readable/getter locals as
`nilable_locals` also marks such a call binding (guarded by "some read is not
nil-safe"), so a receiver read asserts (Ruby's NoMethodError on nil) and a
nil-tolerant read keeps the union. Manifest delta 81 programs (the pin changes
`.not_nil!` emission), the targeted run keeps its 56 PASSes and moves
`test_poly_string_aref_regexp` **BUILDFAIL→PASS**, **0 regressions**.
`test_poly_io_handle_methods` still needs its `putc`/`write`/`read` run-time
dispatch. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Counts
at HEAD: **PASS 1,556 / DIFF 37 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 289 / REFUSED 7,275**. Recorded in
`experiments/2026-11-04-maybe-nil-return-binding.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,556
PASS / DIFF 37 / BUILDFAIL 289 / REFUSED 7,275**; (2) the boxed dispatch /
container model (a run-time kind dispatch for poly receivers, plus the typed
element surface; would close the 633/636/646 dead ends); (3) the rest of the
maybe-nil return model (a CALL receiver like `s.set(...)` in a receiver
position); (4) the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the rest
is helper work); (5) the RE-ITERABLE enumerator value (`enumerator-values`
family); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) a first-class `method(:m)` VALUE;
(8) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (9) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (10) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (11) the method-version family (11 DIFF
rows); (12) the BUILDFAIL frontier (289).

Status (iteration 647, 2026-11-04): **run `20261104-173625` adopted (1,555
PASS).** The driver's full run at the iteration-646 HEAD (`dbd0e51aa`) confirms
**PASS 1,555 / DIFF 37 / EXITDIFF 2 / BUILDFAIL 290 / REFUSED 7,275** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,553 baselined, 0
regressions). Its two transitions are exactly iterations 644–645, both
BUILDFAIL→PASS (`test_yield_receiver_builtin_reopened`,
`test_io_readpartial_negative_length`). The baseline is re-baselined IN PLACE
(two changed status rows, order and row count unchanged); the DIFF inventory
was already clean at **37 classified rows: 0 fixable, 31 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
No experiment note (no source change).

Next item, evidence-ordered: (1) the boxed dispatch/container model (a run-time
kind dispatch for poly receivers, plus the typed element surface; would close
the 633/636/646 dead ends); (2) the maybe-nil RETURN model (a local bound from a
user method that may answer nil asserts at a receiver read; blocks
`test_poly_io_handle_methods` and the union `name` row); (3) the remaining
`yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the rest
is helper work); (4) the RE-ITERABLE enumerator value (`enumerator-values`
family); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) a first-class `method(:m)` VALUE;
(7) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (8) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (9) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (10) the method-version family (11 DIFF
rows); (11) the BUILDFAIL frontier (290).

Status (iteration 646, 2026-11-04): **poly IO dispatch measured (no source
change).** `test_poly_io_handle_methods` reads an IO out of a poly container;
`box[0].puts`/`print`/`flush` compile on the emitted IO::FileDescriptor, but
`putc` and the Slice-taking `write` need helpers, and after adding
`sp_io_putc` and broadening the `read`/`write` arms to `TY_POLY`/`TY_UNKNOWN`
the program still fails at `s.puts` where `s = maybe(true)` is a maybe-nil
user-method result (`IO::FileDescriptor | Nil`) — a receiver read must assert,
which needs the maybe-nil RETURN model. Worse, the broadened type gates
REGRESSED two baselined PASSes
(`test_share_strings_class_value_builtin_io`,
`test_share_strings_class_value_mutating_read`): a poly receiver is not
necessarily an IO, so the durable form is a run-time `is_a?(IO)` dispatch, not a
static type gate. Reverted; tree at HEAD. Recorded in
`experiments/2026-11-04-poly-io-dispatch-measured.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,555
PASS / DIFF 37 / BUILDFAIL 290 / REFUSED 7,275**; (2) the boxed
dispatch/container model (a run-time kind dispatch for poly receivers, plus the
typed element surface; would close the 633/636/646 dead ends); (3) the
maybe-nil RETURN model (a local bound from a user method that may answer nil
asserts at a receiver read; blocks `test_poly_io_handle_methods` and the union
`name` row); (4) the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the rest
is helper work); (5) the RE-ITERABLE enumerator value (`enumerator-values`
family); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) a first-class `method(:m)` VALUE;
(8) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (9) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (10) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (11) the method-version family (11 DIFF
rows); (12) the BUILDFAIL frontier (290).

Status (iteration 645, 2026-11-04): **`IO#readpartial` with Ruby's order of
checks (1 BUILDFAIL→PASS).** Crystal's `IO` has no `readpartial` at all.
Ruby's `readpartial(n)` checks a negative length FIRST (before reading or
checking the stream — even a closed handle says the same), answers "" for 0,
and otherwise returns the available bytes up to n (EOFError at EOF).
`readpartial` on an IO/poly receiver now routes through a gated
`sp_readpartial` (IO overload: negative-length ArgumentError, "" for 0,
`io.read(buf)` and `IO::EOFError` at EOF; a non-IO overload raises Ruby's
NoMethodError). The target is byte-identical to CRuby; manifest delta is
exactly that program (HASH-only), **0 regressions**. Gate green (`JOBS=12`;
ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,555 / DIFF 37
(0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 290 / REFUSED 7,275**.
Recorded in `experiments/2026-11-04-io-readpartial.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,555
PASS / DIFF 37 / BUILDFAIL 290 / REFUSED 7,275**; (2) the boxed
dispatch/container model (a poly receiver's own methods, plus the typed element
surface; would close the 633/636 dead ends and the union `size`/`name` rows);
(3) the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the rest
is helper work); (4) the RE-ITERABLE enumerator value (`enumerator-values`
family); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) a first-class `method(:m)` VALUE;
(7) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (8) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (9) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (10) the method-version family (11 DIFF
rows); (11) the BUILDFAIL frontier (290).

Status (iteration 644, 2026-11-04): **reopened-builtin methods lifted to
helpers (1 BUILDFAIL→PASS).** A literal-bodied method of a reopened
`Integer`/`Float` must not be re-opened in place: `Int#abs` overrides the
method Crystal's own stdlib calls (`self >> count.abs`, a build error), and
Crystal's unary minus bypasses a reopened no-arg `-` entirely (probed:
`p(-5)` stays -5 with the def present). `cr_literal_body()` recognises a
single-literal body and `cr_reopen_literal_method()` a literal-bodied
zero-parameter method of a reopened builtin; such a method named `abs`,
`itself`, `-@` or `magnitude` is lifted to a top-level helper (an overload per
builtin class answering its literal, plus Ruby's fallback: identity for
`itself`, `abs` for `abs`/`magnitude`, unary minus for `-@`), and its
zero-argument calls route there (the `-@` routing in the unary-operator arm, so
the receiver is evaluated once). The helpers are flushed at the end of the
program. The target is byte-identical to CRuby; manifest delta is exactly that
program (HASH-only), **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,554 / DIFF 37 (0
fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 291 / REFUSED 7,275**.
Recorded in `experiments/2026-11-04-reopened-builtin-helpers.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,554
PASS / DIFF 37 / BUILDFAIL 291 / REFUSED 7,275**; (2) the boxed
dispatch/container model (a poly receiver's own methods, plus the typed element
surface; would close the 633/636 dead ends and the union `size`/`name` rows);
(3) the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the rest
is helper work); (4) the RE-ITERABLE enumerator value (`enumerator-values`
family); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) a first-class `method(:m)` VALUE;
(7) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (8) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (9) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (10) the method-version family (11 DIFF
rows); (11) the BUILDFAIL frontier (291).

Status (iteration 643, 2026-11-04): **reopened-builtin dispatch measured (no
source change).** `test_yield_receiver_builtin_reopened` reopens `Integer` with
literal-bodied `abs`/`itself`/`-@` and `Float` with `magnitude`; the emitter's
struct reopen makes `Int#abs` override the method Crystal's stdlib calls
(`self >> count.abs`), breaking the build. A hand-patch shows three coordinated
pieces are required: (1) skip the colliding literal-bodied method and emit it
as a helper; (2) a per-name dispatcher with a builtin fallback (plus
`Integer#magnitude = abs`, which Crystal lacks); (3) route the unary operator
forms through it — the reopened `Int#-` does NOT take effect for Crystal's
unary minus (`p(-5)` stays -5 with the reopen present), so `-@` cannot be fixed
by the reopen alone. Pieces (1)+(2) still leave `-@` wrong, so nothing was
landed; the tree is at HEAD. Recorded in
`experiments/2026-11-04-reopened-builtin-dispatch-measured.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,553
PASS / DIFF 37 / BUILDFAIL 292 / REFUSED 7,275**; (2) the reopened-builtin
dispatch model as three coordinated pieces above
(`test_yield_receiver_builtin_reopened`); (3) the boxed dispatch/container model
(a poly receiver's own methods, plus the typed element surface; would close the
633/636 dead ends); (4) the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the rest
is helper work); (5) the RE-ITERABLE enumerator value (`enumerator-values`
family); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) a first-class `method(:m)` VALUE;
(8) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (9) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (10) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (11) the method-version family (11 DIFF
rows); (12) the BUILDFAIL frontier (292).

Status (iteration 642, 2026-11-04): **run `20261104-164942` adopted (1,553
PASS).** The driver's full run at the iteration-641 HEAD (`d609976f5`) confirms
**PASS 1,553 / DIFF 37 / EXITDIFF 2 / BUILDFAIL 292 / REFUSED 7,275** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,548 baselined, 0
regressions). Its five transitions are exactly iterations 638–641:
`test_zip_many_operands`, `test_issue_3223`,
`test_poly_recv_str_transform_class_method` and `test_hash_reader_as_key`
BUILDFAIL→PASS, plus
`test_poly_recv_string_shortcut_beside_class_method` REFUSED→PASS. The baseline
is re-baselined IN PLACE (five changed status rows, order and row count
unchanged); the DIFF inventory was already clean at **37 classified rows: 0
fixable, 31 structural, 6 environmental**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). No experiment note (no source change).

Next item, evidence-ordered: (1) the reopened-builtin DISPATCH model — a user
method on a reopened builtin (`Int#abs = "int-abs"`) currently overrides the
stdlib method Crystal itself calls (`self >> count.abs`), so it must be emitted
under a helper name with the program's own calls routed to it
(`test_yield_receiver_builtin_reopened`; the struct spelling of 627 is the
first, insufficient piece); (2) the boxed dispatch/container model (a poly
receiver's own methods, plus the typed element surface; would close the
633/636 dead ends); (3) the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the rest
is helper work); (4) the RE-ITERABLE enumerator value (`enumerator-values`
family); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) a first-class `method(:m)` VALUE;
(7) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (8) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (9) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (10) the method-version family (11 DIFF
rows); (11) the BUILDFAIL frontier (292).

Status (iteration 641, 2026-11-04): **a user `hash` reader and `eql?` keyed
Hash (1 BUILDFAIL→PASS).** Crystal's Hash calls the key's 0-argument `hash` and
requires an Integer, so a class whose `hash` is an `attr_reader` over
`@hash = nil` (`Int64?`) failed to build for every key type; Ruby raises
TypeError ("no implicit conversion of nil into Integer"), which the test
rescues. And Ruby's Hash compares keys with `eql?` while Crystal's uses `==`,
so a class defining `eql?` with Object's identity `==` had structurally-equal
keys looking distinct. A generated reader named `hash` over a nilable ivar now
answers through a guard raising Ruby's TypeError (with a gated `class
TypeError`), and a class that defines `eql?` and no `==` gets a synthesized
`def ==(other); eql?(other); end`. The target is byte-identical to CRuby;
manifest delta 2 programs (one PASS holds), target **BUILDFAIL→PASS**, **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,553 / DIFF 37 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 292 / REFUSED 7,275**. Recorded in
`experiments/2026-11-04-hash-reader-eql-key.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,553
PASS / DIFF 37 / BUILDFAIL 292 / REFUSED 7,275**; (2) the reopened-builtin
DISPATCH model — a user method on a reopened builtin (`Int#abs = "int-abs"`)
currently overrides the stdlib method Crystal itself calls
(`self >> count.abs`), so it must be emitted under a helper name with the
program's own calls routed to it (`test_yield_receiver_builtin_reopened`; the
struct spelling of 627 is the first, insufficient piece); (3) the boxed
dispatch/container model (a poly receiver's own methods, plus the typed element
surface; would close the 633/636 dead ends); (4) the remaining
`yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the rest
is helper work); (5) the RE-ITERABLE enumerator value (`enumerator-values`
family); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) a first-class `method(:m)` VALUE;
(8) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (9) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (10) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (11) the method-version family (11 DIFF
rows); (12) the BUILDFAIL frontier (292).

Status (iteration 640, 2026-11-04): **String transforms on a union receiver (2
PASS: 1 BUILDFAIL→PASS, 1 REFUSED→PASS).**
`value = options.fetch(:protocol, "http")` reads a `Hash(Symbol,
Int64|String)`, so `value` emits as `Int64 | String`; `value.sub(…)` and its
siblings had no single Crystal method on the union. A poly/union receiver's
`sub`/`gsub`/`tr`/`squeeze`/`delete_prefix` (one or two plain-String arguments,
no block) now routes through a gated `sp_strx_any` (String arm uses Crystal's
spellings, `delete_prefix` is `lchop`; anything else raises Ruby's
NoMethodError). The first version misrouted a user class's `squeeze(value)` with
an SpStr argument (`test_share_strings_builtin_fallback_arguments` regressed to
BUILDFAIL) and a Regexp `sub`, so the arm now requires plain `TY_STRING`
arguments — that PASS is restored and the Regexp program stays refused.
Manifest delta is 2 programs: the target **BUILDFAIL→PASS** and
`test_poly_recv_string_shortcut_beside_class_method` **REFUSED→PASS**, **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,552 / DIFF 37 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 293 / REFUSED 7,275**. Recorded in
`experiments/2026-11-04-union-string-transforms.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,552
PASS / DIFF 37 / BUILDFAIL 293 / REFUSED 7,275**; (2) the reopened-builtin
DISPATCH model — a user method on a reopened builtin (`Int#abs = "int-abs"`)
currently overrides the stdlib method Crystal itself calls
(`self >> count.abs`), so it must be emitted under a helper name with the
program's own calls routed to it (`test_yield_receiver_builtin_reopened`; the
struct spelling of 627 is the first, insufficient piece); (3) the boxed
dispatch/container model (a poly receiver's own methods, plus the typed element
surface; would close the 633/636 dead ends and `test_hash_reader_as_key`); (4)
the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the rest
is helper work); (5) the RE-ITERABLE enumerator value (`enumerator-values`
family); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) a first-class `method(:m)` VALUE;
(8) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (9) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (10) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (11) the method-version family (11 DIFF
rows); (12) the BUILDFAIL frontier (293).

Status (iteration 639, 2026-11-04): **`[].transpose` on a boxed empty literal
(1 BUILDFAIL→PASS).** Crystal's `Array#transpose` derives its element type with
`Enumerable.element_type`, which calls `each` on an element; the emitter boxes
an empty literal (`[]`) as `Array(SpValue).new` in that call context, so
`[].transpose` ran the macro on an `SpValue` and failed to compile. A
`transpose` call whose receiver is a provably EMPTY array literal now emits
`([] of Int64)` — Ruby's empty answer, with no element type for the library
macro to inspect. The target is byte-identical to CRuby; manifest delta is
exactly that program (HASH-only); the one-program corpus run is PASS, **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,550 / DIFF 37 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 294 / REFUSED 7,276**. Recorded in
`experiments/2026-11-04-empty-transpose.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,550
PASS / DIFF 37 / BUILDFAIL 294 / REFUSED 7,276**; (2) the reopened-builtin
DISPATCH model — a user method on a reopened builtin (`Int#abs = "int-abs"`)
currently overrides the stdlib method Crystal itself calls
(`self >> count.abs`), so it must be emitted under a helper name with the
program's own calls routed to it (`test_yield_receiver_builtin_reopened`; the
struct spelling of 627 is the first, insufficient piece); (3) the boxed
dispatch/container model (a poly receiver's own methods, plus the typed element
surface; would close the 633/636 dead ends and `test_hash_reader_as_key`); (4)
the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the rest
is helper work); (5) the RE-ITERABLE enumerator value (`enumerator-values`
family); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) a first-class `method(:m)` VALUE;
(8) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (9) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (10) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (11) the method-version family (11 DIFF
rows); (12) the BUILDFAIL frontier (294).

Status (iteration 638, 2026-11-04): **`zip` on a union receiver and Ruby's
padding (1 BUILDFAIL→PASS).** Two seams in `zip_many_operands`:
`[[0,1], "s"][0].zip(…)` has the type `Array(Int64) | String` and no single
Crystal `zip`, and Crystal's concrete `Array#zip` raises IndexError when an
operand is SHORTER than the receiver while Ruby pads with nil. A poly/union
`zip` (no block) now routes through `sp_zip_any` (an Array arm uses Crystal's
padded `zip?(*others).map(&.to_a)`, anything else raises Ruby's
NoMethodError); and in the typed Array arm a statically shorter literal operand
(fresh literal or a local bound to one, via `cr_lit_array_len`) selects the
`zip?` padding form (a longer operand is truncated by both languages). The
target is byte-identical to CRuby; manifest delta 3 programs (one PASS holds,
one BUILDFAIL stays), target **BUILDFAIL→PASS**, **0 regressions**. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,549 / DIFF 37 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 295 /
REFUSED 7,276**. Recorded in
`experiments/2026-11-04-union-zip-and-padding.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,549
PASS / DIFF 37 / BUILDFAIL 295 / REFUSED 7,276**; (2) the reopened-builtin
DISPATCH model — a user method on a reopened builtin (`Int#abs = "int-abs"`)
currently overrides the stdlib method Crystal itself calls
(`self >> count.abs`), so it must be emitted under a helper name with the
program's own calls routed to it (`test_yield_receiver_builtin_reopened`; the
struct spelling of 627 is the first, insufficient piece); (3) the boxed
dispatch/container model (a poly receiver's own methods, plus the typed element
surface; would close the 633/636 dead ends and `test_hash_reader_as_key`); (4)
the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the rest
is helper work); (5) the RE-ITERABLE enumerator value (`enumerator-values`
family); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) a first-class `method(:m)` VALUE;
(8) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (9) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (10) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (11) the method-version family (11 DIFF
rows); (12) the BUILDFAIL frontier (295).

Status (iteration 637, 2026-11-04): **run `20261104-155711` adopted (1,548
PASS).** The driver's full run at the iteration-635 HEAD (`ccca0037a`) confirms
**PASS 1,548 / DIFF 37 / EXITDIFF 2 / BUILDFAIL 296 / REFUSED 7,276** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,546 baselined, 0
regressions). Its two transitions are exactly iterations 634–635, both
BUILDFAIL→PASS (`test_boxed_time_round_ctime`,
`test_poly_times_block_param_typed`). The baseline is re-baselined IN PLACE
(two changed status rows, order and row count unchanged); the DIFF inventory
was already clean at **37 classified rows: 0 fixable, 31 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
No experiment note (no source change).

Next item, evidence-ordered: (1) the reopened-builtin DISPATCH model — a user
method on a reopened builtin (`Int#abs = "int-abs"`) currently overrides the
stdlib method Crystal itself calls (`self >> count.abs`), so it must be emitted
under a helper name with the program's own calls routed to it
(`test_yield_receiver_builtin_reopened`; the struct spelling of 627 is the
first, insufficient piece); (2) the boxed dispatch/container model (a poly
receiver's own methods, plus the typed element surface; would close the
633/636 dead ends and `test_hash_reader_as_key`); (3) the remaining
`yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the rest
is helper work); (4) the RE-ITERABLE enumerator value (`enumerator-values`
family); (5) the remaining class-display row
`test_class_own_to_s_inspect_display`; (6) a first-class `method(:m)` VALUE;
(7) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (8) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (9) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (10) the method-version family (11 DIFF
rows); (11) the BUILDFAIL frontier (296).

Status (iteration 636, 2026-11-04): **union `split`/`size` attempts measured and
reverted (no source change).** (A) `v = pick(true)` is `String | Int`;
`v.split(nil)` emitted raw. A gated `sp_split_any` (String arm → the existing
`sp_ruby_split`, else NoMethodError) made the split lines compile, but the
target then failed at `v.size > 100` on the same union; with the split arm
alone there was no PASS gain and 3 REFUSED programs began to emit. (B)
Extending the existing `sp_len_any` arm to `TY_POLY`/`TY_UNKNOWN` made the
target PASS but regressed nine baselined PASSes (a poly receiver may be a user
object whose own `size` `sp_len_any` cannot answer) and exposed seven REFUSED
programs. Both reverted; the durable fix is the boxed dispatch/container model
already queued. Recorded in
`experiments/2026-11-04-union-split-and-size-dead-ends.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,548
PASS / DIFF 37 / BUILDFAIL 296 / REFUSED 7,276**; (2) the reopened-builtin
DISPATCH model — a user method on a reopened builtin (`Int#abs = "int-abs"`)
currently overrides the stdlib method Crystal itself calls
(`self >> count.abs`), so it must be emitted under a helper name with the
program's own calls routed to it (`test_yield_receiver_builtin_reopened`; the
struct spelling of 627 is the first, insufficient piece); (3) the boxed
dispatch/container model (a poly receiver's own methods, plus the typed element
surface; would close the 633/636 dead ends and `test_hash_reader_as_key`); (4)
the remaining `yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the rest
is helper work); (5) the RE-ITERABLE enumerator value (`enumerator-values`
family); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) a first-class `method(:m)` VALUE;
(8) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (9) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (10) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (11) the method-version family (11 DIFF
rows); (12) the BUILDFAIL frontier (296).

Status (iteration 635, 2026-11-04): **`times` and `*` on a poly/union receiver
(1 BUILDFAIL→PASS).** `n = [3, "s", nil][i]` has the emitted type
`Int64 | String | Nil`; `n.times { |i| … }` has no Crystal spelling (only
`Int#times`) and `j * 10` has no `*` either. A poly/union `times` with a block
now routes through `sp_times_any` (`n.times { |i| yield i.to_i64 }` for an Int,
else Ruby's NoMethodError), and `*` through `sp_mul_any` (Int/Float products,
String/SpStr repeat, Array repeat, else NoMethodError). The Array arm was added
after the targeted run caught
`test_yield_receiver_builtin_star_plusat_prepend_slice_bang` regressing
(`yield * 2` on an Array); with it that PASS is restored. The target is
byte-identical to CRuby; manifest delta 43 programs (the `*` arm is broad), the
targeted run keeps its 27 PASSes and 15 other BUILDFAILs, target
**BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,548 / DIFF 37 (0
fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 296 / REFUSED 7,276**.
Recorded in `experiments/2026-11-04-poly-receiver-times-and-mul.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,548
PASS / DIFF 37 / BUILDFAIL 296 / REFUSED 7,276**; (2) the reopened-builtin
DISPATCH model — a user method on a reopened builtin (`Int#abs = "int-abs"`)
currently overrides the stdlib method Crystal itself calls
(`self >> count.abs`), so it must be emitted under a helper name with the
program's own calls routed to it (`test_yield_receiver_builtin_reopened`; the
struct spelling of 627 is the first, insufficient piece); (3) the remaining
`yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the
rest — String/Hash `clear`, Hash `compact`/`to_a`/`entries`/`fetch_values`,
Array-only `concat`/`deconstruct`/`difference`/`intersection`/`to_ary`/`union`,
`flatten(n)`/`max(n)`/`min(n)`/`insert(n)` — is helper work); (4) the
boxed-container model (typed element surface; would also close the 633 dead
ends and `test_hash_reader_as_key`); (5) the RE-ITERABLE enumerator value
(`enumerator-values` family); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) a first-class `method(:m)` VALUE;
(8) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (9) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (10) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (11) the method-version family (11 DIFF
rows); (12) the BUILDFAIL frontier (296).

Status (iteration 634, 2026-11-04): **Time reads on a maybe-Time union receiver
(1 BUILDFAIL→PASS).** `b = [t, 1][0]` has the emitted type `Int64 | Time`; the
Time field arm requires a statically Time receiver, so `b.round`/`b.ctime`
were emitted raw and failed on the union. `cr_expr_may_time()` now recognises a
Time node, an index read of an array literal carrying a Time element, a
single-write local bound to either, and the RESULT of round/floor/ceil on one
(`cr_expr_is_time_result`, which keeps the `to_i` poly arm from rerouting a
plain union local). A may-Time arm routes round/floor/ceil to
`sp_time_round_any` (an `is_a?(Time)` branch into the existing
`sp_time_round`, else Ruby's NoMethodError) and ctime/asctime to
`sp_time_ctime_any`; the Time field arm accepts a Time-result receiver so
`.nsec`/`.to_i` on it use the existing translations. The target is
byte-identical to CRuby; manifest delta 3 programs (2 PASSes hold), target
**BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,547 / DIFF 37 (0
fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 297 / REFUSED 7,276**.
Recorded in `experiments/2026-11-04-maybe-time-union-reads.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,547
PASS / DIFF 37 / BUILDFAIL 297 / REFUSED 7,276**; (2) the reopened-builtin
DISPATCH model — a user method on a reopened builtin (`Int#abs = "int-abs"`)
currently overrides the stdlib method Crystal itself calls
(`self >> count.abs`), so it must be emitted under a helper name with the
program's own calls routed to it (`test_yield_receiver_builtin_reopened`; the
struct spelling of 627 is the first, insufficient piece); (3) the remaining
`yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the
rest — String/Hash `clear`, Hash `compact`/`to_a`/`entries`/`fetch_values`,
Array-only `concat`/`deconstruct`/`difference`/`intersection`/`to_ary`/`union`,
`flatten(n)`/`max(n)`/`min(n)`/`insert(n)` — is helper work); (4) the
boxed-container model (typed element surface; would also close the 633 dead
ends and `test_hash_reader_as_key`); (5) the RE-ITERABLE enumerator value
(`enumerator-values` family); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) a first-class `method(:m)` VALUE;
(8) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (9) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (10) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (11) the method-version family (11 DIFF
rows); (12) the BUILDFAIL frontier (297).

Status (iteration 633, 2026-11-04): **two measured dead ends around poly/union
receivers (no source change).** (A) `test_array_literal_minmax_splat`:
Crystal's `Array#max` on a union element type (`Int64 | SpValue`) has no
`<=>`; folding through `sp_cmp_any` fixed that error, but the program then
failed at the NEXT seam — `tracks.values.map { |bytes, _| bytes.length }`
binds `bytes` to the pair's union element (`String | Int64`) and the read is
emitted raw. The fold alone moved 5 programs with no status gain. (B)
`test_hash_one_class_values_bounds`: teaching `cr_node_is_spvalue` that an
index read of a `TY_POLY_ARRAY`/pinned carrier is an SpValue fixed
`@h.values()[0].n`, but the program then failed on
`sp_hash_fetch(h, "x").n`, a *helper-returned* SpValue the predicate cannot
see; the broad attempt changed 46 programs (25 PASS, 19 BUILDFAIL, one REFUSED
now emitting) with no PASS gain. Both were reverted; the tree is at HEAD and
the durable fix is the boxed-container model in the queue. Recorded in
`experiments/2026-11-04-minmax-union-and-boxed-element-dead-ends.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,546
PASS / DIFF 37 / BUILDFAIL 298 / REFUSED 7,276**; (2) the reopened-builtin
DISPATCH model — a user method on a reopened builtin (`Int#abs = "int-abs"`)
currently overrides the stdlib method Crystal itself calls
(`self >> count.abs`), so it must be emitted under a helper name with the
program's own calls routed to it (`test_yield_receiver_builtin_reopened`; the
struct spelling of 627 is the first, insufficient piece); (3) the remaining
`yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` (its Symbol `next` arm is impossible; the
rest — String/Hash `clear`, Hash `compact`/`to_a`/`entries`/`fetch_values`,
Array-only `concat`/`deconstruct`/`difference`/`intersection`/`to_ary`/`union`,
`flatten(n)`/`max(n)`/`min(n)`/`insert(n)` — is helper work); (4) the
boxed-container model (typed element surface; would also close the 633 dead
ends and `test_hash_reader_as_key`); (5) the RE-ITERABLE enumerator value
(`enumerator-values` family); (6) the remaining class-display row
`test_class_own_to_s_inspect_display`; (7) a first-class `method(:m)` VALUE;
(8) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`; (9) `test_hoisted_arg_keeps_nil` (nilable element
read + dynamic `+`); (10) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (11) the method-version family (11 DIFF
rows); (12) the BUILDFAIL frontier (298).

Status (iteration 632, 2026-11-04): **run `20261104-144734` adopted (1,546
PASS).** The driver's full run at the iteration-631 HEAD (`eab4dfe34`) confirms
**PASS 1,546 / DIFF 37 / EXITDIFF 2 / BUILDFAIL 298 / REFUSED 7,276** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,543 baselined, 0
regressions). Its three transitions are exactly iterations 629–631, all
BUILDFAIL→PASS (`test_yield_receiver_builtin_more_array_hash_shared`,
`test_frozen_nul_literal_cache`, `test_boxed_float_array_empty_sum`). The
baseline is re-baselined IN PLACE (three changed status rows, order and row
count unchanged); the DIFF inventory was already clean, so no row is removed
and it stays at **37 classified rows: 0 fixable, 31 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
No experiment note (no source change).

Next item, evidence-ordered: (1) the reopened-builtin DISPATCH model — a user
method on a reopened builtin (`Int#abs = "int-abs"`) currently overrides the
stdlib method Crystal itself calls (`self >> count.abs`), so it must be emitted
under a helper name with the program's own calls routed to it
(`test_yield_receiver_builtin_reopened`; the struct spelling of 627 is the
first, insufficient piece); (2) the remaining `yield_receiver_builtin_*`
worksheet row `array_hash_string_more_shared` — String/Hash `clear`, Hash
`compact`/`to_a`/`entries`/`fetch_values`, Array-only
`concat`/`deconstruct`/`difference`/`intersection`/`to_ary`/`union`, `next`
(the Symbol arm is impossible: Crystal cannot mint symbols), and
`flatten(n)`/`max(n)`/`min(n)`/`insert(n)`; (3) the RE-ITERABLE enumerator
value (`enumerator-values` family); (4) the remaining class-display row
`test_class_own_to_s_inspect_display` (the class-value surface, parked); (5) a
first-class `method(:m)` VALUE (`test_method_obj_bare_resolves_like_call`,
`test_combination_blockless_boxed_enumerator`); (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header` (caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614); (7)
`test_hoisted_arg_keeps_nil` (nilable element read + dynamic `+` raising
NoMethodError); (8) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (9) the method-version family (11 DIFF
rows); (10) the BUILDFAIL frontier (298, largest first-error cluster 3).

Status (iteration 631, 2026-11-04): **`sum` on a poly/union receiver starts at
Integer 0 (1 BUILDFAIL→PASS).** CRuby's `Enumerable#sum` starts its accumulator
at Integer 0 and only a Float element promotes it, so an EMPTY Float array
answers `0` (Integer) while Crystal's `Array#sum` answers `0.0`; a union
receiver (`box[0]` with Arrays and a scalar) has no single Crystal `sum` to
call at all, so `test_boxed_float_array_empty_sum` did not build. A poly/union
receiver's `sum` (zero or one argument) now routes through a gated
`sp_sum_any` (no seed: `x.empty? ? 0 : x.sum`; with a seed: `x.sum(seed)`; a
non-Array arm raises Ruby's NoMethodError). The target is byte-identical to
CRuby; manifest delta 13 programs, the targeted run keeps its 12 PASSes and
moves the target **BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`;
ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,546 / DIFF 37
(0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 298 / REFUSED 7,276**.
Recorded in `experiments/2026-11-04-poly-receiver-sum-integer-zero.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,546
PASS / DIFF 37 / BUILDFAIL 298 / REFUSED 7,276**; (2) the reopened-builtin
DISPATCH model — a user method on a reopened builtin (`Int#abs = "int-abs"`)
currently overrides the stdlib method Crystal itself calls
(`self >> count.abs`), so it must be emitted under a helper name with the
program's own calls routed to it (`test_yield_receiver_builtin_reopened`; the
struct spelling of 627 is the first, insufficient piece); (3) the remaining
`yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` — String/Hash `clear`, Hash
`compact`/`to_a`/`entries`/`fetch_values`, Array-only
`concat`/`deconstruct`/`difference`/`intersection`/`to_ary`/`union`, `next`
(the Symbol arm is impossible: Crystal cannot mint symbols at run time), and
`flatten(n)`/`max(n)`/`min(n)`/`insert(n)`; (4) the RE-ITERABLE enumerator
value (`enumerator-values` family); (5) the remaining class-display row
`test_class_own_to_s_inspect_display` (the class-value surface, parked); (6) a
first-class `method(:m)` VALUE (`test_method_obj_bare_resolves_like_call`,
`test_combination_blockless_boxed_enumerator`); (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header` (caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614); (8)
`test_hoisted_arg_keeps_nil` (nilable element read + dynamic `+` raising
NoMethodError); (9) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (10) the method-version family (11 DIFF
rows); (11) the BUILDFAIL frontier (298, largest first-error cluster 3).

Status (iteration 630, 2026-11-04): **SpStr prefix/suffix predicates and
`delete` (1 BUILDFAIL→PASS).** The backend's mutable Ruby String is `SpStr`,
whose curated read surface lacks `start_with?`/`end_with?` and `delete`. The
frozen-NUL program stores the result of `a + "pad\0"` into an array typed
`Array(SpStr)`, so `s.start_with?(...)` and `res[0].delete("\0")` failed to
build. A gated `class SpStr` reopen (emitted when a
`start_with?`/`end_with?` call is emitted) supplies
`starts_with?`/`start_with?`/`ends_with?`/`end_with?` (Ruby accepts several
candidates; Crystal's predicate takes one, so `any?` over them on `@io.to_s`)
and `delete(*others)` (chained deletes, answering a fresh String as Ruby does).
The target is byte-identical to CRuby; manifest delta 17 programs (every
`start_with?`/`end_with?` user gets the small reopen), the targeted run keeps
its 11 PASSes and 5 other BUILDFAILs and moves the target **BUILDFAIL→PASS**,
**0 regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,545 / DIFF 37 (0 fixable; 0 rows owed) /
EXITDIFF 2 / BUILDFAIL 299 / REFUSED 7,276**. Recorded in
`experiments/2026-11-04-spstr-prefix-delete.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,545
PASS / DIFF 37 / BUILDFAIL 299 / REFUSED 7,276**; (2) the reopened-builtin
DISPATCH model — a user method on a reopened builtin (`Int#abs = "int-abs"`)
currently overrides the stdlib method Crystal itself calls
(`self >> count.abs`), so it must be emitted under a helper name with the
program's own calls routed to it (`test_yield_receiver_builtin_reopened`; the
struct spelling of 627 is the first, insufficient piece); (3) the remaining
`yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` — String/Hash `clear`, Hash
`compact`/`to_a`/`entries`/`fetch_values`, Array-only
`concat`/`deconstruct`/`difference`/`intersection`/`to_ary`/`union`, succ's
`next` alias, `flatten(n)`/`max(n)`/`min(n)`/`insert(n)`; (4) the RE-ITERABLE
enumerator value (`enumerator-values` family); (5) the remaining class-display
row `test_class_own_to_s_inspect_display` (the class-value surface, parked);
(6) a first-class `method(:m)` VALUE (`test_method_obj_bare_resolves_like_call`,
`test_combination_blockless_boxed_enumerator`); (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header` (caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614); (8)
`test_hoisted_arg_keeps_nil` (nilable element read + dynamic `+` raising
NoMethodError); (9) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (10) the method-version family (11 DIFF
rows); (11) the BUILDFAIL frontier (299, largest first-error cluster 3).

Status (iteration 629, 2026-11-04): **poly-receiver
`first`/`shift`/`flatten`/`slice`/`assoc`/`rassoc` (1 BUILDFAIL→PASS).** A
method whose `yield` has a Hash site beside Array sites is emitted once and
monomorphized per call site; the worksheet's calls were emitted RAW on the poly
`yield`, so the Hash instantiation hit `Hash#flatten` (no such method) and the
Array instantiations hit `Array#slice(i)`/`assoc`/`rassoc` (none in Crystal).
A poly/unknown receiver's `first`/`shift`/`flatten`/`slice`/`assoc`/`rassoc`
now routes through gated `sp_*_any` helpers that dispatch on the concrete
Crystal kind and answer Ruby's shape (a Hash's `first`/`shift` as a `[k, v]`
pair Array, `Hash#flatten` as the flat pair list, `Array#slice(i)` as the index
read, `assoc`/`rassoc` as the pair search). A concrete receiver and a program's
own method keep their paths. The target is byte-identical to CRuby; manifest
delta 6 programs, the targeted run keeps its 2 PASSes and 3 other BUILDFAILs
and moves the target **BUILDFAIL→PASS**, **0 regressions**. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,544 / DIFF 37 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 300 /
REFUSED 7,276**. Recorded in
`experiments/2026-11-04-poly-receiver-pair-array-helpers.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,544
PASS / DIFF 37 / BUILDFAIL 300 / REFUSED 7,276**; (2) the reopened-builtin
DISPATCH model — a user method on a reopened builtin (`Int#abs = "int-abs"`)
currently overrides the stdlib method Crystal itself calls
(`self >> count.abs`), so it must be emitted under a helper name with the
program's own calls routed to it (`test_yield_receiver_builtin_reopened`; the
struct spelling of 627 is the first, insufficient piece); (3) the remaining
`yield_receiver_builtin_*` worksheet row
`array_hash_string_more_shared` — String/Hash `clear`, Hash
`compact`/`to_a`/`entries`/`fetch_values`, Array-only
`concat`/`difference`/`intersection`/`union`, succ's `next` alias,
`flatten(n)`/`max(n)`/`min(n)`/`insert(n)`; (4) the RE-ITERABLE enumerator
value (`enumerator-values` family); (5) the remaining class-display row
`test_class_own_to_s_inspect_display` (the class-value surface, parked); (6) a
first-class `method(:m)` VALUE (`test_method_obj_bare_resolves_like_call`,
`test_combination_blockless_boxed_enumerator`); (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header` (caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614); (8)
`test_hoisted_arg_keeps_nil` (nilable element read + dynamic `+` raising
NoMethodError); (9) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (10) the method-version family (11 DIFF
rows); (11) the BUILDFAIL frontier (300, largest first-error cluster 3).

Status (iteration 628, 2026-11-04): **run `20261104-135404` adopted (1,543
PASS).** The driver's full run at the iteration-627 HEAD (`77cff98d7`) confirms
**PASS 1,543 / DIFF 37 / EXITDIFF 2 / BUILDFAIL 301 / REFUSED 7,276** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,538 baselined, 0
regressions). Its five transitions are exactly iterations 624–627: the DIFF
`test_issue_2983` and the four BUILDFAIL→PASS
(`test_yield_receiver_builtin_dig`,
`test_yield_receiver_builtin_hash_pair_enumerable`,
`test_str_str_hash_nullable_bracket_assign`,
`test_symbol_reopen_string_names`). The baseline is re-baselined IN PLACE
(five changed status rows, order and row count unchanged) and the stale
`test_issue_2983` inventory row is removed, leaving **37 classified rows: 0
fixable, 31 structural, 6 environmental** with a clean inventory check. Gate
green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No experiment note (no
source change).

Next item, evidence-ordered: (1) the reopened-builtin DISPATCH model — a user
method on a reopened builtin (`Int#abs = "int-abs"`) currently overrides the
stdlib method Crystal itself calls (`self >> count.abs`), so it must be emitted
under a helper name with the program's own calls routed to it
(`test_yield_receiver_builtin_reopened`; the struct spelling of 627 is the
first, insufficient piece); (2) the `yield_receiver_builtin_*` worksheet family
(`more_array_hash_shared`, `array_hash_string_more_shared`) — Hash-site
`flatten`/`first`/`shift`, poly `slice`, Array `assoc`/`rassoc`; (3) the
RE-ITERABLE enumerator value (`enumerator-values` family); (4) the remaining
class-display row `test_class_own_to_s_inspect_display` (the class-value
surface, parked); (5) a first-class `method(:m)` VALUE
(`test_method_obj_bare_resolves_like_call`,
`test_combination_blockless_boxed_enumerator`); (6) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header` (caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614); (7)
`test_hoisted_arg_keeps_nil` (nilable element read + dynamic `+` raising
NoMethodError); (8) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (9) the method-version family (11 DIFF
rows); (10) the BUILDFAIL frontier (301, largest first-error cluster 3).

Status (iteration 627, 2026-11-04): **a reopened builtin struct is emitted as
`struct` (1 BUILDFAIL→PASS).** Crystal's `Symbol` and `Float64` are structs, so
a Ruby reopen (`class Symbol …`, `class Float …`) emitted as `class <name>`
failed with "Symbol is not a class, it's a struct". The builtin-reopen header
already special-cased `Integer` → `struct Int`; it now also spells `Float` →
`struct Float64` and `Symbol` → `struct Symbol`.
`test_symbol_reopen_string_names` is byte-identical to CRuby (its reopen's own
`index`/`<`/`count`/`[]` answer and the untouched Symbol methods keep their
String-rewrite answers); manifest delta is 2 programs (the other is
`test_yield_receiver_builtin_reopened`, which still fails one step later — its
`Int#abs` reopen breaks Crystal's internal `abs` call), the targeted run gives
the target **BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,544 / DIFF 37 (0
fixable; 1 row owed) / EXITDIFF 2 / BUILDFAIL 300 / REFUSED 7,276**. Recorded
in `experiments/2026-11-04-reopened-builtin-struct.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,544
PASS / DIFF 37 / BUILDFAIL 300 / REFUSED 7,276**; at that adoption REMOVE the
`test_issue_2983` row; (2) the reopened-builtin DISPATCH model — a user method
on a reopened builtin (`Int#abs = "int-abs"`) currently overrides the stdlib
method Crystal itself calls (`self >> count.abs`), so it must be emitted under
a helper name with the program's own calls routed to it
(`test_yield_receiver_builtin_reopened`; the struct/struct spelling of 627 is
the first, insufficient piece); (3) the `yield_receiver_builtin_*` worksheet
family (`more_array_hash_shared`, `array_hash_string_more_shared`) — Hash-site
`flatten`/`first`/`shift`, poly `slice`, Array `assoc`/`rassoc`; (4) the
RE-ITERABLE enumerator value (`enumerator-values` family); (5) the remaining
class-display row `test_class_own_to_s_inspect_display` (the class-value
surface, parked); (6) a first-class `method(:m)` VALUE
(`test_method_obj_bare_resolves_like_call`,
`test_combination_blockless_boxed_enumerator`); (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header` (caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614); (8)
`test_hoisted_arg_keeps_nil` (nilable element read + dynamic `+` raising
NoMethodError); (9) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (10) the method-version family (11 DIFF
rows); (11) the BUILDFAIL frontier (300, largest first-error cluster 3).

Status (iteration 626, 2026-11-04): **a local bound from a nilable getter
asserts at a receiver read (1 BUILDFAIL→PASS).** `m = hh.h` binds a local to a
getter over a nilable ivar, so the emitted type is
`Hash(String, String) | Nil`. The next `m["a"]` is a nil-tolerant use (an
argument of `puts`), so the index arm emitted `m["a"]?` — but `Nil` has no
`[]?`, and the build failed ("undefined method '[]?' for Nil"). In Ruby a nil
RECEIVER is a NoMethodError; only the KEY MISS is the nil answer. The
first-binding rule that already marks pop/shift/read/wait_readable locals as
`nilable_locals` now also marks a local whose value
`cr_recv_nilable_getter`/`cr_recv_nilable_reader` recognises (a getter over a
nilable ivar), guarded by "some read is not nil-safe"; `cr_emit_recv` then
spells `(m).not_nil!["a"]?`. The target is byte-identical to CRuby; manifest
delta is exactly that program (HASH-only), **0 regressions**. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,543 / DIFF 37 (0 fixable; 1 row owed) / EXITDIFF 2 / BUILDFAIL 301 /
REFUSED 7,276**. Recorded in
`experiments/2026-11-04-getter-local-receiver-assert.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,543
PASS / DIFF 37 / BUILDFAIL 301 / REFUSED 7,276**; at that adoption REMOVE the
`test_issue_2983` row; (2) the reopened-builtin dispatch model — measured in 626:
`class Integer; def abs = "int-abs"` cannot be emitted as a `struct Int` reopen
because Crystal's stdlib calls `Int#abs` internally (`self >> count.abs`), so
the user method must go under a helper name with the program's own calls routed
to it (`test_yield_receiver_builtin_reopened`; `class Float` → `struct Float64`
is the first, insufficient piece); (3) the `yield_receiver_builtin_*` worksheet
family (`more_array_hash_shared`, `array_hash_string_more_shared`) — Hash-site
`flatten`/`first`/`shift`, poly `slice`, Array `assoc`/`rassoc`; (4) the
RE-ITERABLE enumerator value (`enumerator-values` family); (5) the remaining
class-display row `test_class_own_to_s_inspect_display` (the class-value
surface, parked); (6) a first-class `method(:m)` VALUE
(`test_method_obj_bare_resolves_like_call`,
`test_combination_blockless_boxed_enumerator`); (7) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header` (caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614); (8)
`test_hoisted_arg_keeps_nil` (nilable element read + dynamic `+` raising
NoMethodError); (9) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, alias copy in
`test_nil_narrowing_flag_window`); (10) the method-version family (11 DIFF
rows); (11) the BUILDFAIL frontier (301, largest first-error cluster 3).

Status (iteration 625, 2026-11-04): **`Hash#uniq` on a poly receiver answers
its pairs (1 BUILDFAIL→PASS).** A method whose `yield` has a Hash site beside an
Array site is emitted once and monomorphized per call site; the `uniq` arm
routes a poly receiver through `sp_uniq_eql`, which only accepted an Array, so
the Hash instantiation failed to build ("expected argument #1 to
'sp_uniq_eql' to be Array(T), not Hash(Symbol, Int64)"). Ruby's `Hash#uniq`
enumerates `[key, value]` pairs, so a gated Hash overload now materializes them
(`a.to_a.map { |pair| [pair[0], pair[1]] }`) and delegates to the Array helper
(keeping the eql? dedupe rule and the pair Arrays' Ruby shape).
`test_yield_receiver_builtin_hash_pair_enumerable` is byte-identical to CRuby;
manifest delta 6 programs, the targeted run keeps its 3 PASSes and the other
BUILDFAIL, target **BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`;
ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,542 / DIFF 37
(0 fixable; 1 row owed) / EXITDIFF 2 / BUILDFAIL 302 / REFUSED 7,276**.
Recorded in `experiments/2026-11-04-hash-uniq-pairs.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,542
PASS / DIFF 37 / BUILDFAIL 302 / REFUSED 7,276**; at that adoption REMOVE the
`test_issue_2983` row; (2) the RE-ITERABLE enumerator value is the whole
`enumerator-values` family (`test_enumerator_block_returns_self`,
`test_enum_reverse_each_answer`, `test_enumerator_each_entry_receiver`,
`test_enum_with_index_value`): each wants the `#<Enumerator: …>` value rather
than the materialized array (the parked design); (3) the remaining
class-display row `test_class_own_to_s_inspect_display` (a user-defined class
`self.to_s`/`self.inspect` must drive implicit puts/interpolation/inspect) —
the class-value surface, parked; (4) the BUILDFAIL family beside 624/625
(`test_hash_reader_as_key` still builds wrong after the `sp_uniq_eql` Hash
overload; the `yield_receiver_builtin_*` set has more literal-name gaps); (5) a
first-class `method(:m)` VALUE (`method(:m).call`, stored) —
`test_method_obj_bare_resolves_like_call` and
`test_combination_blockless_boxed_enumerator` are REFUSED with `method` as
their sole named blocker; (6) the SAME `__enum_` link for `value_leaves_logic`
/ `nested_while_shared_header`, which need the caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614: hand-patching each to
the widened shape makes both byte-identical; (7) `test_hoisted_arg_keeps_nil`
needs the nilable element read plus a dynamic `+` that raises Ruby's
NoMethodError; (8) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, plus the alias-copy wall in
`test_nil_narrowing_flag_window`); (9) the method-version family (11 DIFF
rows); (10) the BUILDFAIL frontier (302, largest first-error cluster 3).

Status (iteration 624, 2026-11-04): **`Array#dig` has Ruby's answers (3 PASS: 1
DIFF→PASS, 2 BUILDFAIL→PASS).** Ruby's `Array#dig` answers nil when a step is
missing or the value being dug into is nil, and raises TypeError when an
intermediate value has no `#dig` (`2.dig(3)`); a non-Integer Array index
raises the conversion TypeError. Crystal's `Array#dig` raises IndexError for
the nil/missing cases, so `test_issue_2983`'s `rescue => e; e.class` printed
`IndexError` and the nil-step lines aborted. An Array/poly receiver's `dig`
now routes through a gated `sp_dig` (one step: nil → nil, Array needs an Int,
Hash → `[]?`, else TypeError "X does not have #dig method"; the variadic form
returns nil on a nil step and recurses). A Hash receiver keeps its own path and
a program's own `dig` wins. Manifest delta 3 programs; the targeted run gives
the target **DIFF→PASS** and `test_yield_receiver_builtin_dig`,
`test_yield_receiver_builtin_hash_pair_enumerable` **BUILDFAIL→PASS**, **0
regressions**. Also measured and reverted this turn: a MatchData misdispatch
fix in `cr_expr_may_matchdata` (a user `Router.match` treated as
`Regexp#match`; fixed the run-time crash but left `test_poly_recv_hash_dup` at
a build error, no gain) and a Symbol case-mapping arm (Crystal cannot build a
Symbol from a runtime String). Gate green (`JOBS=12`; ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,541 / DIFF 37 (0 fixable; 1 row
owed) / EXITDIFF 2 / BUILDFAIL 303 / REFUSED 7,276**. Recorded in
`experiments/2026-11-04-array-dig-ruby-answers.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,541
PASS / DIFF 37 / BUILDFAIL 303 / REFUSED 7,276**; at that adoption REMOVE the
`test_issue_2983` row; (2) the RE-ITERABLE enumerator value is the whole
`enumerator-values` family (`test_enumerator_block_returns_self`,
`test_enum_reverse_each_answer`, `test_enumerator_each_entry_receiver`,
`test_enum_with_index_value`): each wants the `#<Enumerator: …>` value rather
than the materialized array (the parked design); (3) the remaining
class-display row `test_class_own_to_s_inspect_display` (a user-defined class
`self.to_s`/`self.inspect` must drive implicit puts/interpolation/inspect) —
the class-value surface, parked; (4) a first-class `method(:m)` VALUE
(`method(:m).call`, stored) — `test_method_obj_bare_resolves_like_call` and
`test_combination_blockless_boxed_enumerator` are REFUSED with `method` as
their sole named blocker; (5) the SAME `__enum_` link for `value_leaves_logic`
/ `nested_while_shared_header`, which need the caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614: hand-patching each to
the widened shape makes both byte-identical; (6) `test_hoisted_arg_keeps_nil`
needs the nilable element read plus a dynamic `+` that raises Ruby's
NoMethodError; (7) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, plus the alias-copy wall in
`test_nil_narrowing_flag_window`); (8) the method-version family (11 DIFF
rows); (9) the BUILDFAIL frontier (303, largest first-error cluster 3).

Status (iteration 623, 2026-11-04): **run `20261104-124609` adopted (1,538
PASS).** The driver's full run at the iteration-622 HEAD (`c1108ea0b`) confirms
**PASS 1,538 / DIFF 38 / EXITDIFF 2 / BUILDFAIL 305 / REFUSED 7,276** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,534 baselined, 0
regressions). Its four transitions are exactly iterations 619–622, all
DIFF→PASS (`test_safe_nav_blockless_enumerator`,
`test_parentheses_hash_fallback`, `test_str_index_cmp_multibyte`,
`test_root_constant_shadowed_by_module`). The baseline is re-baselined IN PLACE
(four changed status rows, order and row count unchanged) and the four stale
inventory rows are removed, leaving **38 classified rows: 0 fixable, 31
structural, 7 environmental** with a clean inventory check. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No experiment note (no source
change).

Next item, evidence-ordered: (1) the RE-ITERABLE enumerator value is the whole
`enumerator-values` family (`test_enumerator_block_returns_self`,
`test_enum_reverse_each_answer`, `test_enumerator_each_entry_receiver`,
`test_enum_with_index_value`): each wants the `#<Enumerator: …>` value rather
than the materialized array (the parked design); (2) the remaining
class-display row `test_class_own_to_s_inspect_display` (a user-defined class
`self.to_s`/`self.inspect` must drive implicit puts/interpolation/inspect) —
the class-value surface, parked; (3) a first-class `method(:m)` VALUE
(`method(:m).call`, stored) — `test_method_obj_bare_resolves_like_call` and
`test_combination_blockless_boxed_enumerator` are REFUSED with `method` as
their sole named blocker; (4) the SAME `__enum_` link for `value_leaves_logic`
/ `nested_while_shared_header`, which need the caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614: hand-patching each to
the widened shape makes both byte-identical; (5) `test_hoisted_arg_keeps_nil`
needs the nilable element read plus a dynamic `+` that raises Ruby's
NoMethodError; (6) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, plus the alias-copy wall in
`test_nil_narrowing_flag_window`); (7) the method-version family (11 DIFF
rows); (8) the BUILDFAIL frontier (305, largest first-error cluster 3).

Status (iteration 622, 2026-11-04): **a method-tail class value renders Ruby's
name (1 DIFF→PASS).** `test_root_constant_shadowed_by_module`'s whole diff was
two rendered class values: `::Hash.new.class` in a method tail printed
`Hash(SpValue, SpValue)` where Ruby prints `Hash`, and `def j = ::Integer`
returned the type `Int` where Ruby's caller prints `Integer`. The emitter
already spells a class constant as `SpClassName.new("Name")` inside array
elements/hash values and uses the name shim for `.class` in
`p`/`puts`/`name`/`to_s`; the missing link is the method TAIL (a returned value
is the caller's value). The `ConstantReadNode` `store_elem` rule now also
accepts a `DefNode` body tail, and a `.class` that is a method tail renders too
— gated to CONTAINER receivers, because a user object's `.class` tail is a
usable class value (callers may call `.new`; an ungated version exposed two
REFUSED programs as BUILDFAIL and changed `test_random_rand_argument`'s build
error). The target is byte-identical to CRuby; manifest delta is exactly that
program (HASH-only), **0 regressions**. Gate green (`JOBS=12`; ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,538 / DIFF 38 (0 fixable; 4 rows
owed) / EXITDIFF 2 / BUILDFAIL 305 / REFUSED 7,276**. Recorded in
`experiments/2026-11-04-method-tail-class-value.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,538
PASS / DIFF 38 / BUILDFAIL 305 / REFUSED 7,276**; at that adoption REMOVE the
four owed rows; (2) the RE-ITERABLE enumerator value is the whole
`enumerator-values` family (`test_enumerator_block_returns_self`,
`test_enum_reverse_each_answer`, `test_enumerator_each_entry_receiver`,
`test_enum_with_index_value`): each wants the `#<Enumerator: …>` value rather
than the materialized array (the parked design); (3) the remaining
class-display row `test_class_own_to_s_inspect_display` (a user-defined class
`self.to_s`/`self.inspect` must drive implicit puts/interpolation/inspect) —
the class-value surface, parked; (4) a first-class `method(:m)` VALUE
(`method(:m).call`, stored) — `test_method_obj_bare_resolves_like_call` and
`test_combination_blockless_boxed_enumerator` are REFUSED with `method` as
their sole named blocker; (5) the SAME `__enum_` link for `value_leaves_logic`
/ `nested_while_shared_header`, which need the caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614: hand-patching each to
the widened shape makes both byte-identical; (6) `test_hoisted_arg_keeps_nil`
needs the nilable element read plus a dynamic `+` that raises Ruby's
NoMethodError; (7) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, plus the alias-copy wall in
`test_nil_narrowing_flag_window`); (8) the method-version family (11 DIFF
rows); (9) the BUILDFAIL frontier (305, largest first-error cluster 3).

Status (iteration 621, 2026-11-04): **equality never asserts a nil operand (1
DIFF→PASS).** Ruby never raises on `nil == x` (false) or `nil != x` (true). The
equality arm already avoided `.not_nil!` on a LOCAL/ivar operand, but a nested
maybe-missing read (`s[i]`) is emitted by the `[]` arm, which picks `[]?` vs
`[]` from `g->nil_ok`; the equality arm never set it, so `"abc"[5] == "b"`
emitted `sp_str_at_exact(...).not_nil!` and raised NilAssertionError where CRuby
prints false (lines 1–13 already agreed; line 14 crashed). The `cmp_nil`
branches now emit their operands with `nil_ok = 1` (for `==`, `!=`, `===` and
the `<=> nil` test); ordering comparisons keep the asserting operand. The
target is byte-identical to CRuby; manifest delta is 10 programs, the targeted
10-program run keeps its 8 PASSes, moves the target **DIFF→PASS**, and leaves
`test_time_in_container` BUILDFAIL, **0 regressions**. Gate green (`JOBS=12`;
ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,537 / DIFF 39
(0 fixable; 3 rows owed) / EXITDIFF 2 / BUILDFAIL 305 / REFUSED 7,276**.
Recorded in `experiments/2026-11-04-equality-nil-operand.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,537
PASS / DIFF 39 / BUILDFAIL 305 / REFUSED 7,276**; at that adoption REMOVE the
three owed rows; (2) the RE-ITERABLE enumerator value is the whole
`enumerator-values` family (`test_enumerator_block_returns_self`,
`test_enum_reverse_each_answer`, `test_enumerator_each_entry_receiver`,
`test_enum_with_index_value`): each wants the `#<Enumerator: …>` value rather
than the materialized array (the parked design); (3) the class-value display
surface (`test_class_own_to_s_inspect_display`, `test_root_constant_shadowed_by_module`:
a builtin class constant in a VALUE position should be `SpClassName.new("Integer")`
rather than the type `Int`, and `x.class` in a method tail must render Ruby's
name) — the `store_elem` shim exists; the rest is the value-position gate;
(4) a first-class `method(:m)` VALUE (`method(:m).call`, stored) —
`test_method_obj_bare_resolves_like_call` and
`test_combination_blockless_boxed_enumerator` are REFUSED with `method` as
their sole named blocker; (5) the SAME `__enum_` link for `value_leaves_logic`
/ `nested_while_shared_header`, which need the caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614: hand-patching each to
the widened shape makes both byte-identical; (6) `test_hoisted_arg_keeps_nil`
needs the nilable element read plus a dynamic `+` that raises Ruby's
NoMethodError; (7) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, plus the alias-copy wall in
`test_nil_narrowing_flag_window`); (8) the method-version family (11 DIFF
rows); (9) the BUILDFAIL frontier (305, largest first-error cluster 3).

Status (iteration 620, 2026-11-04): **a POLY global is tested for Ruby
truthiness in `||` (1 DIFF→PASS).** `$c = nil; h = $c || (puts :fb; {})` must
evaluate the fallback because Ruby's nil is falsy, but a POLY global's
`SpGlob` slot is a boxed `SpValue` and a boxed nil is a TRUTHY object in
Crystal — the emitted `SpGlob.c || …` answered the boxed nil, and the next
`h[:k] = 1` reached `[]=` on an SpValue (`undefined method '[]='`).
`cr_or_needs_truthy` only asked `cr_node_is_spvalue`, which covers boxed
locals/ivars but not a POLY global; it now also answers true for
`cr_recv_boxed_global`, so the `||` emits the runtime's
`sp_or(SpGlob.c) do … end`. The target is byte-identical to CRuby; manifest
delta is exactly that program (HASH-only), the one-program corpus run is PASS,
**0 regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,536 / DIFF 40 (0 fixable; 2 rows owed) /
EXITDIFF 2 / BUILDFAIL 305 / REFUSED 7,276**. Recorded in
`experiments/2026-11-04-poly-global-or-truthiness.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,536
PASS / DIFF 40 / BUILDFAIL 305 / REFUSED 7,276**; at that adoption REMOVE the
`test_safe_nav_blockless_enumerator` and `test_parentheses_hash_fallback` rows;
(2) the RE-ITERABLE enumerator value is the whole `enumerator-values` family
(`test_enumerator_block_returns_self`, `test_enum_reverse_each_answer`,
`test_enumerator_each_entry_receiver`, `test_enum_with_index_value`): each
wants the `#<Enumerator: …>` value rather than the materialized array (the
parked design); (3) a first-class `method(:m)` VALUE (`method(:m).call`,
stored) — `test_method_obj_bare_resolves_like_call` and
`test_combination_blockless_boxed_enumerator` are REFUSED with `method` as
their sole named blocker; (4) the SAME `__enum_` link for `value_leaves_logic`
/ `nested_while_shared_header`, which need the caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614: hand-patching each to
the widened shape makes both byte-identical; (5) `test_hoisted_arg_keeps_nil`
needs the nilable element read plus a dynamic `+` that raises Ruby's
NoMethodError; (6) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, plus the alias-copy wall in
`test_nil_narrowing_flag_window`: `sp_nilable` copies where Ruby aliases);
(7) the method-version family (11 DIFF rows); (8) the BUILDFAIL frontier (305,
largest first-error cluster 3).

Status (iteration 619, 2026-11-04): **a safe-navigated blockless filter is an
Enumerator over its receiver (1 DIFF→PASS).** Ruby's blockless
`select`/`reject`/`find_all`/`filter_map` answers an Enumerator over the
receiver's OWN elements, while Crystal's `Hash#select()` with no block answers
an EMPTY Hash (probed) and its Array form wants a block — the loop's hash
branch printed `Hash` / `0`. Two pieces: `x.class` on a nilable receiver now
emits its receiver with `nil_ok = 1` (Ruby's `nil.class` is NilClass), and a
blockless filter in the safe-nav arm routes through a gated `sp_enum_self` that
wraps the receiver's own elements in the runtime's `Enumerator` class
(`Array(T)` as-is; `Hash(K,V)` as `[k, v]` pair Arrays). The target is
byte-identical to CRuby; manifest delta is 7 programs, the targeted 7-program
run keeps the three PASSes and three BUILDFAILs and moves the target
DIFF→PASS, **0 regressions**. Gate green (`JOBS=12`; ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,535 / DIFF 41 (0 fixable; 1 row
owed) / EXITDIFF 2 / BUILDFAIL 305 / REFUSED 7,276**. Recorded in
`experiments/2026-11-04-safe-nav-blockless-filter-enumerator.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,535
PASS / DIFF 41 / BUILDFAIL 305 / REFUSED 7,276**; at that adoption REMOVE the
`test_safe_nav_blockless_enumerator` row; (2) the RE-ITERABLE enumerator value
is now the whole `enumerator-values` family (`test_enumerator_block_returns_self`,
`test_enum_reverse_each_answer`, `test_enumerator_each_entry_receiver`,
`test_enum_with_index_value`): each wants the `#<Enumerator: …>` value rather
than the materialized array (the parked design); (3) a first-class
`method(:m)` VALUE (`method(:m).call`, stored) —
`test_method_obj_bare_resolves_like_call` and
`test_combination_blockless_boxed_enumerator` are REFUSED with `method` as
their sole named blocker; (4) the SAME `__enum_` link for `value_leaves_logic`
/ `nested_while_shared_header`, which need the caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614: hand-patching each to
the widened shape makes both byte-identical; (5) `test_hoisted_arg_keeps_nil`
needs the nilable element read plus a dynamic `+` that raises Ruby's
NoMethodError; (6) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, plus the alias-copy wall in
`test_nil_narrowing_flag_window`: `sp_nilable` copies where Ruby aliases);
(7) the method-version family (11 DIFF rows); (8) the BUILDFAIL frontier (305,
largest first-error cluster 3).

Status (iteration 618, 2026-11-04): **run `20261104-114614` adopted (1,534
PASS).** The driver's full run at the iteration-617 HEAD (`df784f97c`) confirms
**PASS 1,534 / DIFF 42 / EXITDIFF 2 / BUILDFAIL 305 / REFUSED 7,276** over
9,159 programs, and `crystal_corpus_gate.sh` reports PASS (1,528 baselined, 0
regressions). Its six transitions are exactly iterations 614–617: four
DIFF→PASS (`test_string_index_multibyte_offsets`,
`test_times_chain_boxed_receiver`, `test_cmethod_yield_method_object_block`,
`test_safe_nav_arg_iterators`) and the two incidental BUILDFAIL→PASS from 615
(`test_each_cons_with_index_map_no_double_gets`,
`test_struct_member_size_reader`). The baseline is re-baselined IN PLACE (six
changed status rows, order and row count unchanged) and the four stale
inventory rows are removed, leaving **42 classified rows: 0 fixable, 34
structural, 8 environmental** with a clean inventory check. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No experiment note (no source
change).

Next item, evidence-ordered: (1) `test_safe_nav_blockless_enumerator` (the
no-block twin of 617; it crashes at run time and is the last DIFF in the
`blockless-enumerator-value` family), then the RE-ITERABLE enumerator value
(`test_enumerator_block_returns_self`, `test_enum_reverse_each_answer`,
`test_enumerator_each_entry_receiver` — an `#<Enumerator: …>` representation,
the parked design); (2) a first-class `method(:m)` VALUE
(`method(:m).call`, stored) — `test_method_obj_bare_resolves_like_call` and
`test_combination_blockless_boxed_enumerator` are REFUSED with `method` as
their sole named blocker; (3) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`, which need the caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614: hand-patching each to
the widened shape makes both byte-identical; (4) `test_hoisted_arg_keeps_nil`
needs the nilable element read plus a dynamic `+` that raises Ruby's
NoMethodError; (5) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, plus the alias-copy wall in
`test_nil_narrowing_flag_window`: `sp_nilable` copies where Ruby aliases);
(6) the method-version family (11 DIFF rows); (7) the BUILDFAIL frontier (305,
largest first-error cluster 3).

Status (iteration 617, 2026-11-04): **a safe-navigated self-returning iterator
answers its receiver (1 DIFF→PASS).** Ruby's `each_slice`/`each_cons`/`each`/…
answer their RECEIVER when given a block, while the safe-navigation arm emitted
`recv.try { |t| t.each_slice(2) { } }` and Crystal's Array/Hash block form
answers Nil — the four non-nil lines of `test_safe_nav_arg_iterators` printed
nil. The arm now wraps the call in `tap`
(`recv.try { |t| t.tap { |r| r.each_slice(2){ } } }`), skipped when the block
subtree can `break` (Ruby's answer is then the break value). The break test is
the depth-limited `cr_node_has_kind`: the unbounded `cr_subtree_has_kind`
SEGFAULTED on this safe-nav subtree (a cycle in the node refs), and the cap
handles it. Manifest delta is exactly the target (1 program, HASH-only); the
one-program corpus run is PASS, byte-identical to CRuby, **0 regressions**. Gate
green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,534 / DIFF 42 (0 fixable; 4 rows owed) / EXITDIFF 2 / BUILDFAIL 305 /
REFUSED 7,276**. Recorded in
`experiments/2026-11-04-safe-nav-self-return-receiver.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,534
PASS / DIFF 42 / BUILDFAIL 305 / REFUSED 7,276**; at that adoption REMOVE the
four owed rows; (2) the other blockless-enumerator rows —
`test_safe_nav_blockless_enumerator` (the no-block twin, run-time Nil) is the
same family's remaining member, and `test_enumerator_block_returns_self` /
`test_enum_reverse_each_answer` need the RE-ITERABLE enumerator value (an
`#<Enumerator: …>` representation), which is the parked design; (3) a
first-class `method(:m)` VALUE (`method(:m).call`, stored) is still refused —
`test_method_obj_bare_resolves_like_call` and
`test_combination_blockless_boxed_enumerator` are REFUSED with `method` as
their sole named blocker; (4) the SAME `__enum_` link for `value_leaves_logic`
/ `nested_while_shared_header`, which need the caller-side
`Array(SpValue)`/`Array(T?)` widening — measured in 614: hand-patching each to
the widened shape makes both byte-identical; (5) `test_hoisted_arg_keeps_nil`
needs the nilable element read plus a dynamic `+` that raises Ruby's
NoMethodError; (6) the local gap model's typed-read wall
(`test_loop_bounded_index_read`, plus the alias-copy wall in
`test_nil_narrowing_flag_window`: `sp_nilable` copies where Ruby aliases);
(7) the method-version family (11 DIFF rows); (8) the BUILDFAIL frontier (305,
largest first-error cluster 3).

Status (iteration 616, 2026-11-04): **`&method(:name)` is a real block (1
DIFF→PASS).** A call taking `&method(:show)` handed the emitter a
BlockArgumentNode that `cr_emit_block` read as a parameterless, bodyless block
and emitted as an EMPTY block, so the method was never invoked
(`run("one", &method(:show))` became `run("one") do\nend`).
`cr_method_block_arg_target()` recognises `&method(:name)` /
`&self.method(:name)` with a Symbol argument, and `cr_emit_block` emits a real
block whose arity is the callee's `yield` arity (a user method's scope, or
`ty_block_yield`'s single-value form for a builtin) and whose body calls the
named method. A bare call inside a class method prefers the class-method twin of
the name for that arity (measured: the scope table returned `K#run` beside
`K.run`, which gave arity 0). Manifest delta is exactly the target (1 program,
HASH-only); the one-program corpus run is PASS and byte-identical to CRuby, **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,533 / DIFF 43 (0 fixable; 3 rows owed) / EXITDIFF 2 /
BUILDFAIL 305 / REFUSED 7,276**. Recorded in
`experiments/2026-11-04-method-object-block-argument.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,533
PASS / DIFF 43 / BUILDFAIL 305 / REFUSED 7,276**; at that adoption REMOVE the
three owed rows; (2) a `method(:m)` used as a VALUE (`method(:m).call`, stored
in a local) is still refused — `test_method_obj_bare_resolves_like_call` and
`test_combination_blockless_boxed_enumerator` are REFUSED with `method` as their
sole named blocker, so a first-class Method value (a callable carrying its
receiver and scope) is the next rung of this family; (3) the SAME `__enum_`
link for `value_leaves_logic` / `nested_while_shared_header`, which need a
per-call-site `Array(SpValue)`/`Array(T?)` conversion for a PARAMETER receiver
(caller widening) — measured in 614: hand-patching each to the widened shape
makes both byte-identical; (4) `test_hoisted_arg_keeps_nil` needs the nilable
element read plus a dynamic `+` that raises Ruby's NoMethodError; (5) the local
gap model's typed-read wall (`test_loop_bounded_index_read`); (6) the
RE-ITERABLE enumerator representation (the `enum_*`/`enumerator_*` rows and the
blockless `step` chain in `test_int_step_blockless_enumerator`); (7) the
method-version family (11 DIFF rows); (8) the BUILDFAIL frontier (305, largest
first-error cluster 3).

Status (iteration 615, 2026-11-04): **a blockless Integer-iterator `map` is
materialized (3 PASS: 1 DIFF→PASS, 2 BUILDFAIL→PASS).** Ruby's
`Enumerator#map`/`#collect` is EAGER while Crystal's `Iterator#map` is lazy and
answers a `MapIterator` that `p` renders as the iterator object; a blockless
`n.times` / `a.upto(b)` / `b.downto(a)` chain (and the same through
`.each`/`.with_index`) is exactly such a lazy source, which made
`test_times_chain_boxed_receiver` print `Iterator::MapIterator(...)` where CRuby
prints `[10, 8, 6, 4]` / `[0, 2, 4]`. `cr_chain_over_int_iter()` recognises the
chain (a concrete Integer receiver under the pairing links) and the
`map`/`collect` arm appends `.to_a`, beside the existing blockless `with_index`
materialization. Manifest delta is 4 programs, all HASH-only (no status flips);
the targeted 4-program run gives the target **DIFF→PASS**,
`test_each_cons_with_index_map_no_double_gets` and
`test_struct_member_size_reader` **BUILDFAIL→PASS**, and
`test_int_step_blockless_enumerator` stays BUILDFAIL (a `step` seam), **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,532 / DIFF 44 (0 fixable; 2 rows owed) / EXITDIFF 2 /
BUILDFAIL 305 / REFUSED 7,276**. Recorded in
`experiments/2026-11-04-blockless-int-iterator-map-eager.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,532
PASS / DIFF 44 / BUILDFAIL 305 / REFUSED 7,276**; at that adoption REMOVE the
`test_string_index_multibyte_offsets` and `test_times_chain_boxed_receiver`
rows; (2) the SAME `__enum_` link for `value_leaves_logic` /
`nested_while_shared_header`, which need a per-call-site
`Array(SpValue)`/`Array(T?)` conversion for a PARAMETER receiver (caller
widening) — measured in 614: hand-patching each to the widened shape makes both
byte-identical; (3) `test_hoisted_arg_keeps_nil` needs the nilable element read
plus a dynamic `+` that raises Ruby's NoMethodError; (4) the local gap model's
typed-read wall (`test_loop_bounded_index_read`: the `v` name is reused across
bindings, so the per-name tally cannot widen one binding; measured, two
pieces); (5) the other blockless-enumerator rows (`enum_reverse_each_answer`,
`enumerator_each_entry_receiver`, `enumerator_block_returns_self`,
`test_int_step_blockless_enumerator` — the `step` chain is the next lazy
source); (6) the RE-ITERABLE enumerator representation; (7) the method-version
family (11 DIFF rows); (8) the BUILDFAIL frontier (305, largest first-error
cluster 3).

Status (iteration 614, 2026-11-04): **`String#[Integer]` answers nil at
`index == length` (1 DIFF→PASS).** Ruby's one-character String read is nil at
exactly `i == s.length` (and past it), while the emitter spelled it as Crystal's
two-argument slice `s[i, 1]?`, which answers the EMPTY STRING there: the whole
`test_string_index_multibyte_offsets` diff was nine occurrences of `""` where
CRuby writes `nil` (all other positions, slices, negative indices, NULs and
multibyte characters already agreed). A gated `sp_str_at_exact(s, i)` keeps the
String answer and returns nil first when `i == s.size`; the emitter routes a
single-index String read through it and appends the helper only then. Manifest
delta is 18 programs, all HASH-only (no status flips); the targeted 18-program
corpus subset gives 15 PASS / 1 DIFF / 2 BUILDFAIL against 14 / 2 / 2 — the
target **DIFF→PASS**, `test_str_index_cmp_multibyte` stays DIFF, **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,529 / DIFF 45 (0 fixable; 1 row owed) / EXITDIFF 2 /
BUILDFAIL 307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-04-string-index-one-past-end.md`.

Next item, evidence-ordered: (1) the driver's next run should confirm **1,529
PASS / DIFF 45 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_string_index_multibyte_offsets` row; (2) the SAME `__enum_` link for
`value_leaves_logic` / `nested_while_shared_header`, which need a per-call-site
`Array(SpValue)`/`Array(T?)` conversion for a PARAMETER receiver (caller
widening) — measured this session: hand-patching each to the widened shape makes
both byte-identical, so the model is known and the work is the caller widening;
(3) `test_hoisted_arg_keeps_nil` needs the nilable element read plus a dynamic
`+` that raises Ruby's NoMethodError; (4) the local gap model's typed-read wall
(`test_loop_bounded_index_read`: the `v` name is reused across bindings, so the
per-name tally cannot widen one binding; measured, two pieces); (5) the
RE-ITERABLE enumerator representation; (6) the method-version family (11 DIFF
rows); (7) the BUILDFAIL frontier (307, largest first-error cluster 3).

Status (iteration 613, 2026-11-04): **run `20261104-005506` adopted (1,528
PASS).** The delta run reran the 15-program manifest delta at the iteration-612
HEAD (`1cfc28acb`) and confirms **PASS 1,528 / DIFF 46 / EXITDIFF 2 / BUILDFAIL
307 / REFUSED 7,276** over 9,159 programs. Its three transitions are exactly the
owed rows: `test_regexp_pike_capture_and_bol` (609), `test_regexp_split_compat`
(610) and `test_hash_nil_key_local_copy` (612), all DIFF→PASS.
`crystal_corpus_gate.sh` reports PASS (1,525 baselined, 0 regressions); the
baseline is re-baselined IN PLACE (three changed status rows, order and row count
unchanged) and the three stale inventory rows are removed, leaving **46
classified rows: 0 fixable, 38 structural, 8 environmental** with a clean
inventory check. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No
experiment note (no source change).

Next item, evidence-ordered: (1) the SAME `__enum_` link should serve
`value_leaves_logic` and `nested_while_shared_header`, which additionally need a
per-call-site `Array(SpValue)`/`Array(T?)` conversion for a PARAMETER receiver
(the caller widening); (2) the local gap model's typed-read wall
(`test_loop_bounded_index_read`); (3) a dynamic `+` raising `NoMethodError` for
nil (`test_hoisted_arg_keeps_nil`); (4) the RE-ITERABLE enumerator
representation; (5) the method-version family (11 DIFF rows); (6) the BUILDFAIL
frontier (307).

Status (iteration 612, 2026-11-03): **the `__enum_` call carries the receiver as
argument 0, which is the element-iterator link (1 DIFF→PASS).** 600–611's
node-table walks failed because `recv` belongs to the enumerator TEMPLATE; the
link is the REWRITTEN call instead: `[DBG enum 2133
name=__enum_each_with_index__0 a0=2134 k=6]` shows
`desugar_builtin_enum_calls` moving the receiver to ARGUMENT 0 (an `ArrayNode`)
with the block ON the call. `cr_mark_iterator_element_reads()` (a post-pass over
the nil-use tally) now finds those calls: when argument 0 (directly or through the
`[]` element read) is an array literal and the block's first parameter is
all-nil-safe (599's widened-hash-key rule), each element READ is marked nil-safe —
so `b` in `[3, b]` may be nil and the literal becomes `Array(Int64?)`. No analyzer
change was needed. `test_hash_nil_key_local_copy` is byte-identical to CRuby;
manifest delta exactly that program (one-program subset, PASS), **0 regressions**.
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,528 / DIFF 46 (0 fixable; 2 rows owed) / EXITDIFF 2 / BUILDFAIL 307 /
REFUSED 7,276**. Recorded in
`experiments/2026-11-03-enum-call-carries-receiver.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,528
PASS / DIFF 46 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_regexp_split_compat` and `test_hash_nil_key_local_copy` rows; (2) the SAME
`__enum_` link should serve `value_leaves_logic` and
`nested_while_shared_header`, which additionally need a per-call-site
`Array(SpValue)`/`Array(T?)` conversion for a PARAMETER receiver (the caller
widening); (3) the local gap model's typed-read wall (`test_loop_bounded_index_read`);
(4) a dynamic `+` raising `NoMethodError` for nil; (5) the RE-ITERABLE enumerator
representation; (6) the method-version family (11 DIFF rows).

Status (iteration 611, 2026-11-03): **the `recv` block call belongs to the
`builtins/enumerator.rb` TEMPLATE (measured, no source change).** The last two
iterations walked the node table (literal -> its `[]` caller -> a `recv` local ->
the block-bearing `each`) looking for the block that binds an array-literal
element; today's probe shows `recv`/`acc` are the parameters of the builtin
enumerator helpers (`builtins/enumerator.rb`: `def __enumw_map(recv); recv.each {
|x| acc << yield(x) }`), spliced into every program that uses them. The
block-bearing `each` is therefore the TEMPLATE's body, not the user's call (whose
node names no block — 600's `blk=-1`), so every node-table route was walking the
wrong call. The element-iterator binding exists only in the ANALYZER, which
rewrote the call: it must be recorded there (`desugar_builtin_enum_calls` /
`desugar_enum_walk_calls`) and exposed as a node flag; no emitter walk can
substitute. No source change; tree at HEAD. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,527 / DIFF 47 (0
fixable; 1 row owed) / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-recv-is-enumerator-template.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,527
PASS / DIFF 47 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_regexp_split_compat` row; (2) the ANALYZER flag for the element-iterator
binding (now proven the only route) plus a per-call-site
`Array(SpValue)`/`Array(T?)` conversion — the single piece behind
`value_leaves_logic`, `nested_while_shared_header` and
`hash_nil_key_local_copy`; (3) the local gap model's typed-read wall
(`test_loop_bounded_index_read`: the array grows but every read is Int); (4) a
dynamic `+` raising `NoMethodError` for nil; (5) the RE-ITERABLE enumerator
representation; (6) the method-version family (11 DIFF rows).

Status (iteration 610, 2026-11-03): **`String#split` on a REGEXP separator gets
CRuby's field rules (1 DIFF→PASS).** Seven of the row's sixteen lines differed:
Crystal's `split(re, 0)`/`split(re, -1)` do not split at all, while `split(re)`
splits and KEEPS the trailing empty, and Ruby's default (0) strips trailing empty
fields, a negative limit keeps them, an empty subject answers [], and `//` splits
into characters (plus a trailing empty under a negative limit). A gated
`sp_regex_split(s, re, limit = nil)` mirrors CRuby (positive limit: Crystal's own
call, which agrees; negative: no-limit split plus `""` for a zero-width pattern;
default: no-limit then pop trailing empties), and the emitter routes a
`String#split` with a REGEX separator and an Integer-or-absent limit through it.
Manifest delta 6 programs, all re-run: 5 keep their verdicts (4 PASS, 1 DIFF), the
target **DIFF→PASS**, **0 regressions**. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,527 / DIFF 47 (0 fixable; 1 row
owed) / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-regex-split-fields.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,527
PASS / DIFF 47 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_regexp_split_compat` row; (2) the analyzer element-iterator binding plus a
per-call-site conversion (the three block-parameter rungs); (3) a dynamic `+`
raising `NoMethodError` for nil; (4) the RE-ITERABLE enumerator representation;
(5) the method-version family (11 DIFF rows); (6) the `Array(SpValue)` parameter
annotation plus source widening.

Status (iteration 609, 2026-11-03): **an anchored regex literal takes PCRE2's
`m` (1 DIFF→PASS).** Ruby's `^`/`$` are ALWAYS line anchors (`\A`/`\z` are the
absolute ones) while PCRE2's are the string ends unless MULTILINE is on, so
`"a\nb\n".scan(/^/)` found 1 where CRuby finds 2 and `"a\nb".scan(/^./)` found
["a"] where CRuby finds ["a","b"]. `cr_regex_has_line_anchor()` scans a literal
pattern (skipping escapes and character classes) for `^`/`$`, and the literal
emission appends `m` when it finds one (Ruby's /m bit was already mapped). A
literal without anchors keeps its exact spelling, so the blast radius is only
programs whose literals use anchors; Ruby's /m is DOTALL and Crystal has no `s`
flag (probed), so that mapping is unchanged. Manifest delta 8 programs, all
re-run: 7 keep their PASS, the target **DIFF→PASS**, **0 regressions**. Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,526 / DIFF 48 (0 fixable; 1 row owed) / EXITDIFF 2 / BUILDFAIL 307 / REFUSED
7,276**. Recorded in `experiments/2026-11-03-ruby-line-anchor-m.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,526
PASS / DIFF 48 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_regexp_pike_capture_and_bol` row; (2) the remaining regexp rows
(`test_regexp_split_compat`: a `split` on an empty-matching pattern) are dialect
work in the split helper, not anchors; (3) the analyzer element-iterator binding
plus a per-call-site conversion (the three block-parameter rungs); (4) a dynamic
`+` raising `NoMethodError` for nil; (5) the RE-ITERABLE enumerator
representation; (6) the method-version family (11 DIFF rows).

Status (iteration 608, 2026-11-04): **run `20261104-001804` adopted (1,525
PASS).** The driver's full run at the iteration-606 HEAD (`dad83ccbd`) reports
**PASS 1,525 / DIFF 49 / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276** over 9,159
programs and `crystal_corpus_gate.sh` reports **PASS (1,525 baselined after the
in-place re-baseline, 0 regressions)**. Its single transition is exactly the owed
row: `test_or_default_never_nil` (606), DIFF→PASS. The baseline is re-baselined IN
PLACE (one changed status row, order and row count unchanged) and the stale
inventory row is removed, leaving **49 classified rows: 0 fixable, 40 structural,
9 environmental** with a clean inventory check. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). No experiment note (no source change).

Next item, evidence-ordered: (1) ONE analyzer piece serves the three
block-parameter rungs (measured as the same caller-widening wall in 607): an
element-iterator binding flag plus a per-call-site `Array(SpValue)`/`Array(T?)`
conversion (`value_leaves_logic`, `nested_while_shared_header`,
`hash_nil_key_local_copy`); (2) a dynamic `+` raising `NoMethodError` for nil
(`test_hoisted_arg_keeps_nil`); (3) the RE-ITERABLE enumerator representation
(`test_enum_with_index_value`); (4) the method-version family (11 DIFF rows); (5)
the `Array(SpValue)` parameter annotation plus source widening; (6) the BUILDFAIL
frontier (307).

Status (iteration 607, 2026-11-03): **the local gap model meets the parameter
wall, and a nil-test read rule is corpus-dead (measured, no source change).**
`test_nested_while_shared_header`'s growth store lives in `def grow(a, n)` — `a`
is a PARAMETER, so `Array(T?)` needs every call site widened (the caller-widening
wall `value_leaves_logic` hits), which the local gap scan cannot decide alone.
And the local gap shape `test_user_eq_on_nil_slot` (`a[2] = ...` then
`a[1] == nil`) is driven by nil TESTS: adding a `cr_gap_read_ok` arm for
`a[i] == nil` / `!= nil` / `.nil?` / `.equal?(nil)` / `.eql?(nil)` (at the read
and one level up through its `[]` call) compiles and regenerates ZERO changed
programs — the rule never alters an emission, so it is churn and was reverted.
Both canaries stayed green (`or_default_never_nil` byte-identical,
`test_user_eq_on_nil_slot` PASS). Reverted; tree at HEAD. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,525
/ DIFF 49 (0 fixable; 1 row owed) / EXITDIFF 2 / BUILDFAIL 307 / REFUSED
7,276**. Recorded in `experiments/2026-11-03-gap-local-param-wall.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,525
PASS / DIFF 49 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_or_default_never_nil` row; (2) ONE analyzer piece serves the three
block-parameter rungs: the element-iterator binding flag plus a per-call-site
`Array(SpValue)`/`Array(T?)` conversion (`value_leaves_logic`,
`nested_while_shared_header`, `hash_nil_key_local_copy` — all measured as the same
caller-widening wall); (3) a dynamic `+` raising `NoMethodError` for nil
(`test_hoisted_arg_keeps_nil`); (4) the RE-ITERABLE enumerator representation;
(5) the method-version family (11 DIFF rows); (6) the BUILDFAIL frontier (307).

Status (iteration 606, 2026-11-03): **the gap-ivar path learns `[x] * n` and an
element-read arm; the `||` right operand is nil-safe (1 DIFF→PASS).** Two pieces,
both proved by 605's hand-patch. (A) A post-pass (`cr_mark_or_right_reads`) marks
the RIGHT operand of a `||` nil-safe when the whole expression is the value of a
local whose reads are all nil-safe (`d = [3][ARGV.size]? || a` with `p d`), which
makes `a : Int64?`. (B) The nil-gap ivar model now reaches `@ram = [0] * 4`:
`cr_scan_gap_ivars` accepts a one-element literal repeated by a literal count (the
count is the length; the member list is tracked separately so the SpStr test does
not walk past it), `cr_emit_gap_literal` emits `Array(T?).new(n) { x }`, and
`cr_gap_read_ok` gained an arm for an ELEMENT read of an ivar whose `[]` call is
consumed nil-tolerantly one level up. That arm is gated to IVAR reads: applied to
locals too it turned the baselined PASS `test_user_eq_on_nil_slot` into a named
refusal (measured). `test_or_default_never_nil` is byte-identical to CRuby;
`test_user_eq_on_nil_slot` is PASS again; manifest delta exactly the target.
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,525 / DIFF 49 (0 fixable; 1 row owed) / EXITDIFF 2 / BUILDFAIL 307 /
REFUSED 7,276**. Recorded in
`experiments/2026-11-03-gap-ivar-repeated-literal.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,525
PASS / DIFF 49 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_or_default_never_nil` row; (2) the same gap-ivar model for LOCALS would
close `test_nested_while_shared_header` (`a[a.size + j] = ...`) and
`test_nil_narrowing_flag_window` — the local element-read arm needs the local gap
scan to know WHICH reads are nil-tolerant (605's refusal shows the blanket arm is
too strong); (3) the ANALYZER element-iterator flag (602); (4) a dynamic `+`
raising `NoMethodError` for nil; (5) the RE-ITERABLE enumerator representation;
(6) the method-version family (11 DIFF rows).

Status (iteration 605, 2026-11-04): **`or_default_never_nil` needs exactly two
pieces, and the existing gap-ivar machinery does not reach either (measured, no
source change).** Hand-patching the EMITTED program with (1)
`a : Int64? = [1,2][ARGV.size+3]?` and (2) `@ram : Array(Int64?)` + `[0]*4` as
`Array(Int64?).new(4, 0)` + the store through an `sp_aset_pad` that grows with
nil makes it byte-identical to CRuby — nothing else is missing. The emitter's
nil-gap ivar model (`cr_scan_gap_ivars` -> `Array(T?)` declaration,
`cr_emit_gap_literal`, `sp_arr_gap_store`) does not fire for two measured
reasons: the initialize value `[0] * 4` is a CALL, not an `NK_ArrayNode` (an
attempt to accept the `[x] * n` shape there compiled but pinned nothing), and
`cr_gap_read_ok` has no arm for an ELEMENT read of the ivar (`@ram[i]`, whose
parent is the `[]` call) even when that call is consumed nil-tolerantly one level
up. Reverted; tree at HEAD. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts unchanged: **PASS 1,524 / DIFF 50 (0 fixable; 0 rows owed) /
EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-or-default-needs-gap-write.md`.

Next item, evidence-ordered: (1) finish the gap-ivar path for the measured shape:
accept the `[x] * n` initialize literal in `cr_scan_gap_ivars` (drafted), emit
`Array(T?).new(n) { x }` in `cr_emit_gap_literal` (drafted), and add a
`cr_gap_read_ok` arm for an element read whose `[]` call is consumed
nil-tolerantly; then `test_or_default_never_nil` should pass with the model the
emitter already has; (2) the ANALYZER element-iterator flag (602); (3) a dynamic
`+` raising `NoMethodError` for nil (`test_hoisted_arg_keeps_nil`); (4) the
RE-ITERABLE enumerator representation; (5) the `Array(SpValue)` parameter
annotation plus source widening; (6) the method-version family (11 DIFF rows).

Status (iteration 604, 2026-11-03): **the rest of the `Index out of bounds`
cluster is the nil-extension WRITE (measured, no source change).** Re-running the
remaining members and reading their sources puts them all on one model:
`test_or_default_never_nil` fails on `@ram[i % 8] = v` (a WRITE past the end of a
four-element array; Ruby pads with nil), `test_nested_while_shared_header` on
`a[a.size + j] = a[i] + j` (a growth write inside a loop),
`test_hoisted_arg_keeps_nil` on the callee's `a + b` having to raise
`NoMethodError` for a nil operand (needs a dynamic `+`), and
`test_hash_nil_key_local_copy` on the analyzer element-iterator flag (602). So the
remainder is the NIL-EXTENSION representation — an array a store can grow must
have `T?` elements and the store must grow-and-pad — not another tally gap; 592
measured that making the READ nilable alone regresses six programs. The cheapest
next experiment is `@ram : Array(Int64?)` for an ivar whose only write is a
literal and whose stores can exceed its length, with a `sp_aset_pad` store. No
source change; tree at HEAD. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts unchanged: **PASS 1,524 / DIFF 50 (0 fixable; 0 rows owed) /
EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-nil-cluster-remaining-is-writes.md`.

Next item, evidence-ordered: (1) the nil-extension WRITE model, starting with
`test_or_default_never_nil`'s `@ram` (declare `Array(Int64?)`, store through an
`sp_aset_pad` helper) and the ivar-array PASS subset; (2) the ANALYZER
element-iterator flag (602) for `test_hash_nil_key_local_copy` and
`value_leaves_logic`; (3) a dynamic `+` that raises `NoMethodError` for a nil
operand for `test_hoisted_arg_keeps_nil`; (4) the RE-ITERABLE enumerator
representation; (5) the `Array(SpValue)` parameter annotation plus source
widening; (6) the method-version family (11 DIFF rows).

Status (iteration 603, 2026-11-03): **run `20261103-234328` adopted (1,524
PASS).** The driver's full run at the iteration-599 HEAD (`aa640782e`) reports
**PASS 1,524 / DIFF 50 / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276** over 9,159
programs and `crystal_corpus_gate.sh` reports **PASS (1,524 baselined after the
in-place re-baseline, 0 regressions)**. Its single transition is exactly the owed
row: `test_hash_nil_key_program_last_print` (599), DIFF→PASS. The baseline is
re-baselined IN PLACE (one changed status row, order and row count unchanged) and
the stale inventory row is removed, leaving **50 classified rows: 0 fixable, 41
structural, 9 environmental** with a clean inventory check. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No experiment note (no source
change).

Next item, evidence-ordered: (1) the ANALYZER node flag for the element-iterator
binding (602 measured that the desugarer's synthetic `recv` local blocks every
node-table route) — it unblocks `test_hash_nil_key_local_copy` and the
`value_leaves_logic` block-parameter widening; (2) `test_or_default_never_nil`
needs a nil-extension WRITE plus a nil-safe `||` right operand; (3) the
`Array(SpValue)` parameter annotation plus the source widening together; (4) the
RE-ITERABLE enumerator representation (`test_enum_with_index_value`); (5) the
nil-extension model (index writes past the end); (6) the method-version family
(11 DIFF rows).

Status (iteration 602, 2026-11-03): **the lowered iterator's source is a
synthetic local `recv` whose write does not resolve (measured, no source change).**
One more hop from 601: `[DBG chain call=8 name=each r=9(LocalVariableReadNode)]` —
the block-bearing `each` takes a LOCAL READ named `recv` (the desugarer's
synthetic receiver slot). A post-pass tried the documented path from there
(`cr_local_single_write_value` -> the write's value -> its receiver -> the array
literal, directly or through the `[]` element read), with the block's first
parameter required all-nil-safe (599's widened-hash-key rule). It compiled and did
not fire: `b` stayed `Int64`. The synthetic write is not reachable through
`cr_local_single_write_value` at that point, so the chain cannot be rebuilt from
the node table by that route. Reverted; tree at HEAD. Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,524 / DIFF 50 (0
fixable; 1 row owed) / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-iterator-lowering-recv-local.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,524
PASS / DIFF 50 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_hash_nil_key_program_last_print` row; (2) the ANALYZER node flag for the
element-iterator binding is now the only route that does not depend on the
desugarer's synthetic `recv` local — it unblocks
`test_hash_nil_key_local_copy` and the `value_leaves_logic` block-parameter
widening; (3) `test_or_default_never_nil` needs a nil-extension WRITE plus a
nil-safe `||` right operand; (4) the `Array(SpValue)` parameter annotation plus
the source widening together; (5) the RE-ITERABLE enumerator representation; (6)
the method-version family (11 DIFF rows).

Status (iteration 601, 2026-11-03): **the iterator lowering hides the literal
(measured, no source change).** Listing every block-bearing CallNode with its
receiver showed `[DBG iter call=8 name=each recv=9 rk=CallNode rname=recv]` — the
analyzer's iterator lowering replaces `[...].each_with_index { |x, i| … }` with a
block-bearing `each` call whose receiver is a SYNTHETIC call named `recv`, while
the literal's parent is an `[]` call with no block. Neither the parent map nor the
block-bearing call's receiver reaches both ends of `literal -> [] -> recv -> each{}`
in one hop, so a post-pass keyed on the literal's parent never fires (600's
`blk=-1`). The durable fix is to record the element-iterator binding in the
ANALYZER's block lowering (where the original call, block and receiver are in
hand) and expose it as a node flag the emitter reads — the same place
`enum_self_result` comes from — which the `value_leaves_logic` block-parameter
widening needs too. Reverted; tree at HEAD. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,524 / DIFF 50 (0
fixable; 1 row owed) / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-iterator-lowering-hides-literal.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,524
PASS / DIFF 50 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_hash_nil_key_program_last_print` row; (2) an ANALYZER node flag for
"element-iterator binding" (`literal -> [] -> recv -> each{}`), which unblocks
`test_hash_nil_key_local_copy` AND the `value_leaves_logic` block-parameter
widening; (3) `test_or_default_never_nil` needs a nil-extension WRITE plus a
nil-safe `||` right operand; (4) the `Array(SpValue)` parameter annotation plus
the source widening together; (5) the RE-ITERABLE enumerator representation; (6)
the method-version family (11 DIFF rows).

Status (iteration 600, 2026-11-03): **the array-literal element flow needs the
call's block, which the original node does not name (measured, no source change).**
`test_hash_nil_key_local_copy`'s `b` is only read as an ELEMENT of `[3, b]`,
which an element iterator binds to `x` and uses as the key of a widened-hash
`[]=`. A post-pass found the literal (node 2122, parent CallNode 2121, receiver
== 2122) but `nt_ref(call, "block")` is **-1** for that call even though the
emitted program carries the block — the analyzer's block lowering gives the
emitted call a block the original call node does not name, so a pre-pass keyed on
the original call cannot see it. `b`'s tally before the attempt was one unsafe
read (`2136:s0`). Reverted; tree at HEAD. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,524 / DIFF 50 (0
fixable; 1 row owed) / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-array-literal-element-flow-measured.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,524
PASS / DIFF 50 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_hash_nil_key_program_last_print` row; (2) the array-literal element flow:
reach the iterator block through the SAME path the emission uses (the desugared
call, or the block scope's `Scope.block_node`), or record the binding during the
analyzer's block lowering; (3) `test_or_default_never_nil` needs a nil-extension
WRITE plus a nil-safe `||` right operand; (4) `test_value_leaves_logic` needs the
`Array(SpValue)` parameter annotation plus the source widening together; (5) the
RE-ITERABLE enumerator representation; (6) the method-version family (11 DIFF
rows).

Status (iteration 599, 2026-11-03): **a read used as a key of a widened hash is
nil-safe (1 DIFF→PASS).** `test_hash_nil_key_program_last_print` stores a nil KEY
(`b = [5,6][ARGV.size+7]; seen[b] = 1`) and died on the first line because `b`'s
only read was not on the nil-use list. Measured: `seen = {}` is emitted
`Hash(SpValue, SpValue).new` and the store goes through `sp_hash_store_any`, but
the scan's AST node is still the `[]=` call, and the boxed-hash pin
(`cr_recv_pin_kind == 2`) is registered at EMISSION time, so the pre-pass must use
the analyzer type `TY_POLY_POLY_HASH` instead (same carrier). The nil-use scan now
counts a read used as the KEY of a `[]=` on such a receiver as nil-safe; a
concrete `Hash(Int64, V)` is untouched. The program is byte-identical to CRuby;
manifest delta exactly that one program (one-program subset, PASS), **0
regressions**. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts
at HEAD: **PASS 1,524 / DIFF 50 (0 fixable; 1 row owed) / EXITDIFF 2 / BUILDFAIL
307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-hash-nil-key-nil-safe.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,524
PASS / DIFF 50 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_hash_nil_key_program_last_print` row; (2) `test_hash_nil_key_local_copy`
(the sibling: the key arrives through a LOCAL COPY) and
`test_or_default_never_nil` (a nil-extension WRITE plus a nil-safe `||` right
operand) are the next measured members of the `Index out of bounds` cluster; (3)
`test_value_leaves_logic` needs the `Array(SpValue)` parameter annotation plus the
source widening together; (4) the RE-ITERABLE enumerator representation; (5) the
nil-extension model; (6) the method-version family (11 DIFF rows).

Status (iteration 598, 2026-11-03): **run `20261103-223716` adopted (1,523
PASS).** The driver's full run at the iteration-597 HEAD (`81d84db14`) reports
**PASS 1,523 / DIFF 51 / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276** over 9,159
programs and `crystal_corpus_gate.sh` reports **PASS (1,523 baselined after the
in-place re-baseline, 0 regressions)**. Its two transitions are exactly the owed
rows: `test_dir_glob_slash_and_dedup` (595) and
`test_array_literal_range_past_end` (597), both DIFF→PASS. The baseline is
re-baselined IN PLACE (two changed status rows, order and row count unchanged) and
the two stale inventory rows are removed, leaving **51 classified rows: 0
fixable, 42 structural, 9 environmental** with a clean inventory check. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No experiment note (no source
change).

Next item, evidence-ordered: (1) the rest of the `Index out of bounds` crash
cluster now shares the per-read nil machinery (`test_or_default_never_nil`,
`test_hash_nil_key_program_last_print`, `test_hoisted_arg_keeps_nil`) — each needs
its own measured missing piece (a nil-extension WRITE for `or_default_never_nil`'s
`@ram[6] = 5`, a hash-key flow for the `hash_nil_key_*` rows); (2)
`test_value_leaves_logic` needs the `Array(SpValue)` parameter annotation plus the
source widening together; (3) the RE-ITERABLE enumerator representation
(`test_enum_with_index_value`); (4) the nil-extension model (index writes past the
end); (5) the method-version family (11 DIFF rows); (6) the BUILDFAIL frontier
(307, largest first-error cluster 3).

Status (iteration 597, 2026-11-03): **the nil-use tally is re-keyed by read node,
and a `T?` local keeps its nil-tolerant reads (1 DIFF→PASS).** `NilUseTally` now
keeps a `NilUseRec { name, node, safe }` per READ NODE (idempotent; a repeat visit
only turns `safe` on), `nrec` is saved/restored with `n` around a method's
pre-pass, every safe-marking path hands over the node id, and
`cr_all_reads_nil_safe` requires ≥1 record with all safe. That makes an `&.`
call's receiver nil-safe and the `if x` / `unless x` predicate the nil test it is.
The last piece: a REBIND (`x = a[rng]`) took the raising read again because the
`missing` logic lives in the first-binding branch; a new `miss_locals` set records
locals declared `T?` there and a rebind emits its value with `nil_ok`.
`test_array_literal_range_past_end` is byte-identical to CRuby. Manifest delta 11
programs, all re-run: 9 PASS stay PASS, 2 DIFF stay DIFF, the target
**DIFF→PASS**, **0 regressions**. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,523 / DIFF 51 (0 fixable; 2 rows
owed) / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-nil-use-per-read-tally.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,523
PASS / DIFF 51 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_dir_glob_slash_and_dedup` and `test_array_literal_range_past_end` rows;
(2) the rest of the `Index out of bounds` crash cluster now shares the fixed
machinery (`test_or_default_never_nil`, `test_hash_nil_key_program_last_print`,
`test_hoisted_arg_keeps_nil`) — each needs its own measured missing piece (a
nil-extension WRITE, a hash-key flow); (3) `test_value_leaves_logic` needs the
`Array(SpValue)` parameter annotation plus the source widening together; (4) the
RE-ITERABLE enumerator representation; (5) the nil-extension model; (6) the
method-version family (11 DIFF rows).

Status (iteration 596, 2026-11-03): **the nil-use tally needs a per-read set, not
incremental patches (measured, no source change).** A walk log pinpointed the
duplicate visit: the read `x` sits in BOTH a REF slot and an array slot of its
`CallNode` parent (`x.size`'s receiver), so the generic walk counts it twice as
unsafe and `x` reads `7 / 6`, which `cr_all_reads_nil_safe` (`reads == safe`) can
never accept. The obvious fix — marking each visited child in the per-call
`handled` array so the second slot is skipped — makes the tally WORSE
(`reads=7 safe=3` instead of `7/6`): the narrowed-region mark bumps `safe` only
by design and pairs with the generic walk's `reads` bumps through exactly those
visits, so removing one visit drops safe bumps without the matching reads (and
would turn some nilable locals concrete). The tally is a pair of counters per
NAME; it needs a per-READ-NODE set (ids, with a safe-id set) instead. Both
patches reverted; tree at HEAD. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts unchanged: **PASS 1,522 / DIFF 52 (0 fixable; 1 row
owed) / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-nil-use-tally-needs-per-read-set.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,522
PASS / DIFF 52 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_dir_glob_slash_and_dedup` row; (2) the nil-use tally: re-key it by READ NODE
id (a set of ids per name, and a safe-id set), which removes the double-visit and
double-mark problems at once and makes `if x` / `&.` reads easy to add — then
re-run the nil-local programs and require 0 PASS regressions; (3)
`test_value_leaves_logic` needs the `Array(SpValue)` parameter annotation plus the
source widening together; (4) the RE-ITERABLE enumerator representation; (5) the
nil-extension model; (6) the method-version family (11 DIFF rows).

Status (iteration 595, 2026-11-03): **`Dir.glob` with a trailing separator
follows symlinked dirs and walks `**/` (1 DIFF→PASS).**
`test_dir_glob_slash_and_dedup` needed two CRuby glob facts the gated `sp_glob`
helper missed: `a/*/` keeps the separator and FOLLOWS a symlinked directory
(Crystal's trailing-slash glob lists only real directories), and `**/` lists
every directory below the prefix once with the separator WITHOUT descending a
symlink (Crystal's own trailing-slash glob raises `Unreachable`). `sp_glob` now
handles a separator-ending pattern itself (non-`**`: glob the base, keep
`File.directory?` entries, append the separator; `**/`: a recursive walk using
`File.info(path, follow_symlinks: false)`); a `**` pattern not ending in a
separator keeps Crystal's walk. Manifest delta 7 programs (every `Dir.glob` user),
all re-run: 6 PASS stay PASS, the target **DIFF→PASS**, **0 regressions**. Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,522 / DIFF 52 (0 fixable; 1 row owed) / EXITDIFF 2 / BUILDFAIL 307 / REFUSED
7,276**. Recorded in `experiments/2026-11-03-dir-glob-trailing-separator.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,522
PASS / DIFF 52 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_dir_glob_slash_and_dedup` row; (2) the nil-use tally: make the narrowed
region counted ONCE (walk it in place with `safe=1`, or mark the body handled AND
make the mark bump `reads` too) — 594 measured that the `x` in `p x.size if x` is
visited twice as unsafe; (3) `test_value_leaves_logic` needs the `Array(SpValue)`
parameter annotation plus the source widening together; (4) the RE-ITERABLE
enumerator representation; (5) the nil-extension model; (6) the method-version
family (11 DIFF rows).

Status (iteration 594, 2026-11-03): **the nil-use tally counts a guarded read
twice (measured, no source change).** The nil-flow machinery is already in place:
the statement-write arm declares `T?` and sets `nil_ok` when
`cr_maybe_missing(val) && cr_all_reads_nil_safe(&g->nil_uses, name)`, and
`cr_maybe_missing` covers an ARRAY `[]` read. Instrumenting the tally for
`test_array_literal_range_past_end` printed `x reads=7 safe=6 mm=1`, one read
short; printing each visit showed the SAME read node (the `x` in `p x.size if
x`) visited twice with `safe=0`. `cr_mark_narrowed_reads` deliberately bumps only
`safe` (the generic walk is meant to count the read once), so a second unsafe
visit can never be balanced. Three individually-correct additions were tried and
dropped with it (`&.` receiver is nil-safe; the `if x` predicate IS the nil
test; the child walk dedupes a repeated slot) — none moved the tally, so the
double visit comes from the narrowed region being walked twice, not from a
duplicated child slot. Reverted; tree at HEAD. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,521 / DIFF 53 (0
fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-nil-use-tally-double-visit.md`.

Next item, evidence-ordered: (1) the nil-use tally: make the narrowed region
counted ONCE (walk it in place with `safe=1` instead of a separate mark, or mark
the body handled AND make the mark bump `reads` too), then re-run the nil-local
programs (`test_array_literal_range_past_end`, `test_or_default_never_nil`,
`test_hash_nil_key_program_last_print`, `test_hoisted_arg_keeps_nil`) and require
0 PASS regressions (592 measured that a nilable read without a nil-tolerant use
regresses six programs); (2) `test_value_leaves_logic` needs the
`Array(SpValue)` parameter annotation plus the source widening together; (3) the
RE-ITERABLE enumerator representation; (4) the nil-extension model; (5) the
method-version family (11 DIFF rows); (6) the BUILDFAIL frontier (307).

Status (iteration 593, 2026-11-03): **run `20261103-214926` adopted (1,521
PASS).** The driver's full run at the iteration-591 HEAD (`84b105590`) reports
**PASS 1,521 / DIFF 53 / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276** over 9,159
programs and `crystal_corpus_gate.sh` reports **PASS (1,521 baselined after the
in-place re-baseline, 0 regressions)**. Its two transitions are exactly the owed
rows: `test_struct_index_dynamic` (589) and `test_inject_symbol_root` (591), both
DIFF→PASS. The baseline is re-baselined IN PLACE (two changed status rows, order
and row count unchanged) and the two stale inventory rows are removed, leaving
**53 classified rows: 0 fixable, 43 structural, 10 environmental** with a clean
inventory check. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No
experiment note (no source change).

Next item, evidence-ordered: (1) the nil-FLOW-THROUGH-LOCALS fact is the measured
blocker of the whole `Index out of bounds` crash cluster
(`test_array_literal_range_past_end`, `test_or_default_never_nil`,
`test_hash_nil_key_program_last_print`, ...): a local whose reads are all
nil-tested must take its writes nil-tolerantly, while a static length is NOT the
right trigger (measured in 592); (2) `test_value_leaves_logic` needs the
`Array(SpValue)` parameter annotation plus the source widening together; (3) the
RE-ITERABLE enumerator representation (`test_enum_with_index_value`); (4) the
nil-extension model (index writes past the end); (5) the method-version family
(11 DIFF rows); (6) the BUILDFAIL frontier (307, largest first-error cluster 3).

Status (iteration 592, 2026-11-03): **two more measured dead ends (no source
change).** (A) Giving a local whose only write is an array literal the same known
length the CONSTANT rule uses (so `x = a[4..]` takes `[]?`) fixes the crash in
`test_array_literal_range_past_end` but REGRESSES six programs — four baselined
PASSes to BUILDFAIL and two DIFFs to BUILDFAIL — because `[]?` makes the read
`T?` and only a nil-TOLERANT use can accept that; `nil_ok` is the emitter's
call-site answer to that question, and a static length is not it. (B)
`test_value_leaves_logic`: adding "widen the callers' arguments" where the
push-evidence pass widens a `TY_POLY_ARRAY` parameter (via
`widen_boxed_local_sources`) compiles but changes nothing — the emitter leaves a
`TY_POLY_ARRAY` parameter UNANNOTATED, so Crystal still monomorphizes it from
concrete call sites; the rung needs the `Array(SpValue)` annotation as well, a
broad change. Both reverted; the tree is at HEAD. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,521 / DIFF 53 (0
fixable; 2 rows owed) / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-static-length-and-param-widening-measured.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,521
PASS / DIFF 53 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_struct_index_dynamic` and `test_inject_symbol_root` rows; (2) the
NIL-FLOW-THROUGH-LOCALS fact is now the measured blocker of the whole
`Index out of bounds` crash cluster (`test_array_literal_range_past_end`,
`test_or_default_never_nil`, `test_hash_nil_key_program_last_print`, ...): a local
whose reads are all nil-tested must take its writes nil-tolerantly; (3)
`test_value_leaves_logic` needs the `Array(SpValue)` parameter annotation plus
the source widening together; (4) the RE-ITERABLE enumerator representation; (5)
the nil-extension model (index writes past the end); (6) the method-version
family (11 DIFF rows).

Status (iteration 591, 2026-11-03): **a seedless symbol fold answers nil on an
empty receiver (1 DIFF→PASS).** `test/inject_symbol_root`'s edge block died with
`Enumerable::EmptyError` (Crystal's seedless `reduce` raises where CRuby answers
nil). Three pieces, each measured: (1) a seedless symbol fold emits the gated
`sp_reduce_sym_opt`; a receiver that is a literal with elements and no splat is
never empty and keeps the plain `reduce` with its NON-nil type (routing the
literal shapes through the helper regressed `test_inject_symbol_to_proc` and
`test_reduce_symbol_only_method` with `undefined method 'size' for Nil`), and a
seeded fold keeps `reduce(seed)`; (2) a callee parameter receiving a fold is
nilable only when the callee's body TESTS it for nil; (3) a two-argument
String/SpStr slice under `nil_ok` emits `[]?` and an INTERPOLATED expression sets
`nil_ok` (Ruby renders nil as ""). `test_inject_symbol_root` is byte-identical to
CRuby; manifest delta 21 programs, all re-run, the only transition the target
**DIFF→PASS**, 0 regressions. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,521 / DIFF 53 (0 fixable; 2 rows owed) /
EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-seedless-symbol-fold-nil.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,521
PASS / DIFF 53 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_struct_index_dynamic` and `test_inject_symbol_root` rows; (2)
`value_leaves_logic` needs two coordinated pieces — annotate `TY_POLY_ARRAY`
parameters `Array(SpValue)`/box their call sites, then widen block-parameter
sources; (3) the RE-ITERABLE enumerator representation (`test_enum_with_index_value`);
(4) the nil-extension model (an array index write past the end pads with nil) for
`test_nil_narrowing_flag_window` and the `Index out of bounds` write cluster;
(5) the auto-splat WINDOW residual; (6) the method-version family (11 DIFF rows).

Status (iteration 590, 2026-11-03): **two measured dead ends, no source change.**
(A) `value_leaves_logic`: instrumenting `push_escape_widen` showed ZERO calls for
that program — the store `q << "s"` is folded by the pass that walks pushes
directly, which does widen a typed array PARAMETER to `TY_POLY_ARRAY`. The gap is
downstream and has TWO links: the emitted signature for a `TY_POLY_ARRAY`
parameter is left unannotated (`cr_map_type` has no spelling), so Crystal
monomorphizes `q` from call sites that still pass `Array(Int64)`; and those call
sites pass a BLOCK PARAMETER (`[...].each { |a| use(a) }`), which
`widen_arg_array` returns 0 for. (B) `test_enum_with_index_value`: a stored
Enumerator's `with_index` now answers its source receiver
(`src.tap { |s| e.with_index(...) { ... } }`), which fixed two of the three lines
(`v`/`w` print `[1, 2, 3]`), but `acc` stayed `[]`: Crystal's `[1,2,3].each` is a
SINGLE-USE Iterator, so the second `with_index` on the same enumerator yields
nothing where Ruby re-runs the source — the "drains the snapshot" model the test
names. Both changes were reverted; the tree is at HEAD. Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,520 / DIFF 54
(0 fixable; 1 row owed) / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276**. Recorded
in `experiments/2026-11-03-push-evidence-and-with-index-measured.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,520
PASS / DIFF 54 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_struct_index_dynamic` row; (2) `value_leaves_logic` needs TWO coordinated
pieces — annotate `TY_POLY_ARRAY` parameters `Array(SpValue)` and box their call
sites, then widen block-parameter sources; (3) `test_enum_with_index_value` needs
a RE-ITERABLE enumerator representation (a blockless `each` enumerator that
stores its source, or a factory); (4) the nil-extension model (an array index
write past the end pads with nil) blocks `test_nil_narrowing_flag_window` and the
`Index out of bounds` write cluster; (5) the auto-splat WINDOW residual; (6) the
method-version family (11 DIFF rows).

Status (iteration 589, 2026-11-03): **a Struct index miss carries CRuby's
message (1 DIFF→PASS).** `test_struct_index_dynamic` asked for four struct
errors: CRuby answers `offset -9 too small for struct(size:2)` /
`offset 9 too large for struct(size:2)` for an out-of-range Integer and
`no member 'zz' in struct` for an unknown key (the `[]=` forms agree; probed
against ruby 4.0.6 — `offset #{key}` quotes the ORIGINAL index and the bounds are
`key < -size` / `key >= size`). The generated Struct/Data `[]`/`[]=` wrote
`IndexError.new("bad index")` and `NameError.new("no member")`; they now write
CRuby's texts, with the bound check split so each side names its own offset.
Manifest delta is 49 programs (the methods are generated per type); all re-run:
31 PASS stay PASS, 18 stay BUILDFAIL, only the target **DIFF→PASS**, **0
regressions**. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,520 / DIFF 54 (0 fixable; 1 row owed) / EXITDIFF 2 /
BUILDFAIL 307 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-struct-index-miss-message.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,520
PASS / DIFF 54 / BUILDFAIL 307 / REFUSED 7,276**; at that adoption REMOVE the
`test_struct_index_dynamic` row; (2) the nil-extension model (an array index write
past the end pads with nil) is the measured blocker of
`test_nil_narrowing_flag_window` and the `Index out of bounds` write cluster;
(3) the `value_leaves_logic` widening gap: measured this session — the pass that
folds push evidence never calls `push_escape_widen` for a parameter receiver (a
debug print showed zero calls for that program), so the trace continues from the
pass's local/param branch; (4) the auto-splat WINDOW residual; (5) `uniq`/`eql?`
for a class that DOES define `eql?`; (6) the method-version family (11 DIFF
rows).

Status (iteration 588, 2026-11-03): **run `20261103-205854` adopted (1,519
PASS).** The driver's full run at the iteration-587 HEAD (`fcf860919`) reports
**PASS 1,519 / DIFF 55 / EXITDIFF 2 / BUILDFAIL 307 / REFUSED 7,276** over 9,159
programs and `crystal_corpus_gate.sh` reports **PASS (1,519 baselined after the
in-place re-baseline, 0 regressions)**. Its five transitions are exactly the owed
steps of 584–587: `test_array_sort_by_schwartzian` BUILDFAIL→PASS,
`test_exception_backtrace_empty` / `test_random_float_seed` /
`test_random_inspect` DIFF→PASS, and `test_nil_narrowing_flag_window`
BUILDFAIL→DIFF. The baseline is re-baselined IN PLACE (five changed status rows,
order and row count unchanged); the three stale inventory rows are removed and
the `test_nil_narrowing_flag_window` row added, leaving **55 classified rows: 0
fixable, 44 structural, 11 environmental** with a clean inventory check. Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No experiment note (no
source change).

Next item, evidence-ordered: (1) the nil-extension model (an array index write
past the end pads with nil) is the measured blocker of
`test_nil_narrowing_flag_window` (now a DIFF whose build succeeds) and of the
`Index out of bounds` write cluster; (2) the `value_leaves_logic` widening gap is
measured — `push_escape_widen` → `widen_arg_array` is the path to trace (it stops
at a block parameter); (3) the auto-splat WINDOW residual; (4) `uniq`/`eql?` for
a class that DOES define `eql?`; (5) the method-version family (11 DIFF rows);
(6) the BUILDFAIL frontier (307, largest first-error cluster 3).

Status (iteration 587, 2026-11-03): **a Float `Random` seed is hashed to an
integer seed (1 DIFF→PASS).** `test_random_float_seed` printed nothing: the
emitted program died with `Arithmetic overflow (OverflowError)` on
`Random.new(1e300)`. CRuby truncates a Float seed and still yields a reproducible
generator for an out-of-range value, and the test asks only for reproducibility,
that two different huge seeds differ, and that a draw is non-negative. The
`Random.new` call arm now emits `Random.new((<arg>).hash)` when the one argument
is a Float and the class is the builtin `Random` (`hash` is deterministic within
a run, distinct per value, and cannot overflow); an Integer seed keeps the plain
call and its sequence. `test_random_float_seed` is byte-identical to CRuby;
manifest delta exactly that one program. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,519 / DIFF 55 (0 fixable; 3 rows
owed) / EXITDIFF 2 / BUILDFAIL 308 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-random-float-seed.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,519
PASS / DIFF 55 / BUILDFAIL 308 / REFUSED 7,276**; at that adoption REMOVE the
`test_exception_backtrace_empty`, `test_random_inspect` and
`test_random_float_seed` rows and ADD the `test_nil_narrowing_flag_window` row
(nil-extension, structural); (2) the `value_leaves_logic` widening gap is
measured (the direct store path never reaches `widen_arg_array`'s
block-parameter walk; `push_escape_widen` → `widen_arg_array` is the path to
trace next); (3) the nil-extension model (array index writes past the end pad
with nil) blocks the `Index out of bounds` write cluster; (4) the auto-splat
WINDOW residual; (5) `uniq`/`eql?` for a class that DOES define `eql?`; (6) the
method-version family (11 DIFF rows).

Status (iteration 586, 2026-11-03): **`Random#inspect`/`#to_s` render Ruby's
`#<Random:0x...>` (1 DIFF→PASS).** `test_random_inspect` wants `inspect`/`to_s`
to start with `#<Random:0x` and `inspect.length` to be 28; Crystal renders its
own PCG32 type and state (66 chars). Measured: `Random.new` is typed
`Random::PCG32` (seeded and unseeded) and `Random` is a MODULE, so
`class Random::PCG32` is what reopens. A pre-pass sets `uses_random_inspect` when
the program names the `Random` constant; the prelude reopens that class with
Ruby's `inspect`/`to_s` (`#<Random:0x` + 16 hex digits + `>`), keeping `rand`
working. Manifest delta is three programs; all re-run: the target **DIFF→PASS**,
`test_random_float_seed` stays DIFF, `test_box_random_argf` stays BUILDFAIL, **0
regressions**. The turn also MEASURED and REVERTED an analyzer attempt at the
`value_leaves_logic` widening (`widen_arg_array` stops at a block parameter and
the direct path never reaches it). Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,518 / DIFF 56 (0 fixable; 3 rows
owed) / EXITDIFF 2 / BUILDFAIL 308 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-random-inspect-render.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,518
PASS / DIFF 56 / BUILDFAIL 308 / REFUSED 7,276**; at that adoption REMOVE the
`test_exception_backtrace_empty` and `test_random_inspect` rows and ADD the
`test_nil_narrowing_flag_window` row (nil-extension, structural); (2) the
`value_leaves_logic` widening gap is measured — the direct store path never
reaches `widen_arg_array`'s block-parameter walk, so it belongs to the boxed path
or the emitter's pin flow; (3) the nil-extension model (array index writes past
the end pad with nil) blocks the `Index out of bounds` write cluster; (4) the
auto-splat WINDOW residual; (5) `uniq`/`eql?` for a class that DOES define
`eql?`; (6) the method-version family (11 DIFF rows, needs the analyzer's version
table).

Status (iteration 585, 2026-11-03): **a top-level raise carries Ruby's backtrace
frame (1 DIFF→PASS).** `test_exception_backtrace_empty` printed Crystal's call
stack where CRuby prints `["test/exception_backtrace_empty.rb:6:in '<main>'"]`,
and Crystal has no `Exception#set_backtrace` (probed). A pre-pass sets
`uses_rb_backtrace` when the program names `backtrace`/`backtrace?`; the prelude
then reopens `Exception` with a `sp_bt` property and a `backtrace` that calls
`previous_def` when unset, and the `raise Cls, msg` arm appends
`.tap { |__spbt| __spbt.sp_bt = ["<file>:<line>:in '<main>'"] }` for a raise in the
TOP-LEVEL scope (file from `nt_file_path`/`source_file`, line from `node_line`; the
corpus runs oracle and emitter with the same relative path). A raise inside a
method keeps Crystal's stack — its Ruby frame list has callers behind it, which
the emitter does not model. Manifest delta is three programs; all re-run: the
target **DIFF→PASS**, `test_exception_backtrace_wired` keeps its PASS,
`test_poly_set_backtrace` stays BUILDFAIL, **0 regressions**. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,517 /
DIFF 57 (0 fixable; 2 rows owed) / EXITDIFF 2 / BUILDFAIL 308 / REFUSED 7,276**.
Recorded in `experiments/2026-11-03-ruby-backtrace-frame.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,517
PASS / DIFF 57 / BUILDFAIL 308 / REFUSED 7,276**; at that adoption REMOVE the
`test_exception_backtrace_empty` row and ADD the
`test_nil_narrowing_flag_window` row (nil-extension, structural) carried over from
584; (2) a raise INSIDE a method still needs Ruby's multi-frame list (the
top-level frame landed here; the caller frames are the next rung); (3) the
nil-extension model (array index writes past the end pad with nil) is the measured
blocker of `test_nil_narrowing_flag_window` and the `Index out of bounds` write
cluster; (4) the auto-splat WINDOW residual; (5) `uniq`/`eql?` for a class that
DOES define `eql?`; (6) the method-version family (11 DIFF rows, needs the
analyzer's version table).

Status (iteration 584, 2026-11-03): **a block over a concrete array receiver
stops unboxing a concrete element (1 BUILDFAIL→PASS).** The BUILDFAIL survey on
run `20261103-201552` showed a two-program cluster
`expected argument #1 to 'sp_unbox_i' to be SpValue, not Int64` — the shape 581
fixed for an identity-forwarder CALL receiver, here with a plain array PARAMETER
(`arr.sort_by { |x| … }`). `cr_emit_block` widens a block parameter when
`(recv_ty == TY_POLY_ARRAY && yt[0] == TY_POLY) || recv_pinned`, and `recv_pinned`
can carry a stale boxing decision: the analyzer type is already the concrete
`TY_INT_ARRAY`, so the emitted array is `Array(Int64)` and the yielded element is
an `Int64`. The pinned arm now requires that the receiver is NOT a concrete array
kind; a genuinely boxed carrier keeps `TY_POLY_ARRAY` and its unbox.
`test_array_sort_by_schwartzian` is byte-identical to CRuby
(**BUILDFAIL→PASS**). The manifest delta is exactly two programs: the other,
`test_nil_narrowing_flag_window`, now BUILDS and differs only on `b[5] = 9`
growing the array an `each_slice`/`each_cons` block answers (nil gaps — the
parked nil-extension model), so it is a BUILDFAIL→DIFF step whose inventory row
must be ADDED at the next adoption (the baseline still says BUILDFAIL, and the
gate's inventory check would call the row stale today). Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,516 / DIFF 58 (0
fixable; 57 adopted rows + 1 owed) / EXITDIFF 2 / BUILDFAIL 308 / REFUSED
7,276**. Recorded in `experiments/2026-11-03-concrete-array-block-receiver.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,516
PASS / DIFF 58 / BUILDFAIL 308 / REFUSED 7,276**; at that adoption ADD the
`test_nil_narrowing_flag_window` inventory row (nil-extension, structural) and
re-baseline; (2) the nil-extension model (array index writes past the end pad
with nil) is now the measured blocker of `test_nil_narrowing_flag_window` and the
`Index out of bounds` write cluster; (3) the auto-splat residual is the WINDOW
rows; (4) `uniq`/`eql?` for a class that DOES define `eql?`; (5) the
method-version family (11 DIFF rows, needs the analyzer's version table); (6) the
parked class-value and boxed-container models.

Status (iteration 583, 2026-11-03): **run `20261103-201552` adopted (1,515
PASS).** The driver's full run at the iteration-582 HEAD (`fb6d6ddf5`) reports
**PASS 1,515 / DIFF 57 / EXITDIFF 2 / BUILDFAIL 309 / REFUSED 7,276** over 9,159
programs and `crystal_corpus_gate.sh` reports **PASS (1,515 baselined after the
in-place re-baseline, 0 regressions)**. Its four transitions are exactly the owed
steps of 579–582: `test_array_sum_kahan` and `test_regexp_unsupported_escapes`
DIFF→PASS, `test_reduce_seed_kinds` and `test_array_sum_float_init`
BUILDFAIL→PASS. The baseline is re-baselined IN PLACE (four changed status rows,
order and row count unchanged) and the two stale inventory rows are removed,
leaving **57 classified rows: 0 fixable, 43 structural, 14 environmental** with a
clean inventory check. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). No experiment note (no source change).

Next item, evidence-ordered: (1) the nil-flow-through-locals rung is the measured
blocker of the largest remaining crash cluster (nine DIFFs die on an
`Index out of bounds` from a read the analyzer knows may be nil — `a =
[1, 2][i]` then `a || 0`, and `a` is emitted `Int64` because the write is not
nil-aware); (2) the auto-splat residual is the WINDOW rows; (3) `uniq`/`eql?`
for a class that DOES define `eql?`; (4) the method-version family (11 DIFF rows,
needs the analyzer's version table); (5) the parked class-value and
boxed-container models; (6) the BUILDFAIL frontier (309, largest first-error
cluster 3).

Status (iteration 582, 2026-11-03): **the regexp unknown-escape dialect closes
the last regexp row (1 DIFF→PASS).** Every construct was measured in CRuby and
Crystal before coding: `\X` and `\p{Hiragana}` are PCRE2 features Spinel's engine
merely lacks; `\p{Word}` is an Onig name PCRE2 does not know (`Xwd` is the same
set); a bare `\g`/`\p`/`\P`, `\pL` and in-class `\R`/`\K`/`\X` are the LETTER in
Ruby; `\K` inside a look-around is refused by PCRE2; and `a\Kb =~ "ab"` is 0 in
CRuby (the attempt start) versus 1 in Crystal. `cr_re_rewrite_dialect()` does one
pass over a `Regexp.new`/`Regexp.compile` STRING literal (after 574's control
escapes and 575's class flattening) translating all of them, and the 573 guard
now distinguishes an ENGINE GAP from a Ruby error (mask `\X` → `.`, `\p{Name}` →
`\p{Alpha}`, drop `\K` for the check): if the masked pattern compiles, the
original text is emitted. `test_regexp_unsupported_escapes` is byte-identical to
CRuby; the manifest delta is exactly that one program and the six-program regexp
subset is all PASS with 0 regressions. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,515 / DIFF 57 (0 fixable, 4 rows
owed) / EXITDIFF 2 / BUILDFAIL 309 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-regexp-unknown-escape-dialect.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,515
PASS / DIFF 57 / BUILDFAIL 309 / REFUSED 7,276**, and at that adoption the FOUR
owed rows (`test_array_sum_kahan`, `test_reduce_seed_kinds`,
`test_array_sum_float_init`, `test_regexp_unsupported_escapes`) are removed;
(2) the nil-flow-through-locals rung is now the measured blocker of the largest
crash cluster (nine DIFFs die on an `Index out of bounds` from a read the
analyzer knows may be nil — `a = [1, 2][i]` then `a || 0`); (3) the auto-splat
residual is the WINDOW rows; (4) `uniq`/`eql?` for a class that DOES define
`eql?`; (5) the method-version family (11 DIFF rows, needs the analyzer's version
table); (6) the parked class-value and boxed-container models.

Status (iteration 581, 2026-11-03): **a block over an identity-forwarder call
binds the concrete element (1 BUILDFAIL→PASS).** After 580,
`test_array_sum_float_init` still failed because
`ai([1,2,3]).sum(0.0) { |x| ... }` bound `x` through `sp_unbox_i` while the
receiver is `Array(Int64)`. `cr_emit_block` decides `widen_block` from
`(recv_ty == TY_POLY_ARRAY && yt[0] == TY_POLY) || recv_pinned`; a debug print
showed `recv_ty` is the concrete `TY_INT_ARRAY`, but `recv_pinned` (which
`cr_recv_pin_kind`'s call-node branch reports for a call it believes answers a
container) is 1 — wrong for `def ai(x); x; end`, which returns its parameter.
`cr_call_param_array_ty()` now answers the callee parameter's type when a call's
whole body is a single read of one parameter and that parameter is a CONCRETE
array kind, and `widen_block` is turned off for such a receiver, so the binding
is the identity. `test_array_sum_float_init` is byte-identical to CRuby
(**BUILDFAIL→PASS**); the manifest delta is exactly that one program. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,514 /
DIFF 58 (0 fixable, 3 rows owed) / EXITDIFF 2 / BUILDFAIL 309 / REFUSED 7,276**.
Recorded in `experiments/2026-11-03-identity-forwarder-block-element.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,514
PASS / DIFF 58 / BUILDFAIL 309 / REFUSED 7,276**, and at that adoption the THREE
owed rows (`test_array_sum_kahan`, `test_reduce_seed_kinds`,
`test_array_sum_float_init`) are removed; (2) `\K`'s `=~` position model is the
last regexp rung (`test_regexp_unsupported_escapes` needs it before its seven
translatable lines); (3) the auto-splat residual is the WINDOW rows; (4)
`uniq`/`eql?` for a class that DOES define `eql?`; (5) the method-version family
(11 DIFF rows, needs the analyzer's version table); (6) the parked class-value
and boxed-container models.

Status (iteration 580, 2026-11-03): **an empty array literal takes the callee's
array type, and a string-seed `sum` keeps its seed (1 BUILDFAIL→PASS).** Entered
from `test_array_sum_float_init`, whose first error was `ai(Array(SpValue).new)`
where `ai` is monomorphized `x : Array(Int64)` from its non-empty call sites: the
EMPTY literal at `ai([])` fell through to the boxed carrier because the analyzer
left that node poly. The empty-literal arm now asks the callee's own parameter
type (`cr_arg_param_type`) and emits `Array(<elem>).new` for a concrete array
type. That row did not pass (a second obstacle appeared: its block forms bind
their parameter boxed while the receiver emits concrete), but running every
emission-changed program showed `test_reduce_seed_kinds` now builds and then
crashed at `[1,2,3].sum("") { |x| x.to_s }`: the block-fold arm emitted
`sp_sum_block(recv)` and IGNORED the seed, folding from Integer 0. It now emits a
new gated `sp_sum_block_seed(recv, seed)` (`sp_box(init)` accumulator), so Ruby's
String seed concatenates. `test_reduce_seed_kinds` is byte-identical to CRuby
(**BUILDFAIL→PASS**). Manifest delta 12 programs, all re-run: five held PASSes
stay PASS (including the other two seed-`sum` programs), the target PASS, five
BUILDFAILs unchanged, **0 regressions**. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,513 / DIFF 58 (0 fixable, 2 rows
owed) / EXITDIFF 2 / BUILDFAIL 310 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-empty-array-arg-pin-and-sum-seed.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,513
PASS / DIFF 58 / BUILDFAIL 310 / REFUSED 7,276**, and at that adoption the TWO
owed rows (`test_array_sum_kahan`, `test_reduce_seed_kinds`) are removed;
(2) `test_array_sum_float_init`'s block forms bind their parameter through
`sp_unbox_i` while the emitted receiver is `Array(Int64)` — a
concrete-receiver/poly-analyzer mismatch, the measured next rung; (3) `\K`'s
`=~` position model is the last regexp rung; (4) the auto-splat residual is the
WINDOW rows; (5) `uniq`/`eql?` for a class that DOES define `eql?`; (6) the
method-version family (11 DIFF rows).

Status (iteration 579, 2026-11-03): **`Array#sum` on a float array is
Neumaier-compensated (1 DIFF→PASS).** Measured before writing anything: a naive
fold gives `0.6000000000000001` for `[0.1, 0.2, 0.3]` and `0.9999999999999999`
for ten `0.1`s; Kahan's `c = (t - sum) - y` still misses `[1e16, 1.0, -1e16]`
and 12 of 200 random arrays; Neumaier's branch (`c += |sum| >= |x| ? (sum - t) +
x : (x - t) + sum`, answer `sum + c`) matches CRuby on every probed case,
including seed and block forms. A gated arm now takes `sum` on a
`TY_FLOAT_ARRAY` receiver with no argument or a FLOAT seed (and a Float-tailed
block) and emits `sp_sum_f(recv[, seed])`; `uses_sum_f` appends four overloads.
An Integer seed is excluded (that is the separate `test_array_sum_float_init`
rung). `test_array_sum_kahan` is byte-identical to CRuby and a generated
21-array/84-sum probe is byte-identical. Manifest delta 9 programs, all re-run:
four held PASSes stay PASS, the target **DIFF→PASS**, four BUILDFAILs unchanged,
**0 regressions**. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,512 / DIFF 58 (0 fixable, 1 row owed) / EXITDIFF 2 /
BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-array-sum-float-neumaier.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,512
PASS / DIFF 58 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the owed
`test_array_sum_kahan` row is removed; (2) `test_array_sum_float_init` (an INT
array with a Float seed accumulates in floating point) is the sibling rung and
still BUILDFAIL on the boxed-receiver path; (3) `\K`'s `=~` position model is the
last regexp rung (`test_regexp_unsupported_escapes` needs it before its seven
translatable lines); (4) the auto-splat residual is the WINDOW rows; (5)
`uniq`/`eql?` for a class that DOES define `eql?`; (6) the method-version family
(11 DIFF rows, needs the analyzer's version table).

Status (iteration 578, 2026-11-03): **run `20261103-185540` adopted (1,511
PASS).** The driver's full run at the iteration-577 HEAD (`750da4c15`) reports
**PASS 1,511 / DIFF 59 / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276** over 9,159
programs and `crystal_corpus_gate.sh` reports **PASS (1,511 baselined after the
in-place re-baseline, 0 regressions)**. Because 577 edited the unconditional
prelude, the run re-emitted and re-ran all 1,883 emitted programs (9,084 verdicts
reused), so the manifest and ledger are re-based on the same text. Its 11
transitions are exactly the owed rows: `test_block_autosplat`,
`test_float_to_s_fixed_1e15`, `test_interp_single_buffer`,
`test_nested_table_iter`, `test_regexp_class_open_bracket`,
`test_regexp_control_escape`, `test_regexp_empty_group_quantified`,
`test_regexp_error_catchable`, `test_regex_posix_class`,
`test_setter_value_oint_temp_per_call`, `test_string_scan_literal` — all
DIFF→PASS. The baseline is re-baselined IN PLACE (11 changed status rows, order
and row count unchanged) and the 11 stale inventory rows are removed, leaving
**59 classified rows: 0 fixable, 44 structural, 15 environmental** with a clean
inventory check. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No
experiment note (no source change).

Next item, evidence-ordered: (1) `\K`'s `=~` position model is the last regexp
rung — CRuby answers the matching ATTEMPT's start while Crystal answers the
post-`\K` start, and `test_regexp_unsupported_escapes` needs it before its seven
translatable lines; (2) the auto-splat residual is the WINDOW rows; (3)
`uniq`/`eql?` for a class that DOES define `eql?`; (4) the parked class-value
model; (5) the boxed-container model (PARKED); (6) the method-version family
(11 DIFF rows, needs the analyzer's version table).

Status (iteration 577, 2026-11-03): **`String#scan` with a String pattern and a
block yields its matches (1 DIFF→PASS).** The queued `\K` `=~` model was passed
over (measured last turn as a match-semantics rung); this was the same +1 for two
lines. `"cababa".scan("ba") { |m| ... }` printed `[]` because the emitted
`sp_scan_ruby_scanstr(s, pat, &)` collected entries and returned them without
yielding, so `sp_scan_ruby(s, pat) { |e| yield e }` iterated over nothing (and
the user block was never type-checked, which is why it built). It now yields,
mirroring the Regex sibling; `cr_scan_nocap_pattern` answers the capture count
for a String LITERAL and for a local with one write, so a no-capture String
pattern takes the existing `sp_scan_ruby_nocap` path (mutable `SpStr` entries),
which gains String-pattern overloads. `test_string_scan_literal` is
byte-identical to CRuby; the 44 non-REFUSED `scan` programs were re-run with **0
PASS regressions** and three DIFF→PASS (this one plus 573/574's owed regexp
rows). The scan helpers live in the UNCONDITIONAL prelude, so all 1,883 emitted
programs changed text; the manifest was regenerated (diff = the three helpers).
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,511 / DIFF 59 (0 fixable, 11 rows owed) / EXITDIFF 2 / BUILDFAIL 311 /
REFUSED 7,276**. Recorded in
`experiments/2026-11-03-scan-string-block-yield.md`.

Next item, evidence-ordered: (1) the driver's next FULL run is required now (the
prelude edit re-emitted every program): it should confirm **1,511 PASS / DIFF 59 /
BUILDFAIL 311 / REFUSED 7,276** and re-baseline the manifest; at that adoption
the ELEVEN owed rows are removed; (2) `\K`'s `=~` position model is the last
regexp rung (`test_regexp_unsupported_escapes` needs it before its seven
translatable lines); (3) the auto-splat residual is the WINDOW rows; (4)
`uniq`/`eql?` for a class that DOES define `eql?`; (5) the parked class-value
model; (6) the boxed-container model (PARKED).

Status (iteration 576, 2026-11-03): **a setter assignment in value position
answers its argument even when the argument is a call (1 DIFF→PASS).** The
queued regexp row was measured first and skipped: CRuby's `=~` on a `\K` pattern
answers the matching ATTEMPT's start (`Regexp.new("a\\Kb") =~ "ab"` is 0) while
Crystal answers the post-`\K` match start (1), and the pattern text is identical,
so no dialect rewrite can move that line. The landed item: CRuby answers the
assigned value for `o.x = v` whatever the writer returns, Crystal answers the
writer's value. The emitter wrapped the assignment form only for a
side-effect-free argument, so `bus.lines = maybe(n)` and
`bus.flag = x > 1000` printed `nil`. In VALUE position, with a non-pure argument
and a pure receiver, it now emits `(<arg>).tap { |__spset| <recv>.x=(__spset) }`
(the argument runs once and is answered; the purity gate hides the receiver's
later read); statement position keeps the plain call. Manifest delta is 7
programs, all re-run: four held PASSes stay PASS, the target **DIFF→PASS**, two
BUILDFAILs unchanged, **0 regressions**. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,510 / DIFF 60 (0
fixable, 10 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded
in `experiments/2026-11-03-setter-value-tap.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,510
PASS / DIFF 60 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the TEN
owed rows (`test_interp_single_buffer`, `test_float_to_s_fixed_1e15`,
`test_block_autosplat`, `test_nested_table_iter`, `test_regexp_empty_group_quantified`,
`test_regexp_error_catchable`, `test_regex_posix_class`,
`test_regexp_control_escape`, `test_regexp_class_open_bracket`,
`test_setter_value_oint_temp_per_call`) are removed; (2) `test_regexp_unsupported_escapes`
needs the `\K` `=~` position model FIRST (measured: the pattern is identical and
`=~` disagrees), then its seven translatable lines; (3) the auto-splat residual
is the WINDOW rows; (4) `uniq`/`eql?` for a class that DOES define `eql?`; (5)
the parked class-value model; (6) the boxed-container model (PARKED).

Status (iteration 575, 2026-11-03): **nested character classes in
`Regexp.new("<literal>")` are flattened (1 DIFF→PASS).** The second half of 574's
dialect rung: `test_regexp_class_open_bracket` differed on `[[a][b]]`,
`[[.a.]]` and `[[=a=]]`. CRuby reads a nested `[...]` inside a class as the
union of its members and a collating element `[.X.]` / equivalence class `[=X=]`
as its characters; PCRE2 reads the inner brackets as MEMBERS (matching nothing)
and Spinel's engine refuses the collating forms. `cr_re_rewrite_nested_class()`
rewrites a pattern that is EXACTLY one character class: nested brackets dropped,
`[.X.]`/`[=X=]` spliced in as escaped members, POSIX brackets copied verbatim;
anything unbalanced, an empty nested class or a failed POSIX scan returns 0 and
the original text and verdict stand (and a flattened class that fails the engine
check reports the ORIGINAL message). Manifest delta is exactly
`test_regexp_class_open_bracket`, now byte-identical to CRuby; a probe of eight
further whole-pattern class shapes agrees byte for byte; the six-program regexp
subset gives 5 PASS / 1 DIFF, **0 regressions**. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,509 / DIFF 61 (0
fixable, 9 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-regexp-nested-class-flatten.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,509
PASS / DIFF 61 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the NINE
owed rows (`test_interp_single_buffer`, `test_float_to_s_fixed_1e15`,
`test_block_autosplat`, `test_nested_table_iter`, `test_regexp_empty_group_quantified`,
`test_regexp_error_catchable`, `test_regex_posix_class`,
`test_regexp_control_escape`, `test_regexp_class_open_bracket`) are removed;
(2) the last regexp row, `test_regexp_unsupported_escapes`, needs Ruby's
unknown-escape table (`\X`, `\K`, bare `\p`, `\pL`, `[^\\P]`) — a measured
translation table, bigger than the two landed rewrites; (3) the auto-splat
residual is the WINDOW rows; (4) `uniq`/`eql?` for a class that DOES define
`eql?`; (5) the parked class-value model; (6) the boxed-container model
(PARKED).

Status (iteration 574, 2026-11-03): **Ruby control escapes in
`Regexp.new("<literal>")` are rewritten to the byte they name (1 DIFF→PASS).**
573's two remaining `test_regexp_control_escape` lines are NOT an engine gap:
Spinel's engine reads `\C-A` and `\c\n` as CRuby does; Crystal's PCRE2 rejects
`\C-A` and misreads `\c\n`. `cr_re_rewrite_control()` walks the literal pattern
(skipping `\\` pairs) and replaces each recognized `\cX`/`\C-X` with the byte it
names (`X & 0x1f`, `\c?` = DEL, `\` in the X position opening the engine's own
escape table); an unrecognized X leaves the pattern as written. The engine check
runs first on the ORIGINAL pattern, so a rejected one keeps its original text in
the `RegexpError` message. Manifest delta is exactly one program
(`test_regexp_control_escape`, now byte-identical to CRuby); the other five
regexp programs keep their verdicts. Subset re-run: 4 PASS / 2 DIFF against an
all-DIFF baseline, **0 regressions**. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,508 / DIFF 62 (0 fixable, 8 rows
owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-regexp-control-escape-rewrite.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,508
PASS / DIFF 62 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the EIGHT
owed rows (`test_interp_single_buffer`, `test_float_to_s_fixed_1e15`,
`test_block_autosplat`, `test_nested_table_iter`, `test_regexp_empty_group_quantified`,
`test_regexp_error_catchable`, `test_regex_posix_class`,
`test_regexp_control_escape`) are removed; (2) the two remaining regexp rows are
PCRE2 DIALECT gaps in `Regexp.new` literals (`\X`/`\K`/bare `\p` in
`test_regexp_unsupported_escapes`, `[a[b]]`/`[.x.]`/`[=x=]` in
`test_regexp_class_open_bracket`) — the same rewrite hook can carry them, but
each needs a measured translation table; (3) the auto-splat residual is the
WINDOW rows; (4) `uniq`/`eql?` for a class that DOES define `eql?`; (5) the
parked class-value model; (6) the boxed-container model (PARKED).

Status (iteration 573, 2026-11-03): **`Regexp.new("<literal>")` raises CRuby's
catchable RegexpError (3 DIFF→PASS).** The rung's three "program-dependent
SEGFAULT" findings (565, 566, 572) were a NULL field read, not engine state:
`nt_str(..., "unescaped")` is a `RegularExpressionNode` field and answers NULL on
a `StringNode`, so the probes' `strlen(NULL)` crashed. With `content` +
`nt_str_len` the engine answers CRuby's exact text from inside the emitter's
`Regexp.new`/`Regexp.compile` one-argument String arm. On an engine error the arm
now emits `raise(SpNamedError.new("RegexpError", "<engine text>"))` (the existing
carrier, so `e.class` renders RegexpError and `e.message` the engine text) and
sets `uses_named_error`; a valid pattern keeps `Regex.new(...)`. Emission moves
for exactly the 6 corpus programs passing a literal invalid pattern: **3
DIFF→PASS** (`test_regexp_error_catchable`, `test_regex_posix_class`,
`test_regexp_empty_group_quantified`) with **0 regressions**; the other three
(`test_regexp_class_open_bracket`, `test_regexp_control_escape`,
`test_regexp_unsupported_escapes`) stay DIFF because Spinel's engine rejects some
OTHER construct CRuby accepts (`\X`, `\cA` spellings, `?(...)`-adjacent
brackets) — a pre-existing engine gap. Manifest delta is the 6 programs. Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,507 / DIFF 63 (0 fixable, 7 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED
7,276**. Recorded in
`experiments/2026-11-03-regexp-error-literal-string-at-emitter.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,507
PASS / DIFF 63 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the SEVEN
owed rows (`test_interp_single_buffer`, `test_float_to_s_fixed_1e15`,
`test_block_autosplat`, `test_nested_table_iter`, `test_regexp_empty_group_quantified`,
`test_regexp_error_catchable`, `test_regex_posix_class`) are removed; (2) the
regexp rows' remaining three DIFFs need ENGINE compatibility (`\X`, `\cA`, the
bracket forms), not emitter work; (3) the auto-splat residual is the WINDOW rows
(`each_cons`/window bodies still need concrete parameters — the analysis accepts a
nil there today); (4) `uniq`/`eql?` for a class that DOES define `eql?`; (5) the
parked class-value model; (6) the boxed-container model (PARKED).

Status (iteration 572, 2026-11-03): **the regexp-engine crash depends on the
PROGRAM, not the call site (no source change).** Third probe of the regexp-error
rung. `sp_re_literal_error("[invalid", 8, 0)` returns CRuby's exact text from
`main`'s frame BEFORE parsing, and from right after `sp_parse_file` for a program
whose only regexp is a literal — but it SEGFAULTS for
`test/regexp_error_catchable.rb`, the very program that calls
`Regexp.new("[invalid")`, at every call site (including a pre-pass in `main` just
before codegen). A VALID `Regexp.new("hello")` through the same engine works, so
only the ERROR path dies. The pre-pass design (scan after parsing, store the
engine message, let the emitter emit the raise) cannot be exercised: the engine
call dies for exactly the programs it would serve. The next probe separates "the
compile fails" from "the longjmp/handler is unsafe here": call the engine on an
invalid pattern with NO handler installed (it prints and exits) on the same
program. Reverted, tree at HEAD. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts unchanged at HEAD: **PASS 1,504 / DIFF 66 (0 fixable, 4 rows
owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-regexp-engine-crash-is-program-dependent.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,504
PASS / DIFF 66 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the FOUR
owed rows (`test_interp_single_buffer`, `test_float_to_s_fixed_1e15`,
`test_block_autosplat`, `test_nested_table_iter`) are removed; (2) the
regexp-error rung's next probe is named precisely (no-handler vs handler on the
same program); (3) the auto-splat residual is the WINDOW rows (`each_cons`/window
bodies still need concrete parameters — the analysis accepts a nil there today);
(4) `uniq`/`eql?` for a class that DOES define `eql?`; (5) the parked class-value
model; (6) the boxed-container model (PARKED).

Status (iteration 571, 2026-11-03): **auto-splat nil-fill for `each` over pairs
(2 DIFF→PASS).** Iteration 567 measured the rung as blocked (nilable splat
parameters regressed 22 window-row programs). Two pieces now land it for the
measured row: `cr_gap_read_ok` accepts an array-literal element read when the
literal is STORED as a value (`<<`/`push`/`concat`/`unshift`/`insert`) — a legal
nil carrier — and `slice_row` (the `sp_masgn_at` nil-filling destructure) is taken
by a `splat` row whose method is `each`, in addition to the existing `each_slice`
rule. Gating on all `splat` rows still regresses 7 window programs
(`each_cons`/window bodies with `Int64#+` given `Int64 | Nil`), so the method gate
stays. With `each` only, `test_block_autosplat` is byte-identical to CRuby and the
10-program delta gives **2 DIFF→PASS** (`test_block_autosplat`,
`test_nested_table_iter`) with **0 regressions**. Both rows are owed. NOTE: the
driver's run `20261103-162333` is a NULL run — its counts equal the adopted
baseline exactly (1500/70/311/7276) with 0 transitions and a passing inventory, so
nothing was adopted; the next run should pick up iterations 569–571. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,504 /
DIFF 66 (0 fixable, 4 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**.
Recorded in `experiments/2026-11-03-autosplat-nil-fill-each.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,504
PASS / DIFF 66 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the FOUR
owed rows (`test_interp_single_buffer`, `test_float_to_s_fixed_1e15`,
`test_block_autosplat`, `test_nested_table_iter`) are removed; (2) the auto-splat
nil-fill's residual is the WINDOW rows (`each_cons`/window bodies still need
concrete parameters — the analysis accepts a nil there today); (3) the
regexp-error rung's `sp_re_check_literal` unblock called from `main` before
codegen (the standalone context works); (4) `uniq`/`eql?` for a class that DOES
define `eql?`; (5) the parked class-value model; (6) the boxed-container model
(PARKED).

Status (iteration 570, 2026-11-03): **the float `to_s` shim learns Ruby's
fixed-vs-scientific rule (1 DIFF→PASS).** Iteration 569's residual: Ruby prints a
16-digit FRACTIONAL value in plain decimal where Crystal goes scientific. Measured
on 24 CRuby values; the rule that fits every row (dtoa terms: `digits` the
shortest round-trip digits, `decpt` the decimal-point position) is `scientific iff
decpt < -3 || decpt > 16 || (decpt == 16 && ndigits <= 16)` — below 1e-4 and
at/above 1e16 scientific, and a 16-digit integer part scientific UNLESS it carries
fractional digits (`4503599627370495.5` fixed, `1234567890123456.0` scientific).
The gated `struct Float64` shim now derives `digits`/`decpt` from Crystal's own
shortest text, applies the rule and renders either form Ruby's way (fixed: zero
padding for `decpt <= 0`, `digits`+zeros+`.0` for `decpt >= nd`, else a split at
`decpt`; scientific: `d.dd…e±NN` with at least two exponent digits), keeping
`-0.0`/`Infinity`/`NaN` verbatim. The 24-value probe is byte-identical to CRuby.
Manifest delta is the same 81 programs; all re-run: **`test_float_to_s_fixed_1e15`
DIFF→PASS** (with `test_interp_single_buffer` from 569 also DIFF→PASS against the
adopted baseline), **0 regressions**. Both rows are owed. Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,502 / DIFF 68 (0
fixable, 2 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-float-to-s-threshold.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,502
PASS / DIFF 68 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the TWO
owed rows (`test_interp_single_buffer`, `test_float_to_s_fixed_1e15`) are removed;
(2) `cr_target_all_nil_safe` must accept an array-literal / `sp_box([...])`
element use before the auto-splat nil-fill can land (measured); (3) the
regexp-error rung's `sp_re_check_literal` unblock called from `main` before
codegen (the standalone context works); (4) `uniq`/`eql?` for a class that DOES
define `eql?`; (5) the parked class-value model; (6) the boxed-container model
(PARKED).

Status (iteration 569, 2026-11-03): **a `Float64#to_s` shim pads Ruby's
two-digit exponent (1 DIFF→PASS).** 568's call-site rewrite regressed 19 programs because a
helper answers a String where the site may need the VALUE. The padding is a
RENDER-ONLY fact, so it belongs to the type: a gated `struct Float64` reopen emits
`to_s(io)` (Crystal's own text via `previous_def`, then a single-digit exponent
padded to two) plus a no-arg `to_s` (Crystal's `Float64#to_s : String` does not
route through `to_s(io)`), emitted ONCE when the program renders a Float anywhere
(print position, interpolation, explicit `Float#to_s` — the same detection 568
used, now only setting a flag). Probed byte-identical to CRuby on `p 1.0e-5`,
`p 1.5`, `p 1.0e-15`, `p 1.5e+20`, an interpolation, `puts 1.0e-5.to_s` and
`2.5e-7.to_s`. Manifest delta is 81 programs; all re-run through the corpus
harness: the only transition is `test_interp_single_buffer` **DIFF→PASS** with
**ZERO regressions**. Its inventory row is owed. Residual:
`test_float_to_s_fixed_1e15` needs the fixed-vs-scientific THRESHOLD too. Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,501 / DIFF 69 (0 fixable, 1 row owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED
7,276**. Recorded in `experiments/2026-11-03-float-to-s-shim.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,501
PASS / DIFF 69 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the owed
`test_interp_single_buffer` row is removed; (2) the fixed-vs-scientific THRESHOLD
in the same shim would close `test_float_to_s_fixed_1e15` (Ruby prints 16-digit
fractional values in plain decimal); (3) `cr_target_all_nil_safe` must accept an
array-literal / `sp_box([...])` element use before the auto-splat nil-fill can
land; (4) the regexp-error rung's `sp_re_check_literal` unblock called from `main`
before codegen; (5) the parked class-value model; (6) the boxed-container model
(PARKED).

Status (iteration 568, 2026-11-03): **Float exponent padding — the call-site hooks
regress 19 programs (REVERTED, no source change).** Ruby's `Float#to_s` writes at least TWO exponent digits
(`1.0e-05`) where Crystal writes one (`1.0e-5`); the exponent-digit rule alone is
exact. A gated `sp_flt_s(x : Float64)` padding a single-digit exponent was wired
into interpolation (WORKS), `p`/`puts`/`print`/`pp` with one statically-Float
argument, and an explicit `Float#to_s`. With all three the target
`test_interp_single_buffer` is byte-identical to CRuby, but the 79-program sweep
shows **19 regressions** (18 PASS→BUILDFAIL): the `to_s`/print hooks fire where a
helper cannot stand in for the VALUE (`to_s` answers a String where the site
expects the Float; `p`/`puts` interact with the array/nil rendering arms).
Reverted: the padding belongs in a `to_s(io)`-level shim (a RENDER-ONLY fact), not
in call-site rewrites. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts unchanged: **PASS 1,500 / DIFF 70 (0 fixable, 0 rows owed) /
EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-float-exponent-padding-reverted.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,500
PASS / DIFF 70 / BUILDFAIL 311 / REFUSED 7,276**; (2) the Float exponent padding
needs a `to_s(io)`-level shim in the emitted program (the interpolation-only hook
works; the call-site `to_s`/print hooks regress 19 programs — measured);
(3) `cr_target_all_nil_safe` must accept an array-literal / `sp_box([...])` element
use before the auto-splat nil-fill can land (measured); (4) the regexp-error rung's
`sp_re_check_literal` unblock called from `main` before codegen (the standalone
context works); (5) the parked class-value model; (6) the boxed-container model
(PARKED).

Status (iteration 567, 2026-11-03): **the auto-splat nil-fill — blanket nilable
params measured and REVERTED (no source change).** `test_block_autosplat`'s `triple([["p", 1]])` — a
THREE-parameter block over 2-element elements — binds `c = nil` in Ruby while the
emitter's `splat` path keeps the plain Crystal destructure, which raises
IndexError. Two variants were measured: `slice_row = splat` with assertions kept
BUILDS but fires `.not_nil!` (because `cr_target_all_nil_safe` answers "unsafe"
for the array-literal element use), and with no assertion the target is
byte-identical to CRuby but the 38-program sweep shows **22 PASS→BUILDFAIL
regressions** (every `each_slice`/`each_cons` window row needs CONCRETE
parameters). Reverted: the rung needs the shared nil-use analysis to accept the
array-literal / `sp_box([...])` element use. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,500 / DIFF 70 (0
fixable, 0 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-autosplat-nil-fill-reverted.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,500
PASS / DIFF 70 / BUILDFAIL 311 / REFUSED 7,276**; (2) the nil-use analysis
(`cr_target_all_nil_safe`) must accept an array-literal / `sp_box([...])` element
use before the auto-splat nil-fill can land (measured); (3) the regexp-error rung's
`sp_re_check_literal` unblock called from `main` before codegen (measured: the
standalone context works); (4) `uniq`/`eql?` for a class that DOES define `eql?`;
(5) the parked class-value model; (6) the boxed-container model (PARKED).

Status (iteration 566, 2026-11-03): **the regexp-error engine check — two
hypotheses disproved, still SEGFAULTS in the compiler (no source change).**
Follow-up on 565. Hypothesis 1 (wrong length: `strlen` on a node-table slice) was
re-tested with the stored length (`nt_str_len`) — still SEGFAULTS. Hypothesis 2
(the engine needs a prior successful compile / init) was tested with an ISOLATED
program linked against the same objects: it answers `valid=(null)` and then
exactly CRuby's text (`premature end of char-class: /[invalid/`), so the function
works — yet the same call at the very TOP of `codegen_program_crystal` (with a
flushed print before it) still crashes, while the C target's `re_lit_index`
reaches it successfully in the same binary. The difference is compiler PROCESS
STATE, not the call shape. Cheapest next step: a tiny `sp_re_check_literal`
helper called from `main` BEFORE codegen (reproducing the standalone context), or
diffing the engine's TLS state against the C path's first successful call. No
source change, tree at HEAD. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts unchanged: **PASS 1,500 / DIFF 70 (0 fixable, 0 rows owed) /
EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-regexp-error-engine-context.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,500
PASS / DIFF 70 / BUILDFAIL 311 / REFUSED 7,276**; (2) the regexp-error rung's
unblock is now precisely named: a `sp_re_check_literal` helper called from `main`
before codegen (the standalone context works); (3) the auto-splat nil-fill for a
block with MORE parameters than the element carries (`test_block_autosplat`'s
`triple`, measured this turn: the `splat` path destructures with Crystal's
raising form where `sp_masgn_at` is needed); (4) `uniq`/`eql?` for a class that
DOES define `eql?`; (5) the parked class-value model; (6) the boxed-container
model (PARKED).

Status (iteration 565, 2026-11-03): **RegexpError from a literal `Regexp.new`
pattern — attempted, compiler SEGFAULTS (no source change).** `test_regexp_error_catchable` and
`test_regex_posix_class` call `Regexp.new("<invalid literal>")`: CRuby raises
`RegexpError` with the engine's text (`premature end of char-class: /[invalid/`,
`invalid POSIX bracket type: /[[:bogus:]]/`) where Crystal's `Regex.new` raises
`ArgumentError` with a different message. The pattern is a compile-time constant,
so the plan was to ask the repo's own engine (`sp_re_literal_error`, which the C
backend links from `re_lit_index`) and emit a gated `class RegexpError <
Exception` plus `(raise RegexpError.new("<engine text>"))`. The arm fires (a
StringNode argument whose `content` holds the pattern), but the engine call
**SEGFAULTS the compiler** (exit 139) on both programs before any emission; the C
backend reaches the same function from its own emitter, so the engine's state is
initialised there but not on the Crystal path. Reverted. The cheapest unblock is a
small `sp_re_check_literal` helper that performs the init itself. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts unchanged: **PASS
1,500 / DIFF 70 (0 fixable, 0 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED
7,276**. Recorded in `experiments/2026-11-03-regexp-error-check-segfault.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,500
PASS / DIFF 70 / BUILDFAIL 311 / REFUSED 7,276**; (2) the regexp-error rung's
unblock — a `sp_re_check_literal` helper that initialises the engine — would close
`test_regexp_error_catchable` and `test_regex_posix_class` (both measured);
(3) `uniq`/`eql?` for a class that DOES define `eql?`; (4) the parked class-value
model; (5) the remaining `setbyte` exposures need parked models; (6) the
boxed-container model (PARKED).

Status (iteration 564, 2026-11-03): **run `20261103-152509` adopted (1,500
PASS).** The driver's delta run at the iteration-563 HEAD `67403b0d3` reports
**PASS 1,500 / DIFF 70 / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276** and
`crystal_corpus_gate.sh` reports **PASS (1,496 PASS baselined, 0 regressions)**.
Its 4 transitions are exactly iterations 559, 562 and 563
(`test_exception_nonstring_message`, `test_call_plan_renderer_result`,
`test_poly_array_readers`, `test_poly_filter_bang_stmt_block`, all DIFF→PASS). The
baseline is re-baselined IN PLACE (4 changed status rows, order and row count
unchanged) and the four stale inventory rows the run named are removed, leaving
**70 classified rows: 0 fixable, 51 structural, 19 environmental** with a clean
inventory check. HEAD equals the adopted run, so the counts read **PASS 1,500 /
DIFF 70 / BUILDFAIL 311 / REFUSED 7,276** with **0 rows owed**. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No experiment note (no source
change).

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,500
PASS / DIFF 70 / BUILDFAIL 311 / REFUSED 7,276** (no rows owed); (2) the
regexp-error family (`test_regexp_error_catchable`: `Regexp.new("[invalid")` must
raise a catchable `RegexpError`; `test_regex_posix_class`: a bogus POSIX class
name) — CRuby raises `RegexpError` with its own text where Crystal raises
`ArgumentError`; (3) `uniq`/`eql?` for a class that DOES define `eql?`; (4) the
parked class-value model; (5) the remaining `setbyte` exposures need parked
models; (6) the boxed-container model (PARKED).

Status (iteration 563, 2026-11-03): **in-place filters answer nil when nothing was
removed (1 DIFF→PASS).** `test_poly_filter_bang_stmt_block` differed on one line:
`b.reject! { … }.nil?` is true in CRuby when the block removes nothing, while
Crystal's `Array#reject!`/`select!` always answer the receiver. A helper with
`&block : T -> Bool forall T` does not compile here, so the VALUE-position
emission is inline with temps that evaluate the receiver once
(`(begin; __spa = recv; __spn = __spa.size; __spa.reject! do … end;
__spa.size == __spn ? nil : __spa; end)`), gated on `g->cur_ctx.value` plus an
array-ish/POLY receiver; the statement form keeps the plain spelling and
`delete_if`/`keep_if` (always the receiver in Ruby) are untouched. Manifest delta
is exactly one program (DIFF→PASS, byte-identical to CRuby). Its inventory row is
owed. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,500 / DIFF 70 (0 fixable, 4 rows owed) / EXITDIFF 2 / BUILDFAIL
311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-in-place-filter-nil-when-unchanged.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,500 PASS / DIFF 70 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
FOUR owed rows (`test_exception_nonstring_message`,
`test_call_plan_renderer_result`, `test_poly_array_readers`,
`test_poly_filter_bang_stmt_block`) are removed; (2) the regexp-error family
(`test_regexp_error_catchable`, `test_regex_posix_class`: CRuby raises
`RegexpError` with its own text where Crystal raises `ArgumentError`) is the next
measured seam; (3) `uniq`/`eql?` for a class that DOES define `eql?`; (4) the
parked class-value model; (5) the remaining `setbyte` exposures need parked
models; (6) the boxed-container model (PARKED).

Status (iteration 562, 2026-11-03): **`first(n)`/`last(n)` answer Ruby's
negative-count error (1 DIFF→PASS).** `test_poly_array_readers` differed on one
line: `a.first(-1)` must raise `ArgumentError("negative array size")`, where
Crystal raises `"Negative count: -1"`. Two earlier forms were measured and
rejected: a helper restricted to `Array` failed to compile for a POLY receiver
whose Crystal type is a lazy `step`/`cycle` Iterator, and an untyped helper
WITHOUT materialization regressed two baselined PASSes by answering a
`FirstIterator` object (Crystal's `Iterator#first(n)` is lazy). The landed pair
takes an untyped receiver, raises Ruby's text on a negative count and materializes
the answer (`a.first(n.to_i32).to_a`); `first`/`last` with one integer argument on
an array/obj-array/POLY/UNKNOWN receiver (not a lazy window chain) emit it with the
receiver parenthesized. Manifest delta is 21 programs, all re-run: the target goes
**DIFF→PASS** with **no regressions**. Its inventory row is owed. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,499 /
DIFF 71 (0 fixable, 3 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**.
Recorded in `experiments/2026-11-03-first-last-negative-count.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,499 PASS / DIFF 71 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
THREE owed rows (`test_exception_nonstring_message`,
`test_call_plan_renderer_result`, `test_poly_array_readers`) are removed; (2) the
regexp-error family (`test_regexp_error_catchable`,
`test_regex_posix_class`: CRuby raises `RegexpError` with its own text where
Crystal raises `ArgumentError`) is the next measured seam; (3) `uniq`/`eql?` for a
class that DOES define `eql?`; (4) the parked class-value model; (5) the remaining
`setbyte` exposures need parked models; (6) the boxed-container model (PARKED).

Status (iteration 561, 2026-11-03): **`message` on an override-less exception
answers `to_s` (latent divergence closed, no corpus move).** Iteration 559's
residual: `Exception#message` IS `#to_s`, so a class with NO `message` override
answers `to_s`; 559 covered only a class that overrides `to_s`, while a class
with neither kept Crystal's internal field — nil for a bare `raise A` where CRuby
answers the class name. The per-class rule is widened: ANY user exception class
that does not define `message` emits `def message; to_s; end` (the user's `to_s`
where there is one, otherwise 547's synthesized message/class-name fallback); a
class defining `message` keeps its own. Manifest delta is 34 programs, all re-run
through the corpus harness with **ZERO transitions** (no PASS lost, no new DIFF,
no gain), and the probe is byte-identical to CRuby. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts at HEAD unchanged: **PASS 1,498 / DIFF 72
(0 fixable, 2 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**.
Recorded in `experiments/2026-11-03-message-is-to-s-all-exceptions.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,498 PASS / DIFF 72 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
two owed rows (`test_exception_nonstring_message`,
`test_call_plan_renderer_result`) are removed; (2) `uniq`/`eql?` for a class that
DOES define `eql?` and for a non-literal receiver; (3) exception `inspect` uses
Crystal's rendering; (4) the parked class-value model; (5) the remaining
`setbyte` exposures need parked models; (6) the boxed-container model (PARKED).

Status (iteration 560, 2026-11-03): **run `20261103-143658` adopted (1,496
PASS).** The driver's delta run at the iteration-558 HEAD `bf08b173b` reports
**PASS 1,496 / DIFF 74 / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276** and
`crystal_corpus_gate.sh` reports **PASS (1,494 PASS baselined, 0 regressions)**.
Its 2 transitions are exactly iterations 554 and 557 (`test_issue_3221`,
`test_issue_2873`, both DIFF→PASS). The baseline is re-baselined IN PLACE (2
changed status rows, order and row count unchanged) and the two stale inventory
rows the run named are removed, leaving **74 classified rows: 0 fixable, 56
structural, 18 environmental** with a clean inventory check. Iteration 559's two
gains landed after the run, so HEAD expects **PASS 1,498 / DIFF 72 / BUILDFAIL
311 / REFUSED 7,276**, with the two owed rows
(`test_exception_nonstring_message`, `test_call_plan_renderer_result`). Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No experiment note (no
source change).

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,498 PASS / DIFF 72 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
two owed rows (`test_exception_nonstring_message`,
`test_call_plan_renderer_result`) are removed; (2) a program that defines
`message` on one exception while another exception with NO overrides is read
through a `TY_EXCEPTION` receiver still answers the internal field (nil) where
Ruby answers `to_s` (the class name) — the residual of 559; (3) `uniq`/`eql?` for
a class that DOES define `eql?` and for a non-literal receiver; (4) exception
`inspect`; (5) the parked class-value model; (6) the boxed-container model
(PARKED).

Status (iteration 559, 2026-11-03): **Ruby's `Exception#message` IS `#to_s`
(2 DIFF→PASS).** `test_exception_nonstring_message` differed on four lines: a
class overriding `to_s` (returning `:sym`, or `42`) must answer `message` with
that SAME value — Ruby's `rb_exc_message` calls `to_s` — while Crystal's `message`
is the internal field, so the emitted program answered the raise-time string.
Routing the `.message` READ at the call site was tried first and cannot fire: the
existing arm's global gate is off whenever ANY class defines `message` (this
program's `TM` does) and the receiver is typed `TY_EXCEPTION`, so the answering
class is not statically known. Landed per CLASS, next to iteration 547's
synthesized `to_s(io)`: an exception class that defines `to_s` but not `message`
emits `def message; to_s; end`, so both answer dynamically; a class defining
`message` keeps its own and one defining neither keeps the synthesized fallback.
Manifest delta is 5 programs, all re-run: **2 DIFF→PASS**
(`test_exception_nonstring_message`, `test_call_plan_renderer_result`) and the
three held PASSes include iteration 547's and 518's canaries. Both inventory rows
are owed. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,498 / DIFF 72 (0 fixable, 4 rows owed) / EXITDIFF 2 / BUILDFAIL
311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-exception-message-is-to-s.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,498 PASS / DIFF 72 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
FOUR owed rows (`test_issue_3221`, `test_issue_2873`,
`test_exception_nonstring_message`, `test_call_plan_renderer_result`) are
removed; (2) a class that defines only `message` and is read through a
`TY_EXCEPTION` receiver still answers the internal field (the residual of 559);
(3) `uniq`/`eql?` for a class that DOES define `eql?` and for a non-literal
receiver; (4) exception `inspect`; (5) the parked class-value model; (6) the
boxed-container model (PARKED).

Status (iteration 558, 2026-11-03): **a one-parameter pair block over a POLY
receiver (latent divergence closed, no corpus move).** Iteration 557's residual:
a ONE-parameter block over a Hash behind a POLY/UNKNOWN receiver kept the Crystal
Tuple, so Ruby's `[key, value]` rendering was wrong whenever the receiver's
static kind was not a hash. Crystal resolves the block parameter per
INSTANTIATION, so a run-time test suffices — probed with Tuple/Array/Int
instantiations (and inside `map`): `x.is_a?(Tuple) ? [x[0], x[1]] : x` compiles
for all three and the impossible branch is pruned by `is_a?` narrowing.
`cr_emit_block` now emits exactly that for the same pair-yielding method list,
gated to a POLY/UNKNOWN receiver with ONE required parameter. Manifest delta is 22
programs; all 22 were re-run through the corpus harness with **ZERO transitions**
(no PASS lost, no new DIFF, no gain), and the probe is byte-identical to CRuby.
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD
unchanged: **PASS 1,496 / DIFF 74 (0 fixable, 2 rows owed) / EXITDIFF 2 /
BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-poly-pair-block-array.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,496 PASS / DIFF 74 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
two owed rows (`test_issue_3221`, `test_issue_2873`) are removed; (2) the
`uniq`/`eql?` residual for a class that DOES define `eql?` and for a non-literal
receiver; (3) exception `inspect` still uses Crystal's rendering; (4) the parked
class-value model (builtin classes as values, `.class` comparisons); (5) the
remaining `setbyte` exposures need parked models; (6) the boxed-container model
(PARKED).

Status (iteration 557, 2026-11-03): **a one-parameter Hash block sees the pair
Array (1 DIFF→PASS).** `test_issue_2873` differed on one line:
`p h.map { |pair| pair.inspect }` answers `["[\"x\", 1]", ...]` in CRuby because a
Hash iterator yields ONE `[key, value]` Array per step, while Crystal yields a
`{key, value}` Tuple whose `inspect` renders `{"x", 1}`. The emitter bound the
single parameter straight to the Tuple (the two-parameter form already
auto-splats). In `cr_emit_block`, a block with exactly ONE required parameter over
a HASH receiver of a pair-yielding iterator (`each`, `map`/`collect`,
`select`/`filter`, `reject`, `each_pair`, `sort_by`, `min_by`, `max_by`,
`filter_map`) is now bound as a destructured Tuple and rebuilt as the Array at
the top of the body; `splat`/`widen_block` keep their own paths and
`each_value`/`each_key` are excluded. Manifest delta is exactly one program
(DIFF→PASS, byte-identical to CRuby) and the co-checked hash-block programs keep
their verdicts. Its inventory row is owed. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,496 / DIFF 74 (0
fixable, 2 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-hash-single-param-pair-array.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,496 PASS / DIFF 74 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
two owed rows (`test_issue_3221`, `test_issue_2873`) are removed; (2) the
one-parameter Hash block over a POLY/unknown receiver keeps the old Tuple
spelling — the measured residual of 557; (3) `uniq`/`eql?` for a class that DOES
define `eql?`, and for a non-literal receiver, still dedupe with `==`; (4)
exception `inspect` still uses Crystal's rendering; (5) the parked class-value
model; (6) the boxed-container model (PARKED).

Status (iteration 556, 2026-11-03): **the builtin-class VALUE surface measured and
REVERTED (no change).** Frontier item (3) (`.class` of a container value,
`test_root_constant_shadowed_by_module`) was measured twice. A probe shows the
shape is REFUSED at HEAD on the comparison line (`method 'class' is not in the
Crystal subset`), because the `.class` name shim only answers in a RENDER
context — so it is a named refusal, not a silent divergence. Attempt 1
(container literals always take the shim) had a manifest delta of ZERO programs
and turned the refused comparison into a WRONG answer
(`sp_class_of_exc([1]) == Array` answers false, Ruby answers true); attempt 2
(exempt comparison operands) only restored HEAD's refusal. Both reverted. The
correct fix is the parked class-value model (every `.class` answers
`SpClassName`, and a class constant compared against it is an `SpClassName`
too); the program also needs a class constant in a method VALUE position
(`p(C.new().j())` renders `Int` for `Integer`). No source change, gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts unchanged: **PASS
1,495 / DIFF 75 (0 fixable, 1 row owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED
7,276**. Recorded in `experiments/2026-11-03-builtin-class-value-refused.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,495 PASS / DIFF 75 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
owed `test_issue_3221` row is removed; (2) `uniq`/`eql?` for a class that DOES
define `eql?`, and for a non-literal receiver, still dedupe with `==`; (3)
exception `inspect` still uses Crystal's rendering; (4) the parked class-value
model (builtin classes as values, `.class` comparisons) is now the measured
blocker of `test_root_constant_shadowed_by_module` and the remaining
class-display rows; (5) the remaining `setbyte` exposures need parked models;
(6) the boxed-container model (PARKED).

Status (iteration 555, 2026-11-03): **run `20261103-134719` adopted (1,494
PASS).** The driver's delta run at the iteration-553 HEAD `7105d9f7f` reports
**PASS 1,494 / DIFF 76 / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276** over 9,159
programs (9 emit-changed) and `crystal_corpus_gate.sh` reports **PASS (1,490 PASS
baselined, 0 regressions)**. Its 4 transitions are exactly iterations 549–553
(`test_int_min_range_begin`, `test_class_in_collection`, `test_issue_2884`,
`test_issue_2966`, all DIFF→PASS). The baseline is re-baselined IN PLACE (4
changed status rows, order and row count unchanged) and the four stale inventory
rows the run named are removed, leaving **76 classified rows: 0 fixable, 56
structural, 20 environmental** with a clean inventory check. Iteration 554's
`rand` gain landed after the run, so HEAD expects **PASS 1,495 / DIFF 75 /
BUILDFAIL 311 / REFUSED 7,276**, with one owed row (`test_issue_3221`). Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No experiment note (no
source change).

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,495 PASS / DIFF 75 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
owed `test_issue_3221` row is removed; (2) `uniq`/`eql?` for a class that DOES
define `eql?`, and for a non-literal receiver, still dedupe with `==`; (3)
`.class` of a CONTAINER VALUE renders Crystal's generic spelling
(`Hash(SpValue, SpValue)`); (4) exception `inspect` still uses Crystal's
rendering; (5) the remaining `setbyte` exposures need parked models; (6) the
boxed-container model (PARKED).

Status (iteration 554, 2026-11-03): **`rand` over an empty integer range answers
nil (1 DIFF→PASS).** `test_issue_3221` lost its last two lines: `b = (5..2);
p rand(b)` is nil in CRuby, while Crystal raises `ArgumentError("Invalid range
for rand: 5..2")`. Measured first: CRuby answers nil for `rand(5..2)` and
`rand(5...5)`, and 5/5/–2 for `rand(5..5)`, `rand(5...6)`, `rand(-3..-1)` —
Crystal agrees on every NON-empty shape. The `rand` arm now folds a statically
EMPTY integer range to `nil` when the argument is a Range literal, directly or
through a local whose only write is one (`cr_local_single_write_value`); a
literal range has no side effect to skip. Manifest delta is exactly one program
(DIFF→PASS, byte-identical to CRuby) and two co-checked programs keep their
PASSes. Its inventory row is owed. The turn also corrected iteration 553's
residual note: `x.is_a?(TrueClass)` is already folded (`(true == false)` is
emitted) and `test_bool_is_a_true_false` is a baselined PASS. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,495 /
DIFF 75 (0 fixable, 5 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**.
Recorded in `experiments/2026-11-03-rand-empty-range.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,495 PASS / DIFF 75 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
five owed rows (`test_int_min_range_begin`, `test_class_in_collection`,
`test_issue_2884`, `test_issue_2966`, `test_issue_3221`) are removed; (2) `uniq`/
`eql?` for a class that DOES define `eql?`, and for a non-literal receiver, still
dedupe with `==`; (3) `.class` of a CONTAINER VALUE renders Crystal's generic
spelling (`Hash(SpValue, SpValue)`); (4) exception `inspect` still uses Crystal's
rendering; (5) the remaining `setbyte` exposures need parked models; (6) the
boxed-container model (PARKED).

Status (iteration 553, 2026-11-03): **`TrueClass === x` / `FalseClass === x` are
exact tests (1 DIFF→PASS).** `test_issue_2966` differed on one line:
`p(TrueClass === f)` with `f = false` answered true, because the emitter maps
BOTH `TrueClass` and `FalseClass` to Crystal's `Bool` and `Bool === x` is true for
either boolean. Measured first: Crystal's `Object#==` is defined across types
(`5 == true` is false; a `Int64 | Bool | Nil` union compares fine), so
`x == true` / `x == false` is faithful for any operand kind. The `===` arm now
emits exactly that for a `TrueClass`/`FalseClass` test (the operand is emitted
once and nil answers false, as Ruby's `===` does). Manifest delta is exactly one
program (DIFF→PASS, byte-identical to CRuby) and three co-checked class-test
programs keep their verdicts. Its inventory row is owed. Residual:
`x.is_a?(TrueClass)` takes the same Bool fold; no corpus program uses it. Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,494 / DIFF 76 (0 fixable, 4 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED
7,276**. Recorded in `experiments/2026-11-03-trueclass-eqq-exact.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,494 PASS / DIFF 76 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
four owed rows (`test_int_min_range_begin`, `test_class_in_collection`,
`test_issue_2884`, `test_issue_2966`) are removed; (2) `x.is_a?(TrueClass)` /
`instance_of?(TrueClass)` take the same Bool fold (no measured program yet);
(3) `uniq`/`eql?` for a class that DOES define `eql?`, and for a non-literal
receiver, still dedupe with `==`; (4) `.class` of a CONTAINER VALUE renders
Crystal's generic spelling (`Hash(SpValue, SpValue)`); (5) the remaining `setbyte`
exposures need parked models; (6) the boxed-container model (PARKED).

Status (iteration 552, 2026-11-03): **`uniq` on objects that override only `==`
keeps both (1 DIFF→PASS).** `test_issue_2884` differed on one line:
`[Point.new(1), Point.new(1), Point.new(2)].uniq` answers `[1, 1, 2]` in CRuby
because `Object#eql?` is IDENTITY for a class that overrides only `==`, while
`sp_uniq_eql`/`sp_eql` deduped with `==` and collapsed the pair. The first
attempt (identity fallback inside the shared `sp_eql` for Crystal `Reference`s)
was measured over all 26 changed programs and REVERTED: three baselined PASSes
became DIFF (`test_issue_3040`, `test_regexp_eql_hash_by_source`,
`test_struct_value_equality`) — Crystal `Regex` and the emitted Struct are
`Reference`s too, and a class that DEFINES `eql?` keeps its own answer. Landed at
the CALL SITE instead: `uniq` on an ARRAY LITERAL of `<UserClass>.new(...)`
calls, all one class, where the class is not a Struct/Data and defines no
`eql?`, emits the gated `sp_uniq_ident` (dedupe by `object_id`). Manifest delta is
exactly that one program (DIFF→PASS, byte-identical to CRuby) and the three
programs the reverted change had broken are PASS again. Its inventory row is
owed. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,493 / DIFF 77 (0 fixable, 3 rows owed) / EXITDIFF 2 / BUILDFAIL
311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-uniq-identity-for-eq-only-class.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,493 PASS / DIFF 77 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
three owed rows (`test_int_min_range_begin`, `test_class_in_collection`,
`test_issue_2884`) are removed; (2) `uniq`/`eql?` for a class that DOES define
`eql?`, and for a non-literal receiver, still dedupe with `==` (the measured
residual of 552); (3) `.class` of a CONTAINER VALUE renders Crystal's generic
spelling (`Hash(SpValue, SpValue)`) — the blocker of
`test_root_constant_shadowed_by_module`; (4) exception `inspect` still uses
Crystal's rendering; (5) the remaining `setbyte` exposures need parked models;
(6) the boxed-container model (PARKED).

Status (iteration 551, 2026-11-03): **run `20261103-125748` adopted (1,490
PASS).** The driver's delta run at the iteration-548 HEAD `ce6cad0d9` reports
**PASS 1,490 / DIFF 80 / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276** over 9,159
programs (9,084 verdicts reused, 75 re-run) and `crystal_corpus_gate.sh` reports
**PASS (1,485 PASS baselined, 0 regressions)**. Its 5 transitions are exactly
iterations 544–548: `test_with_index_enumerator` BUILDFAIL→PASS and four
DIFF→PASS (`test_enumerator_with_index_gc`, `test_dir_handle_objects`,
`test_exception_interpolated_user_to_s`,
`test_class_named_like_builtin_module_path`). The baseline is re-baselined IN
PLACE (5 changed status rows, order and row count unchanged) and the four stale
inventory rows the run named are removed, leaving **80 classified rows: 0
fixable, 60 structural, 20 environmental** with a clean inventory check.
Iterations 549 and 550 landed after the run, so HEAD expects **PASS 1,492 / DIFF
78 / BUILDFAIL 311 / REFUSED 7,276**, with the two owed rows
(`test_int_min_range_begin`, `test_class_in_collection`). Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). No experiment note (no source change).

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,492 PASS / DIFF 78 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
two owed rows (`test_int_min_range_begin`, `test_class_in_collection`) are
removed; (2) `.class` of a CONTAINER VALUE renders Crystal's generic spelling
(`Hash(SpValue, SpValue)`), the measured blocker of
`test_root_constant_shadowed_by_module`; (3) exception `inspect` still uses
Crystal's rendering; (4) the remaining `setbyte` exposures need parked models;
(5) the boxed-container model (PARKED); (6) union dispatch — the emitted-member
list.

Status (iteration 550, 2026-11-03): **a builtin class constant stored in a
literal is a class value (1 DIFF→PASS).** `test_class_in_collection` differed on
six lines: a class constant in a container was spelled with Crystal's TYPE
(`Int`, `Array(T)`, `Hash(SpValue, SpValue)`), so the container held metaclasses
that render Crystal's names where Ruby prints `Integer`/`Array`/`Hash`. Measured
first: `{ "a" => String }` already rendered "String" (same spelling in both), so
only the differently-spelled names diverged — the fix is the STORED VALUE, not
the render site. `cr_is_builtin_class_name` adds the Ruby core CLASS names (a
user class of the same name wins), complementing `cr_core_class_name`, and a
class constant that is an ARRAY element or a hash VALUE (the parent map decides;
a hash KEY is excluded because a shim there would need Ruby's
`Class#hash`/`#eql?`) is emitted as `SpClassName.new("<Ruby name>")` — the
existing class-value shim, so storage, rendering and equality keep Ruby's name.
Manifest delta is exactly one program (DIFF→PASS, byte-identical to CRuby) and
three co-checked class-value programs keep their verdicts. Its inventory row is
owed. Residual: `test_root_constant_shadowed_by_module` keeps its DIFF on
`.class` of a CONTAINER VALUE (a raw Crystal `.class` renders
`Hash(SpValue, SpValue)`). Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,492 / DIFF 78 (0 fixable, 6 rows owed) /
EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-builtin-class-value-in-literal.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,492 PASS / DIFF 78 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
SIX owed rows are removed; (2) `.class` of a CONTAINER VALUE renders Crystal's
generic spelling (`Hash(SpValue, SpValue)`) — the measured blocker of
`test_root_constant_shadowed_by_module`; (3) exception `inspect` still uses
Crystal's rendering; (4) the remaining `setbyte` exposures need parked models;
(5) the boxed-container model (PARKED); (6) union dispatch — the emitted-member
list.

Status (iteration 549, 2026-11-03): **`String#[range]` is the nilable read
(1 DIFF→PASS).** `test_int_min_range_begin` died with Crystal's `IndexError` at
`p s[(m..)]` (`s = "abcdef"`, `m = -2**63`): Ruby answers nil when a String
slice's range starts outside `[-len, len]`, and Crystal's `String#[]?` with a
Range agrees on all six probed shapes, while `[]` raises. The emitter already
widened the RANGE-index read for ARRAY receivers under `nil_ok`; String receivers
were excluded, so a print-position String slice kept the raising form. The same
rule now covers `TY_STRING`/`TY_STRBUF` with a Range index (a nil-intolerant use
keeps the raising `[]`, the array rule's discipline). Manifest delta is 6
programs; all were re-run and the only transition is the target (DIFF→PASS,
byte-identical to CRuby), **0 regressions**. Its inventory row is owed. The two
remaining class-rendering DIFFs were examined and need the parked builtin-class
VALUE surface (a class constant stored in a container), not a render rewrite.
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,491 / DIFF 79 (0 fixable, 5 rows owed) / EXITDIFF 2 / BUILDFAIL 311 /
REFUSED 7,276**. Recorded in
`experiments/2026-11-03-string-range-nilable-read.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,491 PASS / DIFF 79 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
FIVE owed rows (`test_enumerator_with_index_gc`, `test_dir_handle_objects`,
`test_exception_interpolated_user_to_s`,
`test_class_named_like_builtin_module_path`, `test_int_min_range_begin`) are
removed; (2) the builtin-class VALUE surface (a class constant stored in a
Hash/Array literal becomes `SpClassName`; `.class` on a container value renders
the Ruby name) would close `test_class_in_collection` and
`test_root_constant_shadowed_by_module` — measured this turn as the blocker;
(3) exception `inspect` still uses Crystal's rendering; (4) the remaining
`setbyte` exposures need parked models; (5) the boxed-container model (PARKED);
(6) union dispatch — the emitted-member list.

Status (iteration 548, 2026-11-03): **`.class` on a BUILTIN module answers
Module (1 DIFF→PASS).** `test_class_named_like_builtin_module_path` differed on
one line: `puts Comparable.class` is Module in CRuby and Class in the emitted
program. A USER module already rendered Module (`comp_class_is_module`), but a
BUILTIN module constant fell through to `sp_class_of_exc(Comparable)`, whose
`sp_ruby_class_name` reads `Comparable.class.name` — Crystal spells a module's
metaclass "Class". A `cr_builtin_module_name` table now answers
`SpClassName.new("Module")` for the names that are modules in BOTH languages
(`Comparable`, `Enumerable`, `Math`, `GC`, `Process`, `Signal`, each verified to
compile in a value position); a user class of the same name still wins. Ruby
modules that are not Crystal identifiers (`Kernel`, `FileTest`, `Marshal`, ...)
stay out: they do not build in a value position today, so answering Module there
would be an unmeasured change. Manifest delta is exactly that one program
(DIFF→PASS, byte-identical to CRuby) and the three co-checked class-rendering
programs keep their verdicts. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,490 / DIFF 80 (0 fixable, 4 rows owed) /
EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-builtin-module-class.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,490 PASS / DIFF 80 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
FOUR owed rows (`test_enumerator_with_index_gc`, `test_dir_handle_objects`,
`test_exception_interpolated_user_to_s`, `test_class_named_like_builtin_module_path`)
are removed; (2) the two remaining class-rendering DIFFs
(`test_class_in_collection`, `test_root_constant_shadowed_by_module`) need the
BUILTIN-class VALUE surface (`Integer` prints `Int`, `Array` prints `Array(T)`);
(3) exception `inspect` still uses Crystal's rendering (not a measured corpus
gain); (4) the remaining `setbyte` exposures need parked models; (5) the
boxed-container model (PARKED); (6) union dispatch — the emitted-member list.

Status (iteration 547, 2026-11-03): **exception `to_s` reads the INTERNAL message
(1 DIFF→PASS).** `test_exception_interpolated_user_to_s` differed on one line: a
class that overrides only `message` keeps Ruby's DEFAULT `to_s`, and
`Exception#to_s` reads the exception's INTERNAL message (nil → the receiver's
class name), where Crystal's `Exception#to_s(io)` dispatches to the overridable
`message` and printed "msg". A user exception class whose EMITTED superclass is
the builtin exception base (`cr_emitted_parent < 0 && cr_exception_superclass !=
NULL`) and that has no `to_s` of its own now gets a synthesized `to_s(io)` reading
`@message` directly and falling back to `sp_ruby_class_name(self)` on nil
(`nil?`, not `empty?`, so an explicit `""` stays empty); subclasses inherit it and
the fallback name is the receiver's. Manifest delta is 39 programs (every emitted
user exception class without its own `to_s`); all 39 were re-run through the
corpus harness and the only transition is the target (DIFF→PASS, byte-identical
to CRuby), **0 regressions**. Its inventory row is owed. Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,489 / DIFF 81 (0
fixable, 3 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-exception-to-s-internal-message.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,489 PASS / DIFF 81 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
THREE owed rows (`test_enumerator_with_index_gc`, `test_dir_handle_objects`,
`test_exception_interpolated_user_to_s`) are removed; (2) exception `inspect`
still uses Crystal's rendering and `Exception#message` keeps iteration 514/518's
global gate — neither is a measured corpus gain; (3) the remaining `setbyte`
exposures (`test_invalid_utf8_split_one_and_setbyte`,
`test_embedded_nul_promoted_handle`) need parked models; (4) the boxed-container
model (PARKED, blocking both container families and the whole `index_op_write`
poly bucket); (5) union dispatch — the emitted-member list; (6) class-value `new`
(PARKED).

Status (iteration 546, 2026-11-03): **`Dir#entries`/`#children` rewind first
(1 DIFF→PASS).** `test_dir_handle_objects` differed on one line: after
`d2.each_child { }`, `d2.entries` answers `[]` where CRuby answers the whole
listing. Measured both ways: Ruby's `Dir#entries`/`#children` REWIND the handle
before reading (complete even at EOF, position ends at EOF), while Crystal's read
from the CURRENT position and answer nothing after an `each`; Ruby's `Dir#each`/
`#read` keep the current position and stay untouched. An arm for
`entries`/`children` on a `TY_DIR` receiver now evaluates the handle once into a
temp and rewinds first. Manifest delta is exactly that one program (DIFF→PASS,
byte-identical to CRuby); its inventory row is owed to the next adoption. Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,488 / DIFF 82 (0 fixable, 2 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED
7,276**. Recorded in `experiments/2026-11-03-dir-entries-rewind.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,488 PASS / DIFF 82 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
TWO owed rows (`test_enumerator_with_index_gc`, `test_dir_handle_objects`) are
removed; (2) the exception `to_s`/interpolation of a class that overrides only
`message` (`test_exception_interpolated_user_to_s`: CRuby answers the CLASS NAME
because `Exception#to_s` reads the internal message, while the emitted Crystal
`to_s` dispatches to the overridable `message`) is the next measured seam — it
needs the user `message` emitted under a non-overriding name; (3) the remaining
`setbyte` exposures (`test_invalid_utf8_split_one_and_setbyte`,
`test_embedded_nul_promoted_handle`) need parked models; (4) the boxed-container
model (PARKED, blocking both container families and the whole `index_op_write`
poly bucket); (5) union dispatch — the emitted-member list; (6) class-value `new`
(PARKED).

Status (iteration 545, 2026-11-03): **run `20261103-110723` adopted (1,485
PASS).** The driver's full run at the iteration-543 HEAD `212f3b06b` reports
**PASS 1,485 / DIFF 84 / EXITDIFF 2 / BUILDFAIL 312 / REFUSED 7,276** over 9,159
programs and `crystal_corpus_gate.sh` reports **PASS (1,475 PASS baselined, 0
regressions)** against the previous baseline. Its 14 transitions are exactly
iterations 534–543: nine gains (4 BUILDFAIL→PASS, 5 REFUSED→PASS, 1 DIFF→PASS)
and four REFUSED→BUILDFAIL exposures from the `setbyte` rung. The baseline is
re-baselined IN PLACE (14 changed status rows, order and row count unchanged) and
the stale `test_poly_enumerator_size` inventory row is removed, leaving **84
classified rows: 0 fixable, 63 structural, 21 environmental** with a clean
inventory check. Iteration 544's two gains landed after the run, so HEAD expects
**PASS 1,487 / DIFF 83 / BUILDFAIL 311 / REFUSED 7,276**, with
`test_enumerator_with_index_gc`'s inventory row owed to the next adoption. Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No experiment note (no
source change).

Next item, evidence-ordered: (1) the driver's next full run should confirm
**1,487 PASS / DIFF 83 / BUILDFAIL 311 / REFUSED 7,276**, and at that adoption the
owed `test_enumerator_with_index_gc` row is removed; (2) `select`/`reject` on a
blockless pair chain stay lazy (Ruby answers an Array of pair ARRAYS — the
measured residual of iteration 544); (3) the remaining `setbyte` exposure
`test_invalid_utf8_split_one_and_setbyte` needs `SpStr#split` plus the
invalid-UTF-8 rule (parked), and `test_embedded_nul_promoted_handle` the parked
immutable-String mutability model; (4) the boxed-container model (PARKED,
blocking both container families and the whole `index_op_write` poly bucket);
(5) union dispatch — the emitted-member list; (6) class-value `new` (PARKED).

Status (iteration 544, 2026-11-03): **the pair-Enumerator family (2 PASS).**
Three measured pieces. (1) Crystal's `*_with_index` yields its index as Int32
while Ruby's index is an Integer and the analyzer types the block parameter
`TY_INT`; the mismatch shows wherever the Crystal type is inferred (`a << [x, i]`
into a pinned `Array(Array(Int64))` becomes `Array(Int32 | Int64)` and hits
`sp_store_any` with `Array(SpValue)`). `cr_emit_block` now binds the second
parameter of a 2-parameter `each_with_index`/`with_index` block as `__spwiN` and
opens the body with `i = __spwiN.to_i64` — 35 programs re-emitted, and a corpus
run over exactly those programs against the adopted baseline gives **0
transitions**. (2) A blockless pair chain in VALUE position that is not another
call's receiver (checked with `g->parent`) is Ruby's MATERIALIZED `Enumerator`
(`Enumerator.new(arr.each_with_index(off).map { |x, i| [x, i.to_i64] }.to_a)`):
`size` is the pair count and `peek`/`rewind` exist, where the lazy Iterator
answers a remaining count and has no peek. Chains (`.to_a`, `.map { }`) keep the
lazy spelling because a Tuple auto-splats in a later block. (3) `Enumerator#map`
is EAGER: a `map`/`collect` block on a blockless pair chain now emits the chain,
the block and `.to_a`. Measured over all 37 changed programs:
`test_with_index_enumerator` **BUILDFAIL→PASS** and
`test_enumerator_with_index_gc` **DIFF→PASS**, 0 regressions. Both inventory rows
are owed to the next adoption. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,487 / DIFF 83 (0 fixable, 2 rows owed) /
EXITDIFF 2 / BUILDFAIL 313 / REFUSED 7,274**. Recorded in
`experiments/2026-11-03-pair-enumerator-family.md`.

Next item, evidence-ordered: (1) the driver must RE-RUN (the `20261103-000556`
artifacts are unusable) and confirm **1,487 PASS / DIFF 83 / BUILDFAIL 313 /
REFUSED 7,274**, and at that adoption the TWO owed inventory rows
(`test_poly_enumerator_size`, `test_enumerator_with_index_gc`) are removed;
(2) `select`/`reject` on a blockless pair chain stay lazy (Ruby answers an Array
of pair ARRAYS — the measured residual of this rung); (3) the remaining `setbyte`
exposure `test_invalid_utf8_split_one_and_setbyte` needs `SpStr#split` plus the
invalid-UTF-8 rule (parked); (4) the boxed-container model (PARKED, blocking both
container families and the whole `index_op_write` poly bucket); (5) union
dispatch — the emitted-member list; (6) class-value `new` (PARKED).

Status (iteration 543, 2026-11-03): **`Enumerator#size` counts the whole
collection (1 DIFF→PASS).** `test_poly_enumerator_size` differed on one line:
`f = [1,2,3].each` then `f.size` answers 2 after one `next` in the emitted
program (Crystal's lazy `Iterator#size` counts what is LEFT) where CRuby answers
3. Ruby's `Enumerator#size` is the collection's size at any point of the walk.
A `size`/`length` arm now traces the receiver: a LOCAL whose single write in
scope is a blockless `each` (`cr_local_single_write_value`) answers the SOURCE
collection's size; the source must be side-effect free (a single-write local, an
ivar read, an array literal or a constant) because it is re-evaluated, and
Range/String receivers stay out. Manifest delta is exactly that one program
(DIFF→PASS, byte-identical to CRuby); its inventory row is owed to the next
adoption. Two neighbouring attempts were measured and REVERTED: materializing the
blockless pair Enumerator (it works, but `test_with_index_enumerator` then fails
on a pre-existing block-index typing bug — Crystal's `each_with_index` index is
`Int32` while the analyzer types it `Integer`, so `a << [x, i]` into a pinned
`Array(Array(Int64))` hits `sp_store_any`; reproduced without the change) and the
SpStr marking fixpoint (no measured program needs it). The fresh build-fail
survey over all 306 baselined BUILDFAILs at this HEAD reports 305 (iteration 538's
`test_rescue_arms_share_a_name` is PASS now), no cluster larger than 2. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,485 /
DIFF 84 (0 fixable, 1 row owed) / EXITDIFF 2 / BUILDFAIL 314 / REFUSED 7,274**.
Recorded in `experiments/2026-11-03-enumerator-size-whole-collection.md`.

Next item, evidence-ordered: (1) the driver must RE-RUN (the `20261103-000556`
artifacts are unusable) and confirm **1,485 PASS / DIFF 84 / BUILDFAIL 314 /
REFUSED 7,274**, and at that adoption the owed
`test_poly_enumerator_size` inventory row is removed; (2) the block-index typing
bug (`each_with_index`'s index is `Int32`, the analyzer says `Integer`) now blocks
both `test_with_index_enumerator` and any pinned `a << [x, i]` store — the emitter
would need the index bound as `Int64`; (3) the remaining `setbyte` exposure
`test_invalid_utf8_split_one_and_setbyte` needs `SpStr#split` plus the
invalid-UTF-8 rule (parked); (4) the boxed-container model (PARKED, blocking both
container families and the whole `index_op_write` poly bucket); (5) union dispatch
— the emitted-member list; (6) class-value `new` (PARKED).

Status (iteration 542, 2026-11-03): **a reader of a mutable-string ivar marks a
String parameter (1 REFUSED→PASS).** `test_self_new_pins_its_own_class` failed on
`Ctx.new(h.buf, 1, 2)` (`Ctx#initialize(buf : String)` given `String | SpStr`).
Copying at the call site would be wrong — Ruby keeps the live handle and the
program asserts it (`w.poke(0, 66)` visible through `ctx.peek(0)`) — so the
parameter must carry the union. The parameter marking's `cr_scan_is_spstr` knew
`+@`/`dup`/`+`/`String.new`/`spstr_returns` but not a reader of a mutable-string
ivar, and the emission-time twin reads `spstr_ivars`, which the scan fills after
its call-site walk. Landed a scan-time pair instead of reordering:
`cr_scan_ivar_written_spstr` walks the ivar's own write nodes in the receiver's
class chain (the forwarding constructor `@buf = buf` is answered from the
call-site walk's source order) and `cr_scan_call_returns_spstr_ivar` accepts a
declared reader or a hand-written single-ivar body. The parameter and ivar become
`String | SpStr`; the program BUILDS and is byte-identical to CRuby. Manifest
delta is exactly that one program (REFUSED→PASS) and four co-checked `SpStr`
programs hold. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,484 / DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 314 /
REFUSED 7,274**. Recorded in
`experiments/2026-11-03-spstr-reader-param-marking.md`.

Next item, evidence-ordered: (1) the driver must RE-RUN (the `20261103-000556`
artifacts are unusable) and confirm **1,484 PASS / DIFF 85 / BUILDFAIL 314 /
REFUSED 7,274**; (2) the remaining `setbyte` exposure
`test_invalid_utf8_split_one_and_setbyte` needs `SpStr#split` plus the
invalid-UTF-8 `ArgumentError` rule (parked); (3) make the SpStr call-site marking
a real FIXPOINT (measured as not needed by any corpus program yet, but it removes
the source-order dependence the 542 rung carries); (4) the boxed-container model
(PARKED, blocking both container families and the whole `index_op_write` poly
bucket); (5) union dispatch — the emitted-member list; (6) class-value `new`
(PARKED); (7) `test_embedded_nul_promoted_handle` needs the immutable-String
mutability model (`*`/`+`/`pack` results).

Status (iteration 541, 2026-11-03): **`**=` on a Float element carrier
(1 REFUSED→PASS).** `test_index_op_write_int_operand_float_elem` was refused at
`@v[2] **= d` on an `Array(Float64)` field: a concrete carrier and a single
index, but `**` was outside the compound-assignment operator list. Two
neighbouring frontier items were MEASURED and rejected first: (1) the `Packed`
rename plus `bytes` on a `String | SpStr` receiver turns
`test_embedded_nul_promoted_handle` BUILDFAIL→DIFF (its `"\0" * 8` is a plain
immutable String, so the receiver reaches the generic SpStr arm and no-ops — the
parked immutable-String mutability model), so both pieces were reverted; (2) the
rest of the `index_op_write` bucket has a receiver the analyzer types TY_POLY
(instrumented), i.e. the boxed-container rung. The landed operator arm claims
`**` ONLY for a `TY_FLOAT_ARRAY` receiver (Ruby's and Crystal's `Float#**` are
the same double-precision power); an INTEGER carrier keeps the refusal because
`1 << 63` / `2 ** 64` are Bignums in Ruby and wrap or raise in Crystal's Int64.
Manifest delta is exactly the one program, which goes REFUSED→PASS; the two
co-checked shape siblings hold. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,483 / DIFF 85 (0 fixable) / EXITDIFF 2 /
BUILDFAIL 314 / REFUSED 7,275**. Recorded in
`experiments/2026-11-03-float-index-pow-assign.md`.

Next item, evidence-ordered: (1) the driver must RE-RUN (the `20261103-000556`
artifacts are unusable) and confirm **1,483 PASS / DIFF 85 / BUILDFAIL 314 /
REFUSED 7,275**; (2) the two remaining `setbyte` build exposures need the parked
models — `test_embedded_nul_promoted_handle` the immutable-String mutability
model (`*`/`+`/`pack` results) and `test_invalid_utf8_split_one_and_setbyte` the
invalid-UTF-8 `ArgumentError` rule; (3) `test_self_new_pins_its_own_class` (a
constructor parameter given a `String | SpStr`) needs the scan-time reader
evidence in the SpStr parameter marking; (4) the boxed-container model (PARKED,
blocking both container families and the whole `index_op_write` poly bucket);
(5) union dispatch — the emitted-member list; (6) class-value `new` (PARKED).

Status (iteration 540, 2026-11-03): **a mutable String hash key is passed by
value (1 REFUSED→PASS).** Iteration 539's `setbyte` rung exposed
`test_hash_key_mutate_rehash` as `Hash(String, Int64)#[]= given SpStr`. Ruby's
`Hash#[]=` duplicates and FREEZES a String key and every lookup compares by
content, so a key mutated afterwards is stored as the snapshot taken at the
store — `(key).to_s` is exactly Ruby's key, not a lossy copy. Measured first by
hand-patching the emitted `.cr`: it builds and is byte-identical to CRuby,
including the `replace`-then-store section and the cached-hit loop. Landed:
`cr_str_keyed_hash(TyKind)` names the kinds spelled `Hash(String, V)`
(`TY_STR_INT_HASH`, `TY_STR_STR_HASH`, `TY_STR_POLY_HASH`) and the index READ and
STORE sites pass a definite `SpStr` key by value; the boxed `box_key` spellings
are untouched. Manifest delta is exactly ONE program (REFUSED→PASS); the four
co-checked programs hold. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,482 / DIFF 85 (0 fixable) / EXITDIFF 2 /
BUILDFAIL 314 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-hash-key-mutable-string-snapshot.md`.

Next item, evidence-ordered: (1) the driver must RE-RUN (the `20261103-000556`
artifacts are unusable) and confirm **1,482 PASS / DIFF 85 / BUILDFAIL 314 /
REFUSED 7,276**; (2) the three remaining `setbyte` build exposures —
`test_invalid_utf8_split_one_and_setbyte` (`SpStr#split`),
`test_embedded_nul_promoted_handle` (a user class named `Packed`, then `bytes` on
a `String | SpStr` union) and `test_self_new_pins_its_own_class` (a constructor
parameter given a `String | SpStr`) — each is one seam; (3) the boxed-container
model (PARKED, blocking both container families); (4) union dispatch — the
emitted-member list; (5) the ivar gap residual; (6) class-value `new` (PARKED).

Status (iteration 539, 2026-11-03): **`String#setbyte` on the mutable-String
model (2 REFUSED→PASS).** The verbatim sole-obstacle survey at HEAD put
`setbyte` at a 10-program sole-obstacle bucket, and the whole 15-program family is
the mutable-String representation. Ruby's rules were probed first (the write is
`v`'s LOW BYTE, the answer is the ARGUMENT, a negative index counts from the end,
the `IndexError` text names the ORIGINAL index, and the length is the byte SIZE,
so a NUL-prefixed buffer works). A narrow gate (definite `SpStr` only) was
measured first and gave **0 PASS** — most receivers are typed `String | SpStr`
(an ivar read, an `attr_reader` result, an `Array#pack` result, a `+` result). The
landed form is a gated `sp_str_setbyte(s : SpStr, …)` (seek in the `SpStr`'s
`IO::Memory`, write the byte, restore the position) plus a generic overload that
writes only when the runtime value `is_a?(SpStr)` (the defensive arm
`sp_mut_shovel`/`sp_mut_concat` already have), and
`cr_local_write_is_spstr_reader` (a local whose single write is a call that may
answer the mutable handle — `b = h.buf`). Manifest delta is exactly six programs,
all REFUSED at the baseline: **2 REFUSED→PASS** (`test_reader_read_only_no_copy`,
`test_setbyte_handle_in_place`) and 4 REFUSED→BUILDFAIL exposures. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,481 /
DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 314 / REFUSED 7,277**. The 9
remaining `setbyte` refusals have a plain immutable String receiver (a literal, a
`+`/`pack` result, a multi-write local) — the parked immutable-String mutability
model. Recorded in `experiments/2026-11-03-setbyte-mutable-string.md`.

Next item, evidence-ordered: (1) the driver must RE-RUN (the `20261103-000556`
artifacts are unusable) and confirm **1,481 PASS / DIFF 85 / BUILDFAIL 314 /
REFUSED 7,277**; (2) the four `setbyte` build exposures are each one seam
(`SpStr#split`, a mutable-String Hash key, a `Packed` annotation, the self-new
class pin) — the mutable-String method surface; (3) the boxed-container model
(PARKED, blocking both container families); (4) union dispatch — the
emitted-member list, needed by `IO#readpartial`, map/each-on-a-union and the
class-value singletons; (5) the ivar gap residual; (6) class-value `new` /
`Class#allocate` (PARKED).

Status (iteration 538, 2026-11-03): **a rescue variable shared by two clauses
asserts at its message read (1 BUILDFAIL→PASS).** `test_rescue_arms_share_a_name`
binds the same name in two rescue clauses; they share one Crystal local typed
`T?`, so the emitted `(e).message` did not compile (the analyzer says
TY_EXCEPTION and the local is not in `nilable_locals`). `cr_emit_rescue` now
records the names bound by MORE THAN ONE clause of the same chain
(`g->dup_rescue`) and the exception `message`/`to_s` arm asserts `.not_nil!`
exactly for those — the arm that runs HAS bound the variable. Manifest delta
exactly one program; over all 93 `*rescue*` corpus programs **1 BUILDFAIL→PASS, 0
regressions**. CORPUS NOTE: the driver's run `20261103-000556` is CORRUPTED —
`results.txt`, `corpus-gate.txt`, `delta-run.log` and `meta.tsv` are all 0 bytes
(the server restarted while it was working), although `COMPLETE` exists and the
driver log line records PASS 1,478 / BUILDFAIL 311 / DIFF 85 / EXITDIFF 2 /
REFUSED 7,283. It is NOT adopted; the next driver run must produce a usable
`results.txt`, and it should then confirm **1,479 PASS / DIFF 85 / BUILDFAIL 310 /
REFUSED 7,283**. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-03-shared-rescue-var-message-assert.md`.

Next item, evidence-ordered: (1) the driver must RE-RUN (the `20261103-000556`
artifacts are unusable) and confirm **1,479 PASS / DIFF 85 / BUILDFAIL 310 /
REFUSED 7,283**; (2) the boxed-container model (PARKED, now blocking both
container families); (3) union dispatch — the emitted-member list, needed by
`IO#readpartial`, map/each-on-a-union and the class-value singletons; (4) the ivar
gap residual; (5) class-value `new` / `Class#allocate` (PARKED).

Status (iteration 537, 2026-11-03): **the array twin of the widened-parameter
call site measured and REVERTED (no source change).** The array half of 534's
rung (`Array(Int64)#push given String`): the call-site scan was extended to
`TY_POLY_ARRAY` parameters whose callee body pushes into them, emitting
`[sp_box(e), …]` and pinning a literal-backed local into `poly_arrays`. Manifest
delta 2 programs and BOTH stay BUILDFAIL: instrumenting the parameter shows
`f(o) = o.push("Z")` has two call sites with different array kinds, so it collapses
to the poly SCALAR (`ptype=poly`) — the scan's gate skips it, and even a boxed
argument would not compile because the body's `o.push("Z")` is emitted raw. Only
single-kind parameters box and none makes its program pass. Reverted; `BLOCKERS.md`
now carries the array side of the boxed-container row (one emitted spelling per
widened parameter, body pushes routed through `sp_store_any`). Gate green
(`JOBS=12`). Counts unchanged: **PASS 1,478 / DIFF 85 (0 fixable) / EXITDIFF 2 /
BUILDFAIL 311 / REFUSED 7,283**. Recorded in
`experiments/2026-11-03-array-twin-widened-param-measured.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,478
PASS / DIFF 85 / BUILDFAIL 311 / REFUSED 7,283**; (2) the boxed-container model is
now the blocking premise of BOTH container families (hash: mono-spelling and
boxed stores; array: the same plus raw body pushes) and is PARKED in BLOCKERS with
its cheapest prototype; (3) union dispatch (the emitted-member list) — needed by
`IO#readpartial`, the map/each-on-a-union family and the class-value singletons;
(4) the ivar gap residual; (5) `Class#allocate`/class-value `new` (PARKED, needs
class objects).

Status (iteration 536, 2026-11-02): **IO readiness (2 BUILDFAIL→PASS).**
`test_handle_nil_equality` (`r.wait_readable(0)`) and `test_io_pipe_sync_write`
(`IO.select([r], nil, nil, 0)`) needed Ruby's `io/wait` API, which Crystal has no
binding for. Measured first: Crystal's `LibC` does not bind `poll`, and the bound
`select(2)` path with a hand-built `FdSet` returned 0 on a pipe that already held
a byte (silently never readable); a hand-written `poll(2)` binding (reopening
`lib LibC` with an 8-byte `PollFd`) answers POLLIN exactly like CRuby. Landed, all
conditional: the poll binding + `sp_io_readable`/`sp_io_wait_readable`/
`sp_io_select` (`uses_io_wait`); the `wait_readable` and `IO.select(reads, nil,
nil, t)` arms; `cr_value_maybe_nil` plus a `nilable_locals` pin for their results
(the analyzer types them UNKNOWN, which the general rule excludes); `eql?`/
`equal?` on a NILABLE receiver through `sp_eql`/`sp_ident`; and
`cr_recv_is_io_pipe_element` (`pair = IO.pipe; w = pair[1]`) so `sync`/`write` take
the existing IO arms. A BROADER `write` arm was measured first and broke
`test_share_strings_class_value_builtin_io` (a block parameter over a mixed list
whose user classes have their own `write`), so the predicate is the pipe-tuple
shape only. Manifest delta 5 programs (the two targets PASS, three verdicts
held); over all 828 IO-named programs only `test_io_pipe_sync_write` moved, no
regressions. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts
at HEAD: **PASS 1,478 / DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 311 /
REFUSED 7,283**. Recorded in
`experiments/2026-11-02-io-readiness-wait-readable-select.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,478
PASS / DIFF 85 / BUILDFAIL 311 / REFUSED 7,283**; (2) `IO#readpartial`
(`test_io_readpartial_negative_length`) is now one shim away but that program's
`io = cond ? r : 1` union still needs union dispatch; (3) the boxed-container
model (PARKED in BLOCKERS, the blocking premise of the whole hash family);
(4) the ivar gap residual; (5) class-value `new` / `Class#allocate` (PARKED,
needs class objects).

Status (iteration 535, 2026-11-02): **the boxed-hash single spelling measured and
REVERTED (no source change).** STATE's item (2) was the two programs iteration
534's lifted refusal exposed. Three things were measured. (1) Why 534's call-site
scan skipped them: their hash parameter is `TY_POLY` (the poly SCALAR a parameter
collapses to when its call sites disagree — one boxed `{}`, one concrete
literal), not `TY_POLY_POLY_HASH`; extending the scan to `TY_POLY` makes
`test/hash_one_class_values_param` BUILD where it was a BUILDFAIL, but it then
crashes at run time: `n = env["n"]` is an `SpValue` for the boxed instantiation
while `sp_add_any(n, 1_i64)` matches only the generic overload and raises.
(2) Boxing the operand fixes that instantiation and breaks the concrete one — the
body is emitted ONCE and monomorphized per call site, and a union receiver must
keep its raw operand (that dispatch is what makes Ruby's per-kind answer work), so
the two cannot share a spelling. (3) The natural honest refusal ("a boxed value
stored into a typed Hash") cannot fire: the value node is not an SpValue
expression — the emitter boxes it because ANOTHER call site's carrier is boxed.
Reverted; `BLOCKERS.md` carries the row with the cheapest unblock (one emitted
spelling per poly-hash parameter: annotate `Hash(SpValue, SpValue)` and box every
call site — the parked boxed-container model). Gate green (`JOBS=12`). Counts at
HEAD unchanged: **PASS 1,476 / DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 313 /
REFUSED 7,283**. Recorded in
`experiments/2026-11-02-boxed-hash-single-spelling-measured.md`.

Next item, evidence-ordered: (1) the driver's next full run should confirm **1,476
PASS / DIFF 85 / BUILDFAIL 313 / REFUSED 7,283**; (2) the boxed-container model
above is now the blocking premise of the whole hash family and is PARKED in
BLOCKERS with its cheapest prototype; (3) the ivar gap residual (a second write
to a gap ivar; a caller consuming the widened answer concretely); (4) the
syscall/class-value singleton rungs (`IO#readpartial`, `wait_readable`,
class-value `new`); (5) `Array(Int64)#push` given a String
(`test_push_through_boxed_param_into_literal`) — the array twin of the boxed-store
seam, same model blocker.

Status (iteration 534, 2026-11-02): **the caller's hash takes the boxed spelling
from the callee's store (1 BUILDFAIL→PASS).** Iteration 532 refused a concrete
hash argument handed to a parameter that stores foreign kinds; this implements
the translation instead. Measured first: the analyzer's own evidence does not
separate the two shapes (a storing parameter and a merely-reading one are both
`TY_POLY_POLY_HASH` with `push_widened` clear), so the gate is the callee BODY.
`cr_scan_hash_arg_boxing` resolves each call's callee, and for an argument whose
parameter is `TY_POLY_POLY_HASH` AND is stored into by the callee
(`cr_callee_stores_into_param`) marks the argument's boxed spelling: a non-empty
hash literal joins `hash_box_lits`; a local whose every write is one joins
`hash_box_locals` and the `poly_hashes` pin (its stores box key/value, its index
reads box the key). The literal arm emits `{ sp_box(k) => sp_box(v), … }` — the
caller's hash object, so the callee's stores stay visible. 532's refusal is
removed (its premise no longer holds). Manifest delta 5 programs; over all 587
hash-named programs: **1 BUILDFAIL→PASS** and the two 532 refusals return to
BUILDFAIL at their real next seam (so BUILDFAIL 312→313 while PASS +1). Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,476 / DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 313 / REFUSED 7,283**.
Recorded in `experiments/2026-11-02-caller-hash-boxed-from-store-evidence.md`.

Next item, evidence-ordered: (1) the driver's next full run must confirm **1,476
PASS / DIFF 85 / BUILDFAIL 313 / REFUSED 7,283**; (2) the two programs the lifted
refusal exposed fail on a BOXED VALUE stored into a typed hash
(`Hash(Symbol, Int64)#[]=` given `Sp_Box`) and on `Array(Int64)#push` given a
String — the boxed-element store seams, each now a concrete next rung; (3) the
method-answer / mixed-write arguments of the hash family cannot be boxed here (a
method's return spelling is its own decision) and stay BUILDFAILs; (4) the ivar
gap residual; (5) the syscall/class-value singleton rungs (`IO#readpartial`,
`wait_readable`, class-value `new`).

Status (iteration 533, 2026-11-02): **run `20261102-230352` adopted (1,475
PASS).** The driver's full run at the iteration-532 HEAD is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,475 / DIFF
85 / EXITDIFF 2 / BUILDFAIL 312 / BUILDTIMEOUT 0 / REFUSED 7,285** over 9,159
programs, with `crystal_corpus_gate.sh` reporting PASS (1,475 baselined, 0
regressions) and a clean inventory (85/85: 0 fixable, 64 structural, 21
environmental). Its nine transitions are exactly iterations 525 and 528–532:
seven gains — three class-body REFUSED→PASS (525), `test_array_pad_through_
sequence_receiver` DIFF→PASS (528), `test_catch_throw_string_value` and
`test_else_runs_ensure` BUILDFAIL→PASS (529, 530),
`test_exception_subclass_result_slot` BUILDFAIL→PASS (531) — plus two
BUILDFAIL→REFUSED in the typed-Hash family (532). The baseline diff is those
nine status rows only, order and row count unchanged (9,159), and the stale
`test_array_pad_through_sequence_receiver` inventory row is removed.

Next item, evidence-ordered: (1) the measured rung the iteration-532 refusal
exposes — make the CALLER's hash take the boxed spelling from the `push_widened`
evidence only (not from every poly-typed literal), which the 35-program
experiment bounds; the aliasing rule then holds because the caller's hash IS the
boxed one, so the refusal can lift; (2) the ivar gap residual (a second write to
a gap ivar; a caller consuming the widened answer concretely); (3) the remaining
singleton seams are syscall/class-value rungs (`IO#readpartial`,
`wait_readable`, class-value `new`); (4) the class-body shapes the gates exclude.

Status (iteration 532, 2026-11-02): **a typed Hash argument to a widened
parameter is refused by name (2 BUILDFAIL→REFUSED).** Measured first: an EMPTY
literal at a widened hash slot already works (`Hash(SpValue, SpValue).new`), while
a non-empty literal / `h = {a: 1}` / a sequence / a method answer all fail even
though the analyzer types them `TY_POLY_POLY_HASH` — the emitter's non-empty
literal arm keeps the literal's own key/value types. The obvious fix (box every
poly-typed non-empty literal) was BUILT and MEASURED: 35 programs change, +3 PASS
but 7 PASS→BUILDFAIL and 2 PASS→DIFF, because the analyzer marks many literals
poly for reasons a widened slot never sees; reverted. The landed step is a NAMED
REFUSAL in `cr_emit_arg1`, gated on the callee parameter being
`TY_POLY_POLY_HASH` AND `push_widened` (the analyzer's "a store through this
parameter could not fit" flag) AND the argument being a non-empty literal or a
local whose only writes are such literals (and not a pinned boxed slot). Manifest
delta exactly two programs, both baselined BUILDFAIL; re-measured over all 587
hash-named corpus programs: **2 BUILDFAIL→REFUSED, 0 regressions**. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,475 /
DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 312 / REFUSED 7,285**. Recorded in
`experiments/2026-11-02-typed-hash-arg-widened-param-refusal.md`.

Next item, evidence-ordered: (1) the driver's next full run must confirm **1,475
PASS / DIFF 85 / BUILDFAIL 312 / REFUSED 7,285**, and at that adoption the stale
`test_array_pad_through_sequence_receiver` inventory row is removed; (2) the
measured rung this refusal exposes: make the CALLER's hash take the boxed
spelling from the `push_widened` evidence only (not from every poly-typed
literal), which the 35-program experiment bounds — the aliasing rule then holds
because the caller's hash IS the boxed one, so the refusal can lift; (3) the ivar
gap residual (a second write to a gap ivar; a caller consuming the widened answer
concretely); (4) the remaining singleton seams are syscall/class-value rungs
(`IO#readpartial`, `wait_readable`, class-value `new`); (5) the class-body shapes
the gates exclude.

Status (iteration 530, 2026-11-02): **`return` inside `ensure`
(1 BUILDFAIL→PASS), plus Crystal's else+ensure bug.** Two Crystal 1.21 facts were
measured first: an ensure's raise replaces a BODY exception, but is discarded when
the same begin's `else` raised — and, worse, **the ensure does not run at all**
when that else raises (`begin 1 rescue; else raise "x" end ensure puts "e" end`
prints nothing; Ruby prints `e`). So `cr_emit_rescue` now puts the ensure on a
begin of its own whenever the clause set has both an `else` and an `ensure`
(W holds the ensure, I is the body with its rescue/else). A `return` in the
ensure is rewritten as `raise SpEnsureReturn.new(<boxed value>)` with an outer
`C` level whose `rescue __sp_er : SpEnsureReturn` answers the value — the raise
also stops the rest of the ensure body, as Ruby's return does. Gated by
`cr_ensure_returns_ok`: every same-scope return in the ensure must carry a
scalar-unboxable value and they must agree, else today's build error stays.
`cr_return_in_wrapped_ensure` marks exactly those nodes; a Symbol value is
unboxed by cast (Crystal 1.21 has no `String#to_sym`, so the old `sp_unbox_sym`
string arm was dead). The program's `p value, $!` also exposed a nil-boundary
bug: `$!` asserted `.not_nil!` for the SECOND and later print arguments; a print
argument position is now nil-tolerant by itself. Manifest delta exactly four
programs (the canary BUILDFAIL→PASS plus three baselined PASSes that still
PASS); a 176-program `*begin*`/`*ensure*`/`*rescue*` subset re-measured
**1 BUILDFAIL→PASS, 0 regressions**. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,474 / DIFF 85 (0 fixable) /
EXITDIFF 2 / BUILDFAIL 315 / REFUSED 7,283**. Recorded in
`experiments/2026-11-02-return-inside-ensure.md`.

Next item, evidence-ordered: (1) the driver's next full run must confirm **1,474
PASS / DIFF 85 / BUILDFAIL 315 / REFUSED 7,283**, and at that adoption the stale
`test_array_pad_through_sequence_receiver` inventory row is removed; (2) the
ensure rewrite's residual gates — a bare `return`, a mixed-type set of ensure
returns, a non-scalar value (each keeps today's build error, so they are
named-refusal candidates); (3) the ivar gap residual (a second write to a gap
ivar; a caller consuming the widened answer concretely); (4) the largest measured
BUILDFAIL clusters are value-model rungs (boxed-container `[]=` stores ~12
programs and boxed `.n`/`.walk` dispatch) and stay parked; (5) the class-body
shapes the gates exclude.

Status (iteration 529, 2026-11-02): **`sum` on a boxed catch value
(1 BUILDFAIL→PASS).** The catch/throw rung's last translation seam:
`n = catch(:num) { throw :num, [1,2,3] }` then `n.sum`. `sp_catch` answers a
boxed `SpValue` whatever was thrown, and the catch arm unboxes only the scalar
kinds (`cr_unbox_fn`), so a container destination stayed an `SpValue` while the
analyzer typed it `Array(Int64)` — `n.sum()` was invalid Crystal. The local-write
wedge now pins such a `catch(...)` destination into `g->catch_boxed`
(scope-keyed; a user-defined `catch` excluded), the `sum` arm treats it as a
boxed carrier, and a `uses_sum_boxed_any`-gated `sp_sum_boxed(v : SpValue)`
overload opens the box and folds through `sp_add_any` from Ruby's Integer 0
(empty array 0, Float promotion, Ruby's `TypeError` text for a non-numeric
element or a nil raw; the Hash arm folds `[k,v]` pairs, which is exactly the
non-coercible pair Ruby raises on). Manifest delta exactly one program; 0
regressions over the 63-program `*catch*`/`*sum*` subset. Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,473 / DIFF 85
(0 fixable) / EXITDIFF 2 / BUILDFAIL 316 / REFUSED 7,283**. The catch family is
now 7 PASS / 1 BUILDFAIL. Recorded in
`experiments/2026-11-02-sum-on-a-boxed-catch-value.md`.

Next item, evidence-ordered: (1) the driver's next full run must confirm **1,473
PASS / DIFF 85 / BUILDFAIL 316 / REFUSED 7,283**, and at that adoption the stale
`test_array_pad_through_sequence_receiver` inventory row is removed; (2) the
catch family's remainder — `test_else_runs_ensure` (`return` inside `ensure`
needs the structural "slot + unwind + return" transform); (3) the ivar gap
residual (a second write to a gap ivar; a caller consuming the widened answer
concretely); (4) the largest measured BUILDFAIL clusters are value-model rungs
(boxed-container `[]=` stores ~12 programs and boxed `.n`/`.walk` dispatch) and
stay parked; (5) the class-body shapes the gates exclude.

Status (iteration 528, 2026-11-02): **the nil-gap widening: computed indices,
`<<` chains and ivars (1 DIFF→PASS; the M2 `fixable` row closes).** Iteration
527 closed only the literal-index half of
`test_array_pad_through_sequence_receiver`; each of the program's remaining
stores hit a different gate. Five pieces land: (1) a COMPUTED integer index
(`i = 4 + ARGV.size`) counts as a hole, since it may land past the end where
Ruby pads (an in-range store is unaffected); (2) `cr_seq_local_read` climbs
`<<`/`push` over a sequence (both answer their receiver), with `cr_store_seq_value`
as the read-side twin; (3) `cr_body_value` reads either parentheses-body shape
(Prism leaves a lone statement's body as the expression);
(4) `cr_node_live` skips reads the analyzer left behind when it rewrote a
parenthesised receiver to its inner expression — those dead nodes were gating
the widening; (5) the IVAR gap model: `@a = [1]` + a store past the end (or at a
computed index) through `@a` / `(log << 1; @a)` declares `Array(T?)`, emits the
initialize literal `[...] of T?` and stores through `sp_arr_gap_store` (which
gains an `Int32` index overload). The ivar gate is narrow: one literal write in
`initialize`, top-level-owned, every read nil-tolerant — which needed one new
read arm (a method body's value is the implicit return). Measured over the
10-program manifest delta: **1 DIFF→PASS** and 9 emission-only changes, all
keeping their verdict (6 baselined PASS, 3 baselined BUILDFAIL) — no regression,
no new DIFF. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,472 / DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 317 /
REFUSED 7,283**. Recorded in
`experiments/2026-11-02-nil-gap-computed-index-and-ivar.md`.

Next item, evidence-ordered: (1) the driver's next full run must confirm **1,472
PASS / DIFF 85 / BUILDFAIL 317 / REFUSED 7,283**, and at that adoption the
now-stale `test_array_pad_through_sequence_receiver` inventory row is removed;
(2) the ivar half's residual — a SECOND write to a gap ivar, and a caller that
consumes the widened answer concretely (both keep today's spelling, so they are
refusals-in-waiting, not divergences); (3) the class-body shapes the gates
exclude (include/prepend/extend, method versions — both need analyzer
order-awareness); (4) the frontier is otherwise PARKED (iteration 517's audit).

Status (iteration 527, 2026-11-02): **a gap store through a parenthesised
sequence receiver (latent divergence closed, no corpus move).** Part (1) of the M2
`fixable` row `test_array_pad_through_sequence_receiver`: a store whose receiver is
a parenthesised SEQUENCE (`(log << 1; a)[i] = v`) was not seen by the nil-gap
pre-pass, so `a` stayed `Array(Int64)` and the emitted store raised Crystal's
IndexError where Ruby pads with nils (a silent divergence). Keyed on a new
`cr_seq_local_read` (the local read a parenthesised sequence's VALUE is),
`cr_scan_gap_arrays` looks through the sequence, `cr_recv_gap_array` answers for
such a receiver (`sp_arr_gap_store(<sequence>, i, v)`, the sequence evaluated
once), and `cr_gap_read_ok` accepts the sequence's value read. The probe prints
`[1, nil, nil, 5]`, exactly CRuby; the manifest is UNCHANGED (no corpus program
emits the shape). RESIDUAL: a DOUBLY parenthesised receiver still misses (the
read-safety walk does not climb the extra statement layer), and a store through an
IVAR behind a sequence needs the nilable-ivar gap model. Gate green (`JOBS=12`).
Recorded in
`experiments/2026-11-02-gap-store-through-parenthesised-sequence.md`.

Next item, evidence-ordered: (1) the driver's next full run must confirm **1,471
PASS / DIFF 86 / BUILDFAIL 317 / REFUSED 7,283**; (2) the doubly-parenthesised
residual above (one more layer in the read-safety walk) and the nilable-IVAR gap
model that completes the M2 `fixable` row; (3) the class-body shapes the gates
exclude (include/prepend/extend, method versions — both need analyzer
order-awareness); (4) the frontier is otherwise PARKED (iteration 517's audit).

Status (iteration 526, 2026-11-02): **a top-level method named like a Crystal
macro is named (exposure → refusal).** Iteration 525's exposure
(`test_const_hash_seed_widened_by_store`) was measured again: the emitted failure
is a macro EXPANSION, not the `struct a` line — Crystal's built-in `record` macro
expands at every call site of the program's top-level `def record(name, v)`, so the
method can never be called. A top-level method named like a Crystal macro is now
refused by name, and the class-body risky gate refuses a body statement that calls
one. Two cuts were MEASURED and discarded: the first (a list including
`getter`/`setter`/`property`/`delegate`) turned FIVE baselined PASSes into refusals
— Crystal's class-body macros do not expand at a top-level call — and the second
used `class_id <= 0` for "top level", which also matched class-method scopes
(`def self.record`). The landed form is `record` only with `class_id < 0`.
`test_const_hash_seed_widened_by_store` is REFUSED again, so iteration 525's rung
reads **3 REFUSED→PASS and 0 exposures**. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,471 / DIFF 86 / EXITDIFF 2 /
BUILDFAIL 317 / REFUSED 7,283**. Recorded in
`experiments/2026-11-02-crystal-macro-named-def-refusal.md`.

Next item, evidence-ordered: (1) the driver's next full run must confirm **1,471
PASS / DIFF 86 / BUILDFAIL 317 / REFUSED 7,283**; (2) the remaining class-body
shapes the gates exclude (a class body mixing a statement with include/prepend/
extend, or with a method version — both need analyzer order-awareness); (3) the
frontier is otherwise PARKED (iteration 517's audit) — BLOCKERS.md carries each
item with its measured blocker and cheapest unblock.

Status (iteration 525, 2026-11-02): **class-body statements at their source
position (3 REFUSED→PASS, 1 exposure).** The class/module-body statement rung (164
sole-obstacle programs), which iteration 470 prototyped and reverted (5 PASS / 1
BUILDFAIL / 3 DIFF). Pass 1 RECORDS a top-level class body's non-declaration
statements (`cb_cls`/`cb_node`, capped at 64; more keeps the refusal) and Pass 2,
walking the top-level statements in source order, reopens the type at the class
statement's own position and emits them inside `class <emitted> … end`. Probed:
`puts "before"; class Foo; puts "in body"; def x = 1; end; puts "after"` prints
`before / in body / after`, exactly CRuby (emitting inside the HOISTED body printed
`in body` first — the reorder the detach exists to avoid). Gating, each MEASURED
against iteration 470's degradations: a class whose body mentions
`include`/`prepend`/`extend`, or that declares the same method name twice (a method
VERSION), keeps the refusal; nested classes keep it too. Manifest delta is 5
programs, all REFUSED at the baseline: **3 REFUSED→PASS**
(`test_body_local_invented_name_spelling`, `test_eval_with_method_block`,
`test_global_read_by_class_body_call`) and 1 REFUSED→BUILDFAIL exposure
(`test_const_hash_seed_widened_by_store`, a `struct a` body statement Crystal
rejects); `test_method_version_poly_class` (iteration 470's DIFF) stays REFUSED
via the version gate. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,471 / DIFF 86 / EXITDIFF 2 / BUILDFAIL 318 /
REFUSED 7,282**. Recorded in
`experiments/2026-11-02-class-body-statements-two-phase.md`.

Next item, evidence-ordered: (1) the `struct a` exposure
(`test_const_hash_seed_widened_by_store`) and the remaining class-body shapes the
gates exclude; (2) the driver's next full run must confirm **1,471 PASS / DIFF 86 /
BUILDFAIL 318 / REFUSED 7,282**; (3) the frontier is otherwise PARKED (iteration
517's audit) — BLOCKERS.md carries each item with its measured blocker and cheapest
unblock.

Status (iteration 524, 2026-11-02): **`Array#insert(index, obj)` helper —
measured and REVERTED (no change).** A gated `sp_arr_insert(a, i, v)` spelling
Ruby's rule (a negative index counts from the end + 1, the value is inserted
BEFORE the index, `i == size` appends, the receiver is the answer) plus an arm for
a two-argument `insert` on an Array receiver was built and measured over the four
programs that mention `insert`: **0 PASS gained, 2 REFUSED→BUILDFAIL exposures** —
none of the four reaches it as its last blocker (`test_int_array_full_queue` stops
on `Array(Int32)#<<` receiving an Int64, `test_shared_string_into_typed_array` on
`Array(String)#<<` receiving an SpStr, and the other two use String#insert on an
immutable String, the mutability rung). Note for a later attempt: the helper's
past-the-end case RAISES where Ruby pads with nils, so it must land with the
nil-extension rung (or be gated to a statically in-range index, like the
iteration-513 append slice). Reverted; tree at HEAD, gate green. Recorded in
`experiments/2026-11-02-array-insert-helper-reverted.md`.

Next item: (1) the driver's next full run should confirm **1,468 PASS / DIFF 86 /
BUILDFAIL 317 / REFUSED 7,286**; (2) the frontier is otherwise PARKED (iteration
517's audit) — BLOCKERS.md carries each item with its measured blocker and cheapest
unblock: the union-member list (`map`/`each`, `sub`/`split`), nil-extension
(`Array#insert`, the gap programs, the M2 `fixable` row), builtin class values,
the masgn index-store lowering (analyzer), and the class-body two-phase emission.

Status (adoption, 2026-11-02): **run `20261102-174632` adopted; the two owed
inventory rows are removed.** The driver's delta run at HEAD `edc764c27` reports
**PASS 1,468 / DIFF 86 / EXITDIFF 2 / BUILDFAIL 317 / BUILDTIMEOUT 0 / REFUSED
7,286** over 9,159 programs (9,031 verdicts reused, 128 re-run). The corpus gate
reports **PASS (1,464 PASS baselined, 0 regressions)**; its 4 transitions are all
gains — 2 BUILDFAIL→PASS (`test_exception_detailed_message`,
`test_exception_message_nul` — iteration 519's `SpNamedError`) and 2 DIFF→PASS
(`test_modifier_rescue_standard_error` — iteration 521's modifier-rescue filter —
and `test_raise_reraise_in_def`, an extra gain the loop had not credited). The
baseline is re-baselined IN PLACE (4 changed status rows only, order preserved)
and the two owed inventory rows are removed, leaving **86 classified rows: 1
fixable, 64 structural, 21 environmental** with a clean inventory check. Note the
loop had expected 1,467/87: the run is authoritative (it also gained
`test_raise_reraise_in_def`). Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Recorded in `docs/internals/crystal-backend.md`; no experiment note (no
source change).

Status (iteration 522, 2026-11-02): **a bare `rescue` catches StandardError only
(probe-verified, no corpus move).** The BLOCK form of `rescue` is the same rule the
modifier form got at 521: Ruby's bare `rescue` catches StandardError and its
descendants only, while the emitted Crystal clause is a catch-all. The catch-all
clause now re-raises a non-StandardError exception at the top of its handler
(`raise <vn> unless sp_std_error?(<vn>)`) with the same gated helper, and
`uses_std_filter` no longer requires a modifier rescue so the block form is
filtered too; an EXPLICIT `rescue SomeClass => e` is untouched. Probed: a
`raise NotStd` (subclass of Exception) propagates through a bare `rescue` exactly
as Ruby does, `raise ArgumentError` is still caught, and
`test_modifier_rescue_standard_error` still PASSes. The emission manifest is
UNCHANGED (no corpus program both defines a non-StandardError class and carries a
bare catch-all clause), so this closes a latent divergence. Gate green
(`JOBS=12`). Recorded in `experiments/2026-11-02-bare-rescue-std-filter.md`.

Next item: (1) the driver's next full run must confirm **1,467 PASS / DIFF 87 /
BUILDFAIL 317 / REFUSED 7,286** and re-baseline, removing the owed
`test_modifier_rescue_standard_error` inventory row; (2) the frontier is otherwise
PARKED (iteration 517's audit; BLOCKERS.md carries each item and its cheapest
unblock — union-member list, nil-extension, builtin class values, masgn
index-store lowering, class-body two-phase emission); (3) the next slice of the
exception rung is the `rescue Exception`/`ScriptError` explicit arms, which need
the same lineage fact at the CLAUSE (only non-standard classes can reach them).

Status (iteration 521, 2026-11-02): **modifier `rescue` catches StandardError
only (DIFF→PASS).** Retry of iteration 520's parked item; the blocker fell without
an analyzer change: `ClassInfo.parent` is -1 for a BUILTIN parent, but the class's
own declaration is in the AST, so `cr_class_ruby_parent` reads the
`class X < Parent` header's `superclass` ref (walking a constant PATH to its last
segment) and `cr_class_non_std_exc` walks that chain against Ruby's
non-StandardError roots (Exception, ScriptError, SyntaxError, LoadError,
NotImplementedError, NoMemoryError, SystemExit, SignalException, Interrupt,
SystemStackError, SecurityError, fatal). The filter is emitted only when the
program defines such a class AND contains a modifier `rescue` — exactly one corpus
program: the arm re-raises with `raise _sp_rm unless sp_std_error?(_sp_rm)` and
the gated `sp_std_error?` names each non-standard class. `rescue NotStd => e`
still catches it; the modifier form no longer does.
`test_modifier_rescue_standard_error` **DIFF→PASS**; manifest delta is exactly that
one program (verified PASS by the subset). Its inventory row is OWED to the next
adoption. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,467 / DIFF 87 (1 row owed) / EXITDIFF 2 / BUILDFAIL 317 / REFUSED
7,286**. Recorded in
`experiments/2026-11-02-modifier-rescue-std-filter-landed.md`.

Next item: (1) the driver's next full run must confirm **1,467 PASS / DIFF 87 /
BUILDFAIL 317 / REFUSED 7,286** and re-baseline, removing the owed inventory row;
(2) the same StandardError-lineage fact now available in the emitter also lets a
BARE `rescue` (block form) be filtered the same way (the modifier arm is done;
the block form catches Exception too) — measure the bare-`rescue` PASS subset;
(3) the frontier is otherwise PARKED (iteration 517's audit; BLOCKERS.md carries
each item and its cheapest unblock).

Status (iteration 520, 2026-11-02): **modifier `rescue` StandardError filter —
measured and PARKED (no change).** `test_modifier_rescue_standard_error` (a DIFF):
`(raise(NotStd, "x") rescue "should-not-catch")` swallows a subclass of
`Exception`, because Crystal's `rescue` is a catch-all while Ruby's modifier form
catches StandardError and descendants only. A re-raise guard
(`raise _sp_rm unless sp_std_error?(_sp_rm)`, with `sp_std_error?` false for a user
class whose RUBY ancestry is not under StandardError) was written gated on "the
program defines a NON-StandardError exception class AND has a modifier rescue",
but it cannot fire: the emitter cannot answer the ancestry question — every user
exception class has the same Crystal base (`cr_exception_superclass` maps both
`Exception` and `StandardError` to `Exception`) and `ClassInfo.parent` is -1 for a
BUILTIN parent, so the Ruby parent NAME is unreachable (`comp_super_name` resolves
METHOD supers, not class parents). Parked in BLOCKERS.md with its unblock: record
the Ruby parent name (or a `std_error_lineage` flag) on `ClassInfo`. No source
change; tree at HEAD, gate green. Counts stand: **PASS 1,466 / DIFF 88 / EXITDIFF
2 / BUILDFAIL 317 / REFUSED 7,286**. Recorded in
`experiments/2026-11-02-modifier-rescue-parked.md`.

Next item: the driver's next full run should confirm **1,466 PASS / DIFF 88 /
BUILDFAIL 317 / REFUSED 7,286**; the frontier is otherwise PARKED (iteration 517's
audit) with BLOCKERS.md carrying each item and its cheapest unblock — the
ClassInfo Ruby-parent fact (this turn), the union-member list, nil-extension,
builtin class values, the masgn index-store lowering (analyzer), and the
class-body two-phase emission.

Status (iteration 519, 2026-11-02): **`SpNamedError` — a raised builtin keeps
its RUBY class name (2 BUILDFAIL→PASS).** The backend maps Ruby's builtin
exception classes onto Crystal's (`StandardError` → `Exception`,
`ZeroDivisionError` → `DivisionByZeroError`), so `raise StandardError, "bad
state"` produced an object whose class rendered `Exception`. Everything is
GATED (no unconditional runtime edit): a pre-pass (`cr_scan_named_errors`) finds
such a raise BEFORE emission and the raise site emits
`SpNamedError.new("<Ruby name>", <msg>.to_s)`; a bare `raise <builtin>` passes the
Ruby name as the message (Crystal's default for ArgumentError is "Argument
error"), while a USER class keeps `Cls.new` — measured: passing the name there
regressed `test_exception_super_message`, whose `raise E` must call E's own
`initialize(m = "def")`. `sp_exc_name`/`sp_class_of_exc` read the stored name; the
`message`/`to_s` fallback now tests `nil?` only (an EXPLICIT `""` stays empty, as
Ruby has it); `Exception#==`/`#!=` on two exception receivers goes through
`sp_exc_eq` (Ruby compares class and message). `test_exception_detailed_message`
and `test_exception_message_nul` BUILDFAIL→**PASS**. Manifest delta is 100
programs, all re-run through the corpus harness: 75 PASS / 7 DIFF / 18 BUILDFAIL,
exactly the two gains, **no PASS regression and no new DIFF**. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-named-exception-class.md`.

Next item, evidence-ordered: (1) the driver's next full run must confirm the
counts and re-baseline; (2) the frontier is otherwise PARKED (iteration 517's
audit; BLOCKERS.md carries each item with its measured blocker and cheapest
unblock — union-member list, nil-extension, builtin class values, masgn
index-store lowering in the analyzer, class-body two-phase emission); (3) the
remaining `detailed_message`/`e.class` shapes on a POLY exception receiver (the
arm requires the static `TY_EXCEPTION` kind) are the next slice of this rung.

Status (iteration 518, 2026-11-02): **the `test_exception_own_to_s` regression is
FIXED; baseline restored (1,464 PASS).** The driver's run `20261102-165321`
reported `PASS → BUILDFAIL` for that program. Cause: iteration 514's
`Exception#message`/`#to_s` class-name fallback guards on
`!cr_user_method_ok(g, name, TY_EXCEPTION, 0)`, which does NOT see a method defined
on the receiver's own user class when the analyzer types the receiver as the
generic `TY_EXCEPTION`; `test/exception_own_to_s.rb` defines
`def to_s; :sym; end`, so the emitted `__m.empty?` ran on a Symbol
(`undefined method 'empty?' for Symbol`). The fallback is now claimed only when the
program defines no method of that NAME anywhere
(`!cr_any_method_named(g, name)`): a user `to_s`/`message` may answer anything, so
wrapping it is unsound, and the narrowing costs nothing because iteration 514
gained no status. Verified: the program is PASS again; its two co-changed
programs hold their statuses; and the WHOLE 100-program set iteration 514 touched
re-runs through the corpus harness with **zero transitions** against the adopted
baseline. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts
restored: **PASS 1,464 / DIFF 88 / EXITDIFF 2 / BUILDFAIL 319 / REFUSED 7,286**.
Recorded in `experiments/2026-11-02-restore-baseline-exception-own-to-s.md`.

Next item: the frontier remains PARKED end to end (see iteration 517's audit);
BLOCKERS.md carries each item with its measured blocker and cheapest unblock —
per-name exception class, union-member list, nil-extension, builtin class values,
masgn index-store lowering (analyzer), class-body two-phase emission. **The
driver's next full run must confirm 0 regressions** over the restored baseline.

Status (iteration 517, 2026-11-02): **frontier audited — every remaining item
is parked (no change).** After the adoption of run `20261102-161018` the frontier
was re-measured with the repo's own tools. The obstacle survey's large `only`
buckets are all representation/models: the method-name long tail (531, headed by
Proc/lambda, class objects and Rational), the exception-class bucket (176),
class-body statements (164), poly/unknown ivars (149), the immutable-String `<<`
family (91), lambda/proc (83), pattern matching (71), 64-bit overflow (57). The
319 BUILDFAILs repeat the boxed-hash/array store mismatches (`sp_store_any`,
`Hash(...)#[]=` with a foreign key/value) and `undefined method '[]?' for Nil`.
The 88 DIFFs sit in method-version (12), regexp (9), enumerator-values (5),
poly-container (4), fs-engine (4), core-semantics (4) and smaller families. Newly
measured: the three `class-display-name` rows all come from a BUILTIN class used as
a VALUE (`Integer` prints `Int`, `Array` prints `Array(T)`, a module prints
`Class`) — the class-object surface, now parked in BLOCKERS.md with its unblock.
No item could be landed inside the contract (no new DIFF, no PASS regression), so
the tree stays at the adopted HEAD and the gate is green. Recorded in
`experiments/2026-11-02-frontier-all-parked.md`.

Next item: the frontier is PARKED end to end — BLOCKERS.md carries each item with
its measured blocker and cheapest unblock: (1) the per-name exception class
(`SpNamedError`, a runtime edit) for `detailed_message` and `e.class` fidelity;
(2) the union-member list for `map`/`each` and `sub`/`split` on a union; (3) the
nil-extension rung for `Array#insert`, the gap programs and the M2 `fixable` row;
(4) the builtin class-value surface for the three `class-display-name` rows; (5)
the masgn index-store lowering (analyzer, `make test`); (6) the class-body
two-phase emission. The driver's next full run should confirm the adopted counts
(**PASS 1,464 / DIFF 88 / BUILDFAIL 319 / REFUSED 7,286**).

Status (adoption, 2026-11-02): **run `20261102-161018` adopted; the two owed
inventory rows are removed.** The driver's delta run at HEAD `827924fce` reports
**PASS 1,464 / DIFF 88 / EXITDIFF 2 / BUILDFAIL 319 / BUILDTIMEOUT 0 / REFUSED
7,286** over 9,159 programs (it reused 9,144 verdicts and ran the 15 whose emitted
`.cr` or source changed). `crystal_corpus_gate.sh` reports **PASS (1,464 PASS
baselined, 0 regressions)** against the previous 1,431 baseline; its **47
transitions are all forward** — 39 earlier REFUSED→PASS, 3 BUILDFAIL→PASS
(`test_share_strings_boxed_puts`, `test_step_boxed_operands`,
`test_string_mutation_plus`), 2 DIFF→PASS
(`test_obj_array_map_element_root`, `test_yield_block_tail_num_iter`) and 9
REFUSED→BUILDFAIL/REFUSED exposures from iterations 496–510; no PASS was lost and
no new DIFF appeared. The baseline is re-baselined in place from the run (47 changed
status rows only, order preserved) and the two owed inventory rows are removed
(`test_obj_array_map_element_root`, `test_yield_block_tail_num_iter`), leaving
**88 classified rows: 1 fixable, 66 structural, 21 environmental** — the
inventory check is clean. NOTE: this run reads **BUILDFAIL 319 / REFUSED 7,286**,
one better than the loop's own count (320 / 7,285): the loop had counted
`test_time_in_container_accessors` as a BUILDFAIL exposure while the harness
records it as REFUSED, so the run is authoritative. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Recorded in
`docs/internals/crystal-backend.md`; no experiment note (no source change).

Status (iteration 515, 2026-11-02): **`Exception#detailed_message` built and
REVERTED (blocked on the exception-class rung).** Ruby 3.2's `detailed_message`
(no keywords) is `"<message> (<ClassName>)"` with the class-name fallback (probed:
`RuntimeError.new("q\0r").detailed_message` is 18 bytes; `E2.new` renders
`"E2 (E2)"`). A gated `sp_detailed_message` helper and an arm for the read on a
pure exception receiver made BOTH affected programs build — and both then DIFFed
on the CLASS NAME alone (`"bad state (StandardError)"` vs
`"bad state (Exception)"`), because `raise StandardError` is emitted as
`Exception.new(...)` (Ruby's builtin exception classes ride Crystal's). That is the
parked missing-exception-classes rung, so the change was reverted and PARKED in
BLOCKERS.md with its unblock: land it together with a per-name exception class
(`SpNamedError < Exception` carrying the Ruby name, `sp_ruby_class_name` reading
it) — an UNCONDITIONAL runtime edit needing a full loop-owned run. Recorded in
`experiments/2026-11-02-detailed-message-reverted.md`.

Next item, evidence-ordered: (1) the driver's next full run must re-baseline and
the TWO owed inventory rows removed then; (2) the per-name exception class
(`SpNamedError`) would unlock `detailed_message`, `e.class` fidelity for
`raise StandardError` and the parked missing-exception-classes rung — it is a
runtime edit, so it wants a deliberate full-run rung; (3) the nil-extension
representation rung (an index PAST the length pads with nils) blocks
`Array#insert`, `array_gap_is_nil`, `test_int_elem_operand_order`,
`test_loop_bounded_index_read` and the M2 `fixable` row
`test_array_pad_through_sequence_receiver`; (4) the union-member list fact would
unblock the `map`/`each` dispatch (parked at 512) and the older `sub`/`split`
union row; (5) the class-body two-phase emission (parked with its measured 5 PASS
/ 1 BUILDFAIL / 3 DIFF split). The driver's next full run must confirm **1,464
PASS, DIFF 88, BUILDFAIL 320, REFUSED 7,285** and re-baseline.

Status (iteration 514, 2026-11-02): **`Exception#message`/`to_s` answer Ruby's
class-name fallback (no status change).** Measured: Ruby's message/to_s for a
message-less user exception is the CLASS NAME (`raise E2` → "E2"), while Crystal's
`message` is NILABLE (a caller's `.bytes` fails to compile) and its `to_s` is
`""`. A read of `message`/`to_s` on a pure EXCEPTION receiver with no program
override now emits `(__m = (recv).message; __m.nil? || __m.empty? ?
sp_ruby_class_name(recv) : __m)` — non-nil, with Ruby's class-name fallback.
`test_exception_message_nul` builds past its first seam and stops on
`detailed_message` (a separate Ruby-3.2 method Crystal lacks). The change touched
**100 programs**, so all 100 were re-run through the corpus harness: 70 PASS, 9
DIFF, 21 BUILDFAIL, with the only transitions being pre-existing gains from
iterations 488/493/501/507/510 plus iteration 510's two exposures — no PASS
regression, no new DIFF. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Recorded in
`experiments/2026-11-02-exception-message-class-name-fallback.md`.

Next item, evidence-ordered: (1) the driver's next full run must re-baseline and
the TWO owed inventory rows removed then; (2) `Exception#detailed_message` (the
new first seam of `test_exception_message_nul`; Ruby 3.2 renders
`<class>: <message>` plus the backtrace marker) and the other iteration-510
exposures (`exception_subclass_result_slot`, `rescue_arms_share_a_name`,
`rescue_module_bare_reader`, `string_handle_initialize_arms`); (3) the
nil-extension representation rung (an index PAST the length pads with nils) blocks
`Array#insert`, `array_gap_is_nil`, `test_int_elem_operand_order`,
`test_loop_bounded_index_read` and the M2 `fixable` row
`test_array_pad_through_sequence_receiver`; (4) the union-member list fact would
unblock the `map`/`each` dispatch (parked at 512) and the older `sub`/`split`
union row; (5) the class-body two-phase emission (parked with its measured 5 PASS
/ 1 BUILDFAIL / 3 DIFF split). The driver's next full run must confirm **1,464
PASS, DIFF 88, BUILDFAIL 320, REFUSED 7,285** and re-baseline.

Status (iteration 513, 2026-11-02): **a store at the literal length appends
(latent divergence closed, no status change).** Crystal's `Array#[]=` does not
append at `index == size` (`b = [1]; b[1] = 2` raised IndexError; it only appends
into an EMPTY array, which hid the gap), while Ruby's store GROWS the array — a
silent divergence in every program storing at the length. The index-store arm now
emits `recv << value` when the receiver is a LOCAL whose single write is an array
literal, nothing else mutates that local (no
`<<`/`push`/`concat`/`unshift`/`insert`/`pop`/`shift`/`clear`/`delete_at`/`[]=`
and no call that hands it to a callee) and the index is a LITERAL equal to the
literal's length; an index PAST the length still needs Ruby's nil padding (the
nil-extension rung) and keeps the old spelling. The probe matches CRuby; the
manifest check is UNCHANGED (no corpus program emits this shape). Gate green
(`JOBS=12`). Recorded in
`experiments/2026-11-02-store-at-literal-length-appends.md`.

Next item, evidence-ordered: (1) the driver's next full run must re-baseline and
the TWO owed inventory rows removed then; (2) the five iteration-510 exposures
(exception_message_nul, exception_subclass_result_slot,
rescue_arms_share_a_name, rescue_module_bare_reader,
string_handle_initialize_arms); (3) the nil-extension representation rung (index
PAST the length pads with nils) blocks `Array#insert`, `array_gap_is_nil`,
`test_int_elem_operand_order`, `test_loop_bounded_index_read` and the M2 `fixable`
row `test_array_pad_through_sequence_receiver`; (4) the union-member list fact
would unblock the `map`/`each` dispatch (parked at 512) and the older
`sub`/`split` union row; (5) the class-body two-phase emission (parked with its
measured 5 PASS / 1 BUILDFAIL / 3 DIFF split). The driver's next full run must
confirm **1,464 PASS, DIFF 88, BUILDFAIL 320, REFUSED 7,285** and re-baseline.

Status (iteration 512, 2026-11-02): **a call-site `case` for `map`/`each` on a
union — measured and REVERTED (no change).** Second attempt at the union-receiver
exposure, with the shape iteration 511 concluded was needed: a per-kind call-site
`case` (`when Array then __spi0.map { … }; when Range then __spi0.to_a.map { … };
else raise NoMethodError`). Probed in isolation first — Crystal's `case x; when
Array` DOES narrow a union member and the arm compiles. Over the same 29-program
affected set the run gave **11 BUILDFAIL, 9 DIFF, 9 PASS**: the DIFFs are the
point, because a union that contains a HASH (or any other iterable kind) lands in
the `else` arm and raises where the old spelling worked. The emitter does not
know the emitted union's MEMBERS, so it cannot emit an arm per member. Both
spellings (helper and case) fail for one root cause, which is now PARKED in
BLOCKERS.md with its unblock: carry the emitted member list (not just the boolean
`cr_value_emitted_union`) and emit one `case` arm per member. Reverted; tree at
HEAD, gate green. Recorded in
`experiments/2026-11-02-union-dispatch-case-reverted.md`.

Next item, evidence-ordered: (1) the driver's next full run must re-baseline and
the TWO owed inventory rows removed then; (2) the five iteration-510 exposures
(exception_message_nul, exception_subclass_result_slot,
rescue_arms_share_a_name, rescue_module_bare_reader,
string_handle_initialize_arms) — each sized in the note of iteration 511; (3) the
nil-extension representation rung blocks `Array#insert`, `array_gap_is_nil`,
`test_int_elem_operand_order`, `test_loop_bounded_index_read` and the M2 `fixable`
row `test_array_pad_through_sequence_receiver`; (4) the union-member list fact
would unblock BOTH the `map`/`each` dispatch parked at iteration 512 and the older
`sub`/`split` union row. The driver's next full run must confirm **1,464 PASS,
DIFF 88, BUILDFAIL 320, REFUSED 7,285** and re-baseline.

Status (iteration 511, 2026-11-02): **`map`/`each` on a union receiver —
measured and REVERTED (no change).** The union-receiver exposure was attempted
with a gated `sp_map_any`/`sp_each_any` dispatch (Array/Range/Hash arms plus a
raising catch-all) fired for a POLY/UNKNOWN or emitted-union receiver. Reverted
for two measured reasons: (1) the gate is far too wide — 29 programs changed
emission and the subset gave 19 BUILDFAIL, 2 DIFF and 8 PASS, including a PASS
REGRESSION (`test_poly_each_mutating_block` baselined PASS became BUILDFAIL);
(2) Crystal cannot express the catch-all's block arity — `&block` declares a
ZERO-argument block so `{ |x| ... }` fails with `wrong number of block
parameters`, and the generic `&block : *T -> U` / `Proc(*T, R)` spellings are
parse/scope errors (a `forall` variable cannot be introduced by a block
restriction). A correct shape needs a per-kind call-site `case` with the block
call inside each arm, or a positional `Proc` argument — bigger than a rung.
Reverted; tree at HEAD, gate green. The five iteration-510 exposures are sized
for the next items: `exception_message_nul` (`e.message` is `String?` in Crystal
— the parked nilable-message rung), `exception_subclass_result_slot`
(`StopIteration#result`), `rescue_arms_share_a_name` and
`rescue_module_bare_reader` (a rescue arm's static class), and
`string_handle_initialize_arms` (a class-value `.new` dispatch arm passing an
SpStr to a `String` parameter). Recorded in
`experiments/2026-11-02-iter-any-dispatch-reverted.md`.

Next item, evidence-ordered: (1) the driver's next full run must re-baseline and
the TWO owed inventory rows removed then; (2) the per-kind call-site `case`
dispatch for `map`/`each` on a union (with the block call inside each arm) —
the only shape Crystal can type; (3) the nil-extension representation rung blocks
`Array#insert`, `array_gap_is_nil`, `test_int_elem_operand_order`,
`test_loop_bounded_index_read` and the M2 `fixable` row
`test_array_pad_through_sequence_receiver`; (4) the class-body two-phase emission
(parked in BLOCKERS with its measured 5 PASS / 1 BUILDFAIL / 3 DIFF split). The
driver's next full run must confirm **1,464 PASS, DIFF 88, BUILDFAIL 320, REFUSED
7,285** and re-baseline.

Status (iteration 510, 2026-11-02): **`super` in a user exception's `initialize`
(9 REFUSED→PASS, 5 exposures).** `cr_super_ok` refused every `super` in a class
whose Ruby parent is a BUILTIN; an EXCEPTION class is different because
`cr_exception_superclass` gives it a Crystal superclass anyway, so `super("boom")`
resolves against Exception's message constructor. The arm now allows `super` in an
exception class's `initialize` (arity ≤ 2) with two MEASURED guards: no `super`
from another method of the class, and no override of
`message`/`to_s`/`inspect`/`==`/`!=` (Ruby consults the DYNAMIC override, the
emitted parent does not — `exception_message_override` and
`gc_fresh_receiver_eq_exc_rooted` diverged without the guard and stay REFUSED). A
third piece: a bare `raise SomeClass` whose Crystal spelling is a DIFFERENT class
(`StandardError` rides `Exception`) now passes the RUBY class name as the message,
because Ruby answers `"StandardError"` where the old spelling rendered
`"Exception"`. Manifest delta is 14 programs, all REFUSED at the baseline: **9
REFUSED→PASS** (`exception_subclass_ivar`, `..._ivar_reraise`, `..._p_inspect`,
`..._raise_2arg`, `exception_super_interpolated_message`,
`exception_super_message`, `ivar_array_slot_inherited`,
`namespaced_exception_boxed_method`, `rescue_var_subclass_method`) and 5
REFUSED→BUILDFAIL exposures (`exception_message_nul`,
`exception_subclass_result_slot`, `rescue_arms_share_a_name`,
`rescue_module_bare_reader`, `string_handle_initialize_arms`), 0 DIFF. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-exception-initialize-super.md`.

Next item, evidence-ordered: (1) the driver's next full run must re-baseline and
the TWO owed inventory rows removed then; (2) the five exposures above are each a
small independent seam; (3) the nil-extension representation rung blocks
`Array#insert`, `array_gap_is_nil`, `test_int_elem_operand_order`,
`test_loop_bounded_index_read` and the M2 `fixable` row
`test_array_pad_through_sequence_receiver`; (4) the class-body two-phase emission
(parked in BLOCKERS with its measured 5 PASS / 1 BUILDFAIL / 3 DIFF split). The
driver's next full run must confirm **1,464 PASS, DIFF 88, BUILDFAIL 320, REFUSED
7,285** and re-baseline.

Status (iteration 509, 2026-11-02): **a mutating `map`/`each` block walks the
live array (DIFF→PASS, a SEGFAULT fixed).** Ruby's `map` re-reads the
collection's LENGTH at every step, so a block that mutates the receiver sees a
live array (`@pack.map { |m| @pack.clear; ...; m.hp }` answers `[1]`); Crystal's
`map` captures the size up front and then reads freed slots — the emitted program
SEGFAULTED. A gated index-driven walk (`sp_map_live`/`sp_each_live`: a
`while i < a.size` loop calling the block with `a[i]`) now handles `map`/`each`
whose block mentions the receiver in a length-changing call (`clear`, `pop`,
`shift`, `delete`, `delete_at`, `push`, `<<`, `concat`, `unshift`, `insert`,
`[]=`), matched by the receiver's local/ivar name and limited to ARRAY receivers.
Measured trap: the first cut also fired for a HASH receiver, where the Array-only
helper does not apply — two baselined PASSes (`test_hash_each_next`,
`test_poly_each_mutating_block`) became BUILDFAIL; the arm is now array-only and
both hold. `test_obj_array_map_element_root` **DIFF→PASS**; manifest delta is
exactly that one program, and the four-program subset is 3 PASS + 1 unchanged
BUILDFAIL. Its inventory row is OWED (with iteration 507's) to the next adoption.
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-mutating-map-live-walk.md`.

Next item, evidence-ordered: (1) the driver's next full run must re-baseline and
the TWO owed inventory rows removed then; (2) the same live-walk rule for a HASH
receiver (`h.each { |k, v| h.delete(k) }`) — the helper needs a Hash overload;
(3) the nil-extension representation rung (a store past an array's end pads with
nils) blocks `Array#insert`, `array_gap_is_nil`, `test_int_elem_operand_order`,
`test_loop_bounded_index_read` and the M2 `fixable` row
`test_array_pad_through_sequence_receiver`; (4) the masgn index-store lowering
question in the ANALYZER (parked, needs `make test`). The driver's next full run
must confirm **1,455 PASS, DIFF 88, BUILDFAIL 315, REFUSED 7,299** and re-baseline.

Status (iteration 508, 2026-11-02): **`Array#insert` named for its real
blocker; two items parked (no status change).** `insert` was refused as "not in
the Crystal subset", which hides why: Ruby's `Array#insert(index, *objs)` GROWS
the array — an index past the end pads with nils and a negative index counts from
the end + 1 — while Crystal's `insert` takes one value and reads a negative index
differently, and a concrete `Array(T)` cannot hold the padding. The refusal now
names that (message only; the emitted set is unchanged, so the manifest check is
identical). Two items were measured and PARKED in BLOCKERS.md: emitting
`Array#insert` (blocked on the nil-extension rung), and the multi-assign INDEX
targets (the analyzer/desugarer lowers the masgn's own index stores into `[]=`
CALL nodes beside the MultiWriteNode, so the emission point is unclear — an
analyzer question that needs `make test`). A third finding was parked too:
`test_obj_array_map_element_root` (a DIFF) SEGFAULTS because Ruby's `map`
re-reads the array's length each step (after `clear` it stops with one element)
while Crystal's captures the size up front — a crash worth its own rung
(index-driven walk when the block mutates the receiver). `String#insert` on a
mutable String already works (probed); the two programs in that bucket use an
immutable String receiver, which is the mutability rung. Gate green (`JOBS=12`).
Counts unchanged: **PASS 1,454**, DIFF **89** (1 row owed), BUILDFAIL **315**,
REFUSED **7,299**. Recorded in
`experiments/2026-11-02-array-insert-refusal-and-two-parks.md`.

Next item, evidence-ordered: (1) the driver's next full run must re-baseline and
the `test_yield_block_tail_num_iter` inventory row removed then; (2) the
mutating-`map` crash (`test_obj_array_map_element_root`) — an index-driven walk
with a live size test when the block mentions the receiver in a length-changing
call (cheapest unblock in BLOCKERS); (3) the nil-extension representation rung (a
store past an array's end pads with nils) blocks `Array#insert`,
`array_gap_is_nil`, `test_int_elem_operand_order`,
`test_loop_bounded_index_read` and the M2 `fixable` row
`test_array_pad_through_sequence_receiver`; (4) the masgn index-store lowering
question in the ANALYZER (parked, needs `make test`). The driver's next full run
must confirm **1,454 PASS, DIFF 89, BUILDFAIL 315, REFUSED 7,299** and re-baseline.

Status (iteration 507, 2026-11-02): **`Integer#step` self-return and the
non-numeric step operand land (2 PASS).** Retried iteration 506's program with
the notes it left. Two pieces in the numeric `step` arm: (a) a non-numeric STEP
operand raises Ruby's `ArgumentError: comparison of String with 0 failed` through
the gated `sp_step_bad`; (b) `step`'s SELF-RETURN — the generic self-return wrap
cannot be used (it re-emits the raw POSITIONAL arguments, which Crystal's
`Int#step` rejects with `given 2, expected 0`), so the arm wraps its OWN keyword
spelling in `tap` with BOTH `to:` and `by:` re-emitted; only a block that cannot
BREAK takes the wrap, because a breaking block already propagates its value
through Crystal's own block. `test_step_boxed_operands` BUILDFAIL→**PASS** and
`test_yield_block_tail_num_iter` **DIFF→PASS** (its submitted `step` value
answered nil). Manifest delta is exactly those two programs. The DIFF→PASS leaves
a STALE inventory row that is removed at the next adoption (the full run
re-baselines the corpus first; removing it now makes `crystal_diff_inventory.sh`
report an unclassified DIFF — the iteration-326/327 precedent). Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-step-self-return-landed.md`.

Next item, evidence-ordered: (1) the driver's next full run must re-baseline and
the `test_yield_block_tail_num_iter` inventory row removed then; (2) the boxed
`[]?` dispatch behind `test_poly_dispatch_struct_arg_arm` would let `Slice` join
the rename list; (3) the masgn index-store lowering question in the ANALYZER (why
`[]=` call nodes sit beside the MultiWriteNode) — needs `make test`; (4) the
nil-extension representation rung (a store past an array's end pads with nils)
still blocks `array_gap_is_nil`, `test_int_elem_operand_order`,
`test_loop_bounded_index_read` and the M2 `fixable` row
`test_array_pad_through_sequence_receiver`. The driver's next full run must
confirm **1,454 PASS, DIFF 89, BUILDFAIL 315, REFUSED 7,299** and re-baseline.

Status (iteration 506, 2026-11-02): **`Integer#step` self-return and the
non-numeric step operand — measured and REVERTED (no change).**
`test_step_boxed_operands` (BUILDFAIL) was taken on and three pieces measured:
(a) the non-numeric step operand — Ruby raises `ArgumentError: comparison of
String with 0 failed`, Crystal rejects the type at compile time, so a gated
`sp_step_bad` emits the raise and the program builds past that seam; (b) `step`'s
SELF-RETURN — Ruby answers the receiver (or the break value), Crystal nil — but
the keyword spelling `step(by:, to:)` is claimed by a SPECIAL arm that runs
BEFORE the self-return wrap, so adding `step` to the wrap's integer list never
fires; (c) moving the wrap ahead of the special arms, which then emits POSITIONAL
arguments Crystal's `Int#step` rejects (`given 2, expected 0`). A fourth attempt
wrapping the arm's own spelling in `tap` repeated the block because the wrapped
call must re-emit `by:` as well as `to:`. Every route produced a BUILDFAIL
exposure or a new DIFF, so all were reverted; the program keeps its baseline
BUILDFAIL. Notes: the keyword `step` arm must wrap itself (keeping `to:` AND
`by:`), and only the no-break case needs `tap` (a breaking block propagates its
value through Crystal's own block). Recorded in
`experiments/2026-11-02-step-self-return-reverted.md`.

Next item, evidence-ordered: (1) `test_step_boxed_operands` with the notes above
(the keyword `step` arm wrapping itself, `to:` and `by:` both re-emitted); (2) the
boxed `[]?` dispatch behind `test_poly_dispatch_struct_arg_arm` would let `Slice`
join the rename list; (3) the masgn index-store lowering question in the ANALYZER
(why `[]=` call nodes sit beside the MultiWriteNode) — needs `make test`; (4) the
nil-extension representation rung (a store past an array's end pads with nils)
still blocks `array_gap_is_nil`, `test_int_elem_operand_order`,
`test_loop_bounded_index_read` and the M2 `fixable` row
`test_array_pad_through_sequence_receiver`. The driver's next full run must
confirm **1,452 PASS, DIFF 90, BUILDFAIL 316, REFUSED 7,299** and re-baseline.

Status (iteration 505, 2026-11-02): **a user class named `Channel` under the
`Sp_` spelling (3 REFUSED→PASS).** The stdlib-collision rename landed at
iteration 292 only for `Value`/`Box`; iteration 495 measured that widening it
needs the CONSTRUCTOR site, and this turn found all the remaining spellings. A
user class named `Channel` cannot be opened in Crystal (`Channel(T)` is a
generic); besides the declaration, three sites emitted the bare Ruby name:
`cr_emitted_class_name` (per-class `sp_box`/`sp_box_send` helpers) had its own
hardcoded `Value`/`Box` test — now the shared `cr_sp_renamed_leaf` predicate on
the class's own leaf; the const path's parent segment and leaf; and the
CONSTRUCTOR receiver, because `c = Channel.new` reaches the constant read through
`cr_emit_expr`'s `NK_ConstantReadNode` case BEFORE the const-path tail, so a
renamed user-class constant is now spelled by `cr_class_type_name` at the top of
that case. `test_rows_value_dropped_begin`, `..._case` and `..._elsif`
REFUSED→**PASS** (byte-identical). Manifest delta is 4 programs (the three gains
plus `test_module_function_namespace`, whose emission changed and which still
passes); the 11-program Channel/Slice subset is 3 PASS / 8 REFUSED, all baseline
statuses. Measured and NOT included: renaming `Slice` too gave 3 PASS but one
REFUSED→BUILDFAIL (`test_poly_dispatch_struct_arg_arm`: the widened element union
`Sp_Slice | Tag` needs a boxed `[]?` dispatch), so the rename list is limited to
the names measured end to end (`Value`, `Box`, `Channel`). Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-user-class-named-channel.md`.

Next item, evidence-ordered: (1) the boxed `[]?` dispatch behind
`test_poly_dispatch_struct_arg_arm` would let `Slice` join the rename list (and
is the same seam as the boxed-container read cluster); (2) the masgn index-store
lowering question in the ANALYZER (why `[]=` call nodes sit beside the
MultiWriteNode) before any further index-target work — needs `make test`; (3) the
nil-extension representation rung (a store past an array's end pads with nils)
still blocks `array_gap_is_nil`, `test_int_elem_operand_order`,
`test_loop_bounded_index_read` and the M2 `fixable` row
`test_array_pad_through_sequence_receiver`; (4) a Ruby-exact `Float#to_s` (dtoa)
for `test_time_to_f_nanosecond_count` (widest blast radius, wants a full-run
rung). The driver's next full run must confirm **1,452 PASS, DIFF 90, BUILDFAIL
316, REFUSED 7,299** and re-baseline.

Status (iteration 504, 2026-11-02): **index-target masgn with a static-length
simulation — measured and REVERTED (no change).** Second attempt at the
INDEX-target shape, this time simulating the receiver's length statically from
its own array-literal write (`a[i] = v` for `i < len`, `a << v` for `i == len`,
anything past the simulated length refused because it would need the parked nil
padding). The arm never fired: the mutator scan protecting the simulation found
`[]=` CALL nodes on the receiver in the same scope — the analyzer/desugarer
lowers the masgn's own index stores into `[]=` calls BESIDE the MultiWriteNode
(siblings, not descendants, so an ancestor test does not exclude them). The shape
needs that lowering understood first: either those `[]=` calls are the real
emission point (and the MultiWriteNode is a leftover) or the simulation must
account for them; emitting both would double-assign. Reverted; tree at HEAD, gate
green. Recorded in
`experiments/2026-11-02-index-target-length-sim-reverted.md`.

Next item, evidence-ordered: (1) understand the masgn index-store lowering in the
ANALYZER (why `[]=` call nodes exist beside the MultiWriteNode) before any further
index-target work — this is an analyzer question and needs `make test`; (2) the
`nil-extension` representation rung (a store past an array's end pads with nils)
still blocks `array_gap_is_nil`, `test_int_elem_operand_order`,
`test_loop_bounded_index_read` and the M2 `fixable` row
`test_array_pad_through_sequence_receiver` — the largest coherent representation
item left; (3) a Ruby-exact `Float#to_s` (dtoa) for `test_time_to_f_nanosecond_count`
(widest blast radius, wants a full-run rung); (4) the `Channel`/`Slice` rename
needs the constructor (and likely `is_a?`/`case`) sites converted. The driver's
next full run must confirm **1,449 PASS, DIFF 90, BUILDFAIL 316, REFUSED 7,302**
and re-baseline.

Status (iteration 503, 2026-11-02): **index-target multiple assignment —
measured and REVERTED (no change).** The rest of the `multi-assign with a
non-local target` bucket: three `require`/`load` word tests share
`r = [+"q"]; r[0], r[1] = +"ab", +"cd"`. Ruby evaluates every RHS value and then
assigns left to right, so an arm emitted a temp per value and then a native store
per target (notes: an index target has no enum kind in the node table — the Prism
type string `IndexTargetNode` is the handle — and its `arguments` field is the
ARGUMENTS NODE, so the index is `nt_arr(target's arguments, "arguments")`). All
three built and then DIFFed: `r[1_i64] = ...` raises Crystal's IndexError because
**Crystal's `Array#[]=` does not append at index == size**, while Ruby's store
grows the array and PADS WITH NILS past the end. A grow helper can append for
`i == a.size` but cannot pad a concrete `Array(T)` — that is the parked
nil-extension rung — and a helper that raises past the end would turn three
REFUSED programs into DIFFs, which the contract forbids. Reverted; the tree is at
HEAD and the gate green. Recorded in
`experiments/2026-11-02-index-target-masgn-reverted.md`.

Next item, evidence-ordered: (1) the `nil-extension` representation rung (a store
past an array's end pads with nils) now blocks BOTH the index-target masgn and
the parked `array_gap_is_nil`/`test_int_elem_operand_order`/
`test_loop_bounded_index_read` programs, and the M2 `fixable` row
`test_array_pad_through_sequence_receiver` — it is the largest coherent
representation item left; (2) the rest of the masgn bucket: `*i4, g4 = *x` splat
targets, depth-2 nesting, `(@a, @b), c = pair`; (3) a Ruby-exact `Float#to_s`
(dtoa) for `test_time_to_f_nanosecond_count` (widest blast radius, wants a
full-run rung); (4) the `Channel`/`Slice` rename needs the constructor (and
likely `is_a?`/`case`) sites converted. The driver's next full run must confirm
**1,449 PASS, DIFF 90, BUILDFAIL 316, REFUSED 7,302** and re-baseline.

Status (iteration 502, 2026-11-02): **a nested multiple-assignment target (1
REFUSED→PASS).** `print`/`p` routing was measured first and is already correct for
render-only parameters (a probe over an SpStr, an Integer and nil matches CRuby),
so that frontier item closed as a no-op. The turn took the `a multi-assign with a
non-local target` bucket and landed its first honest slice: one level of nesting
with all-local leaves. `(t, u), v = [s, 1], 2` destructures STATICALLY out of the
RHS array literal — each element bound to a temp once, in Ruby's left-to-right
order, with a nested group's own literal destructured the same way — so the types
stay exact (a union array would break a later `t << "!"`). A nested element that
is a CALL (`x, (y, z) = s.upcase!, [...]`, which binds a `String?`) keeps the
refusal (measured: it emitted `sp_store_any(nil, ...)`). Notes: the analyzer's
node table has no enum kind for a nested target (the Prism type string
`MultiTargetNode` is the handle), and the RHS of the multi-rights form arrives as
ONE `ArrayNode` in `value` with an EMPTY `rights` list.
`test_string_nested_masgn_target` REFUSED→**PASS**, byte-identical; the
deeper/effects co-cases keep their REFUSED status. Manifest delta is exactly that
one program. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-02-nested-masgn-target.md`.

Next item, evidence-ordered: (1) the rest of the `multi-assign with a non-local
target` bucket — INDEX targets (`a[0], a[1] = ...`), deeper nesting, and
`(@a, @b), c = pair`; (2) a Ruby-exact `Float#to_s` (dtoa) would unblock
`test_time_to_f_nanosecond_count` but has the widest blast radius, so it wants a
full-run rung; (3) the `Channel`/`Slice` rename needs the constructor (and likely
`is_a?`/`case`) sites converted; (4) `test_splat_into_fixed_arity_builtin`'s
`two(*k)` splat is gated inside `analyze.c` and needs `make test`. The driver's
next full run must confirm **1,449 PASS, DIFF 90, BUILDFAIL 316, REFUSED 7,302**
and re-baseline.

Status (iteration 501, 2026-11-02): **CRuby's `rb_invcmp` for `String#<=>` with
a foreign operand (1 BUILDFAIL→PASS).** `test_string_cmp_object_operand`
documents the protocol: `"abc" <=> obj` tries the operand's `to_str`, else asks
the OPERAND to compare itself with the string and NEGATES the
rb_cmpint-normalised answer — nil when the operand has no `<=>` or answers nil —
and an ORDERED comparison raises ArgumentError (`comparison of String with Bare
failed`). Crystal's `String#<=>` and `String#<` take only a String, so two gated
helpers carry it: `sp_str_cmp_other` (to_str, then invcmp with normalisation and
Ruby's ArgumentError for a non-Integer answer) and `sp_cmp_str_fail` (the
guaranteed raise, rendering the operand by VALUE for the immediate kinds and by
class name otherwise, as `cmp_failed` does). Both arms fire only for a definite
non-String operand; the known-scalar matrix keeps its static nil fold and a
poly/unknown operand is left alone. Measured trap: a SYMBOL comparison is
desugared to a String one (`:s <=> y` arrives as `:s.to_s <=> y`), so the
rewritten receiver was read as a String and answered -1 where Ruby answers nil;
the arm now skips a `to_s` call whose receiver is a SymbolNode.
`test_string_cmp_object_operand` BUILDFAIL→**PASS**, byte-identical on all 17
lines; manifest delta is exactly that one program. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-string-spaceship-invcmp.md`.

Next item, evidence-ordered: (1) `print`/`p` deserve the same `sp_puts_val`-style
routing the puts rung added (a render-only parameter's SpStr instantiation must
keep Ruby's rendering rule); (2) a Ruby-exact `Float#to_s` (dtoa) would unblock
`test_time_to_f_nanosecond_count` but has the widest blast radius, so it wants a
full-run rung; (3) the `Channel`/`Slice` rename needs the constructor (and likely
`is_a?`/`case`) sites converted; (4) `test_splat_into_fixed_arity_builtin`'s
`two(*k)` splat is gated inside `analyze.c` and needs `make test`. The driver's
next full run must confirm **1,448 PASS, DIFF 90, BUILDFAIL 316, REFUSED 7,303**
and re-baseline.

Status (iteration 500, 2026-11-02): **`test_share_strings_boxed_puts` lands (1
BUILDFAIL→PASS).** Four pieces, each measured. (1) `str = (value || TEXT).dup`
followed by `str.gsub!` was a build error because the dup-to-SpStr binding arm
demanded a TY_STRING receiver and the analyzer leaves `(value || TEXT)` poly; the
arm now also accepts the `||` DEFAULT shape (Crystal's `||` drops the Nil arm, so
a String on one side makes the emitted value a String — `cr_dup_or_stringish`),
while widening it to ANY poly receiver was measured to break
`test_dup_untyped_index_write_shape` (`SpStr.new(node)` on an `Array(SpValue)`),
so only the `||` shape is claimed. (2) `puts copy_text(...)` needed the call in
`spstr_returns`, so the returns scan now asks the emitter's own dup rule: a tail
LOCAL whose write is a `dup`/`clone` of a String-ish value the scope then MUTATES
is the mutable buffer. (3) A parameter whose EVERY body use is a mere RENDER (the
single receiverless argument of puts/print/p/pp) now DROPS its `String | SpStr`
mark instead of being refused — the untyped parameter monomorphizes per call
site, exactly Ruby's dynamic typing. (4) `puts` on such a parameter asks the
gated `sp_puts_val`, whose SpStr arm keeps Ruby's trailing-newline rule for the
SpStr instantiation while a generic arm answers the others. Manifest delta is
EXACTLY one program: `test_share_strings_boxed_puts` BUILDFAIL→**PASS**,
byte-identical on all 13 lines. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Recorded in
`experiments/2026-11-02-share-strings-puts-landed.md`.

Next item, evidence-ordered: (1) CRuby's `rb_invcmp` protocol for `String#<=>`
with a foreign operand (`test_string_cmp_object_operand`: the operand compares
itself, negated, plus `to_str` coercion and non-Integer-answer normalisation);
(2) the four render/marking seams this rung touched suggest a `sp_puts_val`-style
routing for `print`/`p`; (3) a Ruby-exact `Float#to_s` (dtoa) would unblock
`test_time_to_f_nanosecond_count` but has the widest blast radius, so it wants a
full-run rung; (4) the `Channel`/`Slice` rename needs the constructor (and likely
`is_a?`/`case`) sites converted. The driver's next full run must confirm **1,447
PASS, DIFF 90, BUILDFAIL 317, REFUSED 7,303** and re-baseline.

Status (iteration 499, 2026-11-02): **an SpStr arm in the `sp_puts` Array
flattener (latent divergence closed, no status move).** `Kernel#puts` flattens
an Array argument through `sp_puts`, whose element arm called Crystal's generic
`puts` — which always appends a newline — so an SpStr element that already ends
with one (`puts [+"b\n", 8]`) printed an extra blank line where CRuby prints
one (probed). The flattener now has an `e.is_a?(SpStr)` arm spelling
`puts(e.to_s)`, the same String-overload rule the direct `puts <SpStr>` arm
already used. Manifest delta is 6 programs, all of which use the flattener: 5
baselined PASSes hold and 1 pre-existing DIFF
(`test_class_own_to_s_inspect_display`, a user-class `to_s`/`inspect` gap) is
unchanged. `test_share_strings_boxed_puts` still needs the dup-to-SpStr binding
arm to accept a POLY receiver plus the marked-parameter widening. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-puts-flattener-spstr.md`.

Next item, evidence-ordered: (1) `test_share_strings_boxed_puts`: the dup-to-SpStr
binding arm must accept a POLY receiver (`str = (value || TEXT).dup`; the
analyzer leaves that union) and the marked `(SpStr | String | Nil)` parameter
must take a definite Integer — together they are the program's last two pieces;
(2) CRuby's `rb_invcmp` protocol for `String#<=>` with a foreign operand; (3) a
Ruby-exact `Float#to_s` (dtoa) for `test_time_to_f_nanosecond_count` (widest
blast radius, wants a full-run rung); (4) the `Channel`/`Slice` rename needs the
constructor (and likely `is_a?`/`case`) sites converted. The driver's next full
run must confirm **1,446 PASS, DIFF 90, BUILDFAIL 318, REFUSED 7,303** and
re-baseline.

Status (iteration 498, 2026-11-02): **a `<=>` on a nilable receiver with a
user-class operand named (1 BUILDFAIL→REFUSED).** `test_boxed_reopened_spaceship`
(`p int_or_nil <=> Co.new`) has a NILABLE receiver (`Int64 | Nil`) with a
user-class operand: Ruby answers nil for the nil arm and, for the non-nil arm,
the receiver class's own `<=>` if it has one and otherwise the OPERAND's
(`rb_invcmp`, negated; nil when that answers nil). The emitted value is a Crystal
`T?` union, so the native call does not compile and the reversal protocol is not
modelled — the shape is refused by name. Measured alternative, REVERTED:
emitting `(x.nil? ? nil : x <=> y)` builds but DIFFs, because Crystal's
`Int64#<=>(Co)` resolves to the stdlib overload (nil) rather than the program's
reopened `Integer#<=>` (7). Two other rungs were sized without landing:
`test_share_strings_boxed_puts` needs the dup-to-SpStr binding arm to accept a
POLY receiver (`(v || TEXT).dup`) so the mutable handle exists, an SpStr arm in
the `sp_puts` Array flattener (a latent extra-blank-line divergence no baselined
PASS exercises), and the marked-parameter widening; and
`test_splat_into_fixed_arity_builtin`'s `two(*k)` splat is gated inside
`analyze.c` (`splat_builtin_arity` of a non-builtin name), an ANALYZER change
that needs `make test`. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Recorded in
`experiments/2026-11-02-nilable-receiver-spaceship.md`.

Next item, evidence-ordered: (1) an SpStr arm in the `sp_puts` Array flattener
(a small latent divergence; wants a subset of every program that prints an
array); (2) `test_share_strings_boxed_puts`'s dup-to-SpStr binding for a POLY
receiver plus the marked-parameter widening; (3) CRuby's `rb_invcmp` protocol
for `String#<=>` with a foreign operand; (4) a Ruby-exact `Float#to_s` (dtoa) for
`test_time_to_f_nanosecond_count` (widest blast radius, wants a full-run rung).
The driver's next full run must confirm **1,446 PASS, DIFF 90, BUILDFAIL 318,
REFUSED 7,303** and re-baseline.

Status (iteration 497, 2026-11-02): **a comparator overload for a reopened
`Integer` (no PASS move).** A program that reopens `class Integer` and defines
`<=>` is declared as `struct Int`, but the comparator overload the `sp_cmp_any`
machinery emits for a class defining `<=>` was spelled from the RUBY name
(`def sp_cmp_user(x : Integer, y : Integer)`), which Crystal rejects
(`undefined constant Integer`). It now maps `Integer` to Crystal's native `Int`,
the same spelling the declaration uses; `test_boxed_reopened_spaceship` then
stops on its next seam (a NILABLE Integer receiver), so no status moves.
Extending iteration 496's `sp_cmp_nil_any` arm to a nilable local was measured
and REVERTED: the program's own `Integer#<=>` must answer 7 for
`int_or_nil <=> Co.new` while the helper's generic path answers nil, so the
faithful spelling needs a nil-tolerant dispatch onto the program's method. The
other two `<=>` exposures were sized: `test_string_cmp_object_operand` needs
CRuby's `rb_invcmp` protocol (the operand compares itself, negated, plus `to_str`
coercion and non-Integer-answer normalisation) and `test_time_cmp_nilable_operand`
needs a Time arm in the SpValue `Raw` union (an UNCONDITIONAL runtime edit that
wants a full run). Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-02-integer-comparator-overload.md`.

Next item, evidence-ordered: (1) `test_share_strings_boxed_puts` remains an
honest refusal and a possible PASS (rendering-use union widening + `puts`
routing for a may-be-SpStr value, an SpStr-returning call, and the `sp_puts`
element flattener); (2) CRuby's `rb_invcmp` protocol for `String#<=>` with a
foreign operand (`test_string_cmp_object_operand`); (3) a Ruby-exact
`Float#to_s` (dtoa) would unblock `test_time_to_f_nanosecond_count` but has the
widest blast radius, so it wants a deliberate full-run rung; (4) the
`Channel`/`Slice` rename needs the constructor (and likely `is_a?`/`case`) sites
converted. The driver's next full run must confirm **1,446 PASS, DIFF 90,
BUILDFAIL 319, REFUSED 7,302** and re-baseline.

Status (iteration 496, 2026-11-02): **`<=>` with a nil/boxed operand (4
REFUSED→PASS, 4 exposures).** The survey's largest cheap-looking sole-obstacle
bucket (15 programs): every `<=>` with a nil or boxed (poly) operand was refused
because Crystal's `Nil` has no `<=>` and a boxed value has no Int-returning one.
Ruby's rules are `nil <=> nil` = 0, `nil <=> x` / `x <=> nil` = nil, and nil for
an incomparable pair — `<=>` never raises. A gated `sp_cmp_nil_any(x, y) : Int32?`
answers exactly that (0 for two nils, nil when either is nil, else
`sp_cmp_any`'s answer or nil where it would raise), with both operands emitted
nil-tolerantly (a nilable local otherwise asserts). A first cut that used it
inside sort blocks exposed a SORT-ORDER divergence
(`test_string_sort_block_param_handle`: a mutating comparator observes CRuby's
comparison order), so the comparator position keeps its named refusal (the
enclosing `sort`/`sort_by`/`min`/`max`/... block is found through the parent
map). Manifest delta is 8 programs: **4 REFUSED→PASS**
(`test_issue_3311_time_poly_compare`, `test_nil_spaceship_variable`,
`test_spaceship_incomparable_nil`,
`test_yield_receiver_spaceship_site_kinds`) and 4 REFUSED→BUILDFAIL exposures
recorded as debt (`test_array_spaceship`: a user `<=>` whose parameter is an Int
beside a String; `test_boxed_reopened_spaceship`: `undefined constant Integer`;
`test_string_cmp_object_operand`: `String#<=>` with a user object;
`test_time_cmp_nilable_operand`: `sp_box` has no Time overload). Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-spaceship-nil-boxed.md`.

Next item, evidence-ordered: (1) the four `<=>` exposures above are each a small
independent seam (a `sp_box(Time)` overload, `Integer` as an emitted type name
for a user class's `<=>` parameter, `String#<=>` with a foreign operand
answering nil); (2) `test_share_strings_boxed_puts` remains an honest refusal
and a possible PASS (rendering-use union widening + `puts` routing); (3) a
Ruby-exact `Float#to_s` (dtoa) would unblock `test_time_to_f_nanosecond_count`
but has the widest blast radius, so it wants a deliberate full-run rung; (4) the
`Channel`/`Slice` rename needs the constructor (and likely `is_a?`/`case`) sites
converted. The driver's next full run must confirm **1,446 PASS, DIFF 90,
BUILDFAIL 319, REFUSED 7,302** and re-baseline.

Status (iteration 495, 2026-11-02): **`Thread.current[...]` named; three dead
ends measured (2 BUILDFAIL→REFUSED).** `test_poly_class_writer_value` and
`test_thread_current_storage_only` died on `undefined method '[]' for Thread`:
Ruby's `Thread.current[:k]` / `Thread.current[:k] = v` is a MAP on the current
thread, Crystal's Thread has no such map and the backend models no per-thread
slots, so the call-special path now names the shape beside the existing
`Fiber[...]` refusal. Both programs become honest refusals (manifest delta
exactly those two rows). Three rungs were measured and reverted: `Integer#pred`
in the allowlist (Crystal's `Int#pred` is exact, but over the 6 programs that
mention `.pred` it gives 0 PASS and 1 new DIFF on the 64-bit promote family,
which is parked); the `undefined constant NoMethodError` seam behind
`test_time_to_f_nanosecond_count` (builds, then DIFFs on Crystal's
shortest-round-trip `Float#to_s` versus CRuby's `1790544731.5609999`, plus a
missing `sp_to_f_any(x : Time)` arm); and a leaf-based `Sp_` rename for user
classes named `Channel`/`Slice` (`cr_sp_renamed_leaf` wired through the
declaration, constant path and type positions — 0 PASS, 4 REFUSED→BUILDFAIL
because the CONSTRUCTOR call site still spells the bare generic name). Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-thread-current-refusal.md`.

Next item, evidence-ordered: (1) `test_share_strings_boxed_puts` remains an
honest refusal and a possible PASS (rendering-use union widening + `puts`
routing for a may-be-SpStr value, an SpStr-returning call, and the `sp_puts`
element flattener); (2) a Ruby-exact `Float#to_s` (dtoa) would unblock
`test_time_to_f_nanosecond_count` but has the widest blast radius of any helper
change, so it wants a deliberate full-run rung; (3) the `Channel`/`Slice` rename
needs the constructor (and likely `is_a?`/`case`) sites converted before it can
land; (4) `String#gsub`/`sub` remain a multi-rung program (blockless `gsub`
answers an Enumerator the backend does not model). The driver's next full run
must confirm **1,442 PASS, DIFF 90, BUILDFAIL 315, REFUSED 7,310** and
re-baseline.

Status (iteration 494, 2026-11-02): **Time arithmetic with Ruby's exact-number
operand (1 REFUSED→PASS).** The exposure iteration 492's `between?` rung left
behind (`test_time_operand_type_errors`, first seam `Time + Time`). Ruby's Time
arithmetic reads its operand as an EXACT NUMBER, probed directly: `t + t` raises
TypeError `time + time?`, `t + "x"` raises TypeError `can't convert String into
an exact number`, `u - t` is the FLOAT seconds between the instants (86400.0),
`t + 60` is a Time sixty seconds later and `t - 1.5` keeps the fraction.
Crystal's `Time#+` takes only a `Time::Span` and defines no `Time + Time`, so
every shape was a build error. An arm before the Time comparison arm dispatches
on the operand's STATIC kind so each helper keeps a concrete return type (a
union would break `(u - t).to_i`, which Ruby answers as an Integer):
`sp_time_add_time` (raises `time + time?`), `sp_time_add_num` /
`sp_time_sub_num` (`x ± y.seconds`), `sp_time_diff` (`(x - y).total_seconds`,
Float64) and `sp_time_arith_bad` (the exact-number TypeError for any other
definite kind). POLY/unknown operands keep the old path; the helpers are gated
and pull in `class TypeError < Exception` through the existing flag.
`test_time_operand_type_errors` REFUSED→**PASS**, byte-identical on all 6 lines.
Manifest delta is exactly two programs (that one and
`test_time_to_f_nanosecond_count`, which stays BUILDFAIL on a pre-existing
unrelated `NoMethodError` seam). Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-time-arithmetic.md`.

Next item, evidence-ordered: (1) `test_share_strings_boxed_puts` remains an
honest refusal and a possible PASS (rendering-use union widening + `puts`
routing for a may-be-SpStr value, an SpStr-returning call, and the `sp_puts`
element flattener — the last two are latent divergences no baselined PASS
exercises); (2) `String#gsub`/`sub` remain a multi-rung program (blockless
`gsub` answers an Enumerator the backend does not model); (3) the
`undefined constant NoMethodError` seam in the `to_f` conversion helper
(`test_time_to_f_nanosecond_count`); (4) the `hh[k] = v` BUILDFAIL family lives
in the UNCONDITIONAL `sp_hash_store_any` helper and needs a full-run validation.
Measured earlier and NOT landable: the M2 `array-index-semantics` fixable row
(needs a parenthesised-sequence gap receiver AND a nilable-ivar gap model). The
driver's next full run must confirm **1,442 PASS, DIFF 90, BUILDFAIL 317,
REFUSED 7,308** and re-baseline.
Status (iteration 493, 2026-11-02): **`clamp` with a union/nil bound, and Ruby's
comparison-error text (1 REFUSED→PASS).** The union-bound `clamp` seam left by
iteration 492 (`test_str_between_boxed_bound`). Ruby's rules, probed:
`"12".clamp("1", 99)` raises `comparison of String with 99 failed`,
`"12".clamp(99, "z")` raises `comparison of Integer with String failed`, an
inverted pair raises `min argument must be less than or equal to max argument`,
and a nil bound means "no bound". Three things were missing: a clamp spelling
that compares through Ruby's `<=>` (Crystal's `Comparable#clamp` demands one
comparable type, so a `String | Int64` bound does not compile), the
min-versus-max check ahead of the value compares, and Ruby's comparison-error
TEXT — `sp_cmp_user` (used by sort and `between?`) printed the CLASS NAME for
both sides while Ruby renders the right operand by VALUE for the immediate kinds
(`99`, `1.5`, `:sym`) and by class name otherwise (`String`). Landed:
`sp_cmp_user` follows Ruby's rule; a gated `sp_clamp_any` does the min/max check
and the nil-bound compares through `sp_cmp_any`; and the all-String
`sp_clamp_str` takes `String?` bounds (the analyzer types a nilable String bound
as TY_STRING, so the arm fired and Crystal rejected it) with the same nil-bound
rule. `test_str_between_boxed_bound` REFUSED→**PASS**, byte-identical on all 8
lines. Manifest delta is 34 programs (that gain plus 33 whose helper text moved);
the whole subset re-ran through the corpus harness: 28 PASS (23 held + 5 gains),
5 BUILDFAIL and 1 DIFF, none changed. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-clamp-union-bound.md`.

Next item, evidence-ordered: (1) `test_share_strings_boxed_puts` remains an
honest refusal and a possible PASS (rendering-use union widening + `puts`
routing for a may-be-SpStr value, an SpStr-returning call, and the `sp_puts`
element flattener — the last two are latent divergences no baselined PASS
exercises); (2) `test_time_operand_type_errors` is now an exposure whose first
seam is `Time + Time` (Ruby raises; the emitter has no Time arithmetic arm);
(3) `String#gsub`/`sub` remain a multi-rung program (blockless `gsub` answers an
Enumerator the backend does not model); (4) the `hh[k] = v` BUILDFAIL family
lives in the UNCONDITIONAL `sp_hash_store_any` helper and needs a full-run
validation. Measured and NOT landable earlier: the M2 `array-index-semantics`
fixable row (needs a parenthesised-sequence gap receiver AND a nilable-ivar gap
model). The driver's next full run must confirm **1,441 PASS, DIFF 90, BUILDFAIL
317, REFUSED 7,309** and re-baseline.
Status (iteration 492, 2026-11-02): **`Comparable#between?` (4 REFUSED→PASS, 2
exposures).** Ruby's `between?(min, max)` is `self >= min && self <= max` after
evaluating the receiver and then both bounds; Crystal's `Comparable` has no
`between?` at all (measured: `undefined method 'between?' for Money/String`),
which is why the name sat in the refusal bucket and was a sole obstacle for three
programs. The emitter now spells it through a gated `sp_between?` helper whose
compares go through the existing `sp_cmp_any` (Ruby's `<=>` semantics and its
ArgumentError for an incomparable pair) rather than Crystal's `>=`, because a
bound can be a UNION at run time (`Int64 | String` from one local) that no single
`>=` overload accepts; the operands are function arguments, so
receiver-then-both-bounds evaluation order is Ruby's by construction. The nil
test sits exactly where Ruby's compare would run, so the first compare's `false`
still short-circuits before the second bound's nil is looked at. The arm fires
for an Integer/Float/String/Time receiver, a user class defining `<=>`, and a
POLY/unknown receiver when no program method is named `between?`. Manifest delta
is 8 programs: **4 REFUSED→PASS** (`test_issue_2961`, `test_issue_3170`,
`test_str_between_nil_bound`, `test_time_between_clamp`), 2 REFUSED→BUILDFAIL
exposures that move to their next seam (`test_str_between_boxed_bound` →
`String#clamp` with a union bound; `test_time_operand_type_errors` → `Time +
Time`), and 2 baselined PASSes whose spelling changed and still pass
(`test_symbol_clamp`, `test_matchdata_value_varargs_symstr`). The same turn
triaged the M2 `fixable` row `test_array_pad_through_sequence_receiver` and
measured it as NOT a parenthesis fix: the gap pre-pass only recognises a store
whose receiver is a bare local, and the program's third case stores through an
IVAR, which has no nilable-gap model at all (two representation pieces, recorded
in the experiment note; the row stays `fixable`). Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-comparable-between.md`.

Next item, evidence-ordered: (1) `test_share_strings_boxed_puts` remains an
honest refusal and a possible PASS (rendering-use union widening + `puts`
routing for a may-be-SpStr value, an SpStr-returning call, and the `sp_puts`
element flattener — the last two are latent divergences no baselined PASS
exercises); (2) the union-bound `clamp` seam behind
`test_str_between_boxed_bound` (Crystal's `Comparable#clamp` cannot take a
`Int64 | String` bound; the same `sp_cmp_any` spelling `between?` now uses would
apply); (3) `String#gsub`/`sub` remain a multi-rung program (blockless `gsub`
answers an Enumerator the backend does not model); (4) the `hh[k] = v` BUILDFAIL
family lives in the UNCONDITIONAL `sp_hash_store_any` helper and needs a
full-run validation. Measured and NOT landable this turn: the M2
`array-index-semantics` fixable row (needs a parenthesised-sequence gap receiver
AND a nilable-ivar gap model). The driver's next full run must confirm **1,440
PASS, DIFF 90, BUILDFAIL 317, REFUSED 7,310** and re-baseline.
Status (iteration 491, 2026-11-02): **the `String | SpStr` parameter prune
reaches scalar kinds (5 BUILDFAIL→REFUSED).** `cr_scan_spstr_params` marks a
parameter `String | SpStr` when a call site hands it a mutable String, and
`cr_spstr_param_prune` unmarks it — refusing the call site by name — when
another call site hands a user object; a SCALAR kind (Integer, Float, Symbol,
Bool, a container, a Time, ...) slipped through and became a Crystal build
error. The prune now covers every DEFINITE kind other than String/StrBuf/nil/void
(poly and unknown still pass, since such a value may be a String at run time).
Measured trap: the naive extension turned the baselined PASS
`test_primitive_eq_user_class` into a refusal — its
`Sp_Box#==(other : (String | SpStr)?)` is reached from `b == ms` and from
`b == 5`, and the emitted program compiles because Crystal's `Object#==` is a
GENERIC fallback, so a class that narrows its `==` parameter still answers a
non-matching operand (false), exactly what Ruby's own guard does; `==`/`!=` call
sites are skipped and the PASS holds. Manifest delta is exactly five programs,
all BUILDFAIL at the baseline and all now REFUSED with the named reason (no PASS
lost, no new DIFF): `test_share_strings_boxed_puts`,
`test_yield_inplace_face_receiver`, `test_split_poly_recv_regexp`,
`test_share_strings_boxed_hash_key`, `test_index_op_write_user_class`. The
six-program subset reports 1 PASS (held) and 5 REFUSED. Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-spstr-param-prune-scalars.md`.

Next item, evidence-ordered: (1) `test_share_strings_boxed_puts` is now an
honest refusal and a possible PASS — it needs the parameter union widened with
the definite foreign kinds where every body use is a RENDERING use, `puts` of a
may-be-SpStr value through an `SpStr`-first overload, `puts` of a method
returning an SpStr (`copy_text` adds a spurious newline today), and the
`sp_puts` Array flattener routing an SpStr ELEMENT through `to_s` (the last two
are latent divergences no baselined PASS exercises); measured on a hand-patched
`.cr` at iteration 489; (2) `String#gsub`/`sub` remain a multi-rung program
(blockless `gsub` answers an Enumerator the backend does not model); (3)
`Time#to_r` is the seam behind `test_time_in_container_accessors` (parked with
the Rational rung); (4) the `hh[k] = v` BUILDFAIL family lives in the
UNCONDITIONAL `sp_hash_store_any` helper and needs a full-run validation. The
driver's next full run must confirm **1,436 PASS, DIFF 90, BUILDFAIL 315,
REFUSED 7,316** and re-baseline.
Status (iteration 490, 2026-11-02): **Time's `tv_*`/`gmt?` accessor aliases (1
REFUSED→PASS, 1 exposure).** `test/time_subsec_utc` was refused at `g.gmt?`.
Ruby's Time has four exact aliases the backend lacked: `gmt?` IS `utc?`,
`tv_sec` IS `to_i` (Crystal's `to_unix`), and `tv_usec`/`tv_nsec` are
`usec`/`nsec`. `tv_sec`/`gmt?` are renames keyed on a `TY_TIME` receiver (a user
method of the same name always wins); `tv_usec`/`tv_nsec` join the existing
zero-argument `usec`/`nsec` arms. A POLY/unknown receiver keeps the refusal: the
emitted Crystal type is a union there, and the one corpus program that would
benefit (`test_time_in_container_accessors`) is blocked immediately after by
`Time#to_r`, which needs the parked Rational representation. That program was
refused ONLY on `tv_sec`, so it now emits and stops on `to_r` — REFUSED→BUILDFAIL,
recorded as debt to the Rational rung. Manifest delta is exactly those two
programs. The same turn measured and REJECTED an `Array#append` → `push` rename
(the 51 corpus programs mentioning `.append` give 1 PASS and 9
REFUSED→BUILDFAIL exposures — the mixed-container widening tails — the trade
iteration 480 reverted). Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Recorded in `experiments/2026-11-02-time-accessor-aliases.md`.

Next item, evidence-ordered: (1) `String#gsub`/`sub` remain a multi-rung program
(blockless `gsub` answers an Enumerator the backend does not model, plus the
String-pattern block form, arity errors and the bang forms), measured on
`test_splat_gsub_runtime_length`; (2) the remaining `String#dup` exposures: the
`(SpStr | String | Nil)` parameter receiving an Integer (its marking prune knows
only object kinds, not scalar ones — an honest BUILDFAIL→REFUSED) and the
`String#gsub` union argument; (3) `Time#to_r` (Rational) is now the seam behind
`test_time_in_container_accessors` — parked with the Rational rung; (4) the
`hh[k] = v` BUILDFAIL family lives in the UNCONDITIONAL `sp_hash_store_any`
helper and needs a full-run validation. Measured this turn and NOT landable:
assignment chains and control-predicate bindings (each hides a semantic gap),
a compound assignment in value position (0 PASS, 2 exposures), and
`Array#append`→`push` (1 PASS, 9 exposures). The driver's next full run must
confirm **1,436 PASS, DIFF 90, BUILDFAIL 320, REFUSED 7,311** and re-baseline.
Status (iteration 489, 2026-11-02): **a parenthesised binding in value position
(3 REFUSED→PASS).** STATE's top item was measured first and is a multi-rung
program (Ruby's blockless `gsub` answers an Enumerator the backend does not
model, plus the String-pattern block form, the arity errors and the bang forms),
so the frontier was re-measured with the repo's surveys. The
`LocalVariableWriteNode` bucket (14 programs, assignment in an expression
position) was triaged in three measured pieces: assignment CHAINS → 1 new DIFF
(nil-extension gap reads behind the refusal); control predicates with a
`!(x = v).nil?` truthiness spelling (probed: Crystal narrows in the branch) → 1
PASS but 2 new DIFFs (the `regexp` `^`/`$` line anchors) and an EXITDIFF; and
the **parenthesised binding** → 3 PASS with no DIFF. Only the third landed: a
local write now translates when its parenthesised wrapper stands in an ARGUMENT
LIST (`s << (s = +"b")`) or as the value of a wider local/ivar/global assignment
(`$g = (t = s)`). The global-slot pre-pass looks through that binding and knows
a local read whose own single AST write is a mutable String
(`cr_scan_local_spstr_value`; the pre-pass runs before emission, so the tracking
sets are empty there), and `cr_scan_is_spstr` answers for a global read whose
slot is the `String | SpStr` union so a receiving method is marked with that
union instead of a plain `String`. Manifest delta is exactly three programs, all
REFUSED at the baseline and all gains: `test_string_receiver_snapshot_copy`,
`test_string_global_after_mutations`,
`test_string_global_identity_after_mutations` REFUSED→**PASS**. The 14-program
subset reports 3 PASS / 11 still REFUSED / 0 BUILDFAIL / 0 DIFF. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-parenthesised-binding-value-positions.md`.

Next item, evidence-ordered: (1) `String#gsub`/`sub` are a multi-rung program —
the cheapest FIRST piece is a blockless `gsub`/`scan` Enumerator-of-matches
model (14 sole-obstacle programs name `Crystal has no Enumerator`), measured
on `test_splat_gsub_runtime_length`; (2) the remaining `String#dup` exposures
(`String#gsub` with a `Regex | String` union argument, the
`(SpStr | String | Nil)` parameter receiving an Integer — the latter's marking
prune only knows object kinds, not scalar ones); (3) the `SplatNode` bucket (21)
is splat-into-fixed-arity-builtin dispatch; (4) the `hh[k] = v` BUILDFAIL family
is the UNCONDITIONAL `sp_hash_store_any` helper and needs a full-run validation.
Measured and NOT landable this turn: assignment chains and control-predicate
bindings (each hides a semantic gap: nil-extension reads, regexp `^`/`$`), and a
compound assignment in value position (0 PASS, 2 exposures). The driver's next
full run must confirm **1,435 PASS, DIFF 90, BUILDFAIL 316, REFUSED 7,313** and
re-baseline.

Status (adoption, 2026-11-02): **run `20261102-063120` adopted; the two owed
DIFF rows are written and five stale rows removed.** The run was the one
expected at iteration 487 and confirms it exactly: **PASS 1,431 / DIFF 90 /
EXITDIFF 2 / BUILDFAIL 320 / BUILDTIMEOUT 0 / REFUSED 7,316** over 9,159
programs. `crystal_corpus_gate.sh` reports **PASS (1,431 PASS baselined, 0
regressions)** against the 1,405 baseline; its 35 transitions are all forward —
26 to PASS (5 DIFF→PASS, 1 BUILDFAIL→PASS, 20 REFUSED→PASS), 7
REFUSED→BUILDFAIL exposures (the `String#dup` debt plus older ones) and 2
REFUSED→DIFF. The baseline was updated **in place** (35 status rows only, order
preserved). The two new DIFFs are both the nil-extension rung, measured by
re-running the run's binaries: `test_hash_nil_key_local_copy` dies with
`IndexError` on `[5, 6][ARGV.size + 7]` (Ruby answers nil for an out-of-range
dynamic read; `array-index-semantics`/`structural`) and `test_nested_table_iter`
dies destructuring a 2-element row into `|a, b, c|` (Ruby binds `c = nil`;
`nil-extension`/`structural`). Five rows whose programs became PASS were removed
(`test_byref_param_name_group`, `test_i1027`, `test_map_block_string_new_join`,
`test_mutable_str_into_str_array`, `test_string_case_map_default_i`), leaving
**1 fixable** row. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).
Recorded in `docs/internals/crystal-backend.md`; no experiment note (no source
change).

Status (iteration 487, 2026-11-02): **`String#dup` emits the shared-mutable
buffer (+1 PASS, +3 REFUSED→BUILDFAIL exposures).** Ruby's `dup` is a MUTABLE
copy; Crystal's answers an immutable `String`, so `s = "hot".dup; s << "!"` kept
the immutability refusal. Emitting `SpStr.new(recv)` for EVERY String
`dup`/`clone` is manifest-wide and would hand an SpStr back to programs that
treat the copy as a String, so the emitter asks the one question that matters at
the binding site: is this LOCAL the receiver of a String mutator anywhere in its
scope? The new `cr_local_mutated_string` predicate covers the mutator family
(`<<`, `concat`, `[]=`, `replace`, `insert`, `clear`, the bang forms, `setbyte`,
`prepend`), and such a write emits `name = SpStr.new(<receiver>)` and registers
the local in `spstr_locals`. Manifest delta is four programs, all REFUSED at the
baseline: `test_strbuf_local_fresh_rewrite` REFUSED→**PASS** and three
REFUSED→BUILDFAIL exposures — `test_share_strings_boxed_puts` (a
`(SpStr | String | Nil)` parameter receiving an Integer),
`test_splat_gsub_runtime_length` (`String#gsub` with a `Regex | String` union
argument), `test_string_mutation_plus` (Ruby's unary minus on a String,
`p(-("minus"))`). That is the trade iteration 478 rejected at 2 PASS / 7
exposures, here measured at 1/3; it is landed as a sound change but recorded as a
DEBT against M3 — the three exposures are the next items, and the BUILDFAIL count
rises 317 → 320. The rest of the parked rung (`map(&:dup)`/`dup` of an SpStr
array tracked as `Array(SpStr)`, Ruby's out-of-range text in `SpStr#[]=`) is
untouched. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Recorded
in `experiments/2026-11-02-string-dup-mutable-buffer.md`.

Next item, debt-first: (1) Ruby's unary minus on a String (`-"s"` is a frozen
copy; Crystal has no `-` for String) — the cheapest of the three exposures;
(2) `String#gsub` with a `Regex | String` union argument (a dispatch helper);
(3) the `(SpStr | String | Nil)` parameter receiving an Integer (a union
widening); (4) `Array#[]=` with a non-integer index on a concrete Int array
(Ruby's TypeError, currently a build error); (5) `map(&:dup)`/SpStr-array
tracking. Two DIFF rows remain OWED
(`test_hash_nil_key_local_copy`, `test_nested_table_iter`). The driver's next full
run must confirm **1,431** and re-baseline.

Status (iteration 486, 2026-11-02): **a setter assignment's value keeps the
argument's mutable handle (+1 REFUSED→PASS).** `test/attr_assign_value_interp_order`
interpolates `"#{(o.a = s) << "1"}#{o.a = s}"`: the emitter already answers a
setter assignment with its RHS (the write's own return value is discarded, as in
Ruby), so `(o.a = s)` evaluates to `s`, but the tracking predicates did not know
the result is a mutable String, so the `<<` on that value kept the `String is
immutable` refusal. `cr_value_is_spstr` now answers for a CallNode whose name is
a setter (`…=`, not a comparison operator) with exactly one argument — the value
is that argument — and the two-argument `[]=` form answers its VALUE argument
(Ruby's rule too). The item's other half (a constructor argument that is an
already-tracked local) was probed and already passes at HEAD: iteration 485's
call-site scan plus the local tracking cover it. Manifest delta is exactly ONE
program, the target, REFUSED→**PASS**; nothing else changed. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-setter-value-spstr.md`.

Next item: (1) `String#dup` → `SpStr.new(recv)` (the parked mutable-string rung;
`test_issue_3172` needs it and it is manifest-wide, so it wants a full-run
validation); (2) the `Hash.new(default)` boxed carrier with key/value store
plumbing; (3) `Array#[]=` with a non-integer index on a concrete Int array
(`hh[k] = v`) — Ruby's TypeError, currently a build error; (4) the immutable-String
`<<` bucket's remaining source shapes (95 sole-obstacle, now minus the Struct and
attribute-read seams). Two DIFF rows remain OWED to the next adoption
(`test_hash_nil_key_local_copy`, `test_nested_table_iter`). The driver's next full
run must confirm **1,430** and re-baseline.

Status (iteration 485, 2026-11-02): **Struct members built from a mutable String
(+2 REFUSED→PASS).** `S = Struct.new(:a); s = S.new(+"x"); t = s.a; t << "!"`
failed twice: the synthesized member was declared `@a : String` (and the
constructor `@a : String`) while the call site passes `SpStr.wrap("x")` (build
error), and the member read was not recognized as a mutable String, so `<<` kept
the immutability refusal. A Struct has no user-written `initialize`, so the
emitter's ivar write-tracking (`spstr_ivars`, keyed `c<cid>@<name>`) never
records its members — the assignment is synthesized from the constructor call
sites. `cr_ivar_is_spstr` now answers for a Struct member by reading those call
sites (a known mutable String at that position makes the member a mutable slot,
routing through the existing `String | SpStr` declaration path), the synthesized
constructor spells the same union, and `cr_value_is_spstr` answers for a
zero-argument Struct member read (`s.a`) when the member is such a slot — with a
program-defined method of the same name (a non-synthesized scope) shadowing the
reader and keeping the old path. Manifest delta is exactly two programs, both
gains: `test_attr_assign_value_shared_string` and
`test_struct_member_block_param_store` REFUSED→**PASS**. Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-struct-member-spstr.md`.

Next item: (1) the attribute-read seam (`test/attr_assign_value_interp_order`)
and the constructor argument that is an already-tracked LOCAL (the call-site scan
only sees the argument expression as written); (2) `String#dup` → `SpStr.new(recv)`
(the parked mutable-string rung; `test_issue_3172` needs it and it is
manifest-wide, so it wants a full-run validation); (3) the `Hash.new(default)`
boxed carrier with key/value store plumbing; (4) `Array#[]=` with a non-integer
index on a concrete Int array (`hh[k] = v`) — Ruby's TypeError, currently a build
error. Two DIFF rows remain OWED to the next adoption
(`test_hash_nil_key_local_copy`, `test_nested_table_iter`). The driver's next full
run must confirm **1,429** and re-baseline.

Status (iteration 484, 2026-11-02): **object arrays reach the slice/enumerator
block (no PASS move)**, plus three measured dead ends recorded. The
slice/combinatorial enumerator translations (`each_entry`, `each_slice`,
`each_cons`, `slice_before`/`slice_after`, `repeated_permutation`,
`repeated_combination`, `each_index`, …) are guarded on `ty_is_array(recv)`, which
answers only for the SCALAR element kinds, so an array of user objects
(`[H.new]`, TY_OBJ_ARRAY) skipped the translation and kept Ruby's `each_entry`
(not a Crystal method) — measured on `test_object_array_walk_param` and a
matching probe. The guard now accepts `ty_is_obj_array` too. Manifest delta is
exactly one program, which moves from that build error to its NEXT seam
(`hh[k] = v` with a String index on an `Array(Int64)`), so no corpus status
moves. Dead ends measured against the immutable-String `<<` bucket (95 the
largest actionable rung): its container-ELEMENT form ALREADY works at HEAD
(`a = [+"x"]; a[0] << "!"` builds and matches CRuby), and the remaining sites are
plain local appends fed by a method return, a Struct member or an attribute read
— the Struct case needs the member typed `SpStr` AND a new read fact (a
value-model change). `Hash.new(default)` (24) is always left poly by the
analyzer, so neither the concrete `Hash(K,V).new(d)` nor the boxed carrier works
without key/value store plumbing (the arm was built, measured and reverted). The
`class` bucket (23) is `self.class.<cmeth>` — the parked class-value rung — and
the keyword-hash bucket (47) is a one-mapping-each long tail (`warn(category:)`,
`raise(cause:)`, `round(half:)`, `Time.new(in:)`). Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-object-array-enumerator-guard.md`.

Next item, evidence-ordered: (1) the Struct-member SpStr pair (member type +
read fact) — the concrete path into the `<<` bucket, starting at
`test/attr_assign_value_shared_string`; (2) `String#dup` → `SpStr.new(recv)` (the
parked mutable-string rung; `test_issue_3172` needs it, and it is manifest-wide,
so it wants a full-run validation); (3) the `Hash.new(default)` boxed carrier with
key/value store plumbing; (4) `Array#[]=` with a non-integer index on a concrete
Int array (`hh[k] = v`) — Ruby's TypeError, currently a build error. Two DIFF
rows remain OWED to the next adoption (`test_hash_nil_key_local_copy`,
`test_nested_table_iter`). The driver's next full run must confirm **1,427** and
re-baseline.

Status (iteration 483, 2026-11-02): **self-returning iterators with a conditional
break (+1 PASS).** Ruby's elements iterators answer the BREAK value when the block
breaks and the RECEIVER when it never does; Crystal's `each` answers the break
value but nil otherwise, so the call's value cannot tell "broke with nil" from
"did not break", and `tap` cannot express a break at all — which is why
`cr_emit_self_return_wrap` skipped the whole call. It now emits
`(t = recv; hit = false; v = t.each { …; hit = true; break 9 }; hit ? v : t)`,
with the block's own `break` sites setting the flag (the NK_BreakNode arm, only
when the break's nearest enclosing block is the wrapped one — a break inside a
nested block or a `while`/`until`/`for` is left alone), probed against CRuby on
valued/none/bare break shapes first. Three gates: an ALWAYS-breaking block keeps
the plain spelling (`test_valued_break_deep` measured PASS→BUILDFAIL without it:
`Int64#+` rejects `Array(Int64) | Int64`), a concretely-typed call keeps it, and
the union is only emitted where the value is merely rendered (`p`/`puts`/`print`/
`pp`/`inspect` argument). Manifest delta is exactly two programs:
`test_valued_break_recv` REFUSED→**PASS** (it was one of iteration 482's three
owed DIFF rows, so only two are owed now: `test_hash_nil_key_local_copy`,
`test_nested_table_iter`) and `test_block_next_value_join` (answer unchanged).
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-self-return-conditional-break.md`. Known limit: a break
value needed in a TYPED position still keeps the plain spelling (nil on the
no-break path), which needs the analyzer to type the call as the union it is.

Next item: (1) the two owed DIFF rows are added at the next adoption; (2) the
corrected frontier's immutable-String `<<` bucket (95 sole-obstacle) — the
container-element and Struct-member read seams; (3) `Array#compact`/`Hash#compact`
on a boxed carrier keeps nil wrappers (measured divergence, no corpus program
exercises it yet); (4) `Hash.new(default)` in value position (24). The driver's
next full run must confirm **1,427** and re-baseline.

Status (iteration 482, 2026-11-02): **`each_with_index` through the enum
passthrough (+6 PASS).** `each_with_index` is one of the names served by the
analyzer's Ruby-level `Enumerable` fallback: every call site is rewritten onto a
cloned `__enum_each_with_index__<k>`, and the Crystal backend answers those
through `cr_enum_passthrough`. The name was missing from that table, so even
`[1, 2].each_with_index { |x, i| ... }` on a plain Array was REFUSED (the largest
single synthesized-helper bucket: 46 of 65 sole-obstacle programs). It is now
mapped for an **Array or Range** receiver (Crystal yields `(element, index)`,
exactly Ruby's); a Hash receiver keeps the refusal (Ruby yields its `[k, v]`
Array, Crystal a Tuple) and the blockless form keeps it too (Ruby answers an
Enumerator, Crystal an Iterator). A third difference was measured and handled:
Ruby's `each_with_index` answers its RECEIVER where Crystal's answers nil, so a
value-position use evaluates the receiver once into a temp and answers it.
Manifest delta is exactly 12 programs, all REFUSED at the baseline: **6 PASS**
(`test_bundle_int_array`, `test_each_return_value`,
`test_enum_own_arm_typed_receiver`, `test_issue_3190`,
`test_issue_3227_iteration_var`, `test_zip_typed_recv_poly_arg`), 3
REFUSED→DIFF (`test_hash_nil_key_local_copy` runtime IndexError,
`test_nested_table_iter` truncated output, `test_valued_break_recv` conditional
break) and 3 REFUSED→BUILDFAIL exposures (`test_frozen_nul_literal_cache`,
`test_issue_3172`, `test_object_array_walk_param`). The three DIFF rows are OWED
to the next adoption: they cannot be added while the baseline still records the
programs as REFUSED (iteration 326/327 precedent). Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-each-with-index-passthrough.md`.

Next item: the **self-returning iterator with a conditional break**
(`test_valued_break_recv`): `cr_emit_self_return_wrap` declines the whole call
when the block contains any `break`, so the no-break path answers nil where Ruby
answers the receiver. The fix is a `hit` flag injected at every break site
(`(t = recv; hit = false; r = t.each { ... }; hit ? r : t)`), which also covers
`each`/`times`/`upto`/`each_with_index`. After that: the corrected frontier's
immutable-String `<<` bucket (95 sole-obstacle; the container-element and
Struct-member read seams) and `Hash#compact`/`Array#compact` on a boxed carrier
(measured divergence, no corpus program exercises it yet). The driver's next full
run must confirm **1,426** and re-baseline, adding the three owed DIFF rows.

Status (iteration 481, 2026-11-02): **`Array.new(n)` fills nils (+2 PASS) and the
frontier histogram is CORRECTED.** The one-argument size form emitted a bare
`Array.new(n)`, which Crystal cannot type ("can't infer the type parameter T"),
so every such program was a BUILDFAIL. `Array(T).new(n)` is not the fix: Ruby
fills with NIL (`Array.new(3) => [nil, nil, nil]`) while Crystal's one-argument
`Array(T).new(n)` is a CAPACITY hint (measured: size 0), and a typed
`Array(Int64).new(n)` fills zeros. The arm now emits
`sp_arr_new(n, SpValue.new(nil))` — the existing Ruby-faithful constructor — so
the boxed carrier is filled with nils and a negative size answers Ruby's
`negative array size`. Manifest delta is exactly two programs, both gains:
`test_array_new_bare_receiver` (iteration 480's exposure) and
`test_bundle_poly_b1`, BUILDFAIL→**PASS**; nothing else changed. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-array-new-size-and-frontier-correction.md`.

**Correction (important):** iteration 480's sole-obstacle counts were WRONG —
that turn aggregated only the emitter's first-obstacle summary line, so a program
with forty reasons counted as one. Re-measured over all 7,345 refused programs
with `SPINEL_CRYSTAL_WHYS=1` and both prefixes aggregated (what
`scripts/crystal_obstacle_survey.sh` does): **2,024 sole-obstacle programs**, and
the real rungs are class-body statement 155, poly/unknown ivar 144,
immutable-String `<<` 95, lambda/proc 77, pattern matching 70, 64-bit integer
overflow 57, keyword-argument hash in a positional position 47, `method` 39,
`proc` 38, keyword/rest params 32. The `Set` name bucket (92 first-obstacle) is a
mirage: every one of them carries 17-24 reasons from `packages/set/set.rb`, so a
rename buys nothing. The iteration-479/480/481 arms remain sound on
`first`-obstacle evidence, but no frontier claim from iteration 480's table
should be trusted.

Next item, evidence-ordered from the corrected table: (1) the **immutable-String
`<<`** bucket (95 sole-obstacle) — the SpStr read-side seams; its container-element
form needs the element-read fact keyed on the receiver's EMITTED declaration (2
PASS measured at 478, reverted twice for 7 exposures) and the Struct-member form
needs the Struct member type widened to SpStr (`test/attr_assign_value_shared_string`
also shows `S.new(SpStr)` rejected against `@a : String`); (2) `compact` on a
boxed `Array(SpValue)` keeps nil wrappers — a pre-existing divergence now visible
on the Array.new path, fixable with a gated `sp_compact_any`;
(3) `Hash.new(default)` in value position (24); (4) the 64-bit-overflow bucket
(57) needs a BigInt model, so it stays parked. The driver's next full run must
confirm 1,420 and re-baseline.

Status (iteration 480, 2026-11-02): **`frozen?` answered statically (+1 PASS, two
exposures); rest parameters measured and REVERTED.** [CORRECTION, iteration 481:
this entry's "540 of 551 sole-obstacle" / "133 of 133" counts are WRONG — only the
first-obstacle line was aggregated. The corrected sole-obstacle histogram is in
the iteration-481 entry.] The frontier queue was
rebuilt from the corpus run's own first-obstacle logs (the `.emit` first-reason
lines), because STATE's top item had reverted twice. The histogram:
poly/unknown ivar 828, side-effecting class-body statement 729, **keyword/rest
parameters 551**, poly-receiver yield 321, immutable-String `<<` 170, lambda/proc
156. `only` was then measured per bucket by re-running the emitter with
`SPINEL_CRYSTAL_WHYS=1` over just those programs: **keyword/rest parameters has
540 of 551 sole-obstacle** (the largest genuine rung on the board) and
**freeze/frozen? is 133 of 133 sole-obstacle**.

REST PARAMETERS (built, measured, REVERTED): a rest parameter emitted as Crystal's
splat under a synthetic name, rebound at the body top to
`__splat.map { |e| sp_box(e) }` (the analyzer's `TY_POLY_ARRAY`). Over the 157
rest/optional-only programs: **2 PASS, 1 DIFF, 11 REFUSED→BUILDFAIL, 5
BUILDTIMEOUT** (64+-argument calls explode Crystal's splat-tuple inference). The
build failures are next seams (bare `Array#index`, `Tuple#last(n)` on a 64-tuple,
`Array.new` inference, `sp_store_any(Array(Int64), String)`), so clearing this
first obstacle buys exposures faster than PASSes — the same trade iteration 478
rejected. Reverted; the def-side binding itself is sound (a 3-line probe printed
CRuby's answers) and is recorded for a later attempt that handles the 64+-argument
tail first.

`frozen?` (LANDED): Ruby answers true for an immediate value and for an object
some `freeze` call froze. The emitter now pre-scans the program for a `freeze`
call (or a user method of that name) and answers `true` for the immediate kinds
(Integer/Bigint/Float/Symbol/nil/true/false/Rational/Complex) and `false` for
every other kind whose answer is then static. Excluded: String (Spinel's literal
model freezes literals while CRuby does so only under `# frozen_string_literal:
true`, and the parser option is forced on for every file so the pragma is not
observable), Range and Regexp (their literal forms are frozen at creation,
`dup`/`Regexp.new` are not), poly/unknown receivers and boxed ones. Over the 50
`frozen?`-sole-obstacle programs: 1 PASS (`test_issue_3004`), 2
REFUSED→BUILDFAIL (`test_array_new_bare_receiver`, `test_poly_str_hash_keys_boxed`
— both next seams, recorded), 47 still refused. Manifest delta is exactly those
three programs. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-02-rest-params-reverted-frozen-predicate.md`.
Next item: the frontier is now evidence-ordered — (1) the **keyword/rest
parameter** rung (540 sole-obstacle) needs its 64+-argument/Tuple tail handled
first, then a re-measure; (2) `freeze` itself (61 sole-obstacle programs) needs a
frozen bit or a tracked-frozen-local model (Ruby's FrozenError on mutation is the
honesty test); (3) `Array.new` generic inference and `sp_store_any(Array(Int64),
String)` (the two exposures) are cheap, precise seams; (4) the element-read SpStr
fact keyed on the emitted declaration (2 PASS measured at 478, reverted twice).
The driver's next full run must confirm 1,418 and re-baseline.

Status (iteration 479, 2026-11-02): **`String#swapcase` applies FULL case mapping
(1 DIFF→PASS).** The last `fixable` `string-faces` row closed. The emitted
`sp_str_swapcase` flipped each character with `c.uppercase? ? c.downcase :
c.upcase` on a Crystal `Char` — SIMPLE one-codepoint mapping — while Ruby maps
fully (`"ß".swapcase == "SS"`, `"İ".swapcase == "i̇"`, `"Straße".swapcase ==
"sTRASSE"`). The helper now maps through the character's String and takes the
direction from that character's own full downcase (no lowercase mapping → upcase),
which a 26-character probe shows reproduces Ruby wherever the old rule did and
additionally on the Roman numerals and the `ß`/`ﬀ`/`ŉ`/`ΐ`/`ǰ` expansions;
`Char#uppercase?` was the wrong axis (false for titlecase codepoints). Known
residual, recorded not chased: titlecase (`Lt`) characters (`ǅ`, `ᾈ`), where
Ruby maps down-then-up per codepoint and Crystal exposes no titlecase predicate;
no corpus program exercises `Lt` under swapcase. `sp_str_swapcase_bang` takes the
same rule; the option forms still go through `sp_case_op0`, untouched. Manifest
delta is exactly the four emitted-helper programs; a 31-program `swapcase` subset
run gains the target and loses nothing (five baselined PASSes hold, no new DIFF).
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-02-swapcase-full-mapping.md`.
Next item: the frontier queue was rebuilt this turn (the previous top item, the
element-read SpStr fact, has reverted twice) — remaining order is (1) the
element-read fact keyed on the receiver's EMITTED declaration plus the
mixed-argument `concat` split, measured on `test/array_concat_capture_identity`;
(2) `test_array_pad_through_sequence_receiver` (the other `fixable` row,
array-index-semantics); (3) the class-body ordering rung (158) and the
class-value comparison. The driver's next full run must confirm 1,417 and
re-baseline.

Status (iteration 478, 2026-11-01): **global array slots from the literal, and the
element-read fact — measured and REVERTED (no change, no PASS move).** Three
pieces were built: a non-empty array literal written into a BOXED poly-array slot
is emitted boxed (`$objects = [Item.new(7)]` previously needed `Array(Item)` in an
`Array(SpValue)?` setter — correct on its own); `cr_glob_slot_type` spells
`Array(SpStr)` for a global whose single write is an array literal of mutable
Strings; and iteration 477's element-read fact (an `[]` read of a tracked SpStr
array may be an SpStr). Manifest delta 9 programs: TWO REFUSED→PASS
(`test_string_array_reader_value`, `test_string_self_reader_push`) but SEVEN
REFUSED→BUILDFAIL — the element-read fact fires for the
`strh_array_returned_*` family, whose container is spelled `Array(String)` at its
own declaration (the fact answers from the tracking sets, not from the emitted
declaration), so the mutator dispatch now emits `sp_mut_shovel` on a plain String
array; and the target program still needs a THIRD seam (its multi-arg `concat`
instantiates `sp_concat_n` with a mixed argument list, which no single overload
takes). Reverted; pieces (1) and (2) are sound and recorded for the next attempt.
Tree back at HEAD; build and manifest check green (1821 emitted / 7338 refused).
Recorded in `experiments/2026-11-01-global-array-slot-reverted.md`.
Next item: re-land (1)+(2) and key the element-read fact on the receiver's EMITTED
declaration (the `Array(SpStr)` slots: global/ivar/param pins and the
element-rule locals) instead of the tracking sets; the target additionally needs
the mixed-argument `concat` split (the call-site union split iteration 428 used
for `<<`/`concat`). Then the class-body ordering rung (158) and the class-value
comparison. The parked seams stay in `BLOCKERS.md`.

Status (iteration 477, 2026-11-01): **the element-read SpStr fact — measured and
REVERTED (no change, no PASS move).** Three pieces were built for
`test/array_concat_capture_identity` (`$strings[0] << "!"`):
`cr_recv_is_spstr_array` answers for a global whose single write is an array
literal with a mutable-String element; `cr_read_may_spstr` answers for an index
read of such a container; and the global declaration spells `Array(SpStr)` for
that slot (its literal already emits `Array(SpStr)`). The `<<` refusal disappears
and the program builds further — into a SECOND, pre-existing seam the refusal had
hidden: `$objects = [Item.new(7)]` stores an array of USER OBJECTS in a global
whose slot is declared `Array(SpValue)` while the literal emits `Array(Item)`
(`cr_glob_slot_type` versus the literal's own Crystal type). Reverted: the
program cannot pass until that global OBJECT-array typing is fixed too. The two
facts measured here are sound on their own and are recorded for the next attempt.
Tree back at HEAD; build and manifest check green (1821 emitted / 7338 refused).
Recorded in `experiments/2026-11-01-element-read-spstr-reverted.md`.
Next item: `cr_glob_slot_type` should answer the LITERAL's own Crystal type for
an array initializer (both `Array(SpStr)` and `Array(Item)`), measured on
`test/array_concat_capture_identity` plus a global-array-of-objects probe; then
re-apply the element-read fact. After that, the class-body ordering rung (158,
analyzer order-awareness) and the class-value comparison. The parked seams stay
in `BLOCKERS.md`.

Status (iteration 476, 2026-11-01): **frontier re-measured after the `String.new`
rung (no code change).** `scripts/crystal_obstacle_survey.sh` at HEAD: 7,338
refused, 2,408 sole-obstacle; the largest `only` buckets are the method-name
bucket (535), the exception-class bucket (173), `a side-effecting statement in a
class/module body` (158), the poly/unknown ivar type (144), **immutable-String
mutators (95, down from 102 — the rung's measured effect)** and lambda/proc (81);
the refused total fell 7,345 → 7,338. The remaining 95 are three READ-SIDE
representation seams, each sampled and measured: a container ELEMENT read of an
`Array(SpStr)` global (`test/array_concat_capture_identity`: `$strings[0] << "!"`),
a Struct MEMBER read (`test/attr_assign_value_shared_string`: `t = s.a; t << "!"`)
and an attribute value kept as a String (`test/attr_assign_value_interp_order`);
`cr_read_may_spstr` answers for none of them. No code change; tree at HEAD and
the gate green. Recorded in
`experiments/2026-11-01-frontier-after-string-new.md`.
Next item: (1) the element-read SpStr fact (`cr_read_may_spstr` on an index read
of a tracked `Array(SpStr)`), measured on `test/array_concat_capture_identity`;
(2) the class-body ordering rung (158; needs the analyzer to become order-aware
for includes and method versions); (3) the class-value comparison and the
Hash-miss nil boundary, then `Thread.current[...]` and `Pointer#copy_from`. The
driver's next full run must confirm iteration 474's counts and re-baseline.

Status (iteration 475, 2026-11-01): **run `20261101-193803` adopted (1,405 PASS,
0 regressions).** The driver's delta run at the iteration-472 HEAD is adopted
and `test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,405 /
DIFF 93 / EXITDIFF 2 / BUILDFAIL 314 / BUILDTIMEOUT 0 / REFUSED 7,345** over
9,159 programs, with the corpus gate 0 regressions against the 1,404 baseline
and a clean inventory. Its single transition is iteration 472's
`test_yield_receiver_sort_reverse_site_kinds` BUILDFAIL→PASS (a poly `sort`
answers a Hash's pairs). Iteration 474's eleven-gain `String.new` rung landed
after this run, so HEAD reads **1,416 PASS / DIFF 89 / BUILDFAIL 314 / REFUSED
7,338** and the next full run must confirm and re-baseline it — its 31-program
manifest delta was re-run cleanly through the corpus harness (0 regressions), but
a `String.new` receiver now changes type wherever it appears. The baseline diff
is that one status row and every gate is green. Recorded in
`docs/internals/crystal-backend.md`.
Next item: the class-body ordering rung (158 sole-obstacle programs; iteration
470 measured 5 direct gains with 4 degradations) — it needs the ANALYZER to
become order-aware (the include transplant carrying its source position, the
method-version table keyed on reopening order), measured first on
`test_method_version_poly_class` and `test_include_after_call`. Then the
class-value comparison, the Hash-miss nil boundary, `Thread.current[...]` and
`Pointer#copy_from`. The parked seams stay in `BLOCKERS.md`.

Status (iteration 474, 2026-11-01): **the parked zero-argument `String.new` rung
lands (11 PASS).** The rung went in as a whole, each piece measured before:
(1) a zero-argument `String.new` emits `SpStr.new("")`; (2) the empty-literal
element pin treats a pushed mutable string — or a local whose single write is a
fresh mutable String, asked through the write's VALUE because the name sets are
filled in emission order — as `TY_STRBUF`, which `cr_array_elem_type` spells
`SpStr`, and the two declaration sites use that for the kind instead of
`cr_map_type`; (3) `cr_recv_is_spstr_array` also answers for such a local so a
plain String push goes through the existing `SpStr.wrap(...)` arm; (4) a String
mutator answers its receiver in `cr_value_is_spstr` (a chained shovel has an
SpStr value); (5) the `String | SpStr` parameter marking runs to a fixpoint and a
same-name fallback marks a FORWARDING parameter — restricted to a MODULE
constant receiver, because the unrestricted form marked a parameter in
`test_primitive_eq_user_class` and turned a baselined PASS into a DIFF (found by
bisecting); (6) `String#bytes` on a mutable receiver uses a gated
`sp_str_bytes`. Manifest delta is 31 programs: **11 gains (4 DIFF→PASS, 7
REFUSED→PASS), 0 PASS regressions, 0 other moves**. Gate green (manifest over
9,159 programs, inventory, ledger agree=107 refuse=19 diverge=2). Because a
`String.new` receiver now changes type wherever it appears, the driver's next
FULL run must confirm the counts and re-baseline. Recorded in
`experiments/2026-11-01-string-new-rung-landed.md`.
Next item: the class-body ordering rung (158 sole-obstacle programs; iteration
470 measured 5 direct gains with 4 degradations) — it needs the ANALYZER to
become order-aware (the include transplant carrying its source position, the
method-version table keyed on reopening order), measured first on
`test_method_version_poly_class` and `test_include_after_call`. Then the
class-value comparison, the Hash-miss nil boundary, `Thread.current[...]` and
`Pointer#copy_from`. The parked seams stay in `BLOCKERS.md`.


Status (iteration 473, 2026-11-01): **a chained shovel's value is an SpStr —
measured and REVERTED (no change, no PASS move).** The `String mutators on an
immutable String` bucket (102 sole-obstacle) was attacked at
`u << 100 << 101`: the outer `<<`'s receiver is the inner call, which the
analyzer types as a String read, so the append was refused although Ruby's
mutators answer their receiver. `cr_value_is_spstr` was taught that a `<<`/
`concat` call on a definite SpStr answers SpStr; the refusal disappears and
`test/append_codepoint_empty_literal` moves to a later obstacle
(`append_as_bytes`). Manifest delta 9 programs; the targeted run gives THREE
REFUSED→PASS (`test_strbuf_shovel_chain_value`,
`test_string_append_chain_long`, `test_string_plain_mutator_result_mutation`)
but also three NEW DIFFs (`test_chain_append_captured_strbuf`,
`test_gc_str_major_interval`, `test_issue203_string_new`) and one
REFUSED→BUILDFAIL. The DIFFs are all programs whose base value is
`String.new`: the emitter still spells a ZERO-ARGUMENT `String.new` as Crystal's
immutable `String.new()` (the rung parked by iterations 446/447/457/470), so
`sp_mut_shovel(<plain String>, …)` silently does nothing. The predicate is sound
for a real SpStr base and must land TOGETHER with that rung (and the
`Array(SpStr)` pin), validated on a loop-owned full run. Reverted; tree back at
HEAD, build and manifest check green. Recorded in
`experiments/2026-11-01-chained-shovel-reverted.md`.
Next item: the parked zero-argument `String.new` rung — now measurably the
highest-leverage item: it unblocks this chained-shovel slice (+3 measured) and a
share of the 102-program `String mutators` bucket, and needs the
`Array(SpStr)`/`cr_map_type` declaration change plus a full run. Then the
class-body ordering rung (158; needs analyzer order-awareness), the class-value
comparison, the Hash-miss nil boundary, `Thread.current[...]` and
`Pointer#copy_from`. The parked seams stay in `BLOCKERS.md`.

Status (iteration 472, 2026-11-01): **`sort` on a poly receiver sorts Hash pairs
(1 BUILDFAIL→PASS).** `test_yield_receiver_sort_reverse_site_kinds` calls
`yield.sort` with an Array site and a Hash site: Ruby's `Hash#sort` answers the
`[key, value]` PAIRS, and Crystal's Hash has no `sort`, while the existing
Hash-pairs arm keys on a concrete hash receiver (a `yield` is poly). A gated
`sp_sort_any` dispatches: a Hash becomes `to_a.map { |kv| [kv[0], kv[1]] }`
sorted with the Ruby comparator `sp_cmp_any` (an incomparable pair raises
ArgumentError as Ruby does), and an `Array(T)` keeps the native `sort`. A
zero-argument `sort` with no block on a POLY/UNKNOWN receiver routes through it
(a user-defined `sort` keeps its path). Manifest delta is 5 programs; the
targeted run gives exactly one transition — the target BUILDFAIL→**PASS**,
byte-identical on all four lines — with four baselined PASSes holding and no new
DIFF. Gate green (inventory unchanged, ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-01-poly-sort-hash-pairs.md`.
Next item: the class-body ordering rung (158 sole-obstacle programs; iteration
470 measured 5 direct gains with 4 degradations) — it needs the ANALYZER to
become order-aware (the include transplant carrying its source position, the
method-version table keyed on reopening order), measured first on
`test_method_version_poly_class` and `test_include_after_call`. Other rungs
unchanged: String mutators on an immutable String (102), the class-value
comparison, the Hash-miss nil boundary, `Thread.current[...]` and
`Pointer#copy_from`. The parked seams stay in `BLOCKERS.md`.

Status (iteration 471, 2026-11-01): **run `20261101-182517` adopted (1,404 PASS,
0 regressions).** The driver's delta run at the iteration-468 HEAD is adopted
and `test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,404 /
DIFF 93 / EXITDIFF 2 / BUILDFAIL 315 / BUILDTIMEOUT 0 / REFUSED 7,345** over
9,159 programs, with the corpus gate 0 regressions against the 1,402 baseline
and a clean inventory (`inventory_rc 0`). Its two transitions are exactly
iterations 466–467, both BUILDFAIL→PASS with no PASS lost:
`test_nested_class_inherits_outer_same_name` (a qualified class declaration is
emitted inside its declaring type) and `test_module_relative_constant_path`
(that reopening follows the declaring type's kind). Iterations 468–470 changed
no verdict (468's static class names moved eleven emission hashes but no status;
469 and 470 were measured and reverted). The baseline diff is those two status
rows only and every gate is green. Recorded in
`docs/internals/crystal-backend.md`.
Next item: the class-body ordering rung (158 sole-obstacle programs; iteration
470 measured 5 direct gains with 4 degradations) — it needs the ANALYZER to
become order-aware: the include transplant carrying its source position and the
method-version table keyed on reopening order, measured first on
`test_method_version_poly_class` and `test_include_after_call`. Other rungs
unchanged: String mutators on an immutable String (102), the class-value
comparison, the Hash-miss nil boundary, `Thread.current[...]` and
`Pointer#copy_from`. The parked seams stay in `BLOCKERS.md`.

Status (iteration 470, 2026-11-01): **class-body statements at their source
position — measured and REVERTED (no change, no PASS move).** The ordering rung
from iteration 469 was prototyped: Pass 1 records a top-level class body's
non-declaration statements instead of refusing them, and Pass 2 emits them at
the class statement's own position inside a reopening of the type (Crystal
accepts arbitrary expressions in a class body, probed). The probe
`puts "before"; class Foo; puts "in body"; def x = 1; end; puts "after"` then
prints `before / in body / after`, exactly CRuby, and the manifest delta is 9
programs. The targeted run gives FIVE REFUSED→PASS but also four degradations —
`test_const_hash_seed_widened_by_store` REFUSED→BUILDFAIL and three NEW DIFFs
(`test_include_after_call`, `test_include_after_call_in_method`,
`test_method_version_poly_class`). The analyzer resolves `include` (its methods
are transplanted) and method VERSIONING ahead of emission, assuming the body is
processed as a unit — running the statements later observes a different include
timing and a different method version, and the contract does not allow an
emission change to create DIFFs. Reverted; tree back at HEAD, build and manifest
check green (1814 emitted / 7345 refused). Recorded in
`experiments/2026-11-01-class-body-ordering-reverted.md`.
Next item: make the ANALYZER order-aware for this rung — the include transplant
carrying its source position and the method-version table keyed on the reopening
order — measured first on `test_method_version_poly_class` and
`test_include_after_call`; the rung is worth 5 direct gains and 158
sole-obstacle programs. Other rungs unchanged: the parked representation ones
(String mutators on an immutable String, 102), the class-value comparison, the
Hash-miss nil boundary, `Thread.current[...]` and `Pointer#copy_from`.

Status (iteration 469, 2026-11-01): **frontier rebuilt from the obstacle survey
(no code change).** The BUILDFAIL survey's remaining clusters are all parked,
so the refusal frontier was measured with `scripts/crystal_obstacle_survey.sh`:
9,159 programs, 7,347 refused, 2,420 sole-obstacle, and the largest `only`
buckets are `method 'X' is not in the Crystal subset` (535), the exception-class
bucket (173), `a side-effecting statement in a class/module body` (158), the
poly/unknown ivar type (143), String mutators on an immutable String (102),
lambda/proc (81), pattern matching (70). Aggregating the actual method names over
all 7,347 refused programs shows the 535 bucket is headed by `proc` (340),
`block_given?` (275), `method` (166), `class` (141), `Rational` (129) — every
head is a parked representation rung (Proc/lambda, class objects, Rational), so
there is no cheap name rung left. One narrow slice was measured and REJECTED:
skipping an `alias` class-body statement (a pure declaration the analyzer has
already resolved) moves 9 programs and degrades all of them (8
REFUSED→BUILDFAIL, 1 REFUSED→DIFF) because the alias was hiding a later seam.
Tree back at HEAD; build and manifest check green (1814 emitted / 7345 refused).
Recorded in `experiments/2026-11-01-obstacle-survey-frontier.md`.
Next item: the class-body ORDERING rung (158 sole-obstacle programs) — split a
class body into the hoisted type declaration plus its statements run at the
source position; measure first on one program with `puts` before and after the
class. The other real rungs are the parked representation ones (String mutators
on an immutable String, 102, whose SpStr model already exists for the mutation),
then the class-value comparison, the Hash-miss nil boundary,
`Thread.current[...]` storage and `Pointer#copy_from`.

Status (iteration 468, 2026-11-01): **class names come from the entity, not the
runtime de-mangler (no PASS change).** A class declared through a QUALIFIED path
(`class D::Foo` inside `module B`) is emitted inside a reopening of `D`, so its
Crystal name is `B::D::B__D__Foo`, and `sp_demangle_class_name` — which strips a
segment prefix only when it matches the PREVIOUS path segment — cannot rebuild
Ruby's `B::D::Foo`. The compiler already answers it: `class_ruby_name` walks the
enclosing chain and takes the segment after the last `__`. `superclass`,
`ancestors` and the `.name`/`.to_s`/`.inspect` arm on a class constant now spell
names with it statically (the runtime de-mangler stays as the fallback when no
user class resolves); a forward declaration was added because C otherwise
assumed an `int` return. Manifest delta is 11 programs; the targeted run of all
eleven gives no PASS regression, no new DIFF and no status change beyond
iteration 466's own (un-adopted) gain, and the probe that started the item now
matches CRuby (`p B::D::Foo.name` is `"B::D::Foo"`). The two remaining co-cases
(`test_compact_path_ancestor_parent`, `test_compact_path_object_parent`) keep
their BUILDFAIL on the next seam: a doubly-qualified path
(`Document::Invoice::Document__Invoice__Line`) whose declaration is emitted in
the wrong module. Gate green (inventory unchanged, ledger agree=107 refuse=19
diverge=2). Recorded in `experiments/2026-11-01-class-ruby-name-static.md`.
Next item: that doubly-qualified path (`Document::Invoice::...` — the wrap's
enclosing chain for a two-level qualified declaration), then the class-value
comparison, the Hash-miss nil boundary, `Thread.current[...]` storage and
`Pointer#copy_from`. The parked seams stay in `BLOCKERS.md`.

Status (iteration 467, 2026-11-01): **a reopened declaring type may be a CLASS (1
BUILDFAIL→PASS).** `test_module_relative_constant_path` declares `class A::B`
inside `module M` where `A` is a CLASS, and `module N::P` where `N` is a module.
Iteration 466's reopening wrap always wrote `module <leaf>`, so Crystal rejected
the first with `A is not a module, it's a class`. The wrap's keyword now follows
the declaring type's kind (`comp_class_is_module` on the enclosing class index),
writing `class A` for a class and `module N` for a module. Manifest delta is
exactly 1 program: the target BUILDFAIL→**PASS**, byte-identical to CRuby (`10`
and `30`). Gate green (inventory unchanged, ledger agree=107 refuse=19
diverge=2). Recorded in
`experiments/2026-11-01-qualified-declaration-class-enclosing.md`.
Next item: the demangler's repeated-prefix rendering (`.name` on a qualified
class gives `B::D::B__D__Foo` where Ruby says `B::D::Foo`; the runtime helper
strips only a prefix matching the PREVIOUS path segment — a rendering-only gap
with no corpus program yet), then the class-value comparison, the Hash-miss nil
boundary, `Thread.current[...]` storage and `Pointer#copy_from`. The parked
seams stay in `BLOCKERS.md`.

Status (iteration 466, 2026-11-01): **a qualified class declaration is emitted
in its declaring module (1 BUILDFAIL→PASS).** `test_nested_class_inherits_outer_same_name`
used `B::D::Foo` where the class is declared `class D::Foo` inside `module B`:
the uses were spelled `B::D::B__D__Foo` (the class table's `enclosing_class`
comes from the qualified path) while the DECLARATION was placed by lexical
nesting in `module B`, so the constant did not exist. At the nested
class/module emission site the body is now opened as `module <leaf of the
class's enclosing name>` inside the current module (a reopening, legal in
Crystal) when the declaration's constant path is QUALIFIED and names a different
module; a first cut wrapped on any name mismatch and doubled `module C` for a
lexically nested class, which requiring a `ConstantPathNode` declaration path
fixes. Manifest delta is 2 programs: the target BUILDFAIL→**PASS**,
byte-identical, with `test_module_relative_constant_path` keeping BUILDFAIL. A
known rendering-only follow-up (probe): a qualified class rendered by `.name`
gives `B::D::B__D__Foo` where Ruby says `B::D::Foo` (the runtime demangler
strips only a prefix matching the PREVIOUS path segment); no corpus program in
this delta exercises it. Gate green (inventory unchanged, ledger agree=107
refuse=19 diverge=2). Recorded in
`experiments/2026-11-01-qualified-class-declaration.md`.
Next item: `test_module_relative_constant_path` (the co-case that keeps
BUILDFAIL) and the demangler's repeated-prefix rendering, then the class-value
comparison, the Hash-miss nil boundary, `Thread.current[...]` storage and
`Pointer#copy_from`. The parked seams stay in `BLOCKERS.md`.

Status (iteration 465, 2026-11-01): **run `20261101-170453` adopted (1,402 PASS,
0 regressions).** The driver's delta run at the iteration-463 HEAD is adopted
and `test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,402 /
DIFF 93 / EXITDIFF 2 / BUILDFAIL 317 / BUILDTIMEOUT 0 / REFUSED 7,345** over
9,159 programs, with the corpus gate 0 regressions against the 1,397 baseline
and a CLEAN inventory (`inventory_rc 0`, 93/93: 3 fixable, 69 structural, 21
environmental). Its five transitions are exactly iterations 459 and 462–463, all
gains, with no PASS lost: the poly `slice!`
(`test_yield_receiver_builtin_star_plusat_prepend_slice_bang`),
`Klass.superclass` as a class value (`test_class_superclass`,
`test_class_paren_superclass` — the latter also covers the `ancestors` arm) and
`test_superclass_named_where_header_stands` /
`test_superclass_self_in_class_body`. The baseline diff is those five status
rows only and every gate is green. Recorded in
`docs/internals/crystal-backend.md`.
Next item: the class table's `enclosing_class`/`parent` for a qualified
declaration (`class D::Foo` inside `module B`) — dump both for `B::D::Foo` and
`B::C::Foo` before any emitter change, with `test_compact_path_ancestor_parent`
and `test_const_alias_class_case_when` as co-cases; then the class-value
comparison, the Hash-miss nil boundary, `Thread.current[...]` storage and
`Pointer#copy_from`. The parked seams stay in `BLOCKERS.md`.

Status (iteration 464, 2026-11-01): **nested constant-path spelling — measured
and REVERTED (no change, no PASS move).** `test_nested_class_inherits_outer_same_name`
uses `B::D::Foo` where the class is declared `class D::Foo` inside `module B`;
the use site is emitted `B::D::B__D__Foo` while the declaration is
`module B; class B__D__Foo`, i.e. `B::B__D__Foo`. The declaration placement is
right, so the disagreement is in the class table's parentage for a qualified
declaration (`cr_emitted_class_name` walks `enclosing_class` and yields
`B::D::` while the declaration sits in `B`), not in the constant-path printer.
Teaching `cr_emit_const_path` to prefer a user class's own emitted name did not
change the site and REGRESSED `test_class_named_like_native_class`
(PASS→BUILDFAIL), so it was reverted. Tree back at HEAD; build and manifest
check green (1814 emitted / 7345 refused). Recorded in
`experiments/2026-11-01-nested-const-path-reverted.md`.
Next item: the class table's `enclosing_class`/`parent` for a qualified
declaration (`class D::Foo` inside `module B`) — dump both for `B::D::Foo` and
`B::C::Foo` before any emitter change, with `test_compact_path_ancestor_parent`
and `test_const_alias_class_case_when` as co-cases; then the class-value
comparison, the Hash-miss nil boundary, `Thread.current[...]` storage and
`Pointer#copy_from`. The parked seams stay in `BLOCKERS.md`.

Status (iteration 463, 2026-11-01): **`Klass.ancestors` as an array of class
values (1 REFUSED→PASS).** The class-value surface beside `superclass`:
`test_nested_class_inherits_outer_same_name` stopped on
`A::Foo.ancestors.take(2)`. Crystal types have no `ancestors`, and Ruby answers
the ancestry as Class values rendered by name (`[A::Foo, Foo, Object, Kernel,
BasicObject]`). `ClassInfo` records the parent chain and includes, but the ORDER
among includes is Ruby-lookup detail the emitter does not model, so the arm fires
only when no class in the chain includes or prepends anything (otherwise the old
path, an honest build error). It emits a parenthesized `[...] of SpClassName`
literal built from the demangled chain plus `Kernel`/`BasicObject`; the
parentheses are required because `[...] of T.first(2)` parses as a type
expression. Manifest delta is 2 programs: `test_class_paren_superclass`
REFUSED→**PASS**, while `test_nested_class_inherits_outer_same_name` gets past
`ancestors` and stops on a nested constant-path spelling bug (`class D::Foo`
inside `module B` is used as `B::D::B__D__Foo`; `undefined constant`). Gate green
(inventory unchanged, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-01-ancestors-class-values.md`.
Next item: the nested constant-path spelling (`class D::Foo` inside a module) —
the remaining blocker of that program — then the class-value comparison
(`Named.superclass == Base`, which keeps `test_class_new_without_block`
refused), the Hash-miss nil boundary, `Thread.current[...]` storage and the
`Pointer#copy_from` helper. The parked seams stay in `BLOCKERS.md`.

Status (iteration 462, 2026-11-01): **`Klass.superclass` answered as a class
value (3 PASS).** Three survey-tail programs failed with
`undefined method 'superclass' for X.class`: a Crystal type has no `superclass`,
although the chain is static (the class header already spells the parent). CRuby
renders the parent as a Class value (`Store::Promise::Complete.superclass` is
`Store::Promise`, `Outer::J.superclass` is `Outer::B`, and a class with no
explicit parent answers `Object`). `comp_class_index` resolves the constant and
`ClassInfo.parent` is the parent index; `cr_emitted_class_name` gives its
emitted spelling (`Outer::Outer__B`), which the existing runtime
`sp_demangle_class_name` turns into Ruby's `Outer::B`, so the arm emits
`SpClassName.new(sp_demangle_class_name("<emitted parent>"))` (or
`SpClassName.new("Object")` with no parent index). A COMPARISON of the result
(`Named.superclass == Base`) needs a class value on BOTH sides, which the backend
does not model; with the arm firing there `test_class_new_without_block` went
REFUSED→DIFF (a wrong `false`), so a comparison parent keeps the old path and
that program keeps its named refusal. Manifest delta is 4 programs; the targeted
run gives three gains and no degradation: `test_class_superclass`
REFUSED→**PASS**, `test_superclass_named_where_header_stands` and
`test_superclass_self_in_class_body` BUILDFAIL→**PASS** (all byte-identical),
with `test_nested_class_inherits_outer_same_name` staying BUILDFAIL on
`ancestors`. Gate green (inventory unchanged, ledger agree=107 refuse=19
diverge=2). Recorded in `experiments/2026-11-01-superclass-class-value.md`.
Next item: the rest of the class-value surface beside `superclass`
(`ancestors`, `Klass.new` without a block and a class-value COMPARISON — the
shape `test_class_new_without_block` and `test_nested_class_inherits_outer_same_name`
still stop on), then the Hash-miss nil boundary, `Thread.current[...]` storage
and the `Pointer#copy_from` helper. The parked seams stay in `BLOCKERS.md`.

Status (iteration 461, 2026-11-01): **run `20261101-153116` adopted (1,397 PASS,
0 regressions).** The driver's delta run at the iteration-456 HEAD is adopted
and `test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,397 /
DIFF 93 / EXITDIFF 2 / BUILDFAIL 320 / BUILDTIMEOUT 0 / REFUSED 7,347** over
9,159 programs, with the corpus gate 0 regressions against the 1,395 baseline
and the inventory 93/93 (3 fixable, 69 structural, 21 environmental). Its two
transitions are exactly iterations 455 and 456, both DIFF→PASS with no PASS
lost: `test_primitive_eq_user_class` (the numeric `==` delegation) and
`test_static_class_test_on_array_class_eqq` (a program-defined `Class#===`). The
two rows leave `test/crystal_diff_inventory.tsv` (the driver recorded
`inventory_rc 1`; it is `0` now). Iteration 459's `yield.slice!(1, 2)` gain
landed after the run, so HEAD expects **1,398 PASS** and BUILDFAIL 319. Recorded
in `docs/internals/crystal-backend.md`.
Next item: the Hash-miss nil boundary (`Hash#[]` answering nil under a
poly/unknown receiver, with the method's return typed nilable) — to be measured
on `test_nil_hash_param_boxed_as_nil` and the `'[]?' for Nil` pair before any
emitter change; then `Thread.current[...]` storage and the `Pointer#copy_from`
helper. The parked seams stay in `BLOCKERS.md`.

Status (iteration 460, 2026-11-01): **a nil-receiver index read — measured and
REVERTED (no change, no PASS move).** The survey tail's nilable-hash cluster
(`undefined method '[]?' for Nil`, two programs) fails at `box[1]["k"]` where
`box = [nil, {..}]`: `box[1]` is a mixed-literal read typed poly, so its emitted
value is `Hash | Nil` and the index cannot apply. An assert
(`(box[1]).not_nil!["k"]?`) needs a literal-through-local union check
(`cr_value_emitted_union` only looks through an ArrayNode receiver), and with it
the program BUILDS and then runs into the next seam — `a["content-type"]` on an
empty hash raises Crystal's `KeyError` where Ruby's `Hash#[]` answers nil. The
targeted run over the 4-program manifest delta gave no PASS gain and turned
`test_nil_hash_param_boxed_as_nil` BUILDFAIL→**DIFF**, i.e. a new hidden
divergence where the contract allows only PASS gains or named refusals, so the
change was reverted. Tree back at HEAD; build and manifest check green.
Recorded in `experiments/2026-11-01-nil-receiver-index-reverted.md`.
Next item: the Hash-miss nil boundary itself (`Hash#[]` answering nil under a
poly/unknown receiver, with the method's return typed nilable) — measure it on
`test_nil_hash_param_boxed_as_nil` and the `undefined method '[]?' for Nil`
pair before any emitter change; then the `Thread.current[...]` storage and the
`Pointer#copy_from` helper. The parked seams stay in `BLOCKERS.md`.

Status (iteration 459, 2026-11-01): **`slice!(start, len)` on a poly receiver (1
BUILDFAIL→PASS).** The remaining blocker of iteration 458's program was
`yield.slice!(1, 2)`: SpStr has no `slice!` at all and the existing arm claims
only ARRAY receivers (`sp_slice_bang2`/`sp_slice_bang_r`). Ruby's rule for both
String and Array was probed on ten start/length pairs (`st = start < 0 ? len +
start : start`; nil when `st < 0 || st > len || length < 0`, mutating nothing;
otherwise the run from `st` clamped to the end, with `st == len` answering `""`/
`[]`), and Crystal's `[st, cnt]?` matches it, so the gated `sp_slice_bang_any`
(`uses_slice_bang_poly`) computes the clamped count and mutates:
`x.replace(...)` for SpStr, `cnt.times { x.delete_at(st) }` for an `Array(T)`,
and a generic arm raising Ruby's NoMethodError (a bare `Array?` return type is
rejected by Crystal, so `x : Array(T) : Array(T)? forall T` is required). A
two-argument `slice!` on a POLY/UNKNOWN receiver routes through it with
nil-tolerant operands. Manifest delta is exactly 1 program:
`test_yield_receiver_builtin_star_plusat_prepend_slice_bang` BUILDFAIL→**PASS**,
byte-identical on all 17 lines. No PASS regression, no new DIFF. Gate green
(inventory unchanged, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-01-slice-bang-poly.md`.
Next item: the survey tail (`Thread.current[...]` storage — measured: its `[]`
must answer nil for a missing key while the `[:k] += 1` site needs a nil-tolerant
add —, the `Pointer#copy_from` helper, the nilable-hash read cluster); the
parked seams stay in `BLOCKERS.md`.

Status (iteration 458, 2026-11-01): **a zero-argument `prepend` on a poly
receiver answers the receiver (no PASS change).** The frontier was rebuilt from
`scripts/crystal_buildfail_survey.sh` on run `20261101-141218` (the largest
clusters are the parked poly-hash stores; the tail is singletons).
`test_yield_receiver_builtin_star_plusat_prepend_slice_bang` calls
`yield.prepend` with no arguments; the emitter emitted the raw Crystal call,
which `SpStr#prepend` (one argument required) rejects. CRuby answers the
receiver itself for a String or an Array and raises NoMethodError otherwise, so
a gated `sp_prepend_none(x)` spells that (String/SpStr/Array arms plus a generic
NoMethodError arm) and a zero-argument `prepend` on a POLY/UNKNOWN receiver
routes through it. Manifest delta is exactly 1 program, which stays
**BUILDFAIL** on the next seam (`yield.slice!(1, 2)`: SpStr has no `slice!` at
all) — this rung removes one of that program's two blockers with no status
change, no PASS regression and no new DIFF. Gate green (inventory unchanged,
ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-01-prepend-noargs-poly.md`.
Next item: `slice!(start, len)` for a mutable String and an Array behind a poly
receiver (the remaining blocker of that program), then the survey tail
(`Thread.current[...]` storage, the `Pointer#copy_from` helper, the nilable-hash
read cluster); the parked seams stay in `BLOCKERS.md`.

Status (iteration 457, 2026-11-01): **the `String.new` mutable rung — third
attempt, measured and REVERTED (no change, no PASS move).** The cheap fixable
rows are exhausted, so the parked rung was attacked again with three pieces:
(A) zero-argument `String.new` emits `SpStr.new("")`; (B) a parameter that only
FORWARDS the buffer is marked `String | SpStr` (a backward pass in
`cr_scan_spstr_params`, with a same-name fallback because `cr_callee_scope`
cannot resolve a module singleton method reached through its constant); (C) the
`Array(SpStr)` local pin. Measured: A+B gives 5 gains, 0 PASS regressions but
`test_mutable_str_into_str_array` DIFF→BUILDFAIL; adding the element mapping
gives 11 PASS→BUILDFAIL (all `Array(SpStr) << String`), which the
`cr_recv_is_spstr_array` extension + existing `SpStr.wrap` push arm removes but
the target's declaration still does not move. A debug build showed the push
scan answers `et = TY_STRBUF` while `all_arrays` is true, so the declaration
takes `cr_map_type(TY_STRBUF)` = `String`; changing that mapping is the global
annotation spelling and needs a full corpus run. Piece B and the
`cr_recv_is_spstr_array` extension are measured sound on their own and recorded
in `BLOCKERS.md` for the next attempt. Tree back at HEAD; build and manifest
check green. Recorded in
`experiments/2026-11-01-string-new-rung-third-attempt.md`.
Next item: the remaining 3 fixable DIFF rows are `test_string_case_map_default_i`
(Unicode 1→2 case mapping — a table gap), `test_array_pad_through_sequence_receiver`
(the nil-padding representation) and `test_i1027` (this parked rung); with those
measured as representation work, the next turn should rebuild the frontier from
the BUILDFAIL survey rather than the fixable rows.

Status (iteration 456, 2026-11-01): **a program's own `Class#===` decides every
class test (1 DIFF→PASS).** `test_static_class_test_on_array_class_eqq` reopens
`class Class` with `def ===(other) = true`, so CRuby answers true for every
`K === v` (and the trailing `unless Integer === a` never runs). The emitter had
folded `Hash === a`/`Integer === a` to `a.is_a?(...)` (the narrowing fold), so
they answered false and the `unless` line printed. The reopening is emitted as
the module `Class__reopen`, whose `===` nothing could call; the module is now
emitted with `extend self` so its instance methods are callable as module
functions, and before the static folds a `K === v` whose receiver is a class
constant and whose program defines `Class#===` is emitted as
`Class__reopen.===((v))` (operand read nil-tolerantly). Manifest delta is
exactly 1 program: the target DIFF→**PASS**, byte-identical to CRuby on all
three lines. Gate green (inventory unchanged, ledger agree=107 refuse=19
diverge=2). Recorded in `experiments/2026-11-01-class-reopen-eqq.md`.
Next item: the remaining 3 fixable DIFF rows (`test_string_case_map_default_i`
(Unicode case mapping), `test_array_pad_through_sequence_receiver` (the
nil-padding representation), `test_i1027` (the parked `String.new` rung)); the
parked seams stay in `BLOCKERS.md`.

Status (iteration 455, 2026-11-01): **a numeric `==` delegates to the other
operand's `==` (1 DIFF→PASS).** `test_primitive_eq_user_class` differed on one
line: `5 == Wrapper.new(5)` is true in CRuby and was false in the emitted
`5_i64 == Wrapper.new(5_i64)`. CRuby's `Integer#==` (and `Float#==`) calls the
OTHER operand's `==` with the number for a non-Numeric operand, while Crystal's
`Int#==` is simply false for a non-number (`String#==`, `Symbol#==` and `nil#==`
do not delegate, and those lines already agreed). `cr_emit_binop`'s comparison
block now emits `(<arg>) == (<recv>)` for `==`/`!=` with an Int/BigInt/Float
receiver, a user-object argument and a side-effect-free receiver (a literal or a
local read, so the swapped evaluation order cannot be observed); a user-defined
operator keeps its path. The same spelling keeps the sibling `Box` class
correct: its emitted `==` parameter is narrowed, so Crystal resolves `box == 5`
to `Object#==` (false), which is what Ruby's `Box#==(5)` answers through
`other.is_a?(Box)`. Manifest delta is exactly 1 program: the target
DIFF→**PASS**, byte-identical on all 50 lines. Gate green (inventory unchanged,
ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-01-numeric-eq-delegation.md`.
Next item: the remaining 4 fixable DIFF rows
(`test_static_class_test_on_array_class_eqq` (a user `Class#===` override
defeating the static class-test fold), `test_string_case_map_default_i`
(Unicode case mapping), `test_array_pad_through_sequence_receiver` (the
nil-padding representation, parked nil-extension territory), `test_i1027` (the
parked `String.new` rung)); the parked seams stay in `BLOCKERS.md`.

Status (iteration 454, 2026-11-01): **run `20261101-141218` adopted (1,395 PASS,
0 regressions).** The driver's delta run at the iteration-453 HEAD is adopted
and `test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,395 /
DIFF 95 / EXITDIFF 2 / BUILDFAIL 320 / BUILDTIMEOUT 0 / REFUSED 7,347** over
9,159 programs, with the corpus gate 0 regressions against the 1,391 baseline
and the inventory 95/95 (5 fixable, 69 structural, 21 environmental). Its four
transitions are exactly iterations 450–453, all DIFF→PASS with no PASS lost:
`test_array_zip_empty_hash_arg`, `test_optional_float_operand_hold`,
`test_optional_format_operand_hold` and `test_route_bang_to_s_arg`. The four
rows leave `test/crystal_diff_inventory.tsv` (the driver recorded
`inventory_rc 1`; it is `0` now), so the baseline diff is those four status rows
only and every gate is green. Recorded in `docs/internals/crystal-backend.md`.
Next item: the remaining 5 fixable DIFF rows (`test_primitive_eq_user_class`,
`test_static_class_test_on_array_class_eqq`, `test_string_case_map_default_i`,
`test_array_pad_through_sequence_receiver`, `test_i1027`); the `String.new`-rung
seams and the poly-hash model stay parked in `BLOCKERS.md`.

Status (iteration 453, 2026-11-01): **`to_s` handed to a `String | SpStr`
parameter keeps the handle (1 DIFF→PASS).** `test_route_bang_to_s_arg` printed
`"b"` where CRuby prints `"b!"`: `grow(t.strip!.to_s)` handed the callee a
Crystal String (a COPY), so the append never reached `t`. Ruby's `String#to_s`
answers the receiver itself and the backend's SpStr IS that String; the callee
parameter is already spelled `String | SpStr` (the mutation pin). A probe showed
the plain-local shape was already passed as the handle but a MUTATOR answer was
not — and that shape is not a plain identity: a mutator that changed nothing
answers nil, whose `to_s` is a FRESH `""`, while one that did change the string
answers self. `cr_arg_is_spstr_param` (mirroring
`cr_arg_is_spstr_array_param`) finds the argument position, and a zero-argument
`to_s` there now emits the gated `sp_mut_to_s(<recv>)` (`v.nil? ? "" : v` for
`SpStr?`, the value for a String, `to_s` otherwise). Manifest delta is exactly
1 program: the target DIFF→**PASS**, byte-identical to CRuby. Gate green
(inventory unchanged, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-01-to-s-spstr-param-identity.md`.
Next item: the remaining 5 fixable DIFF rows (`test_primitive_eq_user_class`
(numeric `==` delegating to the operand's `==`, guarded on the callee's
parameter spelling), `test_static_class_test_on_array_class_eqq`,
`test_string_case_map_default_i`, `test_array_pad_through_sequence_receiver`
(the nil-padding representation, measured as parked nil-extension territory),
`test_i1027`); the `String.new`-rung seams and the poly-hash model stay
parked.

Status (iteration 452, 2026-11-01): **`String#%` with a nilable global argument
and a `%p` format (1 DIFF→PASS).** `test_optional_format_operand_hold` raised
`NilAssertionError` before printing anything:
`p(counted() % SpGlob.n.not_nil!)`. `$n` is only assigned conditionally, so the
analyzer keeps the global's kind `Int` while the emitted slot is `Int64?` and
every non-nil-tolerant read asserts — but Ruby's format takes nil (`"%p|" % nil`
is `"nil|"`, `"%s" % nil` is `"|"`), and the receiver is a METHOD, so iteration
451's literal-format rewrite cannot see the format (Crystal's sprintf also has
no `%p`). A gated `sp_percent_any(fmt, v)` spells Ruby's `%p`
(`gsub("%p","%s")` over `.inspect`) and takes nil through Crystal's `%`; a
one-argument `%` on a String receiver whose argument is a GLOBAL read with a
concrete (therefore nilable) slot now routes through it, reading the argument
nil-tolerantly (the global table is reused and a boxed slot is skipped). Note:
`cr_emit_recv` resets `g->nil_ok`, so the flag is re-set right before the
argument emission. Manifest delta is exactly 1 program: the target DIFF→**PASS**,
byte-identical to CRuby. Gate green (inventory unchanged, ledger agree=107
refuse=19 diverge=2). Recorded in
`experiments/2026-11-01-percent-nilable-global.md`.
Next item: the remaining 6 fixable DIFF rows (`test_route_bang_to_s_arg`,
`test_primitive_eq_user_class` (numeric `==` delegating to the operand's `==`,
guarded on the callee's parameter spelling),
`test_static_class_test_on_array_class_eqq`, `test_string_case_map_default_i`,
`test_array_pad_through_sequence_receiver`, `test_i1027`); the
`String.new`-rung seams and the poly-hash model stay parked.

Status (iteration 451, 2026-11-01): **`format("%p|%p", …)` and printing a
nilable array element (1 DIFF→PASS).** `test_optional_float_operand_hold` died
with `Malformed format string - %'p'`: the format arm handled only the exact
single-directive `format("%p", x)`. Hand-patching the emitted `.cr` isolated
three seams whose combined patch is byte-identical: a multi-directive `%p`
format; the single-`%p` argument read asserting on a nilable slot although
`.inspect` answers Ruby's `"nil"`; and a nilable value inside an ARRAY literal
that is only being printed (`p [$gf, g]` asserted where Ruby prints
`[nil, 1]` — the nil-use tally already treats such an element as safe, the
emission did not). `cr_fmt_p_inspect` rewrites a literal format whose
conversions are all BARE into its `%s` form and records which 1-based argument
takes `.inspect` (0 for formats with no `%p`, so every other format keeps its
emission; a padded `%p` keeps the old path); both `%p` emissions read the
argument nil-tolerantly; and the non-empty array-literal arm sets `g->nil_ok`
for its elements when the literal is a direct argument of
`p`/`puts`/`print`/`pp`. Manifest delta is 4 programs; the targeted run gives
exactly the target DIFF→**PASS**, byte-identical on all nineteen lines, the
other three holding their statuses. Gate green (inventory unchanged, ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-01-format-percent-p-multi.md`.
Next item: the remaining 7 fixable DIFF rows (`test_optional_format_operand_hold`
— measured: `String#%` with a nilable global and a `%p` format needs the `%`
arm routed through `sp_percent` plus the same `%p` rewrite — `test_route_bang_to_s_arg`,
`test_primitive_eq_user_class` (numeric `==` delegating to the operand's `==`,
guarded on the callee's parameter spelling), `test_static_class_test_on_array_class_eqq`,
`test_string_case_map_default_i`, `test_array_pad_through_sequence_receiver`,
`test_i1027`); the `String.new`-rung seams and the poly-hash model stay parked.

Status (iteration 450, 2026-11-01): **`Array#zip` with a Hash argument (1
DIFF→PASS).** `test_array_zip_empty_hash_arg` produced no stdout at all:
`[1, 2].zip({})` was emitted with the raw Hash argument and Crystal's `zip`
reads its argument positionally, so the binary died with `Index out of bounds`
inside `hash.cr`. Ruby enumerates a Hash as its `[key, value]` pairs and pads a
short argument with nil, which is Crystal's `zip?`. Both `zip` arms now
materialize a Hash argument as `(<arg>).to_a.map { |kv| [kv[0], kv[1]] }` and
take the padding form (`zip?`, or `sp_zip_pad` in the block arm); the hash test
peeks through parentheses (`zip(({}))`), and the non-block arm also accepts a
POLY/object-array receiver because `[[1], [2]].map { |a| a.zip({}) }` types its
block parameter poly even though the element is an Array. Manifest delta is
exactly 1 program: the target DIFF→**PASS**, byte-identical to CRuby on all
nine lines including the block form's yields. Gate green (inventory unchanged,
ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-01-zip-hash-argument.md`.
Next item: the remaining 8 fixable DIFF rows (`test_route_bang_to_s_arg`,
`test_optional_format_operand_hold`, `test_primitive_eq_user_class` -- whose
single differing line needs the numeric `==` to delegate to the operand's `==`,
guarded on the callee's parameter spelling -- `test_static_class_test_on_array_class_eqq`,
`test_string_case_map_default_i`, `test_array_pad_through_sequence_receiver`,
`test_optional_float_operand_hold`, `test_i1027`); the transitive
`String | SpStr` annotation and the parked `Array(SpStr)` pin stay on the queue,
as does the poly-hash store model in `BLOCKERS.md`.

Status (iteration 449, 2026-11-01): **run `20261101-131056` adopted (1,391 PASS,
0 regressions).** The driver's delta run at the iteration-448 HEAD is adopted
and `test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,391 /
DIFF 99 / EXITDIFF 2 / BUILDFAIL 320 / BUILDTIMEOUT 0 / REFUSED 7,347** over
9,159 programs, with the corpus gate 0 regressions against the 1,388 baseline
and the inventory 99/99 (9 fixable, 69 structural, 21 environmental). Its three
transitions are exactly iterations 445 and 448, all DIFF→PASS with no PASS
lost: `test_poly_string_append_integer`, `test_string_lshift_int_codepoint`
(the `s << int` codepoint rule) and
`test_string_replace_prepend_insert_clear` (the negative-`insert` rule). The
three rows leave `test/crystal_diff_inventory.tsv` (the driver recorded
`inventory_rc 1` for them; it is `0` now, 102 rows over the 99 DIFFs), so the
baseline diff is those three status rows only and every gate is green. Recorded
in `docs/internals/crystal-backend.md`.
Next item: the remaining 9 fixable DIFF rows (`test_route_bang_to_s_arg`,
`test_optional_format_operand_hold`, `test_string_case_map_default_i`,
`test_array_zip_empty_hash_arg`, `test_array_pad_through_sequence_receiver`,
`test_primitive_eq_user_class`, `test_static_class_test_on_array_class_eqq`,
`test_optional_float_operand_hold`, `test_i1027`); the transitive
`String | SpStr` annotation and the parked `Array(SpStr)` pin (both need the
zero-arg `String.new` arm to pay off) stay on the queue, as does the poly-hash
store model in `BLOCKERS.md`.

Status (iteration 448, 2026-11-01): **`String#insert` with a negative index (1
DIFF→PASS).** `test_string_replace_prepend_insert_clear` printed six of its
seven lines and died on `s5.insert(-2, "X")`: the emitted `SpStr#insert` slices
with the raw index (`s[0, i] << other << s[i..]`), so a negative index reached
Crystal's `String#[]` as a negative count ("Negative count: -2"). Measured
CRuby rule: `pos = i < 0 ? len + i + 1 : i`, and
`IndexError("index N out of string")` past either end (-1 is the end, -2 before
the last character, -len-1 the start). The mutable-String mutator block gains
an `insert` arm emitting the gated `sp_mut_insert(s, i, other)`, which applies
that rule then calls the existing `SpStr#insert`; `s.size` is Ruby's character
count and `IndexError` is Crystal's own class. The unconditional
`SpStr#insert` body is untouched. Manifest delta is 4 programs; the targeted
run gives exactly the target DIFF→**PASS**, byte-identical to CRuby, with two
baselined PASSes holding and one BUILDFAIL unchanged. Gate green (inventory
unchanged, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-01-string-insert-negative-index.md`.
Next item: the remaining 9 fixable DIFF rows (`test_route_bang_to_s_arg`,
`test_optional_format_operand_hold`, `test_string_case_map_default_i`,
`test_array_zip_empty_hash_arg`, `test_array_pad_through_sequence_receiver`,
`test_primitive_eq_user_class`, `test_static_class_test_on_array_class_eqq`,
`test_optional_float_operand_hold`, `test_i1027`); the transitive
`String | SpStr` annotation and the parked `Array(SpStr)` pin (both need the
zero-arg `String.new` arm to pay off) stay on the queue, as does the poly-hash
store model in `BLOCKERS.md`.

Status (iteration 447, 2026-11-01): **the `Array(SpStr)` local pin — measured and
REVERTED, parked in `BLOCKERS.md` (no change, no PASS move).** Iteration 446's
rung needs a local bound to an empty literal and pushed mutable Strings to be
declared `Array(SpStr)`; it is declared `Array(String)`. Measured pieces: the
empty-literal pin's `cr_array_elem_type(TY_STRBUF)` answers `"String"` (only the
ivar/parameter pins spell `SpStr`), and the pin is not even reached with
`TY_STRBUF` because `spstr_locals` is filled in EMISSION order (`arr = []` is
emitted before `s = String.new`, so `cr_value_is_spstr(s)` is still false).
Changing `cr_array_elem_type` plus teaching `cr_find_pushed_elem` the SpStr fact
still emits `Array(String)` (both builds measured). The real fix is a
pre-emission `spstr_locals` fixpoint, which changes what every emission site
sees for every builder local — a manifest-wide move that a targeted subset
cannot validate, so it is parked as a full-run rung with the cheapest unblock
experiment written down. Tree back at HEAD; build and manifest check green.
Recorded in `experiments/2026-11-01-array-spstr-local-pin-reverted.md`.
Next item: the OTHER 446 seam, the transitive `String | SpStr` parameter
annotation (`Page.body_into(io)` forwards `io` to a `String | SpStr` callee) —
the smaller half of that rung — and the remaining 10 fixable DIFF rows
(`test_route_bang_to_s_arg`, `test_optional_format_operand_hold`,
`test_string_replace_prepend_insert_clear`, `test_string_case_map_default_i`,
`test_array_zip_empty_hash_arg`, `test_array_pad_through_sequence_receiver`,
`test_primitive_eq_user_class`, `test_static_class_test_on_array_class_eqq`,
`test_optional_float_operand_hold`, `test_i1027`).

Status (iteration 446, 2026-11-01): **a zero-argument `String.new` as a mutable
String — measured and REVERTED (no change, no PASS move).** `test_i1027`
(`puts "[#{M.make}]"`, a method that does `s = String.new; s << "hello"`) printed
`[]`: `String.new` with no arguments has no emitter arm, so it fell through to
Crystal's immutable `String.new()`, and `sp_mut_shovel` then took its `(x, y) :
SpStr?` arm and answered nil. The analyzer already types the LOCAL WRITE
`strbuf` (`--emit-types`). Prototype: zero-arg `String.new` on the builtin
`String` constant emits `SpStr.new("")`. Manifest delta 8 programs; the targeted
run gives two DIFF→PASS (`test_i1027`, `test_map_block_string_new_join`) but also
two DIFF→**BUILDFAIL** degradations, so it was reverted: `test_byref_param_name_group`
(`Page.body_into(io : String)` forwards `io` to a `String | SpStr` callee — the
annotation needs one transitive hop) and `test_mutable_str_into_str_array`
(`sp_store_any(a : Array(String), x : SpStr)` — an `Array(SpStr)` local pin).
A `strbuf`-type or builder-local trigger does not separate them (all three write
nodes are `strbuf`; the only builder fact is static to the share walk).
Tree back at HEAD, build and manifest check green. Recorded in
`experiments/2026-11-01-string-new-mutable-reverted.md`.
Next item: the two seams that unlock that rung — the `Array(SpStr)` local pin for
mutable-string stores, then the transitive `String | SpStr` parameter annotation
— and the remaining 10 fixable DIFF rows (`test_route_bang_to_s_arg`,
`test_optional_format_operand_hold`, `test_string_replace_prepend_insert_clear`,
`test_string_case_map_default_i`, `test_array_zip_empty_hash_arg`,
`test_array_pad_through_sequence_receiver`, `test_primitive_eq_user_class`,
`test_static_class_test_on_array_class_eqq`, `test_optional_float_operand_hold`,
`test_i1027`); the poly-hash store model stays parked in `BLOCKERS.md`
(boxed-hash model).

Status (iteration 445, 2026-11-01): **`s << int` appends the codepoint, not its
digits (2 DIFF→PASS).** A mutable String's `<<` went through `sp_mut_shovel`,
whose `SpStr#<<` does `@io << other.to_s`, so `"hello" << 33` gave "hello33"
where Ruby's `String#<<` with an Integer appends that codepoint's UTF-8
character ("hello!") and raises `RangeError("1114112 out of char range")` for an
out-of-range value (Crystal's `Int#chr` raises `ArgumentError` with a different
text). `cr_emit_str_append_arg` now wraps an Integer argument of the
`sp_str_shovel`/`sp_mut_shovel`/`sp_mut_concat` arms in the gated
`sp_str_chr_of(n : Int) : Char`, which checks Ruby's range and answers
`n.chr`; the conversion block that declares `RangeError` also tags on
`uses_str_chr_of`. Ruby's `String#concat(Integer)` has the same rule (measured),
so `concat` takes the same spelling; `SpStr#<<` itself is untouched (a Char
already reaches it as the character). Manifest delta is 3 programs; the targeted
run gives two DIFF→**PASS** (`test_string_lshift_int_codepoint` and
`test_poly_string_append_integer`, whose `a << -1` now raises Ruby's RangeError
and `c << 0x3042` appends あ), `test_string_append_boxed_integer` keeps its
BUILDFAIL, and no PASS regresses. Gate green (inventory unchanged, ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-01-shovel-int-codepoint.md`.
Next item: the remaining 10 fixable DIFF rows
(`test_route_bang_to_s_arg`, `test_optional_format_operand_hold`,
`test_string_replace_prepend_insert_clear`, `test_string_case_map_default_i`,
`test_i1027`, `test_array_zip_empty_hash_arg`, `test_array_pad_through_sequence_receiver`,
`test_primitive_eq_user_class`, `test_static_class_test_on_array_class_eqq`,
`test_optional_float_operand_hold`) and the remaining concat element-type
programs; the poly-hash store model stays parked in `BLOCKERS.md` (boxed-hash
model).

Status (iteration 444, 2026-11-01): **run `20261101-120700` adopted (1,388
PASS, 0 regressions).** The driver's delta run at the iteration-443 HEAD is
adopted and `test/crystal_corpus_baseline.txt` is re-baselined from it:
**PASS 1,388 / DIFF 102 / EXITDIFF 2 / BUILDFAIL 320 / BUILDTIMEOUT 0 /
REFUSED 7,347** over 9,159 programs, with the corpus gate 0 regressions against
the 1,380 baseline and the inventory 102/102 (11 fixable, 70 structural, 21
environmental). Its eight transitions are exactly iterations 436–443, all
DIFF→PASS or BUILDFAIL→PASS with no PASS lost: `test_block_next_value_join`,
`test_issue_3227_container`, `test_array_concat_nil_operand`,
`test_stored_filter_enumerator_with_index`,
`test_range_blockless_sort_by_enumerator`,
`test_each_with_index_to_a_ignores_block`,
`test_array_new_size_before_literal_fill` and `test_boxed_string_to_i_cruby`.
The three DIFF→PASS rows are removed from `test/crystal_diff_inventory.tsv`
(the driver recorded `inventory_rc 1` for them; it is `0` now), so the baseline
diff is those eight status rows only and every gate is green. Recorded in
`docs/internals/crystal-backend.md`.
Next item: the remaining 11 fixable DIFF rows
(`test_string_lshift_int_codepoint`, `test_route_bang_to_s_arg`,
`test_optional_format_operand_hold`, `test_string_replace_prepend_insert_clear`,
`test_string_case_map_default_i`, `test_i1027`, `test_array_zip_empty_hash_arg`,
`test_array_pad_through_sequence_receiver`, `test_primitive_eq_user_class`,
`test_static_class_test_on_array_class_eqq`, `test_optional_float_operand_hold`)
and the remaining concat element-type programs; the poly-hash store model stays
parked in `BLOCKERS.md` (boxed-hash model).

Status (iteration 443, 2026-11-01): **Ruby's underscore-tolerant `String#to_i`
on a boxed value (1 DIFF→PASS).** `test_boxed_string_to_i_cruby` was a DIFF
because the boxed helper `sp_to_i_any(x : String)` used Crystal's `to_i64`,
which stops at the first underscore, while Ruby reads a single `_` BETWEEN
digits (`"1_000"` is 1000, `"7__8"` is 7, `" -12_3x"` is -123). A probe showed
the typed arm already agrees (`sp_to_i_arg` → `sp_int_scan`), so `sp_to_i_any`
now calls the same non-strict scan, and the block holding
`sp_int_scan`/`sp_conv_base`/`TypeError`/`RangeError` also tags on
`uses_to_i_any`. Manifest delta is 9 programs (every `sp_to_i_any` emitter);
a targeted run of all nine gives exactly the target DIFF→**PASS**,
byte-identical to CRuby, plus iteration 436's still-un-adopted
`test_block_next_value_join` BUILDFAIL→PASS, with no PASS regression and no
other move. Past the Int64 word both spellings raise `RangeError` where CRuby
answers a Bignum (unchanged, recorded by the test). Gate green (inventory
105/105, ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-01-boxed-to-i-underscore.md`.
Next item: the other fixable DIFF rows (`test_string_lshift_int_codepoint`,
`test_route_bang_to_s_arg`, `test_optional_format_operand_hold`,
`test_string_replace_prepend_insert_clear`) and the remaining concat
element-type programs; the poly-hash store model stays parked in `BLOCKERS.md`
(boxed-hash model).

Status (iteration 442, 2026-11-01): **`Array.new`'s negative-size message (1
DIFF→PASS).** `test_array_new_size_before_literal_fill` differed in exactly one
value: Crystal's `ArgumentError` text (`"Negative array size: -1"`) against
Ruby's (`"negative array size"`); the evaluation order the test is named for
already agreed. Ruby evaluates the fill value before the size check (the probe
log reads `:size, :fill`), so the check must follow both operands: a gated
helper `sp_arr_new(n : Int, v : T) : Array(T) forall T` raises Ruby's message
then calls `Array(T).new(n, v)`, and Crystal's left-to-right argument
evaluation keeps the order. The emitter takes the helper only for a
two-argument `Array.new` on the builtin `Array` constant with an Int/BigInt size
that is not a literal non-negative Integer, so `Array.new(2, x)` does not move.
Manifest delta is 2 programs: the target DIFF→**PASS**, byte-identical to CRuby,
and `test_narrowed_element_local_pin`, which keeps its PASS. A targeted run of
both confirms it; no new DIFF. Gate green (inventory 105/105, ledger agree=107
refuse=19 diverge=2). Recorded in
`experiments/2026-11-01-array-new-negative-size-message.md`.
Next item: the other fixable DIFF rows (`test_boxed_string_to_i_cruby` needs
Ruby's underscore-tolerant `String#to_i`) and the remaining concat element-type
programs; the poly-hash store model stays parked in `BLOCKERS.md` (boxed-hash
model).

Status (iteration 441, 2026-11-01): **`to_a`/`entries` never call a block (1
DIFF→PASS).** `test_each_with_index_to_a_ignores_block` was a DIFF because the
emitter passed the user's block to Crystal's `to_a(&)`, which MAPS, while Ruby's
`Array#to_a`/`Enumerable#entries` take no block and never call one (`calls` must
stay 0). The blockless `each_with_index` was already materialized to
`...each_with_index().to_a`, so the user's `.to_a { }` became a second, mapping
`to_a`. A probe showed the block is already dropped for Array-typed receivers
but not for a Hash one, so the rule belongs to the method: `to_a`/`entries` with
zero arguments and a block (not a user method) now emit the receiver alone,
which also subsumes iteration 440's Range#sort_by special case. Manifest delta
is exactly 1 program (only four top-level tests pass a block to `to_a`/`entries`;
two refuse earlier): `test_each_with_index_to_a_ignores_block` DIFF→**PASS**,
byte-identical to CRuby including `calls == 0`; a 42-program targeted run gives
no PASS regression and no other move. The inventory row stays until the next
full run adopts the transition (a removal now would leave that baselined DIFF
unclassified). Gate green (inventory 105/105, ledger agree=107 refuse=19
diverge=2). Recorded in `experiments/2026-11-01-to-a-ignores-block.md`.
Next item: the remaining concat element-type programs
(`test_array_concat_boxed_into_nilable_number`, `test_concat_value_unheld_receiver`)
and the other 13 fixable DIFF rows; the poly-hash store model stays parked in
`BLOCKERS.md` (boxed-hash model).

Status (iteration 440, 2026-11-01): **a blockless `Range#sort_by` enumerator (1
PASS).** `test_range_blockless_sort_by_enumerator` failed because Crystal's
`Range` has no `sort_by` (nor `sort`: both are `Indexable` methods) for either
the blockless or the block form. The backend represents a Range Enumerator
eagerly (the `Range#each` no-block precedent), so `sort_by` with zero arguments
on a `TY_RANGE`/`RangeNode` receiver now emits `(recv).to_a.sort`, and with a
block `(recv).to_a.sort_by { }`; the iteration-439 desugar already rewrites the
stored `e.each { }`/`.with_index { }` into that block form. CRuby's measured
answers drove two more pieces: `Enumerator#to_a` ignores a block while Crystal's
`to_a(&)` maps, so `to_a`/`entries` with a block over this value drops the block,
and the render-position `.class` of a local bound to the blockless call answers
`SpClassName.new("Enumerator")`. Manifest delta is exactly 1 program:
`test_range_blockless_sort_by_enumerator` BUILDFAIL→**PASS**, byte-identical to
CRuby; a 157-program targeted run (every top-level test mentioning `sort_by`
plus the Range-walking tests) gives exactly this one transition, no PASS
regression, no new DIFF. Gate green (inventory 105/105, ledger agree=107
refuse=19 diverge=2). Recorded in
`experiments/2026-11-01-range-blockless-sort-by.md`.
Next item: the remaining concat element-type programs
(`test_array_concat_boxed_into_nilable_number`, `test_concat_value_unheld_receiver`);
the poly-hash store model stays parked in `BLOCKERS.md` (boxed-hash model).

Status (iteration 439, 2026-11-01): **a stored blockless `select`/`reject`
driven by `.with_index` (1 PASS).** `test_stored_filter_enumerator_with_index`
stores a blockless stage (`e = h.select; e.with_index { |kv, i| i.odd? }`), and a
blockless `select` has no Crystal value, so the stage local failed to build.
`desugar_hash_iter_with_index` (`src/analyze_desugar.c`) accepted only a direct
`CallNode` receiver and treated an empty argument list as real arguments;
`hwi_stored_value` now resolves a receiver local written exactly once and read
exactly once (at this node, name-wide counts, through `ParenthesesNode`) to the
call it was bound from, a STORED `select`/`filter`/`reject` joins the
one-block-call-per-element set, and the now-dead initializer is replaced by
`nil` so the blockless stage is never emitted and the receiver runs once. The
change is in the shared analyzer, so `make test` validates the C corpus. The
work landed in the `checkpoint` commit `3a6e41265`; this iteration re-validated
it and did the bookkeeping. Manifest delta is exactly 1 program:
`test_stored_filter_enumerator_with_index` BUILDFAIL→**PASS**, byte-identical to
CRuby; a re-run of all 109 top-level `with_index` programs (the whole blast
radius) gives exactly this one transition, no PASS regression, no new DIFF. Gate
green. Recorded in `experiments/2026-11-01-stored-filter-with-index.md`.
Next item: the `Range#sort_by` blockless enumerator
(`test_range_blockless_sort_by_enumerator`), then the remaining concat
element-type programs; the poly-hash store model stays parked in `BLOCKERS.md`
(boxed-hash model).

Status (iteration 438, 2026-11-01): **concat with a nilable array operand (1
PASS).** `test_array_concat_nil_operand` binds `x = maybe_array(false)` whose
method has a nil branch, so Crystal infers `Array(Int64)?` and `a.concat(x)`
has no overload for the union (Ruby raises TypeError). `cr_local_write_call`
resolves the call behind a local's single write and `cr_local_write_may_nil`
asks the analyzer's tail-nil walk plus `ret_obj_may_nil`; a one-argument
blockless `concat` on an array then emits an explicit nil guard raising Ruby's
`no implicit conversion of nil into Array`, keeping the raw concat otherwise
(so a non-matching array arm keeps its honest build error). `TypeError` is
gated. Manifest delta is exactly 1 program: `test_array_concat_nil_operand`
BUILDFAIL→**PASS**, byte-identical to CRuby; no other emission moved, no PASS
regression, no new DIFF. Recorded in
`experiments/2026-11-01-concat-nil-operand.md`.
Next item: the parked poly-hash model for union hash stores, then the
stored-filter/with_index enumerator and the `Range#sort_by` enumerator (the
remaining concat element-type programs need array widening).

Status (iteration 437, 2026-11-01): **a mixed String/SpStr literal: element
size, sort and class (1 PASS).** `test_issue_3227_container` reads elements of
`box = [a, "z", 1]` and had four seams on the element union: `.length`,
`["b", seed, "a"].sort` (no single `<=>` overload), `seed * 2` (`SpStr` has no
`*`) and `p box[0].class` (Crystal says `SpStr`; Ruby `String`).
`cr_mixed_literal_elem` (via `cr_array_literal_of`) recognises an element read
of a heterogeneous literal or of a local bound to one and routes `size`/`length`
through `sp_len_any`; `cr_literal_mixes_str` routes sort of a plain-String +
`SpStr` literal through `sp_cmp_any` (new `String|SpStr` arm); `String#*` on a
definite `SpStr` uses gated `sp_str_mul`; render-position `.class` on a
may-`SpStr` value uses gated `sp_class_of_mut`. Manifest delta is 19 programs:
`test_issue_3227_container` BUILDFAIL→**PASS**, byte-identical to CRuby; the
other eighteen keep their statuses. No PASS regression; no new DIFF. Recorded in
`experiments/2026-11-01-mixed-literal-str.md`.
Next item: the parked poly-hash model for union hash stores, then the remaining
concat element-type programs, the stored-filter/with_index enumerator and the
`Range#sort_by` enumerator.

Status (iteration 436, 2026-11-01): **to_i on a yield-bound local answers Ruby's
nil as 0 (1 PASS).** `v = yield e` is typed `Int64 | Nil` by Crystal even when
the analyzer typed the yield `Int`; `v.to_i` was raw and Crystal's Nil has no
`to_i` (Ruby's `nil.to_i` is 0). `cr_local_binds_yield` recognises a local whose
single write is a `yield`; the poly `to_i` arm (`sp_to_i_any`) now also fires for
it, and `sp_to_i_any` gained a `Nil` arm answering `0_i64`. Manifest delta is 9
programs: `test_block_next_value_join` BUILDFAIL→**PASS**, byte-identical to
CRuby; the four baselined PASSes hold; `test_boxed_string_to_i_cruby` keeps its
baselined DIFF and the three other BUILDFAILs stay BUILDFAIL. No PASS
regression; no new DIFF. Recorded in `experiments/2026-11-01-yield-to-i.md`.
Next item: the parked poly-hash model for union hash stores, then the remaining
concat element-type programs, the stored-filter/with_index enumerator and the
`Range#sort_by` enumerator.

Status (iteration 435, 2026-11-01): **run `20261101-050157` adopted (1,380 PASS,
0 regressions).** The driver's full delta run at the iteration-434 HEAD reports
PASS 1,380 / DIFF 105 / EXITDIFF 2 / BUILDFAIL 325 / BUILDTIMEOUT 0 / REFUSED
7,347 over 9,159 programs, with the corpus gate 0 regressions against the 1,376
baseline and the inventory 105/105 (14 fixable, 70 structural, 21
environmental). Its four transitions are exactly iterations 431–434, all
BUILDFAIL→PASS: `test_io_stdout_tty_chain`, `test_boxed_match_user_method`,
`test_time_predicates_getgm` and `test_file_pipe_io_operand`; no PASS was lost.
`test/crystal_corpus_baseline.txt` is re-baselined from it with the previous row
order kept, so the diff is only the four status rows. Recorded in
`docs/internals/crystal-backend.md`. Next item: the parked poly-hash model for
union hash stores, then the remaining concat element-type programs, the
stored-filter/with_index enumerator and the `Range#sort_by` enumerator.

Status (iteration 434, 2026-11-01): **File.pipe? accepts a path or an IO (1
PASS).** `File.pipe?(r)` with an open `IO.pipe` descriptor failed
(`undefined method 'pipe?' for File.class`); Ruby accepts a path (true for a
FIFO, false for a missing path) and an open IO. A `pipe?` class method on the
builtin `File` constant now emits the gated `sp_file_pipe_p(arg)`: a String arm
asks `File.info(x).type.pipe?` and answers false on `File::NotFoundError`; an
IO::FileDescriptor arm asks `x.info.type.pipe?`. A user-defined `File` class
keeps its own method. Manifest delta is exactly 1 program:
`test_file_pipe_io_operand` BUILDFAIL→**PASS**, byte-identical to CRuby. No other
emission moved; no new DIFF. Recorded in `experiments/2026-11-01-file-pipe.md`.
Next item: the parked poly-hash model for union hash stores, then the remaining
concat element-type programs, the stored-filter/with_index enumerator and the
`Range#sort_by` enumerator.

Status (iteration 433, 2026-11-01): **Time#getgm is #utc under another name (1
PASS).** `t.getgm` failed; Ruby's `getgm`/`getutc` answer a new Time in UTC and
Crystal spells that `to_utc`. The zero-argument Time zone-conversion arm now also
covers `getgm`/`getutc`, both emitting `.to_utc` (the in-place `gmtime` stays
refused, since Crystal's Time is immutable). Manifest delta is exactly 1 program:
`test_time_predicates_getgm` BUILDFAIL→**PASS**, byte-identical to CRuby. No
other emission moved; no new DIFF. Recorded in
`experiments/2026-11-01-time-getgm.md`. Next item: the parked poly-hash model for
union hash stores, then the remaining concat element-type programs, the
stored-filter/with_index enumerator and the `Range#sort_by` enumerator.

Status (iteration 432, 2026-11-01): **match? on a poly receiver dispatches at run
time (1 PASS).** `x.match?(/ab/)` with `x` a poly parameter (String, Symbol, or a
user class with its own `match?`) emitted a raw call for the String site. The arm
now emits the gated `sp_match_any(recv, pat)`: String/SpStr/Symbol/Regex arms
reuse `sp_match_p`, Nil and the common builtin kinds raise Ruby's NoMethodError,
and the generic arm calls the receiver's OWN `match?` (the body is monomorphized
per call site, so a user method resolves). Manifest delta is exactly 1 program:
`test_boxed_match_user_method` BUILDFAIL→**PASS**, byte-identical to CRuby. No
other emission moved; no new DIFF. Recorded in
`experiments/2026-11-01-poly-match.md`. Next item: the parked poly-hash model
for union hash stores, then the remaining concat element-type programs, the
stored-filter/with_index enumerator and the `Range#sort_by` enumerator.

Status (iteration 431, 2026-11-01): **IO#isatty is #tty? under another name (1
PASS).** `STDERR.isatty` failed; Crystal spells the predicate `tty?`. A
zero-argument `isatty` on an IO receiver (`srt == TY_IO` or an IO global
constant) now emits `(recv).tty?`, unless a user method owns the name. Manifest
delta is exactly 1 program: `test_io_stdout_tty_chain` BUILDFAIL→**PASS**,
byte-identical to CRuby. The mutable-value Hash ivar prototype is recorded in
`experiments/2026-11-01-mutable-hash-ivar-probe.md`: the class becomes
consistent, but the program then stops on the union HASH STORE, which needs the
parked poly-hash model; moved no status and was reverted. No other emission
moved; no new DIFF. Recorded in `experiments/2026-11-01-io-isatty.md`. Next item:
the parked poly-hash model for union hash stores, then the remaining concat
element-type programs, the stored-filter/with_index enumerator and the
`Range#sort_by` enumerator.

Status (iteration 430, 2026-11-01): **run `20261101-035803` adopted (1,376 PASS,
0 regressions).** The driver's full delta run at the iteration-429 HEAD reports
PASS 1,376 / DIFF 105 / EXITDIFF 2 / BUILDFAIL 329 / BUILDTIMEOUT 0 / REFUSED
7,347 over 9,159 programs, with the corpus gate 0 regressions against the 1,371
baseline and the inventory 105/105 (14 fixable, 70 structural, 21
environmental). Its five transitions are exactly iterations 426–429, all
BUILDFAIL→PASS: `test_bang_result_through_shared_handle`,
`test_nil_time_return_narrow_logic`,
`test_append_hash_literal_through_untyped_index`,
`test_append_through_reader_reached_twice` and `test_issue_3298`; no PASS was
lost. `test/crystal_corpus_baseline.txt` is re-baselined from it with the
previous row order kept, so the diff is only the five status rows. Recorded in
`docs/internals/crystal-backend.md`. Next item: the mutable-value Hash store
(`Hash(String,String)#[]= SpStr`), then the remaining concat element-type
programs and the poly-hash store clusters.

Status (iteration 429, 2026-11-01): **a String pushed into an Array(SpStr), and
puts' newline rule (1 PASS).** `test_issue_3298` (`@cookies = [+""]`, declared
`Array(SpStr)` by iteration 428) failed on `@cookies.push(line)` with a plain
String; after that, Crystal's generic `puts(obj)` added a newline where Ruby's
does not (the content already ended with `\n`). A push of a String/StrBuf into a
receiver whose emitted type is `Array(SpStr)` now wraps the argument in
`SpStr.wrap(...)`, and `puts` with one definite SpStr argument emits
`puts((arg).to_s)` (the String overload keeps Ruby's trailing-newline rule).
Manifest delta is 10 programs: the target BUILDFAIL→**PASS** (byte-identical to
CRuby), eight baselined PASSes hold, and `test_string_append_boxed_integer`
keeps BUILDFAIL. No PASS regression; no new DIFF. Recorded in
`experiments/2026-11-01-spstr-array-push-puts.md`. Next item: the
mutable-value Hash store (`Hash(String,String)#[]= SpStr`), then the remaining
concat element-type programs and the poly-hash store clusters.

Status (iteration 428, 2026-11-01): **a union element op split + a mutable-string
array ivar (2 PASS).** `folder["devices"]` on a `Hash | Jar` union is
`Array(SpValue) | String`; `<<`/`concat` on it failed because Crystal's overload
unification picks the generic `(Array(T), v : T)` with a union element. The
receiver is now split at the call site: the `Array(SpValue)` arm boxes (or
`sp_concat_any`s), a string-ish argument appends on the `SpStr` arm, and the
immutable-String/nil/non-String arms raise at the use site; the receiver is
evaluated once, then the argument in the taken arm. The first program then
failed on `@items = [+"x"]` (literal `Array(SpStr)`, declaration
`Array(String)`); `cr_ivar_spstr_array` now declares such an ivar
`Array(SpStr)`. Manifest delta is 5 programs:
`test_append_hash_literal_through_untyped_index` and
`test_append_through_reader_reached_twice` BUILDFAIL→**PASS**; the baselined PASS
holds; two keep BUILDFAIL (`test_hash_each_value_into_mutable_string_param` now
stops on its mutable-value Hash store). No PASS regression; no new DIFF.
Recorded in `experiments/2026-11-01-union-elem-split.md`. Next item: the
mutable-value Hash store (`Hash(String,String)#[]= SpStr`), then the remaining
concat element-type programs and the poly-hash store clusters.

Status (iteration 427, 2026-11-01): **a nilable left of `&&` answers nil, not its
truthy type (1 PASS).** `def self.maybe(s); (s && Time.at(0).utc) || nil; end`
answers `Time | Nil` in Ruby (a `String?` left's only falsy value is nil), but
Crystal types `s && time` as `String? | Time`, so a caller's `else` arm after
`a.nil?` is `String | Time` and `.year` failed. The `&&` arm now emits
`(left ? right : nil)` when the left is a known nilable local/parameter of a
non-Bool kind (not Poly/Unknown); Bool lefts keep the plain `&&`. Manifest delta
is 4 programs: `test_nil_time_return_narrow_logic` BUILDFAIL→**PASS**
(byte-identical to CRuby) and three baselined PASSes hold. The union-`<<`
case-split retry is recorded in `experiments/2026-11-01-union-shovel.md` (it
builds but exposes the union concat and mutable-value Hash seams; reverted). No
PASS regression; no new DIFF. Recorded in
`experiments/2026-11-01-nilable-and-left.md`. Next item: the union concat and
mutable-value Hash seams, then the remaining concat element-type programs and
the poly-hash store clusters.

Status (iteration 426, 2026-11-01): **String#swapcase! on a shared mutable
handle (1 PASS).** `u.swapcase!` on an `SpStr` read out of a shared Hash failed:
SpStr carries every in-place mutator the emitter routes to it, but not
swapcase!. A `swapcase!` arm for a definite SpStr emits the gated
`sp_str_swapcase_bang`, which flips each character's case through the same
Ruby-exact predicate `sp_str_swapcase` uses, answers nil when nothing changed,
and replaces the buffer on the receiver (keeping its identity for the shared
handle). Manifest delta is exactly 1 program:
`test_bang_result_through_shared_handle` BUILDFAIL→**PASS** (byte-identical to
CRuby on all sixteen lines). The abandoned union-`<<` experiment is recorded in
`experiments/2026-11-01-union-shovel.md`: Crystal unifies the generic
`(Array(T), v : T)` element with the argument, so a universal fallback does not
rescue a union receiver; the emitter must split the union at the call site. No
other emission moved; no new DIFF. Recorded in
`experiments/2026-11-01-swapcase-bang.md`. Next item: split the union `<<`
receiver at the call site, then the remaining concat element-type programs and
the poly-hash store clusters.

Status (iteration 425, 2026-11-01): **run `20261101-024715` adopted (1,371 PASS,
0 regressions).** The driver's full delta run at the iteration-424 HEAD reports
PASS 1,371 / DIFF 105 / EXITDIFF 2 / BUILDFAIL 334 / BUILDTIMEOUT 0 / REFUSED
7,347 over 9,159 programs, with the corpus gate 0 regressions against the 1,365
baseline and the inventory 105/105 (14 fixable, 70 structural, 21
environmental). Its six transitions are exactly iterations 421–424, all
BUILDFAIL→PASS: `test_issue_3319_comparable_mixed_sort`,
`test_valued_break_deep`, `test_case_when_class_scalar_predicate`,
`test_map_obj_array_poly_field`, `test_setter_value_nil_int_param_returned` and
`test_setter_value_temp_many_inlines`; no PASS was lost.
`test/crystal_corpus_baseline.txt` is re-baselined from it with the previous row
order kept, so the diff is only the six status rows. Recorded in
`docs/internals/crystal-backend.md`. Next item: the remaining concat
element-type programs (`array_concat_boxed_into_nilable_number`,
`concat_value_unheld_receiver`), then the poly-hash store clusters.

Status (iteration 424, 2026-11-01): **a yield of a nilable reader asserts at the
yield (1 PASS).** `class Box; attr_reader :v; def v=(x) = @v = x; end` has no
`initialize`, so `@v` is declared `Int64?` and `yield @b.v` handed the block a
nilable value; `x * 2` failed. Ruby passes nil only if the getter is read before
any setter (the block fails at its own use). The yield emitter now asserts
`.not_nil!` on an argument that is a nilable reader, hand-written getter or ivar
read, keeping the block parameter concrete (the analyzer typed the yielded value
by the ivar's inferred kind). Manifest delta is exactly 1 program:
`test_setter_value_temp_many_inlines` BUILDFAIL→**PASS**, byte-identical to CRuby
on all twenty sums. No other emission moved; no new DIFF. Recorded in
`experiments/2026-11-01-yield-nilable-reader.md`. Next item: the remaining
concat element-type programs (`array_concat_boxed_into_nilable_number`,
`concat_value_unheld_receiver`), then the poly-hash store clusters.

Status (iteration 423, 2026-11-01): **stdlib-collision class names in type
positions (3 PASS).** Three programs declared an ivar/local of a user class whose
emitted name is remapped (`class Box` → `Sp_Box`), but `cr_map_type` and
`cr_array_elem_type` wrote the raw class name, so `@box : Box` failed with
"can't declare variable of generic non-instantiated type Box(T)". Both now spell
a user class through `cr_class_type_name` (object, object-array and array-element
cases); an unremapped class is unchanged. Manifest delta is 7 programs, all
BUILDFAIL at baseline: `test_case_when_class_scalar_predicate`,
`test_map_obj_array_poly_field` and `test_setter_value_nil_int_param_returned`
BUILDFAIL→**PASS**; the other four keep BUILDFAIL with changed emission. No
baselined PASS was in the set; no new DIFF. Recorded in
`experiments/2026-11-01-remapped-type-names.md`. Next item: the `Nil` arithmetic
seam in `test_setter_value_temp_many_inlines`, then the remaining concat
element-type programs and the poly-hash store clusters.

Status (iteration 422, 2026-11-01): **a valued break through a method's tail
iterator (1 PASS).** `def once; [1,2,3].each { |x| break x * 10 if x == 2 };
end` is inferred by Crystal as `Int32 | Nil` (the conditional break leaves a
no-break path modelled with Nil), so `sum += once` did not compile even though
the runtime answer is the break value. `cr_call_valued_break` recognises a call
whose callee body tail is an iterator with a `break <non-nil value>` and
`cr_emit_operand_nn` asserts `.not_nil!` in operand position (Ruby's iterator
answers the break value or the receiver). Manifest delta is exactly 1 program:
`test_valued_break_deep` BUILDFAIL→**PASS** (byte-identical to CRuby, including
the 40-deep recursion and 50-deep relay chain). No other emission moved; no
baselined PASS could regress; no new DIFF. Recorded in
`experiments/2026-11-01-valued-break.md`. Next item: the remaining concat
element-type programs (`array_concat_boxed_into_nilable_number`,
`concat_value_unheld_receiver`), then the 3+3+2 poly-hash store clusters.

Status (iteration 421, 2026-11-01): **min/max on a non-empty literal keep the
element type (1 PASS).** `shapes.min.area` on `[Rectangle, Circle, Rectangle]`
answered a boxed `SpValue` from `sp_arr_min`, so `.area` failed. When the
receiver is a local whose only write is a non-empty array literal and it is not
a boxed carrier, the arm now emits the native `min?.not_nil!`/`max?.not_nil!`
(a non-empty literal cannot answer Ruby's nil, and the element type survives).
The first cut regressed `test_empty_array_pop_shift_minmax_nil` (a drained
`[3.5]`); the predicate now rejects a local any later call drains/replaces.
Manifest delta is 6 programs: `test_issue_3319_comparable_mixed_sort`
BUILDFAIL→**PASS**, four baselined PASSes hold, one BUILDFAIL keeps its status
with changed emission. No baselined PASS changed status; no new DIFF. Recorded
in `experiments/2026-11-01-nonempty-min-max.md`. Next item: the
`test_valued_break_deep` valued-break model, then the remaining concat
element-type programs and the 3+3+2 poly-hash store clusters.

Status (iteration 420, 2026-11-01): **run `20261101-014921` adopted (1,365 PASS,
0 regressions).** The driver's full delta run at the iteration-419 HEAD reports
PASS 1,365 / DIFF 105 / EXITDIFF 2 / BUILDFAIL 340 / BUILDTIMEOUT 0 / REFUSED
7,347 over 9,159 programs, with the corpus gate 0 regressions against the 1,353
baseline and the inventory 105/105 (14 fixable, 70 structural, 21
environmental). Its 15 transitions are exactly iterations 416–419: eight
REFUSED→PASS (the Comparable/Math mixin programs, `test_issue_3188`, and
`test_range_object_bounds_limit`), four BUILDFAIL→PASS
(`test_and_arm_returns_nil`, `test_ivar_write_value_ptr_array`,
`test_class_includes_builtin_module`, `test_const_builtin_mixin_presence`), and
three REFUSED→BUILDFAIL exposures (`test_multi_assign_ivar_type`,
`test_call_plan_poly_operator_override`,
`test_issue_3319_comparable_mixed_sort`); no PASS was lost.
`test/crystal_corpus_baseline.txt` is re-baselined from it with the previous row
order kept, so the diff is only the 15 status rows. Recorded in
`docs/internals/crystal-backend.md`. Next item:
`test_issue_3319_comparable_mixed_sort` (emit a heterogeneous user-object
literal as a common-ancestor `Array(Shape)` so the sort uses the comparator),
then the `test_valued_break_deep` valued-break model and the remaining concat
element-type programs.

Status (iteration 419, 2026-11-01): **a user-class comparator for `sp_cmp_any`
(1 PASS).** The poly-array sort comparator had no user-object arm, so a
heterogeneous array of user classes raised ArgumentError even though the class
defines `<=>`. `sp_cmp_any` now falls through to `sp_cmp_user(x, y)`: a generic
overload keeps Ruby's ArgumentError, and every top-level user class whose own
`<=>` returns an Integer gets a specific `sp_cmp_user(x : C, y : C)` that calls
`x <=> y`, raises on nil, and narrows to Int32; `sp_cmp_any` is monomorphized,
so the most-specific overload is chosen. The Comparable include guard no longer
refuses a class with subclasses (the comparator covers that sort); the
Object-reopen and nil-`<=>` guards stay. Manifest delta is 18 programs:
`test_issue_3188` REFUSED→**PASS**, every baselined PASS holds, and the only
other movement is two REFUSED→BUILDFAIL exposures. No new DIFF. Recorded in
`experiments/2026-11-01-user-class-comparator.md`. Next item:
`test_issue_3319_comparable_mixed_sort` (emit a heterogeneous user-object
literal as a common-ancestor `Array(Shape)`), then the remaining concat and
poly-hash clusters.

Status (iteration 418, 2026-11-01): **`include Comparable` / `include Math` in a
class body (9 PASS).** `include Comparable` is a build error in Crystal (generic
`Comparable(T)`), and `include Math` in a class was skipped so a bare `PI` did
not resolve; `SomeModule.class` also rendered `Class` instead of Ruby's
`Module`. `cr_include_decl` (now given the owning class) emits
`include Comparable(<Class>)` when the class defines `<=>`, and the include plus
a raising `<=>` when it does not (Ruby's use-site failure). It leaves the
include refused when the includer is `Object`, when a `<=>` class has subclasses
(a heterogeneous sort needs the parked boxed comparator), and when the `<=>` can
answer nil. `include Math` is emitted as Crystal's own mixin and a user module's
`.class` answers `SpClassName.new("Module")`. Manifest delta is 10 programs: 9
PASS gains (seven REFUSED→PASS, two BUILDFAIL→PASS) and one REFUSED→BUILDFAIL
exposure. The first cut emitted the include unconditionally and made four new
DIFFs; the guards leave all four REFUSED, so no new DIFF lands. No baselined
PASS changed status. Recorded in
`experiments/2026-11-01-include-comparable.md`. Next item: the parked boxed
comparator (`sp_cmp_any` has no user-object arm) would unlock the four
Comparable programs the guards keep refused, then the remaining concat and
poly-hash clusters.

Status (iteration 417, 2026-11-01): **an endless `initialize` counts as
assigning its ivars (1 PASS).** `def initialize(hp) = (@hp = hp)` and
`def initialize = (@herd = [...])` were not seen by
`cr_ivar_assigned_in_init`, which scanned only the `StatementsNode` array, so
both ivars were declared nilable and `t += m.hp` failed on `Int64 | Nil`. A
recursive `cr_find_ivar_write` looks through the parentheses an endless body
wraps the assignment in; `cr_ivar_assigned_in_init` uses it, and the nilable
half uses the same recursion so a literal nil/nil-passed parameter in an endless
initializer still marks the slot nilable. Iteration 349 probed this shape and
reverted it for moving no program; this is that case. Manifest delta is 13
programs: `test_ivar_write_value_ptr_array` BUILDFAIL→**PASS** (byte-identical
to CRuby), the other twelve keep their status. No baselined PASS changed status;
no new DIFF. Recorded in `experiments/2026-11-01-endless-init-ivar.md`. Next
item: the `test_valued_break_deep` valued-break return model, then the remaining
concat element-type programs and the 3+3+2 poly-hash store clusters.

Status (iteration 416, 2026-11-01): **a provably truthy local short-circuits
`||` (1 PASS).** `p((a || a.analyze).name)` with `a = Att.new` answers `a` in
Ruby, but Crystal types the `||` as `Att | Nil`; the same file's
`att && att.analyze` failed on a bare generated reader being nilable.
`cr_lit_truthiness` now answers 1 for a local with exactly ONE unconditional
write to a provably non-nil value (constructor or non-nil literal/array/hash),
and `cr_recv_nilable_reader` recognises a bare reader of the enclosing class so
the guarded arm asserts `.not_nil!`. The first cut (type-only) regressed three
PASSes and made one DIFF; a second (ignoring conditional writes) degraded
`test_or_default_never_nil` to BUILDFAIL; both were replaced by the write proof.
Manifest delta is 5 programs: the target BUILDFAIL→**PASS**, three PASSes hold,
one BUILDFAIL keeps its status. No baselined PASS changed status; no new DIFF.
Recorded in `experiments/2026-11-01-truthy-local-or.md`. Next item: the
remaining concat element-type programs and the 3+3+2 poly-hash store clusters.

Status (iteration 415, 2026-11-01): **run `20261101-012456` adopted (1,353 PASS,
0 regressions).** The driver's full delta run at the iteration-414 HEAD reports
PASS 1,353 / DIFF 105 / EXITDIFF 2 / BUILDFAIL 341 / BUILDTIMEOUT 0 / REFUSED
7,358 over 9,159 programs, with the corpus gate 0 regressions against the 1,346
baseline and the inventory 105/105 (14 fixable, 70 structural, 21
environmental). Its 10 transitions are exactly iterations 410–414: six
BUILDFAIL→PASS, one REFUSED→PASS
(`test_source_encoding_latin1_literal`), and three REFUSED→BUILDFAIL exposures
(`test_array_set_ops_poly_operand`, `test_singleton_parent_object_poly_dispatch`,
`test_ivar_recv_before_call_arg`); no PASS was lost.
`test/crystal_corpus_baseline.txt` is re-baselined from it with the previous row
order kept, so the diff is only the 10 status rows. Recorded in
`docs/internals/crystal-backend.md`. Next item: the two remaining concat
element-type programs, then the 3+3+2 poly-hash store clusters and the
`bytesize`/boxed-append seam in `test_string_append_boxed_integer`.

Status (iteration 414, 2026-11-01): **String#getbyte translates through a runtime
dispatch (2 PASS).** Crystal has no `String#getbyte`, and one program also has to
beat the builtin stand-down for a name a user class owns (`Shadow#getbyte(a,b)`)
with a poly receiver whose instantiation is a String. A `getbyte` arm now emits
`sp_getbyte(recv, i)` for a String/SpStr/poly/unknown receiver with one Int
argument, asserting `.not_nil!` in a nil-intolerant position and keeping the
nilable answer otherwise. `sp_str_getbyte` applies Ruby's negative index and
nil-out-of-range rule (`to_slice[i]`); `sp_getbyte` dispatches String/SpStr and
raises NoMethodError for other classes. Manifest delta is 4 programs:
`test_poly_dispatch_arity_mismatch_collision` BUILDFAIL→**PASS** and
`test_source_encoding_latin1_literal` REFUSED→**PASS**;
`test_string_append_boxed_integer` keeps BUILDFAIL (next seam: `bytesize` on the
same `String | Int64` parameter); `test_ivar_recv_before_call_arg` is a
REFUSED→BUILDFAIL exposure. No baselined PASS changed status; no new DIFF.
Recorded in `experiments/2026-11-01-string-getbyte.md`. Next item: the remaining
concat element-type programs, then the 3+3+2 poly-hash store clusters and the
`bytesize`/boxed-append seam in `test_string_append_boxed_integer`.

Status (iteration 413, 2026-11-01): **a heterogeneous literal reaching a
mutating parameter is boxed (1 PASS).** `cat([1,"x"], [:y,2])` passes union
arrays to untyped parameters that `concat`/`unshift`, which Crystal cannot
typecheck. The poly-array machinery now accepts a heterogeneous literal as a
boxed source, marks a parameter only when its body writes elements (resolved to
the reader's owner scope, so writes inside a block count) or stores it into an
ivar (`@a = a`), emits a direct literal argument as
`[sp_box(e), ...] of SpValue`, widens a heterogeneous local literal when a later
store introduces a third kind, and makes `sp_concat_any` snapshot its source so
`a.concat(a)` is safe. Empty literals are excluded as boxed sources (that
exposed a pre-existing `case/when` identity DIFF). The first cut regressed six
scan/typed-array PASSes by missing block writes and the ivar-store flow; both
are fixed and re-verified. Manifest delta is 15 programs:
`test_poly_array_concat_unshift_rindex` BUILDFAIL→**PASS** (byte-identical to
CRuby), six baselined PASSes hold, two REFUSED→BUILDFAIL exposures. No baselined
PASS changed status; no new DIFF. Recorded in
`experiments/2026-11-01-poly-array-literal-param.md`. Next item: the two
remaining concat element-type programs
(`array_concat_boxed_into_nilable_number`, `concat_value_unheld_receiver`), then
the 3+3+2 poly-hash store clusters.

Status (iteration 412, 2026-11-01): **multi-line conditional receivers in helper
calls (2 PASS).** Both `expecting token ')', not ','` programs pass a multi-line
`if`/`case` where Crystal needs one expression. `sp_ident`'s operands and the two
`sp_hash_store_any(receiver, ...)` spellings now parenthesize a multi-line
`if`/`unless`/`case` operand. The generic index read parenthesizes such a
receiver before `[` (previously `(c ? {} : {})[5]` emitted the control expression
and `[5]` as two statements), and a conditional receiver whose analyzer kind is
`TY_POLY_POLY_HASH` takes the boxed-key read plus miss-to-nil coalescing,
matching Ruby's nil for a missing key. The parentheses are conditional on a
control-expression operand/receiver, so no other program's emission moved.
Manifest delta is exactly 2 programs, both BUILDFAIL→**PASS** (byte-identical to
CRuby): `test_hash_literal_conditional_receiver_key` and
`test_identity_conditional_poly_arms`. No baselined PASS changed status; no new
DIFF. Recorded in `experiments/2026-11-01-multiline-conditional-receivers.md`.
Next item: the remaining concat element-type widening programs (3), then the
3+3+2 poly-hash store clusters.

Status (iteration 411, 2026-11-01): **run `20261101-000720` adopted (1,346
PASS, 0 regressions).** The driver's full delta run at the iteration-409 HEAD
reports PASS 1,346 / DIFF 105 / EXITDIFF 2 / BUILDFAIL 344 / BUILDTIMEOUT 0 /
REFUSED 7,362 over 9,159 programs, with the corpus gate 0 regressions against
the 1,314 baseline and the inventory 105/105 (14 fixable, 70 structural, 21
environmental). Its 33 transitions are exactly iterations 400–409: 32 programs
gained a PASS and `test_poly_splice_float_array_keeps_integer` became a named
REFUSED; no PASS was lost. `test/crystal_corpus_baseline.txt` is re-baselined
from it with the previous row order kept, so the diff is only the 33 status
rows. Iteration 410's class-value-fold PASSes
(`test_exception_accessor_dispatch_class`,
`test_exception_subclass_allocate_override`) landed after the run, so HEAD
expects **1,348 PASS / BUILDFAIL 342**; the next run records them. Recorded in
`docs/internals/crystal-backend.md`. Next item: the remaining concat
element-type widening programs (3), then the 3+3+2 poly-hash store clusters.

Status (iteration 410, 2026-11-01): **a class-value literal read folds to the
class constant (2 PASS).** `k = [Cfg, 0][0]; k.key` built the literal as
`Array(Cfg.class | Int64)`, so the constant-index read answered a union and
`k.key` failed on the Int64 arm. The index-read emission now folds a fresh
`ArrayNode` of side-effect-free elements (constants/literals only) at a constant
index that selects a `ConstantReadNode` to that constant directly: `[Cfg,0][0]`
emits `Cfg`, whose metaclass type answers the class method (inherited ones too).
Manifest delta is 2 programs, both BUILDFAIL→**PASS**:
`test_exception_accessor_dispatch_class` (byte-identical to CRuby) and
`test_exception_subclass_allocate_override`. No baselined PASS changed status;
no new DIFF. Recorded in
`experiments/2026-11-01-class-value-literal-fold.md`. Next item: the remaining
concat element-type widening programs (3), then the 3+3+2 poly-hash store
clusters.

Status (iteration 409, 2026-11-01): **a boxed-array call site widens its callee
parameter (3 PASS).** `grow(out) = out.concat([1.5, 2.5])` with
`o = blank; grow(o)` and `blank = Array.new(0, 0)` failed because `blank` was
built concrete, so `grow`'s untyped parameter specialised to `Array(Int64)` and
its `concat` failed inside Crystal. The analyzer already carries the chain
(`ret_poly_array_pin` on `blank`, `poly_array_pin` on `o`, #4480).
`Array.new(size, default)` in a method with `ret_poly_array_pin` now emits the
boxed carrier, guarded to a SCALAR default (the first cut also boxed
`Array.new(2, [])` and regressed two baselined PASSes; the guard restores
them). A new pre-scan `cr_scan_poly_array_params` marks a user-method parameter
when EVERY visible call site hands it a boxed carrier; the parameter is emitted
`Array(SpValue)` and `cr_recv_pin_kind` reports it boxed, so `concat`/pushes box.
Manifest delta is 6 programs: `test_typed_array_into_mutated_poly_param`
BUILDFAIL→**PASS**, `test_typed_array_kept_by_ivar_into_boxed_param_store` and
`..._mutated_param` REFUSED→**PASS**,
`test_poly_splice_float_array_keeps_integer` BUILDFAIL→**REFUSED**, and two
PASSes hold. No baselined PASS changed status; no new DIFF. Recorded in
`experiments/2026-11-01-boxed-array-param.md`. Next item: the remaining
concat-element widening programs (3), then the 3+3+2 poly-hash store clusters.

Status (iteration 408, 2026-10-31): **a literal handed to a widening parameter
is built boxed (1 PASS).** `def add(list, x); list << x; end` with
`nums = [1, 2]; add nums, "three"` stores through the poly parameter
(`sp_store_any`) but built the caller's literal as `Array(Int64)`, so the
runtime store had no `Array(Int64), String` instantiation. The analyzer already
sets `LocalVar.poly_array_pin` when a local's value reaches a parameter an
element write widened (#4480) and the C backend honours it;
`cr_literal_store_widens` now answers for that pin, so the non-empty literal
takes the existing boxed-carrier spelling (`Array(SpValue)` with `sp_box` per
element), and `cr_recv_pin_kind` reports the slot as a boxed array. Manifest
delta is 4 programs: `test_array_param_push_beside_user_shift`
BUILDFAIL→**PASS** (byte-identical to CRuby); three others keep their BUILDFAIL
status with changed emission. No baselined PASS changed status; no new DIFF.
A fresh survey of the old 363-program BUILDFAIL set at this HEAD: 16 now PASS,
347 BUILDFAIL; largest remaining cluster is the 4-program concat element-type
widening, then the 3+3+2 poly-hash stores. Recorded in
`experiments/2026-10-31-poly-array-pin-literal.md`. Next item: the concat
element-type widening cluster (4 programs), then the poly-hash store clusters.

Status (iteration 407, 2026-10-31): **a getter over a poly ivar answers a boxed
value (1 PASS).** `Holder.new.poly.n` where `@poly` is assigned `10` then a
`Box` (`@poly : SpValue`) emitted `.n` raw on the boxed value
(`undefined method 'n' for SpValue`), although the per-class `sp_box_send` arm
and the zero-argument `sp_send_any` seam already exist.
`cr_getter_answers_boxed_ivar` now answers for a zero-argument generated
`attr_reader` or hand-written single-ivar getter whose class declares the ivar
POLY (through the emitted parent chain), and `cr_recv_boxed` returns 1 for it.
Manifest delta is 3 programs: `test_bundle_classd_51` BUILDFAIL→**PASS**
(byte-identical to CRuby); `test_if_ivar_generated_writer` keeps its BUILDFAIL
status with changed emission; the baselined PASS `test_user_class_aset_dispatch`
stays PASS. No baselined PASS changed status; no new DIFF. Recorded in
`experiments/2026-10-31-getter-poly-ivar-boxed.md`. Next item: the one-class
hash unbox at the slot/container-read seam (the other two
`undefined method 'n' for SpValue` programs), then the concat element-widening
and poly-hash store clusters.

Status (iteration 406, 2026-10-31): **hoisted begin assignments and a live SpStr
scan loop (3 PASS).** Crystal types a local assigned inside `begin` as `T?` in
the same begin's `rescue`/`ensure`, which broke `saved = @out` +
`ensure; @out = saved` and `acc = []` read from a rescue. `cr_hoistable_assign`
now lifts a local assignment whose value cannot raise (literal, array/hash
literal, ivar/local/constant read) out of a protected begin body with 2+
statements, so the clauses see it non-nil without changing the begin's value.
The second program then exposed a real scan divergence: its block's `"#@o"`
upcases the subject in place (same byte length), and Ruby's scan continues on
the modified string, while iteration 400's SpStr helper scanned one snapshot.
The helper is now a live loop — snapshot, `Regex#match`, yield, check byte
length (Ruby's measured `"string modified"` rule), re-snapshot, resume at the
match end; a zero-length match advances one character. Manifest delta is 30
programs, all PASS after the change: both targets and
`test_ensure_runs_on_return` BUILDFAIL→**PASS**, the whole scan family keeps its
PASSes (including the length-change raises and the new equal-length case), and
five already-PASS begin/ensure programs keep theirs. No baselined PASS changed
status; no new DIFF. Recorded in
`experiments/2026-10-31-begin-hoist-live-scan.md`. Next item: the survey
clusters (4 `Pointer#copy_from`, 3 `undefined method 'n' for SpValue`, 3+3+2
hash stores); the boxed class test still needs a multi-argument boxed dispatch
surface.

Status (iteration 405, 2026-10-31): **an exception's mutable message keeps its
identity (1 PASS).** `ex = RuntimeError.new(t); s = ex.to_s` where `t` is an
SpStr: Ruby's `Exception#to_s` answers the same String object, so growing `t` in
the scan block must raise `"string modified"` (measured in CRuby). Crystal's
Exception takes a `String`, and a `.to_s` snapshot loses the alias. The emitter
takes the shape only when it can prove no escape: the write is a BUILTIN
exception construct with an SpStr argument and every read of the exception local
in the same scope is a zero-argument `to_s`/`message` receiver
(`cr_exception_local_msg_spstr`/`cr_exc_new_alias_arg`). The constructor emits
`Cls.new(arg.to_s)` and those reads emit the original SpStr expression. Manifest
delta is exactly 1 program: `test_scan_subject_exception_to_s`
BUILDFAIL→**PASS**, byte-identical to CRuby. No other emission moved; no new
DIFF. Recorded in `experiments/2026-10-31-exception-message-identity.md`. Next
item: the remaining exposures (`ivar_nil_guard_reads_slot_not_hold`,
`scan_param_subject_implicit_calls`) and the survey clusters (4
`Pointer#copy_from`, 3 `undefined method 'n' for SpValue`, 3+3+2 hash stores);
the boxed class test still needs a multi-argument boxed dispatch surface.

Status (iteration 404, 2026-10-31): **an SpStr-array parameter pins its
annotation and call site (2 PASS).** Both remaining `scan_param_subject_*`
programs push the scan's mutable match entry into an accumulator parameter while
the call passes `[]`. The parameter was wrongly marked `String | SpStr` by the
"String parameter whose own body mutates it" heuristic (it only checked the
pushed value). A new pre-scan (`cr_scan_spstr_array_params`, after
`cr_scan_scan_blocks`) resolves the receiver through the block scope to its
owner scope and records a parameter whose body pushes an SpStr;
`cr_emit_param_ann` spells it `Array(SpStr)`, a direct empty-literal argument of
such a parameter is emitted `Array(SpStr).new`, and the heuristic now requires
the parameter's own type to be String/STRBUF. The push arm suppresses the
boxed/`sp_store_any` paths for that parameter (the empty-array pin flow had also
put it in `poly_arrays` and boxed the element) — caught as a regression of two
iteration-400 PASSes and fixed. Manifest delta is 12 programs: both targets
BUILDFAIL→**PASS** (byte-identical to CRuby, including `"string modified"` in
`_grow_and_clear`); all other PASSes hold, `test_byref_param_name_group` keeps
its existing DIFF. No baselined PASS changed status; no new DIFF. Recorded in
`experiments/2026-10-31-spstr-array-param.md`. Next item:
`scan_subject_exception_to_s` (a mutable String exposed through `Exception#to_s`),
then the remaining exposures (`ivar_nil_guard_reads_slot_not_hold`,
`scan_param_subject_implicit_calls`) and the survey clusters (4
`Pointer#copy_from`, 3 `undefined method 'n' for SpValue`); the boxed class test
still needs a multi-argument boxed dispatch surface.

Status (iteration 403, 2026-10-31): **a getter returning an SpStr ivar joins the
mutator dispatch (1 PASS).** `attr_reader :s` over `@s = +"ab"` makes `b.s`
return `String | SpStr`, but `b.s << "z"` was emitted raw. An `attr_reader` has
no DefNode scope (it is emitted from the class's `readers[]` list), so the
predicate walks the receiver's emitted class chain and checks the reader list
and a hand-written single-ivar getter, then asks `cr_ivar_is_spstr` of the
owning class; the call now emits `sp_mut_shovel(b.s(), "z")`. Manifest delta is
2 programs: `test_scan_call_subject_mutated_in_block` BUILDFAIL→**PASS**
(byte-identical to CRuby) and `test_share_stub_raise_target_handle`, which
keeps its BUILDFAIL status. No baselined PASS changed status; no new DIFF.
Recorded in `experiments/2026-10-31-getter-spstr-mutator.md`. Next item: the two
`scan_param_subject_*` programs (an SpStr-array parameter pin: the callee
parameter is pushed an SpStr entry and the call site passes `[]`), then
`scan_subject_exception_to_s` (a mutable String exposed through
`Exception#to_s`), then the other accumulated exposures and the survey clusters
(4 `Pointer#copy_from`, 3 `undefined method 'n' for SpValue`).

Status (iteration 402, 2026-10-31): **an SpStr pushed into a boxed carrier is
boxed (1 PASS).** `acc = (n += 1; [])` emits `Array(SpValue)`, but
`acc << SpStr-match` took the String#<< path because the receiver's analyzer
type is poly, and `cr_local_binds_empty_array` did not see the parenthesized
empty literal. The helper now peeks through parentheses/statement tails; the
push arm takes `sp_store_any` for `local << spstr` when the local is bound to an
empty array literal, and a gated `sp_box(v : SpStr)` wrapper is emitted when
that store happened. Manifest delta is 18 programs:
`test_scan_paren_subject_kept_match` BUILDFAIL→**PASS**; the previously PASS
scan accumulators and the four `string_returned_arg_stored*`/
`string_array_chained_push` PASSes stay PASS; `test_mutable_str_into_str_array`
keeps its baselined DIFF. No baselined PASS changed status; no new DIFF.
Recorded in `experiments/2026-10-31-boxed-spstr-push.md`. Next item: the
remaining scan exposures — `scan_call_subject_mutated_in_block` (a getter whose
body returns an SpStr ivar must join the mutator dispatch), then
`scan_param_subject_append_variable`/`_grow_and_clear` (an SpStr-array
parameter pin), then `scan_subject_exception_to_s` (a mutable String exposed
through `Exception#to_s`), then the other accumulated exposures and the survey
clusters (4 `Pointer#copy_from`, 3 `undefined method 'n' for SpValue`).

Status (iteration 401, 2026-10-31): **instance-variable SpStr mutators dispatch
at run time (4 PASS).** `@s = +"abc"` already spells an ivar `String | SpStr`,
but the mutator arm only consulted the local SpStr sets, so `@s.concat("z")`
emitted a raw call String does not answer. `cr_read_may_spstr` now also answers
for an ivar read whose class marked it in `spstr_ivars`, routing
`<<`/`concat`/`[]=`/bang mutators through the existing `sp_mut_*` dispatch.
Manifest delta is 7 programs: `test_scan_ivar_subject_mutated_in_block`
BUILDFAIL→**PASS**, `test_issue_3227_cross_method`,
`test_scan_ivar_subject_method_in_block` and `test_share_strings_rule_locals`
REFUSED→**PASS**, two REFUSED→BUILDFAIL exposures, one unchanged-BUILDFAIL
emission change. The first cut exposed `test_ptr_array_push_poly_local` as a new
DIFF at `Text === t` on a boxed array element; that shape is now refused by name
(`cr_local_binds_boxed_elem`), so no new DIFF lands. No baselined PASS changed
status. Recorded in `experiments/2026-10-31-ivar-spstr-mutator.md`. Next item:
the boxed class test (`sp_boxed_is?` + element-boxed-local tracking) to make
`test_ptr_array_push_poly_local` PASS; then the accumulated exposures
(`scan_call_subject_mutated_in_block`, `scan_param_subject_*`,
`scan_subject_exception_to_s`, `ivar_nil_guard_reads_slot_not_hold`,
`scan_param_subject_implicit_calls`), then the remaining survey clusters (4
`Pointer#copy_from`, 3 `undefined method 'n' for SpValue`, 3+3+2 hash stores).

Status (iteration 400, 2026-10-31): **String#scan on the mutable-String
representation lands (15 PASS).** The survey's two largest BUILDFAIL clusters —
`sp_scan_ruby` receiving an `SpStr` (8) and `undefined method 'scan'` on an
`Int64 | SpStr` receiver (5) — are one seam. The scan arm now also fires for a
maybe-SpStr local, and with a block and a no-capture literal pattern emits
`sp_scan_ruby_nocap`, which yields mutable `SpStr` match entries (Ruby's match
Strings are mutable); a pre-emission scan marks the block parameter as an SpStr
local so an accumulator the block pushes it into pins `Array(SpStr)`.
Ruby's "string modified" rule was measured to be byte-length based (equal-length
replacement and mutate-and-restore do not raise), so the SpStr arm scans a
snapshot and raises after a yield when `s.bytesize` changed. `cr_regex_ncaps`
counts a literal pattern's groups and only a proven zero takes the narrowing.
Manifest delta is 21 programs: 13 scan-subject tests BUILDFAIL→**PASS**,
`test_issue_2912` BUILDFAIL→**PASS**, `test_string_scan_block_kept_mutation`
REFUSED→**PASS**, and six REFUSED→BUILDFAIL exposures (the receiver now
translates; each stops on a distinct downstream shape). No baselined PASS
changed status; no new DIFF. Recorded in
`experiments/2026-10-31-scan-spstr.md`. Next item: the six scan exposures (each
a singleton: a `SpStr | String` user-parameter append, a boxed `SpStr` push,
`RuntimeError.new(SpStr)`), then the remaining survey clusters (4
`Pointer#copy_from`, 3 `undefined method 'n' for SpValue`, 3+3+2 hash stores).

Status (fifth upstream sync, 2026-10-31): **`upstream/master` `00abb4825` merged
(3,077 commits from `78f436e06`) and the one-string fallout adapted.** Conflicts
were only `Makefile`, `docs/README.md` and `src/main.c` (union resolution;
`src/share_check.c` dropped per upstream). The new analyzer's one-string model
removed the per-node String promotions the Crystal emitter used, and its
method-version/main-singleton tables changed call spelling. Sixteen PASS
regressions (9→REFUSED, 5→BUILDFAIL, 2→DIFF) were fixed in the emitter/runtime:
mutable-String element-read tracking (incl. `String.new`, `prepend`,
`Array#sample`), String/STRBUF element-kind equivalence for array widening,
no double unbox in `map!`/`collect!`, poly-literal `concat` widening, boxed
carrier for an empty array passed to an `Array(SpValue)` parameter,
`sp_str_plus` for `+=` on a handle slot, `sp_unbox_as?` for a nil hole a block
tests, `Scope.main_n` (`k__main<n>`) spelling at def and call sites, and a
poly-value slot for a global Hash storing a mutable String. Full run
`20261031-174500`: PASS 1,314 / DIFF 105 / EXITDIFF 2 / BUILDFAIL 363 /
BUILDTIMEOUT 0 / REFUSED 7,375 over 9,159 programs; corpus gate **0
regressions** against the pre-merge 1,265 baseline (1,268 expected at the old
HEAD; +39 PASS among 1,220 new upstream programs). Inventory 105/105 (40 rows
added, one stale removed); difference ledger agree=107 refuse=19 diverge=2.
Recorded in `experiments/2026-10-31-upstream-sync-five.md` and
`docs/internals/crystal-backend.md`. Next item (updated at iteration 438): the
parked poly-hash model for union hash stores, then the remaining concat
element-type programs, the stored-filter/with_index enumerator and the
`Range#sort_by` enumerator. The boxed class test (`test_ptr_array_push_poly_local`)
needs
`sp_boxed_is?` AND a multi-argument boxed dispatch surface, because changing the
`is_a?` condition breaks Crystal's narrowing of the following call — measured,
parked for the dispatch rung.
The 14 fixable DIFF rows are the other frontier.

**Corpus history:** runs `20261029-034353`/`060440` were rejected as load artifacts (21/24 `BUILDTIMEOUT` under a 77 GiB host process; every regressed program passes on a quiet re-run). `20261029-064815` adopted 1,099 PASS, `20261029-083528` 1,113, `20261029-094407` 1,114, and `20261029-104723` 1,114 with BUILDFAIL down to 323, `20261029-120806` 1,119, `20261029-125834` 1,121, and `20261029-185031` 1,144 at HEAD. The corpus driver and the gate cap jobs by `MemAvailable` (5 here).
Status (iteration 399): **the three-piece nested-class boxing rung lands (1
BUILDFAIL→PASS).** All three pieces land together: the TOP-LEVEL `sp_box`
overload post-pass for nested classes (named `N::Doc` through
`cr_emitted_class_name`, with a constant-segment validity check that skips
`_Foo__Mutex`), `cr_node_is_spvalue` on the `.class` boxed arm, and the
`returns_boxed` lookup walking the emitted parent chain (with the endless-def
tail read through `cr_tail_stmt`). Manifest delta 57 programs; the targeted run
gives `test_subclass_ctor_local_beside_path_new` BUILDFAIL→**PASS**
(byte-identical to CRuby) with no PASS regression and no new DIFF; the two
remaining 396 exposures stay BUILDFAIL. Recorded in
`experiments/2026-10-31-nested-boxing-landed.md`. Next full run should read
**PASS 1,268**, BUILDFAIL 287, REFUSED 6,315.
Status (iteration 398): **nested-class boxing plus boxed `.class` still needs a
third piece (reverted, no source change).** Implementing iteration 397's two
pieces together (the top-level nested `sp_box` overload post-pass with the
constant-segment validity check, and `cr_node_is_spvalue` on the `.class` boxed
arm) makes the program build and the non-local spelling
`N::Doc.new.frag.d.class` emit `sp_class_of_boxed`, but the local-receiver
`f.d.class` still renders `sp_class_of_exc(f.d())` as `SpValue`.
`cr_scan_returns_boxed` missed the endless def (`def d = @d`; routed through
`cr_tail_stmt` it marks `N::Frag#d`), yet `cr_callee_scope` for `f.d` with
`f : MyFrag` does not resolve to that key. Three pieces are needed — the third is
inherited-getter callee-scope resolution for `returns_boxed`. Reverted; recorded
in `experiments/2026-10-31-nested-boxing-three-pieces.md`. Counts hold (PASS
1,267, DIFF 66, BUILDFAIL 288, REFUSED 6,315).
Status (iteration 397): **nested-class `sp_box` overloads probed and reverted (no
source change).** `@d = sp_box(d)` with `d : N::Doc` needs a boxing overload for
a namespaced class; a namespaced class is emitted inside its module, where a body
`def` is a module instance method, so the overload must be emitted at the top
level (a post-pass after Pass 1, named `N::Doc` through `cr_emitted_class_name`).
With that the program BUILDS but answers `SpValue` for `f.d.class` where CRuby
answers `MyDoc` — a boxed GETTER-returned receiver needs the `sp_class_of_boxed`
unbox, a second piece. A validity check also had to skip stdlib-collision-mangled
names (`_Foo__Mutex` is not a constant), which otherwise regressed a PASS. Net
over HEAD the only movement is the target BUILDFAIL→DIFF, a new silent
divergence, so the change is reverted; it lands with the boxed-`.class` piece.
Recorded in `experiments/2026-10-31-nested-class-boxing.md`. Counts hold (PASS
1,267, DIFF 66, BUILDFAIL 288, REFUSED 6,315).
Status (iteration 396): **a namespaced superclass is carried into the header (2
PASS).** `class Fair < Jobs::Queue` emitted a bare `class Fair` (no parent) and
synthesized its own `initialize`, so `f.push` did not build; the nesting guard
declined the parent because the header used the bare name, but the header spells
the parent through its emitted name, and a cross-nesting parent is nameable as
`Jobs::Jobs__Queue` (the class is emitted inside `module Jobs` under its
flattened name). Spelling the parent through `cr_emitted_class_name` fixes it.
Manifest delta 12 programs; targeted:
`test_subclass_namespaced_builtin_name` BUILDFAIL→**PASS**,
`test_super_qualified_superclass` REFUSED→**PASS**, three REFUSED→BUILDFAIL (their
refusal had hidden a downstream gap), no PASS regression, no new DIFF. Recorded
in `experiments/2026-10-31-namespaced-superclass.md`. Next full run should read
**PASS 1,267**, BUILDFAIL 288, REFUSED 6,315.
Status (iteration 395): **run `20261031-131033` adopted (1,265 PASS, 0
regressions).** The driver's full run at HEAD `5cbc0b0e2` reports PASS 1,265 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 286 / BUILDTIMEOUT 0 / REFUSED 6,320 over 7,939
programs, with the corpus gate 0 regressions against the 1,264 baseline. Its two
transitions are exactly iterations 391 and 392
(`test_io_pwrite_binary_seek_errno` BUILDFAIL→PASS,
`test_string_split_element_read_mutation` BUILDFAIL→REFUSED); iterations 393–394
changed no status. DIFF holds at 66 with every row classified, so the inventory
is unchanged; the baseline is re-baselined (7,939 rows, two changed rows) and
every gate is green.
Status (iteration 394): **the `self.select` rewrite cannot be placed yet
(reverted, no source change).** The arm at the top of `cr_emit_call_special`
does not fire either, and a debug print at the top of `cr_emit_call` shows ZERO
calls for that node: the `select()` inside `p([…])` is emitted by the
`p`/argument path's own element emitter (the one that renders `self.to_s()` for
the sibling), which bypasses both call emitters. The next attempt must find that
path or refuse the bare `select` at its source. Reverted; recorded in
`experiments/2026-10-31-select-keyword-unreachable.md`. Counts hold (PASS 1,265,
DIFF 66, BUILDFAIL 286, REFUSED 6,320).
Status (iteration 393): **the `select` keyword parse error probed (reverted, no
source change).** `test/inherited_cmethod_self_call_override.rb` emits
`p([self.to_s(), select(), pick()])` and Crystal's `select` is the channel
keyword, so the program is a BUILDFAIL whose error is a syntax error. An arm in
`cr_emit_call` for a bare `select()` inside a method does not fire: the call sits
inside an ARRAY LITERAL argument, and that path reaches `cr_emit_call_special`
directly (a debug print shows the arm never runs), so the `self.` rewrite must
live at the expression emission site. With the parse fixed the program reaches
`AddTest.select()`, refused by name since iteration 346, so the gain is
BUILDFAIL→REFUSED. Reverted; recorded in
`experiments/2026-10-31-select-keyword-path.md`. Counts hold (PASS 1,265,
DIFF 66, BUILDFAIL 286, REFUSED 6,320).
Status (iteration 392): **a String bang mutator on an untracked array element is
refused (1 BUILDFAIL→REFUSED).** `a = "x,y".split(","); a[0].upcase!` mutates the
element in place in Ruby, while the emitted element is an immutable String (the
test says "Refused"). Iteration 367's broad refusal regressed seven PASSes
because it could not see the mutable-String tracking; this one fires only for an
index read of a LOCAL array that is not registered SpStr-holding, with a String
or poly element kind. Manifest delta is exactly
`test_string_split_element_read_mutation` BUILDFAIL→**REFUSED**; the SpStr-array
programs keep their PASSes. No PASS change, no regression, no new DIFF. Gate
green. Recorded in `experiments/2026-10-31-array-element-bang-refusal.md`. Next
full run should read **PASS 1,265**, BUILDFAIL 286, REFUSED 6,320.
Status (iteration 391): **IO#pwrite and IO#seek answer Ruby's values (1
BUILDFAIL→PASS).** Ruby's `pwrite` writes at an offset without moving the stream
and answers the byte count; `seek` answers 0 and raises `Errno::EINVAL` for a
refused offset. Crystal has no pwrite, its `write` answers nil, and its `seek`
answers the stream and raises `IO::Error`. `sp_io_pwrite` saves/restores `pos`
and writes the String's bytes; `sp_io_seek` answers 0 and raises a program-local
`SpEINVAL` that the class shim maps to `Errno::EINVAL` — the shim line is
emitted only when the seek helper is emitted, so the other `e.class` programs
keep a byte-identical prelude. Manifest delta is two programs: the target
BUILDFAIL→**PASS** (byte-identical to CRuby on all 36 values) and
`test_file_seek_tell_rewind`, unchanged PASS. No regression, no new DIFF. Gate
green. Recorded in `experiments/2026-10-31-io-pwrite-seek.md`. Next full run
should read **PASS 1,265**, BUILDFAIL 287, REFUSED 6,319.
Status (iteration 390): **run `20261031-121604` adopted (1,264 PASS, 0
regressions).** The driver's full run at HEAD `577052bb8` reports PASS 1,264 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 288 / BUILDTIMEOUT 0 / REFUSED 6,319 over 7,939
programs, with the corpus gate 0 regressions against the 1,262 baseline. Its two
transitions are exactly iterations 386 and 389 (`test_file_pid_closed` and
`test_issue_2968` BUILDFAIL→PASS); iterations 387–388 changed no status. DIFF
holds at 66 with every row classified, so the inventory is unchanged; the
baseline is re-baselined (7,939 rows, two changed rows) and every gate is green.
Status (iteration 389): **`Dir#pos = 0` rewinds and answers 0 (1
BUILDFAIL→PASS).** Ruby's `Dir#pos = 0` rewinds and answers 0, raising
`IOError "closed directory"` on a closed Dir; Crystal's Dir has `rewind` but no
pos/pos=/tell and no `closed?`, so `sp_dir_pos_set(d, 0)` rewinds, answers
`0_i64` and maps a rewind failure to the Ruby-named `IOError` subclass. Only the
literal `0` takes the arm (other positions are opaque in Ruby). Manifest delta is
exactly `test_issue_2968` BUILDFAIL→**PASS**, byte-identical to CRuby. No
regression, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-dir-pos-set.md`. Next full run should read **PASS
1,264**, BUILDFAIL 288, REFUSED 6,319.
Status (iteration 388): **IO#putc on a container-held stream probed and reverted
(no source change).** `box[0].putc 51` needs an `sp_io_putc` mapping, but the
receiver predicate never fires: the analyzer resolves `box = [$stdout,
$stderr]` to a poly array, so the element read is `poly` and neither the
fresh-literal follow nor an element-type check matched (a debug print showed the
arm reached with `kind=poly`). The seam is the poly container element's EMITTED
type (the same emitted-union tracking gap BLOCKERS records for `sub`/`split`);
`print`/`puts` work only because Crystal's IO has them natively. Reverted; no
regression. Recorded in `experiments/2026-10-31-io-putc-poly.md`. Counts hold
(PASS 1,263, DIFF 66, BUILDFAIL 289, REFUSED 6,319).
Status (iteration 387): **`$!.class` renders through the class shim (neutral,
correctness).** A `.class` read on `$!` emitted the raw Crystal class name
(`SpErr.last…class()`), while an exception local's `.class` routes through
`sp_class_of_exc`; Crystal spells `DivisionByZeroError`, `IO::Error`,
`File::NotFoundError` differently from Ruby. The `.class` arm's render flag now
also fires for the `$!` global read (probe: `1/0` prints `ZeroDivisionError` for
both `e.class` and `$!.class`, matching CRuby). Manifest delta 40 programs; a
targeted run shows no status change (29 PASS held, 1 DIFF and 10 BUILDFAIL
unchanged). No regression, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-last-error-class.md`. Counts hold (PASS 1,263, DIFF 66,
BUILDFAIL 289, REFUSED 6,319).
Status (iteration 386): **IO#pid answers Ruby's nil after its closed-stream check
(1 BUILDFAIL→PASS).** Ruby's `IO#pid` answers nil for a regular file and raises
`IOError "closed stream"` on a closed one; Crystal has no `pid` and the model
carries no child pids, so a conditional helper raises when `io.closed?` and
otherwise answers nil. `$!.class` prints the RAW Crystal class name, so a
program-local `class IOError < IO::Error` rides with the helper (it prints
`IOError` and still catches as `IO::Error`); routing `$!.class` through
`sp_class_of` is recorded as the later seam. Manifest delta is exactly
`test_file_pid_closed` BUILDFAIL→**PASS**, byte-identical to CRuby. No
regression, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-io-pid.md`. Next full run should read **PASS 1,263**,
BUILDFAIL 289, REFUSED 6,319.
Status (iteration 385): **run `20261031-100955` adopted (1,262 PASS, 0
regressions).** The driver's full run at HEAD `29cb3ad8d` reports PASS 1,262 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 290 / BUILDTIMEOUT 0 / REFUSED 6,319 over 7,939
programs, with the corpus gate 0 regressions against the 1,262 baseline. Its
only transition is iteration 384
(`test_yield_receiver_builtin_succ_symbol` BUILDFAIL→REFUSED); iterations
381–383 changed no status. DIFF holds at 66 with every row classified, so the
inventory is unchanged; the baseline is re-baselined (7,939 rows, one changed
row) and every gate is green.
Status (iteration 384): **`succ` on a yield whose blocks answer a Symbol is
refused (1 BUILDFAIL→REFUSED).** `def succ_of = yield.succ` with a `{ :a }`
block builds a `Symbol#succ` specialization in Crystal, which cannot mint
symbols; the existing refusal only fired for a `TY_SYMBOL` receiver. A new
`cr_yield_answers_symbol` scan finds a Symbol-answering block at any call site
and the `succ` arm refuses by name (an Integer/String-only `yield.succ` keeps its
emission). Manifest delta is exactly `test_yield_receiver_builtin_succ_symbol`
BUILDFAIL→**REFUSED**. No PASS change, no regression, no new DIFF. Gate green.
Recorded in `experiments/2026-10-31-yield-succ-symbol.md`. Next full run should
read **PASS 1,262**, BUILDFAIL 290, REFUSED 6,319.
Status (iteration 383): **the tail `[]?` rule regresses four PASSes (reverted).**
A method whose tail is an array index read was made to emit `[]?` so the
nilable-case subject would carry Ruby's out-of-range nil. Manifest delta 18
programs; the targeted run gives four PASS regressions
(`test_array_index_range_variable`, `test_issue_2887`,
`test_poly_int_bitops_auto_unify`, `test_range_index_unbounded_receiver`) — those
answers are consumed concretely, so the nil must be consumed at the CALLER (the
parked nil-flow-through-returns rung). Reverted; no source change. Both measured
rules for `test_case_nilable_int_subject` fail alone (382's case lowering creates
a new DIFF, 383's tail rule regresses four PASSes), so it waits for the nil-flow
model. Recorded in `experiments/2026-10-31-tail-index-nilable.md`. Counts hold
(PASS 1,262, DIFF 66, BUILDFAIL 291, REFUSED 6,318).
Status (iteration 382): **the nilable-subject case lowering builds but still
diverges (reverted).** A `case` over a nilable subject with Range labels emits
`when (..1_i64)` on `Int64?`, which Crystal's `Range#===` cannot take. The guard
lowering (`if v.nil? … else case v.not_nil! … end end`) was written and
measured: the inner `else` (the non-nil case's) must always be emitted, and with
that fixed the program builds and matches every line except the last two, where
`fetch` emits `@code[i]` and the loop reads past the array (Crystal IndexError,
Ruby nil — the index-read `[]?` rule). Alone it turns BUILDFAIL into a NEW DIFF,
so it is reverted; it lands with the index-read piece or not at all. No PASS
change, no regression. Recorded in
`experiments/2026-10-31-nilable-case-lowering.md`. Counts hold (PASS 1,262,
DIFF 66, BUILDFAIL 291, REFUSED 6,318).
Status (iteration 381): **a one-sided Range keeps Crystal's spelling (neutral,
correctness).** A beginless range's missing bound was written as a literal `nil`
(`nil..1_i64`), giving the Range a nilable begin that Crystal's own
`Range#includes?` asserts on. The RangeNode arm now omits a missing bound
(`..1_i64`, `9_i64..`). 37 programs change and a targeted run over exactly those
shows no status change (30 PASS, 2 DIFF, 5 BUILDFAIL unchanged) — a correctness
fix, not a gain. The program that exposed it still fails one layer deeper: a
`case` over a NILABLE subject with a Range label emits `when (..1_i64)` on
`Int64?`, which `Range#===` cannot take; the nil-guard lowering is the recorded
follow-up. No regression, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-one-sided-range-spelling.md`. Counts hold (PASS 1,262,
DIFF 66, BUILDFAIL 291, REFUSED 6,318).
Status (iteration 380): **run `20261031-090731` adopted (1,262 PASS, 0
regressions).** The driver's full run at HEAD `666354fa3` reports PASS 1,262 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 291 / BUILDTIMEOUT 0 / REFUSED 6,318 over 7,939
programs, with the corpus gate 0 regressions against the 1,260 baseline. Its
three transitions are exactly iterations 375, 378 and 379:
`test_hash_min_max_find` REFUSED→PASS, `test_io_nul_bytes` BUILDFAIL→PASS and
`test_string_range_include_walk` BUILDFAIL→REFUSED. DIFF holds at 66 with every
row classified, so the inventory is unchanged; the baseline is re-baselined
(7,939 rows, three changed rows) and every gate is green.
Status (iteration 379): **a local bound from IO#read asserts at a nil-unsafe use
(1 BUILDFAIL→PASS).** `data = r.read(100)` is Crystal's `String?` while Ruby
answers a String (nil only at EOF), so `data.length` did not build. Ruby raises
NoMethodError at exactly that use when the read hit EOF, so the read asserts
(the `pop`/`shift` rule); the declaration wedge registers the local only when a
later read is not nil-safe, so a nil-safe program keeps the plain binding.
Manifest delta is two programs: `test_io_nul_bytes` BUILDFAIL→**PASS**
(byte-identical to CRuby) and `test_string_embedded_nul_core`, unchanged PASS. A
relaxation of the iteration-378 pair-find arm was probed and reverted (no gain).
No regression, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-io-read-nilable-use.md`. Next full run should read **PASS
1,262**, BUILDFAIL 291, REFUSED 6,318.
Status (iteration 378): **Hash#min_by/#max_by over a provably non-empty hash (1
REFUSED→PASS).** Iteration 377's measurement showed the pair materialization is
right but the `.try` answer is nilable; the arm is now taken only when the
receiver provably never answers nil — a non-empty hash literal, or a parameter
whose every call site (resolved to the same scope) passes one
(`cr_all_calls_nonempty_hash`). `min_by`/`max_by` use the non-`?` form plus
`.not_nil!`; `find`/`detect` keep `.try` because "nothing matched" is a real
nil. Manifest delta is `test_hash_min_max_find` REFUSED→**PASS**, byte-identical
to CRuby on all ten lines. The other two family programs stay REFUSED. No
regression, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-hash-pair-find-nonempty.md`. Next full run should read
**PASS 1,261**, BUILDFAIL 292, REFUSED 6,318.
Status (iteration 377): **no source change; the Hash pair-find arm measured and
reverted.** Routing the analyzer's synthesized `__enum_min_by__N` /
`__enum_max_by__N` / `__enum_find__N` helper to
`(h).to_a.min_by(?) { |k, v| … }.try { |kv| [kv[0], kv[1]] }` (the iteration-373
pair materialization) fired for three previously REFUSED programs and made all
three worse (REFUSED→BUILDFAIL): inside the method the argument is the parameter
`h`, so the `.try` answer stays nilable and the callers' `pair[0]` and
comparison uses cannot compile. `.not_nil!` on a non-empty hash literal is sound
but never fires (the literal is at the call site). Reverted; the three stay
REFUSED. The requirement — a whole-program "every call site passes a non-empty
hash" fact — is recorded in `experiments/2026-10-31-hash-pair-find-probe.md`.
Counts hold (PASS 1,260, DIFF 66, BUILDFAIL 292 at HEAD, REFUSED 6,319 at HEAD).
Status (iteration 376): **run `20261031-075347` adopted (1,260 PASS, 0
regressions).** The driver's full run at HEAD `784067377` reports PASS 1,260 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 293 / BUILDTIMEOUT 0 / REFUSED 6,318 over 7,939
programs, with the corpus gate 0 regressions against the 1,253 baseline. Its
nine transitions are iterations 371–374: six PASS gains (the literal-index
narrowing's three, the Hash pair programs' three) and two BUILDFAIL→REFUSED
(`test_struct_values_at_float_offset`, `test_poly_hash_key_p_kinds`). Iteration
375's String-range `member?` refusal landed after the run, so the baseline still
records that program as BUILDFAIL; the next run should read PASS 1,260 /
BUILDFAIL 292 / REFUSED 6,319. DIFF holds at 66 with every row classified, so the
inventory is unchanged; the baseline is re-baselined (7,939 rows, nine changed
rows) and every gate is green.
Status (iteration 375): **String-range `member?` refused; the `upto` walk is not
reproducible (1 BUILDFAIL→REFUSED).** Ruby's `Range#include?`/`#member?` on a
STRING range walks the `String#upto` chain, whose stepping disagrees with
`String#succ` (`("A".."c").each` steps `Z` to `[`, `"Z".succ` is `"AA"`); three
measured rules each fail a case, and the exact behaviour is inside
`rb_str_upto_each`. A refusal covering both `include?` and `member?` was
measured and narrowed — it also refused `test_range_string_cover`, a baselined
PASS — so only `member?` (no Crystal spelling at all) is refused. Manifest delta
is exactly `test_string_range_include_walk` BUILDFAIL→**REFUSED**. No PASS
change, no regression, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-string-range-walk.md`; the walk itself is a BLOCKERS
candidate. Next full run should read **PASS 1,260**, BUILDFAIL 292, REFUSED
6,319.
Status (iteration 374): **`member?` is the include?/key? alias (1 PASS, 1
refusal).** Ruby's Array#member? is exactly include?, Hash#member? exactly
key?; the rename table handled `include?` but not the alias. `member?` now
translates for a concrete container receiver (`Hash`→`has_key?`,
`Array`→`includes?`), and a poly receiver is refused by name (a union may hold a
Hash or an Array — no single name resolves both). `Range#member?` is
deliberately not covered: on a String range it is the `String#upto` walk, not
`cover?`, so the Crystal spelling would silently diverge. Manifest delta is
`test_array_member_empty_var` BUILDFAIL→**PASS** and
`test_poly_hash_key_p_kinds` BUILDFAIL→**REFUSED**. No regression, no new DIFF.
Gate green. Recorded in `experiments/2026-10-31-member-alias.md`. Next full run
should read **PASS 1,260**, BUILDFAIL 293, REFUSED 6,318.
Status (iteration 373): **Hash#sort/#min/#max/#sort_by materialize their pairs
(3 PASS).** Ruby answers the hash's PAIRS as two-element Arrays; Crystal's Hash
has none of these methods and enumerates Tuples (`{k, v}`). The pairs are
materialized through `.to_a.map { |kv| [kv[0], kv[1]] }` (then `.sort`, or
`.min?`/`.max?` so an empty hash answers Ruby's nil); `sort_by` runs on the
Tuple array (a two-parameter block auto-splats a Tuple) and maps afterwards. The
receiver's analyzer type is often poly (`[{20 => 2, 3 => 1}].first` is
`poly_array`), so the arm also follows a LOCAL bound to a constant-index read of
an array literal — the fresh-literal fact of iterations 364/371. Manifest delta
is three programs, all gains: `test_hash_int_int_nested` and
`test_hash_sort_by` REFUSED→**PASS**, `test_issue_2935` BUILDFAIL→**PASS**. No
regression, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-hash-pairs-sort.md`. Next full run should read **PASS
1,259**, BUILDFAIL 295, REFUSED 6,317.
Status (iteration 372): **Struct#values_at is refused by name (1
BUILDFAIL→REFUSED).** `s.values_at(0.5)` needs Ruby's member-index surface —
Float offsets truncated toward zero, Range expansion, exact
IndexError/TypeError text — which the synthesized struct class does not model
and Crystal's argument model cannot even take (a Float index). The call is named
instead of shipped as a build error. A first, broader attempt (String bang
mutators on untracked receivers) was measured and **reverted**: it changed 11
programs, 7 of them baselined PASSes whose receivers ARE emitted as SpStr (the
predicate could not see the tracking). Manifest delta is exactly
`test_struct_values_at_float_offset`, BUILDFAIL→**REFUSED**. No PASS change, no
regression, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-struct-values-at-refusal.md`. Next full run should read
**PASS 1,256**, BUILDFAIL 296, REFUSED 6,319.
Status (iteration 371): **a mixed array literal's constant-index read is
narrowed (3 BUILDFAIL→PASS).** Iteration 364's fresh-literal rule now also
accepts an `ArrayNode` receiver: `[s, 0][0]` creates the array and reads it
immediately, so a constant index (negative counted from the end, proven in
range) has exactly the literal's element kind and the read takes `.as(T)`.
Manifest delta is 19 programs, all mixed-literal constant-index reads; a
targeted run over exactly those gives three BUILDFAIL→**PASS**
(`test_each_codepoint_with_index_boxed`, `test_string_index_negative_start`,
`test_string_rpartition_empty_separator`) and holds every other status. No
regression, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-literal-index-narrow.md`. Next full run should read
**PASS 1,256**, BUILDFAIL 297, REFUSED 6,318.
Status (iteration 370): **run `20261031-063957` adopted (1,253 PASS, 0
regressions).** The driver's full run at HEAD `08390abbf` reports PASS 1,253 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 300 / BUILDTIMEOUT 0 / REFUSED 6,318 over 7,939
programs, with the corpus gate 0 regressions against the 1,251 baseline. Its six
transitions are exactly iterations 366–369: two BUILDFAIL→PASS (the constant
hash block-store pin, the `map!` widening) and four BUILDFAIL→REFUSED (the two
refusal rungs). DIFF holds at 66 with every row classified, so the inventory is
unchanged; the baseline is re-baselined (7,939 rows, six changed rows) and every
gate is green.
Status (iteration 369): **`map!` with a foreign block answer widens the receiver
(1 BUILDFAIL→PASS).** `a = [1, 2]; a.map! { |x| x.to_s }` stores Strings into
`Array(Int64)`. The pinned-carrier arm (`sp_map_bang_boxed`) already boxed each
answer, so `map!`/`collect!` joined the iteration-361 declaration scan; the
block then reads the widened element, which broke
`c.map! { |s| s.length }`, so the original element kind comes from the literal
(`cr_literal_local_elem` — the analyzer's type is the post-mutation one) and the
typed folds `sp_map_bang_boxed_i/_s/_f` unbox the element before yielding and
box the answer, emitted only when used. Manifest delta is two programs:
`test_map_bang_widens_element_type` BUILDFAIL→**PASS** (byte-identical to CRuby
on all seven lines) and `test_map_bang_empty_receiver`, unchanged PASS. No
regressions, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-map-bang-widen.md`. Next full run should read **PASS
1,253**, BUILDFAIL 300, REFUSED 6,318.
Status (iteration 368): **a call on a polymorphic parameter is refused by name
(2 BUILDFAIL→REFUSED).** `a.transpose` on a parameter used with `[1]`, `nil`
and `[]` emitted `sp_send_any(a, "transpose")` because a poly local is treated
as a boxed SpValue — but a parameter is emitted unannotated and Crystal
specializes it per call site, so the receiver is `Array(Int64)`. Dropping the
arm only moves the error (`Array(Int64)#transpose` needs `Array(Array(T))`), and
Ruby answers three different things (TypeError, NoMethodError, `[]`) that one
body cannot give; the runtime seam has no container arm (parked boxed-dispatch
rung). The call is refused by name, keeping the `SpValue` path for a genuinely
boxed local. Manifest delta is `test_array_transpose_nil` and
`test_dup_untyped_index_write_shape`, both BUILDFAIL→**REFUSED**. No PASS
change, no regression, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-poly-param-send-refusal.md`. Next full run should read
**PASS 1,252**, BUILDFAIL 301, REFUSED 6,318.
Status (iteration 367): **a String-mutating parameter called with an object is
refused by name (2 BUILDFAIL→REFUSED).** `def tidy(str); str = str.to_s;
str << "!"; end` called with a user object and with an SpStr emitted
`def tidy(str : String | SpStr)` and the object call site did not build.
Dropping the mark makes the signature generic but the body then fails
(`str = str.to_s` reassigns the local, Crystal types it `T | String`, so
`str << "!"` is `undefined method '<<' for String`), and wrapping the body's
`to_s` in `SpStr.wrap` does not help because the local stays a union with `T`.
The shape needs per-call-site specialization plus the mutable-String treatment,
which the representation does not carry, so the call site is named instead.
Manifest delta is exactly `test_string_boxed_reader_copied_too_late` and
`test_string_boxed_reader_copy_reopened_dup`, both BUILDFAIL→**REFUSED**. No
PASS change, no regression, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-spstr-param-object-call.md`. Next full run should read
**PASS 1,252**, BUILDFAIL 303, REFUSED 6,316.
Status (iteration 366): **a constant hash filled inside a block pins K/V from
its first store (1 BUILDFAIL→PASS).** `TBL = {}` filled by
`each_char.with_index { |ch, i| TBL[ch] = i }` emitted the boxed carrier, so
reads answered `SpValue` and `acc * base + TBL[ch]` did not build — the analyzer
types a constant's empty-hash literal only from stores in the SAME scope. The
constant-write arm pins K/V from the first `C[k] = v` store found anywhere and
spells `TBL = Hash(String, Int64).new` (Crystal constants take no annotation),
and `cr_bare_empty_value` follows the same pin so reads/stores stop boxing the
key. Manifest delta is one program: `test_issue_2879` BUILDFAIL→**PASS**,
byte-identical to CRuby on all 24 lines. No regressions, no new DIFF. Gate
green. Recorded in `experiments/2026-10-31-const-hash-block-store.md`. Next full
run should read **PASS 1,252**, BUILDFAIL 305, REFUSED 6,314.
Status (iteration 365): **run `20261031-052522` adopted (1,251 PASS, 0
regressions).** The driver's full run at HEAD `02d18cd20` reports PASS 1,251 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 306 / BUILDTIMEOUT 0 / REFUSED 6,314 over 7,939
programs, with the corpus gate 0 regressions against the 1,244 baseline. Its
seven transitions are exactly iterations 361–364, all BUILDFAIL→PASS (the four
foreign-store literal widenings, the index-store widening, the boxed
multi-argument `concat`, and the fresh mixed-literal tuple read). DIFF holds at
66 with every row classified, so the inventory is unchanged; the baseline is
re-baselined (7,939 rows, seven changed rows) and every gate is green.
Status (iteration 364): **a fresh mixed-literal tuple read is narrowed (1
BUILDFAIL→PASS).** `def two = ["a", 7]` answers Crystal's `Array(Int64 |
String)`, so `two[0].upcase` did not build and `@v = two[0]` could not fill a
`String?` slot. A call whose body is a single ArrayNode literal creates the
array and is read immediately, so a constant index (negative counted from the
end, proven in range) has exactly the literal's element kind; the read is
emitted with `.as(T)` (also on the nilable `[]?` form, where an in-range index
can only answer the element). A homogeneous literal and a LOCAL/constant
receiver are deliberately excluded — a callee could mutate such an array
between creation and read. Manifest delta is one program:
`test_tuple_elem_local` BUILDFAIL→**PASS**, byte-identical to CRuby on all 20
lines. No regressions, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-fresh-tuple-read.md`. Next full run should read **PASS
1,251**, BUILDFAIL 306, REFUSED 6,314.
Status (iteration 363): **multi-argument `concat` onto the boxed carrier (1
BUILDFAIL→PASS).** `b = []; b.concat(src, src)` folds to
`sp_concat_n(b, src(), src())`, whose `r.concat(x)` is
`Array(SpValue)#concat(Array(Int64))` and does not build. A boxed multi-argument
helper (`sp_concat_n_any`) keeps the snapshot rule (dup every source first) and
boxes each element; `sp_concat_any` gains an exact `Array(UInt8)` overload
because `String#bytes` elements otherwise give `ambiguous call, implicit cast of
UInt8 matches all of Float64, Int64, Int32` (it boxes `x.to_i64`, Ruby's Integer
rendering). Manifest delta is four programs (the helpers are emitted only by
programs already using `sp_concat_any`/`sp_concat_n`); a targeted run over
exactly those turns `test_concat_source_evaluated_once` BUILDFAIL→**PASS** and
holds every other status. The other three `Pointer#copy_from` programs reach
`concat` through parameters — the parked poly/nil boundary rung. No new DIFF.
Gate green. Recorded in `experiments/2026-10-31-concat-boxed-multi.md`. Next full
run should read **PASS 1,250**, BUILDFAIL 307, REFUSED 6,314.
Status (iteration 362): **an index store widens a non-empty array literal (1
BUILDFAIL→PASS).** The iteration-361 scan covered pushes but not `b[1] = x`, so
a foreign element stored at a single index left the array `Array(Int64)` while
the store arm already had `sp_arr_idx_store(a, i, sp_box(v))`. `[]=` now counts,
but only the single-INTEGER-index form — counting slice stores widened four
programs whose `a[1..2] = [...]` is deliberately refused on a boxed receiver.
The gap store needed its value boxed on a pinned carrier and, for a
`gap_arrays` local, the nil arm (`Array(SpValue | Nil)`), since
`sp_arr_gap_store` pads with `nil`. Manifest delta is two programs:
`test_array_index_gap` BUILDFAIL→**PASS** (byte-identical to CRuby) and
`test_tuple_elem_local`, still BUILDFAIL on `@v = two[0]` (a tuple
literal-index read emits `Int64 | String` into a `String?` slot — the next
candidate). No regressions, no new DIFF. Gate green. Recorded in
`experiments/2026-10-31-array-index-store-widening.md`. Next full run should read
**PASS 1,249**, BUILDFAIL 308, REFUSED 6,314.
Status (iteration 361): **a foreign store widens a non-empty array literal (4
BUILDFAIL→PASS).** `a = [1, 2]; a.push(:x)` already emitted the boxed store
(`sp_store_any(a, :x)`) because the analyzer widened the local, but the
declaration wedge only pinned EMPTY literals, so the local stayed `Array(Int64)`
and the store had no overload. A homogeneous scalar literal that receives a
store of a different element kind now emits the boxed carrier
(`a : Array(SpValue) = [sp_box(1_i64), sp_box(2_i64)] of SpValue`, Crystal does
not widen a literal to a union annotation) and registers in `poly_arrays`;
`concat` onto that carrier takes a conditional `sp_concat_any`, and
`sp_store_insert_any` answers the array as Ruby's `Array#insert` does. The scan
compares `concat`'s argument ELEMENT kind and skips `insert`'s index — a first
cut compared whole argument kinds, widened `x.concat(y, x, y)` and regressed
`test_concat_self_alias_snapshot`, which holds again now. Manifest delta is 47
programs; a targeted run over exactly those gives four BUILDFAIL→PASS
(`test_array_mutator_capture_widens`, `test_hash_eq_empty_literal`,
`test_int_array_foreign_values`, `test_local_rebind_after_self_returning_mutator`)
and zero regressions. No new DIFF. Gate green. Recorded in
`experiments/2026-10-31-literal-widening-store.md`. Next full run should read
**PASS 1,248**, BUILDFAIL 309, REFUSED 6,314.
Status (iteration 360): **run `20261031-035023` adopted (1,244 PASS, 0
regressions).** The driver's run at HEAD `5891e598e` reports PASS 1,244 / DIFF 66
/ EXITDIFF 2 / BUILDFAIL 313 / BUILDTIMEOUT 0 / REFUSED 6,314 over 7,939
programs, with the corpus gate 0 regressions against the 1,243 baseline. Its
three transitions are exactly iterations 356–357:
`test_call_arg_eval_order_scalar` BUILDFAIL→PASS (the guarded pop/shift `T?`
helpers) and `test_hash_new_block_container` plus
`test_hash_new_block_key_type` BUILDFAIL→REFUSED (the block-only `Hash.new`
carrier). DIFF holds at 66 with every row classified, so the inventory is
unchanged; the baseline diff is those three rows only and every gate is green
(manifest check included — no emission changed in this step).
Status (iteration 359): **no source change; the boxed-hash model's remaining
seams mapped by hand-patching the emitted program.** `test_hash_new_block_container`
now emits its carrier (iteration 357) and its compound assign is expressible
(iteration 358); a hand-patched `sp_hash_store_any(h : SpValue, k, v)` unboxing
overload plus boxed nested keys still fails on the boxed element's own method
surface (`<<` for NilClass). The model therefore needs three coordinated pieces —
boxed-key read, boxed-element store, and the boxed element method surface (the
parked boxed-dispatch seam) — and the store overload lives in the UNCONDITIONAL
runtime, so it re-emits all 1,625 programs and needs a full loop-owned run.
Recorded in `experiments/2026-10-31-boxed-hash-seams.md` and in BLOCKERS. Counts
hold (PASS 1,244 expected, DIFF 66, BUILDFAIL 313, REFUSED 6,314).
Status (iteration 358): **no source change; the boxed index-compound-assign
probe.** `counts["x"] += 1` on the `Hash(SpValue, SpValue)` carrier is
expressible as `sp_hash_store_any(counts, sp_box("x"),
sp_add_any(counts[sp_box("x")], sp_box(1)))` (literal key, so the double
evaluation is safe; the read runs the default block on a miss as Ruby's `h[k]`
does) and the arm emits exactly that — but the program still does not build: the
next line, `nested["a"]["b"] = 1`, reaches the prelude's generic store helper
with a String index ("expected argument #1 to 'Array(SpValue)#[]=' to be Int or
Range, not String"). That nested boxed-element store is a separate seam, and no
program gains a PASS from the compound-assign form alone, so it is reverted.
Recorded in `experiments/2026-10-31-boxed-index-opassign.md`. Counts hold (PASS
1,244 expected, DIFF 66, BUILDFAIL 313, REFUSED 6,314).
Status (iteration 357): **a block-only `Hash.new` spells the boxed carrier when
the hash is poly (2 BUILDFAIL→REFUSED).** Crystal cannot infer K/V from a block,
and the boxed spelling only works if the READS box the key — which they do for a
PINNED poly hash, but the local bound to `Hash.new { |h, k| }` was never pinned.
`cr_empty_literal_kind` now answers 2 for that shape, so the local-write arm
registers the pin and the constructor spells `Hash(SpValue, SpValue).new`
(a concrete hash keeps its own type). Manifest delta is 3 programs:
`test_hash_new_block_container` and `test_hash_new_block_key_type`
BUILDFAIL→**REFUSED** (the next construct is named: `counts["x"] += 1` on a
boxed hash), one unchanged. No PASS, no regression, no new DIFF. Recorded in
`experiments/2026-10-31-hash-new-block-boxed.md`. Expected at HEAD: **PASS
1,244**, DIFF 66, BUILDFAIL 313, REFUSED 6,314.
Status (iteration 356): **guarded pop/shift `T?` helpers (1 BUILDFAIL→PASS).**
The iteration-354 rung was re-applied with two guards that remove its eight
regressions: (1) an EMPTY-literal receiver keeps the boxed helper (`[].pop` has
no element type to infer) and only a non-empty concrete `Array(T)` without
`SpValue` takes `sp_arr_pop2`/`sp_arr_shift2`; (2) the nilable registration in
the declaration wedge is gated on the nil-use tally
(`cr_all_reads_nil_safe`), so a program that only prints the value keeps its
plain binding. Only `pop`/`shift` take the `2` helper (the arm also covers
min/max), and `cr_call_named` unwraps a parenthesized operand so
`(r.shift) - (r.shift)` asserts both. Manifest delta is 25 programs (19
baselined PASS, 2 DIFF, 4 BUILDFAIL); the targeted run keeps all 19 PASSes and
both DIFFs and converts `test_call_arg_eval_order_scalar` BUILDFAIL→**PASS**.
`test_bundle_classd_51` now reaches the parked boxed-dispatch gap. No
regressions. Recorded in `experiments/2026-10-31-pop-tq-guarded.md`. Expected at
HEAD: **PASS 1,244**, DIFF 66, BUILDFAIL 315, REFUSED 6,312.
Status (iteration 355): **run `20261031-030450` confirms HEAD (no transition).**
The driver's run reports PASS 1,243 / DIFF 66 / EXITDIFF 2 / BUILDFAIL 316 /
REFUSED 6,312 and its results file is BYTE-IDENTICAL to the adopted baseline:
iterations 346–354 moved nothing beyond the six class-value refusals adopted at
351, and the probes of 348–354 were reverted. The inventory is clean (66/66), so
no re-baseline was needed.
Status (iteration 354): **no source change; the pop/shift `T?` rung measured
with BOTH halves and reverted.** The five planned pieces (a conditional
`sp_arr_pop2`/`sp_arr_shift2` `T?` helper for concrete arrays, `pop`/`shift` in
`cr_value_maybe_nil`, the nilable registration in the DECLARATION wedge,
`cr_emit_operand_nn` in the compound-assign arm, and `cr_value_maybe_nil`
asserted there) get `test_bundle_classd_51` past its pop/shift arithmetic to a
parked boxed-dispatch gap — but the manifest delta is 38 programs and the
targeted run gives 1 BUILDFAIL→PASS against **8 baselined PASS→BUILDFAIL**
(`test_empty_array_pop_shift_minmax_nil`, `test_empty_int_array_min_max`,
`test_endless_method`, `test_int_array_rotate_window`,
`test_int_int_hash_keys_values`, `test_paren_operand_rooted_beside_alloc`,
`test_str_array_min_max`, `test_typed_array_empty_returns_nil`). A net
regression: the blanket nilability widening re-types locals and arrays those
programs keep using non-nil, so the rung needs a per-program nil-use decision
rather than the blanket form. Reverted; recorded in
`experiments/2026-10-31-pop-tq-second-half.md`.
Status (iteration 353): **no source change; the boxed-pop `T?` probe.** A
conditional `sp_arr_pop2(a : Array(T)) : T?` (`a.pop?`) emitted for a CONCRETE
typed array (the boxed carrier keeps the unconditional SpValue helper) works —
the program emits `item = sp_arr_pop2(items)` and the helper is appended — but
`sum += item` still fails on `Int64 | Nil`: the local was not registered in
`nilable_locals`, because `item = items.pop` inside the loop is a DECLARATION
and the declaration wedge returns before the block that consults
`cr_value_maybe_nil`. The rung needs both halves (the helper, measured working,
and the declaration-path nilable registration). Reverted; recorded in
`experiments/2026-10-31-boxed-pop-tq.md`. Counts hold (PASS 1,243 expected,
DIFF 66, BUILDFAIL 316, REFUSED 6,312).
Status (iteration 351): **run `20261031-022811` adopted (1,243 PASS, 0
regressions).** The driver's run at HEAD `634720d3f` reports PASS 1,243 / DIFF 66
/ EXITDIFF 2 / BUILDFAIL 316 / BUILDTIMEOUT 0 / REFUSED 6,312 over 7,939
programs, with the corpus gate 0 regressions against the 1,243 baseline. Its
only transitions are iteration 346's six class-value refusals
(`test_array_subclass_long_local_name`, `test_class_allocate`,
`test_hash_subclass_class_new_block`, `test_hash_subclass_store`,
`test_issue_2953`, `test_poly_dispatch_out_of_line_array_subclass`
BUILDFAIL→REFUSED). DIFF holds at 66 with every row classified; the baseline is
re-baselined (7,939 rows) and every gate is green.
Status (iteration 350): **no source change; the nilable-`hash`-reader probe.**
A class with `attr_reader :hash` over a slot the program passes literal nil to
makes Crystal's own `Hash#hash` fail to build (`key.hash.to_u32!`); CRuby raises
TypeError at the key use. Emitting the reader as `@hash || raise TypeError.new(…)`
(with the post-body TypeError class) makes the program build and run and answer
the same class from its `rescue` — but it still diverges: `g[R.new(5)]` is nil
where CRuby answers `:b`, because Crystal's Hash looks a key up with `==` where
Ruby uses `hash` + `eql?` (the parked container-semantics rung). Manifest delta
is that one program BUILDFAIL→DIFF: no PASS, a new DIFF, so reverted. Recorded
in `experiments/2026-10-31-nilable-hash-reader.md`. Counts hold (PASS 1,243
expected, DIFF 66, BUILDFAIL 316, REFUSED 6,312).
Status (iteration 349): **no source change; the endless-def ivar probe.** A
class with `attr_reader :hash` and `def initialize(h) = @hash = h` failed inside
Crystal's own `Hash#hash` (`key.hash.to_u32!`). `cr_ivar_assigned_in_init` scans
only the `StatementsNode` array of the initializer, so an ENDLESS definition
(whose body IS the write) read as "not assigned" and the slot went nilable; the
fix that also reads the single write node changed **zero** programs — class `R`
was already concrete through another path, and class `N`'s nilable slot is
correct (the program passes literal nil, so `cr_ivar_gets_nilable_param` marks
it). The remaining error is Ruby's own contract (`N#hash` answering nil makes
CRuby raise TypeError at key use, Crystal rejects it at compile time inside its
stdlib) — the nilable-`hash` rung. Reverted. Recorded in
`experiments/2026-10-31-endless-def-ivar.md`. Counts hold (PASS 1,243 expected,
DIFF 66, BUILDFAIL 316, REFUSED 6,312).
Status (iteration 348): **no source change; four tail singletons traced to
parked rungs.** (1) `box[0].sum` on `Array(Float64) | Int64` needs the union
method-name split; (2) `v.to_i` with `v = yield(e)` nilable needs the
nil-flow-through-yield model (Ruby's `nil.to_i` is 0); (3) `key.hash.to_u32!`
fails inside Crystal's own `Hash#hash` because a user `def hash` returns
`Int64 | Nil` — a nilable-return rule for user `hash` methods, part of the same
nil-flow rung; (4) `Struct#values_at` with Float offsets/Ranges needs Ruby's
truncation rule and the exact IndexError text. Recorded in
`experiments/2026-10-31-tail-singletons.md`. Counts hold (PASS 1,243 expected,
DIFF 66, BUILDFAIL 316, REFUSED 6,312).
Status (iteration 347): **run `20261031-013619` adopted (1,243 PASS, 0
regressions).** The driver's delta run at HEAD `ed1ec667f` reports PASS 1,243 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 322 / BUILDTIMEOUT 0 / REFUSED 6,306 over 7,939
programs, with the corpus gate 0 regressions against the 1,242 baseline. Its
transitions are exactly iterations 341–344: `test_poly_attr_writer`
BUILDFAIL→PASS, `test_struct_int_member_unboxed` and
`test_to_h_on_boxed_hash` BUILDFAIL→REFUSED. DIFF holds at 66 with every row
classified, so the inventory is unchanged; the baseline is re-baselined (7,939
rows) and every gate is green. Iteration 346's six class-value refusals are not
in this run (they landed after it).
Status (iteration 346): **a call on a class value is refused by name (6
BUILDFAIL→REFUSED).** `AddTest.select()` / `Point.allocate` have no Crystal
form — a class is a TYPE, not a value — so the emitted call fails with
"undefined method 'select' for AddTest.class". A refusal arm at the END of
`cr_emit_call_special` (every specific remap runs first) names it when the
constant names a user class with no CLASS method of that name in its emitted
ancestors. Two refinements were measured: a MODULE constant keeps the `===`
arm's path (otherwise `test_module_case_eq_mixin`, a baselined PASS, was
refused) and a STRUCT's synthesized class surface is excluded (otherwise the
ledger's `struct_full` case was refused). Manifest delta is 6 programs, all
BUILDFAIL→**REFUSED**. No baselined PASS regressed, no new DIFF. Recorded in
`experiments/2026-10-31-class-value-call.md`. Expected at HEAD: **PASS 1,243**,
DIFF 66, BUILDFAIL 316, REFUSED 6,312.
Status (iteration 345): **no source change; the stored-enumerator probe.** `e =
h.select; e.with_index { |kv, i| … }` has no Crystal form (`cr_emit_with_index`
handles a stored enumerator only with an OFFSET argument). Probed in CRuby: the
answer is not `each_with_index`'s — `h.select.with_index { |kv, i| i.odd? }` is
`{"b" => 2}`, a Hash of the pairs whose block answered truthy — so the lowering
needs the enumerator's own stored filter to be remembered (the `stored_filter`
model), a rung rather than a one-call mapping. Recorded in
`experiments/2026-10-31-stored-enumerator-with-index.md`. Counts hold (PASS
1,243 expected, DIFF 66, BUILDFAIL 322, REFUSED 6,306).
Status (iteration 344): **`to_h` on a nilable poly receiver is refused by name
(1 BUILDFAIL→REFUSED).** The poly `to_h` dispatch has no nil arm, so a nilable
parameter (`opts = {}` with a call site that omits it) hits `undefined method
'to_h' for Nil`. Adding `when Nil then Hash(SpValue, SpValue).new` compiles the
dispatch but the arms already answer two different Hash types (`sp_to_h` boxes;
a Hash receiver keeps its own), so the nil arm widens the result past the
following `.merge` — unifying the arms is the parked poly-hash model. The shape
is named instead. Manifest delta is exactly one program:
`test_to_h_on_boxed_hash` BUILDFAIL→**REFUSED**. PASS/DIFF unchanged. Recorded
in `experiments/2026-10-31-poly-to-h-nilable.md`. Expected at HEAD: **PASS
1,243**, DIFF 66, BUILDFAIL 322, REFUSED 6,306.
Status (iteration 343): **no source change; two probes.** (1) A bare
`select()` is Crystal's channel keyword, so `p([self.to_s(), select(), pick()])`
does not parse; emitting `self.select()` fixes the parse (probed) but changes
exactly ONE program, which then stops on `AddTest.select()` — a CLASS VALUE,
which Crystal cannot call at all (class-object dispatch is parked). No metric
movement, so not landed on its own. (2) `Struct#values_at` with a Float offset,
a Range or an out-of-range Integer needs Ruby's truncation rule, the Range
expansion and the exact IndexError text — a rung, not a tail fix. Recorded in
`experiments/2026-10-31-select-keyword.md`. Counts hold (PASS 1,243 expected,
DIFF 66, BUILDFAIL 323, REFUSED 6,305).
Status (iteration 342): **a Struct constructor that omits members is refused by
name (1 BUILDFAIL→REFUSED).** `Rec = Struct.new(:id, :name)` then `Rec.new`
answers a Rec whose members are nil in Ruby, while the synthesized Crystal
constructor is `def initialize(@id : Int64, @name : String)` and Crystal rejects
the call. Probed: declaring every member `T?` with defaulted constructor
arguments makes the program byte-identical to CRuby, but that changes the struct
value model for every struct program (member reads become nilable), so it is not
a tail fix. A call-site refusal names the shape instead. Manifest delta is
exactly one program: `test_struct_int_member_unboxed` BUILDFAIL→**REFUSED**.
PASS/DIFF unchanged. Recorded in
`experiments/2026-10-31-struct-ctor-arity.md`. Expected at HEAD: **PASS 1,243**,
DIFF 66, BUILDFAIL 323, REFUSED 6,305.
Status (iteration 341): **a setter on a poly receiver (1 BUILDFAIL→PASS).**
`def set_x(obj, v); obj.x = v; end` called with `Foo` (`attr_accessor :x`) and
`Bar` (no `x`) emitted `(obj.x=(v))` and did not build; Ruby stores on the Foo
call and raises NoMethodError on the Bar call (which the program rescues). The
setter now dispatches per class over the program's classes — `attr_writer`
entries and a class's own `def x=(v)` alike — with an `else raise
NoMethodError.new("undefined method 'x=' for an instance of …")` arm. The arm
needs a side-effect-free local receiver (it is emitted once per arm) and must
not match a comparison operator: the first cut matched any name ending in `=`
(`==`, `===`, `!=`, `<=`, `>=`) and turned three baselined PASSes into
BUILDFAILs, so the character before the `=` is checked. Manifest delta is 9
programs (7 baselined PASS, 2 BUILDFAIL): all 7 PASSes hold and
`test_poly_attr_writer` BUILDFAIL→**PASS**. No new DIFF. Recorded in
`experiments/2026-10-31-poly-setter.md`. Expected at HEAD: **PASS 1,243**,
DIFF 66, BUILDFAIL 324, REFUSED 6,304.
Status (iteration 340): **run `20261031-005151` adopted (1,242 PASS, 0
regressions).** The driver's delta run at HEAD `0e33212e4` reports PASS 1,242 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 325 / BUILDTIMEOUT 0 / REFUSED 6,304 over 7,939
programs, with the corpus gate 0 regressions against the 1,227 baseline. Its
transitions are exactly iterations 331–339: fifteen PASS gains (thirteen
BUILDFAIL→PASS and two REFUSED→PASS — `test_concat_self_alias_snapshot` and
`test_typed_array_concat_poly_arg`), two REFUSED→BUILDFAIL
(`test_concat_source_evaluated_once`, `test_poly_array_concat_unshift_rindex` —
the multi-argument concat rung's next gap, an element-type mismatch inside
Crystal's `Array#concat`) and one BUILDFAIL→REFUSED
(`test_symbol_inspect_nonascii`). DIFF holds at 66 with every row classified, so
the inventory is unchanged; the baseline is re-baselined (7,939 rows) and every
gate is green.
Status (iteration 339): **Symbol case mapping is refused by name (1
BUILDFAIL→REFUSED).** `:café.upcase` BUILDFAILs on `undefined method 'upcase'
for Symbol`; Ruby's `Symbol#upcase`/`downcase`/`capitalize`/`swapcase` answer a
SYMBOL, and Crystal's symbols are compile-time only (probed: `"abc".to_sym` and
`Symbol.new("abc")` are both undefined), so the round trip `to_s.upcase.to_sym`
does not exist — the same reason `to_sym`/`intern` on a run-time String is
already refused. Four `cr_missing_method` entries now name it. Manifest delta is
exactly one program: `test_symbol_inspect_nonascii` BUILDFAIL→**REFUSED**. No
PASS or DIFF change. Recorded in
`experiments/2026-10-31-symbol-case-mapping.md`. Expected at HEAD: **PASS
1,242**, DIFF 66, BUILDFAIL 325, REFUSED 6,304.
Status (iteration 338): **no source change; two clusters probed and
disproved.** (1) The largest BUILDFAIL cluster (5 programs) is `Array#concat`
element-type mismatches inside Crystal's stdlib (`(@buffer + index).copy_from
(other.to_unsafe, other.size)`, `Array(Int64).concat(Array(Int64 | Nil))`);
iteration 336 fixed the LITERAL receiver, but the other four reach concat
through PARAMETERS, so the element types are known only to Crystal's
monomorphization — a `comp_ntype` refusal arm does not fire (probed: zero
refusal reasons) and widening the receiver is the parked nil-extension rung.
(2) `box[1]["k"]?` on a nilable hash element: asserting the receiver compiles,
but over its 100-program manifest delta it REGRESSES two baselined PASSes
(`test_int_hash_missing_nil_check`, `test_typed_hash_missing_returns_nil`) —
those reads are nil-tolerant because Ruby answers nil there, so the assert
changes an answer; the distinction needs the nil-flow-through-methods model.
Reverted. Recorded in `experiments/2026-10-31-nested-hash-element.md`. Counts
hold (PASS 1,242 expected, DIFF 66, BUILDFAIL 326, REFUSED 6,303).
Status (iteration 337): **a stale divergence pin is promoted (no source
change).** The difference ledger asked on every run for
`window_short_last_slice` to be promoted: `p [1, 2, 3, 4, 5].each_slice(2).map {
|a, b| a }` answers `[1, 3, 5]` in CRuby and in the emitted program (the
nil-safe `sp_masgn_at` each_slice row of iteration 268 covers it), so the
`expect_diverge` pin was stale. It is now `expect_agree`, and the ledger reads
**agree=107 refuse=19 diverge=2**. No emitter change; counts hold (PASS 1,242
expected, DIFF 66, BUILDFAIL 326, REFUSED 6,303). Recorded in
`experiments/2026-10-31-stale-ledger-pin.md`.
Status (iteration 336): **a literal receiver concatenated with a nilable array
is widened (1 BUILDFAIL→PASS).** `[2].concat([1, nil])` answers `[2, 1, nil]` in
Ruby, while Crystal's `Array(Int64)#concat(Array(Int64?))` does not build. A
LITERAL receiver has no declaration to widen, so the literal is spelled with the
widened element type — `([2_i64] of Int64?).concat([1_i64, nil])` — probed
against CRuby for `Int64?`, `String?` and `Float64?`, single- and multi-argument
(the latter through `sp_concat_n`). The arm fires only for an `ArrayNode`
literal of a known scalar kind whose argument's analyzer type differs; a
non-literal receiver keeps the old spelling (widening a declared local is the
nil-extension rung). Manifest delta is exactly one program:
`test_typed_array_concat_poly_arg` BUILDFAIL→**PASS**. No new DIFF. Recorded in
`experiments/2026-10-31-concat-literal-widen.md`. Expected at HEAD: **PASS
1,242**, DIFF 66, BUILDFAIL 326, REFUSED 6,303.
Status (iteration 335): **a multi-argument `concat` snapshots its arguments
(1 DIFF→PASS).** The iteration-334 fold `(recv.concat(a0).concat(a1))` appended
the GROWN receiver when an argument aliased it: `a.concat(a, a)` on `[1,2]`
gave 8 elements where CRuby gives 6 (the driver's run `20261030-235837` reports
`test_concat_self_alias_snapshot` REFUSED→DIFF). Ruby evaluates every argument
before any append, so the fold now calls a conditional helper `sp_concat_n(r,
*args)` that `dup`s each argument first and then appends in order — probed
byte-identical to CRuby on all seven aliasing shapes (arrays, mixed arrays,
mutable strings). Manifest delta is 6 programs: `test_concat_self_alias_snapshot`
DIFF→**PASS**, `test_string_concat_chain_long` stays PASS, four stay BUILDFAIL
(three of them are REFUSED→BUILDFAIL conversions from iteration 334 whose next
gap is an element-type mismatch inside Crystal's `Array#concat`, e.g.
`[2].concat([1, nil])`). Recorded in `experiments/2026-10-31-concat-snapshot.md`.
Expected at HEAD: **PASS 1,241**, DIFF 66, BUILDFAIL 327, REFUSED 6,303.
Status (iteration 334): **Ruby's multi-argument `concat` is a chain of
one-argument calls (1 BUILDFAIL→PASS).** `s.concat("a", "b")` (and
`[1].concat([2], [3])`) take any number of arguments in Ruby and answer the
receiver, while Crystal's `SpStr#concat`/`Array#concat` take one. An arm folds
the multi-argument form into `(recv.concat(a0).concat(a1))` — no runtime edit,
so no other program's prelude moves. Manifest delta is 2 programs:
`test_string_concat_chain_long` BUILDFAIL→**PASS**, one unchanged BUILDFAIL. The
rejection gate's stale `expect_refuse "Array#concat with several arguments"` pin
moved to the difference ledger as `expect_agree "concat_multi_argument"`
(agree=106 refuse=19 diverge=3), since the shape now builds and agrees with
CRuby. Recorded in `experiments/2026-10-30-concat-multi-arg.md`. Expected at
HEAD: **PASS 1,239**, DIFF 66, BUILDFAIL 325, REFUSED 6,307.
Status (iteration 333): **a global written a mutable SpStr gets a
`String | SpStr` slot (2 BUILDFAIL→PASS).** `$g = +"g"` is an SpStr, but the
SpGlob slot was spelled from the analyzer's kind (`String?`), so the emitted
setter rejected it (`expected argument #1 to 'SpGlob.g=' to be (String | Nil),
not SpStr`). `cr_scan_globals` now records a global whose write value is (or may
be) an SpStr and the module spells that slot `(String | SpStr)?` in the
declaration, getter and setter — the ivar path's existing union. Manifest delta
is exactly 3 programs, all BUILDFAIL: `test_string_append_through_new_global`
and `test_string_lent_global_rebound` BUILDFAIL→**PASS**,
`test_string_yield_poly_param_global` stays BUILDFAIL on its next gap (a `yield`
through a poly parameter). No new DIFF. Recorded in
`experiments/2026-10-30-spstr-global-slot.md`. Expected at HEAD: **PASS 1,238**,
DIFF 66, BUILDFAIL 326, REFUSED 6,307.
Status (iteration 332): **a literal nil in `initialize` makes the ivar nilable
(9 BUILDFAIL→PASS).** `def initialize = @v = nil` on an ivar the inference typed
`String` declared `@v : String` and the class did not build;
`cr_ivar_gets_nilable_param` (which already widened for a nil-passed parameter)
now also answers for a literal `nil` write. Behind it, the class and identity
tests had to read a nilable slot without asserting — Ruby's nil answers false to
`is_a?`/`kind_of?`/`instance_of?` and `Klass === nil`, and NilClass defines
`equal?`/`eql?` — so `cr_emit_recv_nilok` wraps the receiver read in those arms
(and the `===` operand is nil-tolerant, so `String === h[:b]` on a missing key
is false, not KeyError). Manifest delta is 17 programs (2 baselined PASS, 1
baselined DIFF, 14 BUILDFAIL); a targeted run over exactly those keeps all of
them and converts NINE BUILDFAILs to PASS:
`test_boxed_writer_arm_nilable_int_param`, `test_class_eqq_nullable_string`,
`test_inline_rbs_signatures`, `test_int_min_nullable_slot_holds`,
`test_local_empty_array_push_promotion_propagates`, `test_logical_pointer_guard`,
`test_nilable_container_class_tests`, `test_nil_ivar`,
`test_poly_reader_nilable_int`. No new DIFF, no inventory change. Recorded in
`experiments/2026-10-30-nilable-ivar-literal-nil.md`. Expected at HEAD: **PASS
1,236**, DIFF 66, BUILDFAIL 328, REFUSED 6,307.
Status (iteration 331): **`Klass === x` narrows like `x.is_a?(Klass)` (1
BUILDFAIL→PASS).** `unless String === s; return; end; s.size` shipped
`String.===(s)`: Crystal's `Class#===` answers the same at run time but a method
call does not narrow, so `s` stayed `String?` and `s.size` did not build. Ruby's
`Klass === x` IS `x.is_a?(Klass)` (Module#===) and Crystal narrows on `is_a?`,
so a constant class receiver now emits `(<operand>).is_a?(<class>)` — the
`is_a?` arm's spelling table (`Integer`→`Int`, `Float`→`Float64`,
`NilClass`→`Nil`, …) plus user classes through `cr_class_type_name`. Three Ruby
module folds still evaluate the operand once: `Object`/`BasicObject`/`Kernel` →
`(begin x; true end)`, `Numeric` → `x.is_a?(Number)`, `Comparable` →
`x.is_a?(Comparable)` for a non-array operand. A user module, a boxed operand
and a mutable-String receiver keep the old path. Manifest delta is 6 programs (3
baselined PASS, 1 DIFF, 2 BUILDFAIL); a targeted run keeps all of them and turns
`test_module_case_eq_mixin` BUILDFAIL→**PASS**. No new DIFF, no inventory
change. Recorded in `experiments/2026-10-30-case-eq-narrowing.md`. Expected at
HEAD: **PASS 1,228**, DIFF 66, BUILDFAIL 336, REFUSED 6,307.
Status (iteration 330): **run `20261030-222506` adopted (1,227 PASS, 0 regressions).**
The driver's delta run at HEAD `e8bd07f02` (7,905 reused, 34 rebuilt) reports
PASS 1,227 / DIFF 66 / EXITDIFF 2 / BUILDFAIL 337 / BUILDTIMEOUT 0 / REFUSED
6,307 over 7,939 programs, with the corpus gate 0 regressions against the 1,225
baseline. Its 6 transitions are exactly iterations 326–329: two
BUILDFAIL→PASS (`test_array_eql_strict`, `test_gc_rooted_builders`), two
BUILDFAIL→DIFF (`test_array_eql_to_ary_operand` and
`test_array_nil_bit_after_shift_and_backtrack`) and two BUILDFAIL→REFUSED
(`test_bundle_misc_c_34`, `test_poly_string_char_index`). The two new DIFFs are
inventoried (`coercion`/`structural` and `nil-extension`/`structural`), so all
66 are classified; the baseline is re-baselined (7,939 rows) and every gate is
green.
Status (iteration 329): **a top-level instance variable in a free function is
refused by name (2 BUILDFAIL→REFUSED).** `cr_refuse_ivar_context` named "a
top-level instance variable" only for the top-level scope, so `@c` inside a
top-level `def` (Ruby's private Object method, still main's ivar) was emitted as
a Crystal top-level ivar and the build failed with "can't use instance variables
at the top level". The predicate now keys on the free-function scope
(`class_id == -1`), covering both spellings; the read and write arms already
call it. Manifest delta is exactly two programs, both NOW-REFUSED
(`test_bundle_misc_c_34`, `test_poly_string_char_index`); no baselined PASS is
affected. Recorded in `experiments/2026-10-30-top-level-ivar.md`. Expected at
HEAD: PASS 1,227, DIFF 66, BUILDFAIL 339, REFUSED 6,307.
Status (iteration 328): **no source change; three frontier probes measured and
reverted.** (1) `Hash.new { |h,k| … }` with a default block: an arm spelling the
analyzer's hash type on the constructor fires for only one call in one program
(the rest are `TY_SYM_POLY_HASH`/`TY_STR_POLY_HASH`, which `cr_map_type`
declines) and spelling the poly case `Hash(SpValue, SpValue)` breaks the reads
(`words["a"]` needs `words[sp_box("a")]`) — the poly-hash key model, parked.
(2) A value-position ivar write into a poly ivar did not box
(`def each = (@got = yield)` into `@got : SpValue?`); applying the statement
arm's `cr_emit_boxed` rule fixes the emission but the program then stops on the
boxed-value dispatch seam, manifest delta exactly one program,
BUILDFAIL→BUILDFAIL — no PASS, reverted. (3) A combinatorics block answers the
receiver in Ruby and nil in Crystal (`c = all; c[c.size + 1] = 9`); a `tap` wrap
would fix it, but the program then hits the parked nil-extension rung.
The obstacle re-survey (2,107 sole-obstacle programs) shows every bucket big
enough to be a rung is parked: method-not-in-subset 883, poly ivars 738,
class-body statements 594, keyword/rest parameters 475, poly-receiver yielding
272, stdlib-generic class names 152, `Object` has no such method 148, lambda
140. Recorded in `experiments/2026-10-30-frontier-probes.md`. Counts hold (PASS
1,227 expected, DIFF 66 expected, BUILDFAIL 341, REFUSED 6,305).
Status (iteration 327): **Crystal's combinatorics size is narrowed to Int32 (1
BUILDFAIL→PASS).** Three BUILDFAILs shared `argument #1 of yield expected to be
Int32, not Int64` from Crystal's own `indexable/mutable.cr`: the combinatorics
take an `Int` size but index with Int32 internally (`indices.fill(i, size - i)`),
so an Int64 size does not build. The existing
combination/permutation/repeated_* arm now appends `.to_i32` to an integer count.
Manifest delta is 8 programs (3 baselined PASS, 5 BUILDFAIL); a targeted run
keeps all 3 PASSes, turns `test_gc_rooted_builders` BUILDFAIL→**PASS** and
exposes `test_array_nil_bit_after_shift_and_backtrack` BUILDFAIL→DIFF (the
parked nil-extension rung: `a[2 + n] = 2.5` pads nil in Ruby, raises in Crystal;
row owed at the next re-baseline, `nil-extension`/`structural`). Recorded in
`experiments/2026-10-30-combinatorics-int32.md`. Expected at HEAD: **PASS
1,227**, DIFF 66, BUILDFAIL 341, REFUSED 6,305.
Status (iteration 326): **`Array#eql?` and uniq's eql? dedupe (1 BUILDFAIL→PASS).**
Crystal has no `Array#eql?`; the emitter's arm claimed only a concrete receiver,
and both target programs call it on a parameter the analyzer leaves poly. A
Crystal parameter is emitted unannotated (monomorphized), so its value is
concrete per call site: `cr_recv_is_poly_param` admits exactly that shape (a poly
LOCAL may be a boxed carrier — `test_time_in_container` reads a Time out of a
container and was measured to un-refuse into an unrelated DIFF, so it is
excluded). `sp_eql` gains two Array overloads (element-wise, class-strict, no
`to_ary` deferral) and `sp_uniq_eql` reproduces Ruby's hash+eql? dedupe
(`uniq!` at statement position takes `.replace(...)`). Manifest delta is 24
programs (14 baselined PASS, 3 DIFF, 7 BUILDFAIL); a targeted run over exactly
those keeps every PASS and DIFF, turns `test_array_eql_strict` BUILDFAIL→**PASS**
and exposes `test_array_eql_to_ary_operand` BUILDFAIL→DIFF (`Array#==` must defer
to an operand's `to_ary` — a coercion the value model does not carry; its
inventory row is owed at the next re-baseline). Recorded in
`experiments/2026-10-30-array-eql.md`. Expected at HEAD: **PASS 1,226**, DIFF 65,
BUILDFAIL 342, REFUSED 6,305.
Status (iteration 325): **run `20261030-211416` adopted (1,225 PASS, 0 regressions).**
The driver's delta run at HEAD `2c816a9b0` (7,916 reused, 23 rebuilt) reports
PASS 1,225 / DIFF 64 / EXITDIFF 2 / BUILDFAIL 343 / BUILDTIMEOUT 0 / REFUSED
6,305 over 7,939 programs, with the corpus gate 0 regressions against the 1,218
baseline. Its 7 transitions are exactly iterations 321–324, all
BUILDFAIL→PASS (`test_string_match_block`, `test_match_block_builds_value`,
`test_regexp_match_block`, `test_poly_user_nil_predicate`,
`test_subclass_def_overrides_reader`,
`test_implicit_reader_push_user_shift_def_getter`,
`test_safe_nav_void_method`); the other 16 rebuilt programs are unchanged. No
DIFF change, so the inventory is untouched (64 rows, all classified); the
baseline is re-baselined (7,939 rows) and every gate is green.
Status (iteration 320): **run `20261030-194323` adopted (1,218 PASS, 0 regressions).**
The driver's delta run at HEAD `b1681c3b2` (7,921 reused, 18 rebuilt) reports
PASS 1,218 / DIFF 64 / EXITDIFF 2 / BUILDFAIL 350 / BUILDTIMEOUT 0 / REFUSED
6,305 over 7,939 programs, with the corpus gate 0 regressions against the 1,209
baseline. Its delta is exactly iterations 316–317: nine REFUSED→PASS, six
REFUSED→DIFF (regexp dialect) and three REFUSED→BUILDFAIL. The six new DIFFs are
inventoried as family `regexp` (five `structural`, one `environmental`), so all
64 DIFFs are classified; the baseline is re-baselined (7,939 rows) and every
gate is green.
Status (iteration 321): **`String#match` with a block (3 BUILDFAIL→PASS).**
Ruby's `str.match(re) { |m| … }` / `re.match(str) { |m| … }` yields the
MatchData and answers the BLOCK's value, or nil when the pattern misses (the
block never runs); Crystal's `match` takes no block at all, but its answer is
already `MatchData?`, so `(<recv>).match(<arg>).try do |m| … end` is the exact
rewrite. The receiver is parenthesised because Crystal binds `do … end` to the
LEFTMOST call, which otherwise hands the block back to `match` (probed:
`/tmp/exp/matchblock/t1.cr`). The manifest delta is exactly three programs, all
BUILDFAIL→PASS: `test_string_match_block`, `test_match_block_builds_value` and
`test_regexp_match_block` (targeted run 3/3 PASS). No new DIFF, no inventory
change. Recorded in `experiments/2026-10-30-match-block.md`. Expected at HEAD:
**PASS 1,221**, DIFF 64, BUILDFAIL 347, REFUSED 6,305.
Status (iteration 322): **a user class that defines `nil?` (1 BUILDFAIL→PASS).**
Crystal's `nil?` is a pseudo-method (`def nil?` is a build error), so a class's
own `nil?` is emitted as `sp_nil_pred_user` (`cr_def_name`) and `.nil?` routes
through an overload set `sp_nil_pred` (Nil → true, each owning class → its own
method, everything else → false), which Crystal resolves per union member
(probed). Narrowing is the trap: a helper call does not narrow, and
`x.nil? || sp_nil_pred(x)` crashes the Crystal compiler for a statically-Nil
specialization (`NoReturn` downcast). A guard whose body is a single
`return`/`next`/`break` is therefore split into two sequential guards (tag test
first, dispatch second — a duplicated jump cannot run twice); other positions
use `(sp_nil_pred(x) || x.nil?)`, tag test last. Manifest delta is exactly two
programs: `test_poly_user_nil_predicate` BUILDFAIL→**PASS**;
`test_nil_answer_user_object` stays BUILDFAIL on the next gap (`eql?`/`hash`/
`frozen?` on a nilable receiver). No new DIFF, no inventory change. Recorded in
`experiments/2026-10-30-user-nil-predicate.md`. Expected at HEAD: **PASS 1,222**,
DIFF 64, BUILDFAIL 346, REFUSED 6,305.
Status (iteration 323): **the emitted class header/body for an inheritance
chain (1 BUILDFAIL→PASS).** Two bugs, both visible only on a chain: (1) the
class header wrote the parent's RAW Ruby name, so a user `class Box` subclassed
as `class BigBox < Box` inherited Crystal's stdlib `Box(T)` — the header now
spells the parent through `cr_class_type_name` (`Sp_Box`), which resolves
because `cr_emitted_parent` only carries a parent in the same nesting; (2) the
analyzer records an inherited attr reader on the SUBCLASS, and the copied
`def start; @start; end` shadowed a module the subclass includes (Ruby inserts
the module between the class and its superclass), so a reader an emitted
ancestor already answers is no longer re-emitted. Manifest delta is 16 programs
(8 baselined PASS, 8 BUILDFAIL): the 8 PASSes hold and
`test_subclass_def_overrides_reader` is BUILDFAIL→**PASS**; the other seven stay
BUILDFAIL on the next gap (nilable-container read / poly param). No new DIFF, no
inventory change. Recorded in `experiments/2026-10-30-inheritance-chain-header.md`.
Expected at HEAD: **PASS 1,223**, DIFF 64, BUILDFAIL 345, REFUSED 6,305.
Status (iteration 324): **a hand-written getter over a nilable ivar (2
BUILDFAIL→PASS).** `def items; @items; end` on a class with no `initialize`
answers `Array(SpValue)?` (the ivar is nil before the first write, as in Ruby),
but only a generated attr_reader asserted `.not_nil!` at the call site; a push
through a hand-written getter shipped `items().<<(...)` on `| Nil` and did not
build. `cr_recv_nilable_getter` now applies the same rule (walking the emitted
parent chain, since a subclass inherits the getter), and `cr_recv_pin_kind`
asks a hand-written getter for its ivar's empty-literal pin too, so the pushed
element is boxed. Manifest delta is 3 programs:
`test_implicit_reader_push_user_shift_def_getter` and
`test_safe_nav_void_method` BUILDFAIL→**PASS**, one unchanged BUILDFAIL. No new
DIFF, no inventory change. Recorded in
`experiments/2026-10-30-nilable-getter.md`. Expected at HEAD: **PASS 1,225**,
DIFF 64, BUILDFAIL 343, REFUSED 6,305.
**Next frontier (re-surveyed from run `20261030-222506`):** 337 BUILDFAILs, a
long tail (largest cluster 3). The non-parked clusters: (g) `undefined method
'size' for Nil` (2, e.g. `test_class_eqq_nullable_string`: `s.size()` on a
nilable String — the nilable-getter/assert rule of iteration 324, now for a
local/param); (h) the boxed operand in arithmetic (`expected argument #1 to
'Int64#+' to be Int64, not SpValue`, 2, e.g. `sum += item`) — route through the
existing `sp_add_any`; (i) `wrong number of arguments for 'SpStr#concat'`
(singleton, a String#concat arm). The typed-store clusters
(`sp_store_any`, `Hash(…)#[]=`, `Hash.new { }` inference, 3+3+2+2+3) are the
poly-hash/boxed-container family parked in `BLOCKERS.md`, and the parked rungs
(nil-extension, poly-hash keys, boxed dispatch, poly ivars) are what block the
programs each tail item un-refuses.
**Next frontier (re-surveyed at iteration 328):** the obstacle survey reports
2,107 sole-obstacle programs and every bucket large enough to be a rung is
parked (method-not-in-subset 883 — a per-name tail; poly ivars 738 — measured
dead; class-body statements 594 — needs ordered two-pass emission; keyword/rest
parameters 475; poly-receiver yielding 272; stdlib-generic class names 152;
`Object` has no such method 148; lambda 140 — needs a Proc value model). The
productive unit is therefore the BUILD-FAIL tail (341 rows, largest first-error
cluster 3), one or two programs per step, and the parked rungs below are what
blocks the programs each step un-refuses: nil-extension (write past the end),
poly-hash keys (`Hash.new { }` + boxed reads), boxed-value dispatch
(`sp_send_any`), poly ivars. A candidate that clears a whole parked rung is
worth more than any single tail item; the cheapest measured entry point is the
poly-hash key model, whose first seam is `words[sp_box("a")]` on a
`Hash(SpValue, SpValue)`.
**Next frontier (from run `20261030-211416`):** the build-fail survey reports 343 BUILDFAILs, still a long tail (largest cluster 3). Largest
coherent rungs, cheapest first: (d) `Array#eql?` on a CONCRETE array receiver
(2: `undefined method 'eql?' for Array(…)`, e.g. `test_array_eql_strict`) —
Ruby's `eql?` on two Arrays compares elements with `eql?` and is already the
parked iteration-197 container-semantics rung, so probe it before planning;
(e) the `yield` arity spelling (`argument #1 of yield expected to be Int32, not
Int64`, 3: the block parameter's emitted type is `Int32` where the yield passes
an `Int64`, e.g. `test_array_nil_bit_after_shift_and_backtrack`); (f) the
generic-class inference failures (`can't infer the type parameter K for the
generic class Hash(…)`, 3, e.g. `test_hash_new_block_container` — a
`def self.new(…, &block : (Hash(K, V), K -> V))` in a user class shadowing
`Hash.new`). The typed-store/`sp_store_any` clusters (3+3+2+2) remain the
boxed-container family parked in `BLOCKERS.md`.
**Next frontier (previous, from run `20261030-194323`):** the build-fail survey reports
350 BUILDFAILs in a long tail (largest cluster 3), so the unit is a family rung.
Cheapest named candidates, in order: (a) ~~`String#match` with a block~~ —
**landed at iteration 321** (3 BUILDFAIL→PASS; `(recv).match(re).try do |m|` —
the receiver's parentheses keep Crystal's `do` bound to `try`); (b) ~~a user
class redefining `nil?`~~ — **landed at iteration 322** (1 BUILDFAIL→PASS:
`sp_nil_pred_user` + the `sp_nil_pred` overload set, with a split guard so
Crystal's flow typing survives); (c) ~~`class Sub < Box` where the superclass
is Crystal's stdlib `Box`~~ — **landed at iteration 323** (1 BUILDFAIL→PASS:
the header spells the parent through `cr_class_type_name`, and an inherited
attr reader is no longer copied into the subclass, where it shadowed an
included module). The measured next candidates from the 16-program sweep: the
nilable-container read (`items().<<(...)` on `Array(SpValue) | Nil`) —
**landed at iteration 324** (2 BUILDFAIL→PASS: a hand-written getter over a
nilable ivar asserts like a generated reader, and its ivar's empty-literal pin
is found through the chain), then the typed-store/`sp_store_any` clusters
(3+3+2+2) of the boxed-container family parked in `BLOCKERS.md`.
Status (iteration 319): **no source change; `String#byteslice` validated and not landed.**
Ruby's `byteslice(start, len)`/`(range)` answers nil out of range and for a
NEGATIVE length; Crystal's `byte_slice?` matches every probed case (byte
offsets, negative start, clamping, ranges) except the negative count
(ArgumentError). A `sp_byteslice` helper closes that gap, but its only affected
program (`test_slice_length_overflow`) becomes REFUSED→DIFF for an unrelated
reason: it starts with `n = ARGV[0].to_i`, which CRuby reads as `nil.to_i == 0`
and Crystal as an `ARGV[0]` IndexError (a pre-existing ARGV model gap). No PASS,
so reverted. Counts hold (PASS 1,218, DIFF 64, BUILDFAIL 350, REFUSED 6,305).
Recorded in `experiments/2026-10-30-byteslice.md`.
Status (iteration 318): **no source change; `Regexp.escape` validated and not landed.** CRuby's
`Regexp.escape` escapes `#` and the whitespace controls (`\t \n \v \f \r`)
besides the metacharacters; a `String.build` helper with that exact set matches
CRuby on a char-by-char probe, but its only reachable program
(`test_poly_local_is_a_string_narrow_in_tail_if`) builds, prints its `match`
line and then dies at an unrelated `not_nil!` in its tail — REFUSED→EXITDIFF, a
worse status with no PASS. Reverted; the escaper awaits a program whose tail
does not diverge. `Regexp.last_match` cannot be mapped either: `$~` itself is a
named refusal. Recorded in `experiments/2026-10-30-regexp-escape.md`; counts
hold (PASS 1,218, DIFF 64, BUILDFAIL 350, REFUSED 6,305).
Status (iteration 317): **`Regexp.new`/`Regexp.compile` (5 PASS).** 28 sole-obstacle programs
name the constant `Regexp`, mostly `Regexp.new(pattern)`/`Regexp.compile(
pattern)`. An arm maps the one-argument forms to `Regex.new(...)` and
`x.is_a?(Regexp)` to `x.is_a?(Regex)`; the construction equals the regexp
literal the emitter already writes, so the same documented dialect differences
surface. Measured over the 14 changed programs: five REFUSED→PASS, three
REFUSED→BUILDFAIL and six REFUSED→DIFF (regexp dialect: control escapes,
empty-group quantifiers, catchable RegexpError, POSIX classes, unsupported
escapes) — all to be inventoried as `regexp`/`structural` at the next run.
Expected at HEAD: **PASS 1,218**, DIFF 64, BUILDFAIL 350, REFUSED 6,305.
Status (iteration 316): **a qualified class in `is_a?` (4 PASS).** The `is_a?` bucket's real
obstacle is the allowlist gate's `isa_const` test, which accepted only a
`ConstantReadNode`: a QUALIFIED class name (`e.is_a?(App::HelpRequested)`) is a
`ConstantPathNode`, fell through the is_a? arm (which does resolve the path's
leaf — a debug confirmed the class is found) and was refused as `method 'is_a?'
is not in the Crystal subset`. Accepting the path node takes the same arm; the
manifest delta is four programs, all PASS (`test_case_when_qualified_exception`,
`test_introspection_constant_path`, `test_isa_self_in_base_method`,
`test_issue_3258`). Expected at HEAD: **PASS 1,213**, DIFF 58, BUILDFAIL 347,
REFUSED 6,319.
Status (iteration 315): **run `20261030-185147` adopted (1,209 PASS, 0 regressions).** The
driver's delta run at HEAD `c4d64f921` (7,937 reused, 2 rebuilt) reports PASS
1,209 / DIFF 58 / EXITDIFF 2 / BUILDFAIL 347 / BUILDTIMEOUT 0 / REFUSED 6,323
over 7,939 programs, with the corpus gate 0 regressions against the 1,208
baseline. Its delta is exactly iterations 311 and 313: `test_issue_3273`
REFUSED→PASS (ivar multi-assign) and `test_splat_into_fixed_arity_builtin`
BUILDFAIL→REFUSED (splat arity fix). No inventory change; the baseline is
re-baselined (7,939 rows) and every gate is green.
Status (iteration 314): **no source change; the `while (x = expr)` assignment predicate
measured and reverted.** The rewrite (`while true; x = ...; break unless x; ...;
end`, the local declared in the enclosing scope) matches CRuby byte for byte on
a probe, but its only corpus effect is `test_argf_line_with_nul`
REFUSED→EXITDIFF — an ARGF/stdin model divergence where our binary exits
non-zero — so it gains no PASS and worsens the status. Also probed: Crystal
1.21 DOES have `until`, so that emission is not a latent gap. Counts hold (PASS
1,209, DIFF 58, BUILDFAIL 347, REFUSED 6,323). Recorded in
`experiments/2026-10-30-while-assign-predicate.md`.
Status (iteration 313): **a multi-assign to instance variables (1 PASS).** The survey lists
`a multi-assign with a non-local target` for 16 programs; the common shape
`@a, @b = rhs` is Crystal's own multi-assignment (ivar targets, Array RHS
indexed), which the emitter refused for requiring LOCAL targets. A MultiWriteNode
with all-ivar targets, no rest/post and a call or array-literal RHS is emitted
natively; a control-expression RHS (which raised IndexError in the first cut), a
class variable and a rest/post split keep the named refusal. Manifest delta:
`test_issue_3273` REFUSED→PASS. Expected at HEAD: **PASS 1,209**, DIFF 58,
BUILDFAIL 347, REFUSED 6,323.
Status (iteration 312): **no source change; the widened-array min/max routing measured and
reverted.** Routing `min`/`max` on a widened array to an `sp_cmp_any`-comparing
helper fixes the boxed-union case, but `comp_ntype == TY_POLY_ARRAY` does not
identify it: an `Array(SpStr)` (`[String.new("u"), ...]`) is typed the same and
has a dedicated SpStr-answering overload precisely because `b.min << "1"`
mutates the Array's own String. The boxed helper answers an `SpValue`, so
`test_array_sample_min_max_mutates_element` regressed PASS→BUILDFAIL, and
neither `spstr_arrays` membership test excluded it. The arm needs the receiver's
EMITTED element type, which the min/max site does not compute. Reverted; counts
hold (PASS 1,208, DIFF 58, BUILDFAIL 347, REFUSED 6,324). Recorded in
`experiments/2026-10-30-minmax-spstr-overload.md`.
Status (iteration 311): **a splat argument is not an omitted argument (correctness fix).**
`f(*[1, 2])` on a two-parameter method folded to Ruby's omission raise
(`wrong number of arguments (given 1, expected 2)`) because the arity fold
counted the splat node as one argument. The fold now skips a call with any
splat argument (Crystal accepts a splat only as a tuple, and a runtime Array
splat keeps the named refusal). A literal-array `*{...}` arm was measured and
rejected: no PASS and one new DIFF. Manifest delta: one program,
`test_splat_into_fixed_arity_builtin` BUILDFAIL→REFUSED. Expected at HEAD:
**PASS 1,208**, DIFF 58, BUILDFAIL 347, REFUSED 6,324.
Status (iteration 310): **run `20261030-174855` adopted (1,208 PASS, 0 regressions).** The
driver's delta run at HEAD `0f6443735` (7,914 reused, 25 rebuilt) reports PASS
1,208 / DIFF 58 / EXITDIFF 2 / BUILDFAIL 348 / BUILDTIMEOUT 0 / REFUSED 6,323
over 7,939 programs, with the corpus gate 0 regressions against the 1,200
baseline. Its 25 transitions are iterations 306–309 (8 PASS gains, 15
REFUSED→BUILDFAIL, 2 REFUSED→DIFF). The inventory gains both new rows
(`test_str_index_cmp_multibyte` as `time-env`/`environmental` — Crystal's
local-zone load asserts at startup; `test_string_array_uplus_param` as
`string-faces`/`structural`), so all 58 DIFFs are classified; the baseline is
re-baselined (7,939 rows) and every gate is green.
Status (iteration 309): **index compound assignment `a[i] op= v` (2 PASS).** The survey lists
`IndexOperatorWriteNode` for 13 programs and the emitter had no case for it;
Crystal's compound index assignment matches Ruby for a concrete container and a
single index (probed). A statement case emits `<recv>[<index>] <op>= <value>`
for a concrete hash/typed array, one index argument, no widened/boxed pin and
one of `+ - * / %`; everything else keeps a named refusal. Measured over the 6
changed programs: `test_hash_compound_assign_more` and
`test_hash_new_default_block_assign` REFUSED→PASS, three REFUSED→BUILDFAIL, one
REFUSED→DIFF (`test_str_index_cmp_multibyte`, row pending). Expected at HEAD:
**PASS 1,208**, DIFF 58, BUILDFAIL 348, REFUSED 6,323.
Status (iteration 308): **translated names pass the allowlist gate (2 PASS).** `Array#prepend`
(Ruby's `unshift`) has a translation, but the allowlist gate ran BEFORE the
translation, so a Ruby spelling that was not allowlisted was refused even when
its Crystal spelling was known. The gate now computes the translated name first
and asks the allowlist about the Crystal spelling. Measured over the 2 changed
programs: `test_typed_unshift_arg_order` and
`test_hash_select_reject_integer_block_value` REFUSED→PASS; no PASS lost.
Expected at HEAD: **PASS 1,206**, DIFF 57, BUILDFAIL 345, REFUSED 6,329.
Status (iteration 307): **the ivar-value arm's fallback is a named refusal (follow-up).** The
iteration-306 arm used `break` for a shape it does not claim, which skipped the
switch's default case and emitted NOTHING: `@a = @b = {}` (a chained ivar
write) produced `@a = ` and invalid Crystal in two programs. The fallback now
marks a named refusal and emits the placeholder, so
`test_issue236_chain_empty_literal` and `test_chained_ivar_write_call_rhs` are
honest refusals again (BUILDFAIL→REFUSED). Net for iterations 306–307: **PASS
1,204**, DIFF 57, BUILDFAIL 345, REFUSED 6,331.
Status (iteration 306): **an ivar assignment in value position (4 PASS).** The sole-obstacle
survey lists `InstanceVariableWriteNode` for 19 programs; the first is
`def initialize(x) = (@x = x)`, which `cr_emit_expr` had no case for (only the
statement emitter did). The arm emits `(@x = value)` for the two shapes the
local-write arm measured (a parenthesised body value, a call argument) and keeps
`cr_refuse_ivar_context` for a class-method/top-level ivar. Measured over the 19
changed programs: four REFUSED→PASS, fourteen REFUSED→BUILDFAIL on the next gap
behind the idiom, one REFUSED→DIFF (`+"..."` parameter shape, row pending at the
next re-baseline); no PASS lost. Expected at HEAD: **PASS 1,204**, DIFF 57,
BUILDFAIL 347, REFUSED 6,331.
Status (iteration 305): **run `20261030-164439` adopted (1,200 PASS, 0 regressions).** The
driver's delta run at HEAD `5e377a8c1` (7,932 reused, 7 rebuilt) reports PASS
1,200 / DIFF 56 / EXITDIFF 2 / BUILDFAIL 333 / BUILDTIMEOUT 0 / REFUSED 6,348
over 7,939 programs, with the corpus gate 0 regressions against the 1,197
baseline. Its delta is exactly iterations 301–302: `test_format_binary`
DIFF→PASS and `test_array_literal_splat_keeps_nil`, `test_multi_break_values`
REFUSED→PASS, plus four REFUSED→BUILDFAIL on the tail behind the splat. The
inventory loses `test_format_binary`'s row; the baseline is re-baselined (7,939
rows) and every gate is green.
Status (iteration 304): **no source change; min/max over a boxed-union array measured and not
landed.** The splat rung exposed `[7, *[]].max`: the literal unifies to
`Array(Int64 | SpValue)` and the runtime's `sp_arr_max` cannot compare such an
element. The fix is to compare through `sp_cmp_any` (with an SpValue unboxing),
but `sp_arr_max`/`sp_arr_min` sit in the UNCONDITIONAL runtime block while the
comparator is a conditional helper, so the change re-emits all 1,591 emitted
programs (unverifiable by subset) and left a program without the comparator
failing to build. Reverted; it needs the min/max helpers + comparator moved
behind one conditional flag as its own step. Recorded in
`experiments/2026-10-30-minmax-boxed-union.md`; counts hold (PASS 1,200, DIFF 56,
BUILDFAIL 333, REFUSED 6,348).
Status (iteration 303): **no source change; Ruby `alias` as a forwarding method measured and
reverted.** Crystal's `alias` is a TYPE alias, so `alias new old` in a class
body was emitted as `def new; old; end` (the zero-argument shape, e.g. `alias
to_s wrapped_string`). It un-refused the four alias programs but gained no
PASS: three hit the aliased method's block/parameter shape (a call with a block
or arguments) and `test_alias_to_reader_call` answers differently. Four metric
slots for nothing, so it is reverted; a correct alias needs the aliased method's
parameter shape wired into the class-body statement. Recorded in
`experiments/2026-10-30-alias-forwarding.md`; counts hold (PASS 1,200, DIFF 56,
BUILDFAIL 333, REFUSED 6,348).
Status (iteration 302): **array-literal splats (2 PASS).** The sole-obstacle survey lists
`SplatNode` for 23 programs, many of them `[7, *xs]` array literals; Crystal's
literal accepts the same splat with the same element-type unification (probed),
so the emitter writes `*(<expr>)` for a splat element. A CALL splat is left
alone (Crystal rejects an Array for a fixed-arity callee). Measured over the 6
changed programs: `test_array_literal_splat_keeps_nil` and
`test_multi_break_values` REFUSED→PASS, four REFUSED→BUILDFAIL on the next gap
behind the splat; no PASS lost. Expected at HEAD: **PASS 1,200**, DIFF 56,
BUILDFAIL 333, REFUSED 6,348.
Status (iteration 301): **Ruby's `%b`/`%B` binary conversion (1 PASS).** `test_format_binary`,
a DIFF, pins `%B` (Crystal's sprintf rejects it) and the two's-complement `..`
notation for negatives (Crystal prints `-101`). A conditional `sp_fmt_bin(v,
flags, width, prec, upper)` reproduces CRuby (validated standalone on all 49 of
the test's cases; the one rule the diff exposed is that `#`'s zero-pad width
excludes the `0b` prefix), and the emitter rewrites a LITERAL format's binary
directives to `%s` with the pre-rendered value in `format`/`sprintf` and in
`String#%` (a literal-array argument supplies one value per directive); a
non-literal format, a `*` width, a count mismatch or a String argument keeps the
old path. Manifest delta is exactly that program (DIFF→PASS). Expected at HEAD:
**PASS 1,198**, DIFF 56, BUILDFAIL 329, REFUSED 6,354.
Status (iteration 300): **run `20261030-160515` adopted (1,197 PASS, 0 regressions).** The
driver's delta run at HEAD `4130f54a6` (7,930 reused, 9 rebuilt) reports PASS
1,197 / DIFF 57 / EXITDIFF 2 / BUILDFAIL 329 / BUILDTIMEOUT 0 / REFUSED 6,354
over 7,939 programs, with the corpus gate 0 regressions against the 1,195
baseline. Its delta is exactly iterations 296–297:
`test_include_math_bare_names` and `test_array_slice_start_oob_nil`
REFUSED→PASS, `test_array_literal_range_past_end` REFUSED→DIFF (now inventoried
as `nil-boundary`/`structural`) and one REFUSED→BUILDFAIL. The baseline is
re-baselined (7,939 rows) and the corpus gate, both inventory checks and the
agent gate are green. (The REFUSED arithmetic in the iteration-297 status was
off by two; 6,354 is the run's count.)
Status (iteration 299): **no source change; the class-value `new` arity gap is recorded.** Three
of the sixteen REFUSED→BUILDFAIL programs behind the `Box` mangling fail on
`wrong number of arguments for 'Sp_Box.new'`: a class with no `initialize`
called with arguments must raise Ruby's ArgumentError at run time, but the
emitter's synthesized zero-argument `initialize` makes it a compile error. The
constant-receiver case is easy (`cr_class_init_in_body`); the class-value case
(`[Box].map { |c| c.new(3) }`) needs a per-class arm in a class-value `new`
dispatch that does not exist, and the analyzer's TY_CLASS carries no class id
for a block parameter, so the guard cannot be stated today. Recorded in
`experiments/2026-10-30-class-value-new-arity.md`; counts hold (PASS 1,197,
DIFF 57, BUILDFAIL 329, REFUSED 6,356).
Status (iteration 298): **no source change; three probes measured and reverted.** (1) The
`if x`-guarded read in the nil-use tally: counting the predicate read as safe
changed one unrelated emission (`test_tuple_elem_local`, still BUILDFAIL) and
left `test_array_literal_range_past_end`'s nilable declaration unfixed (another
read in the `&.` desugar is the unsafe one). (2) A guarded-read parent-chain
helper was written and turned out dead (the scan already has
`cr_mark_narrowed_reads`). (3) `Array#intersect?` over `sp_eql` un-refused both
target programs but they fail on unrelated gaps (the `end,` parse trap and
`Array#difference` on a union) — 0 PASS, 2 REFUSED→BUILDFAIL. Reverted; the tree
is at `6c987c5a7` with the manifest unchanged and the counts held (PASS 1,197,
DIFF 57, BUILDFAIL 329, REFUSED 6,356).
Status (iteration 297): **Array range/start-len reads answer nil (1 PASS).** Ruby's Array read
answers nil when a range starts outside [-size, size], when a `[start, len]`
start is out of range, or when the length is negative; the fresh reads used
Crystal's raising `[]`. Crystal's `a[range]?` agrees on every probed case and
`a[start, len]?` agrees except the negative count, so a Range index (literal or
variable) takes `[]?` in a nil-tolerant position, a two-Integer pair takes the
new `sp_arr_slice2`, a constant-length array with a provably out-of-range
literal start takes `[]?`, and `Array#slice` routes through the index read.
Measured over the 8 changed programs: `test_array_slice_start_oob_nil`
REFUSED→PASS, `test_array_literal_range_past_end` REFUSED→DIFF (its second
write from a variable range is not nil-tolerant yet) and one
REFUSED→BUILDFAIL; no PASS lost. Expected at HEAD: **PASS 1,197**, DIFF 57,
BUILDFAIL 329, REFUSED 6,356.
Status (iteration 296): **top-level `include Math` (1 PASS).** A top-level `include Math` was
refused as an unknown method, so the bare `sqrt`/`hypot` calls and the `PI`/`E`
constants it exposes never translated (Crystal has no such mixin;
`cr_include_decl` already skips it inside a class body). A pre-scan records the
marker, the statement emits nothing, a bare Math module function maps to
`Math.<fn>(...)` and a bare `PI`/`E` to `Math::PI`/`Math::E` (user methods and
constants win first). The manifest delta is exactly
`test_include_math_bare_names` (REFUSED→PASS). Expected at HEAD: **PASS 1,196**,
DIFF 56, BUILDFAIL 328, REFUSED 6,357.
Status (iteration 295): **run `20261030-151729` adopted (1,195 PASS, 0 regressions).** The
driver's delta run at HEAD `5bb0d9e8e` (7,877 reused, 62 rebuilt) reports PASS
1,195 / DIFF 56 / EXITDIFF 2 / BUILDFAIL 328 / BUILDTIMEOUT 0 / REFUSED 6,358
over 7,939 programs, with the corpus gate 0 regressions against the 1,168
baseline and exactly my expected counts. Its +27 PASS delta is iterations
292–294 (21 `Box` mangling, 2 SpStr dispatch arms, 3 `Array#rotate!`/
`#reverse!`, 2 from the masgn/union work), plus 16 REFUSED→BUILDFAIL on the next
gap behind the `Box` class. The inventory needed no change; the baseline is
re-baselined (7,939 rows) and the gate is green.
Status (iteration 294): **`Array#rotate!`/`#reverse!` are native (3 PASS).** The fresh
sole-obstacle survey lists both as refused names, but Crystal's in-place
mutators answer the receiver exactly as Ruby's do (probed on the negative,
out-of-range, empty, single-element and per-element-kind cases), so an arm now
claims them on an Array receiver (object arrays and widened `Array(SpValue)`
carriers included); a user method of the name keeps its own path. Measured over
the 4 changed programs: `test_array_rotate_bang_kinds`, `test_bundle_array_b`
and `test_int_array_rotate_window` REFUSED→PASS and
`test_local_rebind_after_self_returning_mutator` REFUSED→BUILDFAIL on an
unrelated `sp_store_any` gap. Expected at HEAD: **PASS 1,195**, DIFF 56,
BUILDFAIL 328, REFUSED 6,358.
Status (iteration 293): **the dispatch seam's SpStr arms (2 PASS).** Both DIFFs iteration 292
exposed come from the dispatch seam reaching the mutable String wrapper with no
arm: `sp_case_op0` gained an SpStr overload (formats the wrapper's String), and
the boxed path now claims `object_id` before the generic `.sp_send` through a
conditional `sp_object_id_boxed` (SpStr/String handle overloads, SpValue
unwrap). Both are conditional helper blocks, so the shared runtime prelude is
untouched and the manifest delta is exactly the 19 programs using these shapes:
both DIFFs become PASS, no other transition, no PASS lost. Expected at HEAD:
**PASS 1,192**, DIFF 56, BUILDFAIL 327, REFUSED 6,362.
Status (iteration 292): **a user class named `Box` is emitted under `Sp_Box` (21 PASS).** The
largest mechanical refusal bucket (`a class named 'X' ... cannot be reopened`,
42 sole-obstacle programs, 37 naming `Box`) now takes the same mangling the
`Value` class already had: the class header, a constant read, a `Box::CONST`
path prefix and the type position (`is_a?(Box)`) all spell `Sp_Box`, and `Box`
left the stdlib-generic refusal list. The ledger's `class Box` case pinned the
old refusal; it now pins the behavior (`expect_agree`), and the gate is green
(agree=105 refuse=19). Measured over the 40 changed programs: 20 REFUSED→PASS,
one BUILDFAIL→PASS, 15 REFUSED→BUILDFAIL (the next gap behind the class) and 2
REFUSED→DIFF (the boxed-dispatch seam: `sp_case_op0` lacks `upcase`/`object_id`
arms for an SpStr). Expected at HEAD: **PASS 1,190**, DIFF 58, BUILDFAIL 327,
REFUSED 6,362.
Status (iteration 291): **masgn union targets, truthiness/return reads and `sp_len_any` (1
PASS).** `h, err = pair(x)` binds union-typed targets, but only a mixed array
LITERAL registered them as union locals, so `h.size` emitted `String?#size`; the
MultiWriteNode arm now registers them for a TY_POLY_ARRAY call too. Behind it,
`sp_len_any`'s Int arm raises `NoMethodError` without the declaration ever being
emitted (`uses_len_any` now declares it), and the masgn target's `.not_nil!` is
skipped for reads consumed as an if/while predicate, an `&&`/`||` operand or a
`return` value (Prism wraps them in an ArgumentsNode, so the check walks the
grandparent too). Measured over the 2 changed programs:
`test_return_in_begin_value_poly_method` BUILDFAIL→PASS, no PASS lost. Expected
at HEAD: **PASS 1,169**, DIFF 56, BUILDFAIL 313, REFUSED 6,399.
Status (iteration 290): **run `20261030-140648` adopted (1,168 PASS, 0 regressions).** The
driver's delta run at HEAD `119170305` (7,852 reused, 87 rebuilt) reports PASS
1,168 / DIFF 56 / EXITDIFF 2 / BUILDFAIL 314 / BUILDTIMEOUT 0 / REFUSED 6,399
over 7,939 programs, with the corpus gate 0 regressions against the 1,164
baseline and exactly my expected counts. Its +4 PASS delta is iterations
285–289: `test_qualified_class_ruby_name` DIFF→PASS and
`test_cond_and_or_unboxed`, `test_safe_nav_or_nil`,
`test_and_nullable_container_poly` BUILDFAIL→PASS. The inventory loses the
`test_qualified_class_ruby_name` row (now a PASS), so the baseline's 56 DIFFs
are all classified; `test/crystal_corpus_baseline.txt` is re-baselined (7,939
rows) and the corpus gate, inventory check and agent gate are green.
Status (iteration 289): **`&&`/`||` right operands are nil-tolerant reads (1 PASS).** Ruby's
`&&`/`||` answer the right operand's value, so a read there may be nil; the
AndNode/OrNode arms now emit the right operand with `g->nil_ok = 1`, so
`items && items[idx]` on a nullable poly array takes `[]?` and answers nil out
of range (a call on the read still asserts). The OrNode arm already did this for
its left operand. The manifest delta is exactly `test_and_nullable_container_poly`
(the 288 DIFF), now a PASS; no PASS lost, gate green. Expected at HEAD:
**PASS 1,168**, DIFF 56, BUILDFAIL 314, REFUSED 6,399.
Status (iteration 288): **two nil-boundary bugs fixed (2 PASS).** `cr_cond_boxed` treated a
pinned-container read as an SpValue, so `picked && picked[i]` on a nullable Hash
emitted `picked.truthy?` and did not compile; a read with a pin kind now keeps
Crystal's own nil/truthiness. The same program also showed an ivar assigned from
a nil-passed parameter keeping its non-nilable declaration
(`@item_pickup = pickup` with `Pickup?`); `cr_ivar_gets_nilable_param` now
declares such a concrete-type ivar `T?` (poly ivars keep their boxed spelling,
which the measured PASS regression required). Measured over the 9 changed
programs: `test_cond_and_or_unboxed` and `test_safe_nav_or_nil`
BUILDFAIL→PASS, `test_and_nullable_container_poly` BUILDFAIL→DIFF (the
`nil-boundary` family; row pending at the next re-baseline), no PASS lost.
Expected at HEAD: **PASS 1,167**, DIFF 57, BUILDFAIL 314, REFUSED 6,399.
Status (iteration 287): **no source change; the exception-class declaration rung is measured
and disproved.** Mapping `rescue TypeError/NoMethodError/NameError/RangeError/
FloatDomainError` onto the five classes the emitter already declares and raises
(five exact names in `cr_exception_name`, a conditional declaration after the
body) compiles and un-refuses all 105 sole-obstacle programs, but the measured
result is **+1 PASS, 85 REFUSED→BUILDFAIL and 18 REFUSED→DIFF**: the rescue
refusal was hiding the body's real gaps (a boxed method with no Crystal form,
an untyped receiver), and the DIFFs are new divergences. The rung depends on the
dynamic-dispatch seam (an unknown method on a poly/boxed receiver must raise
Ruby's NoMethodError instead of shipping invalid Crystal), so it is parked
behind the boxed-parameter rung. Reverted; the tree is at `973d989e0` and the
gate is green with the counts unchanged (PASS 1,165, DIFF 56, BUILDFAIL 317,
REFUSED 6,399).
Status (iteration 286): **run `20261030-124333` adopted (1,164 PASS, 0 regressions).** The
driver's full run at HEAD `316f38828` reports PASS 1,164 / DIFF 57 / EXITDIFF 2
/ BUILDFAIL 317 / BUILDTIMEOUT 0 / REFUSED 6,399 over 7,939 programs, with the
corpus gate 0 regressions against the 1,151 baseline. Its +13 PASS delta is
exactly iterations 279–284 (ten REFUSED→PASS, one BUILDFAIL→PASS
`test_is_a_descendant_runtime`, one DIFF→PASS `test_error_protocol_edges`,
`test_array_splice_kinds`), plus one REFUSED→BUILDFAIL, one BUILDFAIL→REFUSED
and one REFUSED→DIFF (`test_qualified_class_ruby_name`, fixed at 285). The
inventory rows are swapped to match; `test/crystal_corpus_baseline.txt` is
re-baselined (7,939 rows) and both the inventory check against the run and the
agent gate are green. Expected at HEAD after 285: **PASS 1,165**, DIFF 56,
BUILDFAIL 317, REFUSED 6,399.
Status (iteration 285): **Nested-class name rendering (1 PASS).** The emitter flattens a nested
class to one Crystal identifier (`Brainfuck::Array` is declared
`Brainfuck__Array` inside `module Brainfuck`), so printed class names carried
`Brainfuck::Brainfuck__Array`. A conditional `sp_demangle_class_name` recovers
the Ruby path and is used by the rendered `.class` shim plus two new arms
(`.name`/`.to_s`/`.inspect` on a `TY_CLASS` constant, and a bare `name` in a
`def self.` body), each guarded so the class's own `def self.name` wins as in
Ruby. Measured over the 78 programs whose emission changed:
`test_qualified_class_ruby_name` DIFF→PASS, no PASS lost; the iteration-283
inventory row is retired. Expected at HEAD: **PASS 1,165**, DIFF 56,
BUILDFAIL 317, REFUSED 6,399.
Status (iteration 284): **Array slice assignment `a[start, len] = value` (1 PASS).** The
three-argument `[]=` (a slice store) was refused by the generic name gate;
Crystal's `Array#[]=` has the same splice overloads and answers the value, so
the arm now emits it natively with the count through `sp_splice_count` (Ruby's
IndexError for a negative length; Crystal raises ArgumentError) when the
receiver is a concrete Array and the value fits its element kind, spelling an
empty `[]` value as `Array(<elem>).new`. A widened `Array(SpValue)` receiver,
an element-kind mismatch, a possibly-nil value, and an array-valued splice on a
statically unknown receiver are named refusals; the two-argument store with a
possibly-nil value is refused too. Measured over the 56 programs with a
three-argument store: `test_array_splice_kinds` REFUSED→PASS and
`test_poly_splice_param_widens_caller` BUILDFAIL→REFUSED, with no PASS lost.
Expected at HEAD: **PASS 1,164**, DIFF 57, BUILDFAIL 317, REFUSED 6,399.
Status (iteration 283): **`.class.to_s`/`.name` rendering and the exception name (3 PASS).** The
`.class` shim only fired inside a `p`/`puts`/`print`/`pp` argument, so
`e.class.to_s` inside a method body emitted raw Crystal and printed
`DivisionByZeroError` where Ruby answers `ZeroDivisionError`. The arm now also
takes a `.class` rendered by a `to_s`/`name`/`inspect` parent and emits a
conditional `sp_class_of_exc` mapping that one Crystal-only exception name (the
unconditional prelude is untouched, so only programs using the arm re-emit).
Measured over the 71 programs whose emission changed:
`test_error_protocol_edges` DIFF→PASS, `test_initialize_override_param_inference`
and `test_yield_value_per_site` REFUSED→PASS, and
`test_qualified_class_ruby_name` REFUSED→DIFF (structural: a nested class's
flattened Crystal name leaks through `.class.name`; the inventory row swap is
recorded in the re-baseline debt). No PASS lost; the manifest delta is exactly
those 71 programs. Expected at HEAD: **PASS 1,163**, DIFF 57, BUILDFAIL 318,
REFUSED 6,399.
Status (iteration 282): **Float modulo's signed zero, `modulo`, `div`, integer `/=` (2 PASS).**
Crystal's `Float#%` is floored but loses CRuby's signed zero (`-2.0 % 2.0` is
0.0, Ruby -0.0), a mixed Integer/Float `%` does not compile, and
`Numeric#modulo` was refused by name. `sp_flt_mod` reproduces CRuby's flodivmod
(infinite divisor included) and a Float/mixed `%` routes through it; all-Integer
`%` keeps Crystal's already-floored operator. `modulo` takes the same path,
`Integer#div` emits `//`, and an integer local's `/=` emits `//=` so Ruby's
floor division keeps the Integer type. Measured over all 276 programs mentioning
`%`, `.modulo(` or `.div(`: `test_float_modulo` and
`test_int_div_mod_pow2_const` REFUSED→PASS; `test_error_protocol_edges` keeps its
DIFF (the `5.0 % 0` raise now matches Ruby, but the class renders
`DivisionByZeroError`). No PASS lost, no new DIFF; manifest delta is exactly
those three programs. Expected at HEAD: **PASS 1,160**, DIFF 57, BUILDFAIL 318,
REFUSED 6,402.
Status (iteration 281): **`instance_of?` and `is_a?(Kernel)` (3 PASS).** Ruby's `instance_of?`
is the exact-class question, so Crystal's hierarchy-aware `is_a?` is not a
drop-in. The is_a?/kind_of?/instance_of? arm now takes a bare receiver for
`instance_of?` only: a user class takes a runtime `recv.class == C` (an
inherited method still sees `self` as the base class), a user module and the
ancestors Object/BasicObject/Numeric/Comparable/Kernel answer false, and the
exact builtin classes map to `recv.is_a?(Int | Float64 | String | Symbol |
Array | Hash | Range | Nil | Time)`; a boxed scalar keeps its refusal. The same
arm also emitted `is_a?(Kernel)` for Ruby's Kernel module, which Crystal has no
constant for, so the Object/BasicObject true fold now includes Kernel. Measured
over all 65 programs mentioning any of them: `test_bundle_poly` and
`test_instance_of_in_inherited_method` REFUSED→PASS,
`test_is_a_descendant_runtime` BUILDFAIL→PASS, and
`test_nilable_container_class_tests` REFUSED→BUILDFAIL on an unrelated
nilable-ivar gap; no PASS lost, no new DIFF, manifest delta exactly those four.
Expected at HEAD: **PASS 1,158**, DIFF 57, BUILDFAIL 318, REFUSED 6,404.
Status (iteration 280): **Hash#values_at / Hash#fetch_values (3 REFUSED→PASS).** Crystal's
`Hash#values_at` answers a Tuple and raises on a missing key; Ruby answers an
Array and pads nil, and `Hash#fetch_values` (no Crystal form) raises KeyError on
the first missing key unless a block answers it. Both now route through a
generic helper pair (`sp_hash_values_at` / `sp_hash_fetch_values`, the latter
reusing `sp_hash_fetch` so the message is `key not found: <inspect>`); keys of a
widened hash are boxed, a key of another kind than a concrete hash's and a
default-hash receiver stay named refusals, and a literal-key call whose keys are
all in the receiver's only hash literal takes the non-nilable helper so an
element mutation still binds the concrete `SpStr`. Measured over all 84 programs
mentioning either name: `test_hash_fetch_keyerror_message`,
`test_hash_values_at_appending_block` and `test_hash_values_at_fetch_values`
REFUSED→PASS, no other transition and no PASS lost; manifest delta is exactly
those three. Expected at HEAD: **PASS 1,155**, DIFF 57, BUILDFAIL 318,
REFUSED 6,407.
Status (iteration 279): **Integer#divmod's Array shape (REFUSED→PASS).** Ruby answers `[q, r]`
with floor division; Crystal's `Int#divmod` answers the same pair as a Tuple
(`{q, r}` on inspect, a tuple masgn target). The arm emits
`recv.divmod(arg).to_a` for an Integer receiver and Integer argument (probed
against CRuby for positive/negative pairs); a user-defined `divmod` keeps its
own path and `Float#divmod` (CRuby's flodivmod rounding) stays refused. Measured
over all 32 programs mentioning `.divmod(`: `test_tuple_inspect` REFUSED→PASS,
no other transition and no PASS lost; manifest delta is exactly that program.
Expected at HEAD: **PASS 1,152**, DIFF 57, BUILDFAIL 318, REFUSED 6,410.
Status (iteration 278): **run `20261030-081452` adopted (1,151 PASS, 0 regressions).** The
driver's full run at HEAD `23eee49cf` reports PASS 1,151 / DIFF 57 / EXITDIFF 2 /
BUILDFAIL 318 / BUILDTIMEOUT 0 / REFUSED 6,411 over 7,939 programs. The +7
delta over the 1,144 baseline is exactly iterations 274–277 (three value-position
local assignments, the chr binary byte, the literal `Array#insert`, and the
`fetch_values` pair); five programs moved REFUSED→BUILDFAIL on unrelated next
errors. DIFF holds at 57, the inventory rows are unchanged, and
`test/crystal_corpus_baseline.txt` is re-baselined (7,939 rows).
Status (iteration 277): **Array#fetch_values and the boxed empty-literal prepend (2 REFUSED→PASS).**
`Array#fetch_values(*indexes) { |missing| }` had no Crystal form; a boxed helper
pair answers the present values, calls the block afresh with the original index
for a missing one, and raises IndexError without a block. The arm requires every
index to be `TY_INT`; the helper is appended only when used.
`test_array_fetch_values_block_literals` PASSes at once, and
`test_array_conformance_batch5` then exposed a hidden build error in
`[].prepend(2, 3)`: the boxed-push arm did not recognize an empty untyped
literal as the `Array(SpValue)` carrier and did not know `prepend` (Ruby's
`unshift`). Both are fixed. Measured over all 103 programs mentioning
`.fetch_values(`, `.prepend(` or `.unshift(`: +2 PASS, no other transition, no
PASS lost; manifest delta is exactly those two programs. Expected at HEAD:
**PASS 1,151**, DIFF 57, BUILDFAIL 318, REFUSED 6,411.
Status (iteration 276): **Array#insert on a literal receiver (REFUSED→PASS).** `insert` is
refused wholesale by the generic name gate because Crystal raises past the end
where Ruby pads with nil, except the no-value and boxed-value arms. For a
LITERAL receiver with a LITERAL index in range, Crystal's insert is exact
(probed for every negative index down to `-len-1` and `index == len`); the new
arm requires a homogeneous, splat-free literal array and a value of its element
kind (or a poly array) so the store type-checks. Measured over all 106 programs
mentioning `.insert(`: `test_array_insert_no_values` REFUSED→PASS, no other
transition, no PASS lost; manifest delta is exactly that program. The
`String#bytes` `.map(&.to_i64)` projection was measured over its 149 users in
the same pass and reverted as status-neutral. Expected at HEAD: **PASS 1,149**,
DIFF 57, BUILDFAIL 318, REFUSED 6,413.
Status (iteration 275): **Integer#chr answers a binary byte; definite-String calls (REFUSED→PASS).**
`sp_int_chr` was `n.chr.to_s`, so Crystal UTF-8-encoded 0x80..0xFF into two
bytes where CRuby answers one binary byte, and >255 printed a character where
Ruby raises RangeError. A conditional `sp_int_chr_b` now answers
`String.new(Bytes[n.to_u8])` for 0..255 and raises; it is emitted in the
POST-body prelude beside the per-program `RangeError` class (a pre-body
placement compiled no helper and regressed four PASSes). The old helper text is
left byte-identical so non-chr programs keep their manifest hash.
`cr_recv_definite_str` now accepts a call whose analyzer type is a definite
String for chomp/ord/chop, denying `gets`/`lines`/`first`/`last` and non-String
index receivers (their programs hide unrelated ARGF/line gaps). Measured over
the 101 programs mentioning `.ord`/`.chomp`/`.chop`/`.chr`:
`test_string_with_embedded_nul` REFUSED→PASS, `test_io_nul_bytes` and
`test_poly_string_char_index` REFUSED→BUILDFAIL, no new DIFF/EXITDIFF and no
PASS lost. Manifest delta is exactly the nine chr emitters. Expected at HEAD:
**PASS 1,148**, DIFF 57, BUILDFAIL 318, REFUSED 6,414.
Status (iteration 274): **local assignment in value position (3 REFUSED→PASS).** `cr_emit_expr`
had no `LocalVariableWriteNode` case, so `x = (y = v)`, `f(k = v)` and a
parenthesised assignment as a body value were the expression fallback. They now
emit the parenthesised rebinding, gated to the two shapes measured to translate
cleanly (a call ARGUMENT, and a parenthesised assignment enclosed by a statement
sequence/body); the broad form also moved `if (m = ...)` predicates, `&&`/`||`
operands, chained writes and `tap`/`then` receivers, whose programs expose five
unrelated DIFFs plus an EXITDIFF. Measured over all 148 programs whose why-set
names the kind: +3 PASS (`test_array_new_block_discarded_if`,
`test_implicit_reader_push_user_shift`, `test_lvar_reassigned_in_operand`) and
three REFUSED→BUILDFAIL on unrelated next errors; no new DIFF/EXITDIFF and no
baselined-PASS exposure (every such program was already REFUSED). Manifest delta
is exactly those six programs. Expected at HEAD: **PASS 1,147**, DIFF 57,
BUILDFAIL 316, REFUSED 6,417.
Status (iteration 273): **run `20261029-185031` adopted (1,144 PASS, 0 regressions).** The
driver's full run at HEAD `7ca125435` reports PASS 1,144 / DIFF 57 / EXITDIFF 2 /
BUILDFAIL 313 / BUILDTIMEOUT 0 / REFUSED 6,423 over 7,939 programs. The +23
delta over the 1,121 baseline is exactly the measured iterations 259–272
(`Hash#count` +1, `Dir.glob` +1, Float ndigits +1, zero-arg Array set ops +2,
global slots +4, pinned global containers +4, bare `Array.new`/`Hash.new` +1,
`uniq` +1, `each_cons` +1, self-returning iterators +4, nested poly read +1,
boxed shovel +1, min/max comparator +1); DIFF 68→57 and BUILDFAIL 323→313. The
11 stale inventory rows (`test_basicobject_dup_rescued` now a named refusal,
the other ten now PASS) are removed; the inventory check against the run is
clean. `test/crystal_corpus_baseline.txt` is re-baselined (7,939 rows).
Status (iteration 272): **min/max with a comparator block (DIFF→PASS).**
`[3,1,4,1,5].min { |a,b| b <=> a }` printed `1` where CRuby prints `5`: the
pop/shift/first/last/min/max arm claimed every no-argument array call without
checking `block`, so the comparator form took the blockless `sp_arr_min` and the
block was dropped. Crystal's min/max take no block, so the arm now claims min/max
only without a block and a comparator form folds through
`sp_min_cmp`/`sp_max_cmp`. Manifest delta is 3 programs:
`test_sort_min_max_block_comparator` DIFF→PASS and two still-BUILDFAIL programs.
Expected at HEAD: **PASS 1,144**, DIFF 57, BUILDFAIL 313, REFUSED 6,423.
Status (iteration 271): **A boxed Array(SpValue) appends in place through the shovel
(DIFF→PASS).** `h[5] = []` then `h[5] << "a"` reads an `SpValue` holding an
`SpBox(Array(SpValue))`; `sp_shovel_boxed`'s fallback had no `<<` for it.
The box now appends to the array it CARRIES (a copy would not be visible through
the hash), narrowing with `case av = r.val` (an `&&` condition does not narrow
the method result and regressed `test_strbuf_object_return_boxed`). Manifest
delta is 8 programs; a targeted run over exactly those gains
`test_empty_hash_int_key_narrowing` DIFF→PASS with all baselined PASSes intact
and `test_ivar_hash_literal_shared_string_values` still DIFF. Expected at HEAD:
**PASS 1,143**, DIFF 58, BUILDFAIL 313, REFUSED 6,423.
Status (iteration 270): **A nested read on a poly container element takes the `?` form
(DIFF→PASS).** `q["a"][9]` diverged because the inner read is typed poly but
emits a concrete `Hash(Int64, String)`, so the outer read compiled as Crystal's
raising `[]`. A nil-tolerant read on an index-read receiver the inference left
poly now takes `[]?`, excluding a boxed receiver (whose `[]?` does not exist).
Manifest delta is 6 programs: `test_boxed_container_read_at` DIFF→PASS, four
baselined PASSes intact, one BUILDFAIL unchanged. A conditional `sp_autosplat`
helper for `test_block_autosplat` was measured and reverted (it made the params
nilable and broke nine baselined PASSes). Expected at HEAD: **PASS 1,142**,
DIFF 59, BUILDFAIL 313, REFUSED 6,423.
Status (iteration 269): **Self-returning iterators on a Range/Hash answer the receiver (4 PASS).**
The emitter's `tap` wrap claimed only an Array/Hash receiver, so a Range block
iterator answered Crystal's nil (the analyzer's native path) or the materialized
member Array (the synthesized `recv.to_a.<iter>` path). The wrap now claims a
Range receiver, and for the synthesized `to_a` hop (marked `made_to_a`) taps the
INNER Range/Hash receiver. Manifest delta is 8 programs; a targeted run over
exactly those gains four (`test_range_each_slice_returns_receiver`,
`test_range_each_slice_answers_receiver`, `test_hash_each_entry_literal`
DIFF→PASS and `test_range_step_block_value` REFUSED→PASS) with three baselined
PASSes intact and one unchanged DIFF. Expected at HEAD: **PASS 1,141**, DIFF 60,
BUILDFAIL 313, REFUSED 6,423.
Status (iteration 268): **`each_cons` with a short window nil-fills its block parameters
(DIFF→PASS).** `c.each_cons(n) { |q, qr| }` with `n == 1` yields a one-element
window; Ruby nil-fills `qr`, while the plain destructure raised IndexError. The
nil-safe `sp_masgn_at` row (iteration 256) now also covers each_cons when the
window size is not a literal at least as large as the block's arity; the element
is a window Array (never a Tuple), so the helper keeps its element type. Manifest
delta is four programs: `test_each_row_boxed_params` DIFF→PASS plus the three
baselined PASSes that emit an each_cons splat, all verified PASS in a targeted
run. Expected at HEAD: **PASS 1,137**, DIFF 63, BUILDFAIL 313, REFUSED 6,424.
Status (iteration 267): **The `uniq` block row is no longer shape-gapped (BUILDFAIL→PASS).**
`a.uniq { |x, y| x }` over an array of pairs raised "too many block
parameters": Ruby auto-splats each pair, but the `uniq`/`uniq!` array rows
carried the legacy `IRF_GAP_FWD` flag, so `ty_block_yield` hid their
single-element yield and the emitter's splat desugar never fired. Clearing the
flag on the two rows takes the `|__cr_elem| x, y = __cr_elem` row. The flag also
gates the analyzer's boxed-element widening, so `make test` was run (8,240 pass,
0 fail). Manifest delta is two programs: `test_uniq_block_pair_splat`
BUILDFAIL→PASS and `test_uniq_block` (a baselined PASS) re-emitted intact. Two
probes were measured and reverted: `s[i].ord` on a String index read (the two
programs then stop on unrelated build errors — a REFUSED→BUILDFAIL with no PASS)
and a poly `SpStr` global write (stops on the poly boundary). Expected at HEAD:
**PASS 1,136**, DIFF 64, BUILDFAIL 313, REFUSED 6,424.
Status (iteration 266): **Bare `Array.new`/`Hash.new` in a typed global slot (BUILDFAIL→PASS).**
`$wifis = Hash.new` emitted the value-position boxed empty hash
(`Hash(SpValue, SpValue).new`) into a slot the analyzer typed
`Hash(String, String)?`, so the following store could not typecheck. The
empty-container write arm now recognises a no-argument `new` on the `Array`/
`Hash` constant and emits the slot's spelling. Manifest delta is exactly
`test_issue_3205` (BUILDFAIL→PASS); a targeted run over all 16 global programs
reports 9 PASS, 7 BUILDFAIL, no DIFF, no PASS lost. The `$g = +"g"` SpStr-slot
probe was measured and reverted (it stops on the poly boundary: an `SpValue`
argument to a `(SpStr | String)` parameter, and a yielded boxed block parameter
missing the boxed shovel arm). Expected at HEAD: **PASS 1,135**, DIFF 64,
BUILDFAIL 314, REFUSED 6,424.
Status (iteration 265): **Global containers are pinned carriers (4 BUILDFAIL→PASS).** A global
whose slot is a poly container is a naked `Array(SpValue)`/`Hash(String,
SpValue)`, but `cr_recv_pin_kind` did not know it, so an element read of it was
not an SpValue: `$a[0] << "!"` emitted `<<` on an SpValue and a hash store went
through the dispatcher's raw else branch. The pin now answers from the slot
kind, so the boxed shovel (in-place through the SpStr) and the boxed store
apply; a bare empty container written into a concrete slot takes the slot's
spelling, a statement-position K-V hash store is typed, and only a fully poly
hash boxes its keys. `x.class` on a boxed value now goes through a conditional
`sp_class_of_boxed` (the dispatch seam has no `class` arm). Manifest delta is 11
programs; a targeted run over all 16 global programs reports 8 PASS (the four
iteration-264 conversions plus `test_string_array_global_push`,
`test_string_global_array_each_mutation`,
`test_string_global_hash_element_mutation`,
`test_inherited_self_boxed_class`) and 8 BUILDFAIL, no DIFF. Expected at HEAD:
**PASS 1,134**, DIFF 64, BUILDFAIL 315, REFUSED 6,424.
Status (iteration 264): **Global slots pick one type for declaration and write (4
BUILDFAIL→PASS).** The SpGlob declaration fell back to `SpValue` when
`cr_map_type` declined a kind while the write boxed only for `TY_POLY`, so a
poly array/hash or nil slot shipped a raw value into an `SpValue` setter.
`cr_glob_slot_type` now decides in one place (a poly container keeps a concrete
`Array(SpValue)`/`Hash(K, SpValue)`), `cr_scan_globals` unifies every observed
kind, a concrete global read in a condition no longer asserts, and `sp_ident`
unboxes one boxed operand. Manifest delta is 31 programs (16 global ones plus
15 that re-emit `sp_ident`); a targeted run over exactly those keeps all 10
baselined PASSes and adds 4 (`test_global_nil_guard`, `test_global_nil_slot`,
`test_issue_3227_deep_return`, `test_issue_3263`). Expected at HEAD:
**PASS 1,130**, DIFF 64, BUILDFAIL 319, REFUSED 6,424.
Status (iteration 263): **Zero-argument Array set operations (2 REFUSED→PASS).** Ruby's
`Array#difference`/`#intersection` with no other array answer a shallow copy
(duplicates preserved), `#fetch_values` with no keys an empty Array, and
`#union` with no argument a deduped copy. Crystal has none of the four names, so
the no-argument forms now emit `.dup`, `Array(SpValue).new` and `.uniq`, with
`union` gated to the homogeneous scalar kinds (Ruby dedupes with hash/eql?,
Crystal's `uniq` with `==`). Landing it exposed a hidden wrong arm:
`[].sample` raised IndexError where CRuby answers nil, so an empty array
LITERAL now answers `nil`, and `test_crashers_536` passes too. Manifest delta is
exactly the two programs (both REFUSED→PASS); an 87-program subset loses no
PASS. Expected at HEAD: **PASS 1,126**, DIFF 64, BUILDFAIL 323, REFUSED 6,424.
Status (iteration 262): **Float rounding with a runtime ndigits picks the class by value
(DIFF→PASS).** CRuby answers an Integer when ndigits <= 0 and a Float when
> 0, even when the ndigits is a value. A literal was already handled (`.to_i`),
but a non-literal stayed `Float64`, so `round(0)` printed `3.0` and the
scaling form answered `NaN` at `10.0 ** 400 == Inf`. Non-literal calls now
route through conditional `sp_flt_nd_round/ceil/floor/truncate` helpers
returning `Float64 | Int64`; the scale is clamped and an unrepresentable
`ceil` Bignum raises rather than answering 0. Manifest delta three programs:
`test_float_round_truncate_ndigits` DIFF→PASS plus two baselined PASSes that
re-emit the helper unchanged. A 79-program targeted run shows no regressions.
Expected at HEAD: **PASS 1,124**, DIFF 64, BUILDFAIL 323, REFUSED 6,426.
Status (iteration 261): `Dir.glob` `[!...]` classes are negations (DIFF→PASS). CRuby reads
both `[!...]` and `[^...]` as negated classes; Crystal's `Dir.glob` reads `[!x]`
as the SET {`!`, `x`}. The pattern arrives as a value (a method parameter), so
the arm now calls a conditional `sp_glob(pattern)` helper that rewrites a
class-opening `[!` to `[^` (escapes preserved) and then `Dir.glob(...).sort`.
Manifest delta seven programs: `test_dir_glob_patterns` DIFF→PASS, three
baselined PASSes that call `Dir.glob` intact, one DIFF/two BUILDFAILs unchanged.
Expected at HEAD: **PASS 1,123**, DIFF 65, BUILDFAIL 323, REFUSED 6,426.
Status (iteration 260): `class X < BasicObject` is a named refusal (DIFF→REFUSED). The
emitter drops a builtin superclass, so a BasicObject subclass inherits Crystal's
`Object`/`Reference` and `dup`/`object_id`/`is_a?` answer where Ruby's blank
slate raises; Crystal has no blank-slate root, so the shape is refused at the
class header. Eleven programs mention `< BasicObject` (ten already REFUSED);
manifest delta is exactly `test_basicobject_dup_rescued`. Expected at HEAD:
**PASS 1,122**, DIFF 66, BUILDFAIL 323, REFUSED 6,426.
Status (iteration 259): `Hash#count(item)` counts entries (DIFF→PASS). Ruby's
`Enumerable#count(item)` compares with `==` and a Hash's elements are `[key,
value]` Arrays (`{a: 1}.count([:a, 1])` is 1), while Crystal yields Tuples, which
never equal an Array. `count(item)` (no block) on a hash receiver now emits
`sp_hash_count`, which counts entries whose `[key, value]` Array equals the
argument; the `===` predicates were already exact. Manifest delta is one program:
`test_count_uses_equality` DIFF→PASS. Expected at HEAD: **PASS 1,122**, DIFF 67,
BUILDFAIL 323, REFUSED 6,425.
Status (iteration 258): run `20261029-125834` adopted: 1,121 PASS, 0 regressions. The run
over iterations 255–257 gains exactly the two DIFF→PASS conversions measured
there (`test_array_fill_range` for the growing range fill and
`test_next_value_each_slice` for the each_slice short tail), with no losses and
BUILDFAIL/REFUSED unchanged. Both now-stale inventory rows are removed;
`test/crystal_corpus_baseline.txt` is re-baselined; the corpus gate, the
inventory check against the run and the agent gate are green.
Status (iteration 257): no source change; the poly-index MatchData heuristic was probed and
reverted. `test_poly_recv_hash_dup` reads `m[:path_params]` where `m` comes from
the program's own `Router.match`; `cr_expr_may_matchdata` treats any call named
`match` as Regexp#match and emitted `sp_matchdata_get`, which raises at run time.
Teaching it to consult `cr_callee_scope_of_node` (so a program-defined `match`
declines) changed exactly that program, but DIFF→BUILDFAIL: the read then falls
to the ordinary poly index path, whose emitted type is
`(Hash(String, String) | Symbol)` and `Symbol#[]` does not exist. The honest fix
is a boxed index READ dispatcher (hash key / array index / MatchData group), the
mirror of `sp_send_any`; the three narrow heuristics are today's only poly index
forms. Tree unchanged at `3a2aced18`; gate (--fast) green.
Status (iteration 256): `each_slice` short tails nil-fill their block parameters (DIFF→PASS).
The last slice of `each_slice(2)` may be short, and Crystal's `a, b = [5]` raises
IndexError where Ruby gives `b = nil`. The splat row now takes each parameter via
`sp_masgn_at` + `cr_target_all_nil_safe`, but ONLY for the `each_slice` row (the
first cut applied it to every row and regressed four baselined PASSes through
`sp_masgn_at`'s tuple-union type); `cr_window_chain_name` names the window under
a blockless `.map` chain. Manifest delta four programs: one DIFF→PASS
(`test_next_value_each_slice`), one still DIFF, two baselined PASSes intact.
Expected at HEAD: **PASS 1,121**, DIFF 68, BUILDFAIL 323, REFUSED 6,425.
Status (iteration 255): `Array#fill(value, range)` grows the array (DIFF→PASS).
`[1,2,3].fill(9, 0..9)` answers ten 9s in CRuby; the helper clamped every index
to the existing elements, so the array never grew (a one-line DIFF). It now grows
contiguously; a start past the END — which Ruby pads with nil and so needs a
nilable element type — raises instead of silently truncating (the `Array(T?)`
overload that would pad was measured first and does not typecheck: Crystal
unified `T?` with the concrete element type). Manifest delta is eight programs:
`test_array_fill_range` DIFF→PASS, three baselined PASSes that emit the helper
still PASS, four unchanged BUILDFAILs. Its inventory row goes stale.
Expected at HEAD: **PASS 1,120**, DIFF 69, BUILDFAIL 323, REFUSED 6,425.
Status (iteration 254): no source change; the `String#prepend` multi-arg rung was measured and
reverted. The probe (prepend in the SpStr mutator set, paren-transparent
`cr_read_is_spstr`, and a conditionally emitted variadic `SpStr#prepend` reopen)
matched CRuby standalone, but its only manifest delta was one REFUSED→BUILDFAIL
with no PASS (`test_yield_string_mutator_tail`); the other three `prepend`
programs need the frozen-literal model (`"hello".prepend` must raise
FrozenError), an operator-write lowering, or are an Array `prepend` (already
`unshift`). The neighbours were checked too: `include` (4) is top-level
`include M`, which Crystal cannot express by including a `self.`-method module
into Object, and `strip!` (5) is `split`-element mutation, needing the mutable
element (Array(SpStr)) model. Tree unchanged at `a1f76c20d`; gate (--fast) green.
Status (iteration 253): run `20261029-120806` adopted: 1,119 PASS, 0 regressions. The run
over iterations 249–252 gains exactly the five measured PASSes
(`test_unassigned_global_in_and_or` poly-global truthiness;
`test_hash_slice`/`test_hash_except`; `test_hash_to_hash_answers_receiver` and
`test_hash_simple_returns` for `Hash#to_hash`) with no losses, DIFF flat at 70
and BUILDFAIL flat at 323. `test/crystal_corpus_baseline.txt` is re-baselined;
the corpus gate, the inventory check against the run and the agent gate are
green.
Status (iteration 252): `Hash#to_hash` answers the receiver (+2 PASS). Ruby's `to_hash` is
the identity (`h.to_hash.equal?(h)`, and a write through the answer is visible),
and Crystal has no `Hash#to_hash`; it now takes the same identity rule as
`Hash#to_h` (iteration 212). Manifest delta is two baselined REFUSED programs —
`test_hash_to_hash_answers_receiver` and `test_hash_simple_returns` (which had
become a BUILDFAIL on this call) — both PASS. Expected at HEAD: **PASS 1,119**,
DIFF 70, BUILDFAIL 323, REFUSED 6,425.
Status (iteration 251): `Hash#slice`/`#except` translate (+2 PASS). Found by re-surveying
the refusal frontier (2,097 sole-obstacle programs) after the build-fail tail was
exhausted: both hash methods had no Crystal form. They lower to
`sp_hash_slice`/`sp_hash_except`, which pick with `sp_eql` (Ruby's eql?+hash, so
`{1 => "i"}.slice(1.0)` is empty), slice in ARGUMENT order with missing keys
skipped, except in the receiver's order. Manifest delta is three baselined
REFUSED programs: `test_hash_slice` and `test_hash_except` PASS,
`test_hash_simple_returns` becomes a BUILDFAIL (it also needs `Hash#to_hash`).
Expected at HEAD: **PASS 1,117**, DIFF 70, BUILDFAIL 324, REFUSED 6,426.
Status (iteration 250): no source change; three BUILDFAIL-tail probes were measured and
reverted. (1) Block auto-splat for `reject { |a, b| }` has no narrow predicate
(the receiver is a poly block parameter, so the element type is unknown; the
general form regressed six PASSes at 183). (2) A refusal for an index store into
a String element (`rows[r][c] = v`) refused FOUR baselined PASSes. (3) A refusal
for `sp_send_any` given an Array (the boxing pin and the analyzer disagree)
refused TEN baselined PASSes; those programs also need Ruby's error classes.
The tree stays at iteration 249's green commit (`39c03cfca`); no PASS/DIFF/
BUILDFAIL row moved.
Status (iteration 249): poly global truthiness landed: `test_unassigned_global_in_and_or` is a
PASS (+1). Three measured fixes: the SpGlob accessor for an uppercase global
goes through `cr_glob_member` (`g_DEBUG`), so Crystal no longer rejects
`def self.DEBUG`; `cr_emit_cond` unwraps a single-statement parenthesised
condition body and asks `.truthy?` when an operand is a boxed local or a POLY
global (a boxed nil is truthy in Crystal); and Ruby's `$DEBUG`/`$VERBOSE` slots
initialize to **false** (not nil — an unset *user* global stays nil). Manifest
delta is two programs (one REFUSED→PASS, one CHANGED with no status change).
Expected at HEAD: **PASS 1,115**, DIFF 70, BUILDFAIL 323, REFUSED 6,429.
Status (iteration 248): run `20261029-104723` adopted: 1,114 PASS, 0 regressions. The run
over iterations 244–247 moves exactly the measured set — twelve
BUILDFAIL→REFUSED conversions (the union-receiver `sub`/`gsub`/`slice` and
`eql?`/`equal?` families, the uppercase method/global names, and the boxed
`Hash#key?`) and nothing else, so PASS/DIFF hold at 1,114/70 and BUILDFAIL falls
338→323. `test/crystal_corpus_baseline.txt` is re-baselined; the corpus gate, the
inventory check against the run and the agent gate are green.
**Tooling note:** one `crystal_agent_gate.sh` run reported three ledger cases as
"emitted Crystal does not compile" (`safe_nav_nilable_ivar`,
`conditional_ivar_is_nilable`, `exist_to_exists`) and the very next run passed
with the same tree — a transient parallel-build/cache flake, not a code
regression. Re-run before reverting on a ledger failure.
Status (iteration 247): `Hash#key?` on a boxed value is refused (1 BUILDFAIL→REFUSED, no PASS
change). Crystal spells only `has_key?`, and the dispatch seam has no `key?`
arm, so `g = options[group]; g.key?(key)` shipped a build error. Three probes
were measured and reverted this iteration: the poly-global truthiness rung (the
`g_DEBUG` rename builds, but `$DEBUG` is only READ, so the analyzer records a
concrete `Nil?` slot — not poly — and the condition is already Crystal's own
truthiness; it needs the slot type to come from the uses), a `size`/`length`
refusal keyed on the boxed flag (refused 13 baselined PASSes), and an
`Array#eql?` refusal behind the `sp_eql` arm (the failing programs never reach
it). Expected at HEAD: **PASS 1,114**, DIFF 70, BUILDFAIL 323, REFUSED 6,430.
Status (iteration 246): `eql?`/`equal?` on a union receiver are refused (2 BUILDFAIL→REFUSED,
no PASS change). `sp_eql` is generic and would answer for a union — widening
the arm builds `test_boxed_range_eq_float_range`, but it then DIVERGES on
`[r, f].uniq.size` and `h[(1.0..10.0)]` (Ruby compares container elements and
hash keys with `eql?`+hash, Crystal's containers with `==`; the same wall
iteration 197 hit). That translation was reverted; the union shape is refused by
name instead. Manifest delta is exactly the two `Int64 | Range` programs.
Expected at HEAD: **PASS 1,114**, DIFF 70, BUILDFAIL 324, REFUSED 6,429.
Status (iteration 245): method and global names Crystal cannot spell are refused
(2 BUILDFAIL→REFUSED, no PASS change). An uppercase `def` is a Crystal parse
error (the name is a CONSTANT there), and an uppercase global would need a
`def self.DEBUG` accessor — so `cr_emit_method` refuses the former and
`cr_glob_spellable` the latter (`$DEBUG` then takes the ordinary "the global
variable" refusal). Mangling the accessor to `g_DEBUG` was measured and
reverted: it builds but DIVERGES on `backtrace && $DEBUG` (a boxed nil is
truthy in Crystal), which also exposed that a poly global read's truthiness never
reaches the `&&` lowering — recorded as the next thread. Expected at HEAD:
**PASS 1,114**, DIFF 70, BUILDFAIL 326, REFUSED 6,427.
Status (iteration 244): `sub`/`gsub`/`slice` on a union receiver are named refusals
(7 BUILDFAIL→REFUSED, no PASS change). `cr_value_emitted_union` misses call
results the analyzer types poly, which is where these build errors live: a hash
read (`options.fetch(:protocol, "http")`, whose Crystal result is the hash's
value union) and `Exception#message` (`String?` in Crystal). The refusal family
now also covers `fetch`/`[]`/`dig` of a poly hash and `message` on an exception,
and drops `cr_any_method_named` for these arms (a program may define
`def self.sub` beside an unrelated String receiver). Measured in three cuts (1 →
3 → 7 programs); manifest delta is exactly seven programs, all BUILDFAIL→REFUSED.
Expected at HEAD: **PASS 1,114**, DIFF 70, BUILDFAIL 328, REFUSED 6,425.
Status (iteration 243): run `20261029-094407` adopted: 1,114 PASS, 0 regressions. The run
over iterations 239–242 gains exactly the measured sets — +1 PASS (the widened
object-array gap store, `test_user_eq_on_nil_slot`) and four named refusals
(`test_string_to_s_store_boxed_local` frozen-state, plus the three
`String#split`-on-a-union programs) — with no DIFF or BUILDFAIL left over. Both
stale inventory rows (`test_user_eq_on_nil_slot`,
`test_string_to_s_store_boxed_local`) are removed; the corpus gate, the
inventory check against the run and the agent gate are green.
`test/crystal_corpus_baseline.txt` is re-baselined (7,939 rows).
Status (iteration 242): `frozen?`/`freeze` on a boxed value is a named refusal (DIFF→REFUSED,
no PASS change). `h["k"].frozen?` on a hash of SpValues lowered to
`sp_send_any(..., "frozen?")`, whose arm table has no `frozen?`, so the program
raised ArgumentError at run time. Ruby's frozen state (`nil.to_s` frozen, a
String's `to_s` not) is the parked value model, and folding it to false would be
wrong for exactly what the program pins; the per-type table already refuses it
for a concrete receiver, so the boxed-dispatch seam now refuses too. Manifest
delta is exactly `test_string_to_s_store_boxed_local`; its inventory row goes
stale. Expected at HEAD: **PASS 1,114**, DIFF 70, BUILDFAIL 335, REFUSED 6,418.
Status (iteration 241): `String#split` on an emitted union receiver is a named refusal
(3 BUILDFAIL→REFUSED, no PASS change). The largest build-fail cluster
(`undefined method 'split' for Int64` on `(Int64 | String)`) has no Crystal form
— the arm without a String has no `split`, and Ruby raises `NoMethodError` there.
The predicate is `cr_value_emitted_union` plus `!cr_any_method_named("split")`:
keying on `TY_POLY` alone refused FOUR baselined PASSes, because a block
parameter the analyzer calls poly is emitted as a plain `String`
(`test_issue_3164`). Manifest delta is exactly the three cluster programs.
Expected at HEAD: **PASS 1,114**, DIFF 71, BUILDFAIL 335, REFUSED 6,417.
Status (iteration 240): object-array gap stores now widen, so `test_user_eq_on_nil_slot` is a
PASS (DIFF→PASS). Three pieces: the gap scan and the declaration fall back to
the LOCAL's `TY_OBJ_ARRAY` when the literal is `TY_POLY_ARRAY` (so `[Tag.new(1)]
of Tag?` + `sp_arr_gap_store`); `cr_gap_read_ok` accepts equality operands
(`==`/`!=`/`===`) and a `case ... when a[i]` (the `[]` node's parent is a
`WhenNode`); and `cr_emit_operand_nn` no longer asserts a nilable operand for
`==`/`!=`/`===` (Ruby raises only for ordering — `nil == x` is false). Manifest
delta is three programs (two changed, one new); measured **+1 PASS**, 0 lost, no
DIFF. Expected at HEAD: **PASS 1,114**, DIFF 71, BUILDFAIL 338, REFUSED 6,414.
Status (iteration 239): an object-array gap store is a named refusal (DIFF→REFUSED, no PASS
change). `a = [Tag.new(1)]; a[2] = Tag.new(4)` compiled and then raised
Crystal's `IndexError` where Ruby pads the hole; the widening pre-pass skipped
the local because it reads the LITERAL's `TY_POLY_ARRAY` type rather than the
local's `TY_OBJ_ARRAY`, so the element type was never widened. The scalar rule
from iteration 227 now covers object arrays too (pinned/boxed arrays excluded —
their store already grows through `sp_arr_idx_store`), so the program is refused
at the line. Manifest delta is exactly that one program; the inventory row goes
stale and must be removed at the next adoption. Expected at HEAD: **PASS
1,113**, DIFF 71, BUILDFAIL 338, REFUSED 6,415.
Status (iteration 238): run `20261029-083528` adopted: 1,113 PASS, 0 regressions. The run
over iterations 233–237 gains exactly the measured rungs: 14 PASS (9
REFUSED→PASS, 5 BUILDFAIL→PASS), no losses, three REFUSED→BUILDFAIL
(`test_boxed_time_round_ctime`, `test_bundle_misc_c_34`,
`test_nil_time_return_narrow_logic`) and three new DIFFs, now inventoried
(`test_time_year_zero_padded` time-range, `test_string_to_s_store_boxed_local`
frozen-state, `test_user_eq_on_nil_slot` nil-extension — all structural).
`test/crystal_corpus_baseline.txt` is re-baselined (7,939 rows); the corpus
gate, the inventory check against the run and the agent gate are all green.
Status (iteration 237): a user class keeps its own `upcase`/`downcase`/`capitalize`/`swapcase`
under a poly receiver (+1 PASS).** The zero-argument case-op dispatch had only
a `String` arm, so `either(Shout.new)` raised where the program defines
`Shout#upcase`; one overload per user class is now appended with arms for the
names that class defines. Manifest delta is exactly one program
(`test_toplevel_def_private_on_object` BUILDFAIL→PASS). Expected at HEAD:
**PASS 1,112**, DIFF 73, BUILDFAIL 335, REFUSED 6,417.
Status (iteration 236): a masgn over a union of array types no longer loses its
elements (+1 PASS).** `a, b = cond ? [0, s] : [1, nil]` makes Crystal type the
RHS as a union of array types, which matched neither generic `sp_masgn_at`
overload, so the scalar fallback answered nil for every index past 0; it now
dispatches on `is_a?(Indexable)`. The target's `.not_nil!` is also skipped when
the only read
is the value of a `next` under a predicate iterator (truthiness). Manifest
delta 22 programs (1 NEW-EMIT, 21 CHANGED); +1 PASS
(`test_ewi_map_next_boxed_value`), 0 lost, no DIFF. Expected at HEAD:
**PASS 1,111**, DIFF 73, BUILDFAIL 336, REFUSED 6,417.
Status (iteration 235): the fixed Time renderings translate: `iso8601`/`xmlschema`/`asctime`/
`ctime`/`httpdate`/`rfc2822` (+2 PASS). Each is one probe-verified rendering;
`to_rfc3339` was rejected because it converts the instant to UTC, and
`rfc2822` needs `-0000` for a UTC instant where `%z` says `+0000`. A non-Integer
fraction count and an argument to the zero-argument forms are named refusals.
Manifest delta is three programs, all NEW-EMIT: `test_time_asctime` and
`test_time_xmlschema` REFUSED→PASS, `test_boxed_time_round_ctime`
REFUSED→BUILDFAIL. Open edge: under `TZ=UTC` a *local* Time answers `+00:00`
in CRuby (not `utc?`) where the helper's `t.utc?` says `Z`; Crystal's
`to_local` under `TZ=UTC` is `Time::Location::UTC`, so the distinction needs a
construction-site fact (the corpus host is PDT, `tz=-`). Expected at HEAD:
**PASS 1,110**, DIFF 73, BUILDFAIL 337, REFUSED 6,417.
Status (iteration 234): nil-argument parameter widening: a parameter a call
site passes a literal `nil` to is annotated `T?` (+9 PASS).** The analyzer
marks only the Int/Float nil bit, so a `String`/user-class parameter stayed
`String` and the
`up(nil)` call could not compile. A pre-pass (same call-site resolution as the
SpStr parameter scanner, plus a constant-receiver match for `M.maybe(nil)`)
marks those parameters; `cr_emit_param_ann` emits `T?` (`(A | B)?` for a
union). The 23-program affected set measures **+9 PASS**, 0 lost, 4
BUILDFAIL→DIFF (each crashes on an unrelated runtime gap the build error hid —
`sp_send_any` `frozen?`, a boxed `next`, `sp_case_op0` on a user object,
Crystal's `time.cr` startup; inventory them at the next full run) and 1
REFUSED→BUILDFAIL (read before assignment). Expected at HEAD: **PASS 1,108**,
DIFF 73, BUILDFAIL 336, REFUSED 6,420.
Status (iteration 233): `Time#strftime` rewrites a literal format whose every
directive is
probe-verified; `Time#inspect` renders CRuby's spelling (+1 PASS).** Crystal's
`Time#to_s(format)` agrees byte for byte on the plain directives, but it inverts
`%p`/`%P`, has no `%U %W %v %Q %+ %:::z`, only `-`/`^` flags on a few letters and
only `3/6/9` on `%N`; a literal format with any other directive (or a
non-literal one) keeps the named refusal, so no differing directive can be
emitted. A conditional `sp_time_inspect` fixes the latent `…Z`/`+09:00`/nine-digit
fraction spelling. Measured over all 206 `Time` programs: **+1 PASS**
(`test_time_strftime_epoch_zone`), 0 lost, 8 REFUSED→BUILDFAIL (the
nil-argument parameter-widening gap behind the nil-time family, plus
`Time#iso8601`) and 1 REFUSED→DIFF (`test_time_year_zero_padded`, which builds
`Time.utc(10000, …)`; Crystal's `Time` stops at 9,999 — structural, inventory it
at the next full run). Manifest delta is exactly those ten programs, no changed
hashes. Expected at HEAD: **PASS 1,100**, DIFF 70, BUILDFAIL 350, REFUSED 6,417.
Status (iteration 232): widened-hash `merge!`/`update` is a named refusal
(3 BUILDFAIL->REFUSED); `sp_arr_delete` now yields its object.** Ruby widens a
Hash on merge,
while Crystal's `Hash(K, V)` is invariant, so merging a non-empty literal into a
widened hash (a poly-hash parameter or any `TY_POLY_POLY_HASH` receiver) cannot
type check; the empty-literal `sp_merge_empty` path and the block form are
untouched. Measured over all 60 merge programs: exactly the three cluster
programs convert, no PASS change (a first cut keyed only on parameters caught
one of the three). `found ? last : yield obj` fixes the delete-block helper
(Ruby yields the missing object); it changes no status at HEAD because the one
program it aims at is already refused at its array-gap store, but it retires
the "too many block parameters" cluster. Expected at HEAD: **PASS 1,099**,
DIFF 69, BUILDFAIL 342, REFUSED 6,427.
Status (iteration 231): `end[...]` (an index read on a `do ... end` block call) is now a
named refusal (4 BUILDFAIL->REFUSED, 0 regressions).** The trap is the
`expecting token ')'` cluster: Crystal cannot parse `end[`, and parenthesizing
was measured to build divergent programs (Float#round's sign, a hang).
Iteration 219's attempt keyed on `cr_node_is_blockcall` at the top of
`cr_emit_index_call` and matched 56 emitted programs (four baselined PASS),
because that entry point also serves the poly-slice/at/slice/string paths that
never emit brackets; the refusal now sits immediately before the bracket is
written. Manifest delta is exactly four NOW-REFUSED (the three trap programs +
`test_block_local_widens_map_result`), no CHANGED, no NEW-EMIT. Expected at
HEAD: **PASS 1,099**, DIFF 69, BUILDFAIL 345, REFUSED 6,424.
Status (iteration 230): no source change; three cheap-tail probes are blocked by deeper
gaps.** (1) `String#codepoints` (block form via `tap` + `each_codepoint`, and a
`.to_s` bridge for SpStr) is blocked by `"é".b` -- it needs `String#b`/the
encoding model -- and by the `.bytes` element type. (2) `String#bytes` ->
`.map(&.to_i64)` is exact (probed) but status-neutral over all 149 users, and
the one program it looked aimed at refuses earlier on an Int32/Int64 yield.
(3) `String#to_sym`/`#intern` (67 REFUSED programs) has no Crystal spelling at
all -- a dynamic-symbol interning table is a value model. All reverted; the
tree is at the iteration-229 state. Expected at HEAD: **PASS 1,099**, DIFF 69,
BUILDFAIL 342, REFUSED 6,427 (after the end[ and merge conversions). The
next rungs are value-model work: the
boxed-parameter/union-receiver path, a string encoding model, or dynamic
symbols.
Status (iteration 229): `Array#delete_at` answers nil past the end; `insert(i)` with no
values is a no-op (+1 PASS).** Crystal's `delete_at` raises IndexError for an
out-of-range index (Ruby answers nil) and has no `delete_at?`, so a gated
`sp_arr_delete_at` clamps to nil; Ruby's `insert(i)` with no values answers the
receiver unchanged and does not validate the index (probed: `[1,2].insert(-9)`
-> `[1,2]`), so the arm emits the receiver. Measured over all 118 programs
mentioning either: **+1 PASS** (`test_class_name_collision_across_modules`),
one REFUSED->BUILDFAIL (`test_issue_3298` advances to an unrelated SpStr-in-
array gap), 0 lost, 0 new DIFF. Expected at HEAD: **PASS 1,099**, DIFF 69,
BUILDFAIL 349, REFUSED 6,420.
Status (iteration 228): run `20261029-034353` rejected -- its 21 BUILDTIMEOUTs are load,
not code.** The run reported 1,078 PASS with 14 `PASS -> BUILDTIMEOUT`
regressions. Built the same programs with the pre-224 worktree and the current
emitter: 11.7/15.1/11.3/13.9 s vs 12.6/16.3/12.1/13.9 s, against a 300 s
runner budget, and the chunk helper adds ~2 s to its own three programs. A
quiet re-run of all 21 timed-out programs (3 jobs, 600 s budget) gives 20 PASS
+ 1 DIFF, and that DIFF is a baseline DIFF -- all 14 regressions pass. The run
overlapped with this loop's own parallel subset builds on a host already
holding a 76 GB process. **The baseline is NOT re-baselined**: the 1,090 set
from `20261029-014342` stands; expected at the next clean run is **1,098
PASS**, 69 DIFF, 2 EXITDIFF, 348 BUILDFAIL, 6,422 REFUSED. Keep loop subset
runs at 2-3 jobs while a driver run may be in flight.
Status (iteration 227): `Enumerable#chunk` materialized with `.to_a`
translates (+3 PASS).
Ruby's chunk groups consecutive elements under the block's key and DROPS
elements whose key is nil; the gated `sp_chunk` helper builds an Array of
{key, members} Tuples (the runtime renders a Tuple like Ruby's Array). Only the
`.to_a` shape is translated; a bare chunk keeps its Enumerator refusal.
Measured over all 17 programs mentioning .chunk: +3 PASS
(`test_array_slice_when_chunk`, `test_chunk_first_class`,
`test_chunk_slice_float`), 0 lost, 0 new DIFF. The same iteration refuses an
Array gap store (`a[3] = 5` on a 2-element scalar array) whose reads cannot
carry the nil Ruby pads with -- the `cr_scan_gap_arrays` pre-pass only widens
nil-tolerant locals, and the raw store crashed. That converts 3 BUILDFAILs to
named refusals and one DIFF (`test_int_elem_operand_order`; its inventory row
goes stale at the next re-baseline). The first cut was too broad and refused
two baselined-PASS object-array programs; narrowed to scalar array kinds.
Expected at HEAD: **PASS 1,098**, DIFF 69, BUILDFAIL 348, REFUSED 6,422.
Status (iteration 226): Structs render as Ruby's `#<struct ...>` (+1 PASS).
A generated Struct printed through Crystal's default `Object#inspect`
(`#<Point:0x... @x=1, @y=2>`) where Ruby prints `#<struct Point x=1, y=2>`, so
every `p`/`puts`/`to_s`/`inspect` of a struct was wrong (latent: no currently
emitted struct program prints one). The Struct emitter now generates
`inspect(io)`/`to_s(io)` in Ruby's spelling with each member's inspect, and
`Kernel#display` (to_s to stdout, nil) is emitted for non-object receivers and
generated Struct classes only -- an arbitrary user object keeps its refusal,
since Ruby's default `Object#to_s` embeds an address. Measured over all 402
programs mentioning Struct.new or display: **+1 PASS**
(`test_struct_display_to_s`), 0 lost, 0 new DIFF; manifest 39 CHANGED (every
emitted struct program gains the rendering) + one NEW-EMIT. Expected at HEAD:
**PASS 1,095**, DIFF 70, BUILDFAIL 351, REFUSED 6,421.
Status (iteration 225): `between?` (String/Symbol) and `Symbol#clamp`
translate (+2 PASS).
Crystal has no `between?` at all, and its `Comparable#clamp` does not raise
when min > max (Ruby raises "min argument must be less than or equal to max
argument"). Gated helpers reproduce both, including Ruby's exact
"comparison of String with 99 failed" text; a bound whose static type is a
union keeps the refusal (it may be a comparable String at run time). Measured
over all 75 programs mentioning between?/clamp: **+2 PASS**
(`test_matchdata_value_varargs_symstr`, `test_symbol_clamp`), 0 lost, 0 new
DIFF; manifest exactly two NEW-EMIT. Expected at HEAD: **PASS 1,094**,
DIFF 70, BUILDFAIL 351, REFUSED 6,422.
Status (iteration 224): `String#partition`/`#rpartition` translate (+2 PASS).
Crystal answers the same values as a Tuple; Ruby answers an Array, which
matters for `.inspect`, `puts` and `.class` (a plain allowlist measured 1
REFUSED->DIFF). The arm emits `recv.partition(...).to_a` for String/StrBuf with
a String/Regexp separator and for an Array with a block; a non-static receiver
keeps the refusal. Measured over all 31 programs mentioning them: **+2 PASS**
(`test_string_partition_regex_and_puts`, `test_string_rpartition_regex`), 2
REFUSED->BUILDFAIL (unrelated next gaps: an Int32/Int64 yield and a poly
`(Int64 | String)` receiver), 0 lost, 0 new DIFF. An early poly refusal was
reverted: it refused a baselined-PASS program. Expected at HEAD: **PASS
1,092**, DIFF 70, BUILDFAIL 351, REFUSED 6,424.
Status (iteration 223): full run `20261029-014342` adopted: 1,090 PASS,
0 regressions.
The run over iterations 218-222 gains exactly the three measured rungs:
`String#swapcase`/`delete_prefix`/`delete_suffix` (+2), `Object#object_id`
(+3) and `String#oct` (+2). No new DIFF and no new BUILDFAIL (still 349: nine
clusters of 3 plus singletons, all type-model), so the boxed-parameter /
union-receiver path is still the next structural rung.
Status (iteration 222): `String#oct` translates (+2 PASS).
CRuby's oct is a lenient base-8 parse with prefix auto-detection (0x/0b/0o/0d,
or a leading 0 staying octal), a sign before the prefix, underscore separators
between digits, and 0 when no digits parse -- probed exhaustively. The gated
`sp_str_oct` helper accumulates in Int128 and uses a `case` range (Crystal
rejects `if ... then` in expression position; caught by building the two
programs first). Measured over all 6 programs mentioning `.oct`: **+2 PASS**
(`test_string_oct_parse`, `test_str_oct_prefix`), 0 lost, 0 new DIFF.
Manifest: two NEW-EMIT. Expected at HEAD: **PASS 1,090**, DIFF 70,
BUILDFAIL 349, REFUSED 6,428.
Status (iteration 221): `Object#object_id` translates (+3 PASS).
Crystal defines `object_id` only for reference types, so the scalars need a
per-kind helper: CRuby's fixed nil/true/false ids (4/20/0), the tagged 2n+1 for
an Integer (42 -> 85), a wrapping hash for Float/Symbol (a plain `.to_i64`
raised OverflowError on a symbol whose hash exceeds Int64::MAX -- caught in the
first measurement) and the object identity for reference types. Measured over
all 27 programs mentioning it: **+3 PASS** (`test_array_object_id`,
`test_object_id_basic`, `test_object_id_nil_true`), 0 lost, 0 new DIFF; the
one baselined-PASS program still passes. Manifest: three NEW-EMIT. Expected at
HEAD: **PASS 1,088**, DIFF 70, BUILDFAIL 349, REFUSED 6,430.
Status (iteration 220): `String#swapcase` and `delete_prefix`/`delete_suffix`
translate
(+2 PASS).**
Crystal's Char case predicates are Unicode-aware and match Ruby on the corpus's
cases (probed, including the Latin-1/Latin-Extended ranges and the `ss`
behaviour), so `swapcase` is a gated `sp_str_swapcase` helper; the option
forms (`swapcase(:turkic, ...)`) stay refused. Ruby's
`delete_prefix`/`delete_suffix` are Crystal's `lchop`/`rchop` (probed: a
non-matching affix, an empty affix and an empty receiver all agree) and are
translated for a String receiver with a String argument. Measured over all 42
programs mentioning them: **+2 PASS** (`test_unicode_case_latin1`,
`test_string_case_delete_affix`), 0 lost, 0 new DIFF; manifest: exactly those
two NEW-EMIT. Expected at HEAD: **PASS 1,085**, DIFF 70, BUILDFAIL 349,
REFUSED 6,433.
Status (iteration 219): no source change; two boxed-parameter probes
reverted.
The 349 BUILDFAILs are all type-model boundaries now. (1) A named refusal for
an index read on a `do ... end` block call (3 programs, the
`expecting token ')'` cluster) matched 56 emitted programs including FOUR
baselined PASS, so the predicate is not the emitter's real do/end decision --
reverted. (2) Annotating a boxed poly parameter as `SpValue` (the
`sp_send_any` cluster) needs the staged `CR_POLY_BOXED`/`CR_POLY_DISPATCH`
callee-body work, not one annotation branch -- reverted. Both clusters sit on
the same missing piece: the boxed-parameter/union-receiver path, which is the
largest lever left (~15 build errors plus the poly-boundary IO trio) and
should be built and measured as one rung. Counts unchanged: **PASS 1,083**,
DIFF 70, BUILDFAIL 349, REFUSED 6,435.
Status (iteration 218): full run `20261029-001644` adopted: 1,083 PASS,
0 regressions.
The run over iterations 214-217 gains exactly the measured rungs: 6
BUILDFAIL->PASS (three IO globals, two IO surface, one `nil.to_h`) and 3
BUILDFAIL->REFUSED (`$stdin.eof?` and the two IO-global reassignment tests).
No new DIFF; the 70 DIFFs stay classified and the inventory has no stale row.
The build-error tail is now nine clusters of 3 plus singletons, all type-model
boundaries (boxed stores, unions, `sp_send_any` boxing, `e.message`'s
`String?`), so the next rung must be a type-model change, not a name table.
Status (iteration 217): no source change; three candidates measured and
reverted.
(1) `Regexp` -> `Regex`: `x.is_a?(Regexp)` and a CRuby-conformant
`Regexp.escape` helper were implemented (Crystal's Regex.escape differs on a
literal newline and `#`), but over all 177 programs mentioning `Regexp` there
was no status and no emission change -- they refuse earlier at `Regexp.new`.
(2) `String#bytes` -> `.map(&.to_i64)` is exact (probed) but over 149 programs
changed no status and churned ~15 passing emissions. (3) `Struct#to_h { }`
needs a generated block-taking overload, not a call arm. Expected counts
unchanged: **PASS 1,083**, DIFF 70, BUILDFAIL 352, REFUSED 6,432.
Status (iteration 216): `nil.to_h`/`nil.to_a` answer empty containers
(+1 PASS).
Ruby's NilClass answers `{}`/`[]`; Crystal's Nil has neither. The arm emits the
backend's boxed empty container (the untyped `{}`/`[]` spelling). Measured over
the 9 programs using them: +1 PASS (`test_issue_3040`), 0 lost, no new DIFF.
Two larger rungs were measured and reverted: `include Comparable` ->
`Comparable(T)` (the biggest class-body refusal family; +6 PASS but 3
REFUSED->DIFF, because Crystal's typed `==`/`<=>` cannot compare against nil or
a sibling class like Ruby's dynamic comparison -- `sp_cmp_any` exists for
exactly that), and `Array#delete(obj) { |v| }` yielding `obj` (correct, but the
one program it unblocks then hits the array-gap family). Expected at HEAD:
**PASS 1,083**, DIFF 70, BUILDFAIL 352, REFUSED 6,432.
Status (iteration 215): the IO surface on STDOUT/STDERR/STDIN translates
(+2 PASS).
`IO#write` takes any object (Ruby runs `to_s`) and several arguments; `fileno`
is Crystal's `fd`; `sync` is `sync?`; `sync=` takes truthiness; `eof?` has no
non-consuming Crystal form and is now a named refusal. The write arm also fires
for the three globals/constants via `cr_recv_is_io_const`. Measured over the 74
programs mentioning the globals: **+2 PASS** this rung
(`test_io_handle_value_surface`, `test_io_write_stdout_stderr`; 5 total with
214's three), 3 BUILDFAIL->REFUSED, 0 lost, 0 new DIFF. Three IO BUILDFAILs
remain at the poly boundary. `Exception#message` -> `.not_nil!` was measured and
reverted (3 BUILDFAIL->DIFF on error-message text, 0 PASS). Expected at HEAD:
**PASS 1,082**, DIFF 70, BUILDFAIL 353, REFUSED 6,432.
Status (iteration 214): `$stdout`/`$stderr`/`$stdin` are Crystal's IO constants
(+3 PASS).
The 204 globals rung typed every identifier-shaped `$name` as an `SpGlob`
property, so the three IO globals became `SpValue`s and every method on them
was a build error (`SpGlob.stdout.not_nil!.puts(...)` — the previous run's
largest cluster). They are now skipped by the global scan (no dead property),
read as `STDOUT`/`STDERR`/`STDIN`, and an assignment to one keeps a named
refusal (Ruby redirects the IO global; Crystal's constants cannot). Measured
over all 74 programs mentioning them: **+3 PASS**
(`test_if_else_void_branch_value`, `test_kernel_puts_nul`,
`test_std_streams_not_reassigned`), 2 BUILDFAIL->REFUSED, 0 lost, 0 new DIFF.
Expected at HEAD: **PASS 1,080**, DIFF 70, BUILDFAIL 356, REFUSED 6,431.
Status (iteration 213): full run `20261028-223623` adopted: 1,077 PASS,
0 regressions.
The driver's run over iterations 207–212 gains 29 PASS over the 1,047 baseline
(28 REFUSED→PASS, 1 DIFF→PASS `test_poly_is_a`) and loses none. It also shows
the cost of unblocking: **38 REFUSED→BUILDFAIL** conversions whose next obstacle
is a build error, so M3's row count rose 322→358; they are the next block of
work. `test/crystal_corpus_baseline.txt` was re-baselined from the run (7,939
rows) and `test_poly_is_a`'s stale inventory row removed (70 DIFFs, all
classified). `crystal_corpus_gate.sh` PASS, `crystal_diff_inventory.sh` PASS.
Status (iteration 212): non-UTF-8 string literals now emit valid Crystal
(+3 PASS).
A Ruby literal holding a byte that is not valid UTF-8 (`"\xff"`) was written
into the `.cr` verbatim, so Crystal rejected the whole file before compiling.
`cr_emit_escaped` now validates the slice and escapes every high byte as
`\xNN` when it is not valid UTF-8 (Crystal decodes it back to the same byte);
a valid slice is copied exactly as before, so no emitted program changes text
(the manifest shows only the 4 affected programs, no CHANGED rows). `scrub`
(probed against CRuby over invalid bytes and the default U+FFFD),
`Hash#to_h` (identity) and `Array#prepend` -> `unshift` landed with it.
Measured over all 180 programs mentioning `.codepoints`/`.scrub`/`.prepend`/
`.to_h`: **+3 PASS** (`test_string_scrub`, `test_regexp_sub_gsub_realloc`,
`test_hash_to_h_identity`), 0 lost, 0 new DIFF, one REFUSED->BUILDFAIL
(`test_to_h_on_boxed_hash`, which stops on the poly `to_h`/`merge` union; the
nil branch was tried and reverted). `codepoints` and `cycle` were measured and
dropped (they only convert REFUSED->BUILDFAIL on other gaps). Expected at HEAD:
**PASS 1,071**, DIFF 70, BUILDFAIL 320, REFUSED 6,481.
Status (iteration 211): `kind_of?`/`fail`/`one?` + `is_a?` constant folds
(+6 PASS).
`kind_of?` is `is_a?` and `fail` is `raise` under other names; `one?` was
missing from the allowlist. Adding them exposed a pre-existing `is_a?` bug
family, now fixed by folding the constant: `Object`/`BasicObject` -> `true`,
`TrueClass`/`FalseClass` -> `== true`/`false`, `Numeric` -> Crystal's
`Number` (Crystal has no `Numeric`). `Hash#merge` with no argument emits
`.dup`; `Hash#slice` and `chr` on a receiver whose class is not static get
named refusals instead of build errors. Measured: 212-program family subset
+5 PASS; 816-program wide subset 3 more REFUSED->PASS and DIFF->PASS
`test_poly_is_a`, 0 PASS lost, 0 new DIFF. **+6 PASS total, DIFF 71 -> 70.**
`String#getbyte` was measured and dropped (no PASS, both programs stop on
unrelated gaps). Expected at HEAD: **PASS 1,068**, DIFF 70, BUILDFAIL 319,
REFUSED 6,484. `test_poly_is_a`'s inventory row must be removed at the next
re-baseline.
Status (iteration 210): `!~` allowlist (+3 PASS).
It was a stale half of the `=~` allowlist entry: Crystal 1.21 has `String#!~`,
`Regexp#!~` and `Object#!~` (`!(self =~ other)`, honouring a program's own
`=~`), all answering Ruby's `Bool`. One allowlist entry emits `recv.!~(arg)`.
Measured over all 22 corpus programs mentioning `!~`: +3 PASS
(`test_issue_3019`, `test_not_match_op`, `test_poly_default_reads_param`), 0
DIFF, 0 BUILDFAIL, 2/2 baselined PASS kept. `String#byteslice` was measured in
the same pass and dropped: Crystal's `byte_slice?` matches Ruby except a
negative count, but the one-arg form is missing and
`test_slice_length_overflow` turns REFUSED→DIFF on the unchecked `ARGV[0]`
dynamic index (an open question of its own), so the arm and helper were
reverted. Expected at HEAD: **PASS 1,062**, DIFF 71, BUILDFAIL 319,
REFUSED 6,489.
Status (iteration 209): `collect`/`collect!` translate as `map`/`map!` (+3 PASS).
Ruby's `Enumerable#collect`/`#collect!` ARE `#map`/`#map!`; Crystal spells only
the latter, and the emitted prelude already reopens `Array` with a `collect`
alias for the window-chain path, so an Array receiver needs no translation.
`collect` is allowlisted and `collect!` maps to `map!` (Array-family receiver,
not a user method). Two refusals keep the gate honest: a blockless `collect`
answers a labelled Enumerator Crystal does not reproduce, and a `Hash` receiver
(Ruby yields `[key, value]` Arrays; Crystal has no Hash#collect). Measured over
all 42 corpus programs mentioning the aliases: +3 PASS (`test_array_map_bang`,
`test_block_forward_map`, `test_reader_shadows_inherited_def`), 0 DIFF, 0 PASS
lost; one REFUSED→BUILDFAIL (`test_map_bang_nil_elem`, blocked further on `sum`
over an `Array(Int64 | Nil)`, a separate gap). Expected at HEAD: **PASS 1,059**,
DIFF 71, BUILDFAIL 319, REFUSED 6,492.
Status (iteration 208): String#chomp/#ord/#chop through CRuby-conformant
helpers (+3 PASS). Ruby's `chomp` keeps a lone trailing `"\r"` in Crystal, has no paragraph mode
and disagrees on `chomp("\n")`; `String#ord`/`#chop` do not exist in Crystal
1.21. Three runtime helpers (verified against CRuby over a 95-case matrix:
NUL bytes, multi-byte characters, every separator form) are emitted for a
receiver that is a definite `String`/`StrBuf` and **not a call** — a call's
Crystal result may be `String?` (`gets`, `lines.first`, `s[i]`), where the
helper would turn a named refusal into a run-time `NilAssertionError`.
`ARGF#filename` gained a named refusal (it was a guaranteed build error), so
one program went BUILDFAIL→REFUSED rather than another REFUSED→BUILDFAIL.
Measured: +3 PASS (`test_issue_3085`, `test_str_ord_empty`,
`test_str_chomp_paragraph_mode`); the 67-program family sweep is 3 PASS / 64
REFUSED, 0 DIFF, 0 BUILDFAIL. Expected at HEAD: **PASS 1,056**, DIFF 71,
BUILDFAIL 318, REFUSED 6,494.
Status (iteration 207): push/`<<` now answer the receiver (value position fixed).
Following iteration 205's lesson (an assignment-shaped emission must be
parenthesised when used as an operand), the same sweep found a statement helper
used as a value: on a boxed carrier `a.push(3)` emitted `sp_store_any(...)`, which
returns `Nil`, so `b = a.push(3)` was nil where Ruby answers the array. The arm
now emits `recv.tap { |t| sp_store_any(t, x); }` (receiver evaluated once, answers
it, arguments stored in order), which also restores the multi-argument
`push(a, b)` form. Measured: the probe matches CRuby; the 172 baselined-PASS
programs using `push(`/`<<` all still PASS and the 13 baselined-PASS programs
among the 46 whose emission changed all still PASS. No new PASS was measured, so
the counts are unchanged: **PASS 1,053** expected at HEAD (1,047 adopted),
DIFF 71, BUILDFAIL 319, REFUSED 6,496.
Status (iteration 206): full run `20261028-174235` adopted and re-baselined:
1,047 PASS, 0 regressions. PASS 1,047 / DIFF 71 / EXITDIFF 2 / BUILDFAIL 322 /
BUILDTIMEOUT 0 / REFUSED 6,497 over 7,939 programs; the corpus gate against the
1,042 baseline reports 0 regressions and the inventory classifies all 71 DIFFs.
**5 gained PASS** (the Time rung: `issue_2865`, `issue_3089`,
`sort_by_time_key`, `time_round_floor_ceil`, `time_at_subsecond_carry`), none
lost; BUILDFAIL 319 → 322 (three REFUSED→BUILDFAIL conversions from the
unit-form narrowing). HEAD (`194f6880a`) adds the globals work (+6 measured), so
the next run should read **1,053 / 71 / 2 / 319 / 0 / 6,496**.
Status (iteration 205): a global `op=` is parenthesised and its tail form lands:
+1 PASS.
Iteration 204 refused `$x op= v` as a method tail because it answered 10 where
Ruby says 8; the emitted code showed the cause — `y = ($n += 3) + 2` became
`y = SpGlob.n = SpGlob.n.not_nil! + 3 + 2`, the unparenthesised assignment
absorbing the surrounding operator. With
`(SpGlob.n = SpGlob.n.not_nil! + 3)` the tail and inline forms both agree, so the
tail restriction is removed and `test_gvar_opassign_value` PASSes. The 180
programs mentioning a global are now **6 PASS / 4 BUILDFAIL / 170 REFUSED,
0 DIFF**; `$x &&= v` and poly op-assign stay refused (the canary uses the
former). Expected adopted-relative counts: **PASS 1,053**, DIFF 71, BUILDFAIL
319, REFUSED 6,496.
Status (iteration 204): user globals landed: +5 PASS, 0 DIFF.
One class property per global in an emitted `module SpGlob`, typed from the
analyzer (concrete → `T?` with the `$!` read rule, poly → `SpValue`). Reads,
writes and `||=` are emitted; `$x op= v` only as a **statement** (as a method
tail it answered 10 where Ruby says 8, so it is refused there) and
`$x &&= v`/poly op-assign stay refused. Only identifier-shaped names are claimed.
The 180 programs mentioning a global: **5 PASS / 4 BUILDFAIL / 171 REFUSED, 0
DIFF**; the four baselined-PASS programs mentioning a `$global` all still PASS.
Two honesty canaries that asserted the old blanket refusal now assert
`$x &&= 1` (capability update, not a weakening). Expected adopted-relative
counts: **PASS 1,052**, DIFF 71, BUILDFAIL 319, REFUSED 6,497.
Status (iteration 203): no source change; frontier re-surveyed after the Time
work and STATE trimmed.
`frozen?` on a value Ruby guarantees unfrozen (a fresh `{}`/`[]`, `Array.new`,
`Hash.new`, `String.new`, `+"..."`) was folded to `false`, with every other
receiver still refused. It did not fire: for those receivers the name-table
refusal is not consulted at all (a bare literal has no class), so the call is
emitted natively and the program fails to build (2 of the 10 `frozen?` programs
went from REFUSED to BUILDFAIL) — no PASS, so it is reverted. The `freeze` no-op
remains measured at 9 PASS / 2 DIFF (the two mutation/FrozenError programs),
i.e. it needs a real frozen flag.
**This file was also deduplicated**: 37 copies of the M2 history and twelve
stale "Next item" sections (4,530 lines) reduced to the current status, frontier
and open questions (780 lines); the phase history is authoritative in
`docs/internals/crystal-backend.md` and the measurements in
`.agent-loop/experiments/`.
Status (iteration 201): no source change; the Float exponent pad was measured and
reverted.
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

## Next frontier (iteration 370, from run `20261031-063957`)

300 BUILDFAILs, a long tail (largest first-error cluster 3). The measured
candidates: (a) the typed `Hash#[]=` cluster (3, `test_hash_store_boxed_returns`
and siblings) — the parked poly-hash/boxed-store model; (b) the parameter-boundary
`Pointer#copy_from` concat shapes (3) — the parked poly/nil boundary rung; (c)
`test_array_push_value_poly_elem` (`x << {}[3]` through a parameter — the same
boundary rung); (d) `Struct#values_at` with Float/Range offsets (needs Ruby's
truncation rule, the exact IndexError/TypeError texts and the boxed-struct arm);
(e) the mutable-String container reads (`sp_mut_index` on a mixed container);
(f) any new widening-family member — the iteration-361/369 declaration scan has
paid a PASS per extension, so re-survey the `#[]=`, `map!`, `concat`, `push`
family first. Every bucket large enough to be a rung in the obstacle survey
remains parked.

## Corpus re-baseline debt

None. Run `20261102-230352` (2026-11-02) is adopted: PASS 1,475, 0
regressions, 85 DIFFs classified (0 fixable), baseline re-baselined in place
(9,159 rows; 9 changed status rows, order preserved). Its nine transitions are
iterations 525 and 528–532 (seven PASS gains, two BUILDFAIL→REFUSED), and the
tree at HEAD matches it. The previous adoption was run `20261102-174632`
(iteration 528's base: PASS 1,468); before that `20261031-131033` (iteration
395: PASS 1,265); before that
run `20261031-121604`
(iteration 390: PASS 1,264, 66 DIFFs, baseline re-baselined); before that
`20261031-100955`
(iteration 385: PASS 1,262, 66 DIFFs, baseline re-baselined); before that
`20261031-090731`
(iteration 380: PASS 1,262, 66 DIFFs, baseline re-baselined); before that
`20261031-075347`
(iteration 376: PASS 1,260, 66 DIFFs, baseline re-baselined); before that
`20261031-063957` (iteration 370:
PASS 1,253, 66 DIFFs, baseline re-baselined); before that
`20261031-052522` (iteration 365:
PASS 1,251, 66 DIFFs, baseline re-baselined); before that
`20261031-035023` (iteration
360: PASS 1,244, 66 DIFFs, baseline re-baselined), and before that
`20261030-222506` (iteration 330), whose
baseline was re-baselined (7,939 rows) and both owed inventory
rows written
(`test_array_eql_to_ary_operand` `coercion`/`structural`,
`test_array_nil_bit_after_shift_and_backtrack` `nil-extension`/`structural`).
Iterations 326–329 are all in that run. The older runs `20261030-211416` (1,225)
and `20261030-194323` (1,218) are superseded.

Run `20261030-164439` is adopted (PASS 1,200, 0 regressions, 56 DIFFs
classified, inventory clean; re-baselined at iteration 305). Iterations 306–309, so HEAD matched it at adoption time. Iterations 311 and 313, so HEAD matched it at adoption time. Iterations 316 (a
qualified class in `is_a?`: +4 PASS) and 317 (`Regexp.new`: 5 PASS, 3
REFUSED→BUILDFAIL, 6 REFUSED→DIFF) are not yet in a run: the next loop-owned
full run should read **1,218 PASS, DIFF 64, BUILDFAIL 350, REFUSED 6,305**, and
its inventory needs rows for the six regexp-dialect DIFFs
(`regexp`/`structural`): test_regexp_class_open_bracket,
test_regexp_control_escape, test_regexp_empty_group_quantified,
test_regexp_error_catchable, test_regex_posix_class,
test_regexp_unsupported_escapes. The older runs `20261029-185031` (1,144) and
`20261029-180038` (1,136) are superseded.

## Tree note (other writer)

`docs/internals/crystal-corpus-delta.md` is an untracked spec written by another
session (loop tooling). It is deliberately not committed by the loop; leave it
alone and do not `git add -A` over it. Our commits stage explicit paths.

## Open questions

- **The boxed `pop`/`shift` answer is blocked by the runtime layout.** Two
  BUILDFAILs fail on `sum += items.pop` because `sp_arr_pop`/`sp_arr_shift`
  always answer a boxed `SpValue`, so the local is an `SpValue` and Crystal's
  `Int64#+` rejects it. The right fix is a `T?` overload for a concrete array,
  but both helpers live in the UNCONDITIONAL runtime block
  (`src/crystal_runtime.h`), so editing them re-emits all 1,636 programs and
  cannot be validated by a subset — it needs a full loop-owned run (the same
  constraint recorded for `sp_arr_min`/`sp_arr_max` at iteration 304). Probed:
  the emitter does not register such a local as nilable (`cr_node_is_spvalue`
  is pin-based), so the `T?` overload also needs the nil-use tally to learn
  about `sp_arr_pop`/`sp_arr_shift` results.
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

## Frontier queue v4 (re-surveyed at iteration 203, after the Time rung)

`bash scripts/crystal_obstacle_survey.sh` over the whole corpus: **6,497 refused,
2,083 sole-obstacle**. The sole-obstacle buckets, largest first (a fix's real
upper bound):

| bucket | programs | status |
|---|---|---|
| method 'X' is not in the Crystal subset | 511 | long tail; top names measured at 168 |
| exception class has no Crystal equivalent | 132 | **measured dead** (168): needs raise-site fidelity |
| a side-effecting statement in a class/module body | 128 | grab-bag (aliases, bare calls, `p self::C`) |
| an ivar with a poly/unknown type | 122 | **measured dead** (169–170): needs container widening |
| lambda/proc | 67 | needs a Proc value model |
| pattern matching (`case ... in`) | 62 | unmodelled |
| integer overflows 64 bits | 53 | needs Bignum |
| Object has no such method | 43 | long tail |
| String immutable, no `<<` | 42 | mutable-string model (partly landed via SpStr) |
| keyword-argument hash in a positional position | 39 | unmodelled |
| a class named X (stdlib generic) | 38 | naming collisions |
| class-object reflection | 33 | needs class objects |
| **the global variable 'X'** | **19** | **next candidate**: one class property per global in an emitted module, typed from the analyzer (poly → SpValue), reads `.not_nil!` where the analyzer has a concrete type; also the largest *first*-obstacle bucket after the big three (102 reads + 99 writes) |

## Frontier queue v3 (rebuilt at iteration 159)

The sole-obstacle method histogram now reads `method` 36, `Rational` 29,
`proc` 27, `class` 21, `Complex` 15, `pack` 9, `instance_exec` 10, `catch` 8,
`chunk` 6, `lazy` 5. `Integer` (16 sole) and the whole `String#to_i` table are
closed. The parked representation rungs are unchanged (Proc/lambda, Method
objects, class objects, Rational/Complex, Regexp-as-class, poly dispatch, nilable
ivars, boxed array/hash stores, mutable strings, Enumerator).

## Frontier queue v5 (re-surveyed at iteration 208)

**Survey caveat, measured this iteration:** `crystal_obstacle_survey.sh`
normalizes a quoted name to `'X'`, so every unsupported method name (and its
`!`/`?` variants) collapses into one bucket and a program that needs `chomp` AND
`chomp!` counts as sole-obstacle. Rebuilding the per-name histogram from the raw
`spinel-crystal-why:` lines (dedup the *raw* line, keep programs with exactly
one distinct reason) gives the true tail: `method` 38, `proc` 31, `Rational` 30,
`class` 22, `Complex` 17, `lambda` 10, `instance_exec` 10, `encoding` 7, `lazy`
6, `chunk` 6, `strip!` 5, `chomp` 5, `[]=` 5, `slice` 4, `ord` 4, `include` 4,
`hash` 4, `between?` 4, `to_h` 3, `prepend` 3, `object_id` 3,
`instance_variable_set` 3, `eval` 3, `collect!` 3, `collect` 3. The
`chomp`/`ord`/`chop` names are now landable (5+4+1 programs, +3 measured — the
rest of that family hits `chomp!`, `Integer#chr`, `ARGF#filename`, `File#eof?`
or a nilable-call receiver first).

## Next item

0. ~~**The nil-argument parameter widening**~~ — **landed at iteration 234**
   (+9 PASS, 0 lost). Of its four BUILDFAIL→DIFF conversions, two are now
   PASSes: a boxed `map { next … }` (iteration 236 — the RHS of a masgn is often
   a union of array types, and a `next` under a predicate iterator is
   truthiness, not an element type) and `sp_case_op0` on a user class that
   defines the name (iteration 237), and `frozen?` on a boxed value became a
   named refusal at 242. All four are now PASSes or refusals. Next candidates in
   this family landed at 244: `sub`/`gsub`/`slice` on a union receiver are
   refused too (7 BUILDFAIL→REFUSED), including the call-result shapes
   (`fetch`/`[]`/`dig` of a poly hash, `message` on an exception) that
   `cr_value_emitted_union` does not recognise. The next build-fail clusters are
   the typed `Hash#[]=` stores (3, probed at 245: the analyzers says TY_POLY
   while the emitted type is a concrete Hash, or the poly-hash param is emitted
   concretely — it needs the boxed-container model, not a store-site guard) and
   `sp_send_any` given an Array (3, which needs a `transpose` arm AND Crystal's
   NoMethodError class, parked on the exception model — measured at 241).
   From 246: `eql?` on a CONCRETE Array receiver (2 programs) still build-fails;
   translating it needs Ruby's `eql?`+hash container semantics (`uniq`, Hash
   keys), which is the parked iteration-197 rung, and refusing it would not gain
   a PASS.
   ~~**Poly global truthiness**~~ — **landed at iteration 249** (+1 PASS): the
   accessor rename, the parenthesised-condition unwrap with `.truthy?` on a boxed
   or poly-global operand, and `$DEBUG`/`$VERBOSE` defaulting to false.
   `test_user_eq_on_nil_slot`'s object-array gap store was refused at iteration
   239 and then WIDENED at 240 (+1 PASS): the gap scan and the declaration fall
   back to the LOCAL's `TY_OBJ_ARRAY`, `cr_gap_read_ok` accepts equality operands
   and `case ... when a[i]`, and `==`/`!=`/`===` no longer assert a nilable
   operand.
1. **The boxed-parameter / union-receiver path** (`CR_POLY_BOXED` +
   `CR_POLY_DISPATCH`): declare a widened parameter/slot as `SpValue`, box the
   call-site arguments, and dispatch through `sp_send` in the body. Measured at
   219 to be the root of the `sp_send_any` (3), Hash-merge (3), split-on-union
   (3) and boxed-store (3) clusters plus the poly-boundary IO trio. Needs a full
   corpus run to protect the 1,083 PASSes; build it behind the existing
   feature switches and measure before flipping.
2. **Array gaps (`a[3] = 7` on a 2-element array pads nil)** -- measured at
   216: the `Array#delete` yield fix waits on it
   (`test_array_delete_block_float_past_int`), and `c[3] = 7` / `a[5]` padding
   recurs in several families. Ruby's store past the end fills with nil (which
   makes the element type nilable), so this is a value-model decision; pick the
   smallest canary.
3. **The poly-boundary IO trio** (`test_io_sync_assign_value`,
   `test_poly_io_handle_methods`, `test_poly_write_nilable_int_io_converted`):
   each is a local holding `[io, counter][i]` / `[io, 1][i]`, so the receiver
   is a union and the method arm cannot fire. This is the `sp_send_any` /
   emitted-union dispatch rung, not an IO name; take it only together with the
   other union-receiver families.
4. **`IO#reopen` / `IO#dup` / `IO#timeout`** (3+ programs): `reopen` is a real
   redirection, so it is either a named refusal or a redirected-IO model.
5. **Work the remaining REFUSED→BUILDFAIL programs** (38 in the run): after the
   IO globals, the clusters are 3 each — `undefined method 'sub' for Nil`
   (`e.message` is `String?` in Crystal), `split` on an Int, `too many block
   parameters`, `Hash can't be merged`, `expecting token ')'`, boxed-hash
   stores of a foreign kind and `sp_send_any` given an Array. Each is either a
   translation or a named refusal, which is M3's mandate.
6. **`String#bytes` returns `Array(UInt8)` in Crystal, `Array(Integer)` in
   Ruby** (found at 212: `keep << b` where `b = "row".bytes` is
   `Array(Array(Int64))#<<` given `Array(UInt8)`). Also blocks
   `test_gc_str_arg_rooted` and the `codepoints` rung. A `.map(&.to_i64)` or a
   widened return type at the `bytes` arm is the cheap probe.
7. **A dynamic Array index answers nil (Ruby) but raises (Crystal)** — measured
   at 210 on `test_slice_length_overflow`: `n = ARGV[0].to_i` with no arguments
   is Ruby's `nil.to_i` (0), while the emitted `ARGV[0_i64]` raises `IndexError`.
   The emitter already emits `[]?` where `g->nil_ok` is set, so the missing
   piece is knowing which reads need it (Ruby's Array#[] never raises for a
   start past the end). This is the same open question as the constant-array
   note above; it blocks `byteslice` and any rung that unblocks that program.
8. **`sum`/fold over an `Array(T | Nil)`** (found at iteration 209): Crystal's
   `Enumerable#sum` refuses a union element type ("use sum(initial)"), so
   `a = [1, 2]; a[3] = 5; a.map! { ... }.sum` is a BUILDFAIL where Ruby folds.
   One helper or an initial-value rewrite; `test_map_bang_nil_elem` is the
   canary and it also unblocks the boxed-nil element family.
9. **`chomp!`/`strip!`/`chomp`-with-call-receiver tail** (measured at 208): the
   mutable-string mutators (`chomp!`/`strip!`, 5+6 sole) need the SpStr mutator
   path on an immutable literal receiver, i.e. the same mutable-string model as
   `<<`; and `gets().chomp` / `s[i].ord` / `s.lines.first.chomp` need a
   **nilable-call fact** the emitter does not carry (it knows only nilable
   locals/ivars/readers and a name list). A `cr_recv_definite_str`-style
   predicate for calls would widen the chomp/ord/chop arm by ~4 programs.
10. **`Integer#chr` on a byte > 0x7f** (found by the chomp work,
   `test_string_with_embedded_nul`): `0xc8.chr` emits a 2-byte UTF-8 `Char`
   where Ruby's `Integer#chr` (no argument, 0..255) builds 1 byte; the test then
   reads 3 bytes where CRuby reads 2. One helper, and it unblocks the
   NUL/`ord` family.
11. ~~**Boxed-ivar per-operator read-safety table**~~ — **measured and disproved at
   iteration 169**. The 70 single-reason poly-ivar programs are 40 scalar-poly /
   30 container-poly; the scalar blockers are writers (11), `[]=` (7), `<<` (2)
   and a one-each method tail, never an operator. Forcing the predicate safe
   answers 5 PASS / 5 DIFF / 30 BUILDFAIL, so no table can land. See BLOCKERS #27
   and the experiment note.
12. ~~**Boxed-container ivar declaration**~~ — **measured and reverted at
   iteration 170**. The 23 container-poly programs answer 2 PASS / 2 DIFF /
   19 BUILDFAIL with an ivar-only boxed declaration, and 0 PASS / 1 DIFF /
   9 BUILDFAIL when gated to literal writes. The DIFFs are reference identity
   (`@log = log` then `@log << x` must be visible through `log`), so the rung
   needs container-wide widening of locals, parameters and call-site types.
   See BLOCKERS #32 and the experiment note.
13. ~~**`equal?`**~~ — **landed at iteration 172**: +6 PASS, 0 DIFF, 14
   REFUSED→BUILDFAIL via `sp_ident` (identity). Follow-up: the 14 BUILDFAILs are
   a container-method cluster (`Array#fill` with an SpStr start, `Array(T).new`
   given an Array, `<<` on a typed array with a boxed element, `combinations`,
   blockless `map`, `RuntimeError#exception`, `Hash#update` without a block,
   `File#sysread`, `.size` on a union, `unshift` with a converted element,
   `equal?` on a union receiver, read-before-assignment) — see next item.
14. **The container-method cluster** — **worked at iteration 173**: +1 PASS
   (`Hash#update` multi-arg / `Array.new(array)` / `Array.new(n)` arms) and 2
   BUILDFAIL→REFUSED (`Array#fill` with a foreign-kind value, `Array.new` with an
   unknown-kind argument). The 11 remaining BUILDFAILs, cheapest first:
   `File#sysread` and blockless `map` on an array (both want a named refusal —
   Ruby returns an Enumerator), then `unshift` with a converted element,
   `RuntimeError#exception`, `read before assignment to local`, `.size` on
   `Int64 | SpStr | String`, `combinations` on a union, and `equal?` on
   `Int64 | Random::PCG32` / `SpStr` (needs the emitted-union fact; a
   receiver-side SpStr guard was measured at -2 PASS).
15. **`.class` inside a block over a mixed container** (`p w.map { |x| x.class }`
   renders Crystal's `Random::PCG32`; routing through `sp_class_of` fixed that
   but exposed Crystal's `IO::ARGF` rendering, so it needs the ARGF render seam
   too). One program today (`test_box_random_argf`), 1-2 with the ARGF fix.
16. **`return` inside `ensure`** (`test_else_runs_ensure`, and any program whose
   first obstacle hides it) — Crystal rejects `return` in an `ensure` block
   ("can't return from ensure") while Ruby returns from the method, discarding
   the pending return/exception. The Crystal form is to assign the value to a
   slot and return it after the begin/ensure, so the unwinding still happens
   first.
17. **Mixed-literal widening to the boxed carrier** — `arr = [1, "two"]` emits
   `Array(Int64 | String)`, so a foreign store has no overload
   (`test_polyarray_insert_delete_at` is the canary). Note iteration 170's
   measurement: the ivar half of this family is sound only if the *source*
   container widens too.
18. ~~**Exception-class names**~~ — **measured and reverted at iteration 168**:
   166 sole-obstacle programs, +2 PASS but 20 DIFF and 100 BUILDFAIL. The
   classes exist only to catch operation errors (every mention is in a `rescue`
   clause), so the unblock is raise-site fidelity plus non-shadowing emission,
   not a name table. Note the backend already conditionally emits `TypeError`,
   `NoMethodError`, `NameError`, `RangeError`, `FloatDomainError` for its own
   raise sites — extend that set, not a blanket prelude.
19. **`e.message` on a rescue variable** (`bundle_file_a`, and the two parked
   programs from iteration 119) — parked because the assert makes three
   BUILDFAILs build and then DIFF.
20. **The refusal frontier is value-model work**: `method` 38 / `proc` 31 /
   `Rational` 30 / `class` 22 / `Complex` 17 / `lambda` 10
   sole-obstacle programs each need a new representation (Method/Class objects,
   Proc, Rational/Complex, mutable strings, poly dispatch), plus the
   nilable-ivar ternary (159). Pick the one with a measurable single-program
   canary and prototype the VALUE MODEL in `/tmp` before touching the emitter.
   Pattern matching (`case ... in ...`, 65 sole) is the largest single feature
   that is not a value model and has not been attempted.
21. ~~**`Time#iso8601` / `#xmlschema` / `#asctime` / `#ctime`**~~ — **landed at
    iteration 235** (+2 PASS), with `httpdate`/`rfc2822` alongside. Follow-up
    threads: (a) **`Time#utc`'s returned type** — `t = Time.now; t.utc` in Ruby
    MUTATES `t` and returns it as `utc?`; Crystal's `to_utc` is a copy, and the
    emitter does not type the result as UTC, which is what still stops
    `test_bundle_misc_c_34` (`Time#utc` then `iso8601`); (b) **local-UTC
    ambiguity** — under `TZ=UTC` a *local* Time answers `+00:00` in CRuby where
    the runtime `t.utc?` answers `Z`; Crystal's `to_local` under `TZ=UTC` is
    `Time::Location::UTC`, so this needs a construction-site "is UTC" fact.
    The corpus host is PDT (`tz=-`), so no corpus program reaches it today.
    **Correction (iteration 262):** `test_bundle_misc_c_34` is not stopped by
    `Time#utc` — its first build error is `can't use instance variables at the
    top level` (`t_toplevel_ivar_array`), a separate top-level-`def` ivar
    limitation.
22. ~~**Float rounding with a runtime ndigits**~~ — **landed at iteration 262**
    (+1 PASS, `test_float_round_truncate_ndigits` DIFF→PASS). The non-literal
    path now returns `Float64 | Int64` (Integer when ndigits <= 0), clamps the
    scale past `10.0 ** 308`, and raises for an unrepresentable `ceil` Bignum.
    Its inventory row goes stale at the next adoption.
23. ~~**Zero-argument Array set operations**~~ — **landed at iteration 263**
    (+2 PASS: `test_array_zero_arg_set_ops`, `test_crashers_536`). The same
    survey pass showed the remaining single-name tail is 1–4 programs per name:
    `strip!` 4, `include` 4, `lazy` 3, `instance_variable_set` 3, `sub!` 2,
    `sample` 2 (non-empty: RNG fidelity), `ord` 2, `[]=` 2, `intersect?` 2
    (Crystal 1.21 has no `intersects?`), `chunk` 2, `chomp!` 2, `lambda` 2.
    The larger buckets are still the value models (`proc` 68 sole, pattern
    matching 64, 64-bit overflow 53, mutable String 45, kwarg hash 45,
    class objects 33) and the `__enum_*` Enumerator shim (10 DIFFs).
24. ~~**Global slot type consistency**~~ — **landed at iteration 264** (+4
    BUILDFAIL→PASS). The follow-ups among the 14 SpGlob programs are now
    different seams, each measured: a boxed container element `<<`
    (`test_string_array_global_push`, `test_string_global_array_each_mutation`:
    `$a[0] << "!"` needs the boxed shovel arm), a String/SpStr slot
    (`test_string_lent_global_rebound`, `test_string_yield_poly_param_global`:
    `$g = +"g"` writes an SpStr into a `String?` slot, so the slot should follow
    the analyzer's STRBUF), a class-object union box (`sp_box(A.class |
    B.class)`), and a nullable ivar read. The `nil?`/`equal?` fixes are in the
    runtime seams, not the globals.
25. ~~**Global containers are pinned carriers**~~ — **landed at iteration 265**
    (+4 BUILDFAIL→PASS: the three string-global mutation programs and
    `test_inherited_self_boxed_class`). The remaining 8 global programs still
    fail on different seams: a String/SpStr slot (`$g = +"g"` writes an SpStr
    into a `String?` slot — the slot should follow the analyzer's STRBUF), a
    class-object union box, a nullable ivar read, and a `sp_store_any` element
    type. The boxed `class` shim (`sp_class_of_boxed`) is conditional so it does
    not churn the unconditional `SpClassName` block.
26. ~~**Bare `Array.new`/`Hash.new` in a typed global slot**~~ — **landed at
    iteration 266** (+1 BUILDFAIL→PASS, `test_issue_3205`). The remaining 7
    global programs: the two `$g = +"g"` SpStr writes need the poly boundary
    (measured: an `SpValue` argument to a `(SpStr | String)` parameter, and a
    yielded boxed block parameter missing the boxed shovel arm), the
    class-object union `sp_box(A.class | B.class)`, a nilable ivar assignment,
    a `sp_store_any` element type on a safe-nav push, and `to_f` on a nil step
    limit.
27. ~~**The `uniq` block row is shape-gapped**~~ — **landed at iteration 267**
    (+1 BUILDFAIL→PASS, `test_uniq_block_pair_splat`). Clearing `IRF_GAP_FWD`
    on `uniq`/`uniq!` made `ty_block_yield` visible to the splat desugar; the
    same flag gates the analyzer's boxed-element widening, so `make test` was
    run (8,240 pass). The remaining 2-parameter-block program
    (`test_issue_2930`) needs the poly-receiver autosplat instead (a poly
    `reject { |a, b| }` on an array-of-pairs element).
28. ~~**`each_cons` with a short window**~~ — **landed at iteration 268**
    (+1 DIFF→PASS, `test_each_row_boxed_params`). The nil-safe `sp_masgn_at`
    row now covers each_cons when the window size is not a literal >= the
    block arity (the element is a window Array, so the helper keeps its type);
    a literal `n >= pn` keeps the plain destructure. The remaining
    `window-semantics` DIFF is `test_range_each_slice_returns_receiver`
    (Range receivers are materialized by the analyzer's desugar, so the
    receiver identity needs an analyzer-side change).
29. ~~**Self-returning Range/Hash iterators**~~ — **landed at iteration 269**
    (+4 PASS: the two `range_each_slice` DIFFs and
    `test_hash_each_entry_literal` DIFF→PASS, `test_range_step_block_value`
    REFUSED→PASS). The wrap now claims a Range receiver and unwraps the
    analyzer's marked `to_a` hop (a user-written `.to_a` keeps its Array). The
    one remaining program in that set, `test_enumerator_each_entry_receiver`,
    is the `__enum_*` Enumerator value seam (a blockless `each` in receiver
    position), still DIFF.
30. ~~**Nested read on a poly container element**~~ — **landed at iteration
    270** (+1 DIFF→PASS, `test_boxed_container_read_at`). A nil-tolerant read on
    an index-read receiver the inference left poly now takes `[]?` (excluding a
    boxed receiver, whose `[]?` does not exist). The other `crash:hash-key`
    program (`test_empty_hash_int_key_narrowing`) is a different seam: an empty
    array stored through a boxed hash element, whose `<<` reaches `SpBox`.
    The conditional `sp_autosplat` helper for `test_block_autosplat` was
    measured and reverted (nine baselined PASSes broke on nilable parameters);
    a retry must gate on the body's nil tolerance.
31. ~~**A boxed Array(SpValue) appends in place through the shovel**~~ —
    **landed at iteration 271** (+1 DIFF→PASS,
    `test_empty_hash_int_key_narrowing`). The `SpBox` arm uses
    `case av = r.val` (an `&&` condition does not narrow the method result and
    regressed `test_strbuf_object_return_boxed`). The `string-faces` DIFF
    `test_ivar_hash_literal_shared_string_values` still emits the boxed shovel
    and stays DIFF for its own reason.
32. ~~**min/max with a comparator block**~~ — **landed at iteration 272**
    (+1 DIFF→PASS, `test_sort_min_max_block_comparator`). The block was silently
    dropped by the pop/shift/first/last/min/max arm; the comparator form now
    folds through `sp_min_cmp`/`sp_max_cmp`. The two other comparator-block
    programs (`test_comparator_block_arity`, `test_sort_block_nil_compare`)
    still BUILDFAIL on their own first errors.

## Next item (after iteration 273)

The build-fail survey of the adopted run (`crystal_buildfail_survey.sh
.agent-loop/corpus/20261029-185031 2`) reports **313 BUILDFAILs, 285 of them
singletons and a largest cluster of 3**, so the next unit is a family rung, not
a single test. The largest clusters are the known boxed/typed store family:
Hash/Array `[]=` given the wrong element type (3+2+2+2), `sp_send_any` given an
Array (3), `key?`/`eql?` on a nilable or concrete receiver (2+2), and the
`SpStr` global slot (2). The refusal survey at this HEAD reports 2,088
sole-obstacle programs; largest non-value-model buckets are a side-effecting
class/module body (127), poly/unknown ivars (126, measured dead at 169–170),
`Hash.new(default)` in value position (14) and `LocalVariableWriteNode` (19).

Candidate order for the next iteration, cheapest first:
1. ~~`Hash.new(default)` in a value position (14 sole)~~ — **measured and
   disproved at iteration 274** (experiment note
   `2026-10-30-hashnew-default-value-position.md`). A concrete-spelling arm in
   the local-write wedge changes two of the 79 referring programs: one DIFF (the
   program then exposes Crystal's default-less sub/gsub hash replacement) and
   one BUILDFAIL; the other twelve are method returns, class-constant
   receivers, ternary arms, `.default(...)` arguments or poly symbol-keyed
   hashes. The bucket is four seams, not one pin. Reverted.
2. ~~**A `String#bytes`/`Integer#chr` byte-model pair**~~ — **the chr half landed
   at iteration 275** (+1 PASS, `test_string_with_embedded_nul`, plus two
   REFUSED→BUILDFAIL). `sp_int_chr_b` is the exact binary-byte helper and
   `cr_recv_definite_str` now takes definite-String calls for chomp/ord/chop.
   The `String#bytes` half is still open (Crystal answers `Array(UInt8)` where
   Ruby answers `Array(Integer)`); it was not needed for the canary and was
   not measured this iteration.
3. ~~**`String#bytes` -> `.map(&.to_i64)`**~~ — **measured and reverted at
   iteration 276**: status-neutral over its 149 users (the only transition was
   275's `io_nul_bytes`), so it is not a PASS rung by itself. `Array#insert` on a
   literal landed instead (+1, `test_array_insert_no_values`).
4. ~~**`Array#fetch_values` with a block fallback**~~ — **landed at iteration
   277** (+2 PASS: `test_array_conformance_batch5`,
   `test_array_fetch_values_block_literals`, plus the boxed empty-literal
   `prepend` that the first exposed). The next measured candidates are the
   `strip!`/`chomp!` mutator tail on a split/lines element (7 sole, needs the
   `Array(SpStr)` element model), `Integer#divmod`'s Array shape (2 sole, but
   Crystal's Float#divmod rounding differs, so only the integer form is likely
   exact), or `Array#fetch_values`' sibling `Hash#fetch_values` (refused by name;
   a Hash element is a [k,v] Array in Ruby).
   ~~`Hash#fetch_values` (and `Hash#values_at`)~~ — **landed at iteration 280**
   (3 REFUSED→PASS: `test_hash_fetch_keyerror_message`,
   `test_hash_values_at_appending_block`, `test_hash_values_at_fetch_values`).
   The measured next candidates from the re-surveyed refusal frontier (2,080
   sole-obstacle programs at iteration 280) are: the `instance_of?` trio (3
   sole — **landed at iteration 281**, 3 PASS: a user class takes a runtime
   `.class == C`, builtins an exact `is_a?`, ancestors false), `Array#[]=`
   slice assignment (`a[start, len] = rhs` / `a[range] = rhs`, 5 sole, the
   largest coherent method bucket after `method`/`proc`/`Rational`/`Complex`),
   and the boxed-parameter path below. `String#b` (3 sole) and `byteslice` (3
   sole) are blocked behind the byte/encoding model; `String#bytes` remains
   status-neutral. The nilable-ivar gap (`@h = nil` on an ivar the analyzer
   typed concretely, which emits invalid Crystal and turned
   `test_nilable_container_class_tests` REFUSED→BUILDFAIL at 281) is a named
   refusal candidate with the `nil-boundary` inventory.
   **Float modulo landed at iteration 282** (+2 PASS: `test_float_modulo`,
   `test_int_div_mod_pow2_const`, via `sp_flt_mod`, `modulo`, `div` and `//=`).
   Its exposed next step is cheap: `e.class.to_s` on an exception renders
   Crystal's class name (`DivisionByZeroError`) where Ruby answers
   `ZeroDivisionError`, which is exactly what keeps `test_error_protocol_edges`
   a DIFF (a class-name map at the `.class` site, +1 PASS). **Landed at
   iteration 283** (+3 PASS: the `.to_s`/`.name`/`.inspect` parent now takes the
   class shim, which also maps `DivisionByZeroError`; the new
   `test_qualified_class_ruby_name` DIFF is structural — a nested class's
   flattened Crystal name leaks through `.class.name`). **The three-argument
   `Array#[]=` slice store landed at iteration 284** (1 PASS:
   `test_array_splice_kinds`; the remaining four sole splice programs need the
   `to_ary` coercion, a widened receiver, or a nilable value), and the
   nested-class name rendering at iteration 285 (1 PASS, retiring the 283
   DIFF). The next candidates: the 46 `String#<<` mutator programs (the
   shared-mutable-String model — the largest remaining family), the
   boxed-parameter/union-receiver rung below, and the `String#[]=`/`String#<<`
   mutator surface. The 118 sole-obstacle "exception class has no Crystal
   equivalent" programs were **measured and disproved at iteration 287**
   (`+1 PASS, +85 BUILDFAIL, +18 DIFF` — the rescue refusal was hiding the
   body's gaps); they are now a downstream target of the boxed-dispatch seam.
5. The boxed-parameter / union-receiver path (item 1): still the root of the
   `sp_send_any`/typed-store clusters and the alleged `CR_POLY_BOXED` rung; it
   needs a full-run validation, so it is the fallback when (4) stalls.

## History pointer

Iterations 1–200's running notes, re-baseline blocks and duplicated "Next item"
sections were removed in iteration 201/202: the authoritative phase history is
`docs/internals/crystal-backend.md` (one entry per iteration) and the per-rung
measurements are in `.agent-loop/experiments/`. This file is now only the
current status, the frontier and the open questions.
