# Loop state

Last updated: 2026-11-13 (iteration 964: the emitter's own exception classes
now carry Ruby's names ON THE RAISE SIDE. `cr_exception_name` refused
NoMethodError, TypeError, NameError and RangeError although the emitter DECLARES
them for its own raise sites, so 201 corpus programs whose ONLY refusal was that
name were refused outright. The four are in the table now and the declarations
live in one place with Ruby's ancestry (`NoMethodError < NameError < Exception`,
so `rescue NameError` catches one). A RESCUE clause naming one still refuses —
measured: claiming it turned 42 of those 201 into wrong answers for 17 gains
(`experiments/2026-11-13-ruby-exception-classes-mapped.md`), because the
emitter's raise is faithful only where a helper was written. Three latent
divergences the refusals hid were fixed in the same step, each reachable at HEAD
from a small program of its own: `e.class == ArgumentError` answered false
(`SpClassName#==(other : Class)` now compares the NAME via `sp_meta_ruby_name`),
`$!.class` outside a rescue crashed on the asserted `SpErr.last` (Ruby answers
NilClass), and a raise inside an `ensure` had no CAUSE (the body's exception is
now parked in the `SpCause` slot, restored in an ensure around the ensure body,
so an ensure that raises leaves no stale value). Eight REFUSED→PASS, 0 new DIFF
(`exception_real_objects`, `exception_class_array_inspect`,
`exception_cause_ensure_reraise`, `if_isa_fold_oint_arm`,
`reraise_nested_rescue`, three `superclass_missing_*`); the 201-program
sole-obstacle subset now reads 8 PASS / 0 DIFF / 193 REFUSED and a 92-program
cause/class-value/rescue subset shows only those three gains and no other
transition. The `SpClassName` shim is unconditional, so all 2,046 emitted
programs re-emit (whole-corpus manifest delta of a prelude addition). Gate green
(manifest PASS at 9,159 programs / 2,046 emitted, inventory PASS at 33 rows,
ledger agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,907 / DIFF 32 /
BUILDFAIL 105 / REFUSED 7,113**.)

Previous entry: 2026-11-13 (iteration 963: the boxed-ivar `concat` — the last
BUILDFAIL of the 97-program `class Object`/`module Kernel` reopen subset. Inside
`class Object` the analyzer lowers an ivar read to `instance_variable_get(:@x)`
on `self` (the `BIV_OBJECT` rewrite), so `def addx(s) = @x.concat(s, "!")`
emitted `sp_concat_n(sp_ivar_get_dyn((self), :"@x"), s, "!")`, and the `SpValue`
that dynamic read answers has no Crystal `concat` (the helper's generic body
`d.each { |x| r.concat(x) }` does not compile; Crystal 1.21 also removed
`String#concat`). This is the multi-argument twin of iteration 9xx's boxed `<<`
shovel: a gated `sp_ivar_get_concat(v : SpValue, *args)` appends every argument
through the shared `SpStr` handle (`sp_str_append_any` covers String / mutable
String / Char / codepoint, and answers a fresh snapshot for the mutable arm so
`@x.concat(@x)` cannot loop), raises this model's `FrozenError` for an immutable
String, and Ruby's `NoMethodError` for the kinds without `concat`; it answers the
box as Ruby's `String#concat` answers the receiver. `cr_call_is_obj_ivar_get` /
`cr_expr_is_dyn_ivar_get_read` key the claim on the lowered call's own SCOPE (so
the pre-pass `cr_scan_ivar_get_shovel` and the emission agree), which keeps an
explicit `obj.instance_variable_get(:@x).concat(...)` and an ordinary
`@x.concat` in a normal class on their old paths. `test/object_method_ivar_append_handle`
REFUSED→**PASS**, byte-identical to CRuby — the in-place identity is what the
program tests: the same String grows through `b.x`, and the stale alias `y`
keeps the pre-append text. Manifest delta exactly that one program and the
97-program reopen subset re-ran with no other transition. Gate green (manifest
PASS at 9,159 programs / 2,038 emitted, inventory PASS at 33 rows, ledger
agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,899 / DIFF 32 /
BUILDFAIL 105 / REFUSED 7,121**. See
`experiments/2026-11-13-boxed-ivar-concat.md`.)

Previous entry: 2026-11-13 (iteration 962: the top-level-self model — iteration 956's
two BUILDFAIL exposures. Ruby's top-level `self` is the `main` object, and Crystal's
top level has neither a `self` nor a way to reach a reopened Object method with a
bare call (both probed), so the emitter now synthesizes one: `cr_top_mentions_self`
scans the top level (skipping class/module bodies, whose `self` is the type) and
`class SpMain` + `SP_MAIN = SpMain.new` is emitted for such a program. A plain
instance IS an Object (it inherits the program's reopened Object methods),
`def self.name` makes `.class` answer `Object`, and inspect/to_s render Ruby's
`main`; a `self` in the top-level scope or a top-level def body is spelled
`SP_MAIN`, with the new `in_type_body` flag keeping a class body's `self` the
type. Two seams the targets exposed: `SpRbObject` now names itself `Object`
(`Object.new.me.class` rendered "SpRbObject"), and a PRIVATE method of the
program's Object reopening reached with an explicit receiver — what `module
Kernel` + `module_function` desugars to — now raises Ruby's `private method
'<n>' called for an instance of <class>` (Crystal has no visibility, so
`5.helper` used to call it). `test/object_reopen_implicit_self` and
`test/kernel_reopen_public_receiver` BUILDFAIL→PASS, byte-identical to CRuby;
manifest delta exactly the 15 programs whose top-level scope mentions `self`,
all re-ran with 0 other transitions and 0 PASS regressions (the 97-program
`class Object`/`module Kernel` reopen subset moved only those two). Gate green
(manifest PASS at 9,159 programs / 2,038 emitted, inventory PASS at 33 rows,
ledger agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,898 / DIFF 32 /
BUILDFAIL 106 / REFUSED 7,121**. See
`experiments/2026-11-13-top-level-self.md`.)

Previous entry: 2026-11-12 (iteration 961: the self-holding local's pin kind — residual
of 957. `cr_scan_self_hold_arrays` (954) registers a local stored into itself
(`a.concat(a, a)`) and the binding emits `sp_boxed_arr(...)`, so the local holds
an `Array(SpValue)` even when the analyzer kept a concrete element type, but
`cr_recv_pin_kind` only knew it for 957's multi-argument `concat` arm. The local
branch now answers the boxed carrier through the same
`cr_recv_is_self_hold_boxed` proof (single write, `cr_self_hold_value_ok`, under
the scope-qualified pin `cr_pin_add_local` registers), so an ordinary array keeps
answering 0 and a same-named local in another scope is not claimed (probed:
`def foo … a.concat(a,a)` beside `def bar … a.push(4)` emits only foo's boxed).
That fixes the whole consumer class at once — `push`/`<<`/`unshift` box the
element, an element store goes through `sp_arr_idx_store`, `insert` through the
Ruby helper — where the element READ was already correct (the `p` arm renders the
`SpValue` and `SpValue`'s operators carry the arithmetic). Measured: the manifest
delta is exactly ONE program, `test/array_spaceship` (`r.push(r)`), which was
BUILDFAIL on `expected argument #1 to 'Array(SpValue)#push' to be SpValue, not
Int64` and is now byte-identical to CRuby — **BUILDFAIL→PASS**; the 33-program
self-hold subset re-ran with no other transition (its `test_string_concat_value_snapshot`
row is a stale BASELINE entry from iteration 917, emission unchanged) and 0 PASS
regressions. Gate green (manifest PASS at 9,159 programs / 2,038 emitted,
inventory PASS at 33 rows, ledger agree=109 refuse=18 diverge=2). Counts at HEAD:
**PASS 1,896 / DIFF 32 / BUILDFAIL 108 / REFUSED 7,121**. See
`experiments/2026-11-12-selfhold-pin-kind.md`.)

Previous entry: 2026-11-12 (iteration 960: the captured-block `super` wrapper, the
last shape iteration 959 left refused. Crystal cannot resolve a `super` at all
inside a method the emitter spells `def m(a, &)` when the method it reaches takes
a block, so the captured block is now forwarded EXPLICITLY:
`super(a, b) { |*__sp_super| yield(*__sp_super) }`. The new `cr_super_fwd_ok`
requires the enclosing method's parameter list to be spellable — required and
optional parameters with names, no rest / keyword / post / block parameter (each
of those keeps a named refusal) — `cr_super_ok` answers 2 instead of refusing for
the bare-`super`-from-a-capturing-method shape, and `NK_ForwardingSuperNode`
emits `cr_emit_super_fwd_args` plus the forwarding block for that answer (every
other accepted shape keeps the verbatim `super`, and a parent that takes no
block keeps it too). `cr_super_object_parent` gained the same two rules, closing
a latent BUILD error there: a bare `super` into the program's Object method from
a capturing method emitted `v = super` inside `def twice(&)` and Crystal answered
"'Object#twice' is expected to be invoked with a block, but no block was given"
(probed; the wrapper now emits `super() { |*__sp_super| yield(*__sp_super) }` and
answers CRuby's `[:a, 6]`). Measured: `test/super_into_returning_yield`
REFUSED→PASS, byte-identical to CRuby; the manifest delta is exactly that one
program, and the 579 corpus programs whose source mentions `super` re-ran with
the target the only transition (0 PASS regressions, 0 new DIFF). Gate green (manifest
PASS, inventory PASS at 33 rows, ledger agree=109 refuse=18 diverge=2). Counts at
HEAD: **PASS 1,895 / DIFF 32 / BUILDFAIL 109 / REFUSED 7,121**. See
`experiments/2026-11-12-captured-block-super-wrapper.md`.)

Previous entry: 2026-11-12 (iteration 959: the general block-`super` rung.
`cr_super_ok` refused every `super` carrying a block up front; a LITERAL block
(`super { ... }`, `super(args) { ... }`) is exactly the block the parent's
`yield` runs, so it is accepted when the resolved parent (or the program's
Object method) yields. The explicit-argument "yielding superclass method"
refusal is gated on `!plain_block` (Ruby forwards the caller's block for a
blockless `super(args)`, and there is none), a literal block over a
non-yielding parent keeps a named refusal, and `&block`/`&method(...)`
arguments keep the old one. `NK_SuperNode` now appends the block through
`cr_emit_block` like the forwarding arm iteration 958 widened. A third measured
shape became a NAMED REFUSAL rather than an exposure: a bare `super` in a
method the analyzer marks yielding (emitted `def m(a, &)`) is unresolvable in
Crystal when the parent takes a block (`undefined method 'm' for Object`; only
an explicit `super(a) { |*x| yield(*x) }` forwards it), so
`test/super_into_returning_yield` stays REFUSED. Measured: three REFUSED→PASS
(`test/bundle_classd_48`, `test/super_literal_block_explicit_return`,
`test/super_literal_block_yielding_parent`), all byte-identical to CRuby; the
manifest delta is exactly those three programs and the 579 corpus programs
whose source mentions `super` re-ran with 0 regressions and 0 new DIFF. Gate
green. Counts at HEAD: **PASS 1,894 / DIFF 32 / BUILDFAIL 109 / REFUSED
7,122**. See `experiments/2026-11-12-general-block-super.md`.)

Previous entry: 2026-11-12 (iteration 958: `test/super_to_object_method` is
REFUSED→PASS. A class written with no superclass has Ruby's Object as its
parent, and the emitter spells it as a bare Crystal `class A`, whose ancestor
chain ends at Crystal's `Object` — which IS the class a program's `class Object`
reopens. The new `cr_super_object_parent` is consulted from `cr_super_ok` only
when `par < 0 && self->parent < 0`, the enclosing class is not the Object class
itself (`super` in Object's own body targets Kernel/BasicObject) and is not a
module (`super` there is the includer's next ancestor, unknowable statically);
it requires `cr_program_object_method`-style evidence (a real instance Scope on
the core Object class), an argument count inside that method's
required/optional shape, and — for a block — that the Object method yields. The
`NK_ForwardingSuperNode` arm now emits its block through `cr_emit_block`.
Measured: the emitted program is byte-identical to CRuby, the manifest delta is
exactly that one program, and the 141 corpus programs whose names mention
`super` re-ran with the target the only transition (19 PASS / 1 BUILDFAIL /
121 REFUSED, 0 regressions, 0 new DIFF). Gate green. Counts at HEAD:
**PASS 1,891 / DIFF 32 / BUILDFAIL 109 / REFUSED 7,125**. See
`experiments/2026-11-12-super-to-object-method.md`.)

Previous entry: 2026-11-12 (iteration 957 is a BASELINE RESTORE, not new work: the
driver's full run `20261112-215256` reported exactly one regression,
`test_concat_self_alias_snapshot` PASS→BUILDFAIL, and the manifest history puts
the emission change at iteration 954 (not 955/956, whose hashes are identical):
`cr_scan_self_hold_arrays` pins a local stored into itself (`a.concat(a, a)`) and
the binding emits `sp_boxed_arr(...)`, so the local really is `Array(SpValue)`,
but `cr_recv_pin_kind` — which the multi-argument `concat` arm reads to pick its
helper — does not consult that set, so `b.concat(b, [3], b)` and
`x.concat(y, x, y)` took `sp_concat_n`, whose `r.concat(x)` met
`Pointer(SpValue)#copy_from(Pointer(Int64) | Pointer(SpValue))`. The new
`cr_recv_is_self_hold_boxed` (a local in `self_hold_arrays` whose single write
passes `cr_self_hold_value_ok`, i.e. the binding really boxed it) is OR-ed into
that arm's `pinned` decision, so those sites take the existing
`sp_concat_n_any(r : Array(SpValue), *args)`, which snapshots every argument and
appends each element boxed IN PLACE (the receiver must still see the growth:
`p x` prints the mutated array). A hand patch was byte-identical to CRuby first;
the manifest delta is exactly that one program; the 180 corpus programs whose
source mentions `.concat(` re-ran with 0 PASS regressions. Gate green. Counts at
HEAD: **PASS 1,890 / DIFF 32 / BUILDFAIL 109 / REFUSED 7,126**. See
`experiments/2026-11-12-concat-self-alias-restore.md`.)

Previous entry: 2026-11-12 (iteration 956: `test/ivar_reflection_object_wide_super`
is BUILDFAIL→PASS, and the boxed `<<` the handoff sized was only the LAST of four
seams. The program reopens `class Object` with
`def instance_variable_get(x) = (super(x) || :none)`, and three things were wrong
before the append: the emitter's `instance_variable_get` arm CLAIMED the user's
call (`cr_user_method_ok` cannot see a program method on `Object`, which is not in
a user class's emitted parent chain), so the wrapper never ran; the analyzer's
`super` rewrite is `self.instance_variable_get(x)` with `self` statically
`Object`, so Crystal resolved the GENERIC `sp_ivar_get` overload and always
answered nil; and `super(x) || :none` was a raw Crystal `||`, where a boxed nil is
TRUTHY, so the fallback could never fire. `cr_program_object_method` is now the
one answer to "the program defines this instance method on the core Object
class": the public `cr_user_method_ok` accepts it for a qualified call (Crystal's
`Object` is every type's ancestor) while the arms that dispatch an Object method
themselves (`sp_count0`/`sp_count_x_any`, which read `has_obj_count`) keep the
chain answer through the new `cr_user_method_ok_own` — the broad form alone
regressed `test_poly_string_count_object_count` PASS→BUILDFAIL on an arity-0
`String#count`; `cr_reopened_builtin_method` withholds the acceptance when the
program also reopens a BUILTIN class with that name (unmodelled dispatch: without
it `test_nilclass_numeric_reopen_over_object` went REFUSED→DIFF); 
`cr_call_is_builtin_ivar_get` is the single predicate for "this call goes to the
reflection helper", read by the arm and by `cr_or_needs_truthy` (so the `||` is
`sp_or`); a `super` inside Object's own body emits the gated `sp_ivar_get_dyn`
(a `case` over the classes with a reader, since `self` is statically `Object`),
and `<<` on an ivar-reflection value goes through the gated
`sp_ivar_get_shovel` (an `SpStr` appends in place through the shared handle and
answers the box, a plain String is this model's frozen String so Ruby's
`FrozenError` — `cr_scan_ivar_get_shovel` runs before the frozen helper section
for that class — an Integer is `Integer#<<`, every other kind Ruby's
`NoMethodError`). The manifest delta is exactly the 11 corpus programs that
reopen `class Object`/`module Kernel`: 8 gains (7 REFUSED→PASS and the target
BUILDFAIL→PASS), 0 PASS regressions, 0 new DIFF; the three left are each
program's next seam. Counts at HEAD: **PASS 1,890 / DIFF 32 / BUILDFAIL 109 /
REFUSED 7,126**. See
`experiments/2026-11-12-ivar-reflection-object-super.md`.)

Previous entry: 2026-11-12 (iteration 955: `test/empty_hash_arg_param_widen` is
BUILDFAIL→PASS on the hash mirror of the empty-array-literal rule. Two decisions
about an empty `{}` handed to a callee disagreed: the ARGUMENT was emitted from
the literal's own analyzer type (poly ⇒ `Hash(SpValue, SpValue).new`) while the
callee's body stores had already narrowed the parameter to `Hash(String,
String)`, and `cr_scan_pin_flow` pinned that parameter into `poly_hashes`
*because* its argument is a bare empty literal, which made the BODY box its
stores against the same concrete annotation. `cr_arg_param_var` is now the one
resolver for "which callee parameter is this direct argument bound to"
(`cr_arg_param_type` is a read of it) and `cr_arg_param_hash_ty` answers that
parameter's kind when its Crystal spelling is completely concrete, declining for
a merge-family pin, a hash holding SpValues and a kind with no Crystal spelling.
Measured before the change over the program's three call sites: `store_str` is
`TY_STR_STR_HASH`, `store_sym_int` (Symbol→Int has no `hash_tbl` kind) and
`store_mixed` (`detect_poly_params` folds String+Int to `TY_POLY`) carry no
annotation and keep the boxed argument — so exactly one call site moved. The
manifest delta is exactly that one program (no other corpus program hands `{}`
to a concrete-hash parameter), byte-identical to CRuby. Gate green, no new DIFF.
Counts at HEAD: **PASS 1,882 / DIFF 32 / BUILDFAIL 107 / REFUSED 7,136**. See
`experiments/2026-11-12-empty-hash-arg-param-type.md`.)

Previous entry: 2026-11-12 (iteration 954: `test/array_spaceship` is
BUILDFAIL→PASS on three pieces. Ruby's `Array#<=>` compares ELEMENTWISE and
answers nil for an incomparable pair, while Crystal's binds both element types
at compile time, so a NUMERIC array against a STRING array now goes through the
gated `sp_cmp_nil_any` (two numeric kinds and object arrays keep the native
call); the new `cr_scan_self_hold_arrays` registers a local stored into ITSELF
(`r.push(r)`) and the binding emits `sp_boxed_arr(<fresh value>)` so the local
really is `Array(SpValue)`, gated to a value nothing else observes (a literal, a
fresh-array call, or an argument-forwarding method called with a literal); and
`sp_cmp_any`'s Array arm answers 0 for the identical pair, Ruby's
`rb_exec_recursive_paired` guard, which is what terminates `r <=> r`. Manifest
delta 42 programs (every `sp_cmp_any` user), all re-run with 0 regressions and
no new DIFF. Gate green. Counts at HEAD: **PASS 1,881 / DIFF 32 / BUILDFAIL
108 / REFUSED 7,136**. See
`experiments/2026-11-12-array-spaceship.md`.)

Previous entry: 2026-11-12 (iteration 953: `test/bool_local_bitwise_op_assign`
is BUILDFAIL→PASS. Ruby's `TrueClass`/`FalseClass` `&`/`|`/`^` answer from the
OPERAND's truthiness (`true & nil` is false, `false | "s"` is true, `true ^ 1`
is false — probed, including `^`, which does NOT keep a Bool-only rule), while
Crystal's `Bool#&`/`#|`/`#^` take a Bool only. The new `cr_bool_bitop_truthy`
claims the three operators for a statically `TY_BOOL` receiver whose operand is
not a definite Bool (or is a `Bool?` read), and both the plain-binop fallback
and the local operator-write arm emit `sp_truthy(<operand>)` — evaluated once,
so `h &= (calls += 1; false)` still pins `[false, 1]`. Manifest delta exactly
that one program. Gate green, no new DIFF. Counts at HEAD: **PASS 1,880 /
DIFF 32 / BUILDFAIL 109 / REFUSED 7,136**. See
`experiments/2026-11-12-bool-bitop-truthiness.md`.)

Previous entry: 2026-11-12 (iteration 952: `test/hash_dig` is BUILDFAIL→PASS.
Crystal's `Hash#dig` takes only the receiver's own key kind at compile time AND
raises `KeyError` on a miss where Ruby answers nil, so the sp_dig arm now claims
a non-boxed Hash receiver at any arity (its `x[k]?` step is Ruby's lookup); the
`sp_hash_dig_at` arm for a mismatched key kind keeps its path. Manifest delta
exactly 4 programs, a four-program corpus run PASS (the three baselined PASSes
held). Gate green, no new DIFF. Counts at HEAD: **PASS 1,879 / DIFF 32 /
BUILDFAIL 110 / REFUSED 7,136**. See
`experiments/2026-11-12-hash-dig-single-key-miss.md`.)

Previous entry: 2026-11-12 (iteration 951: `test/poly_each_receiver_gc_root`,
the item 950's survey named, is BUILDFAIL→PASS. Two pieces: `cr_emit_block_unbox`
spelled the unbox target from the class's registered RUBY name
(`sp_unbox_as(src, Box)`), which names Crystal's own `Box(T)` for a program class
declared `Sp_Box`, so it now asks `cr_emitted_class_name`; and the new
`cr_empty_literal_sibling_elem` gives an EMPTY array literal that is one arm of
an `if`/`unless` the OTHER arm's local type through
`cr_pushed_spstr`/`cr_find_pushed_elem` — without it `fresh.empty? ? [] : fresh`
emitted `Array(SpValue).new` beside `Array(Sp_Box)`, the method answered a
Crystal union, and every caller's element degraded to an `SpValue`. Manifest
delta exactly that one program, one-program corpus run PASS, gate green, no new
DIFF. Counts at HEAD: **PASS 1,878 / DIFF 32 / BUILDFAIL 111 / REFUSED 7,136**.
See `experiments/2026-11-12-empty-literal-sibling-arm.md`.)

Previous entry: 2026-11-12 (iteration 950: an array/hash ELEMENT that is a
multi-line `if`/`unless`/`case` is parenthesized (`cr_emit_operand` now applies
`cr_is_multiline_ctl`, and `cr_emit_hash_key` wraps the key position), which
fixes the emitted-syntax error `expecting token ']', not ','`; the program then
needed its two poly union-read seams — the gated `sp_poly_at` kind dispatch for
an INTEGER index and `sp_poly_slice_dyn` for a Range index on a poly/union
receiver whose program defines `[]`, because Crystal's `String#[]` answers a
`Char` where Ruby answers the one-character String and no member spelling
reaches a program class's own `[]`. `test/poly_index_boxed_range`
BUILDFAIL→PASS byte-identically; manifest delta exactly 8 programs (the target
plus 7 that already carried a multi-line control form in a container element),
all re-run with 0 regressions and no new DIFF. Counts at HEAD: **PASS 1,877 /
DIFF 32 / BUILDFAIL 112 / REFUSED 7,136**. See
`experiments/2026-11-12-array-element-multiline-ctl.md`.)

Previous entry: 2026-11-12 (iteration 949: an ivar assigned a `yield` takes the
type its call sites' blocks answer — the new `cr_scan_yield_ivar_types` (before
every other pre-pass) sets an ivar whose every write is a `yield`/nil and whose
writing method's every visible call site passes a literal block with the same
concrete ARRAY tail to that array kind via `ivar_set_type`, so the declaration,
the write and the reader agree and nothing is boxed; the combinatorial arm also
claims `permutation` with NO count and a block (Ruby's default count is `size`)
as `.permutations.each` — `test/combinations_yield_ivar` BUILDFAIL→PASS
byte-identically; manifest delta exactly that one program; gate green. Counts at
HEAD: **PASS 1,876 / DIFF 32 / BUILDFAIL 113 / REFUSED 7,136**. See
`experiments/2026-11-12-yield-ivar-array-type.md`.)

Previous entry: iteration 948: an `each_with_object` seed is widened
in place when the block pushes a foreign kind — the new `cr_acc_seed_widens` in
`cr_scan_pin_flow` (the seed literal takes the boxed carrier, the accumulator
and the call's result local are pinned in `poly_arrays`), plus a boxed
`is_a?`/`kind_of?` arm (`sp_boxed_isa`), a boxed `message` arm
(`sp_boxed_message`), and the `poly_elems` exemption from the poly-parameter
refusal — `test/each_with_object_seed_widens` BUILDFAIL→PASS byte-identically;
manifest delta exactly two programs. Counts then at HEAD: **PASS 1,875 /
DIFF 32 / BUILDFAIL 114 / REFUSED 7,136**. See
`experiments/2026-11-12-each-with-object-seed-widen.md`.)

Previous entry: iteration 947: a method that merges hash PARAMETERS
into one of them emits the whole family as the boxed carrier — the new
`cr_scan_merge_param_family`, `poly_hash_params`, an arm in `cr_emit_param_ann`
and the `update`→`merge!` chain accepting a boxed receiver, plus the ivar write
arm no longer double-boxing a value that itself pins the slot —
`test/update_typed_and_boxed_param_sources` BUILDFAIL→PASS byte-identically;
manifest delta exactly three programs; gate green. Counts at HEAD: **PASS 1,874
/ DIFF 32 / BUILDFAIL 115 / REFUSED 7,136**. See
`experiments/2026-11-12-hash-merge-param-family.md`.)

Previous entry: iteration 946: an ivar fed a nilable parameter is declared
nullable (`cr_ivar_nilable_write` now also asks the analyzer's
`LocalVar.nullable_int`), and the ELEMENT read of a read-only boxed array
parameter is known boxed through the new `cr_param_sites_boxed` (every visible
call site hands an emitted boxed carrier), consulted only at `cr_recv_boxed`'s
one-index-read arm so the parameter itself is not claimed as a carrier —
`test/attr_reader_level_through_boxed_element` BUILDFAIL→PASS byte-identically;
manifest delta exactly that one program; gate green. See
`experiments/2026-11-12-ivar-nil-param-and-readonly-boxed-param.md`.)

Previous entry: iteration 945: `Hash#fetch`/`#dig` answer Ruby's
ordinary MISS for a key a typed Crystal Hash rejects at compile time — a nilable
or foreign key goes through the gated `sp_hash_fetch_any`/`sp_hash_fetch_d`/
`sp_hash_dig_at`, which locate the STORED key through `sp_hash_key_find` (Ruby
compares integers by value; an Integer never equals a Float/Bool), and the
KeyError reopen now carries `e.receiver` whenever the program reads it —
`test/hash_fetch_dig_nil_int_key` BUILDFAIL→PASS byte-identically; manifest
delta exactly 16 programs, all re-run (0 regressions, 0 new DIFF); gate green.
Counts at HEAD: **PASS 1,872 / DIFF 32 / BUILDFAIL 117 / REFUSED 7,136**. See
`experiments/2026-11-12-hash-fetch-nil-key.md`.)

Previous entry: iteration 944: the assigned `test/bundle_classd_19`
was MEASURED as three independent seams and parked by name in `BLOCKERS.md`;
the survey's clean singleton then landed — a user class named `Flags` collides
with Crystal's `@[Flags]` ANNOTATION, so `"Flags"` joins `cr_sp_renamed_leaf`'s
measured list and `test/op_method_bitwise` BUILDFAIL→PASS byte-identically;
manifest delta exactly one program; gate green. Counts at HEAD: **PASS 1,871 /
DIFF 32 / BUILDFAIL 118 / REFUSED 7,136**. See
`experiments/2026-11-12-boxed-bitop-and-flags-rename.md`.)

Previous entry: iteration 943: an ivar written a nil-branch conditional is
nilable — `cr_ivar_nilable_write` now asks `cr_value_may_nil_static`, so
`test/poly_count_nilable_user_count` BUILDFAIL→PASS; manifest delta exactly one
program; gate green. Counts then: PASS 1,870 / DIFF 32 / BUILDFAIL 119 /
REFUSED 7,136. See `experiments/2026-11-12-ivar-nil-branch-write.md`.

Earlier entry: iteration 942: a nil-storing `[]=` on a first-binding
empty hash marks the value slot nilable — `cr_local_hash_nilval` /
`cr_value_may_nil_static`, so `test_issue_3283` BUILDFAIL→PASS; manifest delta
exactly one program; gate green. The assigned `test/hash_chunk_pair_params` was
measured as five independent seams and PARKED in BLOCKERS.md. See
`experiments/2026-11-12-hash-nil-value-store.md`.

Earlier entry: iteration 941: Ruby's String padding with a STRING pad
landed — `ljust`/`rjust`/`center` through the gated `sp_ljust_s`/`sp_rjust_s`/
`sp_center_s` family (character width, the empty-pad `zero width padding`
ArgumentError raised before the width comparison, the pad restarting on each
side of `center`, the `SpStr`/`SpValue` unboxing arms and Ruby's NoMethodError
catch-all). `test/issue_3222` BUILDFAIL→PASS; manifest delta exactly two
programs; the 45 programs mentioning the three methods re-ran with the target
the only transition; gate green. Counts at HEAD: **PASS 1,868 / DIFF 32 /
BUILDFAIL 121 / REFUSED 7,136**. See
`experiments/2026-11-12-string-pad-methods.md`.)
Base commit: `4245799d6` (iteration 936; this commit adds 937–938)
Loop tooling (2026-11-10, this commit): the driver starts a FRESH session per
iteration and opens each turn with a HANDOFF block naming this file's `## NEXT`
item and the exact read ranges; the per-iteration status history moved to
`.agent-loop/state-archive.md`. Backend status is iteration 899.
Current milestone: **M3 — zero BUILDFAIL rows** (M1 closed at 1,047 PASS)
PASS **1,846** adopted from the driver's delta run `20261111-084748` (taken at
the iteration-916 HEAD; `crystal_corpus_gate.sh` PASS with 0 regressions over
the 1,797-baseline; that earlier baseline was adopted from the FULL run
`20261110-091117`). Its 55 transitions are exactly the forward steps
880–916 (no PASS regression), and the three owed inventory rows were
reconciled at this adoption (`test_dir_entries_children` and
`test_ivar_recv_before_boxed_index_user_brackets` added,
`test_nil_narrowing_flag_window` removed). **1,868 at HEAD** (iterations 917–941
landed after the run; 921 added one, 922 two, 923 one, 924 one, 925 one, 926
one, 927 one, 928 one, 929 one, 930 one, 931 one, 932 two, 933 one, 934 one,
935 one and 941 one). Iterations 942–951 add ten more (one each), so **1,878 at
HEAD**. The pre-adoption history follows:
**1,837 at HEAD** (iterations 880,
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
body rides an emitter-local; iteration 902 `Array#fill` with a foreign value
kind takes the boxed carrier; iteration 903 `IO#sync=` answers its argument on
every receiver kind; iteration 904 Ruby's `\u` codepoint escapes in a regexp,
compile-time for a literal and through the gated `sp_regexp_new_any` for a
computed pattern; iteration 905 `delete` on a boxed/poly receiver dispatches on
its runtime kind through the gated `sp_delete_any`; iteration 906 an index read
on a poly/union receiver (a local whose single write is a call, String key)
goes through the gated `sp_aref_any`; iteration 907 the begin/rescue VALUE
union -- the exception surface through `sp_*_any`, `KeyError#receiver` and a
stored Enumerator's `next` through `sp_iter_next`; iteration 908 `+`/`-`/`*`
on a poly/union receiver raise Ruby's exception class through one shared kind
predicate and a new `sp_sub_any` arm; iteration 909 a computed
`instance_variable_set` write of a mutable String widens the slot to
`String | SpStr` and keeps the handle); iteration 910 a rebinding to a bare
`[]` spells the same element type its declaration chose, so the local's
Crystal slot keeps one carrier; iteration 911 a setter on a CALL receiver binds
it once and answers its argument, with a `Hash` arm for `default=` and the
gated Hash default runtime; iteration 912 the nil-answering calls
(`eql?`/`nil?`/`hash`/`frozen?`) on a nilable user object; iteration 913
inherited initializers (a subclass's own `initialize` that skips an ancestor's
ivar makes it nilable, and the poly-ivar branch no longer re-declares an
inherited slot) and self-referential initializer values (a `self.m(...)` call
inside `initialize` is emitted bare; an ivar assigned a value mentioning `self`
is seeded with `uninitialized(T)`); iteration 914 the per-class `sp_ivar_set`
spells an arm for a container-typed ivar (`cr_ivar_slot_type`: a concrete
container unboxes through `sp_unbox_as`, a poly slot keeps the boxed value, a
Symbol slot reads `raw.as(Symbol)`, and a boxed carrier is refused by name), so
`instance_variable_set(:@a, [7])` is no longer silently dropped; DIFF
**33** (0 fixable; `test_comparator_block_arity`'s row is still owed at the
next adoption); BUILDFAIL **125 at HEAD** (iteration 934 moves
`test_dir_full_surface` out of the column);
EXITDIFF 2; BUILDTIMEOUT 0;
REFUSED **7,136** (2,023 emitted). Corpus is
**9,159** programs. `test/crystal_corpus_baseline.txt` is re-baselined from run
`20261111-084748` (1,846 PASS) with a clean inventory (33 rows).

Status (iteration 922 (loop 41), 2026-11-11): **ordered comparisons on a
poly/union value (2 BUILDFAIL→PASS).** `test/poly_user_relop_no_coerce` and
`test/time_cmp_nilable_operand` now translate byte-identically. The gated
`sp_rel_any(x, y, op)` dispatches on the receiver's kind (Int/Float across the
kinds, String/Symbol/Time, one `case` arm per program class that defines an
ordered operator with the operand narrowed to that class, Ruby's
`NoMethodError`/`ArgumentError` texts elsewhere) and the emit trigger claims
only statically-known shapes (a mixed-literal element read, or a union
parameter). `cr_select_narrow_class` narrows a
`select`/`filter`/`find_all` whose block VALUE is exactly
`param.is_a?(C)`/`kind_of?`/`instance_of?` on a program class over a mixed
literal (`.map { |x| x.as(C) }`). Manifest delta exactly 7 programs, all
re-run: 5 PASSes held, 2 gains, `test_poly_user_relop_object_result` held at
BUILDFAIL. Gate green, no new DIFF. See
`experiments/2026-11-11-poly-user-relop-no-coerce.md`.

Status (iteration 921 (loop 40), 2026-11-11): **a comparator block's loose answer
goes through Ruby's rb_cmpint (1 BUILDFAIL→PASS, 1 BUILDFAIL→DIFF owed).**
`test/sort_block_nil_compare.rb` answers its comparator with a mixed-literal
element read (`src = [1, nil, "s"]`, `src[1]`), typed
`Int64 | String | Nil`, which iteration 919's `Int32?` block restriction
rejected at build time. Ruby applies `rb_cmpint` to the answer (measured on
CRuby 4.0.9): nil and NaN are `comparison of A with b failed`; an Integer is
the comparison; a Float is its sign; any other kind is compared with 0, so a
String/Symbol raises `comparison of <Class> with 0 failed` and a Bool/Array
raises `NoMethodError`. A new gated
`sp_cmp_int(r, x, y) : Int32 forall U` implements that surface and the four
comparator helpers take `&block : (T, T) -> U`. The fold exposed a second
seam: a mixed-literal read selecting a comparison
(`[(b <=> a), "x"][0]`) was cast to the analyzer's Int64 spelling while
Crystal's `<=>` answers Int32, so `cr_masgn_elem_cast`/
`cr_fresh_literal_elem_ty` now spell a selected `<=>` element `Int32`.
Manifest delta is exactly 7 programs, all re-run: target BUILDFAIL→**PASS**
byte-identically, four PASSes held, `test_comparator_block_arity`
BUILDFAIL→DIFF (its one-parameter `sort { |x| x.length }` is an INCONSISTENT
comparator, so CRuby's qsort order is algorithm-defined; inventory row OWED at
the next adoption, family `sort-order`, structural). Counts at HEAD:
**PASS 1,851 / DIFF 34 / BUILDFAIL 136 / REFUSED 7,136**. Recorded in
`experiments/2026-11-11-comparator-loose-answer.md`.

Status (iteration 919 (loop 38), 2026-11-11): **a comparator block's nil answer
raises Ruby's exact ArgumentError (1 BUILDFAIL→PASS).**
`test/sort_block_nil_answer.rb` folds a comparator answer (`keys[a] <=> keys[b]`,
nil for NaN) and stopped at `sp_min_cmp(...)` "expected block to return Int32,
not (Int32 | Nil)". Measurement showed the `sort` half has NO build error:
Crystal's own `Array#sort` accepts a nilable block but raises its own text
(`Comparison of 2 and 1 failed`, operand values both sides), so a program that
prints the message diverges. The rung is: a gated `sp_cmp_fail(x, y) : NoReturn`
with the `sp_cmp_user` render; `sp_min_cmp`/`sp_max_cmp` take
`&block : (T, T) -> Int32 | Int64 | Nil` and fold nil into
`sp_cmp_fail(x, m)` (Ruby's pair order, measured: `comparison of Integer with 3
failed`); new gated `sp_sort_cmp`/`sp_sort_bang_cmp` (`Int32?` — Crystal's sort
order already differs from CRuby's qsort on an INCONSISTENT comparator, so an
Int64 answer keeps the build error instead of an order divergence); an emitter
arm claims `sort`/`sort!` with a comparator block on an array receiver, skipping
a block with a `break` (a captured block cannot break); the min/max arm emits
the fail helper. Manifest delta is exactly the 7 emitted comparator programs
(4 PASS held, 3 BUILDFAILs held at their next seams), 0 new DIFF, gate green.
Counts at HEAD: **PASS 1,849 / DIFF 33 / BUILDFAIL 139 / REFUSED 7,136**.
Recorded in `experiments/2026-11-11-comparator-block-nil-answer.md`.

Status (iteration 918 (loop 37), 2026-11-11): **the mutable-String
block-parameter rung landed whole (1 BUILDFAIL→PASS).**
`test/iter_elem_handed_to_appender.rb` translated in its measured three pieces.
(1) `cr_value_is_spstr_array_lit` + `cr_read_is_spstr_elem_param` teach the
`String | SpStr` parameter scan that a block's FIRST parameter over an Array of
mutable Strings holds the handle, so the callee's parameter accepts it. (2) The
two `sp_mut_slice` arms clear `nil_ok` while emitting the receiver (a mutating
receiver needs the handle, not `a[0]?` — a latent bug for any
`p x[i][start, len]`). (3) `x.freeze` on a definite String emits
`SpFrz.freeze(<expr>)` (registry keyed by `object_id` for a Reference) and a
program with a freeze call emits the gated `sp_str_shovel_frz` overloads whose
String arms call `SpFrz.check`, selected by the `<<`-on-a-`String | SpStr`
parameter arm; the shared prelude is unchanged. Manifest delta exactly 14
programs; a 361-program targeted run (`*.freeze` + every `a[i][x, y]` shape) and
a 4-program run of the changed programs outside it show 0 regressions. Gate
green, no new DIFF. Counts at HEAD: **PASS 1,848 / DIFF 33 / BUILDFAIL 140 /
REFUSED 7,136**. Recorded in
`experiments/2026-11-11-mutstr-block-param-frozen-element.md`.

Status (iteration 917 (loop 36), 2026-11-11): **a statically frozen String
receiver raises Ruby's FrozenError (1 BUILDFAIL→PASS).**
The assigned item was the mutable-String block-parameter marking over
`iter_elem_handed_to_appender` and `string_concat_value_snapshot`. Measurement
disproved the premise for the second program: its first error is inside
`sp_concat_n` (`undefined method 'concat' for String` — Crystal 1.21 removed
`String#concat`), and its receiver `frozen = "frozen".freeze` means Ruby raises
`FrozenError`. `cr_recv_is_frozen_string` proves a definite String receiver
frozen (an inline `<string>.freeze`, or a local whose only write in its own
scope is one, through parentheses) and `concat`/`<<` on it emit
`(begin; __spfzN = <recv>; raise FrozenError.new("can't modify frozen String:
#{__spfzN.inspect}"); end)` — Ruby's exact message, receiver evaluated once.
`test_string_concat_value_snapshot` BUILDFAIL→**PASS**; manifest delta exactly
one program; a 3-program run (target plus `test_frozen_instance_variable_set`
and `test_object_freeze_flag`) is 3 PASS, 0 regressions. Gate green, no new
DIFF. The same turn ADOPTED the driver's delta run `20261111-084748` (1,846
PASS, 0 regressions) as the baseline and reconciled its three owed inventory
rows. The block-parameter marking itself is corpus-neutral for the first
program: with the parameter hand-marked `String | SpStr` it advances to a
`p`-argument nil-tolerance flag leaking into a mutating receiver
(`sp_mut_slice(n[0]?)`), and then to the frozen bit flowing through a container
element into a block parameter — three seams, recorded in
`experiments/2026-11-11-frozen-string-concat.md` and in `## NEXT`.

Status (iteration 916 (loop 35), 2026-11-11): **the frozen model for a user
object (8 REFUSED→PASS), the frontier's assigned item.**
A program that mentions `freeze`/`FrozenError` now emits `class FrozenError <
Exception` plus `module SpFrz` (an identity registry: `Reference#object_id`,
`hash` for a value type) with `freeze` (answers the receiver), `frozen?` and
`check` raising Ruby's `can't modify frozen <class>: <inspect>`. The
`freeze`/`frozen?` call arms claim a definite user object or a poly/unknown
(non-nilable, non-boxed) receiver, a bare call is `self`, and a program-defined
method still wins; the static answers for immediates and no-freeze programs are
untouched. Mutations check at the WRITE, not at method entry: the plain ivar
write and its value-position twin (`def poke = (@x = 2)`, a separate arm), the
compound write, the synthesized attr writer, a Struct's member writer and its
`[]=` overloads, and `sp_ivar_set` (after the caller evaluated the value, as
Ruby does). Emitter gaps fixed on the way: `initialize` must not be wrapped
(Crystal's not-initialized check), `e.message`'s class-name fallback is a
non-nil String so the union-`sub` refusal no longer claims it,
`sp_store_insert_any` applies Ruby's insert rule (pad with nil; negative index
from the end + 1) on the boxed carrier, a value-position `repeated_permutation`
answers its receiver, a non-literal-Symbol `instance_variable_set/get` refuses
by name, and the `sp_ivar_set`/`sp_ivar_get` receiver is parenthesized (a
multi-line `case` receiver broke the argument list).

Measured over the 856-program freeze/insert/permutation subset and 168 further
`instance_variable_*`/`FrozenError` programs: **8 REFUSED→PASS**
(`bareword_freeze`, `freeze_user_object`, `frozen_instance_variable_set`,
`issue_3078`, `ivar_set_array_widen`, `object_freeze_flag`,
`object_identity_predicates`, `user_value_object_freeze`) with **0 PASS
regressions**; 1 REFUSED→**DIFF** (`dir_entries_children`, whose inventory row
is OWED at the next adoption: CRuby's `No such file or directory @
dir_initialize - …` against Crystal's `Error opening directory: …`) and 4
REFUSED→BUILDFAIL exposures at each program's next seam
(`gc_ivar_set_receiver_root`, `iter_elem_handed_to_appender`,
`sort_block_nil_answer`, `string_concat_value_snapshot`). `poly_ivar_set_frozen`
stays REFUSED on the parked Struct value model. Manifest delta is exactly 36
programs, all reviewed. Gate green. Counts at HEAD: **PASS 1,845 / DIFF 33 /
EXITDIFF 2 / BUILDFAIL 143 / REFUSED 7,137** (2,023 emitted). See
`experiments/2026-11-11-frozen-object-model.md`.

Status (iteration 915 (loop 34), 2026-11-11): **the element-wise rebox for
`instance_variable_set` into a boxed carrier (no PASS change).**
The shape iteration 914 refused by name — and the `TY_POLY_ARRAY` declaration
refused one step earlier — is now translated. A poly-array ivar is declared as
the boxed carrier (`Array(SpValue)`) exactly when an `instance_variable_set`
in its own class targets it (`cr_ivar_set_targeted`); the plain write boxes an
array value in both statement and VALUE position (`cr_emit_carrier_store`,
`sp_boxed_arr`); the call site emits `sp_box(sp_boxed_arr(<expr>))`; and the
writer arm stores `val.raw.as(SpBox(Array(SpValue))).val` (naming the SpBox
instantiation, because `sp_unbox_as` reads `.val` as the union of every SpBox
instantiation and then cannot cast). A non-array argument and the HASH carrier
stay named refusals. The general (ungated) declaration was measured and
NARROWED: it gave 4 REFUSED→PASS but also 4 REFUSED→DIFF, the boxed array's
`==`/identity surface being a later rung. Manifest delta is 5 programs (all
held), the 96-program `instance_variable_set` family re-ran with no
regression, and three CRuby probes agree byte-for-byte.
`test/ivar_set_array_widen.rb` now clears both old refusals and stops on
`freeze if @a.size > 4` only. Gate green. See
`experiments/2026-11-11-ivar-set-boxed-carrier-rebox.md`.

Status (iteration 914 (loop 33), 2026-11-11): **the `sp_ivar_set` arm for a
container-typed ivar (1 DIFF→PASS).**
`o.instance_variable_set(:@x, v)` is answered by a per-class `sp_ivar_set`
whose `case` had arms only for the scalar kinds and user classes, so an
`Array(...)`/`Hash(...)` ivar matched no branch and the write vanished with no
build error (`x.instance_variable_set(:@a, [7])` kept `[1]`). The new
`cr_ivar_slot_type` spells an ivar's declared SLOT type in the declaration's
own branch order and the arm unboxes the boxed value into it: a concrete
container through `sp_unbox_as(val, <slot type>)` (Crystal cannot cast between
array element types), a `TY_POLY` slot keeps `val` (it IS the boxed SpValue), a
Symbol slot reads `val.raw.as(Symbol)` (the runtime `sp_unbox_sym` does not
compile — `String#to_sym` does not exist — and was never instantiated), and a
boxed CARRIER slot (`Array(SpValue)`/`Hash(SpValue, SpValue)`, the
empty-literal pin) is refused BY NAME because storing into it needs an
element-wise rebox (no corpus program reaches it). Probes for the int, float,
string, bool, hash, array, nulled, inherited-through-a-subclass and symbol
shapes are byte-identical to CRuby. Manifest delta is EXACTLY one program (all
69 `instance_variable_set` corpus programs were emitted and compared), and a
69-program corpus run moves only
`test_array_push_stmt_ivar_set_by_name` **DIFF→PASS** with no PASS regression
(see `experiments/2026-11-11-ivar-set-container-arm.md`).

Status (iteration 913 (loop 32), 2026-11-11): **inherited initializers and
self-referential ones (5 BUILDFAIL→PASS).**
The five-program `this 'initialize' doesn't initialize instance variable '@x'`
cluster is TWO checks. (A) An INHERITED ivar that a SUBCLASS's own
`initialize` never assigns — Ruby's subclass constructor does not run the
parent's, and Crystal checks every `initialize` in the hierarchy: the new
`cr_subclass_init_skips_ivar` declares the owner's slot nilable when an emitted
subclass defines its own `initialize` without assigning it (a subclass with no
`initialize` inherits the ancestor's and keeps the concrete type). (B) A CYCLE:
an initialize value whose Crystal type depends on the class being complete
(`@a = self.size(n)`; `@hand = Hand.new(self)` with `Hand` holding `@owner :
Reel`) — Crystal then calls the ivar uninitialized AND stops scanning the rest
of the body, so later innocent assignments fail too. Two measured pieces: a
call on `self` inside `initialize` is emitted BARE (`cr_self_call_bare`; the
bare spelling compiles, answers the same method, beats a same-named top-level
def and is not shadowed by a parameter), and an ivar assigned a value that
mentions `self` in a VALUE position is preceded by `@x = uninitialized(T)`
(`cr_value_mentions_self_value` + `cr_ivar_seed_type`) — no side effect,
immediately overwritten, declaration type unchanged (`T?` instead forces every
read to assert). The poly-ivar declaration branch also stopped re-declaring an
INHERITED slot (it had contradicted the owner's new `SpValue?` and regressed
`test_bundle_classd_46` on the first attempt; the targeted subset caught it).
Manifest delta is 18 programs, all re-run: 5 BUILDFAIL→**PASS**
(`test_issue229_uncalled_cls_method`,
`test_inherited_factory_poly_param_narrow_attr`,
`test_value_class_self_call_in_initialize`, `test_super_initialize_begin_else`,
`test_super_initialize_tail_rescue_mod`), 2 BUILDFAIL→**DIFF** with rows owed
(`test_array_push_stmt_ivar_set_by_name`: the class's `sp_ivar_set` has no arm
for an ARRAY-typed ivar, so `instance_variable_set(:@reel, [100])` is dropped;
`test_ivar_recv_before_boxed_index_user_brackets`: `SpValue#[]` has no arm for a
user class that defines `[]`), 11 unchanged, 0 PASS regressions. Gate green.
Counts at HEAD: **PASS 1,836 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 139 / REFUSED
7,150**. Recorded in
`experiments/2026-11-11-initialize-explicit-ivar.md`.

Status (iteration 912 (loop 31), 2026-11-11): **nil-answering calls on a
nilable user object (1 BUILDFAIL→PASS).**
`test/nil_answer_user_object` holds a `Box | Nil` slot and calls the whole
nil-answering surface on it; four calls did not compile. `eql?`: `Box` defines
its own, so `cr_user_method_ok` suppressed the existing nilable arm and the
union had no `eql?` on `Nil` -- the gated `sp_eql_opt` answers `b.nil?` for a
nil receiver (Ruby's `NilClass#eql?`) and the class's own method otherwise,
claimed through the new `cr_recv_is_nilable` (`cr_value_maybe_nil` or a
`nilable_locals` pin). `nil?`: the `sp_nil_pred` arm asserted its receiver, so
it now emits it with `nil_ok` set (`sp_nil_pred` answers false for a union and
the trailing `x.nil?` is what answers NilClass's true). `hash` joins the
nil-tolerant name list (`nil.hash` exists in Crystal, and Ruby's own value is
randomized per process so only self-comparison is observable). `frozen?`:
Crystal's `Nil` has none while Ruby answers true -- the gated `sp_frozen_opt`.
Manifest delta is exactly two programs: the target BUILDFAIL->**PASS**,
byte-identical to CRuby, and `test_issue_3014` (a `MatchData | Nil` `.hash`
now reads nil-tolerantly; re-ran PASS). Gate green, no new DIFF, no
regression. Counts at HEAD: **PASS 1,831 / DIFF 31 / EXITDIFF 2 / BUILDFAIL
146 / REFUSED 7,150**. Recorded in
`experiments/2026-11-11-boxed-transform-parked-nil-answers.md`, which also
parks the assigned `test/boxed_transform_poly_answer` (three unimplemented
String methods, one of them `tr_s`, plus a fresh-mutable-answer decision for
the whole transform family) in BLOCKERS.md.

Status (iteration 911 (loop 30), 2026-11-11): **a union setter and Hash
defaults (1 BUILDFAIL→PASS).**
`test/poly_writer_builtin_default` calls `counted_default(t).default =
next_value` on a `DefaultOwner | Hash` union. Four measured pieces: the
poly-setter arm accepts a CALL receiver (bound once in `__spsetrN`; in VALUE
position the argument is bound into `__spsetvN` after the receiver and
ANSWERED, because Crystal's `o.x = v` answers the writer's own value while Ruby
answers the argument); the same arm gains a `when Hash` arm for `default=` only
(`sp_hash_default_set`, boxing for the `Hash(K, SpValue)` carrier; a `when
Hash` arm over a union with no Hash member compiles, so no union-member
evidence was needed); a `default` READ on a `TY_POLY` receiver dispatches per
program class plus Hash, else Ruby's NoMethodError; and the runtime reopens
`class Hash(K, V)` with `sp_default=`/`default` (Crystal has neither) whose
stored value also feeds `@block`, so `Hash#[]` answers it — plus
`sp_aref_any`'s Hash arm becoming `has_key? ? h[k]? : h.default` and accepting
a SYMBOL key. Manifest delta exactly two programs (the target and
`test_nullable_poly_hash_arg_unbox`, re-run byte-identical); a 28-program
subset shows one transition, the target, with no other status change. Gate
green, no new DIFF, no regression. Counts at HEAD: **PASS 1,830 / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 147 / REFUSED 7,150**. Recorded in
`experiments/2026-11-11-poly-writer-builtin-default.md`.

Status (iteration 910 (loop 29), 2026-11-11): **a rebinding to `[]` keeps the
declaration's array carrier (1 BUILDFAIL→PASS).**
`test/iter_bound_evaluated_once` rebinds one top-level accumulator once per
statement (`a = []` before each iterator). The FIRST binding is declared
`a : Array(Int64) = [] of Int64` because the local-write wedge asks
`cr_find_pushed_elem` (every push into `a` is an Integer), but each later
rebinding took `cr_empty_literal_kind`, which only reads the analyzer's type of
the empty literal (poly) and emitted `Array(SpValue).new` — so Crystal rejected
the slot ("type must be Array(Int64), not (Array(Int64) | Array(SpValue))")
and the pushes after that pin boxed their elements. The rebinding arm now asks
the SAME `cr_pushed_spstr`/`cr_find_pushed_elem` question the declaration asks
and emits `[] of T` when it resolves; a widened/unknown/refused scan keeps the
existing boxed fallback and its pin. Manifest delta is exactly two programs
(the target and a neutral `test_split_whitespace_with_nul` re-emission), both
re-ran PASS; gate green, no new DIFF, no regression. Counts at HEAD:
**PASS 1,829 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 148 / REFUSED 7,150**.
Recorded in `experiments/2026-11-11-iter-bound-empty-literal-rebind.md`.

Status (iteration 909 (loop 28), 2026-11-11): **a mutable String stored by
`instance_variable_set` keeps the handle (1 BUILDFAIL→PASS).**
`test/ivar_set_shared_string_slot` writes `@text` only through
`o.instance_variable_set(:@text, s)` (`s = +"abc"`), then mutates both `s` and
the reader's answer; Ruby prints `"abc!?"` twice because they are one String.
The emitted class declared `@text : String?`, so the synthesized `sp_ivar_set`
arm stored `sp_unbox_s(val)` (a copy) and the getter's `<<` was a raw String
method Crystal does not have. Three pieces: `cr_ivar_set_writes_spstr` sees the
computed write (literal Symbol name, receiver of the declaring class or `self`,
value a mutable String) and both `cr_ivar_is_spstr` and
`cr_scan_ivar_written_spstr` consult it, so the declaration, the setter and
`cr_call_returns_spstr_ivar` agree on `String | SpStr`; the order problem is
solved by `cr_value_is_spstr_unordered`, which follows a local to its single
write and asks the write's VALUE (a class declaration is emitted before the
statements that bind their locals); and the `sp_ivar_set` arm now binds
`__spiv<N> = val.raw` and keeps the SpStr arm instead of copying (a plain
ternary over `val.raw` does not compile — its arms' union is the whole `Raw`).
The hand-patched emitted program was byte-identical to CRuby before landing.
Manifest delta exactly two programs (the target and
`test_issue_3227_reflection_reads`, which re-emits the shared class header);
both re-ran PASS, 0 regressions, 0 new DIFF; gate green. Counts at HEAD:
**PASS 1,828 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 149 / REFUSED 7,150**.
Recorded in `experiments/2026-11-11-ivar-set-shared-string-slot.md`.

Status (iteration 908 (loop 27), 2026-11-11): **`+`/`-`/`*` on a polymorphism
raise Ruby's exception class (1 BUILDFAIL→PASS).**
`test/poly_arithmetic_invalid_raises` asks four non-numeric receivers (nil,
`true`, `:token`, a Hash) for `+`, `-` and `*` and prints `error.class`: Ruby
answers `NoMethodError` for all twelve (the receiver's KIND has no such
operator) and `TypeError` for `1 + "x"` / `1.5 + "x"`; the emitted program
answered `TypeError` for the first group and had no `-` arm at all (`undefined
method '-' for Bool`). One shared kind predicate now answers both spellings:
`sp_binop_knows(x, op)` (Int/Float/String/SpStr/Array have `+`, Int/Float/Array
have `-`, every other kind has neither), `sp_binop_recv_name`/`sp_binop_arg_name`
render Ruby's message names, and `sp_binop_bad` raises Ruby's NoMethodError or
the existing per-kind TypeError — emitted only when the `+`/`-` helper is used.
`sp_add_any`'s generic arm delegates to it (and its emitter arm now requests
`class NoMethodError`), and a new `uses_sub_any` arm emits `-` on a POLY/union
receiver through `sp_sub_any` (Int/Float/Array arms) with the same guards as the
`+`/`*` arms. `*` was left untouched (`sp_mul_any`'s generic arm already answers
NoMethodError for the kinds that have no `*`). The hand-patched emitted program
was byte-identical to CRuby AND to `.expected` before landing. Manifest delta 58
programs (every `sp_add_any` user plus the target), all re-run: 50 PASS / 8
BUILDFAIL, the target the only forward transition, no regression, no new DIFF
(the second transition is the stale baseline row of
`test_struct_each_with_index_blockless`). Counts at HEAD: **PASS 1,827 / DIFF 31
/ EXITDIFF 2 / BUILDFAIL 150 / REFUSED 7,150**. Recorded in
`experiments/2026-11-11-poly-arithmetic-invalid-raises.md`.

Status (iteration 907 (loop 26), 2026-11-11): **the begin/rescue VALUE union
(1 BUILDFAIL→PASS).**
`test/issue_3120` binds locals to a `begin … rescue KeyError => x; x end` VALUE,
whose Crystal type is the union of the body's value and the rescued exception
(`Int64 | KeyError`) while the analyzer types it as the exception alone. Three
pieces, each gated to its own shape: (a) `key`/`receiver`/`message`/`result` on
a LOCAL whose single write is a rescue-bearing begin go through
`sp_key_any`/`sp_receiver_any`/`sp_exc_message_any`/`sp_exc_result_any` (the
exception arm answers, the unrestricted arm raises Ruby's NoMethodError), with
`key`/`receiver` further gated on the clause naming KeyError and all four on
`!cr_any_method_named`; (b) the two Hash `sp_hash_fetch` overloads set a new
`sp_receiver` (`sp_box(h)`) so `KeyError#receiver` answers the object the
failing method ran on (the `ENV.fetch` helper keeps nil — recorded residual);
(c) a value-position `next` on a stored blockless `each`-over-an-array-literal
local goes through `sp_iter_next(it, src)`, which raises Ruby's StopIteration
with `sp_box(src)` for `#result`, because Crystal's `Iterator#next` RETURNS the
`Iterator::Stop` sentinel (probed) so a rescue never ran. Manifest delta is
exactly two programs (the target and the baselined PASS
`test_poly_enumerator_size`, which reaches the same helper); the 2-program
subset run reports 2 PASS, 0 regressions. Counts at HEAD: **PASS 1,826 / DIFF
31 / EXITDIFF 2 / BUILDFAIL 151 / REFUSED 7,150**. Recorded in
`experiments/2026-11-11-issue-3120-exc-union.md`.

Status (iteration 906 (loop 25), 2026-11-11): **an index read on a poly/union
receiver goes through the gated `sp_aref_any` (1 BUILDFAIL→PASS).**
`test/return_unify_int_vs_pointer`'s `def f(value)` has an explicit early
`return value` (an Int64) and an implicit hash-literal tail, so Crystal infers
`Hash(String, String) | Int64` and the caller's read `r2["k"]` stopped at
`undefined method '[]' for Int64`. The helper carries Ruby's two answers: a Hash
arm (`h[k]?`, Ruby's nil on a miss) and a catch-all raising Ruby's
`undefined method '[]' for an instance of <class>` through `sp_ruby_class_name`;
Crystal resolves the union argument per member. An ungated arm regressed SIX
baselined PASSes (five `ENV` reads, which have their own nil-returning path, and
one block parameter holding a Struct read by member name), so the arm is
restricted to a LOCAL receiver whose single write is a CALL
(`cr_local_write_call`) and skipped when any scope in the program is named `[]`.
Manifest delta exactly five programs (the target BUILDFAIL→PASS, three
baselined PASSes that reach the helper, and `test_poly_recv_aset_poly_key` still
BUILDFAIL at its `Hash#[]=` key-kind seam); the 5-program subset run reports
4 PASS / 1 BUILDFAIL, 0 regressions. Counts at HEAD: **PASS 1,825 / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 152 / REFUSED 7,150**. Recorded in
`experiments/2026-11-11-aref-poly-union.md`.

Status (iteration 905 (loop 24), 2026-11-11): **`delete` on a boxed/poly
receiver dispatches on its kind (1 BUILDFAIL→PASS).**
`test/poly_delete_dispatch` reads four keys out of one `Hash(Symbol, union)`, so
each local is `Array(Int64) | Hash(String, Int64) | Int64 | String` and the
program stopped at `undefined method 'delete' for Int64`. The poly `sp_*_any`
family gains `sp_delete_any`: an Array arm (`a.delete(v)`, Ruby's last-equal-
object-or-nil), a Hash arm that finds the key through the Hash protocol
(`x.class == k.class && x == k`, then `h.delete(found)` — Ruby's nil on a miss,
so a concrete Hash with a foreign-typed key lands too), String arms for a
String and a mutable-`SpStr` charset, a TypeError arm for another argument kind,
and the catch-all raising Ruby's `undefined method 'delete' for an instance of
<class>` via `sp_ruby_class_name`. Crystal resolves the union per member and
prefers the specific arms, so the same call serves every line of the test. Two
measured traps gated the arm: `ENV.delete` keeps Crystal's own method, and a
POLY receiver may be a user object with a PROGRAM-defined `delete`
(`test/share_strings_builtin_fallback_arguments` regressed PASS→DIFF), so the
arm is skipped when any scope in the program is named `delete`.
`test/poly_delete_dispatch` BUILDFAIL→**PASS** byte-identically to CRuby; the
manifest delta is exactly five programs (the target, two baselined PASSes that
reach the helper, two BUILDFAILs that stay BUILDFAIL) and the 5-program subset
run reports 3 PASS / 2 BUILDFAIL with no other transition. Gate green, no new
DIFF. Counts at HEAD: **PASS 1,824 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 153 /
REFUSED 7,150**. Recorded in
`experiments/2026-11-11-poly-delete-dispatch.md`.

Status (iteration 904 (loop 23), 2026-11-11): **Ruby's `\u` codepoint escapes
in a regexp (1 BUILDFAIL→PASS).**
Ruby's `\uHHHH` names one codepoint and `\u{...}` a whitespace-separated LIST
of them (`\u{61 62}` is the two characters `ab`), while PCRE2 has no `\u` escape
at all; the program's tail block also feeds eight INVALID patterns to
`Regexp.new(src)` through a loop variable, where the compile-time literal arm
cannot apply and Crystal raises `ArgumentError` for what CRuby raises a
catchable `RegexpError`. `cr_re_rewrite_unicode` (with `cr_re_put_cp`) expands
a valid sequence to UTF-8 with every regex metacharacter escaped (`\u{2e}` is a
literal dot, `\u{5c}` a backslash) and is applied to regexp LITERALS
(`cr_emit_regex_pat`, escaping the delimiter) and to the `Regexp.new("literal")`
pattern after its engine check. A COMPUTED pattern emits the gated
`sp_regexp_new_any`, whose Crystal mirror raises Ruby's own four `\u` texts and
turns Crystal's `ArgumentError` into `SpNamedError("RegexpError", …)`, decided
by a pre-scan that mirrors the emitter's condition. `test/regexp_unicode_escape`
BUILDFAIL→**PASS** byte-identically; the manifest delta is exactly nine
programs (the target plus eight baselined PASSes reaching the same helper
through a computed `Regexp.new`), all nine re-ran through the corpus harness,
9 PASS, no new DIFF. Gate green. Counts at HEAD: **PASS 1,823 / DIFF 31 /
EXITDIFF 2 / BUILDFAIL 154 / REFUSED 7,150**. Recorded in
`experiments/2026-11-11-regexp-unicode-escape.md`.

Status (iteration 903 (loop 22), 2026-11-11): **`IO#sync=` answers its argument
on any receiver kind (1 BUILDFAIL→PASS).**
Ruby's `IO#sync=` takes ANY value, sets the mode from its truthiness and
ANSWERS that value (rb_io_set_sync ends with `return sync`); on a non-IO
receiver it raises NoMethodError (`undefined method 'sync=' for an instance of
String`, `for nil` for nil). Crystal's setter takes a Bool and answers it, and
a union receiver (`x = [io, 1][ARGV.size]` is `IO::FileDescriptor | Int64`) has
no single `sync=` at all, so `test/io_sync_assign_value` stopped at
`expected argument #1 to 'IO::FileDescriptor#sync=' to be Bool, not Symbol`;
the desugared `io.public_send(:sync=, "yes")` also leaked `true` where Ruby
answers `"yes"`. The `sync=` arm now routes every IO-ish receiver — `TY_IO`, a
known stream constant, and the new `cr_recv_may_io_mixed` (an index read of a
MIXED array literal, or a local whose only write is one) — through the gated
`sp_io_sync_assign`: the `IO` overload sets `io.sync = (v != nil && v != false)`
and returns `v`, the unrestricted overload raises Ruby's NoMethodError text
(Crystal's union dispatch picks the IO arm per member). A new
`cr_io_sync_assign_call` makes both generic setter-value wrappers skip this
call, since the helper already answers the argument (and the tap form would
have handed the raw value to the Bool setter, evaluating the receiver after
the argument where Ruby evaluates it first).
`test/io_sync_assign_value` BUILDFAIL→**PASS** byte-identically to CRuby; the
manifest delta is exactly two programs (the other, `test_io_pipe_sync_write`,
held PASS in a 2-program corpus run). Gate green, no new DIFF. Counts at HEAD:
**PASS 1,822 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 155 / REFUSED 7,150**.
Recorded in `experiments/2026-11-11-io-sync-assign-value.md`.

Status (iteration 902 (loop 21), 2026-11-11): **`Array#fill` with a value of a
foreign element kind takes the boxed carrier (1 BUILDFAIL→PASS).**
`[1, 2, 3, 4, 5].fill("x", 1, 2)` reaches Crystal's native
`Array(Int64)#fill` (BUILDFAIL) because the `odd_fill` routing gate only
inspected the OFFSET/LENGTH kinds; Ruby widens the array in place. A literal's
id (or the literal a local's only write is) is now marked in `arr_box_lits` by
`cr_scan_fill_boxing` when the VALUE's element token differs from the literal's,
so the literal is emitted `([sp_box(1), …] of SpValue)` and `cr_fill_recv_boxed`
routes the call through `sp_arr_fill` (whose `sp_fill_elem(a : Array(SpValue),
v)` already boxes). A mutable-String value is skipped — Ruby stores that same
object, and the boxed carrier would hold a copy (`test_array_fill_string_alias`
stays REFUSED). The one-argument refusal arm skips a boxed receiver, so
`[1,2,3].fill("x")` lands too; compatible values keep the native spelling.
`test/array_fill_incompatible` BUILDFAIL→**PASS** byte-identically to CRuby;
manifest delta exactly that program; a 40-program `*fill*`/array subset run
reports 12 PASS / 28 REFUSED with no transition beyond the target. Gate green.
Counts at HEAD: **PASS 1,821 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 156 / REFUSED
7,150**. Recorded in `experiments/2026-11-11-array-fill-incompatible.md`.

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

Next: **re-survey the refusal/obstacle frontier from the newest full corpus run**
(`scripts/crystal_obstacle_survey.sh`, and `scripts/crystal_buildfail_survey.sh`
over the newest run dir), then take the largest bucket whose fix is a RUNG (one
change that moves a family), not a singleton. The exception-class lever this
iteration measured is now closed as far as it can go: 193 of the 201
sole-obstacle programs are `rescue <Ruby-named class>` clauses, and claiming
those is blocked on RAISE-SITE faithfulness, not on the mapping (measured: 42 of
the 201 become wrong answers for 17 gains — see
`experiments/2026-11-13-ruby-exception-classes-mapped.md`, whose measurements
are the reason BLOCKERS records this rung as parked). The recorded sub-causes of
those 42 are 11 `Index out of bounds` (the parked nil-extension element read),
2 nil-assert receiver sites, and a tail of one-each (`beginless range`,
`strftime`, `squeeze!` on a mutable String, `Money` coercion, ...).

Residual of iteration 964 (measured; do NOT re-measure the wholesale mapping):
`rescue NoMethodError`/`TypeError`/`NameError`/`RangeError` refuses by name, and
`cr_exc_declared_class` is the gate. `cr_exception_name` answers all four, so a
program that only RAISES one, subclasses one, or reads `.class` on one
translates. The remaining Ruby exception names (`SystemCallError`,
`FloatDomainError`, `IOError`, `LocalJumpError`, `SystemStackError`,
`SocketError`, `UncaughtThrowError`, `LoadError`, `SystemExit`) stay refused:
each needs its own runtime class and its raise sites audited.

Then (unchanged): residual of iteration 962's sibling note: the boxed Array
`concat` — a `concat` through a boxed `SpBox(Array(T))` raw keeps the
`NoMethodError` arm (Ruby's `Array#concat` widens in place; the `<<` shovel has
the same recorded gap), needing the boxed-container model.

Exposures of iteration 956 (each was REFUSED at the 1,882 baseline, so none is a
regression): `test_kernel_reopen_public_receiver` and
`test_object_reopen_implicit_self` are now BUILDFAIL on Crystal's
`there's no self in this scope` — a top-level `self.m(...)` / a top-level `me`
answering self needs the top-level-self model, NOT this rung; and
`test_object_method_ivar_append_handle` is BUILDFAIL inside `sp_concat_n`'s
generic body (`undefined method 'concat' for SpValue`, the residual recorded at
iterations 917–918). The 94 corpus programs that reopen `class Object`/`module
Kernel` are the frontier this rung opened: the `object_method_ivar_*` cluster is
parked on bigger representation items (a BasicObject subclass, class-method and
top-level ivars, poly ivars) and the `kernel_reopen_*` cluster on
keyword/rest parameters and `&block`.

Residual of iteration 955 (reached by no corpus program): a callee parameter
whose hash holds SpValues (`Hash(String, SpValue)` and friends) still receives
the boxed `Hash(SpValue, SpValue)` literal while its own annotation says
otherwise; routing it needs the boxed-container model.

Residual of iteration 954 (no corpus program): `sp_cmp_any`'s Array arm uses
OBJECT identity (`x.same?(y)`), where Ruby's guard is per recursion PAIR — two
DISTINCT arrays holding themselves still recurse without bound. A self-holding
local bound to an ARRAY LITERAL (`r = [1, 2]; r.push(r)`) keeps the existing
widened-literal path (not measured against the new arm), and an aliased value
(`r = other; r.push(r)`) is deliberately left alone because `sp_boxed_arr`
copies.

Residual of iteration 953 (no corpus program): a NILABLE Bool receiver
(`Bool?`, Ruby's `NilClass#&` answers false and `NilClass#|`/`#^` answer from
the operand's truthiness) keeps its build error — `cr_bool_bitop_truthy` requires
a statically definite `TY_BOOL`, and Crystal's `Nil` has none of the three
operators. The `@x |= v` ivar form is still refused by name for a non-arithmetic
operator (the ivar arm's own rule).

PARKED at 952 (measured, do NOT re-measure): `test/dup_untyped_index_write_shape`
is the boxed-CONTAINER model, not the `Integer#[]` bit protocol the previous
note proposed. With the `dup`-to-SpStr misdetection hand-patched to
`copy = node.dup`, the first call site fails at
`expected argument #2 to 'Array(SpValue)#[]=' to be SpValue, not (Int64 | SpValue)`
(before any `[]`-for-Int64 error), because Ruby's `copy[0] = v` widens the
container in place and Crystal's typed containers cannot; `copy` must be a
dynamic boxed Array/Hash carrier. Its `cr_local_mutated_string` `[]=` evidence
on a POLY `dup` receiver is a real but corpus-neutral misdetection (narrowing it
alone buys no PASS).

Residual of iteration 952 (no corpus program): a `dig` argument that is a
program-defined method named `dig` on the receiver keeps its own path
(`cr_user_method_ok`), and a BOXED-key Hash receiver (`cr_recv_pin_kind == 2`)
keeps its native path although its `Hash#dig` miss is the same KeyError.


Residual of iteration 951 (no corpus program): `cr_empty_literal_sibling_elem`
only claims a LOCAL READ as the other arm; an empty literal beside a CALL or a
non-empty literal keeps the boxed fallback (the analyzer's own type for the
literal is what the arm before it consults). Its sibling question is the same
push evidence the local's declaration uses, so a local pushed a foreign kind
after the conditional keeps the boxed carrier.

Residual of iteration 950 (no corpus program): the two new helpers cover a
program class's own `[]` but a poly receiver holding a HASH with an Integer key
still misses (a Hash member with `i` answers nil-or-value in Ruby; `sp_poly_at`
raises NoMethodError there), and a Symbol/Regexp index on the integer arm is
untouched. The multi-line-control wrap is applied at element/operand and hash
KEY positions only; an `if` in a `range` endpoint or a block parameter default
is not exercised by any corpus program.

Residual of iteration 949 (no corpus program): the yield-ivar scan only claims a
slot whose every write is a `yield`/nil AND whose call sites agree on one
concrete ARRAY kind; a disagreeing or mixed slot keeps the `SpValue?`
declaration and its build error (the boxed-container model).

Measured at 949 and NOT taken as one rung (each is a UNION-member/boxed
dispatch seam, the parked family): `test_call_arg_int_to_obj_cast` (`undefined
method 'name' for (Holder | Wrapper)`), `test_hash_chunk_pair_params`
(`even?` on `(Int64 | Symbol)`), `test_anon_superclass_user_reflection_method`
(`ancestors` on `(Mod | String | Nil)`), `test_poly_string_method_vs_class_method`
(`reverse` on `(Foo.class | String)`), `test_srange_step_enum_roots` (Crystal's
`Range#step` compares with `>`; the range holds SpStr).
Measured at 949 and CLOSED at 951: `test_poly_each_receiver_gc_root`'s
`sp_store_any(Array(Sp_Box), Box(T))` was a WRONG carrier — the unbox spelled the
class's Ruby name `Box`, not its emitted `Sp_Box`. Fixing the spelling exposed
the second half (the empty conditional arm), which is what the 951 note above
records.

Residual of iteration 948 (measured; no corpus program): a boxed `message` on a
non-exception value raises `ArgumentError` where Ruby raises `NoMethodError`,
and `instance_of?` on a boxed value still compares the static SpValue type.
PARKED at 944 by name (measured, three seams — do NOT re-measure):
`test/bundle_classd_19` needs (1) a boxed `|`/`&`/`^` arm (CRuby's protocol was
probed and is recorded in the experiment note and BLOCKERS), (2) an `when Int64`
bit-extraction arm in `SpValue#[]` (Ruby's `Integer#[]`), and (3) an integer
division for `arr[1][2] / 3`, which emits `/` on a narrowed cast read whose
analyzer type is poly while its Crystal expression is `Int64`.
Measured at 943 and NOT to be taken as a single rung:
`test/cmethod_bare_new_beside_yielding_instance_new` — dropping the block from
`P.fresh`'s bare `new` (Ruby passes it to an `initialize` that never yields)
compiles, but the program then stops on `p P.new.new.size`, where the emitter
routes `.size` on a `P` receiver through the generic `sp_len_any` fallback
instead of the class's own `size` method (a poly-receiver dispatch seam), so it
is at least two rungs.

Residual measured at 942 (same family, do NOT take before the arm above): the
sibling `test/ivar_write_tail_nullable_number` also needs its `@data` written a
nil-branch `if` from a LATER method, and then stops on `Memory#peek`'s
`@cells[addr]` reading a typed array past its end — CRuby answers nil where
Crystal raises `Index out of bounds` (the parked nil-extension element read), so
that program is the nil-extension rung, not an ivar-declaration one.

Residual of iteration 947 (no corpus program): a merge whose RECEIVER is a
parameter and whose argument is a hash LITERAL in the body
(`def f(obj) = obj.update({a: 1})`) is not a family, and a family parameter read
as anything other than a merge operand keeps its concrete annotation (so that
method stays a build error). The two extra manifest rows of that rung are the
same `@x = {}` / `@x = []` double box, still BUILDFAIL at their next seam (a poly
dispatch taking `Hash(SpValue, SpValue)` as an `SpValue`; `@ended = seed` on an
`Array(SpValue)` slot).

Residual of the destination arm (measured at 941, no corpus program): a definite
String receiver with `SpStr`/`SpValue` at run time is covered, but a `ljust` on
a RECEIVER whose static type is `TY_STRBUF` keeps the build error — routing it
through the helper would need the mutable-String answer rule (Ruby's `ljust`
answers a plain String, which the shared-handle model does not spell yet).

Residual of the raise side (measured at 939, no corpus program): an Array
receiver's nil ARGUMENT still fails to build (`Array(T)#+` rejects the narrowed
member; it needs `sp_arr_plus_nil` at the binop level), and `@v += z` on a
CONCRETE non-nilable ivar emits the native compound form with no assert at all
(so a nilable `z` is a build error).

The assigned iteration-936 item was VOID: `test_ivar_recv_before_boxed_index_user_brackets`
is PASS at HEAD (and in run `20261112-052140`), so its
`test/crystal_diff_inventory.tsv` row and its
`test/crystal_corpus_baseline.txt` row must BOTH be dropped at the next
adoption.

Then (bookkeeping at the next ADOPTION, not before): `test/comparator_block_arity`
is a DIFF (iteration 921) whose inventory row (family `sort-order`, structural)
is OWED when the baseline is re-baselined; its remaining line is the
one-parameter `sort { |x| x.length }`, an INCONSISTENT comparator whose CRuby
answer is qsort-algorithm-defined.

Residual from iterations 917–918 (no corpus program): `sp_concat_n`'s generic
body `d.each { |x| r.concat(x) }` still cannot take a plain String receiver
(Crystal 1.21 removed `String#concat`); `freeze` on a mutable `SpStr`, and an
`instance_variable_set` into a boxed HASH carrier (`Hash(SpValue, SpValue)`,
needing an `sp_boxed_hash` helper or the boxed container model), stay refused
by name.

Residual from iteration 934 (no corpus program): `Dir.glob(pattern,
File::FNM_DOTMATCH)` models only the shape whose every wildcard sits in the
pattern's LAST segment (`cr_glob_dot_ok`); a wildcard ABOVE the last segment
keeps its old path, because CRuby's per-level dot rule there is not the naive
one (measured: `d/*/*` answers `["./s1", "./y.txt", "s1/x.txt"]` with no
`s1/.`, while `d/*/.*` does answer `s1/.`). Parked in BLOCKERS.md with its
unblock.


Unchanged frontier note (measured 2026-11-11 over run `20261111-060621`, 146
BUILDFAIL rows): the >= 2 clusters are all parked — `[] for Int64`
(`test_dup_untyped_index_write_shape`, the boxed-local/union-member model), the
boxed-hash `[]=` key/value kinds (`test_string_hash_alias_block_param_store`,
`test_hash_store_via_local_from_param_element`, the boxed-container model), the
`Pointer#copy_from` `Array#concat` pair, and `Array(Int64)#<<` with a foreign
kind (`test_value_leaves_logic`, the parameter is emitted UNANNOTATED).
`test_ivar_recv_before_boxed_index_user_brackets` was a DIFF (a BUILDFAIL→DIFF
step of iteration 913) but is PASS at HEAD since iteration 925's `SpBox#[]`
Symbol overload (re-measured at iteration 936) — its two stale rows drop at the
next adoption.

Planned residual from iteration 915 (no corpus program): an
`instance_variable_set` into a boxed HASH carrier (`Hash(SpValue, SpValue)`)
still refuses by name — it needs an `sp_boxed_hash` helper (or the boxed
container model).

> Measured and landed at iteration 933: `test/flock_nonblock_held` -- the
> `File::LOCK_SH/EX/NB/UN` remap to Ruby's probed integers (1/2/4/8), a `flock`
> call arm on the TY_IO / IO-constant / `cr_recv_may_io_mixed` receiver shape
> emitting the gated `sp_flock`, and a helper on the raw
> `LibC.flock(f.fd, LibC::FlockOp.new(op.to_i32))` surface (0 / false, Ruby's
> `SystemCallError` for any other errno, `NoMethodError` for a non-File). The
> boxed `[a, 0][0]` receiver was the existing mixed-IO-literal shape, so no
> second rung was needed. Manifest delta exactly one program; the five
> `File::LOCK_` programs re-ran, the other four still REFUSED, 0 regressions --
> see `experiments/2026-11-12-file-flock.md`.
> Measured and landed at iteration 932: `test/float_coerce_typeerror` and
> `test/integer_shift_float_and_coerce` -- the arithmetic fold
> (`cr_is_arith_op` + `cr_num_foreign_name`, gated on `cr_num_pure` so a
> printing operand is never swallowed), the `&`/`|`/`^` VALUE-rendered arm, the
> Float shift count through `sp_int_shl`/`sp_int_shr` (`>>` returns 0 from
> `cr_emit_binop_call` for that shape so `cr_emit_call_special` claims it), and
> `class TypeError` under `uses_num_coerce_fold`. Manifest delta exactly those
> two programs, both re-run PASS, 0 regressions -- see
> `experiments/2026-11-12-numeric-operand-coercion-landed.md`.
> Measured and landed at iteration 931: `test/bundle_file_a` --
> `File.binwrite(path, s)` answers Ruby's byte count through the gated
> `sp_file_binwrite` (the `perm:` form and a non-String argument keep the
> old path), and a File read/write failure's CLASS NAME is rewritten from
> the exception message (Errno::EISDIR/ENOENT/EACCES/ENOTDIR) inside
> `sp_class_of_exc`, gated by `cr_scan_file_errno`; the arm asserts
> `x.responds_to?(:message)` because that helper also serves non-exception
> receivers (unguarded, it broke `test_io_handle_value_surface` on Int64 and
> `test_dir_handle_objects` on Dir). Manifest delta exactly 11 programs, all
> re-run: 9 baselined PASSes held, `test_dir_full_surface` still BUILDFAIL at
> its `sp_glob` seam, the target the only transition -- see
> `experiments/2026-11-12-file-binwrite-eisdir.md`.
> Measured and landed at iteration 929: `test_str_match_position` —
> `String#match(re, pos)` / `Regexp#match(str, pos)` through the gated
> `sp_match_at` (Ruby's CHARACTER offset: negative counts from the end, `-1`
> the last character, past-the-end nil; the Int64 position narrows to Crystal's
> Int32) with the `Regexp.last_match` recording still wrapped around it — see
> `experiments/2026-11-12-match-with-position.md`. Manifest delta exactly that
> program; a 24-program `match(..., pos)` subset re-ran with the target the only
> transition, no regression, no new DIFF. Residual (no corpus program):
> `sp_match_p`'s negative offset still converts with `bytesize`, not `size`.
> Measured and landed at iteration 928: `test/boxed_count_value` — the gated
> `sp_count_x_any`, one arm per kind (Array/Range/Iterator count equal elements,
> the Hash-each Iterator's Tuple rebuilds Ruby's `[key, value]` pair Array, a
> String a character set, a Hash pairs, the scalar kinds Ruby's NoMethodError
> and a user class its own `count`), claimed on `sp_count0`'s union receiver
> predicate plus `!cr_any_method_named(g, "count")` (two baselined PASSes define
> their own `count` on a poly receiver) — see
> `experiments/2026-11-12-boxed-count-value.md`. Manifest delta exactly that
> program, all 315 `.count`/`count`-named programs re-run, 0 regressions.
> Measured and landed at iteration 927: a member read on a call whose every
> return path is a boxed element or a bare nil (a new
> `cr_scan_returns_boxed_nil` plus a `cr_value_boxed_pre` pre-pass predicate,
> because `cr_returns_spvalue` is an emission-time question that claimed a
> poly-array PARAMETER read and broke four baselined PASSes until narrowed) —
> see `experiments/2026-11-12-member-read-boxed-nil-call.md`. Manifest delta
> exactly 6 programs, all re-run: 5 PASS held (five of them now emit the new
> arm), the target BUILDFAIL→PASS, no regression.
> Measured and landed at iteration 925: a boxed user class's `[]` reached
> through a poly slot (the gated TYPED `SpBox#[]`/`#[]=` Symbol overload
> forwarding to the per-class seam, the Symbol arm's
> `args[0].raw.as(Symbol)` unbox because Crystal 1.21 has no `String#to_sym`,
> and the boxed index read's `.to_i` on an Array — see
> `experiments/2026-11-11-boxed-user-aref.md`). Manifest delta exactly 26
> programs, all re-run: 19 PASS, 7 BUILDFAIL, the only status change the target
> DIFF→PASS, no regression.
> Measured and landed at iteration 924: `test/poly_user_relop_object_result`
> (a POLY LOCAL joins the `sp_rel_any` gate, and a class arm whose operators all
> have an untyped parameter drops its receiver-class operand guard, so a user
> operator's OBJECT answer survives -- see
> `experiments/2026-11-11-poly-local-relop-object-answer.md`). Manifest delta 5
> programs, all re-run (one BUILDFAIL→PASS, no regression, no new DIFF).
> Measured and landed at iteration 923: `test/call_plan_poly_operator_override`
> (a POLY block parameter joins the `sp_rel_any` gate via
> `cr_is_poly_block_param`, that helper gains a Comparable-only arm through
> `sp_cmp_int`, and `===` on a POLY/union receiver dispatches per runtime class
> through `cr_emit_eqq_poly` — see
> `experiments/2026-11-11-block-param-relop-eqq.md`). Manifest delta 26
> programs, all re-run (one BUILDFAIL→PASS, no regression, no new DIFF).
> Measured and landed at iteration 922: `test/poly_user_relop_no_coerce` (the
> gated `sp_rel_any` ordered-comparison dispatch plus the
> `select { |v| v.is_a?(C) }` narrowing — see
> `experiments/2026-11-11-poly-user-relop-no-coerce.md`). Two BUILDFAIL→PASS
> (`test/time_cmp_nilable_operand` alongside), manifest delta exactly seven
> programs, all re-run (five PASSes held, no new DIFF).
> Measured and landed at iteration 920: `test/gc_ivar_set_receiver_root` —
> `count` on a blockless pair Enumerator: the gated `class Enumerator(T)` reopen
> (`count(x)` and `count(&block : T ->)`), the passthrough's `.size` for the
> no-argument form, and the auto-splat row for a 2+ parameter block over the
> pair Array — see `experiments/2026-11-11-enum-count.md`. Manifest delta exactly
> that program; the 40 `each_with_index` and 30 `.count` programs re-ran with no
> PASS transition.
> Measured and landed at iteration 919: `test/sort_block_nil_answer` — the
> comparator fold (`sp_cmp_fail` + the nilable `sp_min_cmp`/`sp_max_cmp` and the
> new `sp_sort_cmp`/`sp_sort_bang_cmp`) — see
> `experiments/2026-11-11-comparator-block-nil-answer.md`. Manifest delta exactly
> the 7 emitted comparator programs, 4 PASS held, 3 BUILDFAILs held, 0 new DIFF.
> Measured and landed at iteration 918: `test/iter_elem_handed_to_appender` —
> the mutable-String block-parameter rung in its three measured pieces
> (`cr_value_is_spstr_array_lit`/`cr_read_is_spstr_elem_param` for the block
> parameter, `nil_ok` cleared for a mutating receiver in both `sp_mut_slice`
> arms, and the frozen bit through a container element via `SpFrz.freeze` plus
> the gated `sp_str_shovel_frz`) — see
> `experiments/2026-11-11-mutstr-block-param-frozen-element.md`. Manifest delta
> exactly 14 freeze-shaped programs; 0 regressions over the 361-program
> `.freeze`/slice subset plus a 4-program run of the changed programs outside
> it.
> Measured and landed at iteration 914: the container-typed `sp_ivar_set` arm
> (`cr_ivar_slot_type` + a concrete-container `sp_unbox_as` store, the poly
> `SpValue` store, the Symbol `raw.as(Symbol)` store, and a named refusal for
> the boxed carrier), which turns `test_array_push_stmt_ivar_set_by_name`
> DIFF→PASS — see `experiments/2026-11-11-ivar-set-container-arm.md`. The
> manifest delta is exactly that one program and all 69
> `instance_variable_set` corpus programs were re-run.
> Measured and landed at iteration 913:
> `test_issue229_uncalled_cls_method`,
> `test_inherited_factory_poly_param_narrow_attr`,
> `test_value_class_self_call_in_initialize`,
> `test_super_initialize_begin_else` and `test_super_initialize_tail_rescue_mod`
> (the inherited-initializer nilability rule, the bare self-call inside
> `initialize`, and the `uninitialized(T)` seed for a self-mentioning value —
> see `experiments/2026-11-11-initialize-explicit-ivar.md`). Two BUILDFAIL→DIFF
> rows are OWED at the next adoption (the `sp_ivar_set` Array arm and the boxed
> `SpValue#[]` user-class arm).
> Measured and landed at iteration 912: `test/nil_answer_user_object` (four
> nil-answering calls on a `Box | Nil` slot: `sp_eql_opt`, a nil-tolerant
> receiver read in the `sp_nil_pred` arm, `hash` in the nil-tolerant name list,
> and `sp_frozen_opt` — see
> `experiments/2026-11-11-boxed-transform-parked-nil-answers.md`).
> Measured and PARKED at iteration 912: `test/boxed_transform_poly_answer` (the
> assigned item). It is NOT a union-dispatch rung: its seven String transforms
> must each answer a FRESH MUTABLE `SpStr` (the program mutates every answer
> with `e << "."`), three of them are unimplemented methods today (`b`,
> `center` with a String pad, `tr_s` with Ruby's `tr` expansion and
> translate-only squeeze), and the existing union arms answer `String`. The
> full decomposition is proven byte-identical by hand patch and recorded with
> its helper bodies in the experiment note and in BLOCKERS.md.
> Measured and landed at iteration 911: `test/poly_writer_builtin_default` (a
> CALL-receiver setter, the argument-answer rule, a `Hash` arm for `default=`
> and the gated Hash default runtime — see
> `experiments/2026-11-11-poly-writer-builtin-default.md`).

> Measured and PARKED at iteration 910: `test/local_read_before_widen` (read,
> not landed). Its `b3`/`b11` families read a local BEFORE the statement that
> widens its type, so Crystal's flow analysis gives the read the narrow type it
> has at that point (`undefined method '[]' for Int64`); making it translate
> needs a runtime kind dispatch over the emitted union for `[]` (Ruby's
> `Integer#[]` is bit access), `.size`, `.to_s`, `.first` and `.itself`, i.e. the
> parked union-member / boxed-local model. `test_dup_untyped_index_write_shape`
> (the survey's other `[] for Int64` row) is the same family. Recorded with its
> unblock in BLOCKERS.md.

> Measured and landed at iteration 910: `test/iter_bound_evaluated_once` (a
> rebinding to a bare `[]` asks the same push-evidence question the declaration
> asked, so the local keeps ONE array carrier — see
> `experiments/2026-11-11-iter-bound-empty-literal-rebind.md`).

> Measured and landed at iteration 909: `test/ivar_set_shared_string_slot` (a
> computed `instance_variable_set` write of a mutable String widens the slot to
> `String | SpStr` and keeps the handle — see
> `experiments/2026-11-11-ivar-set-shared-string-slot.md`).

> Measured and landed at iteration 908: `test/poly_arithmetic_invalid_raises`
> (`sp_binop_knows`/`sp_binop_bad` and a `uses_sub_any` arm — see
> `experiments/2026-11-11-poly-arithmetic-invalid-raises.md`).

> Measured and landed at iteration 907: `test/issue_3120` (the begin/rescue
> VALUE union: the exception surface through `sp_*_any`, `KeyError#receiver`,
> and a stored Enumerator's `next` through `sp_iter_next` — see
> `experiments/2026-11-11-issue-3120-exc-union.md`).

> Measured and landed at iteration 906: `test/return_unify_int_vs_pointer` (the
> gated `sp_aref_any` poly index read — see
> `experiments/2026-11-11-aref-poly-union.md`).

> Measured and landed at iteration 905: `test/poly_delete_dispatch` (the gated
> `sp_delete_any` kind dispatch, gated off the `ENV` constant and any program
> that defines its own `delete` — see
> `experiments/2026-11-11-poly-delete-dispatch.md`).

> Measured and landed at iteration 904: `test/regexp_unicode_escape` (Ruby's
> `\uHHHH`/`\u{...}` codepoint escapes: compile-time for a regexp literal and
> through the gated `sp_regexp_new_any` for a computed pattern — see
> `experiments/2026-11-11-regexp-unicode-escape.md`). Residual, reached by no
> corpus program: `\F`, `\L`, `\l`, `\U` and `\N{name}` stay untranslated.

> Measured and landed at iteration 903: `test/io_sync_assign_value` (three
> seams — the value answer, the tap wrapper's raw setter spelling, and the
> union receiver — see `experiments/2026-11-11-io-sync-assign-value.md`).
> Judged multi-seam and NOT to be taken before 903's target (read, not
> measured): `test_hash_store_via_local_from_param_element` (four shapes, its
> first error the boxed-hash key-kind store of the parked container family) and
> `test/yield_receiver_builtin_array_hash_string_more_shared` (six sub-tests).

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
(2, `value_leaves_logic` — parked: the parameter is emitted UNANNOTATED),
`Hash#[]=` key/value kinds (5, the parked boxed-container family),
`Pointer#copy_from` (2, the `Array#concat` boxing family). The rest are
singletons. Already measured, do NOT re-measure (parked):
- `test_float_range_index_boxed`, `test_nilclass_bool_ops_conversions`,
  `test_embedded_nul_promoted_handle` (`Packed` + mutable-String model),
  `test_int_step_blockless_enumerator` (`SpIntEnum`).
- `test_boxed_dir_io_names`, `test_string_hash_alias_block_param_store`,
  `value_leaves_logic`, `Pointer#copy_from`, the boxed-hash `[]=` key/value
  kinds and `test_dup_untyped_index_write_shape` are the parked >= 2 clusters
  (union-member list / boxed-container model / nil-extension).
- `test_ruby_version_value` is oracle drift (`RUBY_VERSION` patch level).
