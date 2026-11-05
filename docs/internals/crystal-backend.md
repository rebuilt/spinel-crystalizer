# Crystal proof-of-concept backend

Spinel's pipeline is `parse → analyze → codegen`. The C backend is one
`codegen` target; this document records a **second, experimental target** that
emits [Crystal](https://crystal-lang.org/) instead of C. It exists to answer two
questions, not to replace the C backend:

1. Does the whole-program type inference (`analyze_program`, the `Compiler`)
   carry enough information for a non-C target?
2. Do Ruby's block / control-flow semantics in Spinel's supported subset survive
   translation to Crystal's block model?

**Verdict: yes to both, for a concrete subset.** The parser and analyzer are
reused verbatim; only the emitter is new. A 7,939-program corpus now runs through
the Crystal path: 857 pass the strict oracle (byte-identical stdout and a matching
exit status), and the rest are refused at a named construct, fail to build, or
diverge visibly (see [Results](#results)).

## What is reused vs. new

| Stage | Reused? | Notes |
|---|---|---|
| `src/spinel_parse.c` (libprism frontend) | yes | unchanged |
| `src/node_table.c` (AST loader) | yes | unchanged |
| `src/analyze*.c` (~43.8k LOC, type inference) | yes | unchanged; the `Compiler` it fills is the backend contract |
| `src/codegen_crystal.c` (**new**, 6,352 LOC) | new | walks the same `NodeTable` + `Compiler`, emits Crystal text |
| `lib/sp_*.c` (C runtime, ~35k LOC) | **no** | replaced by the Crystal stdlib + GC; not ported |

The C emitter (`src/codegen*.c`, ~88k LOC) is deliberately **not** reused: its
helpers are fused to the `sp_*` runtime ABI (`sp_RbVal` boxing, `SP_GC_ROOT`,
GNU statement expressions, `cls_id` switches). Reusing them would prove nothing
about the analysis contract. The new emitter reads `comp_ntype` / scopes / the
class table directly and maps `TyKind` onto Crystal's own type system.

## How to use it

```sh
make bin/spinel                       # build the compiler (needs `crystal` on PATH to run)
spinel --target crystal app.rb -S     # print the generated .cr
spinel --target crystal app.rb -c     # write app.cr only
spinel --target crystal app.rb        # crystal build --release -> ./app, then report
 scripts/poc_crystal.sh                # run the 18-program PoC corpus vs CRuby and print metrics
 scripts/crystal_reject_test.sh        # assert the honesty gate refuses with a reason
 scripts/crystal_refuse_survey.sh      # the first-obstacle histogram over refusals
 scripts/crystal_difference_test.sh    # pin each difference; --jobs N runs cases in parallel
 scripts/crystal_corpus_list.sh        # the corpus program list the gate measures
 scripts/crystal_corpus.sh            # run the whole corpus vs CRuby -> results.txt
 scripts/crystal_corpus_delta.sh      # rebuild only programs whose emitted .cr changed
 scripts/crystal_corpus_gate.sh        # fail if a baseline-PASS stopped passing
 scripts/crystal_obstacle_survey.sh    # per-reason first- and sole-obstacle histograms
 scripts/crystal_buildfail_survey.sh   # cluster the FIRST error of each BUILDFAIL (the frontier refusals cannot see)
 scripts/crystal_emission_manifest.sh  # hash every emitted .cr; check or regenerate the manifest
 scripts/crystal_diff_inventory.sh     # require one family/disposition row for every DIFF
```

A design for a delta runner that rebuilds only the programs whose emitted
Crystal changed (and reuses the rest of a previous run) is in
[crystal-corpus-delta.md](crystal-corpus-delta.md). It keeps the release oracle
and the committed baseline unchanged.

The corpus runner's statuses are deliberately narrower than "stdout looked the
same": `PASS` means the two stdouts are byte-identical **and** the two exit
statuses agree; `EXITDIFF` is the same stdout with a different exit status;
`HANG` means either side exceeded the run timeout; `CRASH` means a signal exit;
and `BUILDTIMEOUT` is distinct from `BUILDFAIL`. The runner writes the compared
bytes, stderr, a reason, and (for a `DIFF`) a unified diff into `logs/` for every
non-PASS program. `CRYSTAL_CORPUS_RUN_TIMEOUT` and
`CRYSTAL_CORPUS_BUILD_TIMEOUT` override the 30 s and 300 s defaults;
`CRYSTAL_CORPUS_STDERR=1` additionally requires byte-identical stderr and
reports `STDERRDIFF` when it differs.

Two complementary nets close the gap between "the statuses are unchanged" and
"the backend is unchanged":

- `test/crystal_emission_manifest.txt` stores a SHA-256 of the emitted Crystal
  for every corpus program (`-` means the program was refused).
  `scripts/crystal_emission_manifest.sh check` regenerates the hashes and fails
  on any `CHANGED`, `NEW-EMIT`, `NOW-REFUSED`, `NEW`, or `MISSING` row;
  `... generate` rewrites the manifest after a reviewed emission change.
- `test/crystal_diff_inventory.tsv` gives every `DIFF` program exactly one
  `key<TAB>family<TAB>disposition` row, where `disposition` is `fixable`,
  `structural`, or `environmental`. `scripts/crystal_diff_inventory.sh [results]`
  fails on an unclassified DIFF or a stale row, and prints the family and
  disposition histogram. It defaults to the committed baseline, so it needs no
  Crystal build.

CI runs the refusal gate, the difference ledger, the emission manifest check, and
the DIFF inventory check on every push and pull request that touches the backend
(`.github/workflows/crystal.yml`), and the corpus on a weekly schedule.

`--target` accepts `crystal`, `wasm32-wasi`, or `native` (both `--target=X` and
`--target X` spellings). The default (no flag) is unchanged and still emits C.

## Rejection discipline

A construct outside the supported subset is a **hard error**, not a silent
degradation. The emitter scans the whole program, records every out-of-subset
construct, and if any are found it refuses with a diagnostic anchored to the
first one's Ruby source line -- the same "name the feature and stop" discipline
as the C backend (`unsupported_feature`). Nothing that cannot be translated is
shipped as a `nil` placeholder that would run and print the wrong answer.

What is now translated (the supported subset):

- **Methods** whose name is a known-safe Crystal stdlib method (each verified
  present in Crystal 1.21 with matching semantics) or one the program defines
  (top-level, on the receiver's class, or -- for a receiverless call -- on the
  enclosing class). `is_a?(Const)` is accepted because Crystal's `is_a?` takes a
  type. Operators (`+ - * / % ** == != < > <= >= <=> >> & | ^`, unary `- + !`)
  emit as Crystal operators. A handful of names are translated rather than
  passed through, each verified against Crystal 1.21: `length`→`size`,
  `include?`→`has_key?`/`includes?`, `start_with?`→`starts_with?`,
  `end_with?`→`ends_with?`, `exclude_end?`→`excludes_end?`, `cover?`→`covers?`,
  `exist?`→`exists?`, `chdir`→`cd`, and Ruby's core class names where Crystal
  spells them differently (`Integer`→`Int`, `NilClass`→`Nil`,
  `TrueClass`/`FalseClass`→`Bool`, `BasicObject`→`Object`; a user class of the
  same name wins).
- **Optional positional parameters** with defaults (`def f(a, b = 1)`).
- **Multi-assign** to local variables (`a, b = 1, 2`), **index read and write**
  (`a[i]`, `h[k] = v`), **constants** (top-level and class/module-level) and
  **constant paths** (`C::CONST`), **modules** (and nested ones),
  **`case`/`when`/`else`**, and **`self`**.

What is still refused (out of subset):

- **Unknown method calls** on a concrete or receiverless position.
- **Poly containers** — an array or hash whose element/key/value type the
  inference left unresolved. See [no `untyped` in Crystal 1.21](#no-untyped-in-crystal-121).
- **Keyword / rest parameters** and an optional that precedes a required one
  (Crystal's named/positional model differs).
- **Block parameters** (`def m(&blk)`). Ruby's captured block is fully dynamic
  and Crystal's is not. Declaring `&blk` untyped is a trap rather than a fix:
  Crystal infers the proc type from the *declaration*, so `blk.call` on a block
  supplied at the call site silently evaluates to `nil` instead of invoking it.
  Spelling it properly needs the block's arity and parameter types, which is the
  receiver-type-aware work that has not landed yet.
- **Instance variables with a poly type.** Crystal requires a declared ivar
  type; a bare `@x` in a class body parses as a read and is rejected as an
  instance variable at the top level.
- **Integer overflow past 64 bits** (the C backend auto-promotes to Bigint;
  Crystal's `BigInt` needs a shard this emitter does not pull in).
- **Side-effecting statements in a class/module body** -- the two-pass emission
  hoists types before top-level code, so such a statement would run out of order.
- **Everything else the walkers do not model**: global variables, `yield`,
  lambdas/`Proc`, Regexp, `retry` inside a rescue clause, pattern matching
  (`case`/`in`), and compiler-synthesized `__*` helper calls (the analyzer
  desugars some methods into wrappers the C backend emits but this one skips).

The residual gap is *semantic divergence of methods that exist in both languages*
(e.g. `String#to_i` accepting underscores, `ENV[]` returning nil vs raising,
`String#<<` mutating where Crystal strings are immutable, endless/beginless range
slicing) and *nilability inference* — these compile and run but can differ on
edge inputs, and are tracked as [Known gaps](#known-gaps-and-limitations) for the
receiver-type-aware work that follows.

### No `untyped` in Crystal 1.21, and the boxed replacement

Crystal 1.21 **removed the `untyped` type**. `untyped` is no longer a keyword
(`def f(x : untyped)`, `[] of untyped`, and `Array(untyped)` are all parse
errors), and the `Any` alias that replaced it is gone too, as is `Object` as a
generic argument ("can't use Object as generic type argument yet"). The stdlib
source contains no use of `untyped` as a type at all.

The first response was to refuse everything the inference left widened (`TY_POLY`
/ `TY_UNKNOWN`) or contained in a widened container: with no `untyped` there is
no name to write, so the emitter refused rather than emit a parse error. That was
worth doing even though it *lowered* the emit-clean count — every program that
emitted `untyped` was a guaranteed build failure, so converting them to
line-anchored refusals cost no working program and removed a class of
silently-broken output.

The replacement (P20, below) is the C backend's model ported to Crystal: a
**boxed value type**. The C backend represents a widened slot as `sp_RbVal`, a
tagged union; Crystal cannot use `untyped`, so the equivalent is a class
`SpValue` holding a closed union of the scalar types plus `SpObject` (the base
every emitted user class inherits), with `sp_box`/unbox helpers and
CRuby-faithful rendering and arithmetic. `SpValue` is deliberately a **class**,
not a struct, so an expression that is only *sometimes* widened — a method
returning a concrete value on one path and a boxed one on another — type-checks
as a union with `SpValue` in it. A poly container becomes `Array(SpValue)` /
`Hash(SpValue, SpValue)`, real Crystal types. This is the same static-fast-path /
boxed-slow-path split the C backend uses; the typed path never touches it.

## Type mapping

The emitter maps Spinel's inferred `TyKind` onto Crystal types:

| Spinel `TyKind` | Crystal |
|---|---|
| `TY_INT` | `Int64` (literals emitted as `<n>_i64`) |
| `TY_BIGINT` | `BigInt` |
| `TY_FLOAT` | `Float64` |
| `TY_STRING` / `TY_STRBUF` | `String` |
| `TY_SYMBOL` | `Symbol` |
| `TY_BOOL` | `Bool` |
| `TY_INT_ARRAY` / `TY_FLOAT_ARRAY` / `TY_STR_ARRAY` | `Array(Int64)` / `Array(Float64)` / `Array(String)` |
| `TY_STR_INT_HASH`, … | `Hash(String, Int64)`, … |
| user class `i` | the class name (emitted as a Crystal `class`) |
| `TY_POLY` | `SpValue` (the boxed runtime value) — with `CR_POLY_BOXED` (P22); non-concrete otherwise |
| `TY_POLY_ARRAY` | `Array(SpValue)` for an empty `[]` pinned by heterogeneous pushes (P21 scalars; P22 user objects/containers via `SpBox`); no expression spelling otherwise |
| `TY_POLY_POLY_HASH` | `Hash(SpValue, SpValue)` — with `CR_POLY_BOXED` (P22); not created in P21 |
| `TY_UNKNOWN` | no spelling: not inferred / unsupported, counted as a metric |

Locals and method parameters are annotated with their inferred type when it is
concrete, which is what keeps `Int64` arithmetic and container element types in
agreement. Value-type promotion, GC rooting, and the tagged-union machinery have
no Crystal analogue — Crystal's own GC and static unions absorb them.

## P20: the boxed-value runtime

This phase lands the infrastructure for general (non-Rails, non-typed) Ruby: the
runtime the emitter boxes into. It is deliberately **additive and
zero-regression**: the runtime is emitted into every program and compiles, but
the emitter side that *uses* it is staged behind a switch in
`codegen_crystal.c` (`CR_POLY_RUNTIME` at P20; split into
`CR_POLY_CONTAINERS`/`CR_POLY_BOXED` at P21, see below), currently `0`.

**Runtime** (`src/crystal_runtime.h`, emitted as the `CR_RUNTIME` constant):
`SpObject` (base class with the `sp_send` dispatch seam), `SpValue` (a class over
a closed union `Int64 | Float64 | String | Symbol | Bool | Nil | SpObject |
SpValue`), `sp_box` overloads, the scalar operators (`+ - * / < <= > >=`), and
the unbox helpers (`sp_unbox_i/f/s/b`). It is generated ahead of every user class
so `SpObject` is visible and `sp_box` is in scope at every boxing site.

**Staged emitter seam** (the `CR_POLY_RUNTIME` switch, later split): `cr_map_type` maps `TY_POLY` →
`SpValue` and poly containers to `Array/ Hash(SpValue…)`; poly locals and ivars
are declared `SpValue` and boxed on write; a concrete argument to a widened
parameter is boxed; a call on a widened receiver routes through
`SpValue#sp_send`; a widened predicate is guarded with `truthy?`; and each class
with user methods emits an `sp_send` arm per method.

The switch is `0` because boxing an argument to a widened *parameter* without
also dispatching and unboxing inside the callee's body turns working
translations into build errors — exactly the function-boundary half that P22
(the callee-body work) supplies. The corpus gate holds every phase to zero PASS
regressions, so the seam ships inert until that half lands; flipping it is a
one-line change plus the callee-body work, not a re-derivation.

**Measured effect (P20).** The runtime alone, with the emitter seam off, is
byte-neutral: the full 4,398-program corpus is **identical to the committed
baseline** — PASS 327, DIFF 49, BUILDFAIL 268, REFUSED 3754, zero transitions,
zero PASS regressions. The runtime text is emitted and compiled by every
program, so the seam is proven to build while changing nothing.
`scripts/crystal_difference_test.sh` pins that the runtime is present
(`class SpValue`, `def sp_box`) and that a trivial program still builds and
matches CRuby. The staged emitter code is exercised by building the compiler
with the seam on, which is how the P22 failures (boxed-container writes,
the `sp_box` union gaps) were found and recorded.

## P21: widened scalar arrays

P21 is the first half of the boxed-value work: the **container** half, landed
alone because it does not need a callee body to cooperate. The single staged
switch is split into two (`codegen_crystal.c`):

```
CR_POLY_CONTAINERS 1   /* P21: widened containers */
CR_POLY_BOXED      0   /* P22: widened locals/params/receivers */
```

P21 widens **arrays only**, and only when every pushed element is a **scalar**
(`Int`/`Float`/`String`/`Symbol`/`Bool`/`Nil` — exactly the members of
`SpValue::Raw`). The shape it handles is the common `a = []` followed by
disagreeing scalar pushes:

```ruby
a = []
a << 1
a << "x"
p a                     # => [1, "x"], byte-identical to CRuby
```

The empty-literal pin (`cr_find_pushed_elem`) scans the pushes. Homogeneous
pushes pin the concrete element type as before (`Array(Int64)`, an object
class's name, …). Heterogeneous-but-all-scalar pushes pin
`Array(SpValue)` and record the local in `poly_arrays`; every later
`<<`/`push`/`unshift` to it boxes its argument through `sp_box` (a scalar is
already a `Raw` member, so no wrapper is needed), and a block iterating it
unboxes the yielded `SpValue` back to the block parameter's inferred type
(`sp_unbox_i/f/s/sym/b`). Reads of a widened array are still deferred to P22, so
the poly-array *expression* type stays non-concrete — only the binding is
written `Array(SpValue)`.

**P21.1 — every argument, and index writes.** The pin inspects *every* argument
of a `<<`/`push`/`unshift`, not just the first, so `a = []; a.push(1, "x")`
widens to `Array(SpValue)` instead of pinning `Array(Int64)` and then failing to
build on the `"x"`. Index writes (`a[i] = v`) are handled conservatively: Ruby
extends a short array on assignment where Crystal's `[]=` raises, so a write is
safe only when its value already matches the pinned element type. A disagreeing
write, or any `[]=` beside a widening push (whose index cannot be proven in
bounds), is refused at the write with a named reason rather than emitted as an
`Array(<T>)` it cannot be stored into. A lone `a[0] = v` with no push has no
element type to pin from and keeps the empty-literal refusal. P21.1 is
corpus-neutral (the corpus's multi-argument pushes are on already-typed arrays,
not empty-`[]` candidates) but closes those shapes in isolation.

**Refusals, not silent build failures.** A heterogeneous array with any
non-scalar element — a user object, `Struct`, `Range`, `Array`, `Hash` — cannot
ride `SpValue`'s scalar union; boxing it needs the `SpBox`/`SpObject` wrapper
that is P22's work. P21 therefore refuses such a program **at the first
disagreeing push** (the most precise anchor: it names the offending element's
type), rather than emitting an `Array(SpValue)` that would fail to build:

```
spinel: prog.rb:6: a heterogeneous array whose element is a user object or container (Foo); P21 widens only scalar elements to Array(SpValue)
```

For the same reason the runtime reverts to the committed P20 text plus
`sp_unbox_sym`: no `SpBox` class, no `Array/Hash/Range` `sp_box` overloads, and
**no user class inherits `SpObject`**. `Hash` is not widened in P21. Giving every
class `< SpObject` widened its type to `SpObject+` and broke inference on
value-in-collection dispatch (`test_poly_return_value_class`,
`test_cls_value_in_collection_dispatch`), so P22 reintroduces it together with
the callee-body work that makes a boxed object actually dispatch.

**Measured effect (P21).** PASS 327 (unchanged), DIFF 49 (unchanged),
BUILDFAIL **266** (−2), REFUSED **3756** (+2), zero PASS regressions — the two
transitions (`test_block_autosplat`, `test_poly_array_range_aref`) were
BUILDFAILs caused by a heterogeneous array holding a container element, now
honest refusals at the offending push. `scripts/crystal_difference_test.sh`
pins an AGREE entry for the scalar-array boxing and a REFUSE entry for the
object-element heterogeneous array.

## P22: object boxing via SpBox

P22 is the other half of the boxed-value work: widened *slots* (locals, ivars,
parameters, receivers) become `SpValue`, and a call on one dispatches.

The sketch in the P20 notes — "reintroduce `< SpObject` on every user class" —
turned out to be unsound. Crystal collapses a union of `SpObject` subclasses to
the virtual `SpObject+`, for instances and for metaclasses, which erases the
emitter's per-class dispatch. Adding `< SpObject` to user classes broke exactly
the two tests that dispatch surface exists for:

- `test_poly_return_value_class`: `undefined method 'label' for P (compile-time type is SpObject+)`
- `test_cls_value_in_collection_dispatch`: `undefined method 'apply' for Stamp.class (compile-time type is SpObject+.class)`

So P22 boxes an object in a **wrapper** instead: `SpBox(T) < SpObject` carries
the object, and the object's own class keeps no superclass. The concrete `T` is
known at each `SpBox(T)` instantiation, so a per-class dispatch overload the
emitter generates resolves at compile time, and a union of user classes (or of
class objects) stays concrete.

**P22a — the object-boxing infrastructure (additive).** The runtime gains
`SpBox(T) < SpObject` (a getter, `initialize`, and `inspect`/`to_s` forwarding
to the wrapped value), and the emitter emits one
`sp_box(v : Foo) : SpValue` per top-level user class
(`SpValue.new(SpBox.new(v))`), skipping modules, native classes, builtin
reopens and nested classes. Nothing calls them yet — the switch is still off —
so P22a is corpus-neutral: PASS 327, DIFF 49, BUILDFAIL 266, REFUSED 3756, zero
transitions. Only *objects* are wrapped; a stdlib container still has no wrapper.

**P22n — emit the superclass in the class header.** `cr_emit_class` ended with
`buf_printf(b, "%s %s\n", "class", ci->name)`, so `class B < A` emitted as a bare
`class B`: B did not inherit A's methods at all. `ClassInfo.parent` (the superclass
index) has been tracked by the compiler the whole time — the Crystal emitter simply
never read it. The header now carries `< A` when the parent is itself an emitted
user class (a builtin/native parent is left off, since `< Object` would drag in a
superclass the emitter does not model).

Measured **+9 PASS, 0 regressions**: 7 BUILDFAIL→PASS and 2 DIFF→PASS. This is not
a boxing change and it is not a dispatch change — it is the receiver being *statically*
concrete, so no dynamic dispatch could ever have reached these programs. Calling an
inherited method through a child (`def call_x(e) = e.x` with `e` of type `A | B`) is
the shape that fails.

The change also had to teach the ivar seeding about inheritance. P22j widens a
declared ivar to `T?` when `initialize` does not assign it unconditionally, and a
subclass with no `initialize` of its own never assigns an inherited ivar — so the
seeding tried to re-declare it at the wider type, which Crystal rejects once the
superclass is real ("instance variable '@tag' of Node, with Sub < Node, is already
declared as Int64"). `cr_class_inherits_ivar` walks the `parent` chain and skips
both the re-declaration and the widening for an inherited ivar. That bug was
invisible while subclasses were unrelated classes, which is a general caution: a
previously-unrelated emission can hide a latent type error, and making the relation
real can expose it.

**P22o+P22p — the inheritance call path completed; `super` translated.** P22n made
the superclass real in the header, but the call path still pretended classes were
unrelated: `cr_user_method_ok` matched the receiver's *own* class only (an inherited
method was refused as "not in the Crystal subset"), and `synth_init` seeded a no-arg
constructor onto subclasses that had inherited one, shadowing it. Both now walk the
`parent` chain through one predicate, `cr_emitted_parent`: the parent counts only if
it is an emitted user class, is *nameable* where the child's header is written (same
nesting or top level — a parent nested in a module would emit `class Child < Sub`
and Crystal says "undefined constant Sub"), and is *not reopened* at another site
(a reopened class is emitted from ONE body, so the other site's defs are never
emitted and a child must not be able to call them). `cr_emit_class`'s header calls
the same predicate, so the header and every lookup agree by construction.
`synth_init` is skipped when an emitted ancestor defines `initialize`; a Struct
parent is special-cased in that walk (it supplies a real constructor).

P22p emits `SuperNode` as `super(args)` and `ForwardingSuperNode` as bare `super`
(Crystal's own forwarding matches Ruby's shape for the emitted subset), guarded by
`cr_super_ok`: emitted parent, an ancestor def of the same name, arity against the
recorded def shape, and the block-forwarding guards probed against Crystal 1.21.

Measured **+18 PASS, 0 DIFF, −10 BUILDFAIL, −8 REFUSED, zero regressions**
(11 REFUSED→PASS, 7 BUILDFAIL→PASS; 4 of the new PASSes are `super` programs, the
rest inherited defs/readers/constructors). Making the relation real exposed five
latent defects, all fixed rather than shipped:

- The `length`→`size` rename shadowed a user class's own `length` (the rename is
  for Array/Hash/String). The Ruby name is kept when the receiver's class chain
  defines it; a poly/unknown receiver whose union arms spell the method differently
  is refused by name.
- `def initialize(p : String, h : String = nil)` → "can't restrict Nil to String".
  Crystal rejects a nil default against a concrete restriction only when the
  default is *instantiated*, so the refusal fires only when a visible call site
  omits the argument (`cr_param_omitted_anywhere`); defs whose call sites all
  supply it stay emittable (`folded_ternary_arm_takes_result_type` proves it). A
  class-value `k.new(u)` is invisible to that scan, so `class_value_new_optional_
  param` remains the documented class-value-constructor BUILDFAIL.
- `attr_reader :x` plus a later `def x` in one body: the emitter wrote body defs
  first and attr defs after, so the attr always won; Ruby is last-definition-wins.
  A source-order scan (`cr_body_last_defines`) picks the winner on both sides — and
  `def self.x` is *not* in that contest (attrs are instance-level only; conflating
  them regressed `cls_value_in_collection_dispatch` mid-phase, and the corpus gate
  caught it).
- The nested-parent and reopened-parent rules above turned two predictable
  BUILDFAILs back into named refusals.

**P22q — parse-clean emission; implicit-parent `super` (landed).** Four emitter
holes, three of which turned parse-error BUILDFAILs into valid Crystal:

- **Symbol quoting.** A `SymbolNode` was emitted verbatim, so a symbol whose text
  is not a bare Crystal identifier (`:"a b"`, `:"+="`) produced a parse error.
  `cr_sym_is_bare` now quotes anything outside identifier/operator form.
- **do/end-block calls in operand/element position.** `arr.map do … end[0]` parses
  as `arr.map(do…end[0])`; `cr_emit_operand` now parenthesises a block call there.
  Scoped to operand/element position only, **not** folded into `cr_needs_parens`:
  parenthesising the receiver position would newly compile `issue_3235`, whose
  answer then DIFFs on `Float#round`'s sign of zero — the honesty rule keeps the
  BUILDFAIL over a silent wrong answer (see `docs/float-rounding.md`).
- **`super` with an implicit parent.** `def initialize; super; end` in a class with
  no explicit superclass. Crystal rejects a bare `super` with no superclass, but
  the *default* superclass is `Object`/`Reference`, which does define those
  methods; a probe-backed whitelist (`cr_super_builtin_parent`) allows the
  `Object` arities (`initialize`/`to_s`/`inspect`/`hash` at 0, `==`/`!=`/`===`
  at 1) and refuses anything else.
- **`k::CODE` on a runtime value** is refused by name.

Measured **+1 PASS, +0 DIFF, −2 BUILDFAIL, +1 REFUSED**: `test_inline_yield_value_type_result`
BUILDFAIL→PASS, `test_const_path_constant_receiver` BUILDFAIL→REFUSED.

**P22r — desugared-Enumerable passthrough (landed).** The analyzer rewrites
`recv.m(args){blk}` for the 25 `builtins/enumerable.rb` methods into a bare
`__enum_m__<id>(recv, args)` helper. The C backend emits those bodies; the Crystal
backend has none to emit, so the call was refused. Where Crystal's stdlib answers
the *same* call, the emitter now reconstructs `recv.m(args) { blk }` from the
helper — the receiver is `argv[0]`, the block is preserved, and it is emitted with
the **Ruby** method name because the yield oracle (`ty_block_yield`) is keyed on
Ruby names (`drop_while`, not `skip_while`).

The scope is deliberately tiny. The full candidate set measured **21 PASS / 5 DIFF
/ 25 REFUSED→BUILDFAIL** — dishonest in both directions — so only the methods whose
Crystal stdlib form is verified identical are mapped:

- `inject`→`reduce`, `each_with_object`, `count`, `none?`;
- `drop_while`→`skip_while`, gated to Array/Range receivers: Crystal's
  `Hash#skip_while` answers an Array of **Tuples** where Ruby's `Hash#drop_while`
  answers `[k, v]` **Arrays**, so a Hash (or a widened/uninferred receiver that
  could be one at run time) keeps the refusal.

Excluded, and why: `max_by`/`min_by` reject the `(n)` argument form; `find`,
`minmax`, `max_by`/`min_by` and `partition` answer Tuples or take a different
arity; blockless forms differ; and a `reduce`/`inject` symbol op (`arr.inject(:+)`)
has no Crystal form. `none?`/`drop_while` are probe-verified but not yet exercised
by the corpus.

Measured **+4 PASS, +0 DIFF, +0 BUILDFAIL, −4 REFUSED**: `bundle_class_01`,
`count_block_poly_pred`, `hash_values_inject_sym`, `issue_3102`.

**P22s — DIFF-cluster inventory; adjacent interpolated literals (landed).** A
correctness pass: re-ran all 55 `DIFF`s from the P22r corpus, captured Crystal vs
CRuby output for each, and clustered them by root cause (plan §11). Exactly one
cluster was a genuine emitter bug. Adjacent string literals each carrying an
interpolation (`"a#{x}" "b#{y}"`) parse to a nested `InterpolatedStringNode`, whose
parts the emitter's loop did not handle — so it silently dropped every
interpolation and emitted `""` (and `"[]"`, `" done"`). `cr_emit_interp_parts` now
flattens a nested `InterpolatedStringNode` part recursively.

The other 54 are analysis- or runtime-level gaps, documented rather than refused
because a broad refusal would regress many PASS programs: Crystal's
`each`/`each_with_index`/`each_slice` return `nil` (Ruby `self`); blockless forms
return a lazy `Iterator`, not an `Enumerator`; `Float#to_s` exponent form
(`1.0e-5` vs `1.0e-05`); `Kernel#puts` does not flatten nested arrays; predicate
`===` vs `==` and `uniq` `eql?` vs `==`; `Int64` vs `Integer` in `inspect`;
`Class#<` returns `false` not `nil`; the array nil-extension cluster
(`a[3]=v`, `a,b,c=[10,20]`, `fill(v,0..9)`, 3-param auto-splat, `h[missing]`);
error class/message text; `Dir` glob order; and `Fiber#resume` value semantics.

Measured **+1 PASS, −1 DIFF, +0 BUILDFAIL, +0 REFUSED**:
`test_interp_adjacent_concat` DIFF→PASS (the gate's only transition).

**P22t — hash double-splat; defensive interpolation-part refusal (landed).** The
DIFF cluster (plan §11) named `hash_double_splat` as a real bug: the `NK_HashNode`
emitter assumed every element was an `AssocNode`, so a `**h` element read a
nonexistent `key` and emitted `nil => h`, silently diverging. Crystal has no
hash-literal double-splat (`{ **h }` is a parse error), so the emitter now builds a
`.merge` chain — runs of plain assocs become one `{ k => v }` literal and each splat
merges in, preserving Ruby's left-to-right override order; a lone `{ **h }` emits
`.dup` (Ruby copies rather than aliases). Separately, `cr_emit_interp_parts` now
records a named refusal for an interpolation part kind it does not model, instead of
silently dropping the fragment.

Measured **+1 PASS, −1 DIFF, +0 BUILDFAIL, +0 REFUSED**: `test_hash_double_splat`
DIFF→PASS (the gate's only transition; the defensive refusal caused none).

**P22u — self-returning iterators via value position (landed).** Ruby's element
iterators (`each`, `each_with_index`, `each_slice`, `times`, `upto`, ...) answer the
receiver from a block call; Crystal's answer `nil`. The emitter gains a
value-position signal: `cr_emit_expr` records the node's value-context (`cur_value`)
and resets the ambient flag to 1 for its children (always value positions), while
the discarded-expression statement fallback in `cr_emit_stmt` clears it. When a
self-returning iterator's value is used, the emitter wraps it as
`recv.tap { |r| r.m(args) { blk } }`, which evaluates the receiver once and answers
it. The wrap is gated on: an **Array/Hash receiver** (a Range or String receiver is
materialized to an Array by the emitter, so `tap` would answer the wrong object);
**no `break`** anywhere in the block (which makes the iterator answer the break
value in both languages); no safe navigation; and no user method of the same name.
Measured **+1 PASS, −1 DIFF, +0 BUILDFAIL, +0 REFUSED**: `test_block_body_rescue`
DIFF→PASS.

The `obj.x = v` value fix was **not** landed. The analyzer rewrites
`obj.send(:x=, v)` into the same `x=` `CallNode` as the assignment syntax, and Ruby
gives the two different values (the writer's return vs the RHS), so codegen cannot
tell them apart — wrapping every `x=` call fixed the assignment but broke the `send`
forms (`send_setter_returns_method_value`). It stays a documented DIFF.

**Known hole in `SpBox` — CLOSED by P22m.** (was: do not dispatch a boxed object yet)
`SpBox` used to define only `val`, `initialize`, `inspect` and `to_s`. It had **no
`sp_send` override**, so `sp_box(some_object).sp_send(name, args)` inherited
`SpObject#sp_send`, which raises. Any gate that routed a widened receiver through
`sp_box(…).sp_send(…)` was therefore only valid while the receiver held a *scalar*;
the moment the union had a user-object arm it compiled and then raised at RUN time.
That is not hypothetical: P22l lost 3 PASS programs to exactly this, and the
`SpObject#sp_send` doc comment actively claimed per-class overrides that no class
provided. See P22m below and
`~/.opencode/plan/crystal-backend-p22-plan-v2.md` for the full post-mortem.

**P22m — `SpBox#sp_send` and per-class `sp_box_send` (additive, corpus-neutral).**
The box now has a real dispatch seam:

```crystal
class SpBox(T) < SpObject
  def sp_send(name : String, args : Array(SpValue)) : SpValue
    sp_box_send(self, name, args)   # emitter emits one overload per user class
  end
end
def sp_box_send(v : SpBox(T), ...) : SpValue forall T   # generic fallback: refuses,
  raise ArgumentError.new(sp_box_undefined(v, name))   # naming the concrete class
end
```

Overload resolution picks the concrete `SpBox(Foo)` at each instantiation, which is
the property that matters: it lets **two arms of one union spell the method
differently and still both resolve**. That is the `(Tags | Array(String))#include?`
shape no single renamed call could ever reach, and the reason P22k refuses it.

`cr_emit_sp_box_send_overload` emits one arm per top-level user class carrying only
**zero-argument public instance methods** — and it walks the **superclass chain**, so
a `SpBox(Derived)` answers a method `Derived` only inherits from `Base`. (Collecting
only the class's own scopes left a subclass with no arm at all: the same
missing-relation trap P22n removed for the class header, on the dispatch path.)
Methods with parameters, block-takers, operators, `initialize`, private methods and
synthesized names get no arm and fall through to the refusal — boxing a method's
arguments per-arm fails *silently* if done wrong, so the arm set is kept to the part
that cannot.

**Corpus-neutral: +0 PASS, 0 transitions.** No emitted program routes a receiver
through `sp_send` (that gate needs `CR_POLY_DISPATCH` or a boxed local, both off),
and a stdlib container in the union has no arm either. It is landed to close the
footgun above and to make the seam real for whoever needs it, and it is verified by
direct execution rather than left as untested dead code — see the plan file for the
five measured behaviours (zero-arg dispatch, inherited dispatch, unknown name,
arity refusal, param-method refusal).

Re-running P22l's gate *on top of* this seam clears 2 of its 3 regressions
(`poly_to_s_user_class`, `poly_recv_default_value_type` go DIFF → PASS); the third,
`poly_dispatch_long_class_name`, now dispatches correctly to both user arms and fails
only on `SpBox(Array(Int64))`, which has no arm because stdlib containers are out of
scope. That makes the P22l design *safe* — and still worth **0**, since its 8
affected programs convert none. Safety was never P22l's problem; demand was.

**P22b — boxed locals (staged off; measured net-negative).** The next step was
to box a widened local as `SpValue` and unbox its reads. Measured, it is
net-negative: Crystal already represents a poly local as a **union**, and a
union resolves the local's methods natively, so boxing it discards working
behavior. The locals-only scope is **25 PASS→non-PASS regressions and 0 gains**;
the full boxed-slot scope (locals + ivars + parameters + receivers) is **76
regressions and 2 gains**. Implementing the read side — unbox at a read the
analyzer narrowed to a concrete type, boxed-local receiver dispatch, operand
boxing, and `sp_box` overloads for metaclasses and containers — fixed 18 of the
23 sampled regressions but introduced 33 new ones (**47 regressions vs 1 gain**);
the one gain is poly *parameters*/equality, not locals. The code is therefore
staged behind `CR_POLY_LOCALS`/`CR_POLY_DISPATCH`, both `0`; the additive runtime
fixes (`sp_send` with no args, `self.` receivers in the dispatch arms, `SpValue`
operand overloads, metaclass/container `sp_box`) remain. The evidence points to
boxing at widened **boundaries** (a parameter, a container element) rather than
at the local slot.

**P22c — boxed container elements (landed).** The first boundary the evidence
points at is the container element. With the `SpBox` wrapper in place, the
empty-`[]` pin now widens a heterogeneous array whose non-scalar elements have an
`sp_box` overload: a user object (its per-class overload from P22a) or a stdlib
container (`Array`/`Hash`/`Range`). Each push boxes through `cr_emit_boxed`, and
the array's `inspect`/`to_s` forward through `SpValue` → `SpBox` → the wrapped
value, so `p a` renders like CRuby's (`[1, [5]]`, or `[1, Foo(2)]` for a class
with a defined `inspect`). `cr_boxable_elem` is the gate: an element with no
overload — BigInt is the common case, since it has no Crystal spelling in the
boxed runtime — keeps the honest refusal, now naming the element's kind
(`a heterogeneous array whose element has no boxed representation (bigint)`).

The widening is regression-safe **by construction**: it only fires on an empty
`[]` literal whose pushes were previously refused, so no PASS program can
change. Three corpus programs newly emit. `poly_array_range_aref` becomes **PASS**
— its `[5]` container element boxes and the range-slice reads work on
`Array(SpValue)` unchanged. The other two expose pre-existing emitter gaps the
refusal had hidden: `block_autosplat` reaches a short-array auto-splat
(`a, b, c = ["p", 1]`), which raises `IndexError` in Crystal where Ruby nil-fills
the missing params, and `enum_with_index_value` reaches a `map.with_index` chain,
which the emitter spells as a blockless `map` followed by `with_index` (a build
error). Both are real gaps in the read/iterator surface, now visible instead of
masked behind the array refusal; neither is caused by the boxing (the
`map.with_index` one is closed by P22d below, and the short-array auto-splat is
left documented — see [P22d](#p22-object-boxing-via-spbox)). Net **+1 PASS,
+1 DIFF, +1 BUILDFAIL, −3 REFUSED**, zero PASS regressions.

**P22d — `with_index` chains (landed).** P22c surfaced two emitter gaps; this
closes the first. Crystal has no blockless `Array#map` (a blockless `map` is a
compile error: "expected to be invoked with a block") and no index-taking
`select`/`reject`/`sort_by`, so Ruby's `arr.<stage>.with_index(off) { |x, i| }`
chain did not translate. The emitter now recognizes the immediate array/range
chain and rewrites it to Crystal's indexed forms:

| Ruby | Crystal |
| --- | --- |
| `arr.map.with_index(off) { }` | `arr.map_with_index(off) { }` |
| `arr.each.with_index(off) { }` | `arr.tap { \|r\| r.each_with_index(off) { } }` |
| `arr.select.with_index(off) { }` | `arr.each_with_index(off).select { }.map(&.[0]).to_a` |
| `arr.reject.with_index(off) { }` | `arr.each_with_index(off).reject { }.map(&.[0]).to_a` |
| `arr.<stage>.with_index(off)` | `arr.each_with_index(off)` |

Two details make the output match CRuby. Crystal's `*_with_index` take an
**Int32** offset while an integer literal is emitted `1_i64`, so the offset is
cast (`.to_i32`) or the stdlib's `offset + i` becomes an Int64 and the yield
fails to typecheck. And Crystal's `each_with_index` Iterator yields
`{element, index}` **Tuples** where Ruby yields `[element, index]` **Arrays** —
the same Tuple/Array tension Phase 12 records. The pair stays a Tuple (a Tuple
auto-splats in a later `|x, i|` block and an Array does not, so a blockless
`arr.each.with_index.map { |x, i| }` keeps working), and only the `.to_a`
terminal converts it to Arrays. The shared `sort_by.with_index` desugar rewrites
to `each_with_index.sort_by { }.map { }`; a blockless `each_with_index` is now
materialized (`arr.each_with_index().to_a`) so Crystal's `sort_by` — which is not
on `Iterator` — resolves. The stored first-class Enumerator forms
(`e = arr.each.with_index`; `e.next`/`e.peek`/`e.size`) remain unhandled: Ruby's
Enumerator is rewindable and Crystal's Iterator is not.

**Measured effect (P22d).** **+5 PASS, +1 DIFF, −5 BUILDFAIL, −1 REFUSED**, zero
PASS regressions. `hash_enum_with_index_chain`, `issue_3228`,
`range_select_with_index`, `sort_by_with_index` and `with_index` (a previously
*refused* program) become PASS; `enum_with_index_value` moves BUILDFAIL → DIFF
(its stored-Enumerator re-iteration is the remaining gap). The difference ledger
pins the five shapes.

The other gap P22c surfaced — a short-array auto-splat binding fewer params than
the block asks for (`a, b, c = ["p", 1]`; Ruby nil-fills `c`, Crystal's
`a, b, c = ary` raises `IndexError`) — is left documented, not fixed. A safe
translation is blocked by the same Tuple/Array tension: Crystal requires a block
variable to keep one static type, but Ruby's auto-splat makes a param `T` when
the element is an Array and `Nil` when a scalar is bound to the first param, so
`a + b` cannot stay monomorphic. A conditional destructure
(`if e.is_a?(Array) then a, b = e[0], e[1] else a, b = e, nil end`) still infers
`b` as `T | Nil` and fails. Only the cases where the poly array's element kind is
**statically known** to be Arrays — a container-element widening like P22c's
`[1, [5], [2, 3]]`, which `yields[0] == TY_ARRAY` distinguishes before the
element collapses to `TY_POLY` — are decidable, and none is in the corpus.

**P22e — boxed instance variables (landed).** A widened (poly) instance variable
is the other slot the P22b evidence points at. Unlike a *local* — where Crystal's
own union already resolves the methods, which is why boxing a local was
net-negative — an ivar must be **declared**, and a poly one has no Crystal
spelling, so it was a hard refusal (511 corpus programs, the single largest
bucket). P22e declares it `SpValue`, boxes every write through `sp_box`, and
unboxes a read the analyzer narrowed to a concrete scalar.

Two things had to be made safe, and their safety is what keeps the refusals
honest rather than trading them for build errors:

- **A synthesized `initialize` seeds the ivar nil and the declaration becomes
  nilable (`T?`).** Crystal refuses to compile a class whose declared ivar is not
  assigned in its `initialize` ("rendering it nilable"); a class that only
  assigns it elsewhere (or has no `initialize`) therefore needs the seed. The
  seed must be `nil`, not `uninitialized T`: a read-before-write that Ruby
  answers `nil` would otherwise read a garbage reference and *segfault*
  (`test/uninit_ivar_returns_nil` pins it). The synthesized `initialize` is
  emitted only when the class has none, so a user `initialize` is never
  shadowed.
- **The ivar is widened only when every read is a shape `SpValue` answers.**
  `cr_ivar_reads_safe` refuses the ivar when a read is the receiver of a
  concrete Crystal method the runtime has no arm for (`@units.abs` on an
  Integer), when the class exposes an `attr_accessor` writer that would assign
  the raw value past the boxing path, or when some *other* poly value in the
  program (a poly parameter) already has such a call — because widening the ivar
  can be the first thing that lets that program emit, and refusing here keeps the
  diagnostic at the real cause instead of turning an honest ivar refusal into a
  `map`/`gsub` build error.

**Measured effect (P22e).** **+7 PASS, +2 DIFF, −7 BUILDFAIL, −11 REFUSED**, zero
PASS regressions, and **no REFUSED→BUILDFAIL trade**: every changed program moved
REFUSED or BUILDFAIL to PASS (or DIFF), because the read-safety gate refuses
exactly the programs that would otherwise build-fail. The four bucket programs
that became PASS are `array_new_poly_size`, `ivar_ternary_mixed`,
`param_inference_if_predicate`, `uninit_ivar_returns_nil`, `void_value_begin_writer_tail`
and `void_value_if_writer_arm`; `map_to_heap_objects` moves BUILDFAIL → PASS. The
two DIFFs (`map_untyped_block_result`, `send_setter_returns_method_value`) are a
lazy-`map` rendering and a setter-return difference, both separate gaps now
visible instead of hidden. The remaining ~500 programs in the bucket each have an
unsafe read or writer and keep their refusal.

**P22f — class/module-body declarations (landed).** The second-largest refusal
bucket (288 programs) was "a side-effecting statement in a class/module body":
any non-`def` statement in a class body was refused, because the two-pass
emitter hoists types before top-level code and a genuine side effect would run out
of order. But three groups of statements have **no emitted effect**, so skipping
them is safe and exact:

- **`module_function`, `private`/`public`/`protected`** (bare, or listing
  symbols, plus the modifier forms the analyzer has already marked): a method is
  callable in Crystal without the marker, and the analyzer has already recorded
  `is_module_function` and resolved the calls. Crystal's own `module_function`/
  `private` have different scoping, so emitting the marker would mistranslate.
- **`include M` of a user module**: emitted, because Crystal's mixin is what
  makes the module's methods available (the emitter does **not** transplant them).
  A builtin mixin (`Comparable`, `Enumerable`, `Forwardable`, ...) is *refused*:
  Crystal's `Comparable` needs a type argument and drops `between?`, and
  `Enumerable` changes the method set, so neither emitting nor dropping the
  marker is behaviour-preserving. `Kernel`/`Math` are always present and their
  calls already resolved, so those are skipped.
- **`extend self` / `extend M`**: skipped, same reason as visibility markers.

Three guards keep the bucket's refusals honest rather than trading them for build
errors: an include of a **reopened** module is refused (Crystal resolves the
mix-in at the include, so a module whose methods are added later would silently
lose them); a **constant-path** include (`include A::B`) is refused (the leaf
name is ambiguous); and a `module_function` method that touches an ivar on a
module an includer mixes in is refused (CRuby runs it on the instance, Crystal
on the module).

The same pass fixed two pre-existing gaps the unblocked programs exposed. A user
class named like a **Crystal stdlib generic** (`Box`, `Tuple`, `Array`, `Set`,
`Range`, `Proc`, ...) cannot be reopened there — Crystal auto-parameterizes the
reference or rejects it ("Tuple is not a class") — so it is now a line-anchored
refusal. And `respond_to?`/`include?`/`instance_methods`-family calls on a
**class-object** receiver joined the reflection table, turning 8 BUILDFAILs into
honest refusals.

**Measured effect (P22f).** **+8 PASS, +0 DIFF, −16 BUILDFAIL, −8 REFUSED**, zero
PASS regressions, and no REFUSED→BUILDFAIL trade: 8 REFUSED → PASS and 8
BUILDFAIL → REFUSED. `include_nested_module`, `include_chain_module_nested_const`,
`include_method_body_locals`, `mixin`, `mixin_to_s_inspect`, `module_extend_self`,
`module_function_include` and `module_function_str_method_param` become PASS.

**P22g — `yield` methods (landed).** The next-largest bucket (182 programs) was
`YieldNode`: a direct `yield` in a method body. Crystal's `yield` is the same
construct, but the method must **declare** it accepts a block (`def f(&)`), which
the emitter omitted. A method whose body contains a `yield` (and has no explicit
`&b` parameter, which stays refused because Crystal infers the proc type from the
signature) now emits `(&)`, and `yield a, b` emits `yield(a, b)`. A block passed
to such a method keeps its declared parameter count: the auto-splat that turns
`|a, b|` into one synthetic param is suppressed when the callee is a user method
that yields two values (Crystal's `yield a, b` already passes two block params).

Two shapes are refused: a method whose `yield` calls **disagree on arity** (Ruby
nil-fills the missing block parameters; Crystal infers one block signature and
rejects the second arity), and a yielding method in a program that already has a
call on a **union** receiver of a builtin-container method (`(Range | String)#each`)
whose Crystal arm is missing -- widening the yield would let such a program emit
and then build-fail on the unrelated dispatch. Blocks with optional/rest/numbered
parameters are refused too (Crystal block params take no defaults).

**Measured effect (P22g).** **+16 PASS, +3 DIFF, −4 BUILDFAIL, −15 REFUSED**, zero
PASS regressions. Sixteen previously-refused programs pass; three become DIFF.
Seven programs move REFUSED → BUILDFAIL: each exposes a *separate* pre-existing
gap the yield rewrite unblocked -- `Process.times` (unsupported), a `Struct#new`
nil-fill, a `Hash` K/V inference, a `(Range | String)` union dispatch, and three
type-flow cases in the inlined yield body. None is caused by the `yield`
translation, and the union guard above removes every case it can detect; the
remainder are documented rather than hidden.

**P22h — comparison at a widened parameter boundary (landed).** P22b established
that a poly *local* must keep its native Crystal union (boxing the slot regressed
47 programs), and pointed at widening the *boundary* instead. This is the first
such boundary. A method parameter the call sites widened to a mixed union --
`def less_or_equal(a, b); a <= b; end` called with `Int`, `String`, `Float`,
`Bool` and `nil` -- emits as one Crystal union, and an operator on it resolves
through Crystal's per-member overloads, which fails when a member lacks the
operator (`Error: expected argument #1 to 'Int64#<=' to be Float64, ..., not
String`). A **comparison** between two such parameters is now boxed to `SpValue`
on both sides, so the operator runs through the runtime's comparator instead:
`sp_box(a) <= sp_box(b)`.

Three limits make the box local rather than structural:

- **Only a comparison.** A comparison answers `Bool`, so the box never escapes
  the expression. An *arithmetic* operator answers `SpValue`, which does escape:
  `Array.new(sp_box(r) * sp_box(c), 0.0)` handed `SpValue` to a parameter typed
  `Int`, and boxing `prefix + mid` inside a method made it **return** an
  `SpValue`, so every later `s.size()` on that result became `undefined method
  'size' for SpValue`. `%` has no `SpValue` operator at all. Boxing the
  arithmetic operators cost three corpus programs and gained nothing, so they are
  left to their native union.
- **Only a parameter.** The gate is `LocalVar.is_param`, not "`type` is
  `TY_POLY`". A poly local, a poly array element or a union of user classes keeps
  its native union, which already resolves the members that share the operator.
  Boxing every `TY_POLY` operand cost 21 programs.
- **Only when it is not already an `SpValue`.** A boxed ivar read (`CR_POLY_IVARS`)
  or a boxed local is left alone, so the box is never applied twice.

One correction to the P22b note above, which cost real time: **`TY_POLY` does not
mean "emitted as `SpValue`"**. It is a top type the analyzer assigns when a slot's
writes disagree; how it *emits* depends on the slot. A widened **parameter**
emits as a raw Crystal union, which is exactly why it needs this boundary box.
The earlier helper that assumed otherwise silently declined to fire.

**Measured effect (P22h).** **+1 PASS, +0 DIFF, −1 BUILDFAIL, +0 REFUSED**, zero
PASS regressions (gate PASS, 365 baselined), the single transition being
`test_poly_equality_mixed_sites`: a mixed-union comparison that previously failed
to compile now agrees with CRuby on all ten lines, including the three rescued
`ArgumentError`s (`1 <= "x"`, `false <= true`, `nil <= nil`), which is Ruby's own
"comparison of X with Y failed". `test_nullable_poly_hash_arg_unbox` was an
incidental gain of the over-broad first cut and is correctly not part of this
phase. The difference ledger pins AGREE for the case (`poly_param_compare`).

**P22i — compound assignment to an instance variable (landed).**
`NK_InstanceVariableOperatorWriteNode` (`@x op= v`) was refused outright unless the
whole-slot `CR_POLY_BOXED` was on, which meant a plain `@count += n` on an `Int64`
ivar — which Crystal answers natively — was refused for no reason at all. That single
node was the sole refusal in `test_map_shadowed_param_poly_arg`. It now emits, like
the local case beside it, under two limits:

- **Only the arithmetic operators** (`+ - * / %`), where Crystal carries the compound
  form and the operand needs no nil guard. `**=`, `<<=`, `|=`, `&&=`, `||=` are
  refused **by name** — `<<` against a nilable `Array` slot, `|` against a nilable
  `Integer` slot and `||` against an unset ivar each need a guard the expansion does
  not carry. The old refusal said only `InstanceVariableOperatorWriteNode`; the new
  one names the construct.
- **Only a concrete scalar slot.** A widened ivar is declared `SpValue`, so the
  compound form would need an `SpValue#op=` that does not exist, and the arithmetic
  result would have to be unboxed before landing in the slot — the escape P22h had
  to avoid. A container slot (`@a *= 2` on `Array(Int64)?`) needs a nil guard, so
  `@count += n` is translated and `@a *= 2` is not.

**Measured effect (P22i).** **+1 PASS, +0 DIFF, +2 BUILDFAIL, −3 REFUSED**, zero
PASS regressions (gate PASS, 366 baselined). This is a *weak* trade — one PASS for two
programs moving from a precise refusal to a build error — and both are pre-existing
gaps this node had been masking, neither caused by it:

- `test_poly_user_include_value` — `@asked += 1` emits correctly; the class
  separately hits `undefined method 'includes? for Tags` (an `include?` →
  `includes?` remap gap in a *different* method).
- `test_safe_nav_typed_receiver` — `@count += n` on `Int64` emits correctly;
  `Player` declares `@combat : Combat` but assigns it only conditionally, so
  Crystal's "not initialized in all of the `initialize` methods" rule fires. That
  is P22e's `has_init` logic, not this node.

Neither is cheaply guardable, and refusing a compound assign *for an unrelated
reason* would be worse than the trade: a refusal that names the wrong construct is
what the honesty ledger exists to prevent. P22f achieved "no REFUSED → BUILDFAIL
trade" because its guards were predictive; here they are not, so the trades are
documented instead. A future P22e fix that declares a conditionally-assigned ivar
nilable would clear the second, and an `include?` remap fix the first. The ledger
pins AGREE for the scalar case (`ivar_op_write_scalar`).

**P22j — a conditionally-assigned ivar is nilable, and `&.` is not dropped (landed).**
P22i documented two REFUSED → BUILDFAIL trades it had been masking. This clears the
first and, in clearing it, exposed and fixed a second gap underneath.

- **The ivar declaration.** P22e decided nilability from whether a class *has* an
  `initialize`, not from whether it assigns every ivar in one unconditionally. So
  `@combat = Combat.new if armed` left `@combat` declared `Combat`, and Crystal
  rejected the class with `instance variable '@combat' of Player must be Combat, not
  Nil`. `cr_ivar_assigned_in_init` now scans the **top-level** statements of
  `initialize`'s body for a plain write to that ivar — a write nested in an
  if/unless/while/case/rescue does not cover every path — and the declaration is `T?`
  when the slot is not assigned there. That is Ruby-faithful: an ivar assigned only
  conditionally reads nil on the other path, which is exactly what `T?` says.
- **`&.` was silently dropped.** The node carries `call_operator == "&."` and
  `cr_emit_call` never read it, so every safe navigation became a plain `.`. That is
  right only when the receiver cannot be nil; on a nilable one it is `undefined
  method 'm' for Nil`. The two had to land together, because declaring `Combat?`
  turned a previously-working `.` into a build failure.

  The rewrite is `x&.m(args)` → `x.try { |t| t.m(args) }`. Three Crystal behaviours
  shaped it, each confirmed by probe after a wrong first attempt: **`&.` is unusable
  in this position** (`p(x&.m())` is `unterminated call`, because `&.` binds looser
  than the call's own parens); a nil test in a **ternary does not narrow**
  (`(x.nil? ? nil : x.m)` still reported `undefined method 'm' for Nil`); and
  **`try` is allowed on a non-nilable receiver** — which is what makes it the right
  answer, since Spinel's `TyKind` carries no nilability and `try` is exact for both.
  The block goes *inside* the braces (`x&.m { }` is a call of `m` with a block, so it
  reads `try { |t| t.m() do ... end }`); appending it after the closing brace produced
  a parse error.

**Measured effect (P22j).** **+3 PASS, +1 DIFF, −4 BUILDFAIL, +0 REFUSED**, zero PASS
regressions and **no REFUSED → BUILDFAIL trade** (gate PASS, 369 baselined):
`safe_nav_typed_receiver` (the trade P22i documented), plus
`case_when_string_range_nil_bound` and `yield_inline_ctor_self`, both unblocked
incidentally by the `try` rewrite and the nilable declaration. All three agree with
CRuby exactly. `safe_nav_arg_iterators` becomes a DIFF: it compiles now, and the
remaining disagreement (`[1, 2, 4, 5]` against CRuby) is a pre-existing gap, documented
rather than hidden. The ledger pins AGREE for both halves (`safe_nav_nilable_ivar`,
`conditional_ivar_is_nilable`).

**P22k — refuse a user-defined method on a statically unknown receiver (landed).**
This closes the second REFUSED → BUILDFAIL trade P22i documented.
`cr_translate_name` mapped `include?` → `includes?` for every non-Hash receiver,
which shadowed a user class's own `include?` into `undefined method 'includes? for
Tags`.

It is worth being precise about why that is **not** a rename bug, because the fix is
not a rename. The receiver there is a `Tags | Array(String)` union and the two arms
spell the method *differently*: `include?` is undefined for `Array(String)`, and
`includes?` is undefined for `Tags`. No single name resolves it — only boxed
dispatch could, which is the deferred project (see the phase notes). So the honest
step is a **named refusal**, and three cases are distinguished:

- a **Hash** receiver → `has_key?`, unchanged;
- a **concrete user object** that defines its own `include?` → keeps the Ruby name
  (`cr_user_method_ok`), since there is nothing to remap to;
- any other **concrete** receiver → still remaps to `includes?`. This case matters:
  `@names.include?(x)` on an `Array(String)` is correct even in a program that
  defines `include?` elsewhere, so the program-wide check must not fire on it;
- a receiver with **no concrete Crystal spelling** (a poly value) → refused by name.

A new `cr_any_method_named` answers the program-wide question, because
`cr_user_method_ok` matches on the *receiver's* class and is therefore silent for a
poly value.

**Measured effect (P22k).** **+0 PASS, +0 DIFF, −1 BUILDFAIL, +1 REFUSED**, zero PASS
regressions and no other transition (gate PASS, 369 baselined):
`test_poly_user_include_value` moves BUILDFAIL → REFUSED. The refusal is line-anchored
and names the obstruction. P22i's two trades are now both cleared. The ledger pins the
refusal.

## P23: `$!` (the last-error slot)

`$!` — the exception the innermost rescue clause is handling — was refused by
name (the bare `GlobalVariableReadNode` node kind), and it is the one global the
corpus leans on heavily: 324 programs spell it 1,186 times, almost always as
`(operation rescue $!.class)` / `$!.message`, the idiomatic "call something that
raises and report what it raised".

**Mechanism.** Crystal has no per-thread error variable, so the slot is a module
class variable:

```crystal
module SpErr
  @@last : Exception? = nil
  def self.last : Exception?; @@last; end
  def self.last=(v : Exception?); @@last = v; end
end
```

Every rescue clause sets it to the exception it caught and restores the previous
value when the clause finishes; the restore lives in an `ensure`, so the clause's
*value* is still its body's last expression (Crystal's `begin`/`ensure` is an
expression). The `rescue`-modifier form gets the same treatment around its
fallback. A whole-program pre-pass (`cr_mentions_last_error`) decides whether the
program mentions `$!` at all, and both the slot and the save/restore are emitted
only when it does — so a program that never spells `$!` is byte-identical to
before, and the gate sees zero transitions outside the programs below.

`$!` in a value/receiver position emits `SpErr.last.not_nil!` (inside a clause it
is never nil); in a nil-tolerant position (`p $!`, a `.nil?` receiver, an `||`
left arm) it keeps the nilable slot so `p $!` still answers `nil` outside a
clause, as Ruby's does. **A write to `$!` is refused by name** — Ruby's `$!` is
read-only (`$! = e` raises `NameError`), so there is nothing faithful to emit —
and so is every other global, now by name (`$log`, `$stdout`, `$~`, `$stdin`, …)
rather than as a node kind.

**Measured effect (P23).** **+7 PASS, +5 DIFF, +27 BUILDFAIL, −39 REFUSED**, zero
PASS regressions (gate PASS, 468 baselined), full 7,162-program corpus:

- REFUSED → PASS: `instance_eval_rescue_modifier`, `issue_2979`, `issue_3130`,
  `issue_3132`, `issue_3312_transpose_reduce`, `numeric_step_zero`,
  `range_step_endless_block`;
- REFUSED → DIFF: `basicobject_dup_rescued`, `file_reopen_closed`, `issue_2978`,
  `string_clamp_ranges`, `struct_index_dynamic`.

**The 27 REFUSED → BUILDFAIL are exposed pre-existing gaps, not new ones.** These
programs used `$!`, so the `$!` refusal was *all* that stood between them and the
compiler; once `$!` emits, the operation they are testing — a call that Ruby
accepts specifically so it raises — turns out not to have a translatable Crystal
form. This is the P22g pattern (a real feature that unmasks latent gaps), and the
gaps belong to the allowlisted-call path, not to `$!`:

- Crystal lacks the method or constant: `File.pid`, `File::LOCK_EX`, `Kernel`,
  `Range#last`, `Dir#pos=`, `Dir.home(user)` (arity), `Range::ItemIterator#peek`;
- the argument type cannot type-check in Crystal: `Array#fill` with a `String`
  offset, `Hash#dig` with a mismatched key type, `File#read`/`File.join`/`#[]=`
  with a `Nil` or wrong type, `Float#+ Nil`, `String#+` with no argument,
  `Time.utc(Int, String, Int)`;
- dispatch on a nilable/union receiver: `Nil#instance_eval`, `Nil#<=>`,
  `Regex::MatchData? #deconstruct_keys`, a `Dir | Int64` union;
- `reduce` invoked without a block.

Two of these signatures (`expected argument`, `Range#last`) already occur among
the pre-existing 322 BUILDFAILs, so the gap *classes* are known; the remaining
work is to convert them to named refusals (a type/arity check on the
allowlisted-call path) or to fix them. Until then, the honest statement is that
`$!` is supported and these 27 programs fail to build on an unrelated, already
untranslatable operation.

**Divergences that remain.** `$!` holds the exception *object*; `p $!` and
`$!.class` still render Crystal's class name and message text, which are not
always Ruby's, so most `(op rescue $!.message)` programs are DIFF rather than
PASS. `$!` is a single program-wide slot with save/restore rather than a
per-thread, per-clause stack; nesting is handled (each clause saves and restores)
but a `Thread` running a rescue would share it.

## P24: user exception classes carry a Ruby exception base

A program's own exception class could be declared and rescued, but not raised
with a message. With `class MyErr < StandardError`, `StandardError` has no
Crystal type, so `cr_emitted_parent` dropped the base and the emitter wrote a
plain `class MyErr; end`. `Exception#initialize` then had no Crystal
counterpart, and `raise MyErr, "boom"` — which emits `MyErr.new("boom")` — failed
to build: *wrong number of arguments for 'MyErr.new' (given 1, expected 0)*.

**Mechanism.** Three fixes, all in the class/rescue path:

- A user exception class now writes a Crystal base (`cr_exception_superclass`):
  when the Ruby superclass is an exception class that is not itself an emitted
  user class, the header becomes `class MyErr < <mapped Crystal exception>`.
  Crystal's own name is used where it exists (`ArgumentError`, `RuntimeError`,
  `IndexError`, …) and `Exception` otherwise. The fallback is invisible in the
  subset — `is_a?`, `superclass` and `ancestors` are refused, and the one broad
  rescue already maps to `Exception`.
- `rescue App::Error` / `raise App::Error` resolve the **qualified** emitted name
  (`cr_emitted_class_name`: the `enclosing_class` chain joined with `::`). Before,
  a namespaced user class was refused as *"the exception class 'App::Error' has
  no Crystal equivalent"* for a class the emitter had just written itself. The
  leaf match still handles `rescue Error` inside `module App`.
- `raise "message"` now emits `raise(RuntimeError.new(...))`. Crystal's
  `raise(String)` raises a bare `Exception`, not Ruby's `RuntimeError`, so
  `rescue RuntimeError` missed it and `$!.class` rendered `Exception`.

**Measured effect (P24).** **+6 PASS, +5 DIFF, −9 BUILDFAIL, −2 REFUSED**, zero
PASS regressions (gate PASS, 475 baselined), on the 7,162-program corpus:

- REFUSED → PASS: `rescue_namespaced_exception`;
- BUILDFAIL → PASS: `class_new_block_named`,
  `exception_override_message_unqueried`, `exception_uncaught_class_display`,
  `raise_user_subclass`, `rescue_target_reused_local`;
- BUILDFAIL → DIFF: `exception_inspect_empty_message`,
  `exception_namespaced_default_message`, `exception_nonstring_message`,
  `exception_own_to_s`, `modifier_rescue_standard_error`;
- REFUSED → BUILDFAIL: `i1041`.

The five BUILDFAIL → DIFF are **unmasked pre-existing message divergences**, not
new ones: they needed a user exception class to build at all, and once it does,
the *text* Crystal reports differs. Crystal's `Exception#message` is `String?`
and nil when unset (Ruby's defaults to the class name), `inspect` omits the space
before the message, and a subclass that redefines `to_s` to a non-String has no
Crystal spelling. `i1041` is the same shape: `"caught: " + e.message` needs the
nilable `String?` coerced, which the emitter does not do. These are pinned in
the difference ledger rather than fixed.

**What was decided against.** Mapping the *missing stdlib* exception classes
(`TypeError`, `NoMethodError`, `FrozenError`, …) onto a shim was measured and
rejected: 208 refused programs reference them, but only 55 have that as their
sole obstacle and none raise one themselves — they test a *runtime* `TypeError`
that Crystal rejects at compile time or answers as a different class. A shim
would unmask BUILDFAIL with no PASS to gain, and a `rescue TypeError` that
silently misses is exactly the "compiles and disagrees" outcome the rejection
discipline forbids. They stay refused, now naming the class. A
`StandardError < Exception` shim was rejected too: it would narrow the existing
broad rescue (which maps to `Exception`) and regress PASS.

> **Closed by the branch experiment (2026-10-17).** The survey had put this
> family at **117 sole-obstacle programs** then (119 now — `NoMethodError` 43,
> `TypeError` 31, `NameError` 13 carry most of it), so the question was re-run
> as an experiment rather than a re-assertion: branch `cr-e2-exception-shim`
> emits the missing classes as Crystal shims and measures on the 7,347-program
> corpus of the time — **+3 PASS, +12 DIFF, +102 BUILDFAIL**. The predicted
> trade (unmasked BUILDFAIL, no PASS) came true almost exactly, and the branch
> also classified what fixing it further would take: per-class constructor
> arities, per-class members (`SystemExit#status`), and raise-site dispatch
> under poly receivers. The family stays refused, naming the class. See
> [the ladder the obstacle survey
> implies](#the-ladder-the-obstacle-survey-implies).

## P25.0: valued control flow, and expression forms for the value position

The largest first-obstacle bucket in the P25 plan's §1 histogram was
`ArgumentsNode`, on 180 programs. That was a **mislabel, not a design limit**:
Prism stores even a single `return`/`next`/`break` operand inside an
`ArgumentsNode`, and the expression walker has no case for `ArgumentsNode`. A
valued `return` therefore fell through to the generic fallback, which names the
node *kind* of the wrapper, and every valued return/next/break in the corpus was
refused as `ArgumentsNode` — for a construct Crystal supports exactly
(`return v`, `next v`, `break v`). It survived twenty-four phases because the
first-obstacle histogram is an upper bound and nothing compiled the output.

**Mechanism.** Three changes, one idea: the value position and the statement
position must agree.

- `cr_emit_ctl_value` unwraps the wrapper. No operand is a bare keyword; one
  operand emits directly; two or more is refused **by name** — Ruby answers an
  Array there and Crystal a Tuple, so emitting it would be the wrong shape.
- `case`, `unless`, `while` and `until` were handled in the statement walker
  only, so a value-position use fell through to the same fallback. All four are
  expressions in Crystal, and `while`/`until` answer their `break` value exactly
  as Ruby's `loop` does, so each statement emitter now serves both positions
  (indent 0 in value position).
- The bare node-kind fallback named a Prism type string. `cr_kind_why` maps the
  common ones to the construct a Rubyist is looking for (`a lambda/proc`,
  `pattern matching`, `` `defined?` ``, `a backtick/command string`, …); the
  kind name stays for the long tail, which is greppable either way.

**Found on the way — a wrong answer, not a refusal.** `unless c; a; else; b;
end` read its else branch from `consequent`, but Prism stores an UnlessNode's
else under `else_clause`. The read found nothing, so the else branch was
**silently dropped** — a wrong answer that would have shipped as a DIFF, in the
same program as a correct `unless`. Now `else_clause`. (`first_why` was also
widened 160 → 320: several existing reasons ran past the old size and were cut
mid-identifier, which hid the reason *and* split the survey histograms at the
cut.)

**Measured effect (P25.0).** **+44 PASS, +3 DIFF, +27 BUILDFAIL, −74 REFUSED**,
zero PASS regressions (gate PASS, 484 baselined), on the 7,347-program corpus:

```
PASS 484 → 528    DIFF 86 → 89    BUILDFAIL 347 → 374    REFUSED 6430 → 6356
```

43 programs went REFUSED → PASS and one DIFF → PASS. The other 74 stopped being
refused and landed on a later obstacle (27 BUILDFAIL, 4 DIFF) — which is the
point: of 180 programs whose *first* obstacle was `ArgumentsNode`, only 44
have no obstacle behind it.

**One new wrong answer is now refused.** `loop { e.next }` is the shape Ruby's
`loop` exists for: the block raises `StopIteration` and `loop` catches it and
answers its result. Crystal has no `StopIteration` — `Iterator#next` answers a
`Stop` value — so the same source never terminates. `cr_subtree_calls_next`
refuses a `loop` whose block body calls zero-argument `next`, rather than
emit a hang. (`e.next` outside a `loop` is untouched: nothing observes the
raise, and a bounded walk translates exactly — the one PASS program that uses
`e.next` does not use `loop`.)

**Three new divergences are pinned in the difference ledger**, each a pre-existing
gap the new emission exposed rather than a new bug, each with the root cause in
its `expect_diverge` note:

| program | divergence |
|---|---|
| `issue_2873` | `Hash#each` yields the pair as a two-element **Array** when the block takes one parameter; Crystal yields a **Tuple**. Observable only when the block looks at the pair, which the emitter cannot prove. |
| `issue_2966` | Ruby has `TrueClass` and `FalseClass`; Crystal has one `Bool`. `TrueClass === false` is false in Ruby, true in Crystal. |
| `poly_index_range_forms` | Ruby's `String#[]` with an Integer index answers a one-character String; Crystal answers a **Char**. |

## R2: the boxed empty-container rung

The biggest *sole-obstacle* bucket after the method ladder was
`untyped empty container`: **116 programs** — 72 `a = []`, 44 `h = {}` — whose
emission refused on an empty literal that Crystal cannot type. The optimizer's
answer (P21's per-`T` arrays) only carries scalar pushes; the bucket above it is
everything else, which is what this rung carries.

**Mechanism.** One idea, spelled out at every site a container value passes
through: a *value-position* empty literal emits the boxed spelling —
`Array(SpValue)` / `Hash(SpValue, SpValue)` — and every flow through it boxes the
same way, so the boxed container is honest at every boundary:

- **Literal sites.** An empty literal whose element type the analyzer pinned
  to a concrete Crystal type still emits `Array(T).new`; only the unresolved
  ones emit the boxed form, and the *same* scan (`cr_empty_literal_kind`)
  answers what a slot receiving it must carry, so registration and
  emission cannot disagree.
- **Registration is keyed, not global.** Decl wedges keep the shipped bare-name
  policy; a pre-pass before Pass 1 (`cr_scan_pin_flow`) registers the flows the
  wedges cannot see — a literal *argument* pinning a callee's parameter
  (`f([])` under `def fill(memo); memo << 1; end`), a `yield(e)` pinning a block
  parameter, and after this rung's fallout, a *chain* of the same through
  explicit `return`s — under `"<scope>@<name>"` keys, so `def fill(memo)`'s Int
  slot and `def spread(xs, memo)`'s poly slot do not cross-contaminate. Gates
  check both keys.
- **Boxed-element block parameters are not containers.** A `map` over a boxed
  array *yields* the SpValue; binding it needs the dispatch seam, while the
  container-holder local never does (its own methods answer natively). Mixing
  the two in one set silently mis-gated both; they are separate sets now.
- **Ruby's nil-answer arithmetic, at every boundary the rung opens:** `pop` /
  `shift` / `first` / `last` / `min` / `max` on an empty or missing-element
  container answer nil through runtime helpers (Crystal raises);
  `a[i] = v` on a boxed array grows with nils, applies negative indices from
  the end, and raises `IndexError` with Ruby's own message below −len — an
  empty array prints `minimum: 0`, never `−0`. Index *reads* keep the
  nil-tolerant `]?` form the existing machinery carries.
- **Ivar containers agree between decl and init.** The decl's own narrowing
  (`@l` of `Cart` → an object array from its index stores) and the boxed init
  literal disagreed; the empty-literal-pin was answered by the *same*Scan on
  both sides (`cr_ivar_empty_pin` — writes attributed by the scope's owning
  class), and ivar reads/stores consult the class-scoped pin like locals do.
- **Hash wedges only answer what the analyzer left unresolved.** The wedge's
  first-store scan keyed by bare name lifted the first `h[..]=v` in the whole
  program onto every same-named local and threw the analyzer's per-method
  types away (`test_empty_hash_int_int_no_widen` regressed exactly there and
  pinned the rule): an `h` the passes typed keeps its own annotation.
- **A chorus of small agreements the fallout named:** a `Tuple` element of a
  boxed array stores its Ruby shape (`v.to_a` — `class Tuple` cannot be
  reopened); `Int32`-returning native answers (`Array#size`) need an exact
  `sp_box(v : Int32)` overload or every `size` boundary is a build error;
  SpValue gained `<=>` overloads so `min`/`max`/`sort` still compare; a user
  method whose every return path answers a container element registers, and
  the caller's `.method` on the answer dispatches (`p c.bank(2).n`).

**Measured effect (R2).** **+45 PASS, +9 DIFF, +86 BUILDFAIL, −140 REFUSED**,
zero PASS regressions (gate PASS, 528 baselined; reject test and the difference
ledger both pass, the ledger now carrying 6 new `expect_agree` pins and 2 new
refusals), on the 7,347-program corpus:

```
PASS 528 → 573    DIFF 89 → 98    BUILDFAIL 374 → 460    REFUSED 6356 → 6216
```

Most of the 140 unstopped programs still stop behind a later obstacle —
concentrated now in method-boundary unboxing (`x = f([])` then arithmetic on
`x`), mixed-type stores onto a first-store-pinned container, and the
`Hash.new(default)` family. One shape is refused by name rather than emitted:
`Hash.new(default)` in **value position** (Crystal cannot infer the key type
there; only a first-binding local is pinned concretely) — that refusal keeps
`empty_hash_method_return` REFUSED until the default-hash shape is modelled.

**Materialized fallout given a name rather than a wrong answer:** a concrete
(non-empty-literal) array keeps Crystal's own index-store error instead of
Ruby's grow (`Index out of bounds` vs `index -9 too small for array; minimum:
-3`); the rung owns the boxed path only, and the difference ledger pins the
boxed side.

## The ladder the obstacle survey implies

A program is refused at its **first** unsupported construct, so the
first-obstacle histogram is an upper bound on what fixing a bucket buys — the
usual suspect has a second obstacle behind it. That is what hid the
`ArgumentsNode` bug: 180 first-obstacle programs, 44 of them clear.

`SPINEL_CRYSTAL_WHYS=1` makes the emitter print **every** unsupported reason (it
scans the whole program regardless), and `scripts/crystal_obstacle_survey.sh`
reports, per reason, how many programs have it as their **only** obstacle — the
real ceiling on a single fix. Re-measured 2026-10-18 at HEAD (after E10 rung
#1; the previous table was computed before it landed and every row shifted; E10
rung #2 has since consumed the `zero?`, `===`, `each_char`, `reverse_each`,
`replace`, `product`, `sort!`/`uniq!`/`sort_by!` and `GC.start` entries) on
the 7,474-program corpus:

```
refused 6,256   sole-obstacle 2,043  (33%)
```

| sole-obstacle family | programs | what it would take |
|---|---|---|
| method not in the Crystal subset | **559** | a per-name ladder; the cheap tail is `to_sym` 6, `zero?` 5, `each_char` 5, `chomp` 5, `===` 5, `between?` 4, `reverse_each` 4, `to_h` 4, `replace` 4, `product` 4, `[]=` 4, `ord` 3, `sort!`/`uniq!`/`sort_by!`/`collect`/`collect!` ~3 each — and the heavy ones need a Crystal type or emulation: `method` reflection 33, `Rational` 27, `proc` 20, `class` 20 (the deliberate pass-through refusal), `Integer()` 14, `Complex` 14, `instance_exec` 10, `pack` 9, `catch` 6, `slice!` 5, `lazy` 5, `lambda` 5, `encoding` 5 |
| method not available on this receiver | **394** | grew as rung #1 unmasked it; per-receiver; `Object`-no-such-method 84 (`equal?` 17, `respond_to?` 13, `eql?` 11, `then` 8, `frozen?` 8, `freeze` 5, `send` 4 …), `String#<<` 46 (a mutable buffer), class-object reflection 33, `GC.start` 21, `Fiber.yield` with a value 11, `Time#to_s(format)` 11, `Thread#join` timeout 10, `Time.at` fractional 9, `Range#lazy` 9, `Hash#key?` 7, `Array#slice` 7, a ~150 tail |
| an instance variable with a poly/unknown type | 139 | a declared type or a boxed member |
| a side-effecting statement in a class/module body | 132 | reject the statement, or run class bodies at load in declaration order |
| the exception class has no Crystal equivalent | 119 | **measured and refused**: branch `cr-e2-exception-shim` shipped the shim and scored +3 PASS / +12 DIFF / +102 BUILDFAIL (see the P24 note); `NoMethodError` 43, `TypeError` 31, `NameError` 13 |
| a lambda/proc (`-> {}` / proc) | 64 | Crystal procs cannot close over a mutated local the way Ruby's do |
| pattern matching (`case ... in`) | 57 | `case`/`in` has no Crystal form |
| an integer that overflows 64 bits | 52 | needs a BigInt shard this emitter does not pull in |
| a keyword-argument hash in a positional position | 37 | a `{k: v}` argument, not a positional Hash |
| a class named 'X' (a generic stdlib type cannot be reopened) | 31 | reject the reopen, or alias the emitted name |
| a yielding method called on a poly receiver | 26 | the poly-receiver dispatch seam |
| keyword/rest parameters | 21 | forward as a typed array |
| everything else | 412 | Enumerable helpers on a poly receiver — the synthesized `__enum_*` calls — **122**, the tail's largest family and the same poly seam as the row above; globals 42 (both read and write), the `Regexp` spelling 26, splat shapes 24, `super` with no superclass 16, `Enumerator` 12, `defined?` 12, compound write nodes (`op-assign`/`&&=`/`||=`) 20, `Hash.new(default)` in value position 10 — R2's named refusal … |

The order is still the ladder — but "the ladder" is now read as **cumulative
ceilings**, which is what `scripts/crystal_ceiling_survey.sh` measures: for a
SET of fixes, how many programs have *all* their obstacles inside the set.

### Ceilings (2026-10-18, same corpus state as the table above)

| cumulative set | programs cleared | adds |
|---|---|---|
| S1: the second cheap-name batch + `GC.start`/`GC.stat` elision | 95 | 95 |
| S2: + `Object`-receiver names (`equal?`/`eql?`/`then`/`freeze`/`frozen?`/`respond_to?`) | **175** | +80 |
| S3: + `String#<<` rebinding, the `Regexp` constant spelling, `Hash.new(default)` | **270** | +95 |
| S4: + the exception-class shim — *measured no-go*, reference line | 426 | +156 |
| S5: + the two structural buckets (poly ivars, lambda/proc) | 682 | +256 |
| S6: + the chokepoints (class-body order, kwrest, kw-hash-to-positional, globals, class rename) | 1,237 | +555 |

Two rules the numbers enforce. **Clearance is not PASS:** rung #1 converted its
140 cleared programs into 31 PASS (the rest landed DIFF/BUILDFAIL), so S2's
175 is a candidate rung worth probing, not 175 PASS in hand. And **compound
ceilings over-estimate where a family's fix is semantic, not syntactic:** S4
adds +156 on paper, and the E2 branch's shim actually delivering +3 PASS is the
measured correction — refusal families hide compile-time rejections that a
name-level fix unmasks as BUILDFAIL, never as PASS. The `__enum_*`/`yield_poly`
poly-receiver seam (122 + 26 sole, 248 first-obstacle) is the same structural
door S5 knocks on, from the tail side.

One caveat on the two "method" rows: the per-name counts come from the
name-preserving view (a program naming two different globals is *not* sole
there, but is sole once names collapse), so each named count is exact and the
family total is the normalized one — 1,802 programs are sole under the
stricter view against 2,043 under the normalized one.

## E10 rung #1: the cheap per-name method batch

The ladder's first rung took the cheap names of the *method not in the Crystal
subset* row — the ones a build-and-run comparison hand-verified on both sides —
and carried each to one of three ends: **allowed** (the name joins
`cr_builtin_ok`), **remapped** (an emitter rewrite in `cr_emit_call_special`
with the Ruby semantics spelled out), or **kept refused with a sharper reason**
(the shapes a Crystal overload cannot take). Twelve names moved:
`inject`, `format`/`sprintf`, `rand`, `scan`, `match?`, `each_line`, `chr`,
`downto`, `block_given?` — plus `upto`/`tap` semantics that already rode
existing machinery.
The per-name decisions, each against a dual CRuby-4.0.6 / Crystal-1.21.1 probe:

- **`inject`.** The `inject` → `reduce` translation, the literal-symbol fold
  (`inject(:+)`) and the block form already existed; only the allowlist entry
  blocked them. Newly refused: the operator fold given *by a variable*
  (`a.inject(op)`) — the desugarer only folds literal symbols, and Crystal's
  `reduce` takes only a block — and the `Symbol` seed divergence stays pinned
  (Ruby's `["a","b"].inject(:+)` raises `NoMethodError`; the fold produces
  `"ab"`).
- **`format` / `sprintf`.** Crystal's `sprintf` remap, with three guards: a
  literal format carrying a Ruby-only named directive (`%<name>s`, `%{name}`)
  or positional numbering (`%1$s`) is refused at the Ruby line (4 corpus
  programs, named); a non-literal format is refused because it cannot be
  screened; and an Array-typed argument is wrapped `[(...)]` because Crystal's
  Ruby-compat overload *eats* an Array-typed argument as the argument list
  itself (`sprintf("%s", arr)` answers `"1"`). The `%c` directive carries
  Ruby's dual argument through both `%`-sugar and `sprintf`: a
  statically-String argument is rewritten to its first character, which Ruby
  uses ("hello" gives "h", "あ" stays あ) and Crystal's formatter otherwise
  raises on ("Expected a char or integer"); Integer args are codepoints in
  both and ride verbatim.
- **`rand`.** Bare, Int and Range shapes are Crystal-identical (allowlist);
  the Float argument is remapped (`rand(3.5)` is `rand(3)` in Ruby, Crystal
  answers a Float) through `.to_i`; an argument that is not statically
  Integer/Float/Range (a poly or symbol box) is refused — Crystal's `rand` has
  no overload for the union. `srand` stays refused (absent from Crystal).
- **`scan`.** A runtime shim, `sp_scan_ruby`: Ruby answers the whole-match
  String per entry when the pattern has no capture group and the Array of
  captures (nils for non-participating groups, whole match *not* included)
  otherwise; Crystal's scan yields `MatchData`. `MatchData#to_a.size == 1`
  discriminates the two shapes *per match at runtime*, with no static group
  counting. A String pattern is Ruby-converted verbatim (`Regex.new(pat)`,
  metachars stay active — matching Ruby's `String#scan(String)`); the empty
  pattern matches n+1 sites in both; the block form answers the receiver. The
  multi-param splat decision gained `blk_splat_hint` so a scan block's params
  destructure captures like Ruby's.
- **`match?`.** Overload helpers, `sp_match_p`, covering String/Regex
  receiver-and-pattern swaps and the offset form. The offset is a byte offset
  (Crystal's `Regex#match(str, pos)` means the same byte offset), narrowed to
  `Int32`; Ruby's *negative* offset counts from the end, so the helpers rewrite
  `pos < 0` as `bytesize + pos` first. `match?` answers a Bool and leaves `$~`
  untouched (Crystal has no global to touch). A pattern that is not statically
  String/Regex is refused (3 corpus programs).
- **`each_line`.** Remapped to `.each_line(chomp: false)` — Ruby keeps the
  newline, Crystal strips it by default. A separator argument is refused
  (Crystal's has no separator form). The block form that uses its value gets
  the tape's tap-replica spelling inline (the tape runs *after* the special
  branches, which would answer Crystal's `nil`), and a `break` inside such a
  block is refused — Ruby answers the break value, the wrap would lose it.
  Blockless chains ride the existing Enumerator→Iterator machinery; a stored
  Enumerator's `.next` and Iterator-missing `.take` remain measured gaps.
- **`chr`.** Two constructs under one name. `Integer#chr` is `sp_int_chr`
  (`n.chr.to_s`): values 0..255 are byte-identical, and beyond 255 Ruby raises
  `RangeError` where Crystal prints the UTF-8 character — annotated, not
  guarded (Crystal has no `RangeError` to raise; it is in the refused-constants
  table). `String#chr` — the first *character* — is exactly `s[0, 1]`
  (`String#[]` counts characters in both languages, so a multibyte first char
  and the empty receiver are byte-identical). The NUL byte renders `\x00` in
  CRuby's inspect and `\u0000` in Crystal's — one of the render divergences the
  ledger tracks.
- **`downto`** (with `upto`): allowlisted; the self-returning tape's receiver
  guard was extended to the Integer iterators, and to String for `each_line`.
- **`block_given?`.** Absent from Crystal, whose optional-block idiom is an
  overload pair on block presence (`def f(&)` + `def f`, the `File.open`
  precedent — verified in a probe: `f` resolves to the blockless copy, `f { }`
  to the `&` copy). A def whose body *reads* `block_given?` is emitted as that
  pair: the `&` copy answers it `true`, the blockless copy answers it `false`,
  and the blockless copy's `yield` becomes a raise — Ruby answers
  `LocalJumpError` there and Crystal prints nothing, so stdout is empty from
  that line either way. Pairing stays off when the shape already refuses
  (a `&b` parameter, keyword/rest params, non-uniform yield arity, an
  unverified poly call) — the refusal remains the answer there. The name
  itself is still *not* allowlisted: a `block_given?` outside one of these
  bodies was a static lie and stays refused.

### What the rung measured

On the 127 programs whose *only* obstacle was one of these names (the
sole-obstacle lists from `scripts/crystal_obstacle_survey.sh`), after the rung:

| name | PASS | DIFF | BUILDFAIL | REFUSED |
|---|---|---|---|---|
| scan | 5 | 1 | 8 | 1 |
| format | 2 | 0 | 1 | 4 |
| each_line | 1 | 0 | 3 | 4 |
| inject | 2 | 1 | 3 | 2 |
| match? | 2 | 0 | 4 | 3 |
| chr | 4 | 0 | 2 | 0 |
| rand | 3 | 1 | 1 | 2 |
| downto | 3 | 3 | 1 | 0 |
| block_given? | 9 | 0 | 4 | 0 |
| **total (140)** | **31** | **6** | **27** | **63** |

The row is the honest shape of the obstacle survey's warning: an allowance is
not a PASS. Thirty-seven of the 140 now *build and run* (31 agree byte for byte),
the rest surface the next obstacle — a pre-existing one the earlier refusal was
masking, or a shape the rung itself refuses.

### What the unmasking surfaced

The BUILDFAIL/DIFF tail is a mix of four classes:

1. **Pre-existing fallout, newly materialized.** The corpus had refused these
   programs at the batch's names, so their *second* obstacle never got a build
   attempt: `MatchData | Nil` indexing after `match` (6 scan/regex programs),
   invalid-in-Crystal regex backrefs (`(?<1>…)` numeric group names —
   "subpattern name must start with a non-digit"), the undefined
   `RUBY_REVISION` constant, `Symbol#succ`, a module function shadowing
   `Integer()` (a constant-name parse error in Crystal), `Time#-` with a
   String, and the R2 empty-container pin meeting a runtime-union (`scan`
   entries) instead of the analyzer's String. None is a regression; all are
   now visible and measurable instead of hidden behind a name.
2. **A pre-existing *silent* wrong answer, found and fixed.** Allowing `chr`
   exposed that the corpus's embedded-NUL programs had never actually been
   built past their first obstacle — and that the string-literal escape read
   `nt_str` with strlen semantics, silently truncating the emitted literal at
   an embedded NUL (`s = "a\0b"` emitted as `s = "a"`). The parse side stores
   length-preservingly (`nt_put_str(..., pm_string_length)`); `cr_emit_escaped`
   now walks the explicit length, and the node-table call sites pass
   `nt_str_len`, so a NUL escapes as `\x00` exactly as any other control byte.
   The analyzer-side readers of string content still truncate at a NUL; the
   literal emission is the part that was shipping a wrong value verbatim.
   Alongside it, `String#chr` (the first character, `s[0, 1]`) unmasked
   issue_3083's `%c`-with-String-argument crash in Crystal's formatter — the
   `%` and `sprintf` arms now rewrite such an argument to the character Ruby
   uses, and that program went REFUSED → PASS.
3. **A Crystal stdlib limitation, now refused honestly.** `Range#cover?` with
   a Range argument: Ruby walks the other Range's endpoints; Crystal's
   `covers?` fails to typecheck against another Range
   (its own `value >= begin_value` sees a Range). Refused at the Ruby line
   rather than landing in range.cr.
4. **The rung's own refusals** — the named shapes above: poly `match?`
   patterns, scan blocks whose tail value is used, separator `each_line`,
   variable-held symbol folds, non-numeric `rand` arguments.

### What stayed refused, and why

The heavier names of the row stay future rungs, each with its shape known from
probes: `catch`/`throw` (an exception-tag shim, measured doable), `[]=` array
splice (a runtime splice helper, roughly an R2-sized change), `chomp`
(net-negative on nilable receivers — `gets.chomp` — measured), `to_sym`,
`setbyte`, `replace`, and the `class` pass-through (Crystal's `x.class` is not an
Object; the `p x.class` scalar shim does not descend into composite literals or
method bodies, so `p [1].class` would print `Array(Int32)`). `srand` cannot be:
the name is absent from Crystal entirely.

## E10 rung #2: the second cheap per-name batch

The same shape as rung #1: the remaining cheap names of the two method rows —
each carried to **allowed**, **remapped**, or **kept refused with a sharper
reason**, against a dual CRuby-4.0.6 / Crystal-1.21.1 build-and-run probe. Ten
names moved — `lines`, `each_char`, `zero?`, `sort!`, `sort_by!`, `uniq!`,
`replace`, `reverse_each`, `product`, `===` — plus a statement-position
`GC.start` → `GC.collect` rewrite. Each joins `cr_builtin_ok` only alongside a
receiver gate in `cr_emit_call_special`: the allowlist entry alone never
decides a call, and every shape the gate does not cover is refused with a
line-anchored reason. A receiverless call to any of the receiver-defined names
is refused unless the program defines the name itself (the same bare-receiver
guard the earlier rungs learned to need).

- **`lines`.** A String rewrite: `lines` is `lines(chomp: false)` — Crystal
  chomps the terminator by default, Ruby keeps it (probed byte-identical,
  terminators and trailing empty line included). Crystal 1.21 knows only that
  one signature, so the separator forms — `lines(sep)` and paragraph-mode
  `lines("")` — and the block form (a compile error on Crystal's `lines`) are
  refused at the Ruby line.
- **`each_char`.** The blockless chained form rewrites like `chars`,
  `.chars.map(&.to_s)`, mapping each `Char` back to a one-character String —
  what the corpus's chained uses want (`s.each_char.map { … }`, issue_2901).
  The block form is refused: Crystal's block parameter is a `Char` where Ruby
  yields a one-character String.
- **`zero?`.** Concrete `Int`/`BigInt`/`Float` receivers pass to Crystal's own
  `zero?`; a widened receiver keeps the dynamic-dispatch model's answer;
  anything else is named (Ruby's `zero?` is numeric).
- **`sort!`, `sort_by!`, `replace`, `uniq!`.** Array mutators Crystal spells
  identically, and all four answer the receiver in both languages (probed,
  comparator block and aliasing included); `sort_by!` needs its block in both.
  `replace` additionally requires one argument whose element type matches the
  receiver's — Crystal's `replace` will not take `Array(SpValue)` for an
  `Array(Int64)` — so widened or foreign operands are named. `uniq!` is the
  one the probe caught: **Ruby answers nil when nothing was removed**, Crystal
  answers the receiver — so `uniq!` passes at statement position only, and its
  used value is refused by name. On widened arrays the blockless forms are
  fine: the runtime's boxed value carries `<=>`, `==` and `hash`, so those
  comparisons run with Ruby's semantics at runtime.
- **`reverse_each`.** Answers an `Enumerator` without a block in both
  languages, and the block form's self-answer rides `cr_iter_returns_self`'s
  tape. The refusals are the shapes that cannot compile or cannot agree: a
  beginless Range (its expansion reads the nil endpoint — probed inside
  `range.cr`), a Float- or String-bounded Range (the same succ/step gap as
  every other iteration on those), a Range that arrives as a value, where the
  type model cannot see whether it has a begin at all, and blockless
  `each_with_index`/`each_pair` chains — Crystal's Enumerators carry those
  elements as Tuples, printing `[{20, 1}]` where Ruby answers `[[20, 1]]`.
- **`product`.** The one-arm form rewrites: `a.product(b)` is
  `a.cartesian_product(b).map(&.to_a)` — Ruby's order and its Array-of-2-Arrays
  shape (probed byte-identical, empty operand included). Both sides must carry
  a static Crystal array type (the gate's own test) or be literal arrays,
  because the rewrite calls a Crystal method on each: a widened local emits as
  a raw `SpValue` handle, which has no `cartesian_product`. The block form,
  several operands, and non-Array operands are named — Crystal's own `product`
  answers Tuples.
- **`===`.** Rides the generic emitter exactly like `==`: Crystal's
  `Object#===` *is* `==`, probed cross-type (`true === 1` answers false in
  both) and through a user-defined `==` (Crystal delegates). Class-object
  receivers need nothing: a class constant emits through the constant remap
  first, so `Integer === 5` arrives at Crystal as `Int64 === 5` — `Module#===`,
  Ruby's instance test, in both languages, and user classes resolve directly.
  Two operand shapes are refused because Crystal cannot compile them: against
  a Range (its expansion compares the endpoints — a foreign-typed operand is
  a build error while Ruby answers false) and against a Regexp (takes a
  String).
- **`GC.start`.** At statement position, rewritten to `GC.collect` — the same
  "collect now" request, observable in neither language's output, and skipped
  when the program defines its own `GC`. A used value still falls into the
  existing named refusal (Ruby answers the `GC` module itself); the refusal
  and agree ledgers pin both positions.

The first full run of this rung **failed** the zero-regression gate on three
previously-PASSing programs, and both failures were the same mistake: a
blanket class-object refusal on `===` had shadowed the constant remap that
already made `Animal === d` and `Integer === 5` correct (class_case_eq,
issue_2889), and a needs-a-block refusal on `reverse_each` had shadowed the
blockless enumerator chains that already compile and agree
(nested_array_element_narrows). Both guards were narrowed to the probed-failure
shapes. The point generalizes: an allowlisted name runs *before* machinery that
may already handle some of its shapes, so a rung's gate has to be the corpus,
not a reading of the code.

### What the rung measured

On the 29 programs whose *only* obstacle was one of these names (sole-obstacle
lists from the WHYS logs), after the rung:

| name | PASS | DIFF | BUILDFAIL | REFUSED |
|---|---|---|---|---|
| GC.start | 5 | 0 | 3 | 0 |
| zero? | 1 | 0 | 4 | 0 |
| sort! | 1 | 0 | 1 | 0 |
| uniq! | 1 | 0 | 0 | 0 |
| each_char | 0 | 0 | 1 | 2 |
| replace | 0 | 0 | 1 | 2 |
| sort_by! | 0 | 0 | 1 | 1 |
| === | 0 | 0 | 1 | 0 |
| product | 0 | 0 | 1 | 0 |
| reverse_each | 0 | 0 | 0 | 3 |
| **total (29)** | **8** | **0** | **13** | **8** |

Rung #1's warning holds one-for-one: an allowance is not a PASS — but programs
whose obstacle lists were *longer* converted too, and there the rung's real
harvest is: the full corpus moved **612 → 636 PASS (+24)**, 107 → 108 DIFF,
499 → 516 BUILDFAIL, 6,256 → 6,214 REFUSED. The 24 newly-passing programs are
the GC-root family (8), the array mutators (`sort!`/`uniq!`/`sort_by!` used
via `dup`, via `to_h`, statement-position: 6), `===` on bools, arrays, hashes
and a poly-scalar arg (3), and `issue_2901` (the `each_char.map` chain),
`issue_3018`, `loop_return_frame_pop`, `array_product`, `uniq_block`,
`poly_map_receiver_rooted`. The DIFF count moved by one — the latent
MatchData-inspect divergence the GC rewrite let build
(`inspect_result_survives_gc`), now pinned in the difference ledger as
`matchdata_inspect_format`. One previously-BUILDFAIL program moved the good
way: `range_case_eq_type_mismatch` now names its failure (`=== against a Range
with a foreign-typed operand`) instead of failing inside `range.cr`. The gate:
**PASS — 612 baselined, 0 regressions** — with the corpus re-baselined to
636/108/516/6,214.

### What the unmasking surfaced

Thirteen sole-obstacle programs — all thirteen BUILDFAILs, and five more of
the 18 newly-materialized ones — fail to build on emits that predate this
rung: the earlier refusal was masking them, exactly as in rung #1. By family:

1. **The GC-stress programs' own emits.** Seven of the 18 are `GC.start`
   programs whose *other* lines carry older gaps: `String.new` given a non-
   pointer argument, a unary `+@` on a String emitting as `+()` with no
   operand, a heap-poly `<<`, indexing or `+` across an `Array | Nil` union,
   and one malformed `end`. One more, `issue_3223`, fails on `Array(SpValue)`
   `transpose` — Crystal's `element_type` probe walks the empty array's
   *element* (`Enumerable.element_type(SpValue)`), a stdlib dead end for boxed
   elements, not the `product` lines, which compile and answer correctly.
2. **Non-comparable sort keys.** `sort_by`/`sort` with `Bool` or `nil` keys:
   Crystal's stdlib implements `sort_by` as `sort! { |x, y| x[1] <=> y[1] }`,
   and `Bool` has no `<=>`. Ruby's singleton-key fast path has no Crystal
   counterpart; the pre-existing `sort_by` lines fail the same way as the new
   `sort_by!` ones.
3. **Tuple/boxed-chain and `Hash[]=` emits.** `Hash(SpValue, SpValue)[]= `
   taking a raw String (issue_2879), `with_index` on a Hash enumerator, a
   recursive block whose value types disagree, and boxed-value chains
   (`bundle_int_a`, `dup_untyped`, `ewi_map`, poly splice) — each a pre-existing
   emit that now reaches the compiler.
4. **The rung's own refusals** — the named shapes above: separator/block
   `lines`, block `each_char`, `uniq!`'s used value, `replace` across element
   types, the uncompilable Range `reverse_each` shapes and Tuple-element
   enumerator chains, foreign `===` operands against Range/Regexp, `zero?` on
   non-numerics, `product` across widened handles.

### What stayed refused, and why

Verified absent from Crystal 1.21 against `/usr/share/crystal/src` and a
build probe, so no remap exists: `to_sym`, `between?`, `collect`, `oct`,
`ord`, `equal?`, `eql?`, `respond_to?`, `frozen?`, `then`, `freeze`,
`same_object?`, `yield_self`, `String#ord`, `GC.start` as a value, `GC.stat`,
and `Hash#replace` (Array's exists; the Hash one kept its named refusal).
`printf` stays refused for a measured reason — Crystal's `%b` formats
booleans, Ruby's prints strings — and `pp`/`to_h` keep their net-negative
precedents from rung #1. Each remains a line-anchored refusal, not a silent
one.

## The DIFF re-inventory: the 108 corpus divergences re-clustered (2026-10-18)

P22s clustered 55 DIFFs; the corpus has since grown and two rungs re-partitioned
them. All 108 current DIFFs were captured again — CRuby and Crystal stdout/
stderr, exit codes, first differing line pair — and re-clustered by root cause
under the same taxonomy. The point was triage: which clusters are one seam away,
which are structural, which are inventory.

| family | n | representatives | what it is, and where it goes |
| --- | --- | --- | --- |
| `crash:oob` | 15 | `array_gap_is_nil`, `multi_assign_array_underfill`, `zip_block_nil_elem` | Ruby's `[]` answers `nil` out of bounds and `[]=` grows with nil padding; Crystal raises `IndexError` on typed containers. One structural lead: a nilable element boundary on `[]`/`[]=`/`zip` (the same shape P22s called "the array nil-extension cluster"). |
| `core-semantics` | 13 | `inject_symbol_op`, `send_setter_returns_method_value`, `count_uses_equality` | the P22s long tail: `reduce(:+)`, setter-call value, `==` vs `eql?`/`===` predicates, comparator blocks returning truthy non-bools, `integer.times` as expression. Documented; each needs its own value-model seam, none share one. |
| `inspect:tuple-as-pair` | 7 | `hash_to_a_entries`, `enum_with_object`, `each_with_index_reduce_seed` | the emitter lowers a Ruby two-element pair (`to_a` rows, `each_with_index` yields, `each_entry` values) to a Crystal `Tuple` once the value is typed; `inspect` prints braces — `{:a, 1}` where Ruby prints `[:a, 1]`. The lead is boxing pairs as arrays wherever they flow into containers; one boxed arm printing right beside one tuple arm shows the split. |
| `error-message-text` | 7 | `array_mul_negative_raises`, `string_clamp_ranges`, `issue_2978` | right error class, different sentence. Rescue-matched text only; documented. |
| `exception-render` | 6 | `exception_inspect_empty_message`, `exception_own_to_s`, `array_concat_raising_arg` | `message`/`inspect`/`to_s` rendering. **Closed by the rung below** (4 of 6; two stay for reasons given there). |
| `float-math` | 5 | `array_sum_kahan`, `float_pow_negative_fractional` | libm/rounding differences (Kahan summation order, `**` at fractional exponents, `Float::MIN..` edge sums). Not addressable in the emitter. |
| `string-faces` | 5 | `poly_recv_class_*`, `poly_index_range_forms`, `string_inspect_nonprint_unicode` | String-method results where the analyzer pins a union receiver, plus Crystal's `\u{…}` inspect escapes. The union-receiver ones are **closed by the rung below**; the Unicode escape stays. |
| `blockless-enumerator-value` | 4 | `enumerator_block_returns_self`, `safe_nav_blockless_enumerator` | blockless iterators answer a Crystal Iterator, not an `Enumerator` (`nil`/iterator in value position). The `__enum_*` shim lead. |
| `enumerator-values` | 4 | `enum_with_index_value`, `poly_enumerator_size` | `Enumerator#size`/`#each`/`#with_index` chaining. Same `__enum_*` lead. |
| `exception-control-flow` | 4 | `raise_reraise_in_def`, `basicobject_dup_rescued` | bare `raise` re-raise across `def` boundaries (`$!` vs Crystal's frame-local current), rescue of non-StandardError classes. P24's `$!` seam; deeper than rendering. |
| `class-display-name` | 3 | `class_in_collection`, `poly_is_a` | `p klass` and `#<Class:...>` inside containers bypass the Ruby-name shim (`Hash(String, Int32)` where Ruby prints `Hash`). The shim is a scalar `p`-position fast path; a general one is structural. |
| `crash:overflow` | 3 | `range_unbounded_bounds`, `float_round_truncate_ndigits` | Crystal `Int64` overflow/`Float::INFINITY.to_i` abort where Ruby grows or wraps to a Float. |
| `fs-engine` | 3 | `dir_glob_patterns`, `require_engine_branch` | glob order, `$"`, `RUBY_ENGINE` branches — engine identity. |
| `inspect:range` | 3 | `range_to_s_inspect`, `str_range_boxed_inspect` | `Range#to_s`/`#inspect` with nil bounds (open ranges). **Closed by the rung below** (all 3). |
| `puts-inspect-containers` | 3 | `puts_nested_inspect_container`, `array_fill_range` | `puts`/`inspect` not flattening or rendering nested containers Ruby-wise (shares the tuple-pair rendering). |
| `crash:hash-key` | 2 | `boxed_container_read_at`, `empty_hash_int_key_narrowing` | `Hash#[]` on a missing key raises in the boxed typed container where Ruby answers the default/`nil`. The boundary lead again. |
| `error-class-diverge` | 2 | `issue_2983`, `struct_index_dynamic` | different error class entirely (no `NameError`/`StopIteration` in Crystal). |
| `float-format` | 2 | `float_to_s_fixed_1e15`, `interp_single_buffer` | `Float#to_s` threshold/precision in interpolation. Documented (P22s row). |
| `inspect:iterator-name` | 2 | `enumerator_with_index_gc`, `map_untyped_block_result` | Iterator class names inside inspect (`Enumerable::Map`). `__enum_*` lead. |
| `printf-unsupported` | 2 | `format_binary`, `format_interp_binary` | `%b` renders booleans in Crystal's printf. Refuse-or-diverge call (rung #2 kept divergence). |
| `regexp` | 2 | `string_scan_literal`, `regexp_split_compat` | Onigmo-vs-Oniguruma behavior at split/scan edges. |
| `timeout` | 2 | `i1007`, `times_chain_boxed_receiver` | runaway loop: a Ruby-side stop condition Crystal never hits (e.g. `times` chain value). |
| singletons | 7 | `e3-default-message`→closed; `backtrace_format`, `hash_inspect`, `inspect_matchdata`, `issue_3221` (rand crash), `random_inspect`, `misc` | `e3-default-message` (namespaced `StandardError.new.message`) is **closed by the rung below**; the rest are one-off text/format leads. |

Three leads cover the closable slice: the nil-boundary container lead (17
crashes — `crash:oob` + `crash:hash-key`), the `__enum_*` Enumerator shim (10:
the enumerator value/size families plus the Iterator names), and the
exception/Range rendering seam (13: the render, range-inspect, and
pinned-receiver String faces, plus the namespaced default message), which this
commit ships. The pair-boxing 7 and the `class-display-name` 3 ride their own
slower leads.

## E10 rung #3: the Ruby rendering seam

The re-inventory's closable slice: the rendering differences that are one
prelude override deep, not a value-model change. Every rule below was read off
CRuby 4.0.6 probes (`/tmp` batteries diffed against the override output
byte-for-byte before landing).

- **`Exception#message` fallback.** Ruby's `message` answers `to_s`, whose
  default answers the raised message or the class name — so `MyErr.new.message`
  is `"MyErr"`, never `nil`. Crystal's `@message` defaults to `nil`. The prelude
  reopens `Exception` with `message` → `@message || self.class.to_s`; Crystal's
  own `to_s` reads `message`, so it inherits the fallback. A non-String user
  `to_s` override still cannot ride this seam (Crystal pins
  `message : String?`), which is why `exception_nonstring_message` stays a DIFF.
- **Ruby-style `Exception#inspect`.** Ruby prints `#<Class: message>` — with a
  space; empty message prints bare `#<Class>`; a multi-line message switches to
  the inspected form `#<Class:"m\n...">`. Crystal prints `#<Class:message>`
  always. The override reproduces all three Ruby shapes.
- **`NotImplementedError#message` prefix.** Crystal bakes `"Not Implemented: "`
  into `@message` at construction; Ruby's `message` is the bare raised message.
  The override strips the prefix it can recognize.
- **Open-`Range` rendering.** Crystal renders a Range's bounds with `inspect`
  even from `to_s` — `("a"..).to_s` answers `"a"..` where Ruby answers `a..` —
  and interpolation takes the `to_s` path. The reopened `to_s(io)` writes each
  present bound with `to_s` and omits an open side; the reopened `inspect(io)`
  keeps the inspect spelling and spells the both-nil form `nil..nil`. The boxed
  and interpolated paths were probed alongside (`range_boxed_open_inspect`).
- **`String#[]` with an index.** The emitter's String arm of `[]` leaked
  Crystal's `Char` for the Int-indexed form; it now routes through `sp_str_at`,
  which answers a one-character String (and keeps Range/String/Regex arms).
  Fixed the Char leak on widened receivers in `poly_index_range_forms`.
- **Poly-receiver `chars`.** A receiver the analyzer cannot pin (String unioned
  with a user class answering `chars`) now wraps in `sp_chars_str`, which maps
  only the `Array(Char)` arm back to Strings and hands every other arm's
  elements through untouched — keyed on each arm's array type, because a union
  `map` must unify one block's return type across arms (a blanket
  `map(&.to_s)` corrupted `poly_recv_class_value_array_face_meet`'s symbol
  arm). Block forms keep plain emission: refusing them would regress PASSes
  whose runtime receiver is never a String.

Measured **+12 PASS, −10 DIFF (net), −2 BUILDFAIL, +0 REFUSED** on the corpus
(636→648 PASS; the zero-regression gate ran clean). Twelve DIFF→PASS:
`array_concat_raising_arg`,
`exception_inspect_empty_message`, `exception_namespaced_default_message`,
`exception_own_to_s`, `next_through_rescue_ensure`, `poly_index_range_forms`,
`poly_recv_class_method_string_face`, `poly_recv_class_value_array_face_meet`,
`range_boxed_open_inspect`, `range_to_s_inspect`,
`rescue_widens_nil_local_to_exception`, `str_range_boxed_inspect` — DIFF→PASS.

Five targets stayed DIFF honestly, each for a reason the gate confirms:
`exception_nonstring_message` (non-String `to_s` override cannot pass Crystal's
`String?`-typed `message`), `raise_reraise_in_def` (cause/`$!` re-raise
plumbing, not rendering), `error_protocol_edges` (class *display* name
`DivisionByZeroError` vs `ZeroDivisionError` — the name shim, a different
family), `basicobject_dup_rescued` (rescue of a non-`StandardError`), and
`range_unbounded_bounds` (the `(..)` bound computation overflows before it
renders).

Two BUILDFAILs unmasked to DIFF: the rung's emits were their last build
obstacle. `array_negative_index_too_small` now runs and differs only on
Crystal's IndexError sentence ("Index out of bounds" for MRI's "index -999
too small for array; minimum: -3") and `string_multiply_overflow` on
Crystal's ArgumentError capitalization ("Negative argument" for Ruby's
"negative argument") — both join the `error-message-text` inventory; a
Ruby-message guard for built-in raises is call-site work for the
container-boundary rung.

## E8: the BUILDFAIL long tail — screening and first arms (2026-10-18)

The plan's E8 experiment, run over the 514 BUILDFAILs of the rung-#3
baseline: every program's Crystal build log captured, first `Error:` line
and quoted source line extracted, clusters formed by normalized message.
The shape of the tail: **68 clusters of ≥2 programs cover 215, and 299 are
singletons** — one-off faces behind faces. The decision rule (rejection
discipline): fix genuine missing translations, refuse what has no
translation, and never let an emit that cannot build pass as "handled".

### The arms, landed

1. **Unary `+x` is the receiver — unless the program defines `+@`.**
   Crystal defines *no* unary plus at all — `+("x")` parses as a `+` call
   with zero arguments, so every `+str` in a program died with "wrong
   number of arguments for 'String#+' (given 0, expected 1)". Ruby's `+@`
   is Object identity (`String#+@` returns self, frozen or not), so `+x`
   now emits as plain `x` — which also keeps the value's own type instead
   of a numeric answer. A program that *defines* `+@` cannot keep the
   name (Crystal's lexer rejects both the def and the bare symbol), so
   the def is emitted under `sp_pos`, `:+@`/`:-@` symbols fall to their
   quoted spelling, `sp_send` dispatch routes to the renamed def, and a
   `+x` read appends `.sp_pos` when the receiver's class — or, for a
   widened receiver, the program — owns one. Program-defined `-@` takes
   the same rename onto Crystal's `-`, which already exists as binary
   minus. Seventeen programs carried a unary-plus build error first.
2. **MatchData reads consume their nil.** `m = s.match(re)` types as
   `MatchData | Nil` in Crystal, so *every* method on `m` fails to build,
   while Ruby errors only when the match actually failed. `m[...]` now
   emits `m.not_nil![...]` — the model already believes the match, and
   Ruby's failure would raise here too (a `NilAssertionError` where Ruby
   answers `NoMethodError`). On a *nil-tolerant* consumption site an Int
   or group-name index further takes the `[]?` form, which is *exactly*
   Ruby's `[]`: a matched group answers the String, a group that did not
   participate answers nil, out of range answers nil — where Crystal's
   `[]` raises `IndexError` for the non-participating group. A
   nil-intolerant read (a chain hanging off it, e.g. `m[1].to_i`) keeps
   `[]`, because `[]` is typed `String` and `[]?` would poison the chain
   with `String?`; the raise there is the honest crash of a program Ruby
   would nil-crash on elsewhere. Range indices keep the plain form
   (Crystal defines no `[]?` for them, and Ruby's
   negative-index-captures-only rule is its own seam). Twelve programs
   carried the index shape; matches arriving through containers stay out
   of reach (the model pins container elements as unknown, not
   MatchData), and the same wrapper for the non-index faces (`m.begin`,
   `m.size`) is logged as follow-up.
3. **Two prelude reopens for the Ruby rendering seam.** A MatchData
   prints as `Regex::MatchData("aa")` where Ruby prints
   `#<MatchData "aa" 1:"g" x:"named">`; Crystal's own inspect already
   walks the group tags with `self[i]?` (so an unmatched group is `nil`),
   and the override reproduces Ruby's delimiters and its name-or-index
   tags via `name_table.fetch(i, i)`. And Crystal's `Symbol#inspect`
   *quotes* names that Ruby prints bare — `:"+@"` where Ruby prints
   `:+@`, `:"foo?"` where Ruby prints `:foo?` — so the reopen implements
   Ruby's bare-vs-quoted rule: the operator table, an optional trailing
   `?`/`!`/`=`, variable sigils, constants, everything else quoted through
   String#inspect. Both are the rung-#3 prelude-reopen shape, pinned by
   `symbol_and_match_inspect` and `symbol_inspect_bare_and_quoted`.
4. **Pinned `@ivar` containers box on store.** The P21 widened-container
   boxing fired only for locals pinned from empty literals; an ivar
   initialized to `[]`/`{}` in `initialize` and stored into from methods
   (`@records << r`) is the same carrier, and the pin table already knew
   those names via the write-scan fallback. The store arm now accepts the
   ivar receiver, so heterogeneous ivar accumulators build and print
   unboxed (pinned by `ivar_boxed_push`).

### What the arms unmasked

Twenty-one programs netted PASS (twenty from BUILDFAIL, plus
`inspect_result_survives_gc` promoted from DIFF); three more netted DIFF.
The attribution:

- **Unary plus.** The identity emit cleared `block_alias_rebind_then_write`
  and `builtin_singleton_valued_break`; the `+@`/`-@` rename cleared
  `unary_operator_methods`.
- **MatchData reads.** The nil-consuming index cleared
  `regexp_brace_zero_lower`, `regexp_lookbehind_characters` and
  `regexp_repeated_group_capture`.
- **Prelude reopens.** `Regex::MatchData#inspect` took `regex_atomic_group`
  and `regex_gpos_subexp` from DIFF to PASS; `Symbol#inspect` cleared
  `symbol_inspect_quoting`.
- **Store-boxing, ivar receiver.** Seven reached PASS
  (`hash_param_each_kv_weak_default`, `implicit_alloc_site_escape_param`,
  `implicit_alloc_site_escape_scoped_locals`,
  `implicit_alloc_site_ivar_helper_return_specialization`,
  `inlined_yield_block_param_type`, `inlined_yield_self_locals`,
  `method_named_like_runtime_helper`), and one (`poly_user_each_index`)
  reached DIFF.
- **Store-boxing, builtin accumulator.** Four reached PASS
  (`each_with_object_empty_seed`, `each_with_object_hash_seed`,
  `enum_chain_with_index_object`, `issue_3164`).

The three BUILDFAIL → DIFF are *classified* residuals, not regressions:
`matchdata_index_bounds` builds but differs on Ruby's negative-index rule
(negative indices reach capture groups only, so the one landing on the
whole match answers nil where Crystal wraps); `poly_user_each_index` builds
but renders the `with_index` pair as a Tuple (`{1, 0}`) where Ruby prints
an Array (`[1, 0]`); `ivar_hash_literal_shared_string_values` boxes its
store and then crashes on `String#<<` of the boxed value — an E1 shape,
not store-boxing. Everything else the pass unmasked hit a *deeper* first
error — recorded per shape below.

### The triage, by cluster (≥2 programs)

| shape | n | disposition |
| --- | --- | --- |
| `String#+` given 0 arguments (unary plus) | 17 | **landed** |
| `[]` on `MatchData \| Nil` | 12 | **landed** (containers + other faces logged) |
| store into `Array/Hash(SpValue)` given a raw scalar | ~35 | **partly landed** (ivar + `each_with_object`/`reduce` accumulator); conditional literal, container element and `Hash.new` block still open, below |
| `each_cons`/`each_slice` block `do \|a, b\|` | 7 | fix candidate — Crystal yields one row; needs a destructure wrapper (`a, b = row`) |
| `@ivar` in `def self.` (metaclass) | 6 | structural class storage — ladder names it; refuse-candidate meanwhile |
| `Hash.new { \|h, k\| … }` K/V uninferrable | 6 | joins store-boxing: the block's `h[k] = …` store is the failing receiver |
| `Array(Int64)#<<` given `Array(Int64)` (nested push) | 6 | element-type widening — structural (R2 lineage) |
| top-level `@ivar` | 4 | structural (`main`'s object) — same ladder row |
| `f.read(n)` → `File#read(Slice)` | 4 | probe candidate — Crystal's byte-read shape needs measuring (`gets(n)` is line-limit, not the same) |
| `Pointer#copy_from` GC-stress internals | 4 | deep tail (programs poking pointers) |
| `ENV.delete` with a block | 2 | refuse-candidate (Crystal marks it block-forbidden) |
| malformed emits: `end` + `["x"]?` chain after a brace block, `class _Foo__Mutex`, truncated `end` | ~5 | emitter bugs (chain parens around `do…end` receivers, renamed-class identifier); logged |
| `e.message.sub`-style chains (`message` is `String?`) | 3 | post-rung-#3 the fallback makes `.not_nil!` safe; small win, logged |
| regexp-engine faces (`peek`, `=~` edges, engine semantics) and the remaining singletons | ~299 | deep tail; several are `#<MatchData>` inspect and engine text |

### The store-boxing seam (~35, the biggest single lead) — partly landed

A widened container (`Array(SpValue)`, `Hash(SpValue, SpValue)`) boxes on
store only when the receiver is a *local pinned from an empty literal* —
the P21 shape. The E8 screening named four other receiver forms; two are
now handled:

- **An `@ivar` initialized to `[]`/`{}` and stored into from methods**
  (`@records << r`, `@key_counts[k] += 1`). The pin table already knew
  those names through the write-scan fallback (`cr_ivar_empty_pin`), so the
  store and block-yield arms now accept an ivar receiver exactly as they
  accept a local (`cr_receiver_is_pinned`, the push gate). This cleared
  seven store-family BUILDFAILs on its own.
- **The accumulator of `each_with_object` / seeded `reduce`/`inject`.**
  These have no user callee body for `cr_scan_pin_flow` to reach, so the
  pre-pass now pins the block's accumulator parameter directly from the
  seed argument. The catcher: the analyzer rewrites a builtin Enumerable
  call into a synthesized `__enum_<name>__<id>(recv, args)` helper that
  moves the receiver to argument 0, so the seed is argument *1* there, and
  the accumulator is the block's LAST parameter for `each_with_object`
  (element first) but its FIRST for `reduce` (memo first). Four more
  programs reached PASS.

The *conditional* empty literal (`r = flag && []`, where the value node is
an `&&`/`||`/`if`, not the literal itself) landed in round 3 (below). The
container *element* (`a[0] << 1`, an index read rather than a name) is still
open. The `Hash.new { |h, k| h[k] = … }` default block is the same missing
receiver arm: its `h` parameter is never pinned, which is also why those six
`Hash.new`s cannot infer K — the wedge never gets its type arguments because the
store beside it fails. `ivar_hash_literal_shared_string_values` (unmasked above)
now boxes its store; its remaining failure is the `String#<<` on the boxed
value, an E1 shape rather than a store-boxing one.

Rounds 3 and 4 (below) closed the third and fourth screened forms — a value
carried by a *conditional* or a *constant/getter/alias* rather than bound
directly from a literal — and reorganized the whole seam so the receiver question
is asked once. What is left of that ~35 is now mostly the element receiver, the
`Hash.new` default block, and a local re-bound from a concrete container to an
empty one.

### The round-2 parse-error arms (2026-10-19)

The plan's last E8 item — the two residual parse errors — closed with three
changes, measured at **+2 PASS, +0 DIFF, −2 BUILDFAIL**, gate PASS (669
baselined), zero regressions:

1. **A block-call ARGUMENT is parenthesized.** Crystal binds a `do … end`
   block to the *outermost* call still open, so `p(h.delete("z") do … end,
   …)` attached the block to `p` and then rejected the comma ("expecting
   token ')', not ','" — and, where no comma followed, silently bound the
   block to the wrong call). The emitter already wrapped a block-bearing call
   in operand/collection-element position (`cr_emit_operand`); `cr_emit_arg1`
   went through `cr_emit_expr` instead, so a call argument now takes the same
   wrap. This cleared `test_hash_delete_block_value`. The deliberate
   exclusion stands: a block call used as the *receiver* of an index
   (`arr.map do … end[0]`) is left alone, because parenthesizing it is the one
   shape that would newly BUILD a program whose answer then diverges.
2. **`recv[k] ||= v` on a user class defining `[]`/`[]=`.** Three gaps, all
   unmasked once the shape reached emission:
   - *Assignment operand needs its own parens.* Crystal parses `a || b = v`
     as `(a || b) = v` and rejects it, so the desugared
     `recv[k] || (recv[k] = v)` is emitted with the assignment wrapped
     (`cr_is_assign_expr`).
   - *A boxed left operand needs boxed truthiness.* The user's `[]` hands back
     a boxed `SpValue`, and a boxed nil is truthy in Crystal, so the
     language's own `||`/`&&` would answer the box and never assign or fall
     through. The new runtime `sp_or`/`sp_and` helpers ask the box (the same
     `truthy?` an `if x` uses), selected by `cr_or_needs_truthy`; a naked
     pinned container (always truthy, not an `SpValue`) and an index read that
     the lowering already makes nilable are excluded.
   - *A widened hash miss is Ruby's nil.* A `Hash(SpValue, SpValue)` read in a
     nil-intolerant position was Crystal's raising `[]`; it now coalesces the
     miss to the boxed nil (`(h[k]? || SpValue.new(nil))`), leaving the result
     `SpValue` so no downstream type widens.
   This cleared `test_index_or_write_user_recv`.
3. **Ledger pins.** `block_call_as_argument`, `or_write_user_receiver` and
   `widened_hash_miss_is_nil` pin the three shapes as byte-identical to CRuby.

### The store-boxing seam closes the conditional literal (2026-10-19)

The store-boxing round 3 finished the **conditional empty literal**
(`r = flag && []`, where the local's value node is an `&&`/`||`, not the
literal). Three changes were needed, measured at **+3 PASS, +1 DIFF,
−4 BUILDFAIL**, gate PASS (674 baselined), zero regressions:

1. **The binding is pinned to the boxed container.** `cr_cond_empty_literal_kind`
   looks through `&&`/`||` (and a wrapping parenthesis) for a bare empty-literal
   arm whose sibling operand is not itself a container value, and the local/ivar
   write pins register the name exactly as a bare `[]`/`{}` would. Its later
   pushes and index writes then box. The sibling test matters: a conditional
   over two real containers (`a || b` with both arrays) keeps its own union and
   is left alone.
2. **A statically-known left arm folds.** Crystal does not narrow a literal
   left in `&&`/`||` — `true && []` types as `Bool | Array(SpValue)`,
   `nil && []` as `Nil | Array(SpValue)` — so an unfolded conditional literal
   could not be pushed onto or indexed even once its literal arm was boxed.
   `cr_lit_truthiness` folds a pure scalar literal left (`true && x` is x,
   `nil || x` is x). Only side-effect-free scalar literals fold: `0`, `0.5`,
   `""` and `"s"` are all truthy in Ruby, unlike C, and an array/hash literal
   is excluded because its elements can carry side effects the fold would drop.
   `nil || x` already narrows in Crystal; the fold is what `true &&`/`false ||`
   need.
3. **A value-position `each` on the naked container answers the receiver.** The
   self-return wrap (`recv.tap { |r| r.m { blk } }`) skipped every poly receiver
   (`cr_is_poly`). A pinned container or a bare/conditional empty literal spells
   a *naked* `Array(SpValue)`, though — `(true && []).each { |x| x }` — on which
   `tap` is available and answers the container exactly as Ruby's `each` does,
   so those receivers are now let through.

Two more value-position shapes landed beside it:

- **A bare `Hash.new` / `Array.new` in value position** (a conditional arm, an
  argument, a return) has no store for the decl wedge to read the element type
  from, so it emits the boxed empty container — the same spelling a bare `{}` /
  `[]` emits. This cleared `test_conditional_empty_hash_or_array`; it also built
  `test_root_constant_shadowed_by_module`, whose remaining divergence is the
  pre-existing `::Integer` rendering (a BUILDFAIL → DIFF).
- **A scalar parameter some call site hands nil** (`LocalVar.nullable_int`) now
  annotates as Crystal's `Int64?`; a plain `Int64` was a hard call-site build
  error. This cleared `test_poly_dispatch_value_type_to_s`.

The +3 PASS are `test_and_or_empty_literal`, `test_conditional_empty_hash_or_array`
and `test_poly_dispatch_value_type_to_s`, all now byte-identical to CRuby; the
one DIFF is `test_root_constant_shadowed_by_module`. New ledger pins:
`cond_empty_literal`, `empty_new_value_position`, `nullable_int_param`.

### One receiver-pin question, and the pin follows the value (2026-10-19)

The store-boxing seam asked "is this receiver a pinned boxed container?" as an
if-chain over the receiver's *node kind* — a registered local, then a registered
ivar — repeated at five sites (the dispatch seam's `container_holder`, the push
gate, the index read's key, the index store's value and key, and `||`/`&&`
truthiness). A receiver FORM could therefore be honored at one site and ignored
at another. It is now one question, `cr_recv_pin_kind`, which answers *which*
carrier the emitted expression is (1 = `Array(SpValue)`, 2 =
`Hash(SpValue, SpValue)`, 0 = neither), and every gate routes through it. The
forms it answers for:

- a registered pinned **local** or **ivar** (as before),
- **a read of a constant whose own initializer is a bare empty container** —
  `LOG = []` emits `LOG = Array(SpValue).new`, so a read of `LOG` *is* the boxed
  carrier and `LOG << x` boxes what it appends. The initializer is asked through
  the same predicate, so a constant holding a real container (`W = [1]`, whose
  analyzer type is concrete) stays native, and `pin_depth` bounds the scan
  against a program that spells `A = B` beside `B = A`;
- **a bare `Array.new` / `Hash.new`** with no arguments and no block — exactly
  the shape the value-position fallback emits boxed, so the receiver and the
  fallback cannot disagree;
- **a call whose every return path answers a container** (`def items; []; end`,
  `def mix; @mix; end`): `cr_scan_returns_container` runs to a fixpoint beside
  `cr_scan_returns_boxed` and registers `scope@name#kind`, refusing to register a
  method whose paths disagree on the kind. A class-level getter (`def self
  defaults; {}; end`) needed one more arm: its receiver is a class *value*, which
  is not an object type, so `cr_callee_scope` never claims it and
  `h = A.defaults` bound a `Hash(SpValue, SpValue)` no store gate knew about —
  `cr_callee_scope_of_node` also tries the class's `is_cmethod` scope of that
  name. The corpus's five flips did not contain this spelling; the ledger pin
  `getter_answers_boxed_container` failed to build on its first run, which is
  what the ledger is for.
- **an attr getter**: the emitter writes `def arr; @arr; end` from the
  analyzer's `readers[]`, so the call answers what the ivar holds — asked of the
  class that *owns* the ivar, because the pin key spells the owner's class while
  the consult runs in the caller's.

The pin also follows the value wherever a *name* is created: a first-binding
local or ivar whose initializer already emits the boxed carrier — an alias of a
pinned name, a constant read, a getter call — registers the pin just as an empty
literal did, and `cr_ivar_empty_pin` (the class-level scan the declaration
emitter asks) now asks the same extended question, so a declaration annotation
and its writer cannot pick different spellings.

Measured: **+5 PASS / −5 BUILDFAIL** on the full corpus (674 → 679), gate PASS,
zero regressions across all 7,474 programs — a 799-program probe over every
baselined PASS and DIFF plus the 24 build errors this seam targets moved exactly
those five and nothing else. The flips:

| program | the receiver form that now boxes |
| --- | --- |
| `test_module_const_array_widen` | `LOG = []` in a module, `LOG << x` |
| `test_issue_3139` | `arr << "a"` where `arr` is an `attr_reader` |
| `test_hash_write_through_getter_alias` | `x = c.cache` then `x[k] = v` (the getter answers a pinned ivar) |
| `test_def_tail_empty_literal` | `a = A.new.items` then `a << 5` (`def items; []; end`, the return-path scan) |
| `test_hash_empty_literal_alias_mixed_keys` | `y = x` over a boxed hash |

New ledger pins: `module_const_boxed_push`, `module_const_boxed_tally`,
`attr_reader_boxed_push`, `getter_answers_boxed_container`,
`boxed_container_alias_binding`.

What did *not* move: a local **re-bound** from a concrete container to an empty
literal (`words = t.split` … later `words = []` … `words << w`) still fails to
build. Crystal types such a variable as the union of both bindings, and no store
spelling satisfies both, so this needs an SSA-style rename of the second binding,
not a pin; it is recorded rather than papered over.

### Blockless `each_cons` / `each_slice`: one window Array, run eagerly (2026-10-19)

Fourteen corpus programs reach the Crystal emitter with a window call written
WITHOUT a block — `w.each_cons(2).map { … }`, `a.each_slice(3).to_a` — and all
fourteen were a BUILDFAIL or a divergence. Two independent gaps sat on that one
call:

- **Arity.** Ruby's blockless window is an Enumerable whose every step is ONE
  Array, the window or the slice, so `w.each_cons(2).map { |a, b| a + b }`
  destructures that Array into `a` and `b`. Crystal's own `each_cons` hands the
  block that same single Array, and `ty_block_yield` — which reads yield arity off
  the receiver's *type*, and the Enumerable kind a blockless call answers carries
  no yield row — left the block its two parameters, so Crystal answered
  `wrong number of block parameters (given 2, expected 1)`. `cr_emit_block`'s
  existing splat desugar (one parameter plus a multi-assign) is now forced
  whenever the block's receiver chain bottoms out in a blockless window
  (`cr_chain_over_window`, looking through links that do not change what one step
  hands over: `lazy` and the pairings). Excluded are the consumers whose block is
  handed more than one step — the pairing iterators (the index or the memo), the
  fold (accumulator and element), the two-argument chunkers, and the comparators,
  since Crystal's `sort`/`min`/`max` block takes a key where Ruby's takes a pair.
- **Eagerness.** Ruby builds its Enumerator as it goes; Crystal spells the same
  call as a lazy `Iterator::SliceIterator` / `Iterator::EachCons`, so
  `p (1..6).each_slice(2).map { |s| s.sum }` printed `[3, 7, 11]` in Ruby and
  `Iterator::Map(...)` here.

Which side to materialize is decided by what the source costs. A window over a
collection the program already holds — an Array or Hash literal, or anything the
analyzer reads as an array — is materialized at the **source** (`.to_a`), decided
inside `cr_emit_recv` so every consumer of that receiver sees one eager value.
Anything else is materialized at the **consumer**: `.to_a` after a `map`-like call
whose receiver is a window chain Crystal left lazy. The reason not to always
materialize the source is `(1..).each_slice(2).first(3)`, which answers
`[[1, 2], [3, 4], [5, 6]]` in Ruby and would never finish if the pass materialized
the endless Range to hang a `.first` off it; laziness that only bites at a truly
eager consumer is Ruby-faithful, laziness that hangs is not. Crystal's blockless
pairing is an Iterator form on *any* source, so `with_index` /
`each_with_index` over a window always counts as lazy and gets the consumer-side
`.to_a`.

Two consequences came out of measurement, not design:

- The consumer list is exactly `map`/`select`/`reject`/`flat_map`/`take_while`/
  `chunk_while`/`slice_when`, each verified against Crystal 1.21 to exist on BOTH
  shapes a window chain can now carry — the materialized Array and the lazy
  Iterator. Crystal has no `Array#collect`/`#filter`/`#filter_map`/`#drop_while`,
  and it has **no `Array#take` or `Array#drop` at all**: those are `Iterator`
  methods there. A `drop`/`take` tail that used to compile against a lazy receiver
  therefore lands on an Array once its source is materialized — that is exactly
  where `test_bundle_misc_c_23` now stops, on the `drop` of its fused
  `each_cons(2).with_index(1).map { }.drop(a - 1).take(…).max[1]`; spelling that
  tail through `each` is its own arm, so the program stays a BUILDFAIL with the
  tail named.
- `w.each_cons(n).with_index(off)` is rewritten to the source's own pairing
  Enumerable: `each_with_index(off)` when the window is materialized (Crystal's
  `Iterator#each_with_index` insists on a block, so over a lazy source the pairing
  stays `with_index(off)`). Either way Ruby's `[window, index]` pairs land on the
  `{window, index}` Tuples whose terminal the pass already converts to Arrays.

Measured: **PASS 679 → 686, BUILDFAIL 480 → 473, DIFF unchanged at 101** (the
headline totals are in Results below). Emission changed in exactly 14 of the 7,474
programs — all of them in this family, verified by diffing the emitted Crystal of
the whole corpus before and after — and within those 14 the corpus statuses moved
as follows, with nothing else touched:

| program | the shape that now runs |
| --- | --- |
| `test_each_cons_map_types` | `each_cons(2).map { |a, b| a + b }`, `… { |a, b, c| }` (the splat desugar) |
| `test_issue_2915` | `codes.each_cons(2).map { |a, b| a + b }` over a local, and a Float window |
| `test_each_slice_map` | `a.each_slice(2).map { |x, y| y - x }` and the nested `map { |(lo, hi)| … }` |
| `test_map_each_cons_typed` | `each_cons(2).with_index.map { |pair, i| … }` (pairing + pair Arrays) |
| `test_each_slice_cons_to_a` | the `.to_a` terminals of both windows, incl. a variable receiver |
| `test_range_each_slice_cons` | a Range source: left lazy, materialized at the consumer |
| `test_map_untyped_block_result` | DIFF → PASS: `arr.each_cons(2).map { |pair| @sink }` |
| `test_next_value_each_slice` | BUILDFAIL → DIFF: `each_slice(2).map { |a, b| next 0 if … }` |

What still does not move in this family, and why:

- A short last slice: `[1, 2, 3, 4, 5].each_slice(2).map { |a, b| a }` binds `b`
  to nil in Ruby, and Crystal's multi-assign over the 1-element slice raises
  `IndexError`. Binding the parameters through `w[i]?` would answer Ruby's value
  here, but it types every destructured parameter nilable, which breaks the
  majority spelling `map { |a, b| a + b }` — nilable arithmetic. The direct-block
  form, `each_slice(2) { |a, b| … }`, has had the same crash all along, so the
  multi-assign stays consistent with it and the gap is pinned
  (`window_short_last_slice`) rather than traded for a regression.
- A window over a Hash: Ruby's elements are pair Arrays, Crystal's are pair
  Tuples, and converting them needs a deep pair-to-array helper (a `map(&.to_a)`
  on the slices converts the slice, not the pairs inside it). Pinned as
  `window_hash_pair_elements`.
- A stored window Enumerator that is driven by its state methods — `peek`,
  `next`, `size`, or a `each.each_with_index` chain — needs Enumerable
  emulation, not a materialization; `test_each_slice_cons_enumerator` and
  `test_enumerator_blockless_regroup` stay BUILDFAIL with those errors.

New ledger pins: `window_each_cons_arity`, `window_each_slice_lazy_source`,
`window_each_slice_endless_first`, `window_with_index_pairing`,
`window_hash_pair_elements`, `window_short_last_slice`.

### Honest refusals this pass would paper over — held

Per the rejection discipline, four shapes are *named refusals*, not
emits: metaclass ivars and top-level ivars (no class-level storage shim
yet), `ENV.delete` with a block (Crystal forbids it outright), and the
pointer-poking GC-stress internals. They currently BUILDFAIL on a Crystal
error; converting them to line-anchored refusals is ledger work for the
hygiene step rather than a translation.

## The pure-spelling batch after the BUILDFAIL survey (2026-10-20)

The survey was re-run on the latest 521-program BUILDFAIL baseline
(`scripts/crystal_buildfail_survey.sh` over a fresh corpus run). The top of the
tail was unchanged in shape: `String#<<` 16, `Hash#each_pair` 8, metaclass
ivars 6, a nested `Array#<<` 6, `Pointer#copy_from` 5, `SpValue#[]` 4,
`Int64#[]` 4, the `%`-format parse gap 4, `String#+` 4, `File#read` 4,
top-level ivars 4, and `Hash.new` blocks 4. Most of those are structural (mutable
String, class storage, container element widening, boxed dispatch), so the
pass took only the clusters that were a **pure Crystal spelling or arity gap**:

- `Hash#each_pair` with a plain `|k, v|` block -> `Hash#each` (Crystal yields the
  same pair; a one-param or blockless call stays outside the gate);
- `Hash#store` -> `[]=`, including the `SpValue` boxing a pinned
  `Hash(SpValue, SpValue)` needs; `Hash#update` without a block -> `merge!`;
- `Kernel#warn` -> the prelude's `sp_warn`, which reproduces Ruby's recursive
  Array flattening and its nil/empty-array rendering;
- `Integer#truncate` -> the receiver; `String.new(str)` -> `str.dup`;
- no-argument `Array#zip` -> a one-element-array map; `Array#take(n)` ->
  `first(n)`;
- `IO#read(n)` / `read` / `write(String)` / zero-argument `print` -> the prelude
  helpers (Ruby's nil-at-EOF, byte-count return, and print-nothing shapes), and
  `IO::SEEK_*` -> `IO::Seek::*`;
- `String#start_with?` / `#end_with?` with several candidates -> an any-match
  helper (`start_with?()` is false);
- the String index read's Int arm now uses `s[i, 1]?`, so an out-of-bounds read
  answers nil as the helper's contract always said.

Sixteen programs moved **BUILDFAIL -> PASS** (each now byte-identical to
CRuby): `test_array_sum_user_block`, `test_array_zip_no_args`,
`test_file_read_count`, `test_file_seek_tell_rewind`, `test_hash_each_next`,
`test_int_ceil_floor_round`, `test_io_puts_compound_arg`, `test_issue_3254`,
`test_split_nil_sideeffect`, `test_warn_kernel`, `test_warn_render`,
`test_call_operand_lifetime`, `test_file_read_to_eof`,
`test_file_read_negative_length`, `test_io_pipe`, and
`test_poly_string_at_path_slot`. The last five came from the same helpers: the
read/EOF/negative-length shapes, `IO#write`/`print`, and the
`IO::FileDescriptor` -> `IO` class-name rendering (the String-index fix covered
the polymorphic path-slot read). One program moved **REFUSED -> BUILDFAIL**
(`test_hash_merge_bang`): `update` now emits, but its `merge!` block still has
Ruby's three-parameter shape, so it is a visible build error rather than a
refusal. Full PASS recheck: all 711 baseline PASS programs still pass; at the
end of the pure-spelling batch (before the honesty pass below) the baseline was
`PASS 727, DIFF 102, BUILDFAIL 506, HANG 4, EXITDIFF 2, REFUSED 6598`. The
emission manifest recorded 1,341 emitted / 6,598 refused, and the difference
ledger passed with twelve new AGREE pins (`agree=94 refuse=20 diverge=5`).

A re-survey of the remaining 506 BUILDFAILs now starts with `String#<<` 19,
`SpValue#<<` 7, metaclass ivars 6, nested `Array#<<` 6, `Pointer#copy_from` 5,
`SpValue#[]` 4, `Int64#[]` 4, the `%`-format parse gap 4, `Hash` merge-type
mismatches 4, and `String#+` 4.

What stays: `String#<<` and the other in-place String mutators remain the
largest single family (19 buildfails after the fix batch, 75 sole refusals) and
need a mutable String representation or an alias-aware rewrite, not a name
remap. Metaclass and top-level ivars need class-level storage; nested pushes and
`SpValue#[]` need container/widening work. The `Pointer#copy_from` cluster is
actually Crystal's `Array#concat` slice copy rejecting a widened element type,
so it belongs to container widening rather than to the GC-stress/pointer
hygiene pass.

## The honesty-refusal pass (2026-10-20)

The survey's remaining tail still had shapes that are *out of the subset by
design*, not translation gaps: they compiled far enough to reach Crystal and
then failed there with a message about the wrong thing. The pass converted them
to line-anchored refusals at the Ruby source line:

- instance variables in a class method (`def self.x; @x; end`) and at top level
  (`@x = 1`) -> named refusals, since Crystal has no metaclass instance storage
  and main is not an object;
- a top-level `return` -> named refusal (Crystal's main is not a method);
- `ENV.delete` with a block -> named refusal (Crystal's `ENV.delete` takes no
  block);
- `Thread.new` / `Fiber.new` and `Fiber[:key]` storage -> named refusals, the
  documented Thread/Fiber boundary;
- the constants `Encoding` and `Module`, including `is_a?(Module)` -> named
  refusals (Crystal has neither the constant nor a Module type);
- a user-defined `is_a?` / `kind_of?` / `instance_of?` -> named refusal
  (Crystal's type-query predicates are pseudo-methods that cannot be redefined).

The pass moved **27 BUILDFAILs, 3 HANGs, and 1 DIFF to REFUSED** (31 programs):
the two Fiber hangs and the Thread/Fiber build failures, `test_issue_2978`'s
`Thread.new` DIFF, the metaclass/top-level ivar cluster, the two Encoding
programs, three Module programs, the `ENV.delete` block, the top-level return,
and the one user-defined-`is_a?` build failure. `test_issue_2978` also left the
DIFF inventory, which now has 101 rows at that point. The committed baseline is:

```
PASS 727   DIFF 101   BUILDFAIL 479   HANG 1   EXITDIFF 2   REFUSED 6629
emission manifest: 1,310 emitted / 6,629 refused
```

The one remaining HANG at that point is `test_times_chain_boxed_receiver`; the two
`EXITDIFF`s are the `at_exit` and stack-overflow cases from the harness pass.
The re-survey of the remaining 479 BUILDFAILs starts with `String#<<` 19,
`SpValue#<<` 7, nested `Array#<<` 6, `Pointer#copy_from` 5, `SpValue#[]` 4,
`Int64#[]` 4, the `%`-format parse gap 4, `Hash` merge-type mismatches 4, and
`String#+` 4.

## The cheap-tail batch (2026-10-20)

The next rung took the remaining name/arity gaps in the survey. Three programs
became PASS and two became visible DIFFs; the rest were shapes whose semantics
Crystal cannot reproduce, so they became named refusals:

- `Hash#merge!` / `update` with an empty Hash argument -> `sp_merge_empty`, which
  keeps the receiver's concrete K/V (this closed `test_hash_merge_bang`);
- `Range#last(n)` on a literal range with both bounds -> `to_a.last(n)`; an
  endless, beginless, Float, or value-held range is refused (the endless case
  used to hang/raise from Crystal, not Ruby);
- blockless `Int#upto(Float)` / `downto(Float)` -> an integer endpoint
  (`floor`/`ceil`), because Crystal's iterator compares `current == to` and a
  Float endpoint never matches (this closed the `times_chain` HANG);
- `File.delete`/`unlink` with several paths -> `sp_file_delete_many`;
- `Array#assoc`/`rassoc`, `Range#overlap?`, `Hash#sort`, multi-argument
  `Array#concat`, and `Array#fetch` with a Bool index -> named refusals.

Measured: **3 BUILDFAIL -> PASS, 2 BUILDFAIL -> DIFF, 10 BUILDFAIL -> REFUSED**
(`test_hash_merge_bang`, `test_range_negative_count_arg`, and
`test_string_range_accessors` are the PASSes; `test_dir_handle_objects` and
`test_times_chain_boxed_receiver` are the DIFFs). Full PASS recheck: all 730
baseline PASS programs still pass. The three extra refusals are
the same multi-argument `concat` and `overlap?` shapes in
`test_poly_array_concat_unshift_rindex`, `test_typed_array_concat_poly_arg`, and
`test_range_overlap_empty_boxed`. The committed baseline is now:

```
PASS 730   DIFF 103   BUILDFAIL 465   HANG 0   EXITDIFF 2   REFUSED 6639
```

The DIFF inventory grew to 103 rows (30 fixable / 57 structural / 16
environmental). The difference ledger passes with four new AGREE pins
(`agree=98 refuse=20 diverge=5`). The two remaining programs from this batch
that are still BUILDFAIL are `test_issue_2935` (a Hash read through a poly
container) and `test_poly_binop_arm_fills_default` (poly element operator
dispatch); both are container/poly-model work, not spelling gaps.

## Mutable String: the first rung (2026-10-20)

Crystal's `String` is immutable; Ruby's is a shared, mutable object. The first
rung models the mutable case with an `SpStr` reference class:

- `+s` on a String (`+"abc"`, the Ruby mutable-copy marker) emits
  `SpStr.wrap(s)`. `String.new(str)` now emits a mutable `SpStr` copy as well;
  `File.join` converts its arguments back to `String` at the boundary.
- `SpStr` is backed by `IO::Memory` (amortized append) and carries `<<`, `concat`, `replace`, `upcase!`/`downcase!`/
  `capitalize!`/`strip!`/`chomp!`/`reverse!`/`succ!`, `prepend`,
  `sub!`/`gsub!` (including the block form), `insert`, `clear`, `[]`/`[]=` (Int, start+length, Range,
  String and Regexp), `+`, comparison, `to_s`, and Ruby-shaped `inspect`.
  The bang mutators answer nil when nothing matched/changed, matching Ruby.
- The emitter pins locals initialized from `+s`/`String.new`, aliases of such a
  local, block parameters bound to an SpStr container element, and array/hash
  literals whose elements/values are all SpStr. Mutating methods on those reads
  bypass the String-immutability refusal. `Hash` keys are snapshotted with
  `.to_s`, as Ruby dups and freezes String keys.
- A pre-emission scan widens a user method's String parameter to
  `String | SpStr` when a call passes an SpStr (with a program-flat fallback for
  class-value/union receivers), marks methods whose tail is an SpStr, and pins
  an empty array's first SpStr push as `Array(SpStr)`.
- Container widening: `a, b = [], []` types each target from its own later
  pushes; a push through a container-element read (`a[0] << x`, `h[k] << x`)
  routes through `sp_shovel_any`, which boxes only for `Array(SpValue)` and
  keeps a concrete `Array(T)` unchanged; and a local rebound to `[]` after a
  concrete assignment re-registers the boxed-container pin, so its later pushes
  box instead of staying raw.
- Collection answers: `Array#fetch(i)` carries Ruby's bounds message, the
  block form yields every out-of-range index (including negative), a nilable
  default expression keeps its nil, and `Hash#first` answers a `[key, value]`
  Array rather than Crystal's Tuple.
- `Hash.new { |h, k| ... }` with a default block: K comes from the hash's
  reads, stores, or merge argument, V from the block tail (or a size read's
  Int32), and a missing-key read emits `[]` so the default block runs instead
  of `[]?`'s nil. The emitted value is `SpDefaultHash(K,V)`, a forwarding
  wrapper that owns the Proc: `default_proc`, `default_proc.call`, `arity`,
  `lambda?`, and a merge that copies the Proc all work. `merge({})` copies the
  receiver through `merge_empty`.
- `Array#concat` into a pinned `Array(SpValue)` routes through
  `sp_concat_any`, which boxes each source element; this avoids Crystal's
  `Pointer(Int64)`/`Pointer(SpValue)` copy mismatch for a concrete source.
- `reduce`/`inject` with a dynamic Symbol operator folds through
  `sp_reduce_sym`, whose runtime dispatch covers `+`, `-`, `*`, `/`, `&`, and
  `|`; literal `reduce(:+)` keeps its native path.
- Blockless finite enumerators: a materialized `Enumerator(T)` wrapper carries
  `next`/`peek`/`rewind`/`size`/`to_a`/`first`/`take` plus eager `each`/`map`/
  `select`/`reject`. It backs `each_slice`, `each_cons`, finite `cycle(n)`,
  first-class `each_with_index`/`each_index`, `each_entry`, and
  `repeated_permutation`. `slice_before`/`slice_after` use pattern chunks and
  boxed equality. Ruby's `invalid slice size` / `invalid size` messages and
  `StopIteration` are preserved.
- Boxed values gained `SpValue#[]`/`[]=` over their `SpBox` payload, and a
  `Hash(SpValue, SpValue)` store seen through a widened/poly receiver routes
  through `sp_hash_store_any`, boxing both key and value.
- Boxed-container pins for locals are now registered under the declaration's
  scope. The same bare name in another method no longer inherits the pin; this
  fixed `test_issue_2894` while restoring `test_block_autosplat` to its DIFF
  state instead of a build failure.
- With scoped pins in place, empty-array push discovery prefers same-scope
  pushes. Array-only pushes keep the whole-program scan, because a same-scope
  nested-array push can be partially inferred while other scopes' pushes are
  what widen it to a spellable `Array(SpValue)`.
- Poly/unknown receiver stores route through `sp_hash_store_any`: a runtime
  case boxes keys and values for Hash(SpValue, SpValue) and Array(SpValue), and
  falls back to the generic bracket store for concrete containers. Hash kinds
  whose `cr_map_type` has no concrete spelling use the same path.
- `Array#drop` aliases Crystal's `skip`, and `Tuple#inspect` renders Ruby's
  Array shape (`[a, b]`) for pairs, zip elements, and each_with_index results.
- Poly receivers with a Range index route through `sp_poly_slice`: Symbol
  slices its name, String/Array keep their slice, and nil answers nil.
- A MatchData reached through a container or block parameter routes Int/String
  indexes through `sp_matchdata_get`; its class renders as Ruby's `MatchData`.
- A Hash|Int / String|Int value produced by a conditional array literal routes
  reads through `sp_poly_hash_index`, covering boxed hash reads and String
  slicing without a blanket poly receiver fallback.

Measured from the 19 `String#<<` BUILDFAILs: **19 PASS, 0 DIFF, 0 BUILDFAIL**.
The container/wrapper change also let 22 previously REFUSED programs emit:
**20 PASS, 0 DIFF, 2 BUILDFAIL**; the wider REFUSED sweep and the alias/ivar
work closed the rest; four empty-Hash store programs moved BUILDFAIL -> PASS,
and one REFUSED identity-return program became PASS, and the nested-push value/element
split added one more, and a status sweep of the old BUILDFAIL set found eleven
programs the later mutable-String and container work had already fixed. Net for
the rung: **+120 PASS, −5 DIFF, −67 BUILDFAIL, −46 REFUSED**. Full PASS recheck:
all 850 baseline programs still pass.

```
PASS 850   DIFF 98   BUILDFAIL 396   HANG 0   EXITDIFF 2   REFUSED 6593
emission manifest: 1,346 emitted / 6,593 refused
DIFF inventory: 98 rows (30 fixable / 52 structural / 16 environmental)
difference ledger: PASS (agree=103 refuse=20 diverge=4)
```

Still open in this family: the byref/ivar alias DIFF
(`test_byref_param_name_group`). Two REFUSED -> BUILDFAIL programs remain and
need the next container/String rungs or named refusals:
`test_boxed_string_key_handle` and `test_poly_string_iter_user_owns_name`.

### Real-world benchmark checkpoint (2026-10-21)

The repository's `benchmark/*.rb` suite was run as a real-world sanity check
(73 files; 42 emit at all). Of those 42: **30 PASS, 2 DIFF, 1 HANG, 9
BUILDFAIL**. The DIFFs are `bm_sieve` and `bm_so_mandelbrot`; the HANG is
`bm_range_each`.

One wall-clock run per PASS program (Crystal `--release`, including process
startup) put Crystal ahead of CRuby on all 30. Representative results:

| benchmark | CRuby | Crystal |
|---|---:|---:|
| `bm_fib` | 0.82 s | 0.04 s |
| `bm_partial_sums` | 1.98 s | 0.08 s |
| `bm_csv_process` | 1.36 s | 0.50 s |
| `bm_template` | 1.32 s | 0.31 s |
| `bm_str_concat` | 0.07 s | **0.00 s** |

The first SpStr implementation's quadratic append (`@s += other`) showed up as
`bm_str_concat` 0.40 s against CRuby's 0.06 s. SpStr is now backed by
`IO::Memory`, so append is amortized and the benchmark is back under CRuby.


### M2 iteration 1: the block-argument spelling of the operator fold (2026-10-25)

The 13 `fixable` `core-semantics` rows were clustered first (emit, build,
diff each against CRuby; see `.agent-loop/experiments/2026-10-24-core-semantics-clustering.md`).
The docs' earlier judgement held: **13 programs, 13 distinct seams** — a
Proc-returning `at_exit`, poly-Integer reopen dispatch, `Class#<` on unrelated
classes, `Hash#all?(pattern)`, the value of `5.times { }`, poly `.round`,
Float-range `bsearch`, growing/out-of-range Array indexing, assignment-syntax
value versus a custom writer's return, and both `zip` shapes. None share one
emitter change.

The one landed here is the operator-symbol fold in its block-argument spelling:
`inject(&:+)` / `reduce(seed, &:+)` reaches the emitter as a
`BlockArgumentNode` wrapping a `SymbolNode` (spinel's textual `&:sym` lowering
deliberately leaves operator symbols for the arithmetic fold path), but the
Crystal emitter's fold only accepted the positional `:op` argument. The block
form fell through to `cr_emit_block`, which emitted an **empty block** — Crystal
answered `nil`, or the build failed on the empty `reduce`. The two spellings
now share the literal fold; the seeded-argument count is `argc` for the block
spelling and `argc - 1` for the positional one.

Measured on the 30 `inject*` / `reduce*` / `fold*` test files: **+2 PASS, 0
regressions** (`test_inject_symbol_op` DIFF→PASS,
`test_inject_symbol_to_proc` BUILDFAIL→PASS). `test_inject_symbol_root` goes
BUILDFAIL→DIFF: it now builds and reaches `[].map { }.inject(:+)`, the
*positional* seedless fold over an empty receiver, where Crystal's `reduce`
raises and Ruby answers nil. That is a separate pre-existing gap (the typed fold
needs a nil answer without widening every non-empty result) and is recorded as a
new DIFF for the next corpus re-baseline. The emission manifest changed for
exactly the three `test_inject_symbol_*` programs.

### M2 iteration 2: `Integer#times` as a value (2026-10-25)

`cr_emit_self_return_wrap` (P22u) already answers Ruby's receiver for a
self-returning iterator used in value position by wrapping it in
`recv.tap { |r| r.m { blk } }`, but its Integer receiver arm listed only
`upto` and `downto`. `x = 5.times { }` therefore emitted Crystal's plain
`5.times { }`, which answers nil, where Ruby answers 5. `times` joins the arm;
the receiver is emitted verbatim, so `tap` answers the same Integer.

Measured on a 32-file `integer*` / `times*` / `upto*` / `downto*` /
`issue_2877` subset: **+1 PASS, 0 regressions**
(`test_integer_times_as_expr` DIFF→PASS). The emission manifest changed for
exactly four programs, all genuine value-position `times` sites; the two
already-PASSing ones (`test_inline_call_value_receiver`,
`test_inline_yield_value_type_result`) were re-run and stay PASS, and
`test_gc_alloc_front_sizes` stays BUILDFAIL for its unrelated causes.
`test_times_chain_boxed_receiver` is a different seam (boxed receiver chain
value) and stays DIFF.

### M2 iteration 3: `Class#<` on unrelated classes (2026-10-25)

Ruby's class ordering is three-valued (`nil` when neither class is an ancestor
of the other); Crystal's `Class#<` family is two-valued and answers `false`, so
`p Dog < Cat` printed `false` four times where CRuby prints `nil`. When both
operands are class constants the program itself defines, the relation is static
in the analyzer's class graph, so `cr_emit_binop_call` now folds `<`, `<=`, `>`
and `>=` to the literal Ruby answer (`true`/`false`/`nil`). The fold requires a
`ClassNode` definition on both sides (modules and builtin classes are left
alone) and no singleton definition of the operator on the receiver (Ruby
dispatches to that method). A literal is safe in any context — Crystal accepts
`nil` in a condition, where it is falsy just as in Ruby — so nothing widens.

Measured on the 291-file `class_*` / `module_*` subset: **+1 PASS, 0
regressions** (`test_class_ordering_unrelated_nil` DIFF→PASS); hand-written
probes for proper ancestor / reverse / same-class / unrelated / local class
value are byte-identical to CRuby, and the emission manifest changed only for
the target. A class held in a variable still takes the native (false) path;
those programs are REFUSED for other reasons first
(`class_ancestor_tests_dynamic`, `class_value_ordering_user_operator`).

### M2 iteration 4: `zip` with a block — nil padding and the pair Array (2026-10-25)

`[1, 2].zip([], []) { |tuple| p tuple }` disagreed twice over: Crystal's
`Enumerable#zip` **raises `IndexError`** when an argument Array is shorter than
the receiver (Ruby pads nil), and its block sees a `Tuple` where Ruby yields the
pair `Array`, so even a crash-free run would print `{1, nil, nil}`. For a
**single required block parameter** over an Array receiver with only Array
arguments, `cr_emit_call_special` now hoists the receiver, pads every argument
to its length through `sp_zip_pad`, and iterates
`.zip(...).map(&.to_a).each do |pair| ... end`. Crystal's `each` answers nil,
which is Ruby's zip-with-block value, and `break` still escapes with its value.
A two-parameter block keeps Crystal's auto-splat, a Range argument keeps its
own arm, and a user-defined `zip` on the receiver is left alone. `sp_zip_pad` is
emitted only when such a call exists, so no other program's output changes.

Measured **+1 PASS, 0 regressions** (`test_zip_block_unrelated_method`
DIFF→PASS). The manifest changed for exactly three emitted programs; the other
two were re-run: `test_zip_block_tuples` (PASS) stays PASS and
`test_zip_block_nil_elem` (DIFF) stays DIFF — the latter's nil element
representation is the unrelated structural gap. A manual probe (longer
arguments, several arguments, empty receiver, `break`, value position) is
byte-identical to CRuby. `test_zip_range_stops_at_receiver` still needs the lazy
Range arm.

### M2 iteration 5: zip over a Range — lazy infinite bounds and `zip?` (2026-10-25)

`[1, 2].zip(10.upto(Float::INFINITY))` crashed twice over: the blockless
`Int#upto(Float)` rewrite emitted `.floor.to_i`, which raises `OverflowError`
on infinity before the iterator exists, and Crystal's `zip` raises `IndexError`
on a Range argument shorter than the receiver where Ruby pads nil. Two narrow
changes: a literal `Float::INFINITY` endpoint on blockless `upto`/`downto` now
emits Crystal's endless Range `(n..nil)` (and `n.downto(Int64::MIN)` for the
descending infinity), and a blockless `zip` whose argument is a Range or an
Enumerator emits the stdlib **`zip?`** variant, which pads an Indexable with
`[i]?` and an iterator with `Stop`→nil. All-Array `zip` keeps the concrete form
(`zip?` would widen every element to nilable), and an unknown/user argument
keeps its existing path.

Measured **+2 PASS, 0 regressions**: `test_zip_range_stops_at_receiver` DIFF→PASS
and `test_zip_range_word_ends` DIFF→PASS (huge/endless endpoints share the lazy
shape). `test_int_step_blockless_enumerator` stays BUILDFAIL; the iteration-4
zip programs are unchanged. The manifest changed for exactly those three
programs. A manual probe (endless ascending/descending, short, empty, endless
and multiple Range arguments) is byte-identical to CRuby.

### M2 re-baseline: the first full loop-owned corpus run (2026-10-25)

The driver's run after iteration 5 (`.agent-loop/corpus/20261025-031447`) was
adopted into `test/crystal_corpus_baseline.txt`; the global gate on that run is
`PASS (850 PASS baselined, 0 regressions)`. The committed metrics are now:

```
PASS 857   DIFF 94   BUILDFAIL 393   HANG 0   EXITDIFF 2   REFUSED 6593
emission manifest: 1,346 emitted / 6,593 refused
DIFF inventory: 94 rows (27 fixable / 51 structural / 16 environmental)
difference ledger: PASS (agree=103 refuse=20 diverge=4)
```

The nine transitions are exactly the five iterations' verified gains
(`inject_symbol_op`, `inject_symbol_to_proc`, `integer_times_as_expr`,
`class_ordering_unrelated_nil`, `zip_block_unrelated_method`,
`zip_range_stops_at_receiver`, `zip_range_word_ends`) plus the expected
`inject_symbol_root` BUILDFAIL→DIFF and one surprise,
`test_poly_recv_hash_dup` BUILDFAIL→DIFF. The latter is not a loop regression:
re-emitting it with an emitter rebuilt at the loop base `aa0174961` produces
byte-identical Crystal, so its baseline BUILDFAIL was stale (it builds under
this Crystal). The now-visible DIFF is a pre-existing emitter false positive —
a poly Hash index is routed through `sp_matchdata_get` — and is filed
`poly-container / fixable`. The baseline file keeps its original line order, so
its diff is exactly those nine keys. Experiment:
`experiments/2026-10-25-corpus-rebaseline-857.md`.

### M2 iteration 7: constant-Array reads outside their length (2026-10-25)

A constant initialised with an array literal (`LUT = [4, 8, 16]`) read at an
index outside its length printed nothing and died in Crystal's raising `[]`,
where Ruby answers nil; `def at(i) = LUT[i & 3]` hit the same wall at `at(3)`.
Crystal's `[]?` is exactly Ruby here — nil out of range, and a negative index
still counts from the end — so the index arm now takes it when the index can be
out of range. Two conservative proofs gate that: `cr_const_array_len` accepts a
top-level constant only when it has one array-literal write and no mutating
call anywhere in the program, and `cr_index_upper_bound` proves an index
non-negative and bounded only for a literal or `x & k` with a non-negative
literal mask. An unbounded dynamic index keeps the concrete read: making every
lookup table nilable would break in-range arithmetic.

Measured **+1 PASS, 0 regressions** (`test_masgn_const_array_unless_index`
DIFF→PASS; its `at(3)` now answers nil). A 38-file `masgn*` / `*const*array*`
subset shows the target as the only transition, and the emission manifest
changed for **exactly that one program** — no other emitted program has an
out-of-range literal or `&`-bounded constant-array read.

### M2 iteration 8: `test_poly_recv_hash_dup` reclassified structural (2026-10-25)

The re-baseline filed this row `poly-container / fixable` on the theory that
`sp_matchdata_get` was a dispatch typo: `cr_expr_may_matchdata` claimed any call
named `match`, including the program's own `Router.match`, for Regexp#match.
That part is real — narrowing it to a call on a program class/module (or one the
program defines) is correct — but it is not sufficient. With the misroute gone
the program fails to build because `first_value(h)` takes a `TY_POLY`
parameter, the backend has no poly boundary boxing (`CR_POLY_BOXED` is 0), and
Crystal therefore infers the parameter from the argument's heterogeneous
literal type `Hash(String,String) | Symbol`.

A prototype that routed every poly Symbol/String-key read through
`sp_poly_hash_index` (plus `SpValue`/`SpBox` overloads) made the target build
and print `7`, but regressed **four baselined PASSes** on the 18-program
poly-read subset (`test_issue_2903`, `test_poly_recv_aref_box_arm`,
`test_poly_recv_aref_str_key`, `test_struct_member_in_block`): the helper
answers boxed `SpValue`, which widens concrete accumulator and arithmetic
flows (in `issue_2903` a `Symbol` reduce accumulator became `Symbol | SpValue`
and the next `T[s]` missed its key). The prototype was reverted rather than
landed.

The row is now `poly-container / structural`; `BLOCKERS.md` carries the
cheapest unblock (box one poly parameter and its call site, then measure the
same 18-program subset). Experiment:
`experiments/2026-10-25-poly-hash-dup-reclassify.md`.

### M2 iteration 9: Hash quantifiers with a pattern argument (2026-10-25)

Ruby's `Hash#all?` / `any?` / `none?` / `one?` with a pattern compare it with
each `[key, value]` **pair Array** (`pattern === [k, v]`). Crystal's Hash yields
a `{k, v}` Tuple, so the emitted native form compared an Array pattern with a
Tuple and answered false wherever Ruby answers true (`p({a: 1}.all?([:a, 1]))`
printed false). The emitter now hoists the pattern once and emits the block
form `<recv>.all? { |kv| pattern === kv.to_a }` for a Hash receiver; `===`
keeps Regexp/Range/Class patterns working, and one block parameter is correct
because Crystal yields the pair as a single Tuple.

Measured **+1 PASS, 0 regressions** (`test_hash_all_pattern` DIFF→PASS). The
manifest changed for exactly two programs; the other, `test_count_uses_equality`
(a baselined DIFF), was re-run and stays DIFF — its `count(item)` lines are a
separate `==`-versus-`===` item.

### M2 iteration 10: error-message family and String#clamp bounds (2026-10-25)

The four `error-message-text` rows were clustered first: they share no
formatter. `Array#*` and `Array#[]=` carry Crystal's own exception text,
`String#clamp` had no bound check at all, and `test_string_multiply_overflow` is
oracle drift — live CRuby 4.0.6 raises `NoMemoryError` with empty stdout for
`"x" * (1 << 60)`, while the test's `.expected` (and the backend) prints the
documented four lines; the Crystal corpus compares against live CRuby, so no
honest translation satisfies both. That row is reclassified **environmental**.

The landed item is `String#clamp`: Ruby's `Comparable#clamp(min, max)` raises
`ArgumentError` when `min > max`; Crystal's quietly returns a bound, so
`"b".clamp("c", "a")` printed `"a"`. A two-bound String clamp now emits
`sp_clamp_str`, a helper appended only when used that keeps the range check and
then clamps; the Range forms already agree and keep the native path.

Measured **+1 PASS, 0 regressions** (`test_string_clamp_ranges` DIFF→PASS). The
manifest changed for exactly two programs; the other,
`test_clamp_string_and_range` (baselined PASS), was re-run and stays PASS.
Remaining rows in the family: `Array#*` negative text and the `[]=` too-small
index text, each a separate operator-wide helper.

### M2 re-baseline: the second full loop-owned corpus run (2026-10-25)

The driver's run after iteration 10 (`.agent-loop/corpus/20261025-062345`) is
adopted. Gate: `PASS (857 PASS baselined, 0 regressions)`. Committed metrics:

```
PASS 860   DIFF 91   BUILDFAIL 393   HANG 0   EXITDIFF 2   REFUSED 6593
emission manifest: 1,346 emitted / 6,593 refused
DIFF inventory: 91 rows (22 fixable / 52 structural / 17 environmental)
difference ledger: PASS (agree=103 refuse=20 diverge=4)
```

The three transitions are exactly the iterations since the first re-baseline:
`test_masgn_const_array_unless_index` (iteration 7),
`test_hash_all_pattern` (iteration 9) and `test_string_clamp_ranges`
(iteration 10). Their inventory rows are removed; the baseline keeps its
original line order, so its diff is those three keys. No emission changed in
this iteration. M1 stands at **860 / 1,000**; M2 at 22 fixable rows.

### M2 iteration 12: `Array#*` with a negative literal count (2026-10-25)

Ruby's `[...] * -n` raises `ArgumentError("negative argument")`; Crystal raises
the same class with `"Negative array size: -3"`, and the test prints the
message. A runtime helper for every `Array * Int` call would change every
array-repetition emission, so the fix folds the guaranteed raise instead: when
the receiver is an array literal whose elements are all scalar literals and the
count is a negative integer literal, emit
`raise ArgumentError.new("negative argument")`. The fold is exact (the only
work Ruby does before raising is build a side-effect-free literal); a
non-literal receiver keeps the native call, since evaluating it is observable.

Measured **+1 PASS, 0 regressions** (`test_array_mul_negative_raises`
DIFF→PASS); the emission manifest changed for exactly that one program, so the
blast radius is measured, not assumed. A dynamic negative count still carries
Crystal's message and is documented follow-up.

### M2 iteration 13: array store on a too-negative index (2026-10-25)

Ruby's `a[-999] = v` raises `IndexError("index -999 too small for array;
minimum: -3")`; Crystal raises the same class with `"Index out of bounds"`.
The runtime already carries Ruby's exact message for pinned arrays
(`sp_arr_idx_store`), but a concrete `Array(Int64)` took the native store.
For a concrete array store at a **negative literal index** the emitter now
hoists the receiver once, runs `sp_arr_idx_check` (appended only when used) and
then keeps the native store, so the element type and the assignment's value are
unchanged and a valid `a[-1] = 33` still stores.

Measured **+1 PASS, 0 regressions** (`test_array_negative_index_too_small`
DIFF→PASS). The manifest changed for exactly two programs; the other,
`test_array_index_gap`, was BUILDFAIL and was re-run: it stays BUILDFAIL (growth
semantics are a separate gap). A dynamic negative index still gets Crystal's
message, the operator-wide helper being the documented alternative.

### M2 iteration 14: String#clamp(Range) exclusive message (2026-10-25)

The three `string-range` rows were clustered first and share no lowering:
`str_clamp_range_var` differed only in the rescued message, while
`string_range_step_block` needs CRuby 4.0's step-zero rule and
`string_upto_and_range` needs the succ-based `String#upto`/range walk. Only the
first was a message-text seam.

Crystal's `Comparable#clamp(Range)` raises the right class for an exclusive
range with an end, with the text `Can't clamp an exclusive range`; Ruby says
`cannot clamp with an exclusive range`, and the test prints it. A String
receiver with one String-Range argument now emits `sp_clamp_str_range`, a
helper appended only when used that raises Ruby's message and otherwise
delegates to Crystal's clamp (inclusive, beginless and endless forms already
agree). An exclusive range with no end does not raise.

Measured **+1 PASS, 0 regressions** (`test_str_clamp_range_var` DIFF→PASS). The
manifest changed for exactly three programs; the two already-PASS clamp
programs were re-run and stay PASS. The other two family rows remain DIFF with
their seams recorded in the experiment note.

### M2 iteration 15: String-range `step` with a non-positive count (2026-10-25)

Only the `step(0)` line of `test_string_range_step_block` diverged: CRuby 4.0
yields the begin once and stops for a zero count (nothing for a negative count,
and nothing on an empty range), while Crystal's `Range#step(0)` keeps yielding
until the block breaks. A String range, a block and a **literal non-positive**
count now emit `sp_str_range_step0(range, count)`, a helper appended only when
used: it answers the range (Ruby's block-form value), yields nothing when the
count is negative, and yields the begin once when the count is zero and the
range is non-empty (inclusive, exclusive or endless). A positive count keeps
the native step, which already agrees.

Measured **+1 PASS, 0 regressions** (`test_string_range_step_block` DIFF→PASS);
the manifest changed for exactly that one program. A runtime count that can be
zero still reaches the native step (documented follow-up, needs the wider
route-every-string-step change). `test_string_upto_and_range` remains DIFF
(succ-based walk and numeric endpoints).

### M2 re-baseline: the third full loop-owned corpus run (2026-10-25)

The driver's run after iteration 15 (`.agent-loop/corpus/20261025-090550`) is
adopted. Gate: `PASS (860 PASS baselined, 0 regressions)`. Committed metrics:

```
PASS 864   DIFF 87   BUILDFAIL 393   HANG 0   EXITDIFF 2   REFUSED 6593
emission manifest: 1,346 emitted / 6,593 refused
DIFF inventory: 87 rows (18 fixable / 52 structural / 17 environmental)
difference ledger: PASS (agree=103 refuse=20 diverge=4)
```

The four transitions are exactly the iterations since the second re-baseline:
`test_array_mul_negative_raises` (iteration 12),
`test_array_negative_index_too_small` (13), `test_str_clamp_range_var` (14) and
`test_string_range_step_block` (15). Their inventory rows are removed; the
baseline keeps its line order, so its diff is those four keys. No emission
changed in this iteration. M1 stands at **864 / 1,000**; M2 at 18 fixable rows.

### M2 iteration 17: `String#upto` block value and numeric digit ranges (2026-10-25)

Two independent divergences closed the last string-range row. The analyzer
already rewrites `"a".upto("c") { }` to `("a".."c").each { }` and records the
original receiver in `enum_self_result` (the C backend honours it); the Crystal
emitter did not, so the block form answered nil. `cr_emit_call` now evaluates
the rewritten walk and answers the receiver, gated to a side-effect-free
receiver (the receiver is also the walk's first endpoint, so a call expression
would be evaluated twice). Crystal's String Range also compares
lexicographically, so a digit range (`"9".."11"`) was empty; when both
endpoints are literal digit strings, `to_a` and `each` emit
`sp_str_upto_digits(lo, hi, excl)`, a helper appended only when used that walks
by Ruby's digit `succ` with the numeric limit (reproducing `"09" -> "10"`,
`"99" -> "100"`, exclusive and reversed cases).

Measured **+1 PASS, 0 regressions** (`test_string_upto_and_range` DIFF→PASS).
The manifest changed for exactly four string-upto/range programs; the two
baselined PASSes (`test_string_upto`, `test_string_range_to_a`) were re-run and
stay PASS, `test_string_range_walk_upto` stays BUILDFAIL. Non-literal digit
ranges still walk lexicographically (documented follow-up).

### M2 iteration 18: `String#to_i` width (2026-10-25)

The two string-faces rows were clustered first and share no seam: the inspect
row needs a CRuby rendering table, while `test_string_to_i_signed_minimum` was
a width bug. The emitter's to_i rewrite emitted Crystal's `String#to_i`, which
returns **Int32**; any value past 2**31 — including `"-9223372036854775808"`
— overflowed into the no-digits `{ 0 }` fallback and answered 0. The rewrite
now emits `.to_i64(...) { 0_i64 }`, the width-correct mapping for Ruby's
Integer (and the flags for whitespace/underscore/prefix/octal are unchanged).

Measured **+1 PASS, 0 regressions** (`test_string_to_i_signed_minimum`
DIFF→PASS). The manifest changed for 10 programs; every one was re-run — the
eight baselined PASSes stay PASS, `test_string_match_block` stays BUILDFAIL.
The inspect row remains DIFF (needs `sp_str_inspect` with Ruby's
printable/escape table, the next item).

### M2 iteration 19: `String#inspect` reclassified structural (2026-10-25)

The last string-faces row was measured, not papered over. CRuby's
`String#inspect` escapes exactly the Unicode general categories **Cc, Zl, Zp,
Cs, Cn** and prints everything else — including Cf (U+200B/U+FEFF/U+00AD) and
Zs (U+00A0/U+3000) — raw. Crystal's `Char#printable?` is
`!control? && (!whitespace? || self == ' ')`, which escapes Cf/Zs and prints Cn
raw: the two sets differ in both directions, and Crystal exposes no
general-category API, so no composition of its predicates reproduces Ruby.
The first three lines of the test (C1 controls, line/paragraph separators)
already agree; only the Cn/Cf/Zs faces differ.

The correct fix is the C runtime's own approach: `sp_cp_inspect_escapes` reads
`lib/regexp/re_prop.h` (4,144 runs; **738 merged escape intervals**, ~14 KB of
Crystal source) plus an emission seam for `p`/`inspect` of String. That is a
data port with a wide emission seam, so the row is reclassified
`string-faces / structural` with the unblock experiment in `BLOCKERS.md`.
No source changed this iteration.

### M2 iteration 20: `format("%p", x)` (2026-10-25)

The two printf-unsupported rows share no directive. `test_format_binary` needs
Ruby's full `%b`/`%B` conversion (Crystal's sprintf has only lowercase `%b` and
raises on `%B`), including width, flags, precision, the `0b` prefix and the
negative two's-complement `..` notation — a formatter, not a tweak.
`test_format_interp_binary` aborted at `format("%p", s)`: Crystal's sprintf has
no `%p` and raises `Malformed format string - %'p'`; the binary-safe `%s`,
precision, width and NUL lines before it already agreed.

The format/sprintf arm (which already screens Ruby-only named/positional
directives) now rewrites the exact one-directive literal `"%p"` with one
argument to `(<arg>).inspect`, which is Ruby's `%p`. Width or flags around `%p`
keep the raising path.

Measured **+1 PASS, 0 regressions** (`test_format_interp_binary` DIFF→PASS); the
manifest changed for exactly that one program. `test_format_binary` remains DIFF
(a `%b`/`%B` runtime formatter is its own item).

### M2 re-baseline: the fourth full loop-owned corpus run (2026-10-25)

The driver's run after iteration 20 (`.agent-loop/corpus/20261025-113742`) is
adopted. Gate: `PASS (864 PASS baselined, 0 regressions)`. Committed metrics:

```
PASS 867   DIFF 84   BUILDFAIL 393   HANG 0   EXITDIFF 2   REFUSED 6593
emission manifest: 1,346 emitted / 6,593 refused
DIFF inventory: 84 rows (14 fixable / 53 structural / 17 environmental)
difference ledger: PASS (agree=103 refuse=20 diverge=4)
```

The three transitions are exactly the iterations since the third re-baseline:
`test_string_upto_and_range` (iteration 17),
`test_string_to_i_signed_minimum` (18) and `test_format_interp_binary` (20).
Their inventory rows are removed; the baseline keeps its line order, so its diff
is those three keys. No emission changed in this iteration. M1 stands at
**867 / 1,000**; M2 at 14 fixable rows.

### M2 iteration 22: `Integer#step(limit)` below the start (2026-10-25)

Ruby's `Integer#step(limit)` defaults to +1 and yields nothing when the limit is
below the start (`5.step(1).to_a == []`); Crystal's `step(to: limit)` infers the
direction from the limit and descends (`[5, 4, 3, 2, 1]`). For a blockless
Integer step with no explicit `by`, the emitter now binds the receiver and limit
once and picks an empty iterator (`n.downto(n + 1)`) on the descending side,
otherwise the native `step(to:)`; both branches are `Iterator(Int64)`. Explicit
steps and Float receivers keep the existing mapping.

Measured **+1 PASS, 0 regressions** (`test_float_step_to_a` DIFF→PASS). The
manifest changed for exactly three programs; the two baselined PASSes
(`test_int_loop_to_max`, `test_range_step_endless`) were re-run and stay PASS.
The block form of a below-start step still descends (documented follow-up).

### M2 iteration 23: `File#reopen` on a closed handle (2026-10-25)

Ruby's `f.reopen(g)` raises `IOError("closed stream")` when either handle is
closed; Crystal raises `IO::Error("Closed")`, whose class also prints as
`IO::Error` where Ruby prints `IOError`. The File-to-File form now emits
`sp_file_reopen(f, g)` (appended only when used), which checks `closed?` on both
handles and raises a runtime `class IOError < IO::Error` with Ruby's message.
Subclassing `IO::Error` keeps `rescue IOError` (emitted as `IO::Error`) working
for every other program, while `e.class` prints `IOError`. A path argument
(`f.reopen(path)`) keeps the native form.

Measured **+1 PASS, 0 regressions** (`test_file_reopen_closed` DIFF→PASS). The
manifest changed for exactly two programs; `test_issue_3131` (baselined
BUILDFAIL) was re-run and stays BUILDFAIL.

### M2 iteration 24: `int_elem_operand_order` reclassified structural (2026-10-25)

The row is named for operand evaluation order, but its **setup** is the blocker:
`a = [1]; a[3] = 2` must grow a typed array with nil gaps, and the later
`a[i] OP x` lines then read nil elements and must raise `NoMethodError` after
the right operand runs. Crystal's `Array(Int64)` cannot hold nil, so the emitted
`a[3_i64] = 2_i64` raises `IndexError` before the first block. The analyzer
already marks nil-element slots (`nullable_int_elem` / `obj_elem_may_nil`), but
the Crystal emitter reads neither. This is the same representation gap as
`array_gap_is_nil`, `multi_assign_array_underfill`, `zip_block_nil_elem` and
`test_loop_bounded_index_read` — not an operand-order bug.

The row is reclassified `nil-extension / structural`, with the unblock
experiment in `BLOCKERS.md` (emit `Array(T?)` for the marked slots, nil-aware
grow stores, a boxed operator path for nil reads; measure against the
gap/underfill/zip subset). No source changed.

### M2 iteration 25: `exception_backtrace_empty` reclassified environmental (2026-10-25)

The test's `.expected` is the C backend's documented rendering (`backtrace` is
`[]`, `empty?` is true), but the Crystal corpus oracle is **live CRuby**, which
answers a real frame list with source paths and line numbers
(`["test/exception_backtrace_empty.rb:6:in '<main>'"]`, `false`). The Crystal
backend prints its own compiled-program frames (`.cr` path, `main`, libc) —
honest, but not Ruby's. Matching would need per-exception frame tracking with
Ruby's source-path/line/method formatting; a synthesized one-frame string for
this program would be dishonest. The row is reclassified
`exception-render / environmental` (the same oracle-drift class as
`test_string_multiply_overflow`), with the frame-tracking alternative recorded
in `BLOCKERS.md`. No source changed.

### M2 re-baseline: the fifth full loop-owned corpus run (2026-10-25)

The driver's run after iteration 25 (`.agent-loop/corpus/20261025-142447`) is
adopted. Gate: `PASS (867 PASS baselined, 0 regressions)`. Committed metrics:

```
PASS 869   DIFF 82   BUILDFAIL 393   HANG 0   EXITDIFF 2   REFUSED 6593
emission manifest: 1,346 emitted / 6,593 refused
DIFF inventory: 82 rows (10 fixable / 54 structural / 18 environmental)
difference ledger: PASS (agree=103 refuse=20 diverge=4)
```

The two transitions are exactly the iterations since the fourth re-baseline:
`test_float_step_to_a` (iteration 22) and `test_file_reopen_closed` (23). Their
inventory rows are removed; the baseline keeps its line order, so its diff is
those two keys. No emission changed in this iteration. M1 stands at
**869 / 1,000**; M2 at 10 fixable rows.

### M2 iteration 27: `Kernel#puts` flattens arrays (2026-10-25)

`test_inspect` matched everywhere except the trailing `puts` calls on arrays:
Ruby's `puts` **flattens** an Array argument recursively and prints one element
per line (`nil` prints an empty line), while Crystal's prints the array's
inspect on one line. A single statically-Array (or array-literal) argument to
`puts` now emits `sp_puts(arg)`, a helper appended only when used that recurses
through nested arrays. An empty literal (`puts []`, analyzer type `TY_UNKNOWN`)
is caught by node kind. A user-defined `puts` keeps its call.

Measured **+1 PASS, 0 regressions** (`test_inspect` DIFF→PASS) and one **bonus**:
`test_puts_nested_inspect_container` — a baselined DIFF in the
`puts-inspect-containers / structural` family — now PASSes too. The manifest
changed for exactly those two programs. `puts` on a poly array holding a boxed
nested array is not flattened (documented follow-up).

### M2 iteration 28: negative MatchData index reaches groups only (2026-10-25)

Ruby's negative `MatchData` index reaches the **capture groups only**: with `n`
groups, `-1..-n` are valid and `-n-1` (the whole-match slot) is nil. Crystal's
`[]?` counts from the whole array, so `m[-3]` on a two-group match answered the
whole match `"lo"` where Ruby answers nil (and the no-group case `m[-1]` is nil
too). A negative integer **literal** index in the nil-tolerant read form now
emits `sp_matchdata_neg(m, i)` (appended only when used):
`return nil if i < -(m.size - 1)`, else `m[i]?`. Positive, named and range
indices keep the existing emission.

Measured **+1 PASS, 0 regressions** (`test_matchdata_index_bounds` DIFF→PASS);
the manifest changed for exactly that one program. A negative index supplied by
a variable still takes the plain `[]?` (documented follow-up).

### M2 iteration 29: poly `.round(ndigits <= 0)` (2026-10-25)

Ruby's `Float#round(ndigits <= 0)` answers an Integer; the emitter's statically
Float arm appends `.to_i`, but a `TY_POLY` receiver (a float array sum) fell to
the generic call and kept Crystal's Float answer (`10.0` vs `10`). A `round`
with one literal non-positive ndigits on a poly receiver now emits
`sp_round_neg(x, n)` (appended only when used), dispatching on the runtime tag
and returning `Int64`. The probe also showed Crystal's `round(n)` defaults to
ties-EVEN (`25.0.round(-1)` is 20.0) where Ruby rounds ties away from zero, so
the helper passes `mode: :ties_away` (`25.round(-1)` is 30).

Measured **+1 PASS, 0 regressions** (`test_issue_2926` DIFF→PASS); the manifest
changed for exactly that one program. The statically-Float arm's ties-EVEN
`.round(n)` is a separate, documented follow-up.

### M2 iteration 30: Float `Range#bsearch` over IEEE-754 bits (2026-10-25)

Ruby's `Range#bsearch` maps Float endpoints to their **IEEE-754 bit patterns**
and bisects those integers, with a dual-mode block protocol (numeric zero means
found, negative searches lower; `true` records the answer and searches lower;
`false`/`nil` searches higher). That is why `(0.0..10.0).bsearch { 4-x*x }`
hits exactly `2.0` while `{ x*x-4 }` over the same range does not. Crystal's
`bsearch` only implements find-minimum over values, so the emitted program
answered `2.0/0.0/0.0` where Ruby answers `nil/2.0/nil`.

A `TY_FLOAT_RANGE` receiver with a block now emits `sp_bsearch_float(begin, end,
exclusive?) { … }` (receiver hoisted; helper appended only when used), a port
of CRuby's `range_bsearch` float branch using `Float64#unsafe_as(Int64)` for the
bit mapping and a `case` over `Bool`/`Nil`/`Number` for the block result.

Measured **+1 PASS, 0 regressions** (`test_issue_3067` DIFF→PASS). The manifest
changed for exactly two programs; `test_range_bsearch_float` (baselined PASS)
was re-run and stays PASS. Integer Range bsearch keeps Crystal's find-minimum
(Ruby's integer branch is a different algorithm; documented follow-up).

### M2 re-baseline: the sixth full loop-owned corpus run (2026-10-25)

The driver's run after iteration 30 (`.agent-loop/corpus/20261025-171140`) is
adopted. Gate: `PASS (869 PASS baselined, 0 regressions)`. Committed metrics:

```
PASS 874   DIFF 77   BUILDFAIL 393   HANG 0   EXITDIFF 2   REFUSED 6593
emission manifest: 1,346 emitted / 6,593 refused
DIFF inventory: 77 rows (6 fixable / 53 structural / 18 environmental)
difference ledger: PASS (agree=103 refuse=20 diverge=4)
```

The five transitions are exactly the iterations since the fifth re-baseline:
`test_inspect` (27), `test_puts_nested_inspect_container` (27 bonus),
`test_matchdata_index_bounds` (28), `test_issue_2926` (29) and
`test_issue_3067` (30). Their inventory rows are removed; the baseline keeps
its line order, so its diff is those five keys. No emission changed in this
iteration. M1 stands at **874 / 1,000**; M2 at 6 fixable rows.

### M2 iteration 32: `inject_symbol_root` reclassified structural (2026-10-25)

A seedless symbol fold (`arr.inject(:+)`) answers nil over an empty receiver in
Ruby, while Crystal's `reduce` raises `Enumerable::EmptyError`. A prototype
emitting `reduce?` for non-literal receivers fixed the empty line but failed to
**build**: the test's `show(label, s)` parameter is typed `String` from its call
sites and rejects `String | Nil` (`CR_POLY_BOXED` is 0 — no boundary boxing).
Emitting `reduce` keeps the concrete type but crashes on empty; the two cannot
both hold without a nilable result at the call boundary — the same rung as
`test_poly_recv_hash_dup`.

The row is reclassified `nil-boundary / structural`, with the unblock experiment
in `BLOCKERS.md`. Reverted; no source changed.

### M2 iteration 33: `format_binary` reclassified structural (2026-10-25)

The 53-line test covers the whole Ruby `%b`/`%B` conversion — width,
`-`/`+`/space/`#`/`0` flags, precision, the `0b`/`0B` prefix, and negative
values as two's-complement `..` notation (or signed magnitude under a sign
flag) — plus mixed-directive strings (`"%b and %b" % [5, 6]`, `"v=%b"`),
`format(...)` and `sprintf(...)`. Crystal's formatter has only lowercase `%b`
with no flag/precision semantics and no `%B` (it raises `Malformed format
string`), and a single-directive helper cannot pass the mixed strings.

The C backend has the complete algorithm in `lib/sp_cold.c`
(`sp_fmt_binary` / `sp_fmt_binary_big` / `fmt_binary_emit`). The row is
reclassified `printf-unsupported / structural`, with that port (a Crystal
`sp_sprintf` that walks the format and delegates non-binary directives) as the
unblock experiment in `BLOCKERS.md`. No source changed.

### M2 iteration 34: `loop_bounded_index_read` reclassified structural (2026-10-25)

The program's crash is not only the `g[k + 3] = v` gap store. The store writes
at exactly `length` each turn (Ruby appends; the expected array has no nils), so
a prototype `sp_aset_grow` (append at size, native otherwise) fixed that line and
the run then matched up to `p lt, lnil`. The next crash is `v = late[r]` with
`r == late.size`: Ruby answers nil, and declaring `v : Int64?` + reading `[]?`
is defeated by the **per-name** nil-use tally — the same top-level `v` is reused
in another loop (`v = nx[m]; ns += v`) where no nil test dominates, so the union
type makes that read fail to build. An enhanced scan (both branches of
`v.nil?` treated as safe) does not change the all-or-nothing per-name decision.

Reverted. The row is reclassified `nil-extension / structural`: it needs
per-binding (flow-sensitive) nilability plus nil-extension array elements — the
same rung as `test_int_elem_operand_order` / `array_gap_is_nil`. `BLOCKERS.md`
carries the unblock and the subset to measure. No source changed.

### M2 iteration 35: reopening `Integer` reopens Crystal's `Int` (2026-10-25)

A program's own `class Integer; def digits; end` was emitted as a fresh
`class Integer`, unrelated to the native `Int64` receiver, so `5.digits` kept
dispatching to Crystal's stdlib `Int#digits` (`[5]` instead of the reopen's
`[9, 9]`). Crystal's `Int` is a struct, and redefining a stdlib method inside a
`struct Int` reopen overrides it (probed). `cr_emit_class` now emits
`struct Int` for a Ruby `Integer` reopen; nothing else about the builtin class
changes (no ivars, no superclass).

Measured **+1 PASS, 0 regressions** (`test_builtins_integer_digits_reopen`
DIFF→PASS). The manifest changed for exactly two programs; the other,
`test_yield_receiver_builtin_reopened` (baselined BUILDFAIL), was re-run and
stays BUILDFAIL. Other builtin reopens (`String`, `Float`, `Symbol`, …) still
emit a fresh Ruby-named class — a per-type follow-up.

### M2 re-baseline: the seventh full loop-owned corpus run (2026-10-25)

The driver's run after iteration 35 (`.agent-loop/corpus/20261025-194611`) is
adopted. Gate: `PASS (874 PASS baselined, 0 regressions)`. Committed metrics:

```
PASS 875   DIFF 76   BUILDFAIL 393   HANG 0   EXITDIFF 2   REFUSED 6593
emission manifest: 1,346 emitted / 6,593 refused
DIFF inventory: 76 rows (2 fixable / 56 structural / 18 environmental)
difference ledger: PASS (agree=103 refuse=20 diverge=4)
```

The one transition is `test_builtins_integer_digits_reopen` (iteration 35); its
inventory row is removed. The baseline keeps its line order, so its diff is that
key. No emission changed in this iteration. M1 stands at **875 / 1,000**; M2 at
2 fixable rows (`test_at_exit_returns_proc`,
`test_send_setter_returns_method_value`).

### M2 iteration 37: `at_exit` answers the registered Proc (2026-10-25)

Crystal's `at_exit` answers nil; Ruby answers the Proc it registered, and the
test prints `v001.class`. The value is used only for `.class` (routed through
`sp_class_of`, whose generic name shim strips a Proc's type arguments and spells
`Proc`), so a full first-class-Proc model is not needed for this row. A
receiverless `at_exit` with a block now emits `sp_at_exit_register do … end`
(appended only when used), which registers the block with Crystal's `at_exit`
and returns it as a `Proc(T)` (`at_exit { block.call; nil }` keeps the return
type Nil).

Measured **+1 PASS, 0 regressions** (`test_at_exit_returns_proc` DIFF→PASS). The
manifest changed for 8 at_exit/warn programs; all were re-run — six baselined
PASSes stay PASS, `test_at_exit_hook_raises_and_exits` stays EXITDIFF. A Proc is
still not a first-class `SpValue` (documented follow-up).

### M2 iteration 38: the assignment-syntax setter value (2026-10-25)

`obj.x = v` answers `v` in Ruby, while the writer's own return value can be
anything; `obj.send(:x=, v)` instead keeps the writer's value. The P22u note
claimed the analyzer folds both into one node, but it does mark the
assignment-origin node: `call_is_setter_assign` is
`nt_attr_write(nt, id) && name_is_plain_setter(name)` (the C backend already
uses it). The Crystal emitter never consulted it.

`cr_emit_call` now wraps an assignment-origin plain setter whose RHS is
side-effect-free as `(<call>\n<rhs>)`, answering the argument; a recursion guard
avoids re-wrapping. `send`/`public_send`/`__send__` forms have no `attr_write`
marker and keep the writer's value. A call-valued RHS keeps the writer's value
(the argument would otherwise be evaluated twice) — documented follow-up.

Measured **+1 PASS, 0 regressions** (`test_send_setter_returns_method_value`
DIFF→PASS). The manifest changed for 31 programs; all were re-run in one subset
— the 11 baselined PASSes stay PASS, the 16 BUILDFAILs stay BUILDFAIL, and the
target is the only transition.

### M3 iteration 39: a scalar RHS to a multiple assignment (2026-10-25)

The buildfail survey over the 393 BUILDFAILs shows a long tail: the largest
first-error cluster is 5 programs and is not one cause (`undefined method '[]'
for Int64` covers scalar-RHS masgn, poly-RHS masgn and a runtime-helper type
expression). Ruby's `a, b = 1` treats the value as `[1]` — the first target takes
it, the rest are nil — while the emitter always wrote a Crystal destructuring
that indexes the scalar.

A broad fix (scalar + literal-array underfill + refusals) regressed **22
baselined PASSes**: the underfill path also fires on block-parameter
destructuring, which the analyzer lowers to a MultiWriteNode (`|(lo, hi)|`
emitted `lo = nil; hi = nil`). It was reverted. The landed slice is the
**scalar path only**: a non-array/poly/unknown RHS (Range included — no
`to_ary`) with fresh local targets emits one assignment per target.

Measured **+2 PASS, 0 regressions**: `test_multi_write_scalar_rhs`
BUILDFAIL→PASS and `test_hash_to_h_block_one_param` BUILDFAIL→PASS. The manifest
changed for exactly those three programs (the third, `test_massign_underfill_nil`,
keeps its own unrelated failure). Literal-array underfill and poly-RHS
destructuring need a runtime helper and a way to tell a real masgn from a
destructuring block parameter — documented follow-up.

### M3 iteration 40: Symbol ranges and `Symbol#succ` refused by name (2026-10-25)

The `undefined method 'succ' for Symbol` cluster (3 BUILDFAILs) is a **Crystal
capability limit**, not a lowering gap: Crystal 1.21 cannot create symbols at run
time ("You can't dynamically create symbols"; `String#to_sym`,
`String#to_symbol` and `Symbol.new` are all undefined). Ruby's `(:a..:e).to_a`
mints :b..:e and `Symbol#succ` mints :b, so neither can be represented. A
String-range-plus-`to_sym` lowering was prototyped and cannot compile for the
same reason.

A literal Symbol range receiver of an enumerating method (`to_a`, `each`, `map`,
`select`, `first`, `step`, …; `include?`/`cover?` keep the native path) is now
refused by name, as is `Symbol#succ` on a statically-Symbol receiver. A `succ`
refusal on POLY receivers was tried and **reverted**: it turned the baselined
PASS `test_yield_receiver_builtin_succ` into a refusal.

Measured: `test_symbol_range_enum` and `test_symbol_string_methods`
BUILDFAIL→**REFUSED** (honest named refusals, M3), `test_yield_receiver_builtin_succ`
stays PASS, `test_yield_receiver_builtin_succ_symbol` stays BUILDFAIL (it needs a
dynamic-symbol value model). The manifest changed for exactly the two refused
programs.

### M2 completion: the eighth full loop-owned corpus run (2026-10-26)

The driver's run after iteration 40 (`.agent-loop/corpus/20261025-222042`) is
adopted. Gate: `PASS (875 PASS baselined, 0 regressions)`. Committed metrics:

```
PASS 879   DIFF 74   BUILDFAIL 389   HANG 0   EXITDIFF 2   REFUSED 6595
emission manifest: unchanged (no emission change this iteration)
DIFF inventory: 74 rows (0 fixable / 56 structural / 18 environmental)
```

Six transitions since the seventh re-baseline: `test_at_exit_returns_proc`,
`test_send_setter_returns_method_value`, `test_multi_write_scalar_rhs` and
`test_hash_to_h_block_one_param` DIFF/BUILDFAIL→PASS; `test_symbol_range_enum`
and `test_symbol_string_methods` BUILDFAIL→REFUSED. The inventory rows for the
two fixed DIFFs are removed, leaving zero `fixable` rows — **M2 is complete**.
No source changed in this iteration. M1 stands at **879 / 1,000** and M3 at
**389 BUILDFAIL**; the buildfail survey's largest first-error cluster is 4
programs and 306 of the 389 are singletons, so M3 proceeds rung by rung.

### M3 iteration 42: `Array#to_h` element validation (2026-10-26)

The stdlib `Enumerable#to_h` cluster failed with
`undefined method '[]' for Int64` at `Enumerable.element_type(self)[0]`: Crystal
indexes the static element type, so a heterogeneous pair array does not compile,
while a typed array of arrays silently drops extra elements. Ruby validates each
element instead (TypeError for a non-array with the element's class and index;
ArgumentError for a non-pair with the expected/actual length).

Array and runtime-typed receivers of `to_h` now emit `sp_to_h` (appended only
when used): the Array arm validates and boxes into `Hash(SpValue, SpValue)` (the
emitted Hash inspect override renders Ruby's `{a: 1}` form), and the poly arm
dispatches explicitly — `case v = recv; when Array then sp_to_h(v); when SpValue
then sp_to_h(v); else v.to_h` — so a user object's own `to_h` still wins. A
runtime `class TypeError < Exception` ships with the helper (Crystal has none).

Measured **+5 PASS, 0 regressions**: `test_array_to_h_boxed_element_errors`,
`test_array_to_h_pair_check`, `test_array_to_h_user_class_slot`,
`test_hash_to_h_block_one_param` BUILDFAIL→PASS and
`test_array_to_h_nonarray_elements` REFUSED→PASS. The 12-program manifest subset
holds 11 PASS; the six baselined PASSes stay PASS.

Also recorded then reverted: the old note's "parenthesize a block-call receiver"
batch. It parses, but `test_issue_3235` then DIFFs (`-0.0` vs `0.0`) and
`test_string_range_walk_upto` HANGs on a `"a".."zzz"` walk — the existing
`cr_node_is_blockcall` comment's caution was correct.

### M3 iteration 43: two measured refusals (2026-10-26)

Two "cheap-looking" M3 rungs were measured and rejected rather than shipped:

- **Parenthesizing block-call receivers before a postfix** (`a.map { … }.first`)
  makes `test_issue_3235` parse, but it then DIFFs: Ruby 4.0's
  `Float#round(ndigits)` is decimal/dtoa-style (`(-0.0001).round(2)` is `0.0`
  but `(-0.04).round(1)` is `-0.0`), while Crystal's `.round(n)` answers `-0.0`
  for both. A build error must not become a silently wrong answer; the previous
  `cr_node_is_blockcall` decision stands. `test_string_range_walk_upto` HANGs
  once it parses (`"a".."zzz"`), needing the long String-range walk instead.
- **Array-underfill masgn with an `rn > 0` gate** (excluding the synthetic
  empty-array value the analyzer gives destructuring block parameters — the
  shape that regressed 22 PASSes at iteration 39) changes only two programs and
  moves neither: `test_massign_underfill_nil` still fails on its
  `a, *b, c = [...]` splat, `test_multi_assign_array_underfill` is the
  nil-extension DIFF.

Both are recorded in `BLOCKERS.md` with their real unblocks (a Crystal port of
CRuby's decimal round; splat masgn lowering). No source changed in this
iteration.

### M3 iteration 44: `ARGF.gets` nilability and `readlines` (2026-10-26)

Crystal's `ARGF.gets` answers `String?`, so a program that reads a line as a
whole (`ARGF.gets.size`, `long[0]`) failed to build; Ruby only reaches those
calls when the line is non-nil. `cr_maybe_missing` now recognises a no-argument
`gets` (like a missing index read), so `line = gets` is declared `String?`
exactly when every later read is nil-safe, and a nil-intolerant no-argument
`gets` on a bare call, `ARGF` or `STDIN` emits `.not_nil!`. `ARGF.readlines`,
absent from Crystal's `ARGF`, emits `ARGF.gets_to_end.lines` (Ruby's readlines
is chomped, which is `String#lines`).

Measured **+1 PASS, 0 regressions** (`test_argf_reads_whole_lines` BUILDFAIL→PASS;
the 9000/16384-byte sidecar lines come back whole). The manifest changed for
exactly that program; a 20-file ARGF/gets/readlines subset shows the target as
the only transition (`test_file_read_to_eof` stays PASS, the 18 REFUSEDs stay
REFUSED).

### M3 iteration 45: Struct `values_at`, `dig`, NameError (2026-10-26)

The per-class Struct surface was missing `values_at` and `dig`, and its `[]`
raised IndexError for an unknown member NAME where Ruby raises NameError.
`values_at` with no arguments now emits `([] of SpValue)`; a Symbol/String
argument list emits `raise TypeError` (Ruby: "no implicit conversion of Symbol
into Integer"). `dig(key)` emits the bracketed member read with a bare
`rescue nil`, because Ruby's Struct#dig answers nil for a missing or
out-of-range member while `[]` raises. Unknown-member arms in `[]`/`[]=` raise a
runtime `class NameError < Exception` (appended once per program — Crystal has
none).

Measured **+2 PASS, 0 regressions**: `test_struct_member_dynamic_key` and
`test_struct_dig_missing_key` BUILDFAIL→PASS. A 36-program struct/boxed subset
holds 14 PASS / 2 DIFF / 20 BUILDFAIL with those two as the only transitions.
An earlier revision set the NameError flag only in the `dig` arm and regressed
three baselined PASSes with "undefined constant NameError"; the flag is now set
where the struct index methods are emitted.

### M3 iteration 46: variadic `Struct#dig` (2026-10-26)

The one-key `dig` arm (iteration 45) now accepts the variadic form. Ruby's
`Struct#dig(key, *rest)` reads the member like `self[key]` and digs further keys
into the member's value; a missing member, an out-of-range position or a nil
intermediate answers nil. The emitter writes the bracketed chain
`recv[k1][k2]…` inside `(begin … rescue nil end)`, so every miss is swallowed.

Measured **+1 PASS**: `test_struct_dig` BUILDFAIL→PASS (member dig by
symbol/string/int and nested hash dig). The manifest changed for exactly that
one program; the 3-file struct-dig subset holds 3 PASS (the two iteration-45
gains included).

Also re-probed this iteration: the `Hash(…)#[]=` key/value mismatch cluster is
not visible at the user store arm — the error comes from
`sp_hash_store_any`'s generic branch, and a static key-family test does not fire
(`h2[:b] = 2` reports `Hash(String,Int64)`). It remains the poly-hash
representation seam.

### M3 re-baseline: the ninth full loop-owned corpus run (2026-10-26)

The driver's run after iteration 5 of the restarted loop
(`.agent-loop/corpus/20261026-112922`) is adopted. Gate:
`PASS (879 PASS baselined, 0 regressions)`. Committed metrics:

```
PASS 887   DIFF 74   BUILDFAIL 382   HANG 0   EXITDIFF 2   REFUSED 6594
emission manifest: 1,345 emitted / 6,594 refused
DIFF inventory: 74 rows (0 fixable / 56 structural / 18 environmental)
difference ledger: PASS (agree=103 refuse=20 diverge=4)
```

The eight transitions are the driver-restart rungs: `to_h` validation (4
BUILDFAIL + 1 REFUSED→PASS), ARGF `gets`/`readlines` (1), the Struct surface
(2) and variadic Struct#dig (1). The baseline keeps its line order, so its diff
is exactly those eight keys. No emission changed in this iteration. **M2 is
complete; every remaining DIFF row is structural or environmental.** M1 stands
at **887 / 1,000**; M3 at 382 BUILDFAILs.

### M3 iteration 48: poly-hash store and `filter` probes (2026-10-26)

Two clusters were probed and neither lands alone. The emitted poly-hash store
`sp_hash_store_any(h, k, v)` fails inside the helper's generic branch when the
concrete literal hash cannot take the key/value. Instrumentation shows the
store has already widened the receiver's analyzer kind to `TY_POLY_POLY_HASH`,
so the literal's key/value family is invisible at the store; a refusal (or a
widening) must read the local's first write (the hash literal) and check
`cr_recv_pin_kind != 2`. The `filter`→`select` rename is correct, but each
affected program then hits the next seam (a 2-parameter block over a poly pair
array; a blockless `map` on a poly receiver), so it was reverted rather than
shipped as churn. Both unblocks are recorded in the experiment note.

### M3 iteration 49: refusing poly-hash stores by literal family (2026-10-26)

The poly-hash store (`h[k] = v` lowered to `sp_hash_store_any`) fails inside the
helper's generic branch when the concrete literal hash cannot take the key/value.
The store's analyzer kind is already `TY_POLY_POLY_HASH`, so the literal's family
is recovered from the local's **only** write: `cr_local_hash_literal` +
`cr_hash_literal_families` classify the assoc nodes as int/float/string/symbol,
and the store is refused by name when the key or value family differs and the
receiver is not a pre-pass-boxed `Hash(SpValue, SpValue)`
(`cr_recv_pin_kind != 2`). A boxed hash takes the helper fine.

Measured: `test_hash_mixed_key_writes` and `test_hash_poly_value_local`
BUILDFAIL→**REFUSED** with reasons that name the mixed key/value; the manifest
changed for exactly those two programs. Stores through a poly value read or a
parameter (`test_hash_store_boxed_returns`) are not covered by the local scan and
stay BUILDFAIL until the P22 poly-hash rung.

### M3 iteration 50: qualified class names (2026-10-26)

A class that shares its Ruby name with another one is qualified by the analyzer
as `<salt>_<path>__<Name>` (`_Foo__Mutex` for `Foo::Mutex` beside a top-level
`Foo__Mutex`). A leading underscore is not a legal Crystal constant, so the
declaration did not parse at all (`undefined constant Foo::_Foo__Mutex`).
`cr_class_type_name` spells the qualified name `Sp<name>` and, for a class
emitted at the **top level** whose Ruby name was a path, puts the path back as a
prefix (`class Foo::Sp_Foo__Mutex`), which matches the analyzer's `Foo::...`
reads. `cr_emit_class` now carries its emission depth (0 from the top-level
passes, `depth + 1` for the recursive nested-class call) so a class lexically
inside a module keeps the bare mapped name (`module Bar` / `class Sp_Bar__Mutex`)
instead of doubling the path. Applied to the class header, the generated `==`
signature, `sp_box`/`sp_box_send`, the constant-path leaf and bare constant reads.

Measured: `test_class_named_like_native_class` BUILDFAIL→**PASS** (the builtin
`Mutex#synchronize` tail already worked); the emission manifest changed for
exactly that program. M3: 380 → 379 expected.

### M3 iteration 51: a multi-line conditional as a `return` value (2026-10-26)

`return a ? b : c` (and `return (if … end)`) emitted the value as a bare
multi-line `if` after `return`; Crystal parses that as the modifier form
`return if cond`, so the branches lost their owner and the file ended one `end`
too deep ("expecting token 'EOF', not 'end'"). `cr_emit_ctl_value` now wraps an
if/unless/case value in parentheses, which is one expression again. `next` and
`break` use the same emitter. The block-chain closers were counted and were
already balanced; only the conditional was wrong.

Measured: `test_gc_roots_beyond_array` BUILDFAIL→**DIFF**, and the generated
stdout is byte-identical to the pinned `.expected`. The DIFF is the oracle:
live CRuby 4.0.6 raises `SystemStackError` at the depth-7000 case (the `.expected`
was pinned on a Ruby with a deeper main-thread stack), so the disposition is
environmental and waits for the next full-corpus adoption to enter the inventory.
The emission manifest changed for exactly that program. M3: 379 → 378 expected.

### M3 iteration 52: triaging the build-timeout "regression" (2026-10-26)

The driver's full run `20261026-141351` reported 22 baselined PASSes as
BUILDTIMEOUT (plus the two DIFFs `test_float_to_s_fixed_1e15` and
`test_format_binary`). None of those programs' emitted code changed in
iterations 49–51 (the manifests moved exactly 4 programs, all intended), the
timeout build logs are empty (killed at the corpus runner's 300 s cap), and the
host was at load 28 on 24 cores while 16 cold-cache release builds ran.

Re-running just those 24 programs with 4 jobs and a 1200 s cap recovered
**22 PASS + the same 2 DIFF**, so the run is invalid as a baseline and
`test/crystal_corpus_baseline.txt` was left untouched. True state after the last
three iterations: **PASS 888, DIFF 75, BUILDFAIL 378, REFUSED 6596**, pending a
clean full run to adopt it and to enter the `gc_roots` oracle-drift row.

### M3 iteration 53: nil holes in array stores (2026-10-26)

`a = ["x"]; a[3] = "y"` is `["x", nil, nil, "y"]` in Ruby, but Crystal's
`Array(String)` cannot hold nil and its `[]=` raises. `cr_scan_gap_arrays` marks
a local whose only write is a non-empty literal array with a concrete element
type, which is stored at a literal index past the literal's length, and whose
every read tolerates nil (print/inspect, the collection methods whose answers are
not fed to a concrete operation, and a `[]` read only in a print or a discarded
position). Such a local is emitted `Array(T?)` (`[ ... ] of T?`), the store goes
through `sp_arr_gap_store` (grow with nil, negative index from the end, raise
below `-len`), and the helper is appended only when used. Anything else keeps the
concrete element type, so a nil can never leak into an arithmetic or typed call.

Measured: `test_array_gap_is_nil` DIFF→**PASS**. The manifest changed for exactly
three programs: this one, plus `test_array_index_gap` and
`test_int_array_foreign_values`, which stay BUILDFAIL when re-run (no PASS
regression). Expected corpus PASS 889 once a clean full run is adopted; the row
`test_array_gap_is_nil / crash:oob / structural` leaves the inventory at that
adoption. `test_zip_block_nil_elem` stores into a non-literal binding
(`s.bytes`), which the literal-length proof does not cover — next rung.

### M3 iteration 54: nil holes for call-bound arrays (2026-10-26)

Iteration 53 widened literal arrays. `test_zip_block_nil_elem` also stores past
the end of arrays bound from a call (`a = s.bytes`), where the length is unknown
and Crystal's element type may be narrower than the analyzer's Ruby kind
(`String#bytes` is `Array(UInt8)`). `cr_scan_gap_arrays` therefore marks a
call-bound array local for any positive literal store index, and its binding is
emitted `name = sp_nilable(<expr>)` — a generic
`Array(T) -> Array(T?)` conversion that keeps Crystal's concrete element type and
adds only the nil arm (appended only when used). The nil-tolerant use scan from
iteration 53 still gates it; it now also accepts a read handed to `zip`/`zip?`,
which is exactly the partner-array shape (a literal `b = [1.5]` was being
rejected on that path).

Measured: `test_zip_block_nil_elem` DIFF→**PASS**. The manifest changed for
exactly three programs: this one, `test_issue_2946` (PASS, re-run PASS) and
`test_nil_narrowing_flag_window` (BUILDFAIL, re-run BUILDFAIL). The
iteration-53 programs keep their statuses. Expected corpus PASS 890.

### M3 iteration 55: real multiple assignment vs parameter, literal splat (2026-10-26)

The synthetic `MultiWriteNode` a destructured parameter lowers to has an ordinary
`StatementsNode` parent, so iteration 39's broad underfill rewrite could not tell
it apart and regressed 22 PASSes. `cr_masgn_real` now also recognises the lowered
form by its RHS: a parameter destructuring's value is the synthesized
`__destr_<n>_<k>` local and its `node_line` is 0. Only real assignments take the
new path.

A real assignment with an array **literal** RHS now has exact underfill/splat
semantics: the literal is evaluated once into a temp, each pre target reads its
element (nil past the length), the splat takes `max(len - post, pre) ..` as a
slice, and post targets read from that same split — CRuby's rule, probed for
`a, *b, c = [1]` and `w, *x, y, z = [1, 2]`. Locals and ivars are targets; an
empty literal nils the fixed targets and is refused with a splat (no element
type). A real splat whose RHS is not a literal was previously emitted as only
the pre-splat targets — rest and post targets were **silently dropped** — and is
now refused by name ("the split is only known at run time").

Measured: `test_massign_underfill_nil` and `test_massign_nil_underflow`
BUILDFAIL→**PASS**; `test_destructure_splat_underflow` and
`test_local_read_before_widen` BUILDFAIL→**REFUSED**. Manifest changed for 7
programs (1,343→1,341 emitted, 6,596→6,598 refused); the two baselined PASSes
among them and all 5 PASSes of the 23-file block-parameter subset stayed PASS.
Expected corpus: PASS 892, DIFF 73, BUILDFAIL 374, REFUSED 6,598.

### M3 iteration 56: refusing recursive block expansion (2026-10-26)

A self-recursive method that yields and forwards a block which itself yields
(`gen(n - 1) { |x| yield x }`) makes Crystal's compiler inline that block at the
recursive call site forever (`recursive block expansion`, `call.cr:454`). The
analyzer already marks the method `Scope.is_lowered_yield` (the C backend passes
the block as a proc); the Crystal backend emits a literal `yield`, so there is no
finite form. `cr_emit_call` now refuses a bare call to the current method when
the callee is `is_lowered_yield` and the passed block's body contains a
`YieldNode` (`cr_node_has_kind`). Entry calls with non-yielding blocks, and
non-yielding recursive methods, are untouched.

Measured: `test_lowered_block_given`, `test_lowered_yield_block_value_types` and
`test_recursive_implicit_yield_value` BUILDFAIL→**REFUSED** with that reason. The
manifest changed for exactly those three programs (1,341→1,338 emitted,
6,598→6,601 refused). Expected corpus: PASS 892, DIFF 73, BUILDFAIL **371**,
REFUSED 6,601. Mutual recursion through yielding blocks is still uncovered; no
corpus instance.

### M3 iteration 57: the tenth full loop-owned corpus run (2026-10-26)

The driver's run after iteration 15 (`.agent-loop/corpus/20261026-170539`) is
adopted. Gate: `PASS (887 PASS baselined, 0 regressions)`. Committed metrics:

```
PASS 892   DIFF 73   BUILDFAIL 371   EXITDIFF 2   REFUSED 6,601
emission manifest: unchanged (no emission change this iteration)
DIFF inventory: 73 rows (0 fixable / 54 structural / 19 environmental)
```

Eight transitions since the ninth re-baseline, all from iterations 49–56:
`test_class_named_like_native_class`, `test_massign_underfill_nil` and
`test_massign_nil_underflow` BUILDFAIL→PASS; `test_array_gap_is_nil` and
`test_zip_block_nil_elem` DIFF→PASS; `test_hash_mixed_key_writes`,
`test_hash_poly_value_local`, `test_destructure_splat_underflow`,
`test_local_read_before_widen`, `test_lowered_block_given`,
`test_lowered_yield_block_value_types` and `test_recursive_implicit_yield_value`
BUILDFAIL→REFUSED; `test_gc_roots_beyond_array` BUILDFAIL→DIFF (the oracle
raises `SystemStackError` at depth 7000 where the pinned `.expected` has the full
answer). The two fixed DIFF rows are removed and the `gc_roots` row is added as
`oracle-drift / environmental`. M1 stands at **892 / 1,000** and M3 at **371
BUILDFAIL**.

### M3 iteration 58: multiple assignment from a non-literal value (2026-10-26)

A real multiple assignment whose RHS is not an array literal (`a, b, c =
s([10, 20])`) took Crystal's tuple destructuring, which raises when the array is
shorter than the target list. It is now split at run time: the RHS is evaluated
once into a temp and each target reads through `sp_masgn_at`, whose Tuple and
Array overloads answer `[i]?` (nil past the end) and whose scalar overload is
Ruby's "a non-array RHS is one element, the rest nil". A target whose every read
tolerates nil (the `cr_gap_read_ok` scan, now also accepting a read inside an
array literal handed to a print) keeps the `T?`; one used concretely takes
`.not_nil!`, raising where the whole destructuring raises today. Fresh locals
only. The Tuple overload is load-bearing: `IO.pipe` emits a Crystal Tuple, and
without it three baselined PASSes regressed (caught by the manifest and the
19-program subset).

Measured: `test_multi_assign_array_underfill` DIFF→**PASS**;
`test_multi_assign_poly_rhs` BUILDFAIL→**PASS**. Manifest changed for 19
programs (12 PASS now, 7 still BUILDFAIL as in the baseline). Expected corpus:
PASS 894, DIFF 72, BUILDFAIL 370, REFUSED 6,601.

Also probed and reverted: a `sp_str_plus` helper for the 4-program
`String#+`-with-a-union cluster. It fixed the union case but exposed the next
seam (missing-key poly-hash reads) and left the operator-write (`out += v`) and
nilable-returning-method cases failing — no PASS, one new DIFF.

### M3 iteration 59: `out += v` with a union operand (2026-10-26)

The `String#+`-with-a-union cluster's first seam is the operator write. In
`test_issue_2875`, `out += sym` on a String local with `sym : Int64 | String`
emits a Crystal `String#+(Int64 | String)`, a compile error even though every
value used is a String. `NK_LocalVariableOperatorWriteNode` now emits
`out = sp_str_plus(out, sym)` for `+=` on a `TY_STRING` local with a non-String
operand. `sp_str_plus` concatenates a String (or its SpStr form) and raises
Ruby's TypeError — with Ruby's text for nil/Integer/Float/Symbol/Bool — for
anything else; a `TypeError < Exception` class is emitted with it because
Crystal has none. Both are appended only when used.

Measured: `test_issue_2875` BUILDFAIL→**PASS**; the manifest changed for exactly
that program. The `+` call-site seam stays unlanded on purpose — it builds
`test_concat_print_poly_unbox` only up to the next seam (missing-key poly-hash
reads raise KeyError where Ruby answers nil), turning a BUILDFAIL into a DIFF for
no PASS. Expected corpus: PASS 895, DIFF 72, BUILDFAIL 369, REFUSED 6,601.

### M3 iteration 60: String `+` call site and nil-tested narrowing (2026-10-26)

The `String#+`-with-a-union cluster's second seam is the call site: the `+=`
helper is now used for any `+` on a String receiver whose operand is not
statically a String/SpStr, or is a method call (a nilable ivar behind an
untyped-return method emits `String?` although the analyzer types the call
String). The helper concatenates a String/SpStr and raises Ruby's TypeError
otherwise.

Landing it exposed `test_concat_print_poly_unbox`'s next seam: `raw =
node["text"]` inside `text = raw.nil? ? "" : raw` raised KeyError for a missing
key where Ruby answers nil. `cr_scan_nil_uses` now treats a read of `x` in the
non-nil branch of a nil test (`x.nil? ? a : x`, `if x`, `unless x.nil?`) as a
safe use. The first cut double-counted reads the plain scan already marks safe
(`x.to_s`, `p x`, `x || d`), which made `safe > reads` and declared a nilable
local concrete; `test_array_get_index_ranges` regressed PASS→DIFF and the
narrowing now skips an already-safe position.

Measured: `test_concat_print_poly_unbox`, `test_gc_grandparent_ivar_scan` and
`test_i1041` BUILDFAIL→**PASS**. The manifest changed for 63 programs; all were
re-run (45 baselined PASSes stay PASS, 4 DIFFs stay DIFF, the rest BUILDFAIL).
Expected corpus: PASS 898, DIFF 72, BUILDFAIL 366, REFUSED 6,601.

### M3 iteration 61: reopened classes emit their own body (2026-10-26)

A class or module written a second time (`module NS; class Base; def
self.transaction; ...`) emitted the FIRST body again: the analyzer keeps one
ClassInfo whose `def_node` is the first ClassNode, and `cr_emit_class` always
walked that body, so methods added by the reopening were silently dropped
("undefined method 'transaction' for NS::Base.class"). `cr_emit_class` now takes
the node being emitted (`-1` for the Struct `ConstantWrite` path) and walks its
body; Pass 1 calls it once per ClassNode/ModuleNode and the nested-class
recursion passes the nested node, so each reopening contributes its own methods.
Class-wide pieces (ivars, readers/writers, synthesized initialize, box helpers)
still come from the ClassInfo.

Measured: `test_class_reopen_replaces_methods`,
`test_module_nested_reopen_yield`, `test_module_reopen_cmeth_redefine` and
`test_yield_into_local_divergent` BUILDFAIL→**PASS**;
`test_cvar_in_reopened_module` and `test_nested_module_singleton_name`
BUILDFAIL→REFUSED. Manifest changed for 8 programs (all BUILDFAIL). Expected
corpus: PASS 902, DIFF 72, BUILDFAIL 360, REFUSED 6,603.

### M3 iteration 62: the eleventh full loop-owned corpus run (2026-10-26)

The driver's run after iteration 20 (`.agent-loop/corpus/20261026-194838`) is
adopted. Gate: `PASS (892 PASS baselined, 0 regressions)`. Committed metrics:

```
PASS 902   DIFF 72   BUILDFAIL 360   EXITDIFF 2   REFUSED 6,603
emission manifest: unchanged (no emission change this iteration)
DIFF inventory: 72 rows (0 fixable / 53 structural / 19 environmental)
```

Twelve transitions since the 892 baseline, all from iterations 58–61:
`test_multi_assign_array_underfill` DIFF→PASS; `test_multi_assign_poly_rhs`,
`test_issue_2875`, `test_concat_print_poly_unbox`,
`test_gc_grandparent_ivar_scan`, `test_i1041`,
`test_class_reopen_replaces_methods`, `test_module_nested_reopen_yield`,
`test_module_reopen_cmeth_redefine` and `test_yield_into_local_divergent`
BUILDFAIL→PASS; `test_cvar_in_reopened_module` and
`test_nested_module_singleton_name` BUILDFAIL→REFUSED. The fixed DIFF row is
removed from the inventory. M1 stands at **902 / 1,000** and M3 at **360
BUILDFAIL**.

### M3 iteration 63: poly-hash stores and union method names triaged (2026-10-26)

Two survey clusters were traced to the poly/union boundary and parked rather
than half-fixed. (1) A store or `merge!` of a foreign key/value into a concrete
hash through a parameter (`def m(h) = h.merge!({"z" => :s})` called with an
Int-valued hash) needs Ruby's mixed-K/mixed-V Hash; the parameter is specialized
per call site, so the emitter sees only a poly hash and the helper is
instantiated with the concrete K/V, where Crystal rejects the foreign value. The
concrete-looking variant — an ivar `@items = {}` with one stored value class
emitted `Hash(String, Item)` — was prototyped and reverted: the analyzer types
that hash `TY_STR_POLY_HASH`, and resolving the value class needs the LOCAL
wedge's first-store AST scan applied to the ivar pin. (2) A call on a poly
receiver whose arms spell a method differently (`Hash#each_pair` vs a user
`each_pair`, `Array#filter` vs a user `filter`) cannot be renamed; it needs the
boxed dispatch (`CR_POLY_DISPATCH`). No source change; both are in `BLOCKERS.md`
with unblock experiments.

### M3 iteration 64: mutable-String stores and Struct dispatch arms triaged (2026-10-26)

Two more survey clusters were measured and parked. (1) `g[0][c] = "*"` with
`g = ["abc"].map(&:dup)` emits the poly store helper on a plain Crystal String:
`SpStr` already has `[]=` and is a reference, but `String#dup` emits a String and
`map(&:dup)` is not tracked as `Array(SpStr)`, and `SpStr#[]=` lacks Ruby's
`index N out of string` error. (2) A Struct's `sp_box_send` arms include
analyzer-synthesized methods (`each`, `each_pair`, `each_with_index`,
`__enum_to_a`, `__to_enum_each`) that the emitter never writes; skipping the arms
for Structs builds both programs but they DIFF on the implicit alloc-site model,
so it is not a corpus gain and was reverted. Both are in `BLOCKERS.md` with
unblock experiments.

### M3 iteration 65: KeyError#key and Ruby's key-not-found message (2026-10-26)

Crystal's KeyError carries neither the missing key nor Ruby's message, but both
are known where the miss is raised. A one-argument `Hash#fetch(scalar_key)` now
emits `sp_hash_fetch`, which raises a `KeyError` constructed with Ruby's
`key not found: <inspect>` text and the key stored in a reopened `KeyError`
(`sp_key`, plus a `key` reader); the boxed `Hash(SpValue, SpValue)` form of the
empty-literal pin has its own overload that takes the raw scalar key and boxes
it for the lookup. One-argument `ENV.fetch(key)` routes to `sp_env_fetch`, which
raises the same error (Ruby's ENV message is identical). The reopen and helpers
are appended only when used, and a non-scalar key keeps the plain `h[key]`
read.

Measured: `test_empty_hash_key_context` and `test_issue_3027`
BUILDFAIL→**PASS**. The manifest changed for 6 programs; the already-PASS
`test_hash_fetch_keyerror` stays PASS and the other three stay BUILDFAIL.
Expected corpus: PASS 904, DIFF 72, BUILDFAIL 358, REFUSED 6,603.

### M3 iteration 66: IO#gets keeps its terminator (2026-10-26)

Crystal's `IO#gets(chomp = true)` strips the line's terminator while Ruby's keeps
it, and `IO#readlines` has no Crystal IO method at all. `f.gets` on an IO
receiver now emits `f.gets(chomp: false)` in every position, with `.not_nil!`
appended in a nil-intolerant one (`f.gets.size` — the same failure Ruby gives on
a nil read, and it keeps the concrete result type); a nil-tolerant `p f.gets`
still prints nil. `f.readlines` emits `f.each_line(chomp: false).to_a`. `gets`
also joins `[]`/`min`/`max` as a call that receives the enclosing print's
`nil_ok` flag, and that flag is captured before `cr_emit_recv` (which clears it
for the receiver) — without that, every printed `gets` carried a `.not_nil!` and
crashed at EOF.

Measured: `test_io_gets_long_line` BUILDFAIL→**PASS**; the manifest changed for
exactly that program. Expected corpus: PASS 905, DIFF 72, BUILDFAIL 357, REFUSED
6,603.

### M3 iteration 67: the twelfth full loop-owned corpus run (2026-10-26)

The driver's run after iteration 25 (`.agent-loop/corpus/20261026-225038`) is
adopted. Gate: `PASS (902 PASS baselined, 0 regressions)`. Committed metrics:

```
PASS 905   DIFF 72   BUILDFAIL 357   EXITDIFF 2   REFUSED 6,603
emission manifest: unchanged (no emission change this iteration)
DIFF inventory: 72 rows (0 fixable / 53 structural / 19 environmental)
```

Three transitions since the 902 baseline, all BUILDFAIL→PASS from iterations
65–66: `test_empty_hash_key_context` and `test_issue_3027` (KeyError#key and
Ruby's key-not-found message) and `test_io_gets_long_line` (IO#gets keeps its
terminator; readlines). No inventory row changed. M1 stands at **905 / 1,000**
and M3 at **357 BUILDFAIL**.

### M3 iteration 68: nilable receiver slots assert where Ruby would fail (2026-10-26)

The analyzer types some reads concretely while the emitted slot is nilable: an
ivar the class never assigns in an initialize (declared `T?`), and a local bound
to Crystal's nilable `String#match`/`gets`/`fetch`. In a receiver position that
would fail on nil in Ruby, `cr_emit_recv` now appends `.not_nil!` — it captures
the position's `nil_ok` before `cr_emit_expr` clears it, and consults
`nilable_ivars` (recorded during the class declaration) and `nilable_locals`
(recorded at the first binding). A nil-tolerant read (`p x`, `x.nil?`, `x&.m`)
is untouched; the safe-navigation path now marks its receiver nil-tolerant,
without which `test_safe_nav_typed_receiver` regressed PASS→DIFF (caught by the
changed subset, fixed in the iteration).

Measured: `test_forward_call_param_type_inference` and
`test_regexp_match_data` BUILDFAIL→**PASS**. Manifest changed for 13 programs
(7 baselined PASSes stay PASS, 4 BUILDFAIL). Expected corpus: PASS 907, DIFF 72,
BUILDFAIL 355, REFUSED 6,603.

### M3 iteration 69: the union `sub`/`split` cluster triaged (2026-10-27)

A runtime dispatch helper (`sp_str_send2`: String and SpStr arms perform the
call, anything else raises Ruby's NoMethodError) was prototyped for
`sub`/`split` on a poly receiver and reverted: the two failing programs
(`test_boxed_split_regexp_limit`, `test_poly_recv_string_shortcut_beside_class_method`)
have a String analyzer type while the EMITTED type is a union, because the
receiver is a mixed-literal index read (`[+"a1b", 1][0]`); keying on the
analyzer type never selects the helper. `test_cmp_two_elem_reads` (whose
`e.message.sub` receiver is nilable) became a DIFF only because it then crashes
inside Crystal's own `time.cr` — unrelated. The cluster needs an emitted-union
fact; parked in `BLOCKERS.md`. No source change.

### M3 iteration 70: Struct dispatch arms for emitted methods and readers (2026-10-27)

The `sp_box_send` arm set collected every instance-method scope, including a
Struct's analyzer-synthesized `each`/`each_pair`/`each_with_index` (the emitter
writes only the documented Struct surface) and every `__`-prefixed helper — arms
whose bodies do not compile even though nothing dispatches through them.
`cr_emit_sp_box_send_overload` now skips the `__` names and, for a Struct, those
three synthesized iterators; it also adds arms for `attr_*`/Struct READERS
(`ClassInfo.readers`, up the parent chain), which are emitted as zero-argument
methods but are not DefNode scopes. The readers were the missing half:
`first_record(left).sp_send("name")` previously fell to the generic
"undefined method" fallback at run time.

Measured: `test_implicit_alloc_site_escape_layout` and
`test_implicit_alloc_site_store_specialization` BUILDFAIL→**PASS**. Manifest
changed for 140 programs (every class with readers gains arms); all re-run — 83
baselined PASSes stay PASS, 5 DIFFs stay DIFF, only the 2 targets transition.
Expected corpus: PASS 909, DIFF 72, BUILDFAIL 353, REFUSED 6,603.

### M3 iteration 71: a wrong-arity user call raises at run time (2026-10-27)

CRuby raises `ArgumentError` at run time when a call omits a required argument,
while Crystal rejects the call at compile time. The generic user-call path now
resolves the callee (with `cr_callee_scope_of_node`, which also reaches a class
method like `M.run!`) and, for a call with no keywords to a plain
required-parameter method with too few arguments, emits Ruby's
`raise ArgumentError.new("wrong number of arguments (given N, expected M)")`.
Calls in dead code keep the raise un-executed, matching CRuby; a method with
optionals or a rest parameter is not claimed.

Measured: `test_missing_positional_arg_warns` BUILDFAIL→**PASS**; the manifest
changed for exactly that program. Expected corpus: PASS 910, DIFF 72,
BUILDFAIL 352, REFUSED 6,603.

### M3 iteration 72: the thirteenth full loop-owned corpus run (2026-10-27)

The driver's run after iteration 30 (`.agent-loop/corpus/20261027-014856`) is
adopted. Gate: `PASS (905 PASS baselined, 0 regressions)`. Committed metrics:

```
PASS 910   DIFF 72   BUILDFAIL 352   EXITDIFF 2   REFUSED 6,603
emission manifest: unchanged (no emission change this iteration)
DIFF inventory: 72 rows (0 fixable / 53 structural / 19 environmental)
```

Five transitions since the 905 baseline, all BUILDFAIL→PASS from iterations
68–71: `test_forward_call_param_type_inference` and `test_regexp_match_data`
(nilable receiver assertions), `test_implicit_alloc_site_escape_layout` and
`test_implicit_alloc_site_store_specialization` (Struct dispatch arms for
emitted methods and readers), and `test_missing_positional_arg_warns`
(run-time wrong-arity ArgumentError). No inventory row changed. M1 stands at
**910 / 1,000** and M3 at **352 BUILDFAIL**.

### M3 iteration 73: blockless `step` on a poly/union receiver (2026-10-27)

Ruby's `step` means different things per receiver arm: a Range takes the STEP
(`(1..10).step(3)`), an Integer/Float takes a LIMIT and an optional step
(`5.step(10, 3)`), and Crystal's `Int#step` takes no argument at all. A blockless
`step` whose receiver is poly/unknown or "union-emitted" now goes through
`sp_step1`/`sp_step2` (Range/Int/Float overloads plus a NoMethodError fallback
with Ruby's text; a zero step raises Ruby's `step can't be 0`, while a negative
Range step keeps Crystal's empty answer, which matches Ruby). The new
`cr_value_emitted_union` fact recognises the union that an element read of a
MIXED array literal emits (`[(1..10), 5][0]`), tracked per local in
`union_locals` — the analyzer's single TyKind cannot see it. `class
NoMethodError < Exception` is emitted with the helpers.

Measured: `test_boxed_range_step` BUILDFAIL→**PASS**. The manifest changed for
two programs; the other (`test_boxed_endless_float_step`) stays BUILDFAIL — it
also needs the BLOCK form and `Enumerator#next`. Expected corpus: PASS 911,
DIFF 72, BUILDFAIL 351, REFUSED 6,603.

### M3 iteration 74: a lazy step for endless ranges, blocks and `.next` (2026-10-27)

The Array-answering `sp_step1`/`sp_step2` helpers cannot serve a BLOCK form (the
walk must not materialize), an endless Range (materializing never finishes), or a
result later used as `receiver.next` (an Array has no `next`). A lazy
`sp_step1_i`/`sp_step2_i` family returns Crystal's Iterator, and the emitter picks
it for the block form (`.each` + the block, so `break` stops an endless walk),
for a local later `.next`ed (`cr_name_uses_next`), and for a step read from an
endless source (`endless_sources` marks a local bound to an array literal holding
a beginless/endless Range). A mixed-literal element `(1.5..)` is a
ParenthesesNode whose body is a StatementsNode, so the range check unwraps with
`cr_single_expr`; without that the endless source was missed and the Array helper
hung.

Measured: `test_boxed_endless_float_step` BUILDFAIL→**PASS** (and
`test_boxed_range_step` keeps PASS with unchanged emission — its mixed literal has
no endless range, so it keeps the Array form that prints/`map`s like Ruby's
Enumerator). Manifest changed for exactly the one program. Expected corpus:
PASS 912, DIFF 72, BUILDFAIL 350, REFUSED 6,603.

### M3 iteration 75: `to_i` on a poly/union receiver (2026-10-27)

`vals[0].to_i(16)` on a heterogeneous literal's element (a Crystal union while
the analyzer says String) and the no-argument `vals[0].to_i` both reached
Crystal's strict `String#to_i`, which raises on `"ff"` where Ruby answers 0.
Using the iteration-73 `cr_value_emitted_union` fact, `to_i(base)` goes through
`sp_to_i_base` (String/SpStr parse with `to_i64(base, strict: false) { 0_i64 }`;
a non-String raises Ruby's `ArgumentError: wrong number of arguments (given 1,
expected 0)`, which is what `42.to_i(16)` gives), and no-argument `to_i` goes
through `sp_to_i_any` (lenient String parse, Int/Float `to_i64`, NoMethodError
otherwise).

Measured: `test_poly_to_i_base` BUILDFAIL→**PASS**. Manifest changed for 4
programs; both baselined PASSes among them stay PASS. Expected corpus: PASS 913,
DIFF 72, BUILDFAIL 349, REFUSED 6,603.

### M3 iteration 76: case-mapping options on a union receiver (2026-10-28)

`value.upcase(case_option(...), ...)` on a union receiver (a heterogeneous
literal's element) rejected the union at compile time, but Ruby first evaluates
the option arguments (observable) and then raises: **ArgumentError** for a String
or Symbol receiver (invalid/too many options) and **NoMethodError** for any other
arm. A case-mapping call with 1–8 arguments on a poly/union receiver now goes
through `sp_case_op(x, name, *opts)`, whose String and Symbol arms raise
`ArgumentError("invalid option")` and whose fallback raises `NoMethodError` with
Ruby's "for an instance of X" text; the options are helper arguments, so they
evaluate in order before the raise.

Measured: `test_poly_case_option_evaluation` and
`test_poly_case_surplus_options` BUILDFAIL→**PASS**; the manifest changed for
exactly those two. `test_poly_recv_class_value_split_limit` stays BUILDFAIL (a
`map(&:upcase)` shape). Expected corpus: PASS 915, DIFF 72, BUILDFAIL 347,
REFUSED 6,603.

### M3 iteration 77: the fourteenth full loop-owned corpus run (2026-10-27)

The driver's run after iteration 35 (`.agent-loop/corpus/20261027-042755`) is
adopted. Gate: `PASS (910 PASS baselined, 0 regressions)`. Committed metrics:

```
PASS 915   DIFF 72   BUILDFAIL 347   EXITDIFF 2   REFUSED 6,603
emission manifest: unchanged (no emission change this iteration)
DIFF inventory: 72 rows (0 fixable / 53 structural / 19 environmental)
```

Five transitions since the 910 baseline, all BUILDFAIL→PASS from iterations
73–76: `test_boxed_range_step` and `test_boxed_endless_float_step` (poly/union
`step`, lazy where needed), `test_poly_to_i_base` (lenient `to_i`), and
`test_poly_case_option_evaluation` / `test_poly_case_surplus_options`
(case-mapping options on a union receiver). No inventory row changed. M1 stands
at **915 / 1,000** and M3 at **347 BUILDFAIL**.

### M3 iteration 78: zero-argument case mapping on a union receiver (2026-10-28)

`h[:a].split(",", 2).map(&:upcase)` widens the block parameter to a Crystal
union (the poly hash's String arm splits to String while the module arm returns
`[n, s]`), and a zero-argument `upcase` on that union did not compile. Such a
call now goes through `sp_case_op0(x, name)`: the String arm performs
`upcase`/`downcase`/`capitalize`, and `swapcase` is spelled with a per-char map
because Crystal's String has none; any other type raises Ruby's NoMethodError
text. The Symbol arm is deliberately absent — Ruby would return a new Symbol,
which Crystal cannot create at run time, so it raises instead of silently
answering a String.

Measured: `test_poly_recv_class_value_split_limit` BUILDFAIL→**PASS**. The
manifest changed for 16 programs; all re-run, the 9 baselined PASSes among them
stay PASS. Expected corpus: PASS 916, DIFF 72, BUILDFAIL 346, REFUSED 6,603.

### M3 iteration 79: `+` on a poly receiver (2026-10-28)

A poly-typed method parameter (`def act(n)` called with an `Int64 | String`
value from a poly hash) used as `n + 100` cannot be added by Crystal at all.
`+` with one argument and no block on a poly/union receiver now goes through
`sp_add_any`: Int/Float arithmetic, String/String concatenation (including an
SpStr receiver) and Ruby's TypeError otherwise. The operands are emitted with
`cr_emit_operand` so a block-call operand is parenthesized, and a receiver that
is an `||` coalesce is excluded (its emitted SpValue is the existing boxing
path's job). Three PASS regressions found by the 42-program changed subset were
fixed in the iteration: SpStr concatenation, the coalesce receiver, and the
block-call operand.

Measured: `test_nullable_poly_hash_arg_unbox` BUILDFAIL→**PASS**. Manifest
changed for 41 programs; all re-run, the 27 baselined PASSes among them stay
PASS. Expected corpus: PASS 917, DIFF 72, BUILDFAIL 345, REFUSED 6,603.

### M3 iteration 80: nilable operands assert where Ruby would fail (2026-10-28)

`slash = p.rindex("/")` binds a local whose Crystal result is `Int32?` while the
analyzer typed it Int; `slash + 1` is a binop OPERAND, so the iteration-70
receiver assertion did not reach it. `cr_value_maybe_nil` now also names Ruby's
nil-on-miss finders (`index`, `rindex`, `find_index`, `find`, `detect`), so such
a local is registered in `nilable_locals`, and the generic binop emission uses a
new `cr_emit_operand_nn`, which appends `.not_nil!` to a nilable ivar/local
operand (the failure Ruby gives at that use). A nil-test comparison (`x == nil`,
`nil == x`, `<=> nil`) is excluded — asserting there would break the guard the
program uses (caught during the iteration: `if slash == nil` had emitted
`slash.not_nil! == nil`).

Measured: `test_bundle_misc_c_31` BUILDFAIL→**PASS**. Manifest changed for 7
programs; the 3 baselined PASSes among them stay PASS and the other 3 stay
BUILDFAIL. Expected corpus: PASS 918, DIFF 72, BUILDFAIL 344, REFUSED 6,603.

### M3 iteration 81: the union `sub`/`split` cluster retried (2026-10-28)

With `cr_value_emitted_union` in place, the iteration-69 runtime dispatch branch
for `sub`/`split` on a union receiver now fires (confirmed with a debug dump:
the receiver is poly and union-emitted). It is still not landable: a
Regex-separated `split` with a limit does not keep capture groups through
Crystal's split (`"a1b22c333d".split(/(\d)/, 3)` is `["a", "b", "c", "d"]` in
Ruby, one field through the helper), and the two other programs then fail on a
`String#<=` with an Int operand — a comparison-operator rung. The source was
reverted; the cluster remains parked with those two narrower unblocks.

### M3 iteration 82: the fifteenth full loop-owned corpus run (2026-10-28)

The driver's run after iteration 40 (`.agent-loop/corpus/20261027-072819`) is
adopted. Gate: `PASS (915 PASS baselined, 0 regressions)`. Committed metrics:

```
PASS 918   DIFF 72   BUILDFAIL 344   EXITDIFF 2   REFUSED 6,603
emission manifest: unchanged (no emission change this iteration)
DIFF inventory: 72 rows (0 fixable / 53 structural / 19 environmental)
```

Three transitions since the 915 baseline, all BUILDFAIL→PASS from iterations
78–80: `test_poly_recv_class_value_split_limit` (zero-argument case mapping on a
union), `test_nullable_poly_hash_arg_unbox` (`+` on a poly receiver), and
`test_bundle_misc_c_31` (nilable binop operands). No inventory row changed. M1
stands at **918 / 1,000** and M3 at **344 BUILDFAIL**.

### M3 iteration 83: a one-class hash's values unbox at their reads (2026-10-27)

`test_hash_one_class_values` was the `undefined method 'n' for SpValue` cluster
(two programs). A hash whose values are all one class is typed that class by the
analyzer (`Item`), but its emitted slot is still `Hash(SpValue, SpValue)`, so
every value the program reads is an `SpValue` while the source calls `Item`
methods on it. Three narrow seams close the gap:

 - `spvalue_locals`: a local whose single write emits an `SpValue` although the
   analyzer typed it a user class (`x = st.fetch("a")`, whose callee answers a
   boxed hash element) is unboxed on read with `sp_unbox_as(x, Item)`.
 - a `values`/`keys` call over a pinned boxed hash counts as a pinned receiver,
   so `@items.values.map { |it| ... }` takes the widen-block path (it stays the
   ARRAY yield row: the call's result is `Array(SpValue)`).
 - a block directly over a pinned hash uses the HASH yield row only when it
   binds the value to a concrete class, and then unboxes the yielded `SpValue`.
   The earlier blanket hash row (iteration 2's reverted attempt) also covered
   poly-valued hashes, where the binding must stay boxed and dispatch through
   the runtime — that is what regressed `test_hash_each_key_value` and
   `test_poly_poly_hash_each_value`, both PASS again here.

`test_hash_one_class_values` is now PASS. `test_hash_one_class_values_bounds`
stays BUILDFAIL: its mixed-class/escaping/nil-storing cases keep the values
boxed, and `x.n` on a boxed value still needs the dynamic-dispatch rung. Manifest
changed for exactly those two programs; gate green (agree=103 refuse=20
diverge=4); 4-program subset 3 PASS / 1 BUILDFAIL with no regression.

### M3 iteration 84: the File class surface (2026-10-27)

`test_file_path_predicates` sat behind five CRuby/Crystal differences in the
`File` class surface, all of which the backend had been passing through to
Crystal's own `File`:

 - `File.join` joins with exactly one separator and flattens nested Arrays;
   Crystal keeps empty/duplicate separators and does not flatten. `sp_file_join`
   is CRuby's rule (the same one `lib/sp_cold.c` uses, #2785), with a generic
   component arm that takes a String and raises Ruby's TypeError otherwise; a
   boxed (`SpValue`) component deliberately keeps Crystal's call and its honest
   BUILDFAIL.
 - `File.zero?`/`File.empty?` answer false for a path that is not there; Crystal's
   `File.size` raises, so `sp_file_zero` rescues to false.
 - `File.basename(path, ".*")` drops the last extension; Crystal strips only a
   literal suffix. `sp_file_basename2` implements Ruby's rule.
 - `File.exists?`/`Dir.exists?` were removed in Ruby 4.0: the call now emits a
   `raise NoMethodError` (the class is emitted alongside, as the `step`/`to_i`
   helpers already do) instead of answering Crystal's `true`.
 - `File::ALT_SEPARATOR` is nil off Windows and has no Crystal constant; it emits
   `nil`, matching the C backend (#2781).

`test_file_path_predicates` is PASS. Manifest changed for exactly three
programs — it, `test_file_join_poly_component` and `test_call_operand_lifetime`
— all re-run PASS under the corpus runner. The first cut regressed
`test_file_join_poly_component` (its component is a mixed-literal element,
`Int64 | String`) and was fixed by the generic arm before landing. Gate green
(agree=103 refuse=20 diverge=4); inventory unchanged at 72 rows, 0 fixable.

### M3 iteration 85: `Hash#sum` starts from Ruby's Integer 0 (2026-10-27)

Crystal's `Enumerable#sum` starts from `T.zero`, which a Hash cannot answer: it
yields `[key, value]` pairs, so `Tuple#zero` does not exist and no `Hash#sum`
compiled. Ruby folds the same pairs from an Integer `0`, so an empty hash
answers the seed and a non-empty one raises `TypeError` ("Array can't be coerced
into Integer") — the pairs are never added.

`sp_hash_sum(h, init)` (`sp_hash_sum0` without a seed) implements that for the
scalar seeds: Integer, Float, String, SpStr, Symbol, `true`/`false` and `nil`
each answer the seed for an empty hash and raise Ruby's TypeError (with Ruby's
per-class wording) otherwise. An Array seed is *not* implemented because Ruby
concatenates the pairs (`{1=>2}.sum([])` is `[1, 2]`); a non-scalar seed is
refused by name at the Ruby line instead.

`test_hash_sum_no_block` is PASS; `test_hash_sum_array_init` (whose first line is
`.sum([])`) is now a named REFUSED. Manifest changed for exactly those two
programs, and a 6-program sum subset shows no other transition. Gate green.

### M3 iteration 86: the sum family's block members (2026-10-27)

A block `sum` dies in Crystal because `Enumerable#sum` starts from `T.zero` and a
block result of nil/true/false/Symbol/String has no zero. Three helpers close it:
`sp_add_any(x : SpValue, y : SpValue)` (Ruby's `+` over boxed values: Int/Float
promotion, String concatenation, TypeError otherwise, with Ruby's
`true`/`nil`/`:sym`/class wording through `sp_coerce_name`), `sp_sum_boxed` /
`sp_sum_seed_boxed` for the blockless pinned `Array(SpValue)` and String-array
sums, and `sp_sum_block(xs) { }` for the block form — all folding from
`sp_box(0)`.

The first cut folded every array receiver and the changed-program sweep caught
three PASS regressions, each fixed by a narrowing rather than a revert: an Array
seed CONCATENATES in Ruby, so only a scalar/absent seed is folded; a USER seed's
`+` is the class's own, so a non-scalar seed skips the fold; and the blockless
fold is pinned-container only, because the analyzer calls some receivers poly
whose emitted type is `Array(Int64)`.

`test_sum_empty_block_body`, `test_sum_non_numeric_raises` and
`test_empty_array_const` are PASS. All 48 changed programs were re-run (31 PASS,
2 DIFF, 15 BUILDFAIL) with exactly three status changes, all gains. Gate green.

### M3 iteration 87: name spellings — `filter`, and a class named `Value` (2026-10-27)

Two spelling fixes with no semantic change. Ruby's `filter`/`filter!` are
aliases of `select`/`select!` but Crystal has no `filter`, so `cr_translate_name`
renames them (a user-defined `filter` keeps its name). And a user class named
`Value` collides with Crystal 1.21's stdlib `Value` struct — `class Value` fails
with "Value is not a class, it's a struct" — so `cr_class_type_name` spells it
`Sp_Value`, and the ConstantRead site that emits a class reference consults the
same function so `Value.new` follows the declaration.

`test_object_truthy` and `test_block_value_cond_boxed` are PASS. Manifest changed
for 6 programs, all re-run: 2 PASS, 4 BUILDFAIL, exactly two status changes, both
gains. `test_issue_2930` and `test_poly_blockless_map_enum` now reach their next
seam (a 2-param block over a poly receiver; the blockless-Enumerator lowering).
Gate green.

### M3 iteration 88: Range#take, and Range#size with an infinite end (2026-10-27)

Ruby answers `(2..Float::INFINITY).take(4)` with `[2, 3, 4, 5]` and
`(1..Float::INFINITY).size` with `Infinity`. Crystal has no `Range#take` (its
`first(n)` is the same answer, and the Array arm of that rename already
existed), and its `Range#size` converts the end to Int64, so the emitted program
raised `Arithmetic overflow`. `take` now renames for a Range receiver too, and
`sp_range_size(r)` answers `Float64::INFINITY` for an endless or infinite-Float
end and `r.size` otherwise; it is emitted for every `Range#size`/`length` behind
`uses_range_size`.

`test_range_size_infinite_local` is PASS, and `test_range_unbounded_bounds`
(DIFF, `crash:overflow`) becomes PASS for the same reason. Six programs changed,
all re-run: 4 PASS, 1 DIFF and 1 BUILDFAIL both unchanged. Its inventory row is
left in place until the next full run is adopted, since the inventory check
validates against the committed baseline.

### M3 iteration 89: one-sided Range queries (2026-10-27)

Crystal's beginless range is `Range(Nil, Int64)`, so `(..5).max` compared `Nil`,
and a blockless `count` on an endless range would iterate forever. Ruby's rules
for the no-argument queries are now emitted at the call when
`cr_one_sided_range` finds a literal one-sided Range (through parentheses): a
beginless `max` is the range's end, `count` is `Float64::INFINITY`, `first`/`min`
on a beginless range and `last`/`max`/`minmax` on an endless one raise
`RangeError` (the class is emitted alongside on first use), and `to_a` on a
beginless range raises Ruby's TypeError ("can't iterate from NilClass").

`test_range_one_sided_queries` is PASS. Manifest changed for exactly that one
program. Gate green.

### M3 iteration 90: boxed symbol folds, Array#delete blocks, statement `flatten!` (2026-10-27)

`[].reduce(10, :+)` emitted a native fold that added an `SpValue` element to an
`Int64` seed. The runtime's operator dispatch (`sp_reduce_sym`, with and without
a seed) now handles a literal `:op` fold over a pinned `Array(SpValue)` and over
a Range; the gate is narrow (seeded + pinned, bare `[]`, or a Range) because the
helper answers a boxed value where the native fold answered a concrete one —
four PASSing programs changed when it was broader.

`Array#delete(obj) { block }` (Crystal's `delete` takes no block) answers the
last deleted element or the block's value through `sp_arr_delete`, and a
statement-position `flatten!` on a local becomes `(a = a.flatten)`.

`test_array_fold_delete_flatten_rindex` and `test_str_array_delete_boxed_needle`
are PASS. Manifest changed for 3 programs, all re-run; the wider sweep over the
8 programs the first cut touched showed 7 PASS and no regression. Gate green.

The blockless-Enumerator arm was prototyped and reverted: it needs
union-receiver dispatch (`a = cond ? [1] : "s"; a.each`) first.

### M3 iteration 91: map!/collect! writing back into a boxed array (2026-10-27)

An empty literal pins a local to `Array(SpValue)`, and Crystal's `map!` stores
the block's raw result back through `unsafe_put`, which requires an `SpValue`:
`a = []; a.map! { 0 }` failed to build because the block tail had nothing to
widen against. `sp_map_bang_boxed(a : Array(SpValue)) { }` stores
`sp_box(yield a[i])` in place and answers the array (Ruby's `map!` returns
self); it is emitted for `map!`/`collect!` with a block when the receiver is a
pinned boxed array.

`test_map_bang_empty_receiver` is PASS. Manifest changed for exactly that one
program. Gate green.

### M3 iteration 92: Array#fill with Ruby's start coercion (2026-10-27)

Crystal's `Array#fill` takes Ints only and needs an `SpValue` for a pinned
`Array(SpValue)`, so every Ruby fill arm with a dynamic start failed to build.
`sp_arr_fill(a, value[, start[, len]])` implements Ruby's coercion: a `nil`
start is 0, a negative start counts from the end, a `nil` length fills to the
end, a Range start WITH a length raises TypeError ("no implicit conversion of
Range into Integer"), and any other non-Int start raises with its Ruby class
name; the value is boxed for an `Array(SpValue)` receiver. It is emitted when
the receiver is pinned boxed or the start/length is Nil/String/Range/poly; the
plain `fill(9, 1)` forms keep Crystal's native call.

`test_array_fill_boxed_offsets` and `test_array_fill_range_arity` are PASS.
Manifest changed for 5 programs, all re-run (3 BUILDFAIL unchanged). Gate green.

### M3 iteration 93: Range#min(n) / Range#max(n) (2026-10-27)

Crystal has no `Range#min(n)`/`max(n)`, and its Enumerable fold compares the nil
bound of a one-sided range. `sp_range_min_n`/`sp_range_max_n` implement Ruby's
answers: `max(n)` descends from the end, a beginless min and an endless max
raise RangeError, a Float-bounded range raises TypeError, an Int begin with a
Float end steps by one, and the general case is `first(n)` /
`to_a.last(n).reverse` (Crystal's `Range#last(n)` does not exist).

`test_range_min_max_count_bounds` is PASS. Manifest changed for 2 programs,
both re-run PASS. Gate green.

### M3 iteration 94: `to_sym` on a run-time String is refused (2026-10-27)

Crystal has no `String#to_sym` at all — symbols are compile-time only — so every
emitted `.to_sym` was an undefined-method build failure. `cr_missing_method` now
refuses `to_sym`/`intern` on any receiver that is not statically a Symbol (a
Symbol receiver is identity and keeps working), naming the construct at its Ruby
line. The first attempt gated on a `TY_STRING` receiver and never fired: the
safe-navigation and poly-receiver call sites are exactly the ones that needed it.

`test_safe_nav_no_c_nil_result` and `test_boxed_symbol_string_predicates` are
BUILDFAIL → REFUSED. The manifest moves 2 programs from emitted to refused; no
PASS regression. Gate green.

### M3 iteration 95: two IO constructs refused by name (2026-10-27)

`IO#read(length, outbuf)` / `IO#pread(length, offset, outbuf)` write into a
caller-supplied String; Ruby 4.0's frozen literals make that raise
`FrozenError`, a class Crystal has no counterpart for, and Crystal's IO has only
`read(slice)`. Both are refused by name now. `IO#winsize` (io/console's ioctl)
is likewise refused.

`test_issue_3335_frozen_io_outbuf`, `test_issue_3131` and
`test_require_io_console_winsize` are BUILDFAIL → REFUSED. Manifest moves 3
programs from emitted to refused; no PASS regression. Gate green.

### M3 iteration 96: `take` on a blockless each_line/char/byte enumerator (2026-10-27)

Ruby's blockless `String#each_line` is an Enumerator whose `to_a`/`first(n)`/
`take(n)`/`next` all work; Crystal's `String#each_line` returns a
`String::LineIterator` with no `take`, and its `first(n)` is a LAZY iterator
(`Iterator::FirstIterator`), so `take(n)` is emitted as `first(n).to_a` for a
receiver that is a blockless `each_line`/`each_char`/`each_byte` call.

`test_string_each_line_enum` is PASS. Manifest changed for exactly that one
program. Gate green.

### M3 iteration 97: Math.<fn> argument coercion (2026-10-27)

Ruby's `Math.<fn>` accepts only a real Numeric and raises
`TypeError: can't convert <what> into Float` for anything else (`nil` for nil,
the class name otherwise). Crystal's Math casts with `to_f64`, which does not
compile for a union. A `Math.<name>(...)` call whose first argument is not
statically numeric now emits `Math.<name>(sp_math_f(arg), ...)`; the helper
accepts Int/Float and raises Ruby's TypeError with `sp_math_name`.

`test_math_fn_nil_typeerror` is PASS. Manifest changed for 2 programs
(`test_math_poly_arg_unbox` keeps its BUILDFAIL on a later seam). Gate green.

### M3 iteration 98: Math.lgamma answers a pair (2026-10-27)

Ruby's `Math.lgamma(x)` answers `[log|Gamma(x)|, sign]`; Crystal's answers the
log alone. The backend now emits
`(begin; __sp_lg = sp_math_f(arg); [Math.lgamma(__sp_lg), sp_lgamma_sign(__sp_lg)]; end)`
— the argument evaluated once and coerced like every other Math argument, the
sign from the runtime's `sp_lgamma_sign`.

`test_math_poly_arg_unbox` is PASS. Manifest changed for 3 programs
(`test_issue_3116` stays PASS, `test_issue_3016` keeps its BUILDFAIL on a later
seam). Gate green.

### M3 iteration 99: the lgamma pair's element read is a poly-index seam (2026-10-27)

`test_issue_3016` fails at `r[0].finite?` where `r = Math.lgamma(x)`. The pair is
emitted as `[Float64, Int32]`, and `r[0]` is a union of the element types, so
`.finite?` does not compile. Two attempts were measured and reverted: emitting
the pair as a Tuple (Ruby-shaped under `p`, but `Tuple#[](index : Int)` still
answers the union) and emitting a literal index for a poly receiver (the
analyzer types the local as an array, so the arm never fired).

The element read is a poly-dispatch question: Ruby dispatches `.finite?` on
whatever `r[0]` holds. No source change landed; the tree stayed at the previous
green commit and the gate is green.

### M3 iteration 100: Time.utc/local/new field validation (2026-10-27)

Ruby validates a Time constructor's fields — an out-of-range month, day, hour,
minute or second raises ArgumentError — while a valid day-of-month that does not
exist in that month (Feb 30) normalizes and a 60th second rolls into the next
minute. Crystal's `Time.utc` normalizes every field silently and `Time.new`
takes a Timespec. `sp_time_utc`/`sp_time_local` range-check the fields and then
anchor at the 1st of the month and shift by `(d-1)*86400 + h*3600 + mi*60 + s`
seconds; `Time.new` with numeric fields uses the local zone.

`test_issue_3099` is PASS. Manifest changed for 4 programs, the other three
keeping their status. Gate green.

### M3 iteration 102: Time constructor argument coercion and Time#mon/mday (2026-10-27)

Ruby's `Time.utc`/`local`/`new` accept numeric Strings for every field and a
3-letter English month name (any case) for the month, with only year and month
required; `Time#mon`/`#mday` are aliases of `month`/`day`. The constructor
helpers now take raw field values (`sp_time_int` for Int or numeric String,
`sp_time_month` for the 3-letter name then the number, day defaulting to 1), and
`cr_translate_name` renames `mon`/`mday` for a TY_TIME receiver.

`test_time_numeric_string_args` and `test_time_month_name_arg` are PASS, as is
iteration 100's `test_issue_3099`. Manifest changed for 4 programs; the fourth
keeps its BUILDFAIL on the `Time#<=>` non-Time seam. Gate green.

### M3 iteration 103: a Time compared with a non-Time object (2026-10-27)

Ruby answers `false` for `Time#==` with a non-Time, `nil` for `<=>`, and raises
`ArgumentError` ("comparison of Time with 5 failed") for the ordering
operators; Crystal's `Time#<=>` takes only a Time, so each of these failed to
compile. The emitter now answers with `sp_time_eq_other` / `sp_time_cmp_nil` /
`sp_time_cmp_fail` for an operand that is statically neither a Time nor
poly/unknown. Unknown operands are left to the existing refusal: a
`Time | nil` local is a Time at run time (`test_time_cmp_nilable_operand`), and
catching it turned a named REFUSED into a BUILDFAIL in the first cut.

`test_time_compare_nontime` is PASS; `test_time_cmp_nilable_operand` stays
REFUSED. Manifest changed for exactly the one program. Gate green.

### M3 iteration 105: Time.parse refused by name (2026-10-27)

CRuby's `Time.parse` runs `Date._parse`, which reads free-form dates ("Oct 9
2026", "Fri, 09 Oct 2026 10:23:24 +0200", "10:23"), while Crystal's needs an
explicit format. The test that exercises it is marked `# spinel: not-cruby` and
pins Spinel's ISO-only answer in `.expected`, but the corpus oracle is live
CRuby: an ISO-only reader was measured to turn the BUILDFAIL into a wrong-answer
DIFF, so `Time.parse(str)` is refused by name instead.

`test_time_parse_unread_form` is BUILDFAIL → REFUSED; `test_time_parse` was
already REFUSED. Manifest moves exactly that one program. Gate green.

### M3 iteration 106: Hash#each_pair is each (2026-10-27)

Ruby's `Hash#each_pair` is an alias of `Hash#each`; Crystal spells only `each`.
`cr_translate_name` now renames it for a Hash (or pinned-hash) receiver. The
rename reaches exactly one program in the manifest
(`test_poly_enumerator_iterate`), which stays BUILDFAIL on its next seam, and it
does NOT reach `test_hash_enum_boxed_cmethod_namesake`: that call is emitted by
the blockless-enumeration path, which writes the Ruby name directly. The
blockless path (the same seam as the Enumerator object) is the place to fix
next; the rename itself is exact and kept.

No PASS change, no regression. Gate green.

### M3 iteration 107: `each_pair` on an unknown receiver refused (2026-10-27)

`def pairs(r) = r.each_pair` on a poly receiver can be a Hash (Crystal spells it
`each`) or a user class that defines `each_pair`; no single Crystal name
resolves the union, so the call emitted the Ruby name and failed to build.
`cr_translate_name` now refuses it when the program defines a method of that
name, with the same wording and policy as `include?`. A statically-Hash
receiver still renames to `each`.

`test_hash_enum_boxed_cmethod_namesake`, `test_poly_enumerator_iterate` and
`test_boxed_struct_names` are BUILDFAIL → REFUSED. Manifest moves 3 programs;
no PASS regression. Gate green.

### M3 iteration 108: Regexp.union refused by name (2026-10-27)

Ruby's `Regexp.union("a.", /b1/)` answers `/a\.|(?-mix:b1)/` — a Regexp argument
is wrapped in a `(?-mix:)` group — while Crystal's `Regex.union` renders
`/a\.|b1/`, and there is no `Regexp` class object at all. The class table
already carried a `Regexp` row, but the "a user class shadows the stdlib name"
check suppressed it when the program reopens `class Regexp`, so the call was
emitted raw. `cr_missing_method` names it before that check.

`test_regexp_union_interpolated_beside_class_value` is BUILDFAIL → REFUSED.
Manifest moves exactly that one program. Gate green.

### M3 iteration 109: Array#values_at with Ruby's index coercion (2026-10-27)

Crystal's `Array#values_at(*indexes)` takes Ints only and raises on an
out-of-range index; Ruby truncates a Float index toward zero, accepts a Range
(beginless, endless, exclusive, negative bounds), and pads an out-of-range index
with nil. `sp_arr_values_at` with `sp_values_at_one` overloads implements that,
and `sp_arr_fill(a, value, start : Range)` covers the fill-tail shape
(`a.fill(9, 2..)`).

`test_array_values_at_float_index` and `test_array_values_at_open_range` are
PASS. Manifest 11 programs, all re-run: 6 PASS, 1 DIFF and the rest BUILDFAIL
all unchanged. (The first cut's global `out`→`acc` rename broke four unrelated
helpers; it was reverted and re-applied with bounded anchors before landing.)
Gate green.

### M3 iteration 110: Array/String#slice triaged (2026-10-27)

Ruby's `Array#slice`/`String#slice` are exactly `[]` for one index or a
start+length, so the `slice` refusal was narrowed to Hash receivers and the
index arm normalised `slice` to `[]`. Measured over the 22 currently refused
programs: 1 PASS, 2 DIFF, 17 still refused for another construct. The two DIFFs
are the out-of-range nil answers (`a.slice(4..).nil?`, `a.slice(start, len)`
with `start` outside `[-len, len]`): the emitted form answered something other
than nil. A named REFUSED must not become a wrong-answer DIFF, so the change was
reverted; the fix belongs in the index arm's nilable decision for a `slice`
call. No source change this iteration.

### M3 iteration 111: the `slice` nil-tolerance gap (2026-10-27)

The `slice` → `[]` mapping was re-applied with a `was_slice` flag forcing the
nilable decision and a Range index accepted for `[]?`; the out-of-range nil
answers still differed, so it was reverted again. The measurement is precise:
`a.slice(4..).nil?` emits `a[(4..)].nil?` while `a[4..].nil?` emits
`a[(4..)]?.nil?`. The receiver of `.nil?` marks the context nil-tolerant only
for a set of method NAMES known to answer nil, and `slice` is not in it, so the
index arm sees a nil-intolerant context. Adding `slice` to that set is the next
attempt. No source change this iteration.

### M3 iteration 112: inject/reduce with a run-time operator name (2026-10-27)

Ruby's `inject`/`reduce` without a block folds with the operator named by a
Symbol OR a String, and raises `TypeError: <inspect> is not a symbol nor a
string` for anything else; a Hash folds its pairs. Crystal's `reduce` needs a
block, and the backend's runtime dispatch took a Symbol only and was gated to
boxed/poly arrays.

`sp_reduce_op` now takes the raw operator: a Symbol passes through, a String
maps `+ - * / & |`, anything else raises Ruby's TypeError (`v.inspect`), and
Hash overloads fold `h.to_a`. The arm fires for any non-hash receiver with a
non-literal-Symbol operator.

`test_inject_runtime_operator` and `test_poly_inject_runtime_operator` are PASS
(the second also covers `{a: 1}.inject(:+)` → `[:a, 1]`). Manifest 4 programs,
all re-run PASS. Gate green.

### M3 iteration 113: the `[]?` provenance for Range indices (2026-10-27)

A third `slice` → `[]` attempt (forcing the nilable decision with `was_slice`,
plus a debug print) showed the real mechanism: inside `p a.slice(4..).nil?`,
`g->nil_ok` is 0 at the call, so the nilable rule cannot fire. The `[]?` form
the plain `a[4..].nil?` gets comes from the CONSTANT-ARRAY out-of-range rule,
which emits `]?` for a statically-out-of-range index regardless of context —
and that rule has no Range handling, so `4..` is never seen as out of range.

The mapping was reverted a third time (it also turned two REFUSED programs into
BUILDFAIL). The next attempt extends the constant-array out-of-range rule to a
Range index whose start is at or past the length. No source change.

### M3 iteration 114: the `slice(regexp)` shape explored, `slice` parked (2026-10-27)

The narrowest `slice` lowering — `String#slice(regexp[, group])`, which is exactly
`[]` with Ruby's match-or-nil answer — was implemented (the refusal is allowed
through for that shape, the index arm maps it, and a Regexp index on a String is
always nilable). `test_string_aref_regexp_value` moved past the slice call and
failed on the next seam: a named capture read with a SYMBOL group
(`c[pattern, :ver]`) emits `[:ver]?` on Crystal's MatchData, which takes
Int/Range/String there. Symbol→String mapping for named captures is a separate
change, and the program needs several more shapes.

The general `slice` → `[]` mapping stays parked in `BLOCKERS.md`: three
applications produced out-of-range nil DIFFs, and the `[]?` the plain form gets
comes from the constant-array rule, which has no Range handling. No source
change this iteration.

### M3 iteration 115: MatchData named-group access and #names (2026-10-27)

Crystal's `MatchData#[]` takes a String (not a Symbol), raises KeyError for a
known-but-unmatched group where Ruby answers nil, and has no `names`.
`md.names` now emits `.named_captures.keys` (the same pattern order, the refusal
row removed), and `md[:name]` / `md[sym]` emit `sp_md_name`, which raises Ruby's
IndexError ("undefined group name reference: <name>") for an unknown name and
answers nil for a known-but-unmatched one; a value position asserts. The arm is
restricted to a statically MatchData receiver — with the poly
`cr_expr_may_matchdata` heuristic included, `test_poly_recv_hash_dup` turned
DIFF → BUILDFAIL.

`test_matchdata_named_groups` is REFUSED → PASS. Manifest 19 programs, all
re-run (12 PASS, the rest unchanged). Gate green.

### M3 iteration 116: Struct#values_at and Struct#[] with a Float triaged (2026-10-27)

A generated `values_at(*idx)` on each pure Struct (over the existing `to_a`, with
Float truncation, Ranges, negative offsets and Ruby's IndexError/TypeError
messages) worked for simple cases but the program's `x = [s, 0][0]` receiver is
`Int64 | S`, i.e. union dispatch (parked), and the change touched every Struct
body for no PASS gain. `Struct#[]` with a Float offset is refused at the
`Struct.new` line because the read gives the members a poly type. Both reverted;
no source change. The frontier is now documented in `STATE.md` as blocked on the
value model.

### M3 iteration 117: the nilable-local pin for a bare `nil` write (2026-10-27)

A local bound to a bare `nil` (`wrapper = nil` then reassigned) was not
registered as nilable, so a receiver read emitted the plain form and Crystal
rejected `Wrapper | Nil`. The registration's guard, `cr_value_maybe_nil`, only
answers for a fixed set of calls (`match`, `gets`, `fetch`, ...), so the
`NilNode` write never reached the type test; it now registers directly. `=~` and
`!~` joined the nil-tolerant receiver set (`nil?`, `inspect`, `to_s`), since
`NilClass` defines both — without that, `test_nil_match_op_variable` regressed
from PASS to a NilAssertionError.

`test_bundle_classd_50` and `test_inlined_ensure_tail_resource_idiom` are
BUILDFAIL → PASS. Manifest 6 programs, all re-run, no status regressions. Gate
green.

### M3 iteration 118: a nilable attr_reader asserts at the call site (2026-10-27)

A reader for an ivar the class never assigns in `initialize` answers `T?`
(`@block : Block?`), so `c.block.x` failed to compile in Crystal while Ruby
raises only when the value is nil. `cr_recv_nilable_reader` recognises a
zero-argument call that is a generated attr_reader (walking `readers[]` up the
emitted parents) whose ivar is registered in `nilable_ivars`, and the receiver
emission asserts `.not_nil!` in a nil-intolerant position — the same treatment
ivar reads already got.

`test_inference_method_set` is BUILDFAIL → PASS; the manifest changed for exactly
that one program. Gate green.

### M3 iteration 120: Range#bsearch over a one-sided Integer range (2026-10-27)

Ruby searches the SEQUENCE: a beginless range starts at the Int64 minimum, an
endless one ends at the maximum, the midpoint is computed so `hi - lo` cannot
overflow, the mode is decided by the FIRST yielded value (true/false is
find-minimum, an Integer is find-any), and a nil answer in find-any mode stops
the search. Crystal's `bsearch` implements only find-minimum over a real
Enumerable, so a one-sided range compared `Nil`.

`sp_bsearch_range(lo, hi, excl) { }` uses Int128 bounds and implements both
modes plus the nil rule; it is emitted for a `bsearch` with a block on an Integer
(or unknown) range.

`test_range_bsearch_beginless_endless` and `_int32` are BUILDFAIL → PASS.
Manifest 4 programs, all re-run PASS. Gate green.

### M3 iteration 126: the boxed-ivar relaxation lands (2026-10-27)

The largest refusal family — "an instance variable with a poly/unknown type"
(756 programs) — already had a boxed path (`@x : SpValue`) gated on the class
having no explicit `initialize`. Dropping that gate moves 25 programs:
**13 REFUSED→PASS with no PASS regressions and no new DIFFs**, plus 12
REFUSED→BUILDFAIL.

Two unsafe read shapes had to stay refused first, or the change would answer
wrongly: a boxed ivar as the SUBJECT of a `case` (every arm fell through) and a
boxed value as the argument of a String-array `include?`/`index`. Both are
refused by name now.

The 12 REFUSED→BUILDFAIL conversions are boxed values reaching a concrete
operation (or an `initialize` that does not assign the boxed ivar); a
per-operator table removes two of them but over-refuses two currently-passing
programs, so they are recorded as follow-up work (`BLOCKERS.md`).

### M3 iteration 127: `to_s(base)` on a boxed value (2026-10-27)

`x.to_s(base)` on a boxed/poly receiver emitted `SpValue#to_s(Int64)` (Crystal's
takes an IO) and did not compile. It now emits `sp_to_s_base`: an Integer renders
in that base, every other receiver raises ArgumentError ("wrong number of
arguments (given 1, expected 0)"), matching CRuby for a user object or a Float.

`test_poly_to_s_base_user_to_s` is PASS; the manifest changed for exactly that
program. The other eleven REFUSED→BUILDFAIL follow-ups from the boxed-ivar
landing were measured to be INTERPROCEDURAL (the boxed value escapes through a
getter before a concrete method is called on it), so they need poly dispatch, not
a read-safety predicate.

### M3 iteration 136: poly-ivar reads dispatch, and `<<` on a boxed String (2026-10-27)

The dispatch seam existed (`SpObject#sp_send` → `SpBox#sp_send` →
`sp_box_send`), but `cr_node_is_spvalue` never claimed a poly IVAR read, so a
method whose tail is a boxed ivar never entered `returns_boxed` and the dispatch
path never fired. It now does — for an ivar the class assigns in `initialize`
(an ivar it never assigns is `T?`, not an SpValue) — plus a `cr_returns_spvalue`
leaf and a no-argument `sp_send_any` arm. A boxed plain `String` is a `Raw`
member, so `<<` on it lands in `sp_scalar_send`, which gained an `when "<<"`
arm answering `sp_box(v + sp_unbox_s(arg))` for a String and Ruby's
ArgumentError otherwise.

Six programs gain: `hash_one_class_values` (BUILDFAIL→PASS),
`implicit_alloc_site_holder_{poly_array,shared_method,specialization}`,
`poly_to_s_base_user_to_s` and `strbuf_object_return_boxed` (REFUSED→PASS).
The runtime edit moves every emitted hash by construction, so the validating
subset was all 136 baselined-PASS programs containing `<<` plus the rung's 19:
153 programs, 143 PASS, 0 regressions.

### M3 iteration 138: an Int64 ivar fed a Crystal Int32 size (2026-10-27)

`@len = s.size` does not compile: the analyzer types the ivar Int64, while
Crystal's `size`/`length`/`bytesize` answer Int32. An ivar write whose slot is
Int64/BIGINT and whose value is a zero-argument `size`/`length`/`bytesize` call
now appends `.to_i64` (the widening the runtime helpers already do internally);
nothing else about ivar writes changes.

`test_bundle_classd_46` is REFUSED → PASS and `test_bundle_classd_14` is
BUILDFAIL → PASS. Manifest changed for exactly 3 programs. Gate green.

### M3 iteration 149: a Socket constant is refused by name (2026-10-27)

`cr_missing_const` carried a `Socket` row, but it was not consulted for a
ConstantPathNode emitted from a `when` condition, so `Socket::AF_INET` reached
the emitted program as an undefined constant. The ConstantPathNode arm now
refuses any path rooted at `Socket`, naming the reason (Crystal's socket library
spells its family/type constants differently).

`test_case_when_builtin_value_const` is BUILDFAIL → REFUSED. Manifest moves
exactly that program. Gate green.

### M3 iteration 2 (restarted counter): the last `diverge` ledger row agrees (2026-10-27)

The difference ledger kept printing `NOTE [diverge struct_member_name_error]: now
AGREES with CRuby`. The Struct unknown-member path already raises the emitted
`NameError` class (iteration 45), so the rescued class name matches CRuby and the
row was promoted from `expect_diverge` to `expect_agree`. The ledger now passes
with `agree=104 refuse=20 diverge=3` and the NOTE is gone; no source changed.

### M3 iteration 3 (restarted counter): the delta runner's outdir guard (2026-10-27)

The driver switched to `scripts/crystal_corpus_delta.sh`, which required its
output directory to be empty. The driver pre-creates that archive directory and
earlier failed attempts leave a log in it, so every cycle died with "outdir is
not empty" (11 archives). The guard now refuses only an outdir that already
holds a completed run (`results.txt`); a directory with just a caller log
proceeds. Validated both ways: a stale dir with a log starts the run, a dir with
`results.txt` is refused. No source changed; the next driver cycle should
produce a full run for adoption (974 PASS expected vs 918 adopted).

### M3 iteration 154: each_byte-family iterators on a union receiver (2026-10-27)

A zero-argument `each_byte`/`each_codepoint`/`each_char`/`each_line` on a
poly/union receiver (a value only known to be a String at run time) had no
Crystal method on the other arm. The call now routes through
`sp_each_byte`/`sp_each_codepoint`/`sp_each_char`/`sp_each_line`, whose String arm
answers the byte/codepoint/one-char-String/line-with-terminator Array (what the
blockless Enumerator is used for in the corpus: `to_a`/`sum`/`reduce`/`map`) and
whose fallback raises Ruby's NoMethodError; a block runs over that Array.
`sp_each_line` keeps the terminator (`lines(chomp: false)`) because Ruby's
each_line does.

Measured: `test_poly_each_byte` BUILDFAIL→**PASS**. The manifest changed for 4
programs (the other 3 stay BUILDFAIL). `test_container_read_blockless_enumerator`
still fails on `chars` for a union whose local is a multiple-assignment target
from a mixed pair (the emitted-union fact does not reach masgn targets yet).

### M3 iteration 155: the sixteenth full loop-owned corpus run (2026-10-27)

The driver's run after iteration 5 (`.agent-loop/corpus/20261027-184129`) is
adopted. Gate after the timeout triage: `PASS (969 PASS baselined, 0
regressions)`. Committed metrics:

```
PASS 969   DIFF 71   BUILDFAIL 304   EXITDIFF 2   BUILDTIMEOUT 4   REFUSED 6,589
emission manifest: unchanged (no emission change this iteration)
DIFF inventory: 71 rows (0 fixable / 52 structural / 19 environmental)
```

The run's 54 gains are the rungs landed since the 918 baseline (the boxed-value
and typed-boundary family, `Hash#sum`, the File surface, the hash/array value
unboxes, the one-class hash reads, the `each_byte` family, and the named
refusals). The corpus gate flagged four programs as `BUILDTIMEOUT`
(`test_boxed_range_step`, `test_boxed_string_key_handle`, `test_bundle_class_01`,
`test_bundle_class_15`): their build logs are 0 bytes and the host was loaded
again, so they were re-run with a 1800 s cap and 4 jobs — **all four build and
PASS**. The true state is therefore **PASS 973**; the adopted baseline keeps the
run's measured `BUILDTIMEOUT` rows (the corpus gate accepts the status and a
future run re-tries them). `test_range_unbounded_bounds` is no longer DIFF, so
its inventory row was removed.

### M3 iteration 157: union masgn targets, chars/length, Array combinatorics (2026-10-27)

Four small rungs landed together, validated by a 6-program changed subset:

- the emitted-union fact now reaches **multiple-assignment targets**
  (`i, text = [0, "hello"]`), so `text.each_char` takes the union dispatch;
- `chars` on a union-emitted local dispatches through `sp_chars_any` (String/SpStr
  → one-character Strings, else NoMethodError); a general poly receiver keeps
  `sp_chars_str` (replacing it wholesale regressed three PASSes);
- `size`/`length` on a union-emitted local dispatches through `sp_len_any`
  (String/SpStr/Array/Hash sizes, Integer#size = 8, else NoMethodError);
- `combination`/`permutation`/`repeated_combination`/`repeated_permutation` are
  renamed to Crystal's `...s` spellings for array receivers.

Measured: `test_container_read_blockless_enumerator` BUILDFAIL→**PASS**, and
`test_array_combination` / `test_array_combination_block` REFUSED→**PASS**.
`test_array_nil_bit_after_shift_and_backtrack` and
`test_combination_returns_enumerator` went REFUSED→BUILDFAIL: Crystal's own
`Array#combinations` does not type-check for Int64 elements, and the blockless
Enumerator's class differs from Ruby's — the Ruby-semantics combinatorics port and
an Enumerator model are the follow-ups. No baselined PASS regressed.

### M3 iteration 158: the Enumerator class of a blockless combination (2026-10-27)

Ruby's blockless `combination`/`permutation`/`repeated_*` returns an
**Enumerator**; the eager Array of Arrays the emitter now answers cannot print as
one. `.class` on such a call is refused by name. A full Int64-safe runtime port
of the combinatorics was measured first: it fixed the build, but a previously
REFUSED program (`test_array_nil_bit_after_shift_and_backtrack`, refused only
because `combination` was missing) then built and crashed at its computed-index
array gap store — a named refusal turned into a DIFF exposing the parked
nil-extension rung — so the port was reverted AND this precise refusal landed
instead.

Measured: `test_combination_returns_enumerator` BUILDFAIL→**REFUSED**; the
manifest changed for exactly that program. Adopted-relative counts: PASS 972,
DIFF 71, BUILDFAIL 304, REFUSED 6,586.

### M3 iteration 159: Kernel#Integer / #Float, and Ruby's `to_i(base)` table (2026-10-27)

Ruby's conversions are strict and base-aware; Crystal has only the lenient
`String#to_i`/`#to_f`, no base argument and no `0d`/bare-leading-0 octal rule.
A conditionally emitted runtime block now reproduces CRuby's answers and
*message text* (`invalid value for Integer(): "..."`, `can't convert nil into
Integer`, `base specified for non string value`, `invalid radix N`,
FloatDomainError for a non-finite Float), plus a lenient parser shared by
`String#to_i(base)` so both the plain and the base form take a matching prefix
(`"0d19".to_i(10)` is 19, `"017".to_i(16)` is 23). `String#to_f` (and an SpStr
read-back, which has none) goes through the lenient scan, `nil.to_i`/`nil.to_f`
answer 0/0.0, and an empty `else` in `begin/rescue/else` now yields nil as Ruby
does. A call with a keyword argument (`Integer(s, exception: false)`) and a
user-object argument (it may define `to_int`/`to_f`) keep their refusal.

Measured on the 29-program manifest-diff subset: **16 REFUSED→PASS, 0 PASS
regressions, 0 new DIFF**. Two REFUSED→BUILDFAIL follow-ups are recorded in
BLOCKERS.md (nilable-ivar ternary; unboxed `Array(SpValue)` store). Expected
adopted-relative counts: PASS 985, DIFF 71, BUILDFAIL 306, REFUSED 6,571.

### M3 iteration 160: boxed array element stores (2026-10-27)

A receiver whose emitted Crystal type is `Array(SpValue)` (a `[]`-default
parameter, an ivar, a rescue union) stored the raw argument, so Crystal rejected
the push. The static element type cannot be recovered at the call site, so the
store dispatches in the runtime: `sp_store_any(a : Array(SpValue), x)` boxes and
the generic `Array(T), x : T` overload keeps a concrete element type; Crystal's
overload resolution (and union dispatch) picks the right arm, including inside
an `is_a?(Array)` narrowing. `String#<<` shares the name, so a container-element
read with a string-ish argument keeps the existing string path (without that
guard seven baselined PASSes regressed) and `unshift` keeps the pin path.

Measured on the 32-program manifest-diff subset: **2 PASS gained
(BUILDFAIL→PASS `issue_2919`, REFUSED→PASS `rescue_value_empty_container`), 0
PASS regressions, 0 other status changes**; the two DIFF programs whose text
moved stayed DIFF. `Array#insert` was measured on the same helper and reverted:
it exposes the boxed-`SpStr` `<<` gap in `sp_scalar_send` (an always-emitted
helper), which is the next rung. Expected adopted-relative counts: PASS 987,
DIFF 71, BUILDFAIL 305, REFUSED 6,570.

### M3 iteration 161: boxed `<<` on a mutable String, and `Array#insert` (2026-10-27)

A value read back out of a boxed container and appended to (`a[0] << "!"`) went
through `SpValue#sp_send` → `sp_scalar_send`, whose `<<` arm answers a plain
`String` only; an `SpStr` (the mutable buffer) raised. Ruby's `String#<<`
mutates, so the SpStr arm now appends IN PLACE and returns the same buffer
boxed, while the String arm keeps its out-of-place form (Crystal's `String` is
immutable). The fix is a CONDITIONALLY emitted helper at the call site rather
than a `crystal_runtime.h` edit, so the manifest moves 39 programs instead of
all 1,371; an `SpStr` overload of the helper was needed too (`h[:k] << "y"`
emits a raw `SpStr` receiver). The `Array#insert` arm from iteration 160 is
re-landed with the container-element/string guard.

Measured on that 39-program subset: **1 new PASS
(`test_string_array_insert_element`, BUILDFAIL→PASS), 0 PASS regressions, 0
other status changes**; the two earlier gains whose text moved stayed PASS.
`test_polyarray_insert_delete_at` still fails one seam on: a mixed literal is
emitted `Array(Int64 | String)` rather than the boxed carrier. Expected
adopted-relative counts: PASS 988, DIFF 71, BUILDFAIL 304, REFUSED 6,570.

### M3 iteration 163: Ruby's NUL-aware `String#strip` (2026-10-27)

Ruby strips `"\0\t\n\v\f\r "`; Crystal's `String#strip` knows only
whitespace, so the NUL byte survived at either end of binary data (a
`pack("C*")` string, a socket read) and the emitter passed the call straight
through. `strip`/`lstrip`/`rstrip` on a String receiver now go through a
conditionally emitted byte-wise trim (with `SpStr` overloads; the mutating forms
stay with the mutable-buffer rung). Verified byte-identical against CRuby on
leading/trailing/interior NUL probes and on ordinary whitespace.

Measured: manifest diff exactly 3 programs, all baselined PASS, **3/3 preserved,
0 regressions, 0 gains** — a correctness step with no PASS gain on its own
(`test_strip_nul` still needs `pack`, reverted at iteration 162). No count
change: PASS 988, DIFF 71, BUILDFAIL 304, REFUSED 6,570 expected.

### M3 iteration 165: Ruby's nil-answering `s[i..]` (2026-10-28)

CRuby answers nil for `s[i..]` when `i` is past the end (and `""` exactly at it);
Crystal's open-Range `String#[]` raises IndexError, so a whole `p` line crashed.
The read now goes through `sp_str_tail(s, i) : String?` in nil-tolerant
contexts, char-indexed so a negative start and a multibyte receiver agree
(`"héllo"[1..]` is "éllo"); a nil-intolerant read keeps its String type with
`.not_nil!`. Measured: manifest diff exactly one program
(`test_string_index_multibyte_offsets`, a baselined DIFF whose first line now
agrees), **no PASS change**.

Also measured: `scripts/crystal_difference_test.sh` is flaky above ~12 jobs on
this 24-core box (agree=58/11 with bogus "does not compile" failures at
`--jobs 24`, agree=104 at `--jobs 12`/`8`); the gate is unchanged and
`JOBS=12 bash scripts/crystal_agent_gate.sh` is green. Counts unchanged: PASS
988, DIFF 71, BUILDFAIL 304, REFUSED 6,570 expected.

### M3 iteration 166: `Array#pack` / `String#unpack1`, and Ruby error-class names (2026-10-28)

Crystal has neither `pack` nor `unpack`. A literal format is now translated when
every directive is covered (pack `C n U m0`, unpack `C`; counts and `*`), through
a conditionally emitted `sp_pack`/`sp_unpack1` pair (elements boxed, hand-written
strict base64, `SpStr` overload); an uncovered format — including the
`E`/`Q<`/`B` forms whose programs need a Bignum or a boxed-string slice — is
refused by name, which also closes a hole where `pack` on a poly-array receiver
emitted Crystal's non-existent method. `sp_ruby_class_name` now maps Crystal's
file/IO exception classes to Ruby's (`File::NotFoundError` → `Errno::ENOENT`,
`File::Error`/`IO::Error` → `IOError`); it is emitted into every program, so the
manifest moves wholesale by construction, and the 30 baselined-PASS programs that
mention `File`/`Dir`/`IO`/`Errno` were re-run.

Measured: 9-program pack subset **6 PASS** (`array_pack_returns_string`,
`binary_string_length_bytes`, `pack_utf8`, `string_search_binary`, `strip_nul`,
`file_size`), 2 REFUSED as designed, 1 REFUSED→BUILDFAIL (`bundle_file_a`,
`e.message` is `String?`). 39-program IO/File subset: 36 PASS, 0 regressions.
Expected adopted-relative counts: PASS 994, DIFF 71, BUILDFAIL 305, REFUSED 6,563.

### M3 iteration 167: `self.class` is not a lexical rewrite (2026-10-28)

Measured, reverted. The `class` refusal family (21 sole-obstacle programs) looked
like a static rewrite — inside an instance method `self.class` is the lexical
class — but the emitter DOES support `class Child < Base` for simple shapes
(only `super` is refused), so `bundle_classd_36` printed `BASE` where CRuby
prints `CHILD GRANDCHILD`; the module-qualified spelling is also double-prefixed
(`Brainfuck::Brainfuck__Array`). 0 of the 7 programs that emitted became PASS
(5 DIFF, 2 BUILDFAIL), so it is reverted. `self.class` needs a run-time class
tag, the same model `Object#class` on a boxed value and `Class#method` need.
Counts unchanged: PASS 994, DIFF 71, BUILDFAIL 305, REFUSED 6,563 expected.

### M3 iteration 168: the exception-class refusal is a raise-site rung (2026-10-28)

Measured, reverted. The obstacle survey's second-largest sole-obstacle bucket
(`the exception class 'X' has no Crystal equivalent`) covers 1,412 programs and
166 that have no other obstacle. The prototype declared Ruby's 24 missing
exception classes in the prelude under their Ruby names with Ruby's parent
(`NoMethodError < NameError`, `EOFError < IOError`, `FloatDomainError <
RangeError`, `LoadError < ScriptError`, `Interrupt < SignalException`,
`FrozenError < RuntimeError`, `module Math; class DomainError`) and mapped each
name to itself in `cr_exception_name`. The 166-program run answered **2 PASS,
20 DIFF, 100 BUILDFAIL, 43 REFUSED, 1 HANG**: every class mention in those
sources is a `rescue` clause (no raise-only subset), so the class is there to
catch an operation error that Crystal still raises as a Crystal class — the
handler cannot fire. The 100 BUILDFAILs would be new M3 rows for +2 PASS, and 8
of them are a shadowing collision with a user class of the same name. Reverted
and parked with the raise-site requirement (see BLOCKERS). Counts unchanged:
PASS 994, DIFF 71, BUILDFAIL 305, REFUSED 6,563 expected.

### M3 iteration 169: the poly/unknown-ivar family has no read-safety unblock (2026-10-28)

Measured, reverted. BLOCKERS #27 recorded the unblock for the boxed-ivar refusal
as a per-operator read-safety table. Instrumenting `cr_ivar_reads_safe` showed
the 70 single-reason poly-ivar programs split **40 scalar-poly** (`ty=50`) and
**30 container-poly** (`ty=22/23/29`, needing the boxed-container declaration,
which this predicate cannot reach); inside the 40 the blockers are an
`attr_writer`/`def x=` writer (11), `[]=` (7), `<<` (2), then a one-each method
tail — **no binary operator at all**. Per-name allowance (`<<` alone: 1
REFUSED→BUILDFAIL; every observed name: 1 PASS / 1 DIFF / 12 BUILDFAIL) and a
forced-safe ceiling (5 PASS / 5 DIFF / 30 BUILDFAIL) bound the rung: even an
oracle-perfect predicate cannot be landed. The 30 build failures are a 14-way
`SpValue` method long tail (`size`, `sum`, `round`, `zero`, `<<`, `[]?`, `[]=`
arities, `sp_box` of a user class). Reverted (`git checkout src/codegen_crystal.c`);
the unblock is the `SpValue` method surface plus the boxed-container ivar
declaration. Counts unchanged: PASS 994, DIFF 71, BUILDFAIL 305, REFUSED 6,563
expected.

### M3 iteration 170: the container-poly ivar declaration breaks on reference identity (2026-10-28)

Measured, reverted. Iteration 169 left the container half of the poly-ivar
family (23 of 30 programs: `poly_array` 15, `int_array_array` 3, `sym`/`str`
`_poly_hash` 4) as the next rung: declare an ivar whose analyzer kind is a
container as the boxed spelling (`Array(SpValue)`, `Hash(K, SpValue)`), which
`cr_map_type` cannot spell and `cr_ivar_empty_pin` never reaches. Declaration
alone answered **2 PASS / 2 DIFF / 19 BUILDFAIL** (the failures are the
write-side `must be Array(SpValue), not Array(Int64 | String)` mismatches), and
adding a conditionally emitted `sp_poly_elems`/`sp_poly_hash` pair gated to
literal writes answered **0 PASS / 1 DIFF / 9 BUILDFAIL** (the gate excludes the
two PASSes; what remains is `<< on SpValue` and read-boundary widening). The
DIFFs are the reason it cannot be landed: Ruby arrays are references, so
`@log = log` followed by `@log << x` must be visible through `log`, and a
per-write element-wise copy silently breaks it. The sound version widens the
source containers too — the P21 poly-container representation `cr_map_type`
deliberately defers. Reverted; counts unchanged: PASS 994, DIFF 71,
BUILDFAIL 305, REFUSED 6,563 expected.

### M3 iteration 171: `catch`/`throw` (+5 PASS) (2026-10-28)

Ruby's tag-scoped non-local exit is now translated. A conditionally emitted
`SpThrow < Exception` carries the boxed tag and value; `catch(:tag) { body }`
emits `sp_catch(sp_box(:tag)) do ... end` (the helper answers the block's value,
or the thrown value when the tag matches, and re-raises a non-matching tag so it
reaches the next enclosing catch), and `throw :tag, v` emits
`raise SpThrow.new(...)` (a one-argument throw boxes nil). A scalar destination
unboxes the helper result, the standard boxed-helper rule. Two deliberate
narrowings came out of the first measurement (4 PASS / 2 DIFF / 2 BUILDFAIL):
a user method named `catch`/`throw` wins over the Kernel form, and a `throw`
with no *lexically* enclosing `catch` stays REFUSED by name — Ruby answers
`UncaughtThrowError` there, whose class/equality surface this backend does not
model, and modelling it badly turned `test_issue_3098` into a DIFF.

Measured over all 44 corpus programs that mention either name: **5 PASS / 2
BUILDFAIL / 37 REFUSED, 0 DIFF** (all 5 were REFUSED):
`catch_depth_bounded`, `catch_throw_through_loop`, `nested_catch`,
`range_each_no_block_param`, `throw_method_block_value`. The manifest diff is
exactly those 5 plus the 2 REFUSED→BUILDFAIL programs
(`catch_throw_string_value` — `sum` on a boxed catch value;
`else_runs_ensure` — Crystal rejects `return` inside `ensure`). Expected
adopted-relative counts: **PASS 999**, DIFF 71, BUILDFAIL 307, REFUSED 6,554.

### M3 iteration 172: `equal?` identity (+6 PASS) (2026-10-28)

`equal?` was refused through the blanket "Crystal's Object has no such method"
list. It now emits a conditionally appended `sp_ident(a, b)`: `same?` for
references, class plus `==` for immediates (so `1.equal?(1.0)` is false and
`1.equal?("a")` is false rather than a compile error). Measured over the 23
sole-obstacle programs: **6 PASS / 14 BUILDFAIL / 3 REFUSED, 0 DIFF**. The arm
carries a receiver-type guard (concrete only, not poly/unknown, and neither side
a boxed `SpValue`): without it, `test_box_random_argf` becomes a DIFF, because
the program then reaches `p w.map { |x| x.class }` and renders `Random::PCG32`
where CRuby says `Random` — the `.class`-in-a-block gap, a separate item whose
widening also broke `ARGF` rendering and was reverted. The 14 BUILDFAILs are
honest REFUSED→BUILDFAIL conversions and form a cluster of container-method
seams (`Array#fill`, `Array(T).new(array)`, `<<` on a typed array, `combinations`,
blockless `map`, `#exception`, `Hash#update`, `File#sysread`, `unshift`). Manifest
diff exactly 20 programs (the 6 PASS plus those 14); emitted 1,385 → 1,405.
Expected adopted-relative counts: **PASS 1005**, DIFF 71, BUILDFAIL 321,
REFUSED 6,534.

### M3 iteration 173: the container-method cluster — one translation, two refusals (2026-10-28)

Worked the 14-program cluster iteration 172's `equal?` rung exposed.
**Translated**: `Hash#update` with several hashes (the arm only handled one
argument; `merge!` answers self so `h.merge!(a).merge!(b)` is Ruby's fold —
`test_hash_update_multi_arg` PASSes); `Array.new(array)` as `array.dup` (a
shallow copy, same elements, new identity); `Array.new(n)` with only a size as
`Array(Nil).new(n)` when the analyzer leaves no concrete array kind.
**Refused by name**: `Array#fill(value)` with a value of a different element
kind (Ruby widens the array; a typed Crystal Array cannot hold it —
`test_array_fill_string_alias` and the baseline-BUILDFAIL `test_array_fill_widen`
become named refusals), and `Array.new(arg)` whose argument kind is unknown (the
copy and size spellings differ; `test_array_new_copy`). Measured over the 14:
**1 PASS / 2 REFUSED / 11 BUILDFAIL**, from 14 BUILDFAIL. The 11 are an honest
long tail (element widening for `<<`, the emitted-union fact for `equal?` on
`Int64 | Random::PCG32`, `combinations` on a union, blockless `map`,
`RuntimeError#exception`, a read-before-assignment defect, union `.size`,
`File#sysread`, `unshift` conversion). No baselined-PASS program mentions
`.fill(`, `.update(` or `Array.new(`, so no PASS can regress from these arms.
Expected adopted-relative counts: **PASS 1006**, DIFF 71, BUILDFAIL 320,
REFUSED 6,535.

### M1 closed (iteration 174): the 1,012-PASS baseline (2026-10-28)

The loop-owned full run `20261028-083539` reports **PASS 1,012 / DIFF 71 /
EXITDIFF 2 / BUILDFAIL 320 / BUILDTIMEOUT 0 / REFUSED 6,534** over 7,939
programs. Against the previous 969 baseline the corpus gate reports **0
regressions** and the difference inventory classifies all 71 DIFFs, so
`test/crystal_corpus_baseline.txt` was re-baselined (62 lines changed: 43
programs gained PASS — `array_combination`, `array_combination_block`,
`array_pack_returns_string`, `begin_else_value`, `binary_string_length_bytes`,
`block_tail_rescue_modifier`, `boxed_range_step`, `boxed_string_key_handle`, …
— and none lost; the four former BUILDTIMEOUTs now PASS). M1's criterion
(1,000 PASS, zero regressions, deliberate re-baseline) is met and the milestone
is closed; M3 (zero BUILDFAIL) is the active one. The run is one commit behind
HEAD: iteration 173's cluster arm makes `test_hash_update_multi_arg` PASS and
turns `test_array_new_copy` / `test_array_fill_string_alias` /
`test_array_fill_widen` into named refusals, so the next run should read
1,013 / 71 / 2 / 317 / 0 / 6,536.

### M3 iteration 175: two named refusals, and an arm reverted for a hidden DIFF (2026-10-28)

M3's frontier after the 1,012-PASS adoption is a long tail: the build-failure
survey on run `20261028-083539` reports 320 BUILDFAILs with **273 singletons**
(largest cluster 3), so the work is per-family. Two shapes that cannot be
translated are now refused by name instead of shipped for Crystal to reject: a
**blockless `map` on a concrete Array** (Ruby answers a lazy Enumerator; the
backend's Enumerator is eager and Crystal's `Array#map` needs a block) and
**Ruby's raw binary IO** (`sysread`/`syswrite`/`sysseek` and their outbuf
protocol). Re-running the 320-program list at HEAD also exposed a **hidden
BUILDFAIL→DIFF** the adopted baseline could not see: iteration 173's
`Array.new(n)` → `Array(Nil).new(n)` arm made `test_bundle_poly_b1` build, and
its `Array.new(3) == [nil,nil,nil]` then compares `Array(Nil)` against the
boxed RHS and answers false where Ruby answers true. That arm produced no PASS
anywhere, so it is reverted. Measured over the 320: **1 PASS (the `Hash#update`
fold, now verified), 0 DIFF, 6 REFUSED, 313 BUILDFAIL**. Manifest diff exactly
4 programs; emitted 1,402 → 1,399. Expected adopted-relative counts:
**PASS 1,013**, DIFF 71, BUILDFAIL 317, REFUSED 6,536.

### M3 iteration 176: sorting a poly array with Ruby's comparator (2026-10-28)

A heterogeneous array (`[1, "x", 2]` → `Array(Int64 | String)`) cannot be sorted
by Crystal: `<=>` has no single definition for the union. Ruby compares the
values and raises `ArgumentError` for two incomparable ones, so a conditionally
emitted `sp_cmp_any(x, y) : Int32` now spells that (`String`/`Symbol`/numeric
arms; the raise names both classes through `sp_ruby_class_name`). `sort`/`sort!`
over a `poly_array` receiver route through it, and a **discarded** `min`/`max`
does too (the only observable effect there is the raise; a *used* min/max keeps
its old emission because Ruby's nil-for-empty answer would make every concrete
use site nilable). Both of those narrower forms were measured first and
reverted: unconditional nilable min/max broke two baselined-PASS programs at
their use sites, and a non-nilable sort-then-first turned four PASS programs
into DIFF on the empty answer. `test_sort_mixed_type_raises` PASSes; measured
over the 320-program BUILDFAIL list: 2 PASS / 0 DIFF / 6 REFUSED / 312
BUILDFAIL. Manifest diff exactly 5 programs. Expected adopted-relative counts:
**PASS 1,014**, DIFF 71, BUILDFAIL 317, REFUSED 6,536.

### M3 iteration 177: `<=>` across kinds folds to Ruby's nil (2026-10-28)

Ruby's `<=>` never raises and never fails: for two values of non-comparable
kinds it answers `nil` (`:abc <=> "abc"` → nil), while Crystal rejects the call
outright (`Symbol#<=> takes a Symbol`). With both operand kinds known at compile
time the answer is static, so the emitter folds the pair to the literal `nil`
when the kinds are **scalars** (numeric, String/SpStr, Symbol, Bool) and not in
a comparable pair (two numerics, the same scalar kind, two arrays keep the
native call). The first version folded every non-comparable pair and turned two
BUILDFAIL programs into DIFF — `test_object_spaceship_default` (Ruby's
`Object#<=>` is 0 for the same object) and `test_class_spaceship`
(`Module#<=>` is ancestry order) — so the fold is restricted to the scalar
matrix and object/class kinds keep the native call. `test_issue_3081` PASSes;
measured over the 320-program BUILDFAIL list: 3 PASS / 0 DIFF / 6 REFUSED / 311
BUILDFAIL. No baselined-PASS program contains `<=>`, so the fold cannot regress
one; manifest diff exactly 1 program. Expected adopted-relative counts:
**PASS 1,015**, DIFF 71, BUILDFAIL 317, REFUSED 6,536.

### M3 iteration 178: `sort_by` as Ruby's stable Schwartzian lowering (2026-10-28)

Crystal's native `sort_by` compares its keys with `<=>`, which a union key type
has no definition for — the failure lands inside Crystal's own `Number#<=>`
(`number.cr:233`). `sort_by` with a block over an array receiver now emits
`sp_sort_by_any(recv) { |e| key }`, a conditionally appended lowering that does
what Ruby does: map each element to `{key, index, element}` (the key block runs
once per element, in input order), sort with `sp_cmp_any` on the key and the
index as the stability tiebreak, then take the elements. `sp_cmp_any` gained an
**Array arm** (element-wise, stop at the first difference — Ruby's `Array#<=>`,
which is the multi-key idiom) because array keys otherwise raised. The trigger is
every array receiver, not just a `poly_array` one: `sort_by { |s| [s.length, s] }`
on an `Array(String)` carries the union in the *key*. `test_sort_by_array_key`
PASSes; `test_array_sort_by_schwartzian` gets past the stdlib failure and stops
at the boxed-container boundary instead. Measured over the 320-program BUILDFAIL
list: 4 PASS / 0 DIFF / 6 REFUSED / 310 BUILDFAIL; the four baselined-PASS
programs whose emission changed all still PASS and the one DIFF in the manifest
diff is still DIFF. Manifest diff 13 programs. Expected adopted-relative counts:
**PASS 1,016**, DIFF 71, BUILDFAIL 317, REFUSED 6,536.

### M3 iteration 179: Ruby's numbered `\k<...>` backreferences (2026-10-28)

Ruby's `\k<...>` accepts a name, an absolute group number (`\k<1>`) and a
relative group number (`\k<-1>`); PCRE2, which backs Crystal's regex, reads
`\k<...>` as a *named* reference only and rejects a digit there ("subpattern
name must start with a non-digit"). The literal rewriter — which already
translates Ruby's `\h`/`\H` — now emits `\1` for `\k<1>` and `\g{-1}` for
`\k<-1>`, leaving `\k<name>` untouched. `test_regexp_backref_ignorecase` and
`test_regexp_named_backref` PASS. Measured over the 320-program BUILDFAIL list:
6 PASS / 0 DIFF / 6 REFUSED / 308 BUILDFAIL. No baselined-PASS program contains
`\k<`, so the rewrite cannot regress one; manifest diff exactly 2 programs.
Expected adopted-relative counts: **PASS 1,018**, DIFF 71, BUILDFAIL 317,
REFUSED 6,536.

### M3 iteration 180: `SpStr#equal?` identity (+2 PASS) (2026-10-28)

`test_int_element_alias_not_string` and `test_string_alias_out_of_container`
failed with `undefined method 'equal?' for SpStr`: the `equal?` arm declines a
boxed receiver, so the call emitted natively. `SpStr` now carries Ruby's
identity predicate (`same?` for another `SpStr`, false otherwise) — the wrapper
*is* the mutable String's identity, so this is exact, and both programs PASS.
Measured over the 320-program BUILDFAIL list: 8 PASS / 0 DIFF / 6 REFUSED / 306
BUILDFAIL. `CR_RUNTIME` is emitted into every program, so the manifest moves
wholesale by construction (1,399 hash lines, no status flips) — the same trade
iteration 166 recorded. A conditionally emitted `class SpStr` reopen does not
work: the `equal?` arm never fires for these receivers, so the *native* call is
what gets emitted. Three neighbouring fixes were measured and left alone with
their reasons: String methods on a union receiver (`sub`/`split`), multi-argument
`push` on a boxed carrier, and `sp_send_any` on a specialized parameter — all
three need the emitted-union/container-widening fact. Expected adopted-relative
counts: **PASS 1,020**, DIFF 71, BUILDFAIL 317, REFUSED 6,536.

### M3 iteration 181: typed-hash stores of a foreign kind name their refusal (2026-10-28)

Ruby widens a hash on a foreign key or value (`{:a => 1}["b"] = 2` is a
mixed-key hash); the emitted `Hash(K, V)` cannot hold the pair, so Crystal
rejects the store outright. The emitter now names the shape at the Ruby line
("a Hash store whose key or value kind differs from the receiver's typed Hash")
through a deliberately narrow predicate: only the four fully-typed kinds
(`Hash(String|Int, String|Int)`), only when the receiver is not a pinned/boxed
carrier and not a poly hash parameter (those keep `sp_hash_store_any`), and a
String-ish key/value is accepted for a String side. Measured over the
320-program BUILDFAIL list: 8 PASS / 0 DIFF / 7 REFUSED / 305 BUILDFAIL. The 87
baselined-PASS programs containing an index store all still PASS. Manifest diff
exactly 1 program. Expected adopted-relative counts: **PASS 1,020**, DIFF 71,
BUILDFAIL 316, REFUSED 6,537. The remaining hash-store failures have other
roots (a value side declared `Array(SpValue)` where it should be `SpValue`, and
array stores needing the container widening).

### M3 iteration 182: full run `20261028-102250` adopted (1,015 PASS) (2026-10-28)

The loop-owned full run `20261028-102250` (at `8a0a6df60`) reports **PASS 1,015
/ DIFF 71 / EXITDIFF 2 / BUILDFAIL 311 / BUILDTIMEOUT 0 / REFUSED 6,540** over
7,939 programs. Against the 1,012 baseline the corpus gate reports **0
regressions** and the difference inventory classifies all 71 DIFFs, so
`test/crystal_corpus_baseline.txt` was re-baselined (9 lines: 3 gained PASS —
`hash_update_multi_arg`, `issue_3081`, `sort_mixed_type_raises` — plus 6
BUILDFAIL→REFUSED transitions from iteration 175's named refusals; none lost).
HEAD (`48b8274fd`) is five commits ahead of the run; the changes after it are
verified by their own subsets (`sort_by_array_key` +1, the numbered
backreferences +2, `SpStr#equal?` +2, one hash-store refusal), so the next run
should read **1,020 / 71 / 2 / 316 / 0 / 6,537**.

### M3 iteration 183: three attempts measured and reverted (2026-10-28)

None of the three M3 candidates could be landed; the missing fact is the same in
each. (1) `Hash(K, V)#[]=` through `sp_hash_store_any`: the failing line is the
helper's generic `else` arm, because the receiver is a union whose concrete hash
arm cannot hold the pair — Ruby widens that hash, so the fix belongs in the
analyzer, and the call site cannot refuse it (the union arms are unknown there).
(2) `Exception#message` as a String (`sp_exc_message`, message or class name):
all three programs build and then DIFF for independent reasons (a `time.cr`
crash, `Dir` error text, NaN/nil sort answers), i.e. a BUILDFAIL→DIFF
conversion. (3) Block auto-splat for an unknown yield row: a guarded
`elem.is_a?(Array) ? …` binding made `test_issue_2930` PASS but regressed **6
baselined-PASS** programs, since the array-family proxy row does not describe
what those calls yield. All reverted; counts unchanged.

### M3 iteration 184: `eql?` (+8 PASS) and the string-literal identity guard (2026-10-28)

`eql?` was refused through the blanket name list. It now emits a conditionally
appended `sp_eql(a, b)`: `==` plus Ruby's numeric class strictness (`1.eql?(1.0)`
is false) and a Range arm (endpoints compared with `eql?` plus the end
exclusivity, so `(0..1.0).eql?(0..1)` is false while `==` answers true — without
that arm `test_range_float_end_eql` was a new DIFF). The first measurement also
exposed a latent divergence in iteration 172's `equal?`: Ruby makes every string
literal a distinct frozen String, Crystal interns them, so `s.equal?(t)` for two
literal-derived strings answered true where Ruby says false
(`test_eql_equal`). Two broad guards were rejected (refusing every `TY_STRING`
operand cost 3 baselined PASSes; refusing when both are `TY_STRING` cost 2); the
landed rule refuses identity between two **literal-derived** strings
(`cr_str_literal_value`) and leaves every other shape alone. Measured: the
17-program `eql?` list is **8 PASS / 0 DIFF / 1 REFUSED / 8 BUILDFAIL**, the 7
baselined-PASS `equal?` callers all still PASS, and the manifest diff is 16
programs (none a baselined PASS). Expected adopted-relative counts:
**PASS 1,028**, DIFF 71, BUILDFAIL 316, REFUSED 6,529.

### M3 iteration 185: `then` / `yield_self` (+5 PASS) (2026-10-28)

Ruby's `then` / `yield_self` pass the receiver to the block and answer the
block's value (Crystal's `tap` answers the receiver), so both leave the blanket
refusal list and emit `sp_then(x : T, &block : T -> U) : U forall T, U` — note
`x : T` is required, or Crystal reports "undefined constant T". Two shapes stay
refused: a **blockless** `then` (an Enumerator) and `then` on a **bare empty
container literal** (`{}.then { |h| h[[]] }`), because the block body is what
types the literal and that inference does not reach a literal behind a call —
emitting it turned `test_empty_hash_key_through_tap` into a REFUSED→DIFF (no
output at all). Measured over the candidate set: **5 PASS / 3 REFUSED / 0
DIFF**; no baselined-PASS program contains `.then`/`.yield_self`, and the
manifest diff is those 5. Expected adopted-relative counts: **PASS 1,033**,
DIFF 71, BUILDFAIL 316, REFUSED 6,524.

### M3 iteration 186: full run `20261028-121459` adopted (1,020 PASS) (2026-10-28)

The loop-owned full run `20261028-121459` (at `48b8274fd`) reports **PASS 1,020
/ DIFF 71 / EXITDIFF 2 / BUILDFAIL 305 / BUILDTIMEOUT 0 / REFUSED 6,541** over
7,939 programs. Against the 1,015 baseline the corpus gate reports **0
regressions** and the difference inventory classifies all 71 DIFFs, so
`test/crystal_corpus_baseline.txt` was re-baselined (6 lines: 5 gained PASS —
`int_element_alias_not_string`, `string_alias_out_of_container`,
`sort_by_array_key`, `regexp_backref_ignorecase`, `regexp_named_backref` — and
one BUILDFAIL→REFUSED; none lost). HEAD (`a41aec6b0`) is four commits ahead;
the post-run work is verified by its own subsets (`eql?` +8, `then`/`yield_self`
+5), so the next run should read **1,033 / 71 / 2 / 316 / 0 / 6,524**.

### M3 iteration 187: `String#slice` maps to the index read (+1 PASS) (2026-10-28)

`slice` was refused by name. Ruby's `String#slice` *is* the index read in every
form (Integer, `(start, len)`, Range, Regexp) and the string index path already
carries Ruby's nil answers, so a `TY_STRING`/`TY_STRBUF` receiver now reuses
`cr_emit_index_call` verbatim (`slice!`, and the Hash/Array forms, stay
refused). The array half was measured first and **not** landed: mapping it gave
two REFUSED→DIFF programs (`array_slice_start_oob_nil`,
`array_literal_range_past_end`) whose binaries crash, because `a[start, len]` and
`a[range]` with a start outside `[-len, len]` raise in Crystal where Ruby
answers nil — that is the index path's semantics (the plain `a[4, 1]` lines
beside them have the same problem), and fixing it needs Ruby's out-of-range nil
on array Range reads plus a truncating `(start, len)` helper, gated on
`g->nil_ok`. Measured after the narrowing: 9 sole-obstacle programs **1 PASS / 4
BUILDFAIL / 4 REFUSED, 0 DIFF**; the whole 64-program slice list **0 DIFF**; no
baselined-PASS program calls `.slice(`. Manifest diff 5 programs, all baselined
REFUSED. Expected adopted-relative counts: **PASS 1,034**, DIFF 71,
BUILDFAIL 320, REFUSED 6,520.

### M3 iteration 188: the array index-nil rung measured, nothing landed (2026-10-28)

The follow-up to iteration 187's array half built all four pieces — a
`sp_slice2(a, start, len)` helper (Ruby's truncation and nil, probed against
CRuby on seven forms), the `slice` nil_ok hand-off, array Range reads via
Crystal's `[]?`, and the array `slice` mapping — and every variant was blocked
by a different measurement. Range nilable only in nil-tolerant contexts leaves
`x = a[4..]` raising where Ruby answers nil (a DIFF); making it nilable
everywhere turns `test_array_index_range_variable` (a baselined PASS that reads
`a[range]` through a parameter and returns it) into a BUILDFAIL; restricting it
to literal Ranges restores that PASS and re-breaks the value-position variable
range. Ruby's `a[range]` never raises, so the faithful type is `Array(T)?`, and
the missing fact is flow-sensitive ("this read tolerates nil, or is provably in
range") — the same class as BLOCKERS #22. Everything was reverted; counts
unchanged (PASS 1,020 adopted / 1,034 expected at HEAD, DIFF 71, BUILDFAIL 320,
REFUSED 6,520).

### M3 iteration 189: `Hash#key?` → `has_key?` (+3 PASS) (2026-10-28)

A rebuilt sole-obstacle method histogram has no free table rungs left (`equal?`,
`eql?` and `then` are done). `Hash#key?` is Ruby's `has_key?` exactly, and
Crystal spells only the latter, so the name is translated for hash receivers and
the per-type refusal is removed. The first measurement gave 3 PASS + 1 DIFF:
`test_hash_range_key` diverges on a *Range* key, because Ruby compares hash keys
with `eql?`+hash while Crystal's `has_key?` uses `==`+hash and the two disagree
when the endpoint classes differ (`(1..2).eql?(1..2.0)` false, `==` true) — a
narrow refusal for a Range argument keeps that program REFUSED. Measured after
the narrowing: **3 PASS / 1 REFUSED / 4 BUILDFAIL / 0 DIFF**; no baselined-PASS
program calls `.key?`. `freeze` was also measured (a no-op answering the
receiver): **9 PASS / 2 DIFF**, both DIFFs the frozen-state semantics
(`FrozenError` on mutation), so it stays parked behind a real frozen flag.
Expected adopted-relative counts: **PASS 1,037**, DIFF 71, BUILDFAIL 320,
REFUSED 6,517.

### M3 iteration 190: full run `20261028-144336` adopted (1,034 PASS) (2026-10-28)

The loop-owned full run `20261028-144336` (at `df2be37fd`) reports **PASS 1,034
/ DIFF 71 / EXITDIFF 2 / BUILDFAIL 317 / BUILDTIMEOUT 0 / REFUSED 6,515** over
7,939 programs. Against the 1,020 baseline the corpus gate reports **0
regressions** and the difference inventory classifies all 71 DIFFs, so
`test/crystal_corpus_baseline.txt` was re-baselined (26 lines: **14 gained PASS**
— the `eql?` eight (`eql_on_chain_result`, `matchdata_index_eq`,
`range_equality`, `range_float_end_eql`, `regexp_eq_non_regexp`,
`regexp_equality_options`, `struct_value_equality`, `symbol_eql_equal_poly`), the
`then`/`yield_self` five (`next_in_inner_loop_keeps_outer_value`,
`nil_receiver_tap_then`, `tap_void_receiver`, `then_block_always_breaks`,
`yield_tail_tap_value`) and `string_slice_range` — plus 12 other transitions;
none lost). HEAD (`08481d166`) is one commit ahead (`Hash#key?`, +3), so the next
run should read **1,037 / 71 / 2 / 320 / 0 / 6,517**.

### M3 iteration 191: `Time.at` sub-second forms measured, reverted (2026-10-28)

Crystal's `Time.unix_ns` does take nanoseconds, so `Time.at(1_600_000_000.5)`,
`Time.at(sec, usec)` and a Float expression all translate (the literal's own
decimal text is converted to whole nanoseconds at compile time, since a Float64
cannot round-trip `1234567890.123456789`; the `_i64` suffix is required on every
integer in the expression). With a `Time` arm added to `sp_cmp_any`,
`sort_by { |s| Time.at(…) }` orders by instant exactly as CRuby does. The 11
sole-obstacle programs still gave **0 PASS / 1 DIFF / 5 BUILDFAIL / 5 REFUSED**,
because each then stops on the **Time method surface** the refusal had hidden
(`to_f`, `floor`, `usec`, `round`, `eql?`, and a `sort_by!` path that dies in
Crystal's fiber stack pool). The unit of work is that surface, not the
constructor. Everything was reverted; counts unchanged (PASS 1,034 adopted /
1,037 expected at HEAD, DIFF 71, BUILDFAIL 320, REFUSED 6,517).

### M3 iteration 192: `Array#slice!` in place (+2 PASS) (2026-10-28)

`slice!` was refused for every Array receiver. Ruby removes the slice and
answers it (nil for an out-of-range start or a negative length), which a
conditionally appended helper pair spells: `sp_slice_bang2(a, start, len)` and
`sp_slice_bang_r(a, range)` (begin/end/exclusivity → (start, len), then the same
`delete_at` loop). Three facts came from measurement: a nilable `r.begin`/`r.end`
does not narrow in a ternary, so `.try(&.to_i64)` plus a `te` local are needed;
`slice!` must join the nil_ok hand-off list in `cr_emit_expr` (or
`p a.slice!(9, 2)` is emitted with `.not_nil!` and raises instead of printing
nil); and `slice!` is a separate mutating shape from the `slice` → `[]` mapping.
The 9 sole-obstacle programs give **2 PASS / 7 REFUSED / 0 DIFF**
(`array_slice_bang_bounds`, `array_slice_bang_out_of_range`); the String and
poly-array forms stay refused. No baselined-PASS program calls `.slice!`.
Expected adopted-relative counts: **PASS 1,039**, DIFF 71, BUILDFAIL 320,
REFUSED 6,515.

### M3 iteration 193: `String#slice!` on a mutable buffer (+2 PASS) (2026-10-28)

`String#slice!` removes part of the string in place and answers it; a plain
literal is frozen in Ruby, so only a mutable receiver (`SpStr`, from `+"x"` /
`String.new`) is claimed, and `SpStr`'s `to_s`/`replace` are enough for a
copy-out/cut/rewrite helper family (`sp_str_bang_cut` plus `_i`, `_2`, `_s` for a
substring and `_r` for a Range). Dispatching must test the argument **type**, not
the node kind: a Range held in a variable is a local read (`test_string_slice_bang_many_bindings`
was a build failure until then), and a Regexp argument — `slice!(/re/, n)` — has
no `to_i64`, so non-integer start/length pairs and Regexp-only calls are refused
by name. The 9 sole-obstacle `slice!` programs are now **4 PASS / 5 REFUSED / 0
DIFF** (`array_slice_bang_bounds`, `array_slice_bang_out_of_range`,
`issue_3084`, `string_slice_bang_value`); no baselined-PASS program calls
`.slice!`. Expected adopted-relative counts: **PASS 1,041**, DIFF 71,
BUILDFAIL 320, REFUSED 6,513.

### M3 iteration 194: full run `20261028-154659` adopted (1,039 PASS) (2026-10-28)

The loop-owned full run `20261028-154659` (at `d30c49015`) reports **PASS 1,039
/ DIFF 71 / EXITDIFF 2 / BUILDFAIL 321 / BUILDTIMEOUT 0 / REFUSED 6,506** over
7,939 programs. Against the 1,034 baseline the corpus gate reports **0
regressions** and the difference inventory classifies all 71 DIFFs, so
`test/crystal_corpus_baseline.txt` was re-baselined: **5 gained PASS**
(`array_slice_bang_bounds`, `array_slice_bang_out_of_range`,
`default_nil_param_with_str_return`, `infer_trailing_raise_return`,
`issue_3028`), none lost. The BUILDFAIL count rose by 4 (REFUSED→BUILDFAIL
conversions from the `slice!`/`key?` rungs that exposed their next seam). HEAD
(`3595be73c`) adds `String#slice!` (+2, measured), so the next run should read
**1,041 / 71 / 2 / 320 / 0 / 6,513**.

### M3 iteration 195: SpStr reads and widened-hash `dig`/`values_at` (2026-10-28)

Two of the four seams the last full run exposed (the other two are the parked
parameter widening and nilable ivars). **(1)** `SpStr` carries only the mutators,
so `String.new("abc").include?("b")` emitted `includes?` on the SpStr and failed;
`include?`, `index` and `rindex` now emit `(recv).to_s` plus the string method on
the backing String (one evaluation of the receiver). **(2)** The emitted
`Hash(SpValue, SpValue)` needs boxed keys: `g.dig(nil)` passed a bare nil, so
`dig` and `values_at` box every key when the receiver is the pinned boxed hash,
mirroring the index read; `h.values_at(nil)` on a *concrete* `Hash(Int64, Int64)`
(Ruby answers nil for the missing entry, Crystal rejects the key) is now refused
by name. Measured: `test_receiver_before_arguments` BUILDFAIL→**PASS**,
`test_int_hash_nil_key_lookup` BUILDFAIL→REFUSED, and the 41 baselined-PASS
programs calling `.dig(`/`.values_at(`/`.include?(`/`.index(`/`.rindex(` all still
PASS. Manifest diff exactly those 2 programs. Expected adopted-relative counts:
**PASS 1,040**, DIFF 71, BUILDFAIL 319, REFUSED 6,509.

### M3 iteration 196: the `eql?` guard leaves four programs one rung away (2026-10-28)

The last full run's BUILDFAIL logs name four programs that still hit
`undefined method 'eql?'` after iteration 184: two array ones (a poly-typed
parameter `def e(a, b); a.eql?(b); end` never reaches the helper because the arm
keeps `equal?`'s poly/boxed guards) and two Range ones (`Int64 | Range` operand).
Always translating plus SpValue unboxing turns all four into **DIFF** (Ruby's
`Array#eql?` is class-strict element-wise, and `Array#uniq` compares with
`eql?`+hash so `[1.0, 1].uniq` keeps both while Crystal's `==` collapses them);
adding an Array arm leaves only the `uniq` and the boxed-mixed-literal Range
read. The rung is therefore four pieces — always-translate + unbox, an Array arm,
an `sp_uniq_eql` helper, and the boxed Range read — and none alone yields a PASS
without a DIFF. Reverted; counts unchanged (PASS 1,039 adopted / 1,040 expected
at HEAD, DIFF 71, BUILDFAIL 319, REFUSED 6,509).

### M3 iteration 197: the `eql?` rung built end-to-end, still not landable (2026-10-28)

The whole four-piece rung from iteration 196 was built: `eql?` always
translates (Crystal defines it on nothing), `sp_eql` unboxes an `SpValue` operand
and compares Arrays element-wise with class strictness, and `Array#uniq` routes
through a new `sp_uniq_eql` (Ruby compares with `eql?`+hash, so `[1.0, 1].uniq`
keeps both while Crystal's `==` collapses them). Result on the four programs:
**4 DIFF, 0 PASS.** Two residual semantics the rung does not cover — `uniq`
through a POLY parameter still takes the native path (`def u(a); a.uniq; end`),
and Ruby's `Array#eql?` calls `to_ary` on an operand, which the backend does not
model — so every program lands on a DIFF rather than a PASS. Refusing the poly
shapes keeps them BUILDFAIL but then the two array programs cannot pass either.
Reverted; counts unchanged (PASS 1,039 adopted / 1,040 expected at HEAD,
DIFF 71, BUILDFAIL 319, REFUSED 6,509).

### M3 iteration 198: full run `20261028-163146` adopted (1,042 PASS) (2026-10-28)

The loop-owned full run `20261028-163146` reports **PASS 1,042 / DIFF 71 /
EXITDIFF 2 / BUILDFAIL 319 / BUILDTIMEOUT 0 / REFUSED 6,505** over 7,939
programs. Against the 1,039 baseline the corpus gate reports **0 regressions**
and the difference inventory classifies all 71 DIFFs, so
`test/crystal_corpus_baseline.txt` was re-baselined: **3 gained PASS**
(`issue_3084` and `string_slice_bang_value` from the `slice!` rungs,
`receiver_before_arguments` from the SpStr read methods), none lost. The
BUILDFAIL count held at 319 (`test_int_hash_nil_key_lookup`'s conversion to a
refusal offset the four new seams). HEAD is at this run's commit (`c4f1fab9c`),
so no lag is recorded.

### M3 iteration 199: the Time rung — `Time.at` sub-second forms and the surface (+4 PASS) (2026-10-28)

Iteration 191 showed that translating `Time.at` alone is net-negative because the
programs then stop on the Time *method surface*; both halves landed together.
`Time.at(1_600_000_000.5)` parses the literal's **own decimal text** into whole
nanoseconds (a Float64 cannot round-trip `1234567890.123456789`),
`Time.at(sec, usec)` casts both operands with `.to_i64` (an Int32 operand times an
Int64 literal stays Int32 in Crystal and overflows), and the keyword-offset form
stays refused. The surface adds `nsec`, `usec`, `sec`, `to_f`, and
`round`/`floor`/`ceil` through `sp_time_round` (whole-nanosecond arithmetic with
Ruby's half-away-from-zero rule, rebuilt via `Time.unix_ns(v).in(t.location)`),
plus a `Time` arm in `sp_cmp_any` for the sort_by lowering. The 11 sole-obstacle
programs: **4 PASS / 5 BUILDFAIL / 2 REFUSED, 0 DIFF**. The 13 baselined-PASS
programs mentioning `Time` and the 7 whose manifest entry changed all still PASS.
The refusal canary now uses `Time.at(0, in: "+09:00")` (refused as a keyword hash
in a positional position) since `Time.at(1.5)` translates. Expected
adopted-relative counts: **PASS 1,046**, DIFF 71, BUILDFAIL 317, REFUSED 6,503.

### M3 iteration 200: `Time.at` unit form, and the rest of the surface (2026-10-28)

`Time.at(sec, num, :unit)` scales the second argument by a literal unit
(`millisecond`/`msec` 1e6 ns, `microsecond`/`usec` 1e3, `nanosecond`/`nsec` 1,
`second`/`sec` 1e9) and emits `Time.unix_ns((sec).to_i64 * 1e9 + (num).to_i64 *
mult).to_local`; a non-literal unit and every uncovered shape are refused (which
restored `time_at_unit_form`/`time_to_f_nanosecond_count` to REFUSED rather than
BUILDFAIL). An **unknown literal unit** is `ArgumentError` with Ruby's exact text
(`unexpected unit: milliseconds`), but emitting that raise makes
`time_at_unit_form` a DIFF because the program also prints `to_f` values and
Crystal renders small floats as `5.0e-7` where Ruby prints `5.0e-07` — the Float
renderer, recorded for a future rung, so the raise is not emitted. The 11
sole-obstacle programs: **5 PASS / 3 BUILDFAIL / 3 REFUSED, 0 DIFF**; the one
baselined-PASS `Time.at` caller still PASSes; manifest diff 3 programs, all
baselined REFUSED. The rejection canary now asserts the arm's own Time-shaped
refusal for `p Time.at(0, in: "+09:00")`. Expected adopted-relative counts:
**PASS 1,047**, DIFF 71, BUILDFAIL 317, REFUSED 6,502.

### M3 iteration 201: the Float exponent pad measured, reverted (2026-10-28)

A nine-float probe shows exactly one CRuby/Crystal rendering difference: Ruby
pads a one-digit exponent (`5.0e-07`), Crystal does not (`5.0e-7`); the shortest
digits, `1.0e+20` and `-0.0` already agree. A `SpFlt` wrapper (pads the exponent
in `to_s`/`inspect`) applied at the `p`/`puts`/`print`/`pp` argument sites made
the probe match byte-for-byte, but it cannot land: the analyzer types an
expression `TY_FLOAT` even when its emitted type is `Float64 | Nil`
(`SpFlt.new(nilable)` does not compile), and the 47 baselined-PASS programs whose
emission the change touched still showed **10 BUILDFAIL regressions** after the
nilable field was added. It also cannot reach a float nested in a container
(`p [1.5]` goes through `Array#inspect`). Reverted; the honest fix is a
Ruby-compatible float renderer at the renderer/`SpValue` level, a value-model
piece. Counts unchanged (PASS 1,042 adopted / 1,047 expected at HEAD, DIFF 71,
BUILDFAIL 317, REFUSED 6,502).

### M3 iteration 204: user globals as one class property each (+5 PASS) (2026-10-29)

Ruby globals (`$count`, …) were a blanket refusal ("`$!` is the only global in
the subset"). A whole-tree pre-pass (`cr_scan_globals`, mirroring
`cr_mentions_last_error`) now collects every spellable global with its first
concrete analyzer type, and an emitted `module SpGlob` carries one class property
each: a concrete type gives `T?` (Ruby's unset global is nil) with the read site
appending `.not_nil!` where the use is not nil-tolerant (the `$!` rule), a poly
type gives `SpValue` and writes box. Reads, writes and `||=` are emitted; `$x
op= v` is emitted as a **statement** but **refused as a method tail** — emitting
it there made `test_gvar_opassign_value` answer 10 where Ruby says 8 — and
`&&=`/poly op-assign stay refused. Only identifier-shaped names are claimed
(`$_`, `$1`, `$-w` stay refused). The 180 programs mentioning a global:
**5 PASS / 4 BUILDFAIL / 171 REFUSED, 0 DIFF**; the four baselined-PASS programs
mentioning a `$global` all still PASS. Two honesty canaries that asserted the old
blanket refusal now assert `$x &&= 1` (a capability update, not a weakening).
Expected adopted-relative counts: **PASS 1,052**, DIFF 71, BUILDFAIL 319,
REFUSED 6,497.

### M3 iteration 205: a global `op=` is parenthesised, and the tail form lands (+1 PASS) (2026-10-29)

Iteration 204 refused `$x op= v` as a method tail because it answered 10 where
Ruby says 8. The emitted code showed why: `y = ($n += 3) + 2` became
`y = SpGlob.n = SpGlob.n.not_nil! + 3 + 2` — the assignment was not parenthesised,
so the surrounding operator folded into its right-hand side. With
`(SpGlob.n = SpGlob.n.not_nil! + 3)` the tail and inline forms both agree, so the
tail restriction is removed. `test_gvar_opassign_value` PASSes; the 180 programs
mentioning a global are now **6 PASS / 4 BUILDFAIL / 170 REFUSED, 0 DIFF**.
`$x &&= v` and poly op-assign stay refused (the honesty canaries use the former).
Expected adopted-relative counts: **PASS 1,053**, DIFF 71, BUILDFAIL 319,
REFUSED 6,496.

### M3 iteration 206: full run `20261028-174235` adopted (1,047 PASS) (2026-10-29)

The loop-owned full run `20261028-174235` (at `f65397415`) reports **PASS 1,047
/ DIFF 71 / EXITDIFF 2 / BUILDFAIL 322 / BUILDTIMEOUT 0 / REFUSED 6,497** over
7,939 programs. Against the 1,042 baseline the corpus gate reports **0
regressions** and the difference inventory classifies all 71 DIFFs, so
`test/crystal_corpus_baseline.txt` was re-baselined: **5 gained PASS** — the Time
rung (`issue_2865`, `issue_3089`, `sort_by_time_key`, `time_round_floor_ceil`,
`time_at_subsecond_carry`) — none lost. BUILDFAIL rose 319 → 322 (three
REFUSED→BUILDFAIL conversions from the unit-form narrowing). HEAD
(`194f6880a`) adds the globals work (+6 measured), so the next run should read
**1,053 / 71 / 2 / 319 / 0 / 6,496**.

### M3 iteration 207: push/`<<` answer the receiver (2026-10-29)

Following iteration 205's lesson (an assignment-shaped emission must be
parenthesised when used as an operand), the same sweep found a *statement helper*
used in value position: on a boxed carrier `a.push(3)` emitted
`sp_store_any(recv, x)`, which returns `Nil`, so `b = a.push(3)` was nil where
Ruby answers the array (and the appended element was the only effect). The arm
now emits `recv.tap { |__spz0| sp_store_any(__spz0, x); }` — `tap` evaluates the
receiver once and answers it, the arguments store in order — which also restores
the multi-argument `push(a, b)` form the old code had regressed to a three-argument
call. Measured: the probe matches CRuby; the 172 baselined-PASS programs using
`push(`/`<<` all still PASS, and the 13 baselined-PASS programs among the 46 whose
emission changed all still PASS. No new PASS was measured (the affected programs
were already passing or stop earlier), so the counts are unchanged: **PASS
1,053**, DIFF 71, BUILDFAIL 319, REFUSED 6,496.

### M3 iteration 208: String#chomp/#ord/#chop through CRuby-conformant helpers (+3 PASS) (2026-10-29)

Ruby's `String#chomp` is not Crystal's: a lone trailing `"\r"` stays in Crystal,
there is no paragraph mode (`chomp("")`), and `chomp("\n")` disagrees on
`"\r\n"`. `String#ord` and `String#chop` do not exist in Crystal 1.21 at all, and
Ruby's `ord` raises `ArgumentError.new("empty string")` on `""` (Crystal's
`codepoint_at` answers U+FFFD for a malformed lead byte, where Ruby's BINARY
answer is the byte — the same rule as the C runtime's `sp_utf8_decode`). Three
runtime helpers (`sp_str_chomp`, one- and two-argument, `sp_str_ord`,
`sp_str_chop`) were verified against CRuby over a 95-case matrix (every chomp
form, NUL bytes, multi-byte characters) and are emitted only for a receiver that
is a definite `String`/`StrBuf` and **not a call** — a call's Crystal result can
be `String?` (`gets`, `lines.first`, `s[i]`), where a helper would turn a named
refusal into a run-time `NilAssertionError`. `ARGF#filename` gained a named
refusal (it used to emit `ARGF.filename()`, a guaranteed build error), which
converts `test_argf_class_no_args` BUILDFAIL→REFUSED instead of adding one.
Measured: +3 PASS (`test_issue_3085`, `test_str_ord_empty`,
`test_str_chomp_paragraph_mode`), 0 DIFF, 0 new BUILDFAIL; the 67-program sweep
of every corpus program mentioning `.chomp`/`.ord`/`.chop` is 3 PASS / 64
REFUSED. Manifest: those three NEW-EMIT plus the one NOW-REFUSED. The remaining
family is blocked by `chomp!`/`strip!` (mutable strings), `Integer#chr`,
`ARGF#filename` and nilable-call receivers. Expected: **PASS 1,056**, DIFF 71,
BUILDFAIL 318, REFUSED 6,494.

### M3 iteration 209: `collect`/`collect!` are `map`/`map!` (+3 PASS) (2026-10-29)

Ruby's `Enumerable#collect`/`#collect!` are `#map`/`#map!` under another name;
Crystal spells only the latter, and the emitter's Array shim had `collect` for
the window-chain path but the flat name gate still refused it. `collect` is now
allowlisted (an Array receiver's exact `map` through that shim) and `collect!`
is translated to `map!` for an Array-family receiver that does not define its
own. Two refusals keep the gate honest: a blockless `collect` answers a *labelled
Enumerator*, which Crystal does not reproduce, and `Hash#collect` yields
`[key, value]` Arrays where Crystal has no Hash form. Measured over all 42
corpus programs mentioning the aliases: **+3 PASS** (`test_array_map_bang`,
`test_block_forward_map`, `test_reader_shadows_inherited_def`), 0 DIFF, 0 PASS
lost, and one REFUSED→BUILDFAIL (`test_map_bang_nil_elem`, whose next obstacle
is `sum` on an `Array(Int64 | Nil)`, a separate nilable-fold gap). Manifest: 4
NEW-EMIT + 1 CHANGED (`test_map_bang_widens_element_type`, BUILDFAIL either way).
Expected: **PASS 1,059**, DIFF 71, BUILDFAIL 319, REFUSED 6,492.

### M3 iteration 210: `!~` is Crystal's own (+3 PASS) (2026-10-29)

`!~` was a stale half of the `=~` pair in the name allowlist: Crystal 1.21 has
`String#!~`, `Regexp#!~` and `Object#!~` (which answers `!(self =~ other)`, so a
program's own `=~` is used), all with Ruby's `Bool` answer. Adding the name to
`cr_builtin_ok` is enough to emit `recv.!~(arg)` (valid Crystal, no precedence
trap). Measured over all 22 corpus programs mentioning `!~`: **+3 PASS**
(`test_issue_3019`, `test_not_match_op`, `test_poly_default_reads_param`), 0
DIFF, 0 BUILDFAIL, 2/2 baselined PASS kept; manifest exactly those three
NEW-EMIT. `String#byteslice` was measured in the same iteration and *dropped*:
Crystal's `byte_slice?` matches Ruby except a negative count, but the one-arg
form is missing, and `test_slice_length_overflow` turns REFUSED→DIFF on the
unchecked `ARGV[0]` dynamic index (an open question of its own) — a hidden
divergence is never worth two PASSes. Expected: **PASS 1,062**, DIFF 71,
BUILDFAIL 319, REFUSED 6,489.

### M3 iteration 211: `kind_of?`, `fail`, `one?` and the `is_a?` folds (+6 PASS) (2026-10-29)

`kind_of?` is `is_a?` under another name, `fail` is `raise` under another name,
and `one?` was simply missing from the allowlist; adding all three exposed a
pre-existing `is_a?` bug family. `cr_core_class_name` mapped both `TrueClass`
and `FalseClass` to `Bool` (so `true.is_a?(FalseClass)` answered true), mapped
`Object` to Crystal's `Object` (false for every value type, where Ruby says
true), and left `Numeric` unmapped (Crystal has no `Numeric`, so
`is_a?(Numeric)` was a build error). The is_a?/kind_of? arm now folds
`Object`/`BasicObject` to `true`, `TrueClass`/`FalseClass` to `== true`/`false`,
and `Numeric` to Crystal's `Number`. Also: `Hash#merge` with no argument emits
`.dup` (Ruby answers a copy, Crystal's merge needs an argument), and two named
refusals replace guaranteed build errors — `Hash#slice` and `chr` on a receiver
whose class is not statically known. Measured: family subset (212 programs)
**+5 PASS**; wide subset (816 programs mentioning the affected names) 3 more
REFUSED→PASS and **DIFF→PASS `test_poly_is_a`**, 0 PASS lost, 0 new DIFF.
**+6 PASS total, DIFF 71→70.** `String#getbyte` was measured in the same pass
and dropped (no PASS; both programs stop on unrelated gaps). Expected:
**PASS 1,068**, DIFF 70, BUILDFAIL 319, REFUSED 6,484.

### M3 iteration 212: non-UTF-8 literals emit valid Crystal; `to_h` identity (+3 PASS) (2026-10-29)

Chasing `String#scrub` found an emitter bug, not a method gap: a Ruby literal
with a byte that is not valid UTF-8 (`"\xff"`) was written into the `.cr`
verbatim, and Crystal rejected the whole file ("not a valid Crystal source file:
Unexpected byte 0xff"). `cr_emit_escaped` now validates the slice and, when it
is not valid UTF-8, escapes every high byte as `\xNN` (Crystal decodes it back to
the same byte); a valid slice is copied exactly as before, so no emitted program
changes text. `scrub` (probed byte for byte against CRuby, including the default
U+FFFD), `Hash#to_h` (identity) and `Array#prepend` → `unshift` landed with it.
Measured over all 180 programs mentioning `.codepoints`/`.scrub`/`.prepend`/
`.to_h`: **+3 PASS** (`test_string_scrub`, `test_regexp_sub_gsub_realloc`,
`test_hash_to_h_identity`), 0 lost, 0 new DIFF, one REFUSED→BUILDFAIL
(`test_to_h_on_boxed_hash`, which stops on the poly `to_h`/`merge` union — the
poly arm's nil branch was tried and reverted). `codepoints` and `cycle` were
measured and dropped (they only convert REFUSED→BUILDFAIL on other gaps).
Expected: **PASS 1,071**, DIFF 70, BUILDFAIL 320, REFUSED 6,481.

### M3 iteration 213: full run `20261028-223623` adopted (1,077 PASS) (2026-10-29)

The driver's full corpus run over the six rungs of iterations 207–212 reports
**1,077 PASS, 0 regressions** against the 1,047 baseline, DIFF 70, EXITDIFF 2,
BUILDFAIL 358, REFUSED 6,432 (7,939 programs). The corpus gate is green and
`crystal_diff_inventory.sh` classifies all 70 DIFFs; the one stale row
(`test_poly_is_a`, DIFF→PASS at iteration 211) was removed.

The delta against the previous baseline is honest about what the rungs bought
and what they exposed:

| old → new | programs |
|---|---|
| REFUSED → PASS | 28 |
| DIFF → PASS | 1 |
| BUILDFAIL → REFUSED | 1 |
| REFUSED → BUILDFAIL | 38 |

The 38 REFUSED→BUILDFAIL conversions are the programs whose first obstacle each
rung removed and whose *next* obstacle is a build error (the rung's own
measurement caught the ones inside its family; the rest sit behind a later
obstacle). M3's row count therefore rose 322→358, and converting (or fixing)
those is now the largest single M3 block — the next item.

### M3 iteration 214: `$stdout`/`$stderr`/`$stdin` map to Crystal's IO constants (+3 PASS) (2026-10-29)

The previous run's largest build-error cluster (5 programs) was
`SpGlob.stdout.not_nil!.puts(...)`: iteration 204's globals rung typed every
identifier-shaped `$name` as an `SpGlob` property, so the three IO globals became
`SpValue`s. They are now skipped by the global scan (no dead property), read as
`STDOUT`/`STDERR`/`STDIN` (the same streams, with the `puts`/`print`/`write`/
`flush`/`gets` surface the programs use), and an *assignment* to one keeps a
named refusal (Ruby redirects the IO global; Crystal's constants cannot be
reassigned — the programs that assign are the redirection tests). Measured over
all 74 programs mentioning the three globals: **+3 PASS**
(`test_if_else_void_branch_value`, `test_kernel_puts_nul`,
`test_std_streams_not_reassigned`), 2 BUILDFAIL→REFUSED
(`test_stderr_reassigned_to_stdout`, `test_std_stream_singleton_gc`), 0 lost, 0
new DIFF. This repairs a regression the globals rung introduced rather than
chasing a new gap. Expected: **PASS 1,080**, DIFF 70, BUILDFAIL 356, REFUSED
6,431.

### M3 iteration 215: the IO surface on STDOUT/STDERR/STDIN (+2 PASS) (2026-10-29)

After the globals mapped to the three IO constants, the remaining IO build errors
were all method-shape differences: `IO#write` takes any object (Ruby runs `to_s`)
and several arguments (Crystal takes one Slice and answers Nil), `fileno` is
Crystal's `fd`, `sync` is Crystal's `sync?`, `sync=` takes a Bool where Ruby
takes any value's truthiness, and `eof?` has no non-consuming Crystal form. The
`write` arm now accepts the constants/globals (`cr_recv_is_io_const`), coerces a
non-String argument with `.to_s` and routes the multi-argument form through a
gated `sp_io_write_many`; `fileno`/`sync`/`sync=` are translated; `eof?` is a
named refusal. Measured over the 74 programs mentioning the three globals:
**+2 PASS** this rung (`test_io_handle_value_surface`,
`test_io_write_stdout_stderr`; 5 total including 214's three), 3
BUILDFAIL→REFUSED, 0 lost, 0 new DIFF. The three remaining IO BUILDFAILs are at
the poly boundary (a local holding `[io, counter][i]` needs per-arm dispatch).
`Exception#message` → `.not_nil!` was measured in the same pass and *reverted*:
it built 3 programs that then all diverged on error-message text (BUILDFAIL→DIFF,
no PASS). Expected: **PASS 1,082**, DIFF 70, BUILDFAIL 353, REFUSED 6,432.

### M3 iteration 216: `nil.to_h`/`nil.to_a` (+1 PASS); `include Comparable` and a `delete` yield measured and reverted (2026-10-29)

Ruby's `nil.to_h`/`nil.to_a` answer the empty container; Crystal's `Nil` has
neither, so `nil.to_h == {}` was a build error. The arm emits the backend's
boxed empty container, matching the untyped `{}`/`[]` spelling. Measured over
the 9 programs using them: **+1 PASS** (`test_issue_3040`), 0 lost, no new DIFF.

Two larger rungs were measured and reverted. **`include Comparable` → Crystal's
`Comparable(T)`** (the largest class-body refusal family: 39 of 58 such
programs) gave +6 PASS but 3 REFUSED→DIFF — Crystal's typed `==`/`<=>` cannot
compare against `nil` or a sibling class the way Ruby's dynamic comparison does
(the backend's `sp_cmp_any` exists for exactly that), and `Enumerable` needs an
element type the class body does not carry. **`Array#delete(obj) { |v| }` must
yield `obj`** is a correct one-line fix, but the only program it unblocks then
hits the array-gap family, so it stays reverted until that lands. Expected:
**PASS 1,083**, DIFF 70, BUILDFAIL 352, REFUSED 6,432.

### M3 iteration 217: three candidates measured, none landable (2026-10-29)

No source change. (1) The `Regexp` constant family (27 sole-obstacle programs)
is dominated by `Regexp.new`; `x.is_a?(Regexp)` → `is_a?(Regex)` and a
CRuby-conformant `Regexp.escape` were implemented and measured over all 177
programs mentioning `Regexp` — no status and no emission change, because the
programs refuse earlier at the constant. Crystal's `Regex.escape` is not Ruby's
(probed: Ruby also escapes a literal newline, `#`, and the 17 printable
specials). (2) `String#bytes` → `.map(&.to_i64)` is exact (probed) but changed
no status over 149 programs while churning ~15 passing emissions. (3)
`Struct#to_h { |k, v| }` needs a generated block-taking overload in the Struct
emitter, not a call arm. All reverted; the counts are unchanged.

### M3 iteration 218: full run `20261029-001644` adopted (1,083 PASS) (2026-10-29)

The driver's run over iterations 214–217 reports **1,083 PASS, DIFF 70,
EXITDIFF 2, BUILDFAIL 349, REFUSED 6,435** (7,939 programs), 0 regressions
against the 1,077 baseline. The delta is exactly the measured rungs: 6
BUILDFAIL→PASS (three from the IO globals, two from the IO surface, one from
`nil.to_h`) and 3 BUILDFAIL→REFUSED (`$stdin.eof?` and the two IO-global
reassignment tests). No new DIFF; the 70 DIFFs are all classified and the
inventory has no stale row. The build-error tail is unchanged in shape — nine
clusters of 3 and the rest singletons, all type-model boundaries (boxed stores,
unions, `sp_send_any` boxing, `e.message`'s `String?`), so the next rung has to
be a type-model change rather than a name table.

### M3 iteration 219: boxed-parameter probes, no source change (2026-10-29)

The 349 BUILDFAILs are all type-model boundaries. Two cheap probes were run and
reverted. (1) A named refusal for an index read on a `do ... end` block call
(the `expecting token ')'` cluster, 3 programs) using `cr_node_is_blockcall`
matched 56 emitted programs — four baselined PASS among them — because that
predicate is not the emitter's actual do/end decision; reverted. (2)
Annotating a boxed poly parameter as `SpValue` (the `sp_send_any` cluster) is
the staged `CR_POLY_BOXED` + `CR_POLY_DISPATCH` callee-body work, not a branch
in `cr_emit_param_ann`; reverted. Both clusters, and the Hash-merge,
split-on-union, boxed-store clusters and the poly-boundary IO trio, are rooted
in the same missing **boxed-parameter / union-receiver path** — the next rung,
to be built behind the existing feature switches and measured with a full run.

### M3 iteration 220: `String#swapcase` and `delete_prefix`/`delete_suffix` (+2 PASS) (2026-10-29)

Crystal's `Char` case predicates are Unicode-aware and were probed against CRuby
over the corpus's inputs (`"MixedÄcase"`, `"àÉ"`, `"aßet".upcase -> "ASSET"`,
`"ĉĝĥ".upcase -> "ĈĜĤ"`, `"äöü".capitalize -> "Äöü"`), so `swapcase` is a gated
`sp_str_swapcase` helper (`each_char` with `uppercase?`); the option forms
(`swapcase(:turkic, ...)`) keep their refusal. Ruby's
`delete_prefix`/`delete_suffix` are Crystal's `lchop`/`rchop`, probed for the
matching affix, a non-matching one, an empty affix and an empty receiver, and
are translated for a String receiver with a String argument. Measured over all
42 programs mentioning the three names: **+2 PASS**
(`test_unicode_case_latin1`, `test_string_case_delete_affix`), 0 lost, 0 new
DIFF; manifest exactly two NEW-EMIT. Expected: **PASS 1,085**, DIFF 70,
BUILDFAIL 349, REFUSED 6,433.

### M3 iteration 221: `Object#object_id` (+3 PASS) (2026-10-29)

Crystal defines `object_id` only for reference types, so the scalar ids need a
per-kind helper: CRuby's fixed `nil`/`true`/`false` ids (4/20/0), the tagged
`2n+1` for an Integer (`42.object_id == 85`), a wrapping hash for Float and
Symbol (a plain `.to_i64` raised `OverflowError` for a symbol whose `UInt64`
hash exceeds `Int64::MAX` — caught by the first measurement), and the object
identity for reference types. The arm fires for statically-known receiver kinds
and leaves a poly receiver refused. Measured over all 27 programs mentioning
`object_id`: **+3 PASS** (`test_array_object_id`, `test_object_id_basic`,
`test_object_id_nil_true`), 0 lost, 0 new DIFF. Expected: **PASS 1,088**,
DIFF 70, BUILDFAIL 349, REFUSED 6,430.

### M3 iteration 222: `String#oct` (+2 PASS) (2026-10-29)

CRuby's `String#oct` is a lenient base-8 parse with prefix auto-detection: a
leading `0x`/`0b`/`0o`/`0d` (case-insensitive) selects hex/binary/octal/decimal
while a leading `0` stays octal, a sign may precede the prefix, single
underscores separate digits, a double or trailing underscore ends the number,
and no digits answer 0. Probed over all of those cases. The gated `sp_str_oct`
helper accumulates in `Int128` and converts with `to_i64!` (past-64-bit values
are the analyzer's bignum gap). The first emission used `if … then` in
expression position, which Crystal rejects; building the two target programs
caught it before the gate. Measured over all 6 programs mentioning `.oct`:
**+2 PASS** (`test_string_oct_parse`, `test_str_oct_prefix`), 0 lost, 0 new
DIFF. Expected: **PASS 1,090**, DIFF 70, BUILDFAIL 349, REFUSED 6,428.

### M3 iteration 223: full run `20261029-014342` adopted (1,090 PASS) (2026-10-29)

The driver's run over iterations 218–222 reports **1,090 PASS, DIFF 70,
EXITDIFF 2, BUILDFAIL 349, REFUSED 6,428** (7,939 programs), 0 regressions
against the 1,083 baseline. All 7 gained PASSes are the three measured rungs:
`String#swapcase`/`delete_prefix`/`delete_suffix` (+2), `Object#object_id`
(+3) and `String#oct` (+2). No new DIFF, no new BUILDFAIL; the 70 DIFFs stay
classified and the inventory has no stale row. The build-error tail is
unchanged at 349 (nine clusters of 3 plus singletons, all type-model), so the
boxed-parameter/union-receiver path remains the next structural rung.

### M3 iteration 224: `String#partition`/`#rpartition` (+2 PASS) (2026-10-29)

Crystal's `partition`/`rpartition` answer the same values as CRuby but as a
`Tuple`; Ruby answers an Array, and the difference shows in `.inspect` (the
no-argument method is Object's), `puts` (Ruby's puts flattens an Array and the
backend's `sp_puts` takes one) and `.class` — a plain allowlist entry measured
0 PASS, 1 REFUSED→DIFF and 3 REFUSED→BUILDFAIL. The arm emits
`recv.partition(...).to_a` for a String/StrBuf receiver with a String or Regexp
separator, and for an Array receiver with a block (`Array#partition`); a
non-static receiver keeps the refusal. Measured over all 31 programs mentioning
them: **+2 PASS** (`test_string_partition_regex_and_puts`,
`test_string_rpartition_regex`), 2 REFUSED→BUILDFAIL on unrelated next gaps, 0
lost, 0 new DIFF. An early poly refusal was tried and reverted because it
refused a baselined-PASS program. Expected: **PASS 1,092**, DIFF 70,
BUILDFAIL 351, REFUSED 6,424.

### M3 iteration 225: `between?` and `Symbol#clamp` (+2 PASS) (2026-10-29)

Crystal has no `between?` on anything, and its `Comparable#clamp(min, max)`
returns a bound silently where Ruby raises `ArgumentError.new("min argument
must be less than or equal to max argument")` (verified in the stdlib source).
Gated helpers reproduce Ruby's short-circuit `(self <=> min) >= 0 && (self <=>
max) <= 0`, the exact `"comparison of String with 99 failed"` text for a
wrong-class bound, and Symbol clamp's min>max error. `between?` fires for a
String/StrBuf receiver with String/nil bounds and a Symbol receiver with
Symbol/nil bounds; a bound whose static type is a union keeps the refusal (it
may be a comparable String at run time). Measured over all 75 programs
mentioning `between?`/`clamp`: **+2 PASS** (`test_matchdata_value_varargs_symstr`,
`test_symbol_clamp`), 0 lost, 0 new DIFF; manifest exactly two NEW-EMIT.
Expected: **PASS 1,094**, DIFF 70, BUILDFAIL 351, REFUSED 6,422.

### M3 iteration 226: Struct rendering and `Struct#display` (+1 PASS) (2026-10-29)

A generated Struct printed through Crystal's default `Object#inspect`
(`#<Point:0x… @x=1, @y=2>`) where CRuby prints `#<struct Point x=1, y=2>`, so
every `p`/`puts`/`to_s`/`inspect` of a struct was wrong — a latent divergence
(no currently-emitted struct program prints one, so no status moved). The Struct
emitter now generates `inspect(io)`/`to_s(io)` in Ruby's spelling with each
member's `inspect` (nested names print `::` for the `A__B` mangling).
`Kernel#display` (to_s to stdout, answering nil) lands beside it through a gated
helper, for receivers whose `to_s` this backend renders faithfully: the
non-object kinds and generated Struct classes. An arbitrary user object keeps
its refusal (Ruby's default `Object#to_s` embeds an address). Measured over all
402 programs mentioning `Struct.new` or `display`: **+1 PASS**
(`test_struct_display_to_s`), 0 lost, 0 new DIFF; manifest 39 CHANGED + one
NEW-EMIT. Expected: **PASS 1,095**, DIFF 70, BUILDFAIL 351, REFUSED 6,421.

### M3 iteration 227: `Enumerable#chunk` and the gap-store refusal (+3 PASS) (2026-10-29)

Crystal has no `chunk` (its `chunk_while` is a different algorithm). Ruby's
`chunk { |x| key }` answers an Enumerator of `[key, members]` Arrays and drops
elements whose key is nil; the corpus materializes it with `.to_a`. A gated
`sp_chunk` helper builds `Array(Tuple(U, Array(T)))` (a Tuple renders like
Ruby's Array, so printing and destructuring agree) with the nil-drop rule; only
the `.to_a` shape is translated. Measured over all 17 programs mentioning
`.chunk`: **+3 PASS** (`test_array_slice_when_chunk`, `test_chunk_first_class`,
`test_chunk_slice_float`), 0 lost, 0 new DIFF. The same iteration refuses an
Array gap store (`a[3] = 5` past a 2-element scalar literal) whose reads cannot
carry the padded nil — the existing `cr_scan_gap_arrays` pre-pass widens only
nil-tolerant locals and the raw store crashed with IndexError. The first cut
refused two baselined-PASS object-array programs and was narrowed to the scalar
array kinds. Net: 3 BUILDFAIL→REFUSED, 1 DIFF→REFUSED
(`test_int_elem_operand_order`, whose inventory row goes stale at the next
re-baseline). Expected: **PASS 1,098**, DIFF 69, BUILDFAIL 348, REFUSED 6,422.

### M3 iteration 228: run `20261029-034353` rejected as load-induced (2026-10-29)

The run reported 1,078 PASS with 14 `PASS -> BUILDTIMEOUT` regressions (21
timeouts in all) and was rejected. Evidence: the regressed programs build in
11.7–16.3 s with the current emitter and with the pre-224 worktree (the chunk
helper adds ~2 s to its own three programs), an order of magnitude below the
runner's 300 s budget; and a quiet re-run of all 21 timed-out programs (3 jobs)
gives 20 PASS + 1 DIFF, the DIFF being a baseline DIFF. The run overlapped with
this loop's own parallel subset builds on a host holding a 76 GB process, which
starved the 16-way runner. The baseline is **not** re-baselined — the 1,090 set
stands; the next clean run should read **1,098 PASS / 69 DIFF / 2 EXITDIFF / 348
BUILDFAIL / 6,422 REFUSED**. Loop subset runs stay at 2–3 jobs while a driver
run may be in flight.

### M3 iteration 229: `Array#delete_at` and the no-value `Array#insert` (+1 PASS) (2026-10-29)

Crystal's `delete_at` raises `IndexError` past either end where Ruby answers nil,
and Crystal has no `delete_at?`, so a gated `sp_arr_delete_at` clamps to nil
(negative index counts from the end, as in both languages). Ruby's
`Array#insert(i)` with **no values** answers the receiver unchanged and does not
validate the index (probed: `[1,2].insert(-9)` → `[1,2]`), while Crystal's
`insert` requires a value, so the arm emits the receiver. The padding form
(`insert(i, v)` past the end) still needs nil elements and keeps its refusal.
Measured over all 118 programs mentioning either: **+1 PASS**
(`test_class_name_collision_across_modules`), one REFUSED→BUILDFAIL
(`test_issue_3298`, which advances to an unrelated SpStr-in-array gap), 0 lost,
0 new DIFF. Expected: **PASS 1,099**, DIFF 69, BUILDFAIL 349, REFUSED 6,420.

### M3 iteration 230: three cheap-tail probes, all blocked (2026-10-29)

No source change. (1) A `String#codepoints` arm (blockless `codepoints`, and
the block form as `(recv).tap { |t| t.each_codepoint { … } }` because Crystal's
`each_codepoint` answers nil where Ruby answers the receiver) was implemented;
`test_string_codepoints_block` still refuses at `"é".b` — it needs `String#b`
and the encoding model — and the other codepoints program rejects the `.bytes`
element type. (2) `String#bytes` → `.map(&.to_i64)` is exact (probed: `"hi".bytes.sum`
is 209 in both) but status-neutral over all 149 programs using `.bytes`, so it
was reverted rather than churn them. (3) `String#to_sym`/`#intern` (67 REFUSED
programs) has no Crystal spelling at all — Crystal symbols are compile-time, so
a dynamic-symbol interning table is a value model. The remaining rungs are
value-model work: boxed parameters/union receivers, a string encoding model or
dynamic symbols.

### M3 iteration 231: the `end[...]` trap becomes a named refusal (4 BUILDFAIL→REFUSED) (2026-10-29)

An index read on a `do … end` block call emits `... end[0]`, which Crystal
cannot parse; parenthesizing parses but was measured to build divergent programs
(Float#round's sign, a hang), so the shape is a named refusal. Iteration 219's
attempt keyed on `cr_node_is_blockcall` at the top of `cr_emit_index_call` and
wrongly matched 56 emitted programs (four baselined PASS) because that entry
point also serves the poly-slice/`at`/`slice`/string paths that never emit
brackets. The refusal now sits immediately before the bracket is written, so it
fires only where the invalid text would appear. Manifest delta: exactly four
NOW-REFUSED and nothing else (`test_bundle_hash`, `test_issue_3235`,
`test_string_range_walk_upto`, `test_block_local_widens_map_result`), no PASS
change. Expected: **PASS 1,099**, DIFF 69, BUILDFAIL 345, REFUSED 6,424.

### M3 iteration 232: widened-hash merge and the delete-block yield (3 BUILDFAIL→REFUSED) (2026-10-29)

Ruby widens a Hash when `merge!`/`update` brings a different key/value kind;
Crystal's `Hash(K, V)` is invariant, so a non-empty literal merged into a
widened hash (a poly-hash parameter, or any receiver the analyzer typed
`TY_POLY_POLY_HASH`) cannot type check. That shape is now a named refusal
(the empty-literal `sp_merge_empty` path and the block-form `update` are
untouched): `test_merge_poly_hash_through_param`, `test_polypoly_hash_update`
and `test_rindex_regexp_polypoly_merge` become REFUSED with no PASS change (a
first cut keyed only on parameters caught one of the three). `sp_arr_delete`
now ends `found ? last : yield obj` — Ruby's `delete(obj) { |v| }` yields the
missing object — which retires the "too many block parameters" cluster (no
status change at HEAD: its program is already refused at an array-gap store).
Expected: **PASS 1,099**, DIFF 69, BUILDFAIL 342, REFUSED 6,427.

### M3 iteration 233: `Time#strftime` for probe-verified formats and CRuby's `Time#inspect` (2026-10-29)

Ruby's `Time#strftime` was one blanket refusal, although Crystal's
`Time#to_s(format)` is close to CRuby's directive language. A probe over UTC,
fixed-offset (`+09:00`, `-05:00`, `+05:30`) and single-digit-day instants pins
exactly where the two agree: the plain directives (`%Y %y %C %m %B %b %h %d %e
%j %H %k %I %l %M %S %L %N %z %a %A %s %u %w %G %g %V %D %F %T %R %r %n %t %x
%X %c`) are byte-identical, Crystal spells `%p`/`%P` the *other* way round, its
only flags are `-` on `%m`/`%d` and `^` on `%B/%b/%a/%A`, its only widths are
`3`/`6`/`9` on `%N`, and `%Z %U %W %v %Q %+ %:::z` are not implemented at all
(`%Z` also differs on a fixed-offset Time, where CRuby answers `""`). The
emitter now rewrites a **literal** format whose every directive is in the
verified set — `%p`/`%P` swapped, `%:z`/`%::z` kept — and emits
`(recv).to_s("…")`; any other literal format, and any non-literal one, keeps the
named refusal. A first cut dropped the `%` of a flagged directive (`%^B` became
`^B`); the directive-matrix probe caught it before the corpus run, and the
matrix now agrees byte for byte with CRuby.

`Time#inspect` was latent: Crystal renders `…:20Z` / `…:20+09:00` and all nine
subsecond digits where CRuby writes `…:20 UTC` / `…:20 +0900` and trims trailing
zeros. A conditional `sp_time_inspect` renders CRuby's form (probed over utc,
`+09:00`, `-05:00`, `+05:30`, `+00:00` and 1ns…123456789ns). No emitted program
outside the ones below calls `.inspect` on a `Time` today.

Measured over all 206 programs that mention `Time`: **+1 PASS**
(`test_time_strftime_epoch_zone`), 0 PASS lost, 8 REFUSED→BUILDFAIL (the
nil-argument parameter-widening gap behind the nil-time family, `expected
argument #1 to 'up' to be String, not Nil`, and `Time#iso8601` for
`test_bundle_misc_c_34`) and 1 REFUSED→DIFF (`test_time_year_zero_padded`,
whose loop constructs `Time.utc(10000, 1, 1)`; Crystal's `Time` stops at
9,999 — structural, to be inventoried at the next full run). Manifest delta is
exactly those ten programs (refused→emitted), no changed hashes.
Expected: **PASS 1,100**, DIFF 70, BUILDFAIL 350, REFUSED 6,417.

### M3 iteration 234: nil-argument parameter widening (+9 PASS) (2026-10-29)

A Ruby method parameter accepts nil, but the Crystal annotation comes from the
analyzer's inferred type and only the Int/Float nil bit makes a parameter
nilable, so a call site passing a literal `nil` to a `String`/user-class
parameter emitted Crystal that could not compile (`expected argument #1 to 'up'
to be String, not Nil`). A pre-pass now mirrors the SpStr parameter scanner's
call-site resolution (`cr_callee_scope`, `cr_constructor_scope`,
`Scope->pnames`) and marks every parameter a visible call site passes a literal
`nil` to; `cr_emit_param_ann` emits `T?`, or `(A | B)?` for a union (`X?` binds
to the last member), and the SpStr spelling becomes `(String | SpStr)?`. A
class/module-method call needed a constant-receiver match as well (`M.maybe(nil)`
does not resolve through a constant's inferred type).

The emission manifest is the exact affected set: 23 programs, all CHANGED, none
new. Measured over those 23 vs the adopted baseline: **+9 PASS**
(`test_nil_guard_param_narrow`, five `test_nil_time_return_narrow_*`, and
`test_case_when_nullable_string_class`, `test_hash_eq_nullable_value`,
`test_tools_diff_classify`), 0 PASS lost, and four BUILDFAIL→DIFF conversions
whose crashes are unrelated runtime gaps the build error had hidden
(`sp_send_any` `frozen?`, a boxed `next`, `sp_case_op0` on a user object,
Crystal's own `time.cr` startup) — structural, to inventory at the next full
run — plus one REFUSED→BUILDFAIL (`test_nil_time_return_narrow_logic`, read
before assignment).
Expected: **PASS 1,108**, DIFF 73, BUILDFAIL 336, REFUSED 6,420.

### M3 iteration 235: the fixed Time renderings (+2 PASS) (2026-10-29)

`Time#iso8601`/`#xmlschema`/`#asctime`/`#ctime`/`#httpdate`/`#rfc2822` were
blanket refusals (iso8601 merely built-failed). A probe over UTC, `+09:00`,
`+05:30` and 1ns instants pins each to one rendering: `ctime`/`asctime` are
`to_s("%a %b %e %H:%M:%S %Y")`; `httpdate` is the same format with `.to_utc`
first (Crystal's format is right but does not convert); `iso8601`/`xmlschema`
are `"%Y-%m-%dT%H:%M:%S"` + the requested fraction + `Z` (a UTC instant) or
`%:z` — **`to_rfc3339` is unusable because it converts the instant to UTC**;
`rfc2822` spells a UTC instant `-0000` where `%z` says `+0000`. Fraction digits
truncate, a count above nine appends zeros, a negative count means none
(probed). An argument that is not a statically Integer count is a named
refusal, as is an argument to the zero-argument forms.

End-to-end over local / UTC / `Time.at` instants the 24-line matrix is
byte-identical on the host zone (America/Los_Angeles). Under `TZ=UTC` a *local*
Time differs: CRuby prints `+00:00` (a `Time.at` is not `utc?` even at offset
zero) while the helper's `t.utc?` prints `Z`, and Crystal's `to_local` under
`TZ=UTC` IS `Time::Location::UTC`, so the distinction is not recoverable at run
time — it needs a construction-site "this Time is UTC" fact (open question; the
corpus host is PDT and runs with `tz=-`).

Manifest delta is three programs, all NEW-EMIT: `test_time_asctime` and
`test_time_xmlschema` REFUSED→PASS, `test_boxed_time_round_ctime`
REFUSED→BUILDFAIL (its next obstacle is unrelated).
Expected: **PASS 1,110**, DIFF 73, BUILDFAIL 337, REFUSED 6,417.

### M3 iteration 236: a masgn over a union of array types (+1 PASS) (2026-10-29)

`a, b = cond ? [0, s] : [1, nil]` emits `sp_masgn_at` per target. The two
branches are array literals of different element types, so Crystal types the
`if` as a UNION of array types, which matches neither generic overload
(`Tuple(*T)`, `Array(T)`) — the scalar fallback then answered nil for every
index past 0, whatever the value. The fallback now dispatches on
`x.is_a?(Indexable)` (probed: Crystal's `String`, `Hash` and `Range` are not
`Indexable`, so Ruby's "anything else is one scalar" half is unchanged).

The same program then asserted on `v = sp_masgn_at(...).not_nil!`: `v` is read
only as the value of `next v` in a `select` block, and `cr_gap_read_ok` had no
arm for that (the read's parent is an `ArgumentsNode` whose parent is the
`NextNode`). A `next` value under a PREDICATE iterator (`select`, `reject`,
`filter`, `any?`, `all?`, `none?`, `one?`, `find`, `detect`, `count`) is
consumed for its truthiness, so nil is the answer "false"; a `next` under
map/collect still feeds the element type and stays unsafe.

Manifest delta is 22 programs (one NEW-EMIT, 21 CHANGED — every program emitting
the helper sees the new text). Measured over all 22: **+1 PASS**
(`test_ewi_map_next_boxed_value`), 0 PASS lost, no DIFF.
Expected: **PASS 1,111**, DIFF 73, BUILDFAIL 336, REFUSED 6,417.

### M3 iteration 237: a user class keeps its `upcase` under a poly receiver (+1 PASS) (2026-10-29)

A zero-argument case-mapping call on a poly/union receiver dispatches through
`sp_case_op0`, which had only a `String` arm and a raising fallback — so
`def either(v) = v.upcase; either(Shout.new)` raised `NoMethodError` even though
the program defines `Shout#upcase`. The prelude now appends one `sp_case_op0`
overload per user class that defines `upcase`/`downcase`/`capitalize`/`swapcase`
as an instance method, with `case name` arms for exactly the names that class
defines and the same NoMethodError text otherwise (class methods and modules
skipped; the class name comes from `cr_emitted_class_name`, the spelling
`class X` writes). Crystal monomorphizes an unannotated parameter per call site,
so a union receiver still reaches the class overload.

Manifest delta is exactly one program (CHANGED): `test_toplevel_def_private_on_object`
BUILDFAIL→PASS, output byte-identical to CRuby.
Expected: **PASS 1,112**, DIFF 73, BUILDFAIL 335, REFUSED 6,417.

### M3 iteration 238: run `20261029-083528` adopted (1,113 PASS) (2026-10-29)

The driver's full run over iterations 233–237 is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,113 /
DIFF 72 / EXITDIFF 2 / BUILDFAIL 338 / BUILDTIMEOUT 0 / REFUSED 6,414** over
7,939 programs. `crystal_corpus_gate.sh` against the previous 1,099 baseline
reports **0 regressions**; the 14 gains are the five rungs' measured sets —
strftime (`test_time_strftime_epoch_zone`), the nil-argument parameter widening
(nine: `test_nil_guard_param_narrow`, six `test_nil_time_return_narrow_*`,
`test_case_when_nullable_string_class`, `test_hash_eq_nullable_value`,
`test_tools_diff_classify`), the fixed Time renderings (`test_time_asctime`,
`test_time_xmlschema`), the masgn fix (`test_ewi_map_next_boxed_value`) and the
case-op overload (`test_toplevel_def_private_on_object`).

The run also lands three REFUSED→BUILDFAIL conversions and three new DIFFs;
the latter are now inventoried as structural — `test_time_year_zero_padded`
(time-range: Crystal's `Time` stops at year 9999), `test_string_to_s_store_boxed_local`
(frozen-state: `nil.to_s` is frozen, a String's `to_s` is not) and
`test_user_eq_on_nil_slot` (nil-extension: an object-array gap store). The
inventory check against the run and the agent gate are green.

### M3 iteration 239: an object-array gap store is a named refusal (DIFF→REFUSED) (2026-10-29)

`a = [Tag.new(1)]; a[2] = Tag.new(4)` crashed at run time: Crystal's `Array#[]=`
raises where Ruby pads the hole with nil, and the widening pre-pass
(`cr_scan_gap_arrays`) skipped the local because it derives the element type
from the LITERAL's `TY_POLY_ARRAY` type, for which there is no concrete element
(the LOCAL is `TY_OBJ_ARRAY` and names the class, but the declaration site reads
the literal's type too). The scalar-array rule from iteration 227 — a gap store
the pre-pass did not mark is refused by name — now covers object arrays as well,
excluding PINNED (boxed) arrays whose store already grows and pads through
`sp_arr_idx_store`. Manifest delta is exactly one program,
`test_user_eq_on_nil_slot`: DIFF→REFUSED with the line-anchored reason. The
three pieces a PASS would need (local-type fallback in the scan and in the
declaration, plus the comparison/`case when` read arms) are recorded in the
experiment note; the inventory row for this program goes stale and must be
removed at the next adoption.

### M3 iteration 240: object-array gap stores widen (+1 PASS) (2026-10-29)

The PASS version of iteration 239's refusal, in three pieces. (1) The widening
pre-pass and the declaration both derived the element type from the array
LITERAL node, which is `TY_POLY_ARRAY` for `[Tag.new(1)]`; the LOCAL carries the
narrowed `TY_OBJ_ARRAY` that names `Tag`, so both now fall back to
`cr_local_type` and emit `[Tag.new(1)] of Tag?` + `sp_arr_gap_store`. (2)
`cr_gap_read_ok` accepts the read shapes a nil hole is actually used in: an
equality operand or receiver (`==`/`!=`/`===`), and a `case ... when a[i]`
(whose `[]` node's parent is a `WhenNode`); a method call on the element stays
unsafe. (3) `cr_emit_operand_nn` asserted a nilable operand for EVERY operator;
Ruby raises only for the ordering ones (`nil < 1`), while `nil == x` is false, so
`==`/`!=`/`===` now emit their operands without `.not_nil!` (the literal-nil
exemption is generalized).

Manifest delta is three programs: two CHANGED (`test_hash_eq_empty_literal`,
already BUILDFAIL, and `test_matchdata_index_eq`, PASS and still PASS) and one
NEW-EMIT — `test_user_eq_on_nil_slot` **DIFF→PASS**, byte-identical to CRuby.
Expected: **PASS 1,114**, DIFF 71, BUILDFAIL 338, REFUSED 6,414.

### M3 iteration 241: `String#split` on a union receiver is refused (3 BUILDFAIL→REFUSED) (2026-10-29)

The largest build-fail cluster was `undefined method 'split' for Int64` on a
`(Int64 | String)` receiver. A union with a non-String arm has no Crystal
`String#split`, and Ruby would raise `NoMethodError` there, so the shape is now a
named refusal. The first cut keyed on `TY_POLY`/`TY_UNKNOWN` and refused FOUR
baselined PASSes — a block parameter the analyzer calls poly but whose emitted
value is a `String` (`"a=b".each_line.each_with_object({}) { |raw, cfg|
raw.split("=", 2) }`, `test_issue_3164`). The predicate is
`cr_value_emitted_union` (a real emitted Crystal union) plus
`!cr_any_method_named("split")`. Manifest delta is exactly the three cluster
programs, all BUILDFAIL→REFUSED; `test_split_nil_poly_receiver` shares the error
text but its receiver is not an emitted union and stays a BUILDFAIL.
Expected: **PASS 1,114**, DIFF 71, BUILDFAIL 335, REFUSED 6,417.

### M3 iteration 242: `frozen?` on a boxed value is refused (DIFF→REFUSED) (2026-10-29)

`h["k"].frozen?` on a hash of `SpValue`s lowered to
`sp_send_any(..., "frozen?")`, whose arm table has no `frozen?`, so the program
raised `ArgumentError` at run time (the inventoried `frozen-state` DIFF). Ruby's
frozen state (`nil.to_s` frozen, a String's `to_s` not, literals frozen unless
`+""`) is the model that keeps `freeze`/`frozen?` parked since iterations 168 and
203; folding it to `false` would be wrong for exactly the values that program
pins. The per-type table already refuses `frozen?` for a concrete receiver, and
the boxed-dispatch seam now gets the same line-anchored refusal.
Manifest delta is exactly `test_string_to_s_store_boxed_local`: DIFF→REFUSED, no
PASS change. Its inventory row goes stale and must be removed at the next
adoption.
Expected: **PASS 1,114**, DIFF 70, BUILDFAIL 335, REFUSED 6,418.

### M3 iteration 243: run `20261029-094407` adopted (1,114 PASS) (2026-10-29)

The driver's full run over iterations 239–242 is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,114 /
DIFF 70 / EXITDIFF 2 / BUILDFAIL 335 / BUILDTIMEOUT 0 / REFUSED 6,418** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the previous 1,113 baseline. Its delta is exactly the four measured steps —
`test_user_eq_on_nil_slot` DIFF→PASS (the widened object-array gap store) and
four DIFF/BUILDFAIL→REFUSED conversions (the boxed `frozen?` and the three
`String#split`-on-a-union programs) — and nothing else. Both now-stale inventory
rows are removed; the inventory check against the run and the agent gate are
green.

### M3 iteration 244: union-receiver `sub`/`gsub`/`slice` are refused (7 BUILDFAIL→REFUSED) (2026-10-29)

`cr_value_emitted_union` answers for a local pinned to a union, a paren and a
mixed array literal, but not for a CALL result the analyzer types poly — and the
build-failing `sub`/`slice` receivers are call results: a hash read
(`options.fetch(:protocol, "http")`, whose Crystal result is the hash's value
union) and `Exception#message` (`String?` in Crystal, `String` in Ruby). The
strings-only refusal family now also covers a `fetch`/`[]`/`dig` of a poly hash
and `message` on an exception, and drops `cr_any_method_named` for these arms
(a program may define `def self.sub` while an unrelated String receiver still
needs the refusal; the receiver-class question is `cr_user_method_ok`). Manifest
delta is exactly seven programs, all BUILDFAIL→REFUSED. Measured twice on the
way: the call-result rule alone converted one, and adding the hash/message shapes
converted three; the last cut reaches the two programs that define `sub`.

Expected: **PASS 1,114**, DIFF 70, BUILDFAIL 328, REFUSED 6,425.

### M3 iteration 245: method and global names Crystal cannot spell (2 BUILDFAIL→REFUSED) (2026-10-29)

Crystal's method names must start lowercase — an uppercase name is a CONSTANT and
`def Foo` is a parse error ("expecting any of these tokens … (not 'Foo')") —
while Ruby allows `def Integer(m)` and globals like `$DEBUG`. `cr_emit_method`
now refuses an uppercase method name, and `cr_glob_spellable` refuses an
uppercase first letter in a global, so `$DEBUG` takes the existing "the global
variable '$DEBUG'" refusal at its use site. The alternative for `$DEBUG` —
mangling the accessor to `def self.g_DEBUG` — was measured and reverted: it
builds but DIVERGES (`backtrace && $DEBUG` answers "bt" where Ruby answers
"plain", because a boxed nil is truthy in Crystal), which also uncovered that a
poly global read's Ruby truthiness never reaches the `&&` lowering
(`cr_node_is_spvalue` does not yet route it through `sp_or`/`sp_and`). Manifest
delta is exactly two baselined BUILDFAILs → REFUSED.
Expected: **PASS 1,114**, DIFF 70, BUILDFAIL 326, REFUSED 6,427.

### M3 iteration 246: `eql?`/`equal?` on a union receiver are refused (2 BUILDFAIL→REFUSED) (2026-10-29)

The union-receiver family continues. `sp_eql(a, b)` is generic and would answer
for a union, and widening the `eql?` arm to an emitted union makes
`test_boxed_range_eq_float_range` build — but it then DIVERGES on
`[r, f].uniq.size` and `h[(1.0..10.0)]`: Ruby compares container elements and
hash keys with `eql?`+hash, Crystal's containers with `==`, which is the same
conclusion iteration 197 reached. That translation was reverted. Instead
`eql?`/`equal?` on a receiver whose emitted value is a union (and neither side a
boxed SpValue, and not a user method) is refused by name. Manifest delta is
exactly the two `Int64 | Range` programs, both baselined BUILDFAIL → REFUSED; the
two `Array`-receiver programs stay build errors (a concrete receiver, and their
answer depends on the same container semantics).
Expected: **PASS 1,114**, DIFF 70, BUILDFAIL 324, REFUSED 6,429.

### M3 iteration 247: `Hash#key?` on a boxed value is refused (1 BUILDFAIL→REFUSED) (2026-10-29)

`g = options[group]; g.key?(key)` reads a hash out of a nested literal and calls
`key?` on the boxed value; Crystal spells only `has_key?` and the dispatch seam
has no arm for it, so the program shipped a build error. `key?` on a boxed
receiver (and not a user method) is now refused by name; a typed, unboxed hash
keeps the existing `key?` → `has_key?` remap. Three probes were measured and
reverted: the poly-global truthiness rung (the `g_DEBUG` accessor rename works,
but `$DEBUG` is only ever READ there, so the analyzer records a concrete
`Nil?` slot rather than a poly one — the condition over it is already Crystal's
own truthiness); a `size`/`length` refusal keyed on the boxed flag (it refused
13 baselined PASSes); and an `Array#eql?` refusal behind the `sp_eql` arm (the
two failing programs never reach it). Manifest delta is the one BUILDFAIL.
Expected: **PASS 1,114**, DIFF 70, BUILDFAIL 323, REFUSED 6,430.

### M3 iteration 248: run `20261029-104723` adopted (1,114 PASS, BUILDFAIL 323) (2026-10-29)

The driver's full run over iterations 244–247 is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,114 /
DIFF 70 / EXITDIFF 2 / BUILDFAIL 323 / BUILDTIMEOUT 0 / REFUSED 6,430** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
previous 1,114 baseline. Its delta is exactly the twelve BUILDFAIL→REFUSED
conversions measured in those iterations — the union-receiver `sub`/`gsub`/`slice`
family, the union `eql?`/`equal?` family, the uppercase method/global names and
the boxed `Hash#key?` — with PASS and DIFF unchanged. The inventory check against
the run and the agent gate are green. One gate invocation reported three ledger
cases as "does not compile" and the next passed on the same tree: a transient
parallel-build flake, worth a re-run before any revert.

### M3 iteration 249: poly global truthiness (+1 PASS) (2026-10-29)

`(backtrace && $DEBUG) ? ...` needed three fixes, each measured. (1) An uppercase
global's SpGlob accessor was `def self.DEBUG`, which Crystal parses as a
constant and rejects; every name now goes through `cr_glob_member`, which
prefixes an uppercase-first name (`g_DEBUG`) at the definition and every
read/write. (2) `(a && b)` parses as a ParenthesesNode whose BODY is a
StatementsNode, so the condition lowering never saw the operands:
`cr_emit_cond` now unwraps a single-statement parenthesised body and, when an
operand is a boxed local or a POLY global (an SpValue whose Ruby truthiness
Crystal cannot see), emits `(a && b)` with `.truthy?` on that side. (3) Ruby's
own `$DEBUG`/`$VERBOSE` start **false**, not nil (an unset user global starts
nil), so those two slots initialize to false instead of `SpValue.new(nil)`.

Manifest delta is two programs: `test_unassigned_global_in_and_or` REFUSED→PASS
and `test_and_nullable_container_poly` CHANGED but still BUILDFAIL.
Expected: **PASS 1,115**, DIFF 70, BUILDFAIL 323, REFUSED 6,429.

### M3 iteration 251: `Hash#slice` / `#except` translate (+2 PASS) (2026-10-29)

Found by re-surveying the REFUSAL frontier (2,097 sole-obstacle programs) once
the build-fail tail was exhausted: `Hash#slice` and `#except` had no Crystal
form. Both now lower to helpers. Probed CRuby semantics: slice answers the keys
in ARGUMENT order with missing keys skipped and a repeated key landing once,
except keeps the receiver's order without the listed keys, and both look up with
`eql?`+hash (`{1 => "i"}.slice(1.0)` is empty), so the pick compares with
`sp_eql`. Manifest delta is three baselined REFUSED programs:
`test_hash_slice` and `test_hash_except` PASS, `test_hash_simple_returns` becomes
a BUILDFAIL (it also calls `Hash#to_hash`).
Expected: **PASS 1,117**, DIFF 70, BUILDFAIL 324, REFUSED 6,426.

### M3 iteration 252: `Hash#to_hash` is the receiver (+2 PASS) (2026-10-29)

`Hash#to_hash` answers the RECEIVER, not a copy (`h.to_hash.equal?(h)` is true
and a write through the answer is visible in `h`); Crystal has no
`Hash#to_hash`. It now takes the same identity rule as `Hash#to_h` (iteration
212), which `to_hash` was simply missing. Manifest delta is two baselined
REFUSED programs: `test_hash_to_hash_answers_receiver` and
`test_hash_simple_returns` (which had become a BUILDFAIL on this call at 251)
both PASS, byte-identical to CRuby.
Expected: **PASS 1,119**, DIFF 70, BUILDFAIL 323, REFUSED 6,425.

### M3 iteration 253: run `20261029-120806` adopted (1,119 PASS) (2026-10-29)

The driver's full run over iterations 249–252 is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,119 /
DIFF 70 / EXITDIFF 2 / BUILDFAIL 323 / BUILDTIMEOUT 0 / REFUSED 6,425** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
previous 1,114 baseline. Its delta is exactly the five measured PASSes — poly
global truthiness, `Hash#slice`/`#except`, and the two `Hash#to_hash` programs —
with no losses, and DIFF/BUILDFAIL unchanged. The inventory check against the run
and the agent gate are green.

### M3 iteration 255: `Array#fill(value, range)` grows the array (DIFF→PASS) (2026-10-29)

`[1,2,3].fill(9, 0..9)` answers ten 9s in CRuby; the helper clamped every index
to the existing elements, so the array never grew and the program diverged on one
line. `sp_arr_fill(a, value, start : Range)` now grows contiguously (an index at
or past the end appends the fill value, exactly Ruby's `from <= size` behaviour);
a start past the END, which Ruby pads with nil and so needs a nilable element
type, raises rather than silently truncating. An `Array(T?)` overload that pads
nil was measured first: Crystal unified `T?` with the concrete element type, so it
did not typecheck. Manifest delta is eight programs — `test_array_fill_range`
DIFF→PASS, three baselined PASSes that emit the helper still PASS, four unchanged
BUILDFAILs.
Expected: **PASS 1,120**, DIFF 69, BUILDFAIL 323, REFUSED 6,425.

### M3 iteration 256: `each_slice` short tail nil-fills its block parameters (DIFF→PASS) (2026-10-29)

`[1,2,3,4,5].each_slice(2).map { |a, b| a }` answers `[1, 3, 5]` in CRuby (the
last slice is `[5]`, so `b` is nil); the emitted `a, b = __cr_elem` RAISES
IndexError in Crystal. The splat row now takes each parameter with
`sp_masgn_at(x, i)` and asserts only where `cr_target_all_nil_safe` says the body
needs a non-nil value. The first cut applied that to every splat row and
regressed four baselined PASSes (a Tuple row answers a union of the tuple's
element types through `sp_masgn_at`); only `each_slice` has a variable-length
row (`each_cons` always yields n), so the lowering is restricted to it, with a
new `cr_window_chain_name` to name the window under a blockless `.map` chain.
Manifest delta is four programs: `test_next_value_each_slice` DIFF→PASS,
`test_each_row_boxed_params` still DIFF, the two baselined PASSes that emit an
each_slice splat still PASS.
Expected: **PASS 1,121**, DIFF 68, BUILDFAIL 323, REFUSED 6,425.

### M3 iteration 258: run `20261029-125834` adopted (1,121 PASS) (2026-10-29)

The driver's full run over iterations 255–257 is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,121 /
DIFF 68 / EXITDIFF 2 / BUILDFAIL 323 / BUILDTIMEOUT 0 / REFUSED 6,425** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
previous 1,119 baseline. Its delta is exactly the two DIFF→PASS conversions
measured at 255 and 256 (`test_array_fill_range`, `test_next_value_each_slice`);
BUILDFAIL and REFUSED are unchanged. Both stale inventory rows are removed; the
inventory check against the run and the agent gate are green.

### M3 iteration 259: `Hash#count(item)` counts entries (DIFF→PASS) (2026-10-29)

`Enumerable#count(item)` compares with `==`, and on a Hash the elements are
ENTRIES that Ruby exposes as `[key, value]` Arrays: `{a: 1}.count([:a, 1])` is 1.
Crystal's Hash yields a Tuple, which never equals an Array, so the native call
answered 0. An arm for `count(item)` (no block) on a hash receiver now emits
`sp_hash_count(h, x)`, which counts entries whose `[key, value]` Array equals the
argument (`Array` vs `Array` compares element-wise; anything else is false, as in
Ruby). The `===` predicates (`any?`/`none?`/`one?`) were already exact.
Manifest delta is one program: `test_count_uses_equality` DIFF→PASS.
Expected: **PASS 1,122**, DIFF 67, BUILDFAIL 323, REFUSED 6,425.

### M3 iteration 260: `class X < BasicObject` is refused (DIFF→REFUSED) (2026-10-29)

The emitter drops a builtin superclass from the header, so a BasicObject subclass
inherits Crystal's `Reference`/`Object` and `a.dup` answers where Ruby's blank
slate raises NoMethodError (the canary printed `1` instead of `NoMethodError`).
Crystal has no blank-slate root, so the shape cannot be reproduced
method-for-method; it is now a named refusal at the class header. Eleven corpus
programs mention `< BasicObject`; ten were already REFUSED and are unchanged, and
the manifest delta is exactly `test_basicobject_dup_rescued` DIFF→REFUSED.
Expected: **PASS 1,122**, DIFF 66, BUILDFAIL 323, REFUSED 6,426.

### M3 iteration 261: `Dir.glob` `[!...]` classes are negations (DIFF→PASS) (2026-10-29)

CRuby reads both `[!...]` and `[^...]` as a negated character class; Crystal's
`Dir.glob` reads `[!x]` as the SET {`!`, `x`}, so `a/[!x]/mid.rs` answered the x
directory. The pattern arrives as a value (routed through a method parameter), so
a literal-only rewrite cannot fire: the `Dir.glob` arm now calls a conditional
`sp_glob(pattern)` helper that rewrites a class-opening `[!` to `[^` (skipping
escaped characters) and then calls `Dir.glob(...).sort`. Ruby answers the same for
both spellings, so the rewrite is exact. Manifest delta is seven programs:
`test_dir_glob_patterns` DIFF→PASS, the three baselined PASSes that call
`Dir.glob` still PASS, the other DIFF and two BUILDFAILs unchanged.
Expected: **PASS 1,123**, DIFF 65, BUILDFAIL 323, REFUSED 6,426.

### M3 iteration 262: Float rounding with a runtime ndigits picks the class by value (DIFF→PASS) (2026-10-29)

`Float#round/truncate/floor/ceil` answer an Integer when the ndigits is <= 0 and
a Float when it is > 0. The emitter already did that for a *literal* ndigits
(appending `.to_i`), but a non-literal argument stayed `Float64`, so
`round(0)`/`truncate(0)` printed `3.0` where CRuby prints `3`; the scaling form
also hit `10.0 ** 400 == Inf` and answered `NaN` (then `Arithmetic overflow`).
A non-literal ndigits now routes through conditional `sp_flt_nd_*` helpers
returning `Float64 | Int64`; the scale is clamped (`n > 308` leaves the value,
`n < -308` answers 0), and a `ceil` whose Bignum result cannot be represented
raises instead of answering a wrong 0. Manifest delta is three programs:
`test_float_round_truncate_ndigits` DIFF→PASS, and two baselined PASSes
(`test_float_round_nonliteral`, `test_user_eq_dispatch_fills_default`) that
re-emit the helper unchanged. A 79-program targeted run shows no regressions.
Expected: **PASS 1,124**, DIFF 64, BUILDFAIL 323, REFUSED 6,426.

### M3 iteration 263: zero-argument Array set operations (2 REFUSED→PASS) (2026-10-29)

Ruby's `Array#difference`/`#intersection` with no other array answer a shallow
copy of the receiver (duplicates preserved: `[1, 1, 2].intersection` is
`[1, 1, 2]`), `Array#fetch_values` with no keys answers an empty Array, and
`Array#union` with no argument dedupes. Crystal has none of the four names. The
no-argument forms now emit `.dup`, `Array(SpValue).new` and `.uniq`; `union` is
gated to the homogeneous scalar array kinds, because Ruby dedupes with
hash/eql? while Crystal's `uniq` compares with `==` (2 and 2.0 are distinct to
`eql?` and equal to `==`). `test_array_zero_arg_set_ops` PASSes. Landing it
exposed a hidden wrong arm: `[].sample` emitted `.sample` and raised
`IndexError` where CRuby answers nil, so an empty array LITERAL now answers
`nil` (a constant) and `test_crashers_536` PASSes as well. Manifest delta is
exactly those two programs, both REFUSED→PASS; an 87-program subset over every
corpus file naming these methods loses no PASS.
Expected: **PASS 1,126**, DIFF 64, BUILDFAIL 323, REFUSED 6,424.

### M3 iteration 264: global slots pick one type for declaration and write (4 BUILDFAIL→PASS) (2026-10-29)

The SpGlob declaration falls back to `SpValue` whenever `cr_map_type` declines a
kind (a poly array/hash, nil, unknown), but the read/write sites boxed only when
`glob_types[gi] == TY_POLY`; for those kinds the write emitted a raw
`Array(SpValue)`/`nil` into an `SpValue` setter. `cr_glob_slot_type` now makes
the decision in one place, and a poly CONTAINER keeps a concrete
`Array(SpValue)`/`Hash(K, SpValue)` spelling so a push or index needs no unbox.
`cr_scan_globals` also unifies every observed kind instead of keeping the first
(`$n = nil; $n = 5` is a nullable Integer, not a nil slot), a concrete global
read in a condition no longer asserts (`$pgid ? -$pgid : ...` took the truthy
branch on an unset global), and `sp_ident` unboxes one boxed operand so
`r.equal?($store[0])` sees the same object. That last one also fixes
`test_issue_3227_deep_return`. Manifest delta is 31 programs (16 global ones
plus 15 that re-emit `sp_ident` unchanged in behaviour); a targeted run over
exactly those 31 keeps all 10 baselined PASSes and adds 4. The stray
`DBG cond` fprintf committed with iteration 249 is removed.
Expected: **PASS 1,130**, DIFF 64, BUILDFAIL 319, REFUSED 6,424.

### M3 iteration 265: global containers are pinned carriers (4 BUILDFAIL→PASS) (2026-10-29)

A global whose slot is a poly container is a naked `Array(SpValue)` /
`Hash(String, SpValue)`, but `cr_recv_pin_kind` did not know that, so an element
read of it was not recognised as an `SpValue`: `$a[0] << "!"` emitted a
`<<` on an `SpValue` (a build error) and a hash store on the global went through
the dispatcher's generic branch, which stores a raw value into an `SpValue`
slot. The pin now answers 1/2 from the slot kind, so the boxed shovel arm
(`sp_shovel_boxed`, which appends in place through the SpStr) and the boxed
store apply. A bare empty container written into a concrete slot takes the
slot's spelling (`$fields = {}` is `Hash(String, SpValue).new`), a
statement-position hash store on a K-V global is a typed `h[k] = sp_box(v)`, and
only `Hash(SpValue, SpValue)` boxes its keys on a read. `x.class` on a boxed
value then raised in the dispatch seam, which has no `class` arm, so it now goes
through a conditional `sp_class_of_boxed` (unboxing before the unconditional
name shim). Manifest delta is 11 programs (the global ones); a targeted run over
all 16 global programs reports 8 PASS (the four iteration-264 conversions plus
`test_string_array_global_push`, `test_string_global_array_each_mutation`,
`test_string_global_hash_element_mutation` and
`test_inherited_self_boxed_class`) and 8 BUILDFAIL, no DIFF. The three string
programs are ones the C backend refuses (it cannot share a mutable String
through a global); the boxed carrier keeps the identity, so they match CRuby.
Expected: **PASS 1,134**, DIFF 64, BUILDFAIL 315, REFUSED 6,424.

### M3 iteration 266: bare `Array.new`/`Hash.new` in a typed global slot (BUILDFAIL→PASS) (2026-10-29)

`$wifis = Hash.new` in `test_issue_3205` emitted the value-position boxed empty
hash (`Hash(SpValue, SpValue).new`) into a slot the analyzer had typed
`Hash(String, String)?`, so the store that follows could not typecheck. The
empty-container write arm added at iteration 265 covered `{}`/`[]` literals but
not a bare no-argument `new` on the `Array`/`Hash` constant; it now recognises
that shape and emits the slot's own spelling. Manifest delta is exactly the one
program. A probe that made an `SpStr` write (`$g = +"g"`) pin the global poly
was measured and reverted: the write then fits, but the programs stop on the
poly boundary (`gr2($g)` passes an `SpValue` to a `(SpStr | String)` parameter,
and a yielded boxed block parameter does not reach the boxed shovel arm), which
is the `CR_POLY_BOXED`/`CR_POLY_DISPATCH` rung. Expected: **PASS 1,135**,
DIFF 64, BUILDFAIL 314, REFUSED 6,424.

### M3 iteration 267: the `uniq` block row is no longer shape-gapped (BUILDFAIL→PASS) (2026-10-29)

`a.uniq { |x, y| x }` over an array of pairs raised "too many block parameters
(given 2, expected maximum 1)": Ruby auto-splats each pair, and the emitter's
splat desugar asks `ty_block_yield`, whose `uniq`/`uniq!` array rows carried the
legacy `IRF_GAP_FWD` flag ("ty_block_yield does not read the row"). Clearing it
on the two rows makes the single-element yield visible, so a 2-parameter block
takes the `|__cr_elem| x, y = __cr_elem` row. The flag also gates the analyzer's
boxed-element widening, so the shared analyzer was measured with `make test`
(8,240 pass, 0 fail). Manifest delta is two programs: `test_uniq_block_pair_splat`
BUILDFAIL→PASS and `test_uniq_block` (a baselined PASS) that re-emits the same
call and still PASSes. Two other probes were measured and reverted: `s[i].ord`
on a String index read (correct, but both programs then stop on unrelated build
errors, so it was a REFUSED→BUILDFAIL with no PASS) and a poly `SpStr` global
write (stops on the poly boundary). Expected: **PASS 1,136**, DIFF 64,
BUILDFAIL 313, REFUSED 6,424.

### M3 iteration 268: `each_cons` with a short window nil-fills its block parameters (DIFF→PASS) (2026-10-29)

`c.each_cons(n) { |q, qr| p [q, qr] }` with `n == 1` yields a one-element window;
Ruby auto-splats it and nil-fills `qr`, while the emitter's plain destructure
`q, qr = __cr_elem` raised IndexError. Iteration 256 restricted the nil-safe
`sp_masgn_at` row to `each_slice` because applying it to every splat row
regressed four baselined PASSes whose element is a Tuple. The each_cons element
is always a window ARRAY (never a Tuple), so the row now takes the nil-safe form
for `each_cons` on an array/Range/pinned receiver when the window size is not a
literal at least as large as the block's arity; a literal `n >= pn` keeps the
plain destructure. Manifest delta is four programs:
`test_each_row_boxed_params` DIFF→PASS plus the three baselined PASSes that emit
an each_cons splat, all verified PASS in a targeted run. Expected:
**PASS 1,137**, DIFF 63, BUILDFAIL 313, REFUSED 6,424.

### M3 iteration 269: self-returning iterators on a Range/Hash answer the receiver (4 PASS) (2026-10-29)

Ruby's element iterators answer their RECEIVER from a block call. The emitter's
`tap` wrap claimed only an Array/Hash receiver, so a Range block iterator
answered either Crystal's nil (the analyzer's native path) or the materialized
member Array (the synthesized `recv.to_a.<iter>` path). The wrap now also claims
a Range receiver, and for the synthesized `to_a` hop (marked `made_to_a`) it taps
the INNER Range/Hash receiver -- Crystal's Range and Hash answer the same window
iterators, and the block is still typed from the materialized array. A
user-written `(1..5).to_a.each_slice(2) { }` keeps answering the Array because
the unwrap requires the analyzer's marker. Manifest delta is 8 programs; a
targeted run over exactly those gains four: the two `range_each_slice` DIFFs and
`test_hash_each_entry_literal` become PASS and `test_range_step_block_value` is
REFUSED→PASS, while three baselined PASSes stay PASS and
`test_enumerator_each_entry_receiver` keeps its own Enumerator DIFF.
Expected: **PASS 1,141**, DIFF 60, BUILDFAIL 313, REFUSED 6,423.

### M3 iteration 270: a nested read on a poly container element takes the `?` form (DIFF→PASS) (2026-10-29)

`q["a"][9]` with `q = { "a" => { 1 => "x", 2 => "y" } }` diverged: the inner
`q["a"]` is typed poly by the analyzer but EMITS a concrete
`Hash(Int64, String)`, so the outer read compiled as Crystal's raising `[]`
where CRuby answers nil. A nil-tolerant read (`p`, `puts`, `inspect`, ...) on an
index-read receiver the inference left poly now takes `[]?`; the gate excludes a
BOXED receiver (`cr_node_is_spvalue`), whose `[]?` does not exist (a first cut
regressed `test_poly_slot_typed_array_read`). Manifest delta is 6 programs:
`test_boxed_container_read_at` DIFF→PASS, four baselined PASSes intact, and
`test_nil_hash_param_boxed_as_nil` still BUILDFAIL. A conditional
`sp_autosplat` helper for `test_block_autosplat` was measured and reverted: it
made the parameters nilable and broke nine baselined PASSes whose bodies need a
non-nil value, so the next attempt must narrow on the body's nil tolerance.
Expected: **PASS 1,142**, DIFF 59, BUILDFAIL 313, REFUSED 6,423.

### M3 iteration 271: a boxed Array(SpValue) appends in place through the shovel (DIFF→PASS) (2026-10-29)

`test_empty_hash_int_key_narrowing` stores an empty array into a boxed hash
(`h[5] = []`) and appends through the element (`h[5] << "a"`). The element is an
`SpValue` holding an `SpBox(Array(SpValue))`; `sp_shovel_boxed`'s fallback went
to `sp_scalar_send`, which has no `<<` for a boxed array. The box now appends to
the array it CARRIES (a copy would not be visible through the hash slot), with a
`case av = r.val` / `when Array(SpValue)` narrow; any other boxed value keeps the
scalar dispatch. A first cut used `r.val << x` behind an `&&` condition, which
does not narrow the method result and regressed `test_strbuf_object_return_boxed`,
so the `case` form is required. Manifest delta is 8 programs; a targeted run over
exactly those gains `test_empty_hash_int_key_narrowing` (DIFF→PASS) with all
baselined PASSes intact and `test_ivar_hash_literal_shared_string_values` still
DIFF. Expected: **PASS 1,143**, DIFF 58, BUILDFAIL 313, REFUSED 6,423.

### M3 iteration 272: min/max with a comparator block (DIFF→PASS) (2026-10-29)

`[3,1,4,1,5].min { |a,b| b <=> a }` printed `1` where CRuby prints `5`: the
pop/shift/first/last/min/max arm claimed every no-argument array call without
checking `block`, so the comparator form took the blockless `sp_arr_min` and the
block was silently dropped. Crystal's `min`/`max` take no block at all
(`Array(Int32)#min is not expected to be invoked with a block`), so the arm now
claims min/max only without a block and a comparator form folds through
`sp_min_cmp`/`sp_max_cmp` (`yield(x, m) < 0` / `> 0`), answering the boxed
element (nil on empty) like `sp_arr_min/max`. Manifest delta is 3 programs:
`test_sort_min_max_block_comparator` DIFF→PASS and two still-BUILDFAIL programs
whose first error is elsewhere. Expected: **PASS 1,144**, DIFF 57, BUILDFAIL 313,
REFUSED 6,423.

### M3 iteration 273: run `20261029-185031` adopted (1,144 PASS) (2026-10-30)

The driver's full run at HEAD (`7ca125435`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,144 /
DIFF 57 / EXITDIFF 2 / BUILDFAIL 313 / BUILDTIMEOUT 0 / REFUSED 6,423** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
previous 1,121 baseline. The +23 PASS delta covers iterations 259–272 exactly:
`Hash#count` (+1), `Dir.glob` negated classes (+1), runtime-ndigits Float
rounding (+1), the zero-argument Array set operations (+2), global slot type
consistency (+4), pinned global containers (+4), the bare `Array.new`/`Hash.new`
global slot (+1), the `uniq` block row (+1), `each_cons` short windows (+1), the
self-returning Range/Hash iterators (+4), the nested poly read (+1), the boxed
array shovel (+1) and the min/max comparator block (+1). DIFF falls 68→57 and
BUILDFAIL 323→313; the 11 inventory rows whose programs are no longer DIFF
(`test_basicobject_dup_rescued` is now a named refusal, the rest are PASSes) are
removed, and the inventory check against the run is clean.

### M3 iteration 274: local assignment in value position (3 REFUSED→PASS) (2026-10-30)

`cr_emit_stmt` owns local assignments, but `cr_emit_expr` had no case for one,
so `x = (y = v)`, `f(k = v)` and a parenthesised assignment as a body value hit
the expression fallback ("LocalVariableWriteNode"). Ruby's answer is the
assigned value, so the expression now emits the parenthesised rebinding
(`(name = value)`) and runs the mutable-string/default-hash trackers. The arm is
gated to the two shapes measured to translate cleanly: an assignment in a call
ARGUMENT position, and a parenthesised one enclosed by a statement sequence (or
a body). The broad form was measured first: it also moved `if (m = ...)`
predicates, `&&`/`||` operands, chained writes and `tap`/`then` receivers, whose
programs then exposed unrelated gaps (five DIFFs plus an EXITDIFF), so those
shapes keep the named refusal. Measured over all 148 programs whose why-set
names the kind: three PASSes (`test_array_new_block_discarded_if`,
`test_implicit_reader_push_user_shift`, `test_lvar_reassigned_in_operand`) and
three REFUSED→BUILDFAIL conversions on unrelated next errors; no new DIFF or
EXITDIFF. Manifest delta is exactly those six programs. Expected: **PASS 1,147**,
DIFF 57, BUILDFAIL 316, REFUSED 6,417.

### M3 iteration 275: Integer#chr answers a binary byte; definite-String calls (REFUSED→PASS) (2026-10-30)

`sp_int_chr` was `n.chr.to_s`: Crystal's `Int#chr` UTF-8-encodes the codepoint,
so `200.chr` was two bytes where CRuby answers the single binary byte `\xC8`,
and >255 was a character where Ruby raises `RangeError`. A conditional
`sp_int_chr_b` now answers `String.new(Bytes[n.to_u8])` for 0..255 and raises
Ruby's `RangeError` outside; it is emitted in the POST-body prelude next to the
per-program `RangeError` class (a pre-body placement compiled no helper and
regressed four PASSes), and the old `sp_int_chr` text is left byte-identical so
non-chr programs keep their manifest hash. `cr_recv_definite_str` now accepts a
CallNode whose analyzer type is String/StrBuf for the `chomp`/`ord`/`chop`
helpers, with `gets`/`lines`/`first`/`last` and non-String index receivers
denied (their programs hide unrelated ARGF/line-enumerator gaps). Measured over
the 101 programs mentioning `.ord`/`.chomp`/`.chop`/`.chr`:
`test_string_with_embedded_nul` REFUSED→PASS, `test_io_nul_bytes` and
`test_poly_string_char_index` REFUSED→BUILDFAIL (nilable `data.size`, a
top-level ivar), no new DIFF/EXITDIFF and no PASS lost. Manifest delta is
exactly the nine chr emitters. Expected: **PASS 1,148**, DIFF 57, BUILDFAIL 318,
REFUSED 6,414.

### M3 iteration 276: Array#insert on a literal receiver (REFUSED→PASS) (2026-10-30)

`insert` is refused by the generic name gate (Crystal's insert raises past the
end where Ruby pads with nil), except for the no-value and boxed-value arms.
For a LITERAL receiver with a LITERAL index in range, Crystal's insert is
byte-exact with Ruby, including every negative index down to `-len-1` and
`index == len` (probed). The new arm requires a homogeneous, splat-free literal
array and a value of its element kind (or a poly array) so the store
type-checks. Measured over all 106 programs mentioning `.insert(`:
`test_array_insert_no_values` REFUSED→PASS, no other transition and no PASS
lost; manifest delta is exactly that program. The `String#bytes` projection
(`.map(&.to_i64)`) was measured over its 149 users in the same pass and reverted
as status-neutral. Expected: **PASS 1,149**, DIFF 57, BUILDFAIL 318, REFUSED
6,413.

### M3 iteration 277: Array#fetch_values and the boxed empty-literal prepend (2 REFUSED→PASS) (2026-10-30)

Ruby's `Array#fetch_values(*indexes) { |missing| }` answers the values at the
present indexes, the block's answer (called afresh with the ORIGINAL index,
negative included) for a missing one, and `IndexError` without a block; Crystal
has no such name. The arm emits a boxed helper pair
(`sp_arr_fetch_values`, with and without the block), so the array's element kind
and the block's return kind may differ as in Ruby; it requires every index to
be `TY_INT` and is appended only when used. `test_array_fetch_values_block_literals`
PASSes immediately. `test_array_conformance_batch5` then exposed a hidden build
error: `[].prepend(2, 3)` emitted raw arguments into the boxed
`Array(SpValue).new.unshift(...)`. The boxed-push arm now recognizes an empty
untyped literal as the boxed carrier and knows `prepend` (emitted as
`.unshift`). Measured over all 103 programs mentioning `.fetch_values(`,
`.prepend(` or `.unshift(`: two REFUSED→PASS, no other transition, no PASS lost;
manifest delta is exactly those two programs. Expected: **PASS 1,151**, DIFF 57,
BUILDFAIL 318, REFUSED 6,411.

### M3 iteration 278: run `20261030-081452` adopted (1,151 PASS) (2026-10-30)

The driver's full run at HEAD (`23eee49cf`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,151 /
DIFF 57 / EXITDIFF 2 / BUILDFAIL 318 / BUILDTIMEOUT 0 / REFUSED 6,411** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the previous 1,144 baseline. Its delta is exactly iterations 274–277: seven
REFUSED→PASS (`test_array_new_block_discarded_if`,
`test_implicit_reader_push_user_shift`, `test_lvar_reassigned_in_operand`,
`test_string_with_embedded_nul`, `test_array_insert_no_values`,
`test_array_conformance_batch5`, `test_array_fetch_values_block_literals`) and
five REFUSED→BUILDFAIL on unrelated next errors; DIFF holds at 57, so no
inventory row changes. The inventory check against the run and the agent gate
are green.

### M3 iteration 279: Integer#divmod's Array shape (REFUSED→PASS) (2026-10-30)

Ruby's `Integer#divmod` answers an Array `[q, r]` with floor division; Crystal's
`Int#divmod` answers the same pair as a Tuple, whose `inspect` is `{q, r}` and
whose masgn is a tuple target. The arm emits `recv.divmod(arg).to_a` for an
Integer receiver and an Integer argument (probed: `7.divmod(3)`, `-7.divmod(3)`
and `7.divmod(-3)` all match CRuby's pair); a user-defined `divmod` keeps its
own path and `Float#divmod` (CRuby's flodivmod rounding) stays refused. Measured
over all 32 programs mentioning `.divmod(`: `test_tuple_inspect` REFUSED→PASS,
no other transition and no PASS lost; manifest delta is exactly that program.
Expected: **PASS 1,152**, DIFF 57, BUILDFAIL 318, REFUSED 6,410.

### M3 iteration 280: Hash#values_at / Hash#fetch_values (3 REFUSED→PASS) (2026-10-30)

Ruby's `Hash#values_at` answers an Array and pads a missing key with nil;
Crystal's answers a **Tuple** and raises KeyError. `Hash#fetch_values` had no
Crystal form at all: Ruby answers the values in argument order, raises KeyError
carrying the first missing key (`key not found: <inspect>`, unless a block
answers it), and answers `[]` with no keys. One arm in `cr_emit_call_special`
now routes both names through `sp_hash_values_at` (Array, nil padding) and
`sp_hash_fetch_values` (reusing `sp_hash_fetch`, plus a block overload that
boxes its answer). A widened `Hash(SpValue, SpValue)` boxes its keys; a key of
another kind than a concrete hash's keeps a named refusal (the typed Hash cannot
take it), and so does a default hash (Ruby's `values_at` answers the default,
which the plain helper cannot see). When every requested key is a literal key of
the receiver's only hash literal, `sp_hash_values_at_present` keeps the element
non-nilable, so `values_at(k).each { |v| v << "@" }` binds a concrete `SpStr`.
Measured over all 84 programs mentioning either name:
`test_hash_fetch_keyerror_message`, `test_hash_values_at_appending_block` and
`test_hash_values_at_fetch_values` are REFUSED→PASS, with no other transition,
no PASS lost and no new DIFF; the manifest delta is exactly those three.
Expected: **PASS 1,155**, DIFF 57, BUILDFAIL 318, REFUSED 6,407.

### M3 iteration 281: `instance_of?` and `is_a?(Kernel)` (3 PASS) (2026-10-30)

Ruby's `instance_of?` is the exact-class question, so Crystal's hierarchy-aware
`is_a?` is not a drop-in. The is_a?/kind_of?/instance_of? arm now takes a bare
receiver for `instance_of?` only: a user class (or Struct) takes a runtime
`recv.class == C` (an inherited method still sees `self` as the base class, so a
subclass instance must answer false), a user module and the ancestor names
Object/BasicObject/Numeric/Comparable/Kernel answer `false`, and the exact
builtin classes map to `recv.is_a?(Int | Float64 | String | Symbol | Array |
Hash | Range | Nil | Time)` — exact because the subset has no subclasses of
them, with nil answering false; a boxed scalar keeps its refusal. The same arm
had emitted `is_a?(Kernel)` for Ruby's Kernel module, which Crystal has no
constant for; the Object/BasicObject true fold now includes Kernel. Measured
over all 65 programs mentioning `instance_of?`, `is_a?(Kernel)` or
`kind_of?(Kernel)`: `test_bundle_poly` and
`test_instance_of_in_inherited_method` REFUSED→PASS,
`test_is_a_descendant_runtime` BUILDFAIL→PASS (the Kernel fold), and
`test_nilable_container_class_tests` REFUSED→BUILDFAIL on an unrelated
nilable-ivar gap. No PASS lost, no new DIFF; the manifest delta is exactly those
four programs. Expected: **PASS 1,158**, DIFF 57, BUILDFAIL 318, REFUSED 6,404.

### M3 iteration 282: Float modulo's signed zero, `modulo`, `div`, `/=` (2 PASS) (2026-10-30)

Crystal's `Float#%` is floored but answers `+0.0` where CRuby keeps the
dividend's sign (`-2.0 % 2.0` is `-0.0`), a mixed Integer/Float `%` has no
Crystal overload at all, and `Numeric#modulo` was refused by name. A new
`sp_flt_mod` reproduces CRuby's flodivmod (including an infinite divisor, where
a finite dividend with the opposite sign answers the divisor) and a Float or
mixed `%` routes through it; an all-Integer pair keeps Crystal's already-floored
`%`. `modulo` takes the same path, `Integer#div` emits `//`, and an integer
local's `/=` emits `//=` so floor division keeps the Integer type. Measured over
all 276 programs mentioning `%`, `.modulo(` or `.div(`: `test_float_modulo` and
`test_int_div_mod_pow2_const` REFUSED→PASS; `test_error_protocol_edges` keeps its
DIFF (its `5.0 % 0` now raises like Ruby, but Crystal's exception class renders
`DivisionByZeroError`). No PASS lost, no new DIFF; manifest delta is exactly
those three programs. Expected: **PASS 1,160**, DIFF 57, BUILDFAIL 318,
REFUSED 6,402.

### M3 iteration 283: `.class.to_s`/`.name` rendering maps the exception name (3 PASS) (2026-10-30)

The `.class` shim only fired inside a `p`/`puts`/`print`/`pp` argument, so
`e.class.to_s` in a method body emitted raw Crystal and printed
`DivisionByZeroError` where Ruby answers `ZeroDivisionError`. The arm now also
takes a `.class` whose value is rendered by a `to_s`/`name`/`inspect` parent and
emits a conditional `sp_class_of_exc` that maps that one Crystal-only exception
name (the unconditional prelude stays untouched). Measured over the 71 programs
whose emission changed: `test_error_protocol_edges` DIFF→PASS,
`test_initialize_override_param_inference` and `test_yield_value_per_site`
REFUSED→PASS, and `test_qualified_class_ruby_name` REFUSED→DIFF (structural: a
nested class's flattened Crystal name leaks through `.class.name`; the
inventory row swap is recorded in the re-baseline debt). No PASS lost; the
manifest delta is exactly those 71 programs. Expected: **PASS 1,163**, DIFF 57,
BUILDFAIL 318, REFUSED 6,399.

### M3 iteration 284: Array slice assignment `a[start, len] = value` (1 PASS) (2026-10-30)

The emitter claimed only the two-argument `[]=` (single index / range); the
three-argument slice store was refused by the generic name gate. Crystal's
`Array#[]=` already has both splice overloads and answers the stored value, so
the arm emits it natively with the count through `sp_splice_count` (Ruby raises
IndexError for a negative length where Crystal raises ArgumentError) when the
receiver is a concrete Array and the value fits its element type; an empty `[]`
value is spelled `Array(<elem>).new`. A widened `Array(SpValue)` receiver, an
element-kind mismatch, a value that may be nil, and an array-valued splice on a
statically unknown receiver are named refusals, and the two-argument store with
a possibly-nil value is now refused too (a typed Array cannot hold the nil Ruby
splices in). Measured over the 56 programs with a three-argument store:
`test_array_splice_kinds` REFUSED→PASS and
`test_poly_splice_param_widens_caller` BUILDFAIL→REFUSED; the other three
sole-obstacle programs keep their refusal (to_ary RHS, widened receiver,
nilable value). No PASS lost; manifest delta is that NEW-EMIT, three CHANGED
poly-splice programs and one NOW-REFUSED. Expected: **PASS 1,164**, DIFF 57,
BUILDFAIL 317, REFUSED 6,399.

### M3 iteration 285: nested-class name rendering (1 PASS) (2026-10-30)

The emitter flattens a nested class to one Crystal identifier
(`Brainfuck::Array` is declared `Brainfuck__Array` inside `module Brainfuck`),
so every class name printed was `Brainfuck::Brainfuck__Array` where Ruby answers
`Brainfuck::Array`. A conditional `sp_demangle_class_name` recovers the Ruby
path (a segment starting with `<previous segment>__` loses that prefix), used by
the rendered `.class` shim and by two new arms: `.name`/`.to_s`/`.inspect` on a
`TY_CLASS` constant, and a bare `name` inside a `def self.` body. Both check the
class's own singleton method first (`comp_cmethod_in_chain`) so `def self.name`
wins, as it does in Ruby (the baselined `test_issue_3285_singleton_name_override`
PASS depends on it). Measured over the 78 programs whose emission changed:
`test_qualified_class_ruby_name` DIFF→PASS, no PASS lost. This retires the
iteration-283 inventory row. Expected: **PASS 1,165**, DIFF 56, BUILDFAIL 317,
REFUSED 6,399.

### M3 iteration 286: run `20261030-124333` adopted (1,164 PASS) (2026-10-30)

The driver's full run at HEAD (`316f38828`, iteration 284) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,164 /
DIFF 57 / EXITDIFF 2 / BUILDFAIL 317 / BUILDTIMEOUT 0 / REFUSED 6,399** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the previous 1,151 baseline. Its +13 PASS delta is exactly iterations 279–284:
ten REFUSED→PASS (`test_tuple_inspect`, `test_hash_fetch_keyerror_message`,
`test_hash_values_at_appending_block`, `test_hash_values_at_fetch_values`,
`test_bundle_poly`, `test_instance_of_in_inherited_method`,
`test_float_modulo`, `test_int_div_mod_pow2_const`,
`test_initialize_override_param_inference`, `test_yield_value_per_site`), one
BUILDFAIL→PASS (`test_is_a_descendant_runtime`), one DIFF→PASS
(`test_error_protocol_edges`) and `test_array_splice_kinds` REFUSED→PASS; one
REFUSED→BUILDFAIL (`test_nilable_container_class_tests`, an unrelated nilable
ivar behind the instance_of? fix), one BUILDFAIL→REFUSED
(`test_poly_splice_param_widens_caller`) and one REFUSED→DIFF
(`test_qualified_class_ruby_name`, since fixed at iteration 285). The inventory
rows are swapped to match (its `class-display-name` row replaces
`test_error_protocol_edges`), and both the inventory check against the run and
the agent gate are green. Expected at HEAD after iteration 285: **PASS 1,165**,
DIFF 56, BUILDFAIL 317, REFUSED 6,399.

### M3 iteration 287: exception-class declarations measured and reverted (2026-10-30)

The largest untouched refusal bucket is "the exception class 'X' has no Crystal
equivalent" (118 sole-obstacle programs, 105 naming TypeError, NoMethodError,
NameError, RangeError or FloatDomainError). The emitter already declares and
raises those five classes in its own helpers, so mapping a `rescue` clause onto
them is exact in principle: five names in `cr_exception_name`, a bitmask, and a
conditional declaration after the body. Measured over exactly those 105
programs: **+1 PASS, 85 REFUSED→BUILDFAIL, 18 REFUSED→DIFF**. The build
failures are the finding — the rescue refusal was hiding the body's real gaps
(a boxed method with no Crystal form, an untyped receiver) — and the DIFFs are
new divergences. The rung is therefore parked behind the dynamic-dispatch seam
(an unknown method on a poly/boxed receiver raising Ruby's NoMethodError). No
source change; the manifest and counts are unchanged.

### M3 iteration 288: two nil-boundary bugs (2 PASS) (2026-10-30)

`and_nullable_container_poly`'s `undefined method 'truthy?' for Hash` was a wrong
emission, not a gap: `cr_cond_boxed` treated a pinned-container read as an
SpValue, but that carrier is the naked `Hash(SpValue, SpValue)?`, so the
condition asked `truthy?` on a Hash. A read with a pin kind now keeps Crystal's
own nil/truthiness (an element read still asks `truthy?`). The same program then
exposed a second bug: an ivar assigned straight from a parameter a call site
passes nil to kept its non-nilable declaration, so `@item_pickup = pickup`
(`Pickup?`) could not compile; `cr_ivar_gets_nilable_param` declares such a
concrete-type ivar `T?` (a poly ivar keeps its boxed SpValue spelling — widening
it regressed `test_exception_nonstring_message_typed`). Measured over the 9
programs whose emission changed: `test_cond_and_or_unboxed` and
`test_safe_nav_or_nil` BUILDFAIL→PASS, `test_and_nullable_container_poly`
BUILDFAIL→DIFF (its `items[idx]` on a nullable poly array raises where Ruby
answers nil — the `nil-boundary` family, recorded for the next re-baseline). No
PASS lost. Expected: **PASS 1,167**, DIFF 57, BUILDFAIL 314, REFUSED 6,399.

### M3 iteration 289: `&&`/`||` right operands are nil-tolerant reads (1 PASS) (2026-10-30)

Ruby's `&&`/`||` answer the right operand's VALUE, so a read there is a
nil-tolerant consumption site: `v = items && items[idx]` on a nullable poly
array must answer nil out of range, not raise. The AndNode/OrNode arms now emit
their right operand with `g->nil_ok = 1`, so an index read there takes the
`[]?` form (a call on such a read still asserts). The OrNode arm already did
this for its LEFT operand. Measured: the manifest delta is exactly
`test_and_nullable_container_poly` (the 288 DIFF), which is now a PASS; no PASS
lost, ledger green. Expected: **PASS 1,168**, DIFF 56, BUILDFAIL 314,
REFUSED 6,399.

### M3 iteration 290: run `20261030-140648` adopted (1,168 PASS) (2026-10-30)

The driver's delta run at HEAD (`119170305`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,168 /
DIFF 56 / EXITDIFF 2 / BUILDFAIL 314 / BUILDTIMEOUT 0 / REFUSED 6,399** over
7,939 programs (7,852 reused, 87 rebuilt), with `crystal_corpus_gate.sh`
reporting 0 regressions against the 1,164 baseline. Its +4 PASS delta is
iterations 285–289: `test_qualified_class_ruby_name` DIFF→PASS (the nested-class
name rendering) and `test_cond_and_or_unboxed`, `test_safe_nav_or_nil`,
`test_and_nullable_container_poly` BUILDFAIL→PASS (the nil-boundary truthiness
fix and the nil-tolerant `&&`/`||` read). The inventory drops the
`test_qualified_class_ruby_name` row, so its 56 DIFFs are all classified; the
inventory check against the run and the agent gate are green.

### M3 iteration 291: masgn union targets, truthiness/return reads, `sp_len_any` (1 PASS) (2026-10-30)

`h, err = pair(x)` binds its targets to a union element type, but the union-local
registration only knew a mixed array LITERAL, so `h.size` emitted
`String?#size`. The MultiWriteNode arm now registers the targets when the RHS is
a call typed TY_POLY_ARRAY. Behind it sat two more bugs: `sp_len_any`'s Int arm
raises `NoMethodError`, but a program emitting the helper without another
NoMethodError user had no `class NoMethodError` declaration (the helper did not
compile — `uses_len_any` now declares it), and the masgn target's `.not_nil!`
is now skipped for reads consumed as an if/while predicate, an `&&`/`||`
operand or a `return` value (Prism wraps them in an ArgumentsNode, so the check
walks the grandparent as well as the parent). Measured over the 2 programs whose
emission changed: `test_return_in_begin_value_poly_method` BUILDFAIL→PASS, no
PASS lost. Expected: **PASS 1,169**, DIFF 56, BUILDFAIL 313, REFUSED 6,399.

### M3 iteration 292: a user class named `Box` (21 PASS) (2026-10-30)

The largest mechanical refusal bucket is `a class named 'X' (a Crystal stdlib
type of the same name is a generic and cannot be reopened)` — 42 sole-obstacle
programs, 37 naming `Box` (Crystal has `Box(T)`). The `Value` → `Sp_Value`
mangling already solved the same problem, so `Box` now takes the same spelling
in the class header, a constant read, a `Box::CONST` path prefix and the type
position (`is_a?(Box)` / `rescue Box`), and leaves the stdlib-generic refusal
list. The ledger's `class Box` case pinned the old refusal and now pins the
behavior instead (`expect_agree` on a Box-named class answering its attr);
measured over the 40 changed programs: 20 REFUSED→PASS, one BUILDFAIL→PASS,
15 REFUSED→BUILDFAIL (the next gap behind the class) and 2 REFUSED→DIFF
(the boxed-dispatch seam: `sp_case_op0` lacks an `upcase`/`object_id` arm for an
SpStr). Expected: **PASS 1,190**, DIFF 58, BUILDFAIL 327, REFUSED 6,362.

### M3 iteration 293: the dispatch seam's SpStr arms (2 PASS) (2026-10-30)

The two DIFFs iteration 292 exposed both come from the dispatch seam reaching
the mutable String wrapper with no arm: `x.upcase` on a poly SpStr emitted
`sp_case_op0`, whose fallback raised (an `SpStr` overload now formats the
wrapper's String), and `h[:k].object_id` emitted the boxed
`.sp_send("object_id", ...)`, which has no arm (the seam now claims `object_id`
first, through a conditional `sp_object_id_boxed` with SpStr/String overloads
for the handle and an SpValue overload that unwraps the raw value). Both live
in conditional helper blocks, so the shared runtime prelude and the manifest
stay at the 19 programs that use these shapes: both DIFFs become PASS, no other
transition. Expected: **PASS 1,192**, DIFF 56, BUILDFAIL 327, REFUSED 6,362.

### M3 iteration 294: Array#rotate! / #reverse! are native (3 PASS) (2026-10-30)

The fresh sole-obstacle survey lists `rotate!` and `reverse!` as refused names;
Crystal's `Array#rotate!`/`#reverse!` are the same in-place mutators that answer
the receiver (probed on the negative, out-of-range, empty, single-element and
per-element-kind cases), so the refusal was only a missing arm. The arm claims
both on an Array receiver (object arrays and widened `Array(SpValue)` carriers
included); a user method of the name keeps its own path. Measured over the 4
changed programs: `test_array_rotate_bang_kinds`, `test_bundle_array_b` and
`test_int_array_rotate_window` REFUSED→PASS, and
`test_local_rebind_after_self_returning_mutator` REFUSED→BUILDFAIL on an
unrelated `sp_store_any` gap. Expected: **PASS 1,195**, DIFF 56, BUILDFAIL 328,
REFUSED 6,358.

### M3 iteration 295: run `20261030-151729` adopted (1,195 PASS) (2026-10-30)

The driver's delta run at HEAD (`5bb0d9e8e`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,195 /
DIFF 56 / EXITDIFF 2 / BUILDFAIL 328 / BUILDTIMEOUT 0 / REFUSED 6,358** over
7,939 programs (7,877 reused, 62 rebuilt), with `crystal_corpus_gate.sh`
reporting 0 regressions against the 1,168 baseline. Its +27 PASS delta is
iterations 292–294: twenty-one from the `Box` class mangling, two from the
`SpStr` dispatch arms, three from `Array#rotate!`/`#reverse!`, and
`test_param_ptr_from_callee_slot` / `test_return_in_begin_value_poly_method`
from the masgn/union work; sixteen programs moved REFUSED→BUILDFAIL on the next
gap behind the `Box` class. The inventory needed no change (the two 292 DIFFs
became PASSes) and the gate is green.

### M3 iteration 296: `include Math` at the top level (1 PASS) (2026-10-30)

A top-level `include Math` was refused as an unknown method, so the bare
`sqrt`/`hypot` calls and the `PI`/`E` constants it exposes never translated
(Crystal has no such mixin; `cr_include_decl` already skips it inside a class
body). A pre-scan records the marker, the statement emits nothing, a bare call
to one of Math's module functions maps to `Math.<fn>(...)`, and a bare `PI`/`E`
maps to `Math::PI`/`Math::E` — each with the user-method / user-constant guard
first. The manifest delta is exactly `test_include_math_bare_names`
(REFUSED→PASS). Expected: **PASS 1,196**, DIFF 56, BUILDFAIL 328, REFUSED 6,357.

### M3 iteration 297: Array range/start-len reads answer nil (1 PASS) (2026-10-30)

Ruby's Array read answers nil when a range starts outside [-size, size], when a
`[start, len]` start is out of range, or when the length is negative; the
emitter's fresh reads used Crystal's raising `[]`. Crystal's `a[range]?` matches
Ruby on every probed case and `a[start, len]?` matches except the negative count
(ArgumentError there), so: a Range index (literal or variable) takes `[]?` in a
nil-tolerant position, a two-Integer `[start, len]` pair takes the new
`sp_arr_slice2` (nil for a negative length, else `[]?`), a constant-length array
with a literal range whose start is provably outside [-size, size] takes `[]?`,
and `Array#slice` routes through the index read like `String#slice`. Measured
over the 8 changed programs: `test_array_slice_start_oob_nil` REFUSED→PASS,
`test_array_literal_range_past_end` REFUSED→DIFF (its second write from a
variable range is not nil-tolerant yet) and one REFUSED→BUILDFAIL; no PASS lost.
Expected: **PASS 1,197**, DIFF 57, BUILDFAIL 329, REFUSED 6,356.

### M3 iteration 298: three probes measured and reverted (2026-10-30)

No source change. (1) Counting an `if x` predicate read as nil-safe in the
nil-use tally changed one unrelated emission and left
`test_array_literal_range_past_end`'s nilable declaration unfixed (the unsafe
read is in the `&.` desugar). (2) A guarded-read parent-chain helper was dead on
arrival (the scan already narrows reads). (3) `Array#intersect?` over `sp_eql`
un-refused both targets, but they fail on the `end,` parse trap and on
`Array#difference` over a union — 0 PASS, 2 REFUSED→BUILDFAIL. All three were
reverted; the manifest and the counts are unchanged.

### M3 iteration 299: the class-value `new` arity gap (2026-10-30)

No source change. Three of the sixteen REFUSED→BUILDFAIL programs behind the
`Box` mangling fail on `wrong number of arguments for 'Sp_Box.new' (given 1,
expected 0)`: a class with no `initialize` called with arguments must raise
Ruby's ArgumentError at run time, but the synthesized zero-argument
`initialize` makes it a compile error. The constant-receiver case is a small
guard on `cr_class_init_in_body`; the class-value case (`[Box].map { |c|
c.new(3) }`) needs a per-class arm in a class-value `new` dispatch that does not
exist, and the analyzer's TY_CLASS carries no class id for a block parameter.
The item is parked with its measurement.

### M3 iteration 300: run `20261030-160515` adopted (1,197 PASS) (2026-10-30)

The driver's delta run at HEAD (`4130f54a6`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,197 /
DIFF 57 / EXITDIFF 2 / BUILDFAIL 329 / BUILDTIMEOUT 0 / REFUSED 6,354** over
7,939 programs (7,930 reused, 9 rebuilt), with `crystal_corpus_gate.sh`
reporting 0 regressions against the 1,195 baseline. Its delta is exactly
iterations 296–297: `test_include_math_bare_names` and
`test_array_slice_start_oob_nil` REFUSED→PASS,
`test_array_literal_range_past_end` REFUSED→DIFF (inventoried as
`nil-boundary`/`structural`) and one REFUSED→BUILDFAIL. The inventory gains that
row, so all 57 DIFFs are classified, and the gate is green.

### M3 iteration 301: Ruby's `%b`/`%B` binary conversion (1 PASS) (2026-10-30)

`test_format_binary`, a DIFF, pins CRuby's binary conversion: `%B` uppercase
(Crystal's sprintf rejects it outright) and the two's-complement `..` notation
for negatives (Crystal prints `-101`). A conditional `sp_fmt_bin(v, flags,
width, prec, upper)` reproduces CRuby's answers — validated standalone against
all 49 of the test's cases, which exposed one rule: with `#` the zero-pad width
excludes the `0b` prefix. The emitter rewrites a LITERAL format's binary
directives to `%s` and passes the pre-rendered value in `format`/`sprintf` and
in `String#%` (including a literal-array argument, one value per directive); a
non-literal format, a `*` width, a count mismatch or a String argument keeps
the existing path. The manifest delta is exactly `test_format_binary`
(DIFF→PASS). Expected: **PASS 1,198**, DIFF 56, BUILDFAIL 329, REFUSED 6,354.

### M3 iteration 302: array-literal splats (2 PASS) (2026-10-30)

The fresh sole-obstacle survey lists `SplatNode` for 23 programs, many of them
`[7, *xs].max` style array literals; Crystal's own array literal accepts the
same splat with the same element-type unification (probed), so the emitter now
writes `*(<expr>)` for a splat element. A CALL splat is left alone: Crystal
rejects an Array for a fixed-arity callee ("argument to splat must be a
tuple"), so only a variadic target could take it. Measured over the 6 changed
programs: `test_array_literal_splat_keeps_nil` and `test_multi_break_values`
REFUSED→PASS, four REFUSED→BUILDFAIL on the next gap behind the splat. Expected:
**PASS 1,200**, DIFF 56, BUILDFAIL 333, REFUSED 6,348.

### M3 iteration 303: Ruby `alias` as a forwarding method (measured, reverted) (2026-10-30)

`alias new old` in a class body is one of the "side-effecting statement" refusals
(129 sole-obstacle programs, 9 with an `alias`). Crystal's `alias` is a TYPE
alias, so the copy was emitted as a zero-argument forwarding method. It
un-refused the four alias programs but gained no PASS: three need the aliased
method's block/parameter shape and `test_alias_to_reader_call` answers
differently. Reverted; a correct alias needs the aliased method's parameter
shape, which is parked.

### M3 iteration 304: min/max over a boxed-union array (measured, not landed) (2026-10-30)

The splat rung exposed `[7, *[]].max`: the literal unifies to
`Array(Int64 | SpValue)` (an empty literal is the boxed `Array(SpValue)`) and
the runtime's `sp_arr_max(a : Array(T))`, whose `a.max` cannot compare such an
element, fails to build. Comparing through `sp_cmp_any` (plus an SpValue
unboxing it lacks) is the fix, but `sp_arr_max`/`sp_arr_min` are in the
UNCONDITIONAL runtime block while the comparator is conditional, so the change
re-emits all 1,591 emitted programs and broke a program that emits the helper
without the comparator. Reverted; it needs the min/max helpers and the
comparator behind one conditional flag.

### M3 iteration 305: run `20261030-164439` adopted (1,200 PASS) (2026-10-30)

The driver's delta run at HEAD (`5e377a8c1`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,200 /
DIFF 56 / EXITDIFF 2 / BUILDFAIL 333 / BUILDTIMEOUT 0 / REFUSED 6,348** over
7,939 programs (7,932 reused, 7 rebuilt), with `crystal_corpus_gate.sh`
reporting 0 regressions against the 1,197 baseline. Its delta is exactly
iterations 301–302: `test_format_binary` DIFF→PASS and
`test_array_literal_splat_keeps_nil`, `test_multi_break_values` REFUSED→PASS,
plus four REFUSED→BUILDFAIL on the tail behind the splat. The inventory loses
`test_format_binary`'s row (now a PASS), so all 56 DIFFs are classified and the
gate is green.

### M3 iteration 306: an ivar assignment in value position (4 PASS) (2026-10-30)

The sole-obstacle survey lists `InstanceVariableWriteNode` for 19 programs; the
first is the endless-method idiom `def initialize(x) = (@x = x)`, which
`cr_emit_expr` had no case for (only the statement emitter did). The arm emits
`(@x = value)` for the two shapes the local-write arm measured — a parenthesised
body value and a call argument — and keeps `cr_refuse_ivar_context` for a
class-method/top-level ivar. Measured over the 19 changed programs: four
REFUSED→PASS (`test_array_new_fill_rooted`, `test_kernel_integer_true_message`,
`test_nested_ensure_self`, `test_scalar_builtin_call_receiver_widens`), fourteen
REFUSED→BUILDFAIL on the next gap behind the idiom and one REFUSED→DIFF (a
`+"..."` parameter shape). A follow-up in the same rung makes the arm's fallback
an explicit named refusal: a `break` skipped the switch's default case and
silently emitted nothing, so `@a = @b = {}` (the chain shape the arm does not
claim) produced `@a = ` — invalid Crystal. The fallback now names the construct,
which turns `test_issue236_chain_empty_literal` and
`test_chained_ivar_write_call_rhs` back into refusals (BUILDFAIL→REFUSED).
Expected: **PASS 1,204**, DIFF 57, BUILDFAIL 345, REFUSED 6,331.

### M3 iteration 308: translated names pass the allowlist gate (2 PASS) (2026-10-30)

`Array#prepend` (Ruby's `unshift`) has a translation in `cr_translate_name`, yet
`["x"].prepend("a")` was refused: the allowlist gate in `cr_emit_call` runs
BEFORE the translation, so a name whose Crystal spelling differs was refused
when the Ruby spelling was not allowlisted — the translation was unreachable for
exactly those names. The gate now computes the translated name first and asks
the allowlist about the Crystal spelling. Measured over the 2 changed programs:
`test_typed_unshift_arg_order` and `test_hash_select_reject_integer_block_value`
REFUSED→PASS. Expected: **PASS 1,206**, DIFF 57, BUILDFAIL 345, REFUSED 6,329.

### M3 iteration 309: index compound assignment `a[i] op= v` (2 PASS) (2026-10-30)

The sole-obstacle survey lists `IndexOperatorWriteNode` for 13 programs and the
emitter had no case for it (the statement switch fell to the generic kind
refusal), while Crystal's compound index assignment is exactly Ruby's for a
concrete container and a single index (probed for a hash of strings, a hash of
ints and an int array). A statement case emits `<recv>[<index>] <op>= <value>`
for a CONCRETE container with one index argument, no widened/boxed pin, and one
of `+ - * / %`; everything else keeps a named refusal. Measured over the 6
changed programs: `test_hash_compound_assign_more` and
`test_hash_new_default_block_assign` REFUSED→PASS, three REFUSED→BUILDFAIL on
the next gap and one REFUSED→DIFF. Expected: **PASS 1,208**, DIFF 58,
BUILDFAIL 348, REFUSED 6,323.

### M3 iteration 310: run `20261030-174855` adopted (1,208 PASS) (2026-10-30)

The driver's delta run at HEAD (`0f6443735`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,208 /
DIFF 58 / EXITDIFF 2 / BUILDFAIL 348 / BUILDTIMEOUT 0 / REFUSED 6,323** over
7,939 programs (7,914 reused, 25 rebuilt), with `crystal_corpus_gate.sh`
reporting 0 regressions against the 1,200 baseline. Its 25 transitions are
iterations 306–309: eight PASS gains (the ivar write in value position ×4, the
allowlist fix ×2, index compound assignment ×2), fifteen REFUSED→BUILDFAIL on
the tails behind them, and two REFUSED→DIFF. The inventory gains both rows —
`test_str_index_cmp_multibyte` (`time-env`/`environmental`: Crystal's local-zone
load asserts) and `test_string_array_uplus_param` (`string-faces`/`structural`)
— so all 58 DIFFs are classified and the gate is green.

### M3 iteration 311: a splat argument is not an omitted argument (2026-10-30)

`f(*[1, 2])` on a two-parameter method emitted Ruby's omission raise
(`wrong number of arguments (given 1, expected 2)`) — the wrong answer, because
the arity fold counted the splat node as one argument. The fold now skips a
call with any splat argument, so the call takes its own path (a runtime Array
splat remains the named `SplatNode` refusal; Crystal accepts a splat only as a
tuple, probed). A literal-array `*{...}` arm was measured and not shipped: it
turned one program into a DIFF and gained no PASS. Manifest delta: one program,
`test_splat_into_fixed_arity_builtin` BUILDFAIL→REFUSED. Expected: **PASS
1,208**, DIFF 58, BUILDFAIL 347, REFUSED 6,324.

### M3 iteration 312: widened-array min/max measured and reverted (2026-10-30)

Routing `min`/`max` on a widened array to an `sp_cmp_any`-comparing helper fixes
the boxed-union case (`[7, *[]].max`), but `TY_POLY_ARRAY` does not identify it:
an `Array(SpStr)` is typed the same and has a dedicated SpStr-answering overload
because `b.min << "1"` mutates the Array's own String. Routing it to the boxed
helper regressed `test_array_sample_min_max_mutates_element` PASS→BUILDFAIL
(`undefined method '<<' for SpValue`), and neither `spstr_arrays` membership
test excluded it. Reverted; the arm needs the receiver's emitted element type,
which the site does not compute.

### M3 iteration 313: a multi-assign to instance variables (1 PASS) (2026-10-30)

The sole-obstacle survey lists `a multi-assign with a non-local target` for 16
programs, and the common shape is `@a, @b = rhs`: Crystal's own multi-assignment
accepts ivar targets and indexes an Array RHS, as Ruby does, while the emitter
required LOCAL targets. A MultiWriteNode whose targets are all ivars, with no
rest/post target and a call or array-literal RHS, is now emitted natively; a
control-expression RHS (which raised IndexError at run time in the first cut), a
class variable and a rest/post split keep the named refusal. Manifest delta:
`test_issue_3273` REFUSED→PASS. Expected: **PASS 1,209**, DIFF 58,
BUILDFAIL 347, REFUSED 6,323.

### M3 iteration 314: `while (x = expr)` measured and reverted (2026-10-30)

`while (l = ARGF.gets)` (the first of 13 `LocalVariableWriteNode` sole-obstacle
programs) can be rewritten as `while true; l = ...; break unless l; ...; end`,
which matches CRuby byte for byte on a probe, but its only corpus effect is
`test_argf_line_with_nul` REFUSED→EXITDIFF (an independent ARGF/stdin
divergence), so it gains no PASS and worsens the status. Reverted. Crystal 1.21
also has `until` (probed), so that emission is not a latent gap.

### M3 iteration 315: run `20261030-185147` adopted (1,209 PASS) (2026-10-30)

The driver's delta run at HEAD (`c4d64f921`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,209 /
DIFF 58 / EXITDIFF 2 / BUILDFAIL 347 / BUILDTIMEOUT 0 / REFUSED 6,323** over
7,939 programs (7,937 reused, 2 rebuilt), with `crystal_corpus_gate.sh`
reporting 0 regressions against the 1,208 baseline. Its delta is exactly
iterations 311 and 313: `test_issue_3273` REFUSED→PASS (the ivar multi-assign)
and `test_splat_into_fixed_arity_builtin` BUILDFAIL→REFUSED (the splat arity
fix). No inventory change; every gate is green.

### M3 iteration 316: a qualified class in `is_a?` (4 PASS) (2026-10-30)

The `is_a?` bucket's real obstacle is the allowlist gate's `isa_const` test,
which accepted only a `ConstantReadNode`: a QUALIFIED class name
(`e.is_a?(App::HelpRequested)`) is a `ConstantPathNode`, fell through the is_a?
arm and was refused as `method 'is_a?' is not in the Crystal subset` even
though the arm resolves the path's leaf. Accepting the path node takes the same
arm. Manifest delta: four programs, all PASS —
`test_case_when_qualified_exception`, `test_introspection_constant_path`,
`test_isa_self_in_base_method` and `test_issue_3258`. Expected: **PASS 1,213**,
DIFF 58, BUILDFAIL 347, REFUSED 6,319.

### M3 iteration 317: `Regexp.new` / `Regexp.compile` (5 PASS) (2026-10-30)

28 sole-obstacle programs name the constant `Regexp` (Crystal spells the class
`Regex`), mostly `Regexp.new(pattern)` / `Regexp.compile(pattern)`. An arm maps
the one-argument forms to `Regex.new(...)` and `x.is_a?(Regexp)` to
`x.is_a?(Regex)`. The construction is identical to the regexp LITERAL the
emitter already writes, so the same documented dialect differences surface:
measured over the 14 changed programs, five REFUSED→PASS, three
REFUSED→BUILDFAIL and six REFUSED→DIFF (control escapes, empty-group
quantifiers, catchable RegexpError, POSIX classes, unsupported escapes) — the
regexp-dialect family, now visible for string-built regexps and recorded for the
next re-baseline. Expected: **PASS 1,218**, DIFF 64, BUILDFAIL 350,
REFUSED 6,305.

### M3 iteration 318: `Regexp.escape` validated, not landed (2026-10-30)

CRuby's `Regexp.escape` escapes `#` and the whitespace controls besides the
metacharacters (probed char by char); a `String.build` helper with that exact
set matches CRuby, but its only reachable program builds, prints its `match`
line and then dies at an unrelated `not_nil!` in its tail (REFUSED→EXITDIFF, no
PASS), so it is reverted. `Regexp.last_match` cannot be mapped either: `$~` is
a named refusal.

### M3 iteration 319: `String#byteslice` validated, not landed (2026-10-30)

Ruby's `byteslice(start, len)`/`(range)` answers nil out of range and for a
negative length; Crystal's `byte_slice?` matches every probed case except the
negative count (ArgumentError), so a `sp_byteslice` helper closes the gap. Its
only affected program becomes REFUSED→DIFF for an unrelated reason — it starts
with `n = ARGV[0].to_i`, which CRuby reads as `nil.to_i == 0` and Crystal as an
`ARGV[0]` IndexError (a pre-existing ARGV model gap) — so it is reverted.

### M3 iteration 320: run `20261030-194323` adopted (1,218 PASS) (2026-10-30)

The driver's delta run at HEAD (`b1681c3b2`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,218 /
DIFF 64 / EXITDIFF 2 / BUILDFAIL 350 / BUILDTIMEOUT 0 / REFUSED 6,305** over
7,939 programs (7,921 reused, 18 rebuilt), with `crystal_corpus_gate.sh`
reporting 0 regressions against the 1,209 baseline. Its 18 transitions are
exactly iterations 316 and 317: nine REFUSED→PASS (the four qualified-class
`is_a?` programs, the five `Regexp.new`/`compile` programs), six REFUSED→DIFF
(the regexp dialect: `\C-a`-style control escapes, an unsupported `\K`,
quantified empty groups, nested char-class brackets, the catchable
`RegexpError` class and the POSIX-class error text) and three REFUSED→BUILDFAIL
(`test_match_block_builds_value`, `test_regexp_compile_regexp`,
`test_regexp_unicode_escape` — the next gap behind the regexp construction).
The six new DIFFs are inventoried as family `regexp` (five `structural`, one
`environmental` for the POSIX-class error wording), so all 64 DIFFs are
classified. No source change; every gate is green.

### M3 iteration 321: `String#match` with a block (3 BUILDFAIL→PASS) (2026-10-30)

Ruby's `str.match(re) { |m| … }` and `re.match(str) { |m| … }` yield the
MatchData to the block and answer the BLOCK's value, or nil when the pattern
does not match (the block never runs). Crystal's `match` accepts no block at
all — the three programs failed to build with `'String#match' is not expected
to be invoked with a block` — but its answer is already `MatchData?`, so
`(<recv>).match(<arg>).try do |m| … end` is the exact rewrite: `try` skips the
block on a miss and answers nil. The receiver is parenthesised because Crystal
binds `do … end` to the LEFTMOST call in the expression, which would otherwise
hand the block back to `match` (the probe in
`experiments/2026-10-30-match-block.md` pins both the failure and the fix). The
block parameter's existing `.not_nil!` reads are the identity inside `try`.
Manifest delta is exactly three programs, all BUILDFAIL→PASS —
`test_string_match_block`, `test_match_block_builds_value`,
`test_regexp_match_block` — with a 3/3 PASS targeted run, no new DIFF and no
inventory change. Expected: **PASS 1,221**, DIFF 64, BUILDFAIL 347, REFUSED
6,305.

### M3 iteration 322: a user class's own `nil?` (1 BUILDFAIL→PASS) (2026-10-30)

Ruby lets a class answer `nil?` itself (a null object answers true); Crystal's
`nil?` is a PSEUDO-method, so `def nil?` was a hard build error. The definition
is now emitted as `sp_nil_pred_user` (`cr_def_name`, which also covers the
class-method and boxed-dispatch arm spellings), and `.nil?` routes through an
overload set — `sp_nil_pred(x : Nil)` true, one arm per owning class answering
its own method, a generic arm false (Ruby's Object#nil?) — which Crystal
resolves per union member (probed). Flow typing is the trap: a helper call
narrows nothing, and `x.nil? || sp_nil_pred(x)` crashes the Crystal compiler
(`NoReturn` downcast) for a statically-Nil specialization, so a guard whose body
is a single `return`/`next`/`break` is split into two sequential guards (tag
test first, dispatch second — a duplicated jump cannot run twice) while other
positions keep `(sp_nil_pred(x) || x.nil?)` with the tag test last. Manifest
delta is exactly two programs: `test_poly_user_nil_predicate` BUILDFAIL→PASS;
`test_nil_answer_user_object` stays BUILDFAIL on the next gap (`eql?`, `hash`,
`frozen?` on a nilable receiver — the "call on a nilable receiver" family). No
new DIFF, no inventory change. Recorded in
`experiments/2026-10-30-user-nil-predicate.md`. Expected: **PASS 1,222**,
DIFF 64, BUILDFAIL 346, REFUSED 6,305.

### M3 iteration 323: the emitted class header/body for an inheritance chain (1 BUILDFAIL→PASS) (2026-10-30)

Two bugs, both visible only on an inheritance chain. (1) The class header wrote
the parent's RAW Ruby name, so a user `class Box` subclassed as `class BigBox <
Box` inherited Crystal's stdlib `Box(T)` ("generic type arguments must be
specified when inheriting Box(…)") even though the declaration itself is
emitted as `Sp_Box` since iteration 292. The header now spells the parent
through `cr_class_type_name` with the child's nesting, which resolves because
`cr_emitted_parent` only carries a parent in the same nesting. (2) The analyzer
records an inherited attr reader on the SUBCLASS, and the copied `def start;
@start; end` shadowed a module the subclass includes — Ruby inserts the module
between the class and its superclass, so `class E < A; include Tweak` with
`Tweak#start` must answer 7, not A's reader. A reader that an emitted ancestor
already answers is no longer re-emitted (the parent's reader reads the same
ivar). Manifest delta is 16 programs (8 baselined PASS, 8 BUILDFAIL), all with a
chain and a reader: the 8 PASSes hold under a targeted run and
`test_subclass_def_overrides_reader` is BUILDFAIL→PASS; the other seven stay
BUILDFAIL on the next gap (`items().<<(...)` on `Array(SpValue) | Nil`). No new
DIFF, no inventory change. Recorded in
`experiments/2026-10-30-inheritance-chain-header.md`. Expected: **PASS 1,223**,
DIFF 64, BUILDFAIL 345, REFUSED 6,305.

### M3 iteration 324: a hand-written getter over a nilable ivar (2 BUILDFAIL→PASS) (2026-10-30)

`def items; @items; end` on a class with no `initialize` answers
`Array(SpValue)?` — the ivar is nil before the first write, exactly as in Ruby,
so the declaration stays nilable and a synthesized `initialize` seeds it. Only
a GENERATED attr_reader asserted `.not_nil!` at the call site, so a push through
a hand-written getter shipped `items().<<(...)` on `Array(SpValue) | Nil` and
did not build. `cr_recv_nilable_getter` now applies the same rule to any
zero-argument method whose whole body is one ivar read, walking the emitted
parent chain (a subclass inherits the getter, `Sub#more` calls Box's `items`).
Behind it, the push still did not typecheck: `cr_recv_pin_kind` asked the
attr_reader list for the ivar's empty-literal pin, so an inherited getter's
`Array(SpValue)` was unknown and the element stayed unboxed; the same
`cr_single_ivar_body` shape is now asked of hand-written getters too (the node's
ivar name already carries the `@`, which is the key the pin lookup expects).
Manifest delta is 3 programs: `test_implicit_reader_push_user_shift_def_getter`
and `test_safe_nav_void_method` BUILDFAIL→PASS, one unchanged BUILDFAIL. No new
DIFF, no inventory change. Recorded in
`experiments/2026-10-30-nilable-getter.md`. Expected: **PASS 1,225**, DIFF 64,
BUILDFAIL 343, REFUSED 6,305.

### M3 iteration 325: run `20261030-211416` adopted (1,225 PASS) (2026-10-30)

The driver's delta run at HEAD (`2c816a9b0`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,225 /
DIFF 64 / EXITDIFF 2 / BUILDFAIL 343 / BUILDTIMEOUT 0 / REFUSED 6,305** over
7,939 programs (7,916 reused, 23 rebuilt), with `crystal_corpus_gate.sh`
reporting 0 regressions against the 1,218 baseline. Its 7 transitions are
exactly iterations 321–324, all BUILDFAIL→PASS — the three `match`-block
programs, `test_poly_user_nil_predicate`, `test_subclass_def_overrides_reader`
and the two nilable-getter programs — and the other 16 rebuilt programs are
unchanged. DIFF holds at 64, so the inventory is untouched; every gate is green.
The re-surveyed frontier names `Array#eql?` on a concrete receiver (2), the
`yield` arity spelling (3) and the generic-class inference failures (3).

### M3 iteration 326: `Array#eql?` and uniq's eql? dedupe (1 BUILDFAIL→PASS) (2026-10-30)

Crystal has no `Array#eql?`, and the emitter's `eql?` arm claimed only a
CONCRETE receiver — but both target programs call it on a parameter the analyzer
leaves poly (`def e(a, b); a.eql?(b); end`). A Crystal parameter is emitted
without an annotation, so it is monomorphized per call site and its value is
concrete at run time; `cr_recv_is_poly_param` admits exactly that shape and not
a poly LOCAL, whose emitted value may be a boxed carrier
(`test_time_in_container` reads a Time out of a container and was measured to
un-refuse into an unrelated `sp_to_i_any(Time)` DIFF). `sp_eql` gains two Array
overloads — element-wise, class-strict (`1` is `==` to `1.0` but not `eql?`) and
`false` for a non-Array operand, since `Array#eql?` does not defer to `to_ary`
the way `Array#==` does — and `sp_uniq_eql` reproduces Ruby's hash+eql? dedupe
(`uniq!` at statement position takes `.replace(sp_uniq_eql(recv))`; its
nil-when-unchanged value was already refused). Manifest delta is 24 programs (14
baselined PASS, 3 DIFF, 7 BUILDFAIL); a targeted run over exactly those keeps
every PASS and every DIFF, turns `test_array_eql_strict` BUILDFAIL→PASS and
exposes `test_array_eql_to_ary_operand` BUILDFAIL→DIFF (`Array#==` must defer to
an operand's `to_ary`; row owed at the next re-baseline, `coercion`/
`structural`). Recorded in `experiments/2026-10-30-array-eql.md`. Expected:
**PASS 1,226**, DIFF 65, BUILDFAIL 342, REFUSED 6,305.

### M3 iteration 327: Crystal's combinatorics size is narrowed to Int32 (1 BUILDFAIL→PASS) (2026-10-30)

Three BUILDFAILs shared `argument #1 of yield expected to be Int32, not Int64`,
raised from Crystal's own `indexable/mutable.cr`: `--error-trace` ends at
`Array(Int64)#repeated_combinations(Int64)` →
`each_repeated_combination(Int64)` → `indices.fill(i, size - i) { ii }`, where
`indices` is an `Array(Int32)`. The combinatorics accept an `Int` size but index
with Int32 internally, so an Int64 size does not build. The existing
`combination`/`permutation`/`repeated_combination`/`repeated_permutation` arm now
narrows an integer count with `.to_i32` (Ruby's size is unbounded; the emitted
count is exact for every representable corpus size and raises OverflowError past
2^31 instead of shipping a program that cannot build). Manifest delta is 8
programs (3 baselined PASS, 5 BUILDFAIL); a targeted run keeps all 3 PASSes,
turns `test_gc_rooted_builders` BUILDFAIL→PASS and exposes
`test_array_nil_bit_after_shift_and_backtrack` BUILDFAIL→DIFF — the parked
nil-extension rung (`a[2 + n] = 2.5` pads nil in Ruby, raises IndexError in
Crystal), not the count. The other three stay BUILDFAIL on their own next gaps.
Recorded in `experiments/2026-10-30-combinatorics-int32.md`. Expected:
**PASS 1,227**, DIFF 66, BUILDFAIL 341, REFUSED 6,305.

### M3 iteration 328: three frontier probes, no source change (2026-10-30)

The post-327 frontier named the generic-inference cluster and the boxed/nilable
leftovers of the combinatorics sweep. Three probes were measured and reverted,
each because its program stops on a PARKED rung behind the bug it fixes.
(1) `Hash.new { |h, k| … }` cannot infer `K`/`V` in Crystal; an arm spelling the
analyzer's hash type on the constructor fires for one call in one program (the
others are `TY_SYM_POLY_HASH`/`TY_STR_POLY_HASH`, which `cr_map_type` declines),
and spelling the poly case `Hash(SpValue, SpValue)` builds the constructor but
breaks every read (`words["a"]` needs `words[sp_box("a")]`) — the poly-hash key
model, parked. (2) A value-position ivar write into a poly ivar did not box
(`def each = (@got = yield)` into `@got : SpValue?`, while the statement arm
does); applying the same `cr_emit_boxed` rule changes exactly one program,
BUILDFAIL→BUILDFAIL, because it then needs the boxed-value dispatch seam — no
PASS, reverted. (3) A combinatorics block answers the receiver in Ruby and nil
in Crystal (`c = all; c[c.size + 1] = 9`); a `tap` wrap would fix the value, but
the program then hits the nil-extension rung (write past the end). The obstacle
re-survey (2,107 sole-obstacle programs) confirms every bucket large enough to
be a rung is parked: method-not-in-subset 883, poly ivars 738, class-body
statements 594, keyword/rest parameters 475, poly-receiver yielding 272,
stdlib-generic class names 152, `Object` has no such method 148, lambda 140.
Recorded in `experiments/2026-10-30-frontier-probes.md`. Counts hold.

### M3 iteration 329: a top-level instance variable in a free function is refused by name (2 BUILDFAIL→REFUSED) (2026-10-30)

`cr_refuse_ivar_context` named "a top-level instance variable" only when the
enclosing scope was the top-level one (`sc == &scopes[0] && !g->cur_meth`), so
`@c` inside a top-level `def` — Ruby's top-level `def` is a private method on
`Object`, so the ivar is still main's — was emitted as a Crystal top-level ivar
and the build failed with `can't use instance variables at the top level`. The
predicate's real condition is the FREE-FUNCTION scope (`class_id == -1`), which
covers both spellings; the ivar read and write arms already call it. Manifest
delta is exactly two programs, both `NOW-REFUSED` (`test_bundle_misc_c_34`,
`test_poly_string_char_index`); no baselined PASS can be affected, since a
Crystal top-level ivar never builds. BUILDFAIL 341→339, REFUSED 6,305→6,307,
PASS unchanged. Mapping the slot onto a global is the PASS-producing version,
but the read/write sites span the whole ivar surface, so it is a rung of its
own. Recorded in `experiments/2026-10-30-top-level-ivar.md`.

### M3 iteration 330: run `20261030-222506` adopted (1,227 PASS) (2026-10-30)

The driver's delta run at HEAD (`e8bd07f02`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,227 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 337 / BUILDTIMEOUT 0 / REFUSED 6,307** over
7,939 programs (7,905 reused, 34 rebuilt), with `crystal_corpus_gate.sh`
reporting 0 regressions against the 1,225 baseline. Its 6 transitions are
exactly iterations 326–329: two BUILDFAIL→PASS (`test_array_eql_strict`,
`test_gc_rooted_builders`), two BUILDFAIL→DIFF (`test_array_eql_to_ary_operand`
and `test_array_nil_bit_after_shift_and_backtrack`) and two BUILDFAIL→REFUSED
(`test_bundle_misc_c_34`, `test_poly_string_char_index`). Both new DIFFs get
their inventory row (`coercion`/`structural` and `nil-extension`/`structural`),
so all 66 are classified and the re-baseline debt is cleared. The re-surveyed
frontier (337 BUILDFAILs, largest cluster 3) names the nilable-receiver `size`
(2), the boxed arithmetic operand (2) and `SpStr#concat` (1) as the non-parked
tail items.

### M3 iteration 331: `Klass === x` narrows like `x.is_a?(Klass)` (1 BUILDFAIL→PASS) (2026-10-30)

`unless String === s; return :notstr; end; s.size` shipped `String.===(s)`:
Crystal's `Class#===` answers the same at run time, but a METHOD CALL does not
narrow, so `s` stayed `String?` and `s.size` failed to build. Ruby's
`Klass === x` is Module#===, i.e. `x.is_a?(Klass)`, and Crystal narrows on
`is_a?` in the negative branch — so a constant class receiver now emits
`(<operand>).is_a?(<class>)`, using the `is_a?` arm's spelling table
(`Integer`→`Int`, `Float`→`Float64`, `NilClass`→`Nil`, `Symbol`, `Array`,
`Hash`, `Range`, `Time`) plus a user class through `cr_class_type_name`. The
Ruby module folds keep the operand's single evaluation: `Object`, `BasicObject`
and `Kernel` become `(begin x; true end)`, `Numeric` becomes `x.is_a?(Number)`,
and `Comparable` becomes `x.is_a?(Comparable)` for a non-array operand
(Crystal's Array answers true where Ruby's answers false). A user module, a
boxed operand and a mutable-String receiver keep the old spelling. Manifest
delta is 6 programs (3 baselined PASS, 1 DIFF, 2 BUILDFAIL); a targeted run over
exactly those keeps all of them and turns `test_module_case_eq_mixin`
BUILDFAIL→PASS. The other two stay BUILDFAIL on their own next gaps
(`@v = nil` on an ivar inferred `String` — the nilable-ivar rung). Recorded in
`experiments/2026-10-30-case-eq-narrowing.md`. Expected: **PASS 1,228**,
DIFF 66, BUILDFAIL 336, REFUSED 6,307.

### M3 iteration 332: a literal nil in `initialize` makes the ivar nilable (9 BUILDFAIL→PASS) (2026-10-30)

`def initialize = @v = nil` on an ivar the inference typed `String` declared
`@v : String` and the class did not build (`instance variable '@v' of Sp_Box
must be String, not Nil`). `cr_ivar_gets_nilable_param` — which already widened
the declaration when `initialize` assigns straight from a parameter a call site
passes literal nil to — now also answers for a literal `nil` write. The
widening exposed the second half: the CLASS and IDENTITY tests must read a
nilable slot WITHOUT asserting, because Ruby's nil answers false to `is_a?`,
`kind_of?` and `instance_of?` and to `Klass === nil`, and NilClass defines
`equal?`/`eql?`. `cr_emit_recv_nilok` sets the generator's `nil_ok` around the
receiver read in those arms (`sp_eql`/`sp_ident` already handle a nil operand),
and the iteration-331 `===` arm emits its operand nil-tolerantly, so
`String === h[:b]` on a missing key answers false instead of raising KeyError.
Manifest delta is 17 programs (2 baselined PASS, 1 baselined DIFF, 14
BUILDFAIL); a targeted run over exactly those keeps all of them and converts
NINE BUILDFAILs to PASS: `test_boxed_writer_arm_nilable_int_param`,
`test_class_eqq_nullable_string`, `test_inline_rbs_signatures`,
`test_int_min_nullable_slot_holds`,
`test_local_empty_array_push_promotion_propagates`, `test_logical_pointer_guard`,
`test_nilable_container_class_tests`, `test_nil_ivar`,
`test_poly_reader_nilable_int`. No new DIFF, no inventory change. Recorded in
`experiments/2026-10-30-nilable-ivar-literal-nil.md`. Expected: **PASS 1,236**,
DIFF 66, BUILDFAIL 328, REFUSED 6,307.

### M3 iteration 333: a global written a mutable SpStr gets a `String | SpStr` slot (2 BUILDFAIL→PASS) (2026-10-30)

`$g = +"g"` is a Ruby mutable String, which the backend represents as `SpStr`,
but the SpGlob slot was spelled from the analyzer's kind (`String?`), so the
emitted setter rejected the value (`expected argument #1 to 'SpGlob.g=' to be
(String | Nil), not SpStr`). The ivar path already spells that union
(`@x : String | SpStr`); a global had no equivalent. `cr_scan_globals` now
records a global whose WRITE value is (or may be) an SpStr in `spstr_globs` (the
module is emitted before the body, so the fact must be collected in the
pre-scan) and the SpGlob emission spells that slot `(String | SpStr)?` in the
declaration, getter and setter. Manifest delta is exactly 3 programs, all
BUILDFAIL: `test_string_append_through_new_global` and
`test_string_lent_global_rebound` BUILDFAIL→PASS;
`test_string_yield_poly_param_global` stays BUILDFAIL on its own next gap (a
`yield` through a poly parameter). No new DIFF. Recorded in
`experiments/2026-10-30-spstr-global-slot.md`. Expected: **PASS 1,238**,
DIFF 66, BUILDFAIL 326, REFUSED 6,307.

### M3 iteration 334: Ruby's multi-argument `concat` folds into a chain (1 BUILDFAIL→PASS) (2026-10-30)

Ruby's `String#concat` and `Array#concat` take any number of arguments and
answer the receiver; Crystal's `SpStr#concat` and `Array#concat` take one, so
the sixty-link chain in `test_string_concat_chain_long` stopped at
`.concat("3", "4")` with `wrong number of arguments for 'SpStr#concat'`. An arm
in `cr_emit_call_special` folds a multi-argument `concat` into
`(recv.concat(a0).concat(a1)…)` — exact in both languages and no runtime edit,
so no other program's prelude moves. Manifest delta is 2 programs:
`test_string_concat_chain_long` BUILDFAIL→PASS, `test_safe_nav_push_nil_array`
unchanged BUILDFAIL. The rejection gate's stale
`expect_refuse "Array#concat with several arguments"` pin was replaced by a
difference-ledger `expect_agree "concat_multi_argument"` case (the shape now
builds and agrees with CRuby for both the Array and the mutable-String form), so
the ledger reads agree=106 refuse=19 diverge=3. No new DIFF. Recorded in
`experiments/2026-10-30-concat-multi-arg.md`. Expected: **PASS 1,239**, DIFF 66,
BUILDFAIL 325, REFUSED 6,307.

### M3 iteration 335: a multi-argument `concat` snapshots its arguments (1 DIFF→PASS) (2026-10-31)

Iteration 334's fold `(recv.concat(a0).concat(a1))` appended the GROWN receiver
when an argument aliased it: Ruby evaluates every argument before appending any,
so `a.concat(a, a)` on `[1, 2]` answers six elements while the chain answered
eight. The driver's run `20261030-235837` caught it as
`test_concat_self_alias_snapshot` REFUSED→DIFF. The multi-argument form now
calls a conditional helper `sp_concat_n(r, *args)` that `dup`s every argument
before appending (emitted only when used, so no other program's prelude moves);
probed byte-identical to CRuby on all seven aliasing shapes (int arrays, mixed
arrays, string arrays, mutable strings, `x.concat(y, x, y)`). Manifest delta is
6 programs: `test_concat_self_alias_snapshot` DIFF→PASS,
`test_string_concat_chain_long` stays PASS, and the three programs the rung
un-refused stay BUILDFAIL on the next gap (an element-type mismatch inside
Crystal's `Array#concat`, `[2].concat([1, nil])` — the nil-extension/typed-array
family). No baselined PASS regressed. Recorded in
`experiments/2026-10-31-concat-snapshot.md`. Expected: **PASS 1,241**, DIFF 66,
BUILDFAIL 327, REFUSED 6,303.

### M3 iteration 336: a literal `concat` receiver is widened (1 BUILDFAIL→PASS) (2026-10-31)

`[2].concat([1, nil])` answers `[2, 1, nil]` in Ruby — the receiver grows to
hold the nil — while Crystal's `Array(Int64)#concat(Array(Int64?))` does not
build (its `concat` copies through `(@buffer + index).copy_from(other.to_unsafe,
…)` and the element types must match). A LITERAL receiver has no declaration to
widen, so the literal itself is spelled with the widened element type:
`([2_i64] of Int64?).concat([1_i64, nil])`, probed against CRuby for `Int64?`,
`String?` and `Float64?`, single-argument and multi-argument (the latter through
`sp_concat_n`). The arm fires only for an `ArrayNode` literal of a known scalar
kind whose argument's analyzer type differs; a non-literal receiver keeps its
declaration and the old spelling (widening a declared local is the
nil-extension rung). Manifest delta is exactly one program:
`test_typed_array_concat_poly_arg` BUILDFAIL→PASS. No new DIFF. Recorded in
`experiments/2026-10-31-concat-literal-widen.md`. Expected: **PASS 1,242**,
DIFF 66, BUILDFAIL 326, REFUSED 6,303.

### M3 iteration 337: a stale divergence pin promoted (no source change) (2026-10-31)

The difference ledger had been printing `NOTE [diverge window_short_last_slice]:
now AGREES with CRuby -- promote to expect_agree?` on every run.
`p [1, 2, 3, 4, 5].each_slice(2).map { |a, b| a }` answers `[1, 3, 5]` in both
CRuby and the emitted program (the nil-safe `sp_masgn_at` each_slice row of
iteration 268 covers the short last window), so the pin was stale. It moved from
`expect_diverge` to `expect_agree`; the ledger now reads agree=107 refuse=19
diverge=2 and the recurring NOTE is gone. Counts unchanged. Recorded in
`experiments/2026-10-31-stale-ledger-pin.md`.

### M3 iteration 338: two clusters probed, no source change (2026-10-31)

The largest BUILDFAIL cluster in the survey (5 programs) is `Array#concat`
element-type mismatches raised INSIDE Crystal's stdlib
(`(@buffer + index).copy_from(other.to_unsafe, other.size)`,
`Array(Int64).concat(Array(Int64 | Nil))`). Iteration 336 fixed the literal
receiver by widening the literal; the other four reach `concat` through
parameters (`def feed(into, bytes); into.concat(bytes)`), so the element types
exist only under Crystal's monomorphization — a `comp_ntype` refusal arm fires
for none of them, and widening the receiver's declaration is the parked
nil-extension rung. The second probe, `box[1]["k"]?` on a nilable hash element,
looks like a missing `.not_nil!` on the receiver, but measured over its
100-program manifest delta it regresses two baselined PASSes
(`test_int_hash_missing_nil_check`, `test_typed_hash_missing_returns_nil`):
those reads are nil-tolerant because Ruby answers nil there, and telling the
two apart needs the nil-flow-through-methods model. Both probes reverted; no
source change. Recorded in
`experiments/2026-10-31-nested-hash-element.md`.

### M3 iteration 339: Symbol case mapping refused by name (1 BUILDFAIL→REFUSED) (2026-10-31)

`test_symbol_inspect_nonascii` ends with `p :café.upcase` and failed to build
on `undefined method 'upcase' for Symbol`. Ruby's `Symbol#upcase`, `downcase`,
`capitalize` and `swapcase` answer a SYMBOL, and Crystal's symbols are
compile-time only — probed, `"abc".to_sym` and `Symbol.new("abc")` are both
undefined methods — so the obvious round trip `to_s.upcase.to_sym` does not
exist. That is the same fact the emitter already states for `to_sym`/`intern` on
a run-time String, so four `cr_missing_method` entries now name the construct
("Crystal cannot create a Symbol at run time (symbols are compile-time)").
Manifest delta is exactly one program: `test_symbol_inspect_nonascii`
BUILDFAIL→REFUSED. BUILDFAIL 326→325, REFUSED 6,303→6,304, PASS/DIFF unchanged.
Recorded in `experiments/2026-10-31-symbol-case-mapping.md`.

### M3 iteration 340: run `20261031-005151` adopted (1,242 PASS) (2026-10-31)

The driver's delta run at HEAD (`0e33212e4`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,242 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 325 / BUILDTIMEOUT 0 / REFUSED 6,304** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the 1,227 baseline. Its transitions are exactly iterations 331–339: fifteen PASS
gains (thirteen BUILDFAIL→PASS — the `===` narrowing, the nilable-ivar rule and
its nine programs, the SpStr global slot's two, the combinatorics count, the
multi-argument `concat` and the literal-receiver widening — plus two
REFUSED→PASS), two REFUSED→BUILDFAIL (the concat rung's next gap: an
element-type mismatch inside Crystal's `Array#concat`) and one
BUILDFAIL→REFUSED (`test_symbol_inspect_nonascii`). DIFF holds at 66 with every
row classified; the inventory is unchanged and every gate is green.

### M3 iteration 341: a setter on a poly receiver (1 BUILDFAIL→PASS) (2026-10-31)

`def set_x(obj, v); obj.x = v; end` called with `Foo` (which has
`attr_accessor :x`) and `Bar` (which has no `x`) emitted `(obj.x=(v))` and did
not build (`undefined method 'x=' for Bar`); Ruby stores on the Foo call and
raises NoMethodError on the Bar call, which the program rescues. The setter now
dispatches per class over the program's classes — `attr_writer`/`attr_accessor`
entries and a class's own `def x=(v)` alike — with an
`else raise NoMethodError.new("undefined method 'x=' for an instance of …")`
arm, the same shape the boxed dispatch seam uses for readers. The arm requires a
side-effect-free local receiver (it is emitted once per arm) and must not match
a comparison operator: the first cut accepted any name ending in `=` and thereby
matched `==`/`===`/`!=`/`<=`/`>=`, turning three baselined PASSes into
BUILDFAILs, so the character before the `=` is checked. Manifest delta is 9
programs (7 baselined PASS, 2 BUILDFAIL): all 7 PASSes hold and
`test_poly_attr_writer` BUILDFAIL→PASS. No new DIFF. Recorded in
`experiments/2026-10-31-poly-setter.md`. Expected: **PASS 1,243**, DIFF 66,
BUILDFAIL 324, REFUSED 6,304.

### M3 iteration 342: a Struct constructor that omits members is refused by name (1 BUILDFAIL→REFUSED) (2026-10-31)

`Rec = Struct.new(:id, :name)` then `Rec.new` (no arguments) answers a Rec whose
members are nil in Ruby, while the synthesized Crystal constructor is
`def initialize(@id : Int64, @name : String)` and Crystal rejects the call
("wrong number of arguments for 'Rec.new' (given 0, expected 2)"). Probed:
declaring every member `T?` and defaulting the constructor arguments to nil
makes the program byte-identical to CRuby, but it changes the struct VALUE MODEL
for every struct program (member reads become nilable, so member arithmetic would
need the nil-use tally) — not a tail fix. A call-site refusal names the shape
instead. Manifest delta is exactly one program:
`test_struct_int_member_unboxed` BUILDFAIL→REFUSED. BUILDFAIL 324→323,
REFUSED 6,304→6,305, PASS/DIFF unchanged. Recorded in
`experiments/2026-10-31-struct-ctor-arity.md`.

### M3 iteration 343: two probes, no source change (2026-10-31)

A bare `select()` in `p([self.to_s(), select(), pick()])` does not parse: Crystal
reserves `select ... when ... end` as a channel statement, so the call reads as
a keyword ("unexpected token: "(" (expecting when, else or end)"). Emitting
`self.select()` parses (probed in a class method and at top level) but the arm
changes exactly ONE program, which then stops on `AddTest.select()` — a CLASS
VALUE, and Crystal cannot call a method on a class value at all; class-object
dispatch is the parked rung. With no metric movement it is not landed alone.
The second probe, `Struct#values_at` with a Float offset, a Range or an
out-of-range Integer (`test_struct_values_at_float_offset`), needs Ruby's
truncation rule, the Range expansion and the exact
`IndexError: index N outside of array bounds: -3...3` text — a rung, not a tail
fix. Recorded in `experiments/2026-10-31-select-keyword.md`.

### M3 iteration 344: `to_h` on a nilable poly receiver refused by name (1 BUILDFAIL→REFUSED) (2026-10-31)

`test_to_h_on_boxed_hash` failed on `undefined method 'to_h' for Nil`: the poly
`to_h` dispatch (`case v when Array then sp_to_h(v) when SpValue then sp_to_h(v)
else v.to_h end`) has no nil arm, and its parameter (`opts = {}`, omitted at one
call site) is nilable. Adding `when Nil then Hash(SpValue, SpValue).new`
compiles the dispatch, but the arms already answer two different Hash types —
`sp_to_h` returns `Hash(SpValue, SpValue)` while a Hash receiver keeps its own —
so the nil arm widens the result past the following `.merge`. Unifying the arms
is the parked poly-hash model (a `sp_to_h(Hash)` boxing overload moves the
prelude of every `to_h` user), so the shape is named instead. Manifest delta is
exactly one program: `test_to_h_on_boxed_hash` BUILDFAIL→REFUSED. BUILDFAIL
323→322, REFUSED 6,305→6,306, PASS/DIFF unchanged. Recorded in
`experiments/2026-10-31-poly-to-h-nilable.md`.

### M3 iteration 345: the stored-enumerator probe, no source change (2026-10-31)

`e = h.select; e.with_index { |kv, i| … }` has no Crystal form: the stored
enumerator is the materialized Hash of kept pairs, and `cr_emit_with_index`
handles a stored enumerator only when an OFFSET argument is present. Probed in
CRuby, the answer is not `each_with_index`'s — `h.select.with_index { |kv, i|
i.odd? }` answers `{"b" => 2}`, a Hash of the pairs whose block answered truthy,
and `h.reject.with_index { |kv, i| i.zero? }` answers `{"b" => 2, "c" => 3}` — so
the lowering must remember the enumerator's own stored filter (the
`stored_filter` model), a rung rather than a one-call mapping. No source change;
recorded in `experiments/2026-10-31-stored-enumerator-with-index.md`.

### M3 iteration 346: a call on a class value refused by name (6 BUILDFAIL→REFUSED) (2026-10-31)

`AddTest.select()` and `Point.allocate` have no Crystal form: a class is a TYPE,
not a value, so the emitted call fails with "undefined method 'select' for
AddTest.class". A refusal arm at the END of `cr_emit_call_special` — after every
specific remap (`new`, `===`, `name`, the ordering operators) — names the shape
when the receiver is a constant naming a user class that has no CLASS method of
that name in its emitted ancestors. Two refinements were measured and are
required: a MODULE constant keeps the `===` arm's path (otherwise
`test_module_case_eq_mixin`, a baselined PASS, was refused), and a STRUCT's
synthesized class surface (`S.members`, `S.keyword_init?`) is excluded
(otherwise the difference ledger's `struct_full` case was refused). Manifest
delta is 6 programs, all BUILDFAIL→REFUSED: `test_array_subclass_long_local_name`,
`test_class_allocate`, `test_hash_subclass_class_new_block`,
`test_hash_subclass_store`, `test_issue_2953`,
`test_poly_dispatch_out_of_line_array_subclass`. No baselined PASS regressed and
no new DIFF. Recorded in `experiments/2026-10-31-class-value-call.md`.

### M3 iteration 347: run `20261031-013619` adopted (1,243 PASS) (2026-10-31)

The driver's delta run at HEAD (`ed1ec667f`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,243 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 322 / BUILDTIMEOUT 0 / REFUSED 6,306** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the 1,242 baseline. Its transitions are exactly iterations 341–344:
`test_poly_attr_writer` BUILDFAIL→PASS and
`test_struct_int_member_unboxed`/`test_to_h_on_boxed_hash` BUILDFAIL→REFUSED.
DIFF holds at 66 with every row classified; the inventory is unchanged and
every gate is green. Iteration 346's six class-value refusals landed after this
run and are un-adopted (expected at HEAD: 1,243 / 66 / 316 / 6,312).

### M3 iteration 348: four tail singletons traced to parked rungs (no source change) (2026-10-31)

The remaining singleton BUILDFAILs were each opened: `box[0].sum` on
`Array(Float64) | Int64` needs the union method-name split; `v.to_i` with `v =
yield(e)` nilable needs the nil-flow-through-yield model (Ruby's `nil.to_i` is
0, but the emitter cannot see the yield's nilability); `key.hash.to_u32!` fails
inside Crystal's own `Hash#hash` because a user `def hash` returns
`Int64 | Nil` (a nilable-return rule for user `hash` methods, part of the same
nil-flow rung); and `Struct#values_at` with Float offsets/Ranges needs Ruby's
truncation rule and the exact IndexError text. No source change; recorded in
`experiments/2026-10-31-tail-singletons.md`.

### M3 iteration 349: the endless-def ivar probe, no source change (2026-10-31)

A class with `attr_reader :hash` and `def initialize(h) = @hash = h` failed
inside Crystal's own `Hash#hash` (`key.hash.to_u32!`, "undefined method
'to_u32!' for Nil"). `cr_ivar_assigned_in_init` reads only the `StatementsNode`
array of the initializer body, and an ENDLESS definition has the write as its
body, so the scan said "not assigned" and the declaration went nilable. Reading
the single write node too changed ZERO programs over the whole manifest: class
`R` in that program was already concrete through another path, and class `N`'s
nilable slot is correct — the program passes literal nil, so
`cr_ivar_gets_nilable_param` marks it on purpose. The remaining error is Ruby's
own contract: `N#hash` answering nil makes CRuby raise TypeError when the object
is used as a Hash key, while Crystal rejects it at COMPILE time inside its
stdlib (the nilable-`hash` rung). Reverted; recorded in
`experiments/2026-10-31-endless-def-ivar.md`.

### M3 iteration 350: the nilable-`hash`-reader probe, no source change (2026-10-31)

A class with `attr_reader :hash` over an ivar the program passes literal nil to
declares the slot `Int64?`, and Crystal's own `Hash#hash` cannot build on it
(`key.hash.to_u32!`); CRuby instead raises TypeError at the key use. Emitting
the reader as `@hash || raise TypeError.new("nil can't be coerced into
Integer")` (with `uses_class_render_type_error` set so the class is declared in
the post-body prelude) makes the program build and run, and its `rescue` prints
the same class. It still diverges: `g[R.new(5)]` answers nil where CRuby answers
`:b`, because Crystal's Hash looks a key up with `==` where Ruby uses `hash` +
`eql?` — the parked container-semantics rung. Manifest delta is that one program
BUILDFAIL→DIFF: no PASS and a new DIFF, so it is reverted and belongs with the
eql?-Hash rung. Recorded in
`experiments/2026-10-31-nilable-hash-reader.md`.

### M3 iteration 353: the boxed-pop `T?` probe, no source change (2026-10-31)

`sum += items.pop` on a concrete `Array(Int64)` fails because `sp_arr_pop` always
answers a boxed `SpValue`. The measured plan is a conditional
`sp_arr_pop2(a : Array(T)) : T?` (`a.pop?`) for a CONCRETE typed array, with the
boxed carrier keeping the unconditional helper and the nil-use tally asserting
the operand. The helper and the call-site switch were measured working (the
program emits `item = sp_arr_pop2(items)` and the helper is appended), but
`sum += item` still failed on `Int64 | Nil`: the local was not registered in
`nilable_locals` because `item = items.pop` inside the loop is a DECLARATION and
the declaration wedge returns before the block that consults
`cr_value_maybe_nil`. The rung therefore needs both halves — the helper (measured
working) and the declaration-path nilable registration — so the probe is
reverted rather than landed half-done. Recorded in
`experiments/2026-10-31-boxed-pop-tq.md`.

### M3 iteration 354: the pop/shift `T?` rung with both halves, 8 PASS regressions (2026-10-31)

All five planned pieces were built: a conditional `sp_arr_pop2`/`sp_arr_shift2`
(`T?`) for a concrete typed array, `pop`/`shift` in `cr_value_maybe_nil`, the
nilable registration in the DECLARATION wedge, `cr_emit_operand_nn` in the
compound-assign arm, and `cr_value_maybe_nil` asserted there. Together they got
`test_bundle_classd_51` past its pop/shift arithmetic to a parked boxed-dispatch
gap, but the manifest delta was 38 programs and the targeted run gave 1
BUILDFAIL→PASS against EIGHT baselined PASS→BUILDFAIL — the blanket nilability
widening re-types locals and arrays those programs keep using non-nil. Reverted;
the rung needs a per-program nil-use decision (see iteration 356).

### M3 iteration 355: run `20261031-030450` confirms HEAD (2026-10-31)

The driver's run reports PASS 1,243 / DIFF 66 / EXITDIFF 2 / BUILDFAIL 316 /
REFUSED 6,312 and its results file is BYTE-IDENTICAL to the adopted baseline:
iterations 346–354 moved nothing beyond the six class-value refusals adopted at
iteration 351, and the probes of iterations 348–354 were reverted. The inventory
is clean (66/66), so no re-baseline was needed. (`.agent-loop/STATE.md` had been
overwritten with the phase-log text in the iteration-354 step and was restored
from `8a56dc766` in the same iteration.)

### M3 iteration 359: the boxed-hash model's seams mapped (no source change) (2026-10-31)

`test_hash_new_block_container` was hand-patched (no runtime edit) to measure what
the boxed-hash model still needs. Its carrier now emits (iteration 357) and its
compound assign is expressible (iteration 358); a hand-patched
`sp_hash_store_any(h : SpValue, k, v)` unboxing overload plus boxed nested keys
still fails on the boxed element's own method surface (`<<` for NilClass). The
model therefore needs three coordinated pieces — boxed-key read, boxed-element
store, and the boxed element method surface (the parked boxed-dispatch seam) —
and the store overload lives in the UNCONDITIONAL runtime, so it re-emits all
1,625 programs and needs a full loop-owned run. Recorded in
`experiments/2026-10-31-boxed-hash-seams.md` and in `BLOCKERS.md`.

### M3 iteration 358: the boxed index-compound-assign probe (no source change) (2026-10-31)

`counts["x"] += 1` on the `Hash(SpValue, SpValue)` carrier is expressible as
`sp_hash_store_any(counts, sp_box("x"), sp_add_any(counts[sp_box("x")],
sp_box(1)))` — a literal key makes the double evaluation safe, and the read runs
the default block on a miss exactly as Ruby's `h[k]` does. The arm emits exactly
that, but the program still does not build: the next line,
`nested["a"]["b"] = 1`, reaches the prelude's generic store helper with a String
index ("expected argument #1 to 'Array(SpValue)#[]=' to be Int or Range, not
String"). That nested boxed-element store is a separate seam of the boxed-hash
model, and no program gains a PASS from the compound-assign form alone, so it is
reverted. Recorded in `experiments/2026-10-31-boxed-index-opassign.md`.

### M3 iteration 357: a block-only `Hash.new` spells the boxed carrier when the hash is poly (2 BUILDFAIL→REFUSED) (2026-10-31)

Crystal cannot infer `K`/`V` from a block-only `Hash.new` ("can't infer the type
parameter K"), and the boxed spelling `Hash(SpValue, SpValue)` only works if the
READS box the key — which they do for a PINNED poly hash, but the local bound to
`Hash.new { |h, k| }` was never pinned. `cr_empty_literal_kind` now answers 2 for
that shape, so the local-write arm registers the pin and the constructor spells
`Hash(SpValue, SpValue).new` (a concrete hash keeps its own type). Manifest delta
is 3 programs: `test_hash_new_block_container` and
`test_hash_new_block_key_type` BUILDFAIL→REFUSED (their next construct is named:
`counts["x"] += 1` on a boxed hash — the index compound assignment), one
unchanged BUILDFAIL. No PASS, no regression, no new DIFF. Recorded in
`experiments/2026-10-31-hash-new-block-boxed.md`.

### M3 iteration 356: guarded pop/shift `T?` helpers (1 BUILDFAIL→PASS) (2026-10-31)

Iteration 354's blanket form of this rung regressed eight baselined PASSes; it is
re-applied with two guards that remove them. (1) An EMPTY-literal receiver keeps
the boxed helper — `[].pop` has no element type to infer — and only a non-empty
concrete `Array(T)` without `SpValue` takes `sp_arr_pop2`/`sp_arr_shift2`
(`a.pop?`, which answers Ruby's nil on empty and keeps the element type). (2) The
nilable registration in the declaration wedge is gated on the nil-use tally
(`cr_all_reads_nil_safe`), so a program that only prints the value or asks `nil?`
keeps its plain binding. Only `pop`/`shift` take the `2` helper (the arm also
covers min/max), and `cr_call_named` unwraps a parenthesized operand so
`(r.shift) - (r.shift)` asserts both operands. Manifest delta is 25 programs (19
baselined PASS, 2 baselined DIFF, 4 BUILDFAIL); the targeted run keeps all 19
PASSes and both DIFFs and converts `test_call_arg_eval_order_scalar`
BUILDFAIL→PASS. `test_bundle_classd_51` now gets past its pop/shift arithmetic and
stops on the parked boxed-dispatch gap (`poly().n()`). No regressions. Recorded in
`experiments/2026-10-31-pop-tq-guarded.md`.

### M3 iteration 351: run `20261031-022811` adopted (1,243 PASS) (2026-10-31)

The driver's run at HEAD (`634720d3f`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,243 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 316 / BUILDTIMEOUT 0 / REFUSED 6,312** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the 1,243 baseline. Its only transitions are iteration 346's six class-value
refusals (`test_array_subclass_long_local_name`, `test_class_allocate`,
`test_hash_subclass_class_new_block`, `test_hash_subclass_store`,
`test_issue_2953`, `test_poly_dispatch_out_of_line_array_subclass`
BUILDFAIL→REFUSED). DIFF holds at 66 with every row classified; the inventory is
unchanged and every gate is green.

### M3 iteration 399: the three-piece nested-class boxing rung lands (1 BUILDFAIL→PASS) (2026-10-31)

All three pieces measured at 397–398 land together: (1) `sp_box` overloads for
nested classes emitted in a TOP-LEVEL post-pass after Pass 1, named through
`cr_emitted_class_name` (`N::Doc`), with a constant-segment validity check that
skips stdlib-mangled names (`_Foo__Mutex`); (2) `cr_node_is_spvalue` on the
`.class` boxed arm so a known-`SpValue` value reads through
`sp_class_of_boxed`; (3) the `returns_boxed` lookup now walks the emitted parent
chain — `cr_callee_scope` for `f.d` with `f : MyFrag` answers the subclass scope,
while the marking lives on `N::Frag#d` — and the endless-def tail
(`def d = @d`) is read through `cr_tail_stmt`. Manifest delta is 57 programs (the
overloads touch every program with a nested class); the targeted run gives
`test_subclass_ctor_local_beside_path_new` BUILDFAIL→**PASS** (byte-identical to
CRuby) with no PASS regression and no new DIFF. The two remaining 396 exposures
stay BUILDFAIL. Recorded in `experiments/2026-10-31-nested-boxing-landed.md`.

### Adoption: run `20261102-063120` re-baselined (1,431 PASS), bookkeeping debt paid (2026-11-02)

The full loop-owned run started after iteration 487 finished after the loop had
stopped and is adopted at HEAD (`4676031e1`): **PASS 1,431 / DIFF 90 /
EXITDIFF 2 / BUILDFAIL 320 / BUILDTIMEOUT 0 / REFUSED 7,316** over 9,159
programs, exactly the count expected at iteration 487.
`crystal_corpus_gate.sh` reports **PASS (1,431 PASS baselined, 0 regressions)**
against the 1,405 baseline; its 35 transitions are all forward — 26 to PASS
(5 DIFF→PASS, 1 BUILDFAIL→PASS, 20 REFUSED→PASS), 7 REFUSED→BUILDFAIL
exposures (iteration 487's three mutable-String seams plus
`test_frozen_nul_literal_cache`, `test_issue_3172`,
`test_object_array_walk_param`, `test_poly_str_hash_keys_boxed`) and 2
REFUSED→DIFF. `test/crystal_corpus_baseline.txt` is re-baselined **in place**
(35 changed status rows only; the key order is preserved, so the diff is those
35 rows).

The two new DIFFs were classified by re-running the run's own binaries, and both
are the nil-extension rung, hence `structural`:

 - `test_hash_nil_key_local_copy` (`array-index-semantics`) dies with
   `IndexError` on `b = [5, 6][ARGV.size + 7]`. Ruby answers nil for a dynamic
   Array read past the end, and this write feeds a Hash keyed by a possibly-nil
   Integer; the emitted `[]` raises. This is the parked per-binding nilability /
   nilable-element rung (BLOCKERS: nilable ivars, nil-extension), not a
   hash-store bug: the boxed `Hash(SpValue, SpValue)` store itself works.
 - `test_nested_table_iter` (`nil-extension`) prints 10 of its 12 lines and
   then dies destructuring a two-element row: `a, b, c = __cr_elem` raises
   `IndexError` in Crystal where Ruby binds `c = nil` (the test's own comment
   names this shape). An underfilled block destructure needs nilable block
   parameters plus the row-splitting poly walk, the same nil-extension rung.

Five inventory rows whose programs are now PASS were removed
(`test_byref_param_name_group`, `test_i1027`,
`test_map_block_string_new_join`, `test_mutable_str_into_str_array`,
`test_string_case_map_default_i`), leaving 90 classified rows: **1 fixable**
(`test_array_pad_through_sequence_receiver`), 68 structural, 21 environmental.
Gate green (`JOBS=12`; build, refusal gate, emission manifest unchanged — no
source change — diff inventory, ledger agree=107 refuse=19 diverge=2). No
experiment note: this step changed no emitter or runtime code.

### M3 iteration 655: IO#print/puts/close on a union receiver (1 BUILDFAIL→PASS) (2026-11-04)

`h = { 3 => File.open(path, "w"), 4 => "s" }` emits `Hash(Int64, File |
String)`, so `h[3]` has the union type and has neither `print`, `puts` nor
`close` as a single Crystal method. A new `cr_recv_is_io_hash_elem()` predicate
recognises an `x[i]` read of a hash literal (or of a local bound to one, however
many times) whose values mix a known IO stream with another kind; `print`/`puts`
on such a receiver route through `sp_io_print_any` / `sp_io_puts_any` (an `IO`
overload writes the stream — binary-safe, so the embedded NUL survives — and a
fallback repeats Kernel's own print/puts), and `close` through
`sp_io_close_any` (IO closes; anything else raises Ruby's NoMethodError). The
target is byte-identical to CRuby; the manifest delta is exactly that program,
the one-program corpus run is PASS, **0 regressions**, no new DIFF. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-io-union-print.md`.

### M3 iteration 654: the emitter's unbounded SpStr scan (15 crashes → named refusals) (2026-11-04)

Fifteen corpus programs crashed the emitter with SIGSEGV instead of refusing
(the runner logs them REFUSED with an empty reason). `gdb` shows the same
alternating stack on every one: the pre-emission "is this expression a mutable
String?" scan recursed without a bound —
`cr_scan_is_spstr` → `cr_scan_call_returns_spstr_ivar` →
`cr_scan_ivar_written_spstr` → `cr_scan_is_spstr` — so a class whose readers are
written from each other (`@buf = nb` / `@nb = buf`, or the same shape inside a
required `time`/`uri`/`date` package) exhausted the process stack. The scan is
now a wrapper over a depth-carrying `cr_scan_is_spstr_d`; past
`CR_SCAN_DEPTH` (16) the answer is "not a mutable String", the only answer a
cyclic definition can support. The emission manifest is **unchanged over all
9,159 programs** (no program's answer moved) and each of the 15 now exits 1 with
zero stdout and a named first obstacle. A 45-program targeted run (the 15 plus
30 baselined PASSes with mutable-string/scan names) reports 30 PASS / 15
REFUSED, **0 regressions**; no PASS count moves. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-emitter-stack-overflow.md`.

### M3 iteration 653: a Regexp pattern in the union String-transform dispatch (2 PASS: 1 BUILDFAIL→PASS, 1 REFUSED→PASS) (2026-11-04)

`v = entry[:stream]` reads a poly-valued hash, so `v` emits as the union
`Int64 | String` and `v.gsub(/[^a-z]/, "_")` had no single Crystal method.
Iteration 640's `sp_strx_any` arm already dispatched `sub`/`gsub`/`tr`/
`squeeze`/`delete_prefix` on a poly/union receiver but rejected every
non-plain-String argument, so the Regexp pattern kept the raw call. Crystal's
`String#sub/#gsub(pattern : Regex, replacement : String)` expands the same
`\1`-style backreferences Ruby's replacement text does, so the arm now accepts
a `TY_REGEX` argument in position 0 for the two-argument `sub`/`gsub` form
(a one-argument `sub`/`gsub` is Ruby's Enumerator form and stays out), and
`sp_strx_any` gains the matching `a : Regex` overloads (any non-String
receiver raises Ruby's NoMethodError, the same fallback the String overloads
use). Manifest delta is exactly 4 programs: the target
**BUILDFAIL→PASS** and `test_poly_sub_regexp_user_method_name`
**REFUSED→PASS**, plus two baselined PASSes that merely gained the overloads
and re-run PASS. No new DIFF, no inventory row. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-union-regexp-gsub.md`.

### M3 iteration 652: run `20261104-183029` adopted (1,559 PASS) (2026-11-04)

The driver's delta run at the iteration-651 HEAD (`4cb537cb1`) reports **PASS
1,559 / DIFF 37 / EXITDIFF 2 / BUILDFAIL 286 / REFUSED 7,275** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,555 baselined, 0
regressions). Its four transitions are exactly iterations 648, 650 and 651, all
BUILDFAIL→PASS (`test_poly_string_aref_regexp`,
`test_poly_io_handle_methods`, `test_setter_value_nil_into_typed_writer`,
`test_nil_tested_recv_root`). The baseline is re-baselined IN PLACE (four
changed status rows, order and row count unchanged); the DIFF inventory was
already clean at **37 classified rows: 0 fixable, 31 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
No experiment note: this step changed no emitter or runtime code.

### M3 iteration 708: a constant array/hash widened by a store (1 BUILDFAIL→PASS) (2026-11-05)

`test_const_path_array_push_widens` (`module H; L = ["a"]; T = {"k" => 1};
end; H::L << 64; H::T[:s] = "v"`) emitted `L = ["a"]` with
`sp_store_any(H::L, 64)` over `Array(String)` — no matching overload — and a
`Hash(String, Int64)` receiving a Symbol key. Three helpers next to
`cr_recv_pin_kind` now scan the program for stores on a constant by LEAF name
(a bare read inside the declaring module and a `H::L` path both carry it):
`cr_const_push_widens` (a foreign pushed element boxes the array literal),
`cr_const_hash_widens` (a foreign `[]=` key/value kind marks the hash literal
with the existing `cr_mark_hash_box`), and `cr_const_init_value` (the last
initializer). `cr_recv_pin_kind` reports the constant as the boxed carrier
(1/2) so stores box and reads unbox; when neither predicate matches it FALLS
THROUGH, keeping the existing empty-literal constant pin — the first version
returned 0 there and regressed `test_empty_array_const` and
`test_gc_str_major_interval`, which the targeted subset caught before landing.
The target is BUILDFAIL→**PASS**, byte-identical to CRuby; manifest delta
exactly ONE program and the targeted 4-program run reports 4 PASS, 0
regressions, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS
at 32 rows, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,604
expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 270
expected / REFUSED 7,251**. Recorded in
`experiments/2026-11-05-constant-container-widening.md`.

### M3 iteration 707: boxed-container / append / DIFF rungs re-measured (no source change) (2026-11-05)

The frontier's remaining bounded candidates were re-measured at HEAD.
(1) Iteration 705's container-element widening (an empty array pushed a
Hash/Array → `Array(SpValue)`) was re-applied over its twelve changed programs:
**1 REFUSED→PASS** (`test_empty_array_push_container_elem`) but **ten
REFUSED→BUILDFAIL** exposures and one REFUSED→DIFF, with ten DIFFERENT first
seams (`undefined method 'number'/'n'/'fetch'/'[]?' for SpValue`, `collect!` on
`Array(Array(Int64))`, `peek` on a Hash iterator, a union `merge`, `sp_str_mul`
with Int64, a nilable index into `Array(SpValue)`, `permutation`, …). No single
fix, so it was reverted again — it cannot land before the boxed-element
dispatch. (2) `test_string_multiply_overflow` is a deliberate oracle difference:
CRuby 4.0.6 raises NoMemoryError for `"x" * (1 << 60)` (its "string size too
big" text is the C backend's). (3) The Time-container, Dir-NoMethodError and
`+s`-identity singletons were triaged: each needs a larger rung (poly-array
element typing + Rational; a complete Dir method allowlist; mutable-String
identity). (4) The next bounded candidate was recorded with its evidence:
CONSTANT array widening (`H::L = ["a"]; H::L << 64`), the constant counterpart
of iteration 703's fresh-literal lift. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows, ledger agree=107 refuse=19 diverge=2). Counts
unchanged: **PASS 1,603 / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 271 / REFUSED 7,251**. Recorded in
`experiments/2026-11-05-boxed-container-retriage.md`.

### M3 iteration 706: run `20261105-094653` adopted (1,603 PASS) (2026-11-05)

The driver's delta run at the iteration-705 HEAD confirms **PASS 1,603 / DIFF 32
/ EXITDIFF 2 / BUILDFAIL 271 / REFUSED 7,251** over 9,159 programs, and
`crystal_corpus_gate.sh` reports PASS (1,603 baselined, 0 regressions). Its
twelve delta programs carry eight status changes against the previous baseline,
exactly iterations 702–705: `test_array_local_append_prepend_widen`,
`test_bundle_int_a`, `test_array_dig_nested_index_conversion`,
`test_boxed_dig_splat_keys`, `test_poly_recv_dig_splat`,
`test_poly_value_dig_recv_hold` and `test_subjectless_when_truthiness` →
**PASS**, plus `test_ptr_array_push_poly_value` BUILDFAIL→REFUSED (iteration
702's exposure, now honestly refused again by the push arm's own gate). The
baseline is re-baselined IN PLACE with exactly those eight rows; the DIFF
inventory is clean at **32 classified rows: 0 fixable, 26 structural, 6
environmental**. Gate green (`JOBS=12`; manifest PASS, inventory PASS, ledger
agree=107 refuse=19 diverge=2). No experiment note: this step changed no emitter
or runtime code.

### M3 iteration 705: a subjectless `case` tests its when conditions for truthiness (1 REFUSED→PASS) (2026-11-05)

`subjectless_when_truthiness` was refused on its `case; when *l2` splat, but
measuring the rest of the program exposed a second, hidden gap: a subjectless
case was emitted as `case nil when <cond>`, and Crystal's `===` answers false
for a true condition (`true === nil`), so the earlier `when Object` / `when 0` /
`when []` lines would have diverged too. `cr_emit_case` now emits a subjectless
case as an if/elsif chain testing each when condition for Ruby TRUTHINESS in
source order (a when with several conditions is their `or`): a statically
truthy/falsy literal folds (`cr_lit_truthiness`, and an empty array/hash literal
folds to true), a splat condition takes the arm when any item is truthy
(`(expr).any? { |w| sp_truthy(w) }`), and everything else goes through the new
`sp_truthy` helper (Bool answers itself, Nil false, every other Object true;
gated on `uses_truthy_pred`). `subjectless_when_truthiness` REFUSED→**PASS**,
byte-identical to CRuby; manifest delta exactly ONE program, no new DIFF, no
exposure. The same turn measured and REVERTED a container-element widening for
an empty-array push: it gained `test_empty_array_push_container_elem` but turned
ten REFUSED programs into BUILDFAIL exposures and one into a DIFF (the
boxed-element method surface is the missing piece), so the trade was refused.
Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,603 expected / DIFF 32
(0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 271 expected / REFUSED
7,251**. Recorded in `experiments/2026-11-05-subjectless-case-truthiness.md`.

### M3 iteration 704: splatted `dig` + Ruby-faithful index conversion (4 REFUSED→PASS) (2026-11-05)

The fresh obstacle survey's `SplatNode` sole-obstacle bucket led to
`array_dig_nested_index_conversion`, whose only refused construct was
`p [[1]].dig(*keys)` — the rest of the program emitted but was never validated
because the refusal stopped it. A `dig` with a splat now collects every key
(fixed and spread, in source order) into one array literal and calls
`sp_dig_keys(recv, [a, *(b), c])`, since Crystal's own splat call takes a Tuple
only. Measuring against the program's expectations also exposed that the helper
was not Ruby-faithful, so: `sp_to_int_arg` implements the `to_int` protocol for
Array indices (Integer, Float truncation, a user `to_int`, `no implicit
conversion from nil to integer`, and `of <name> into Integer`), `sp_dig_step`
uses it and raises `TypeError: <class> does not have #dig method` otherwise, and
`sp_dig_nm` raises Ruby's NoMethodError for a receiver that has no dig (only an
INTERMEDIATE nil ends a dig as nil; a nil/`String` receiver raises). Four
programs are REFUSED→**PASS** byte-identical to CRuby
(`array_dig_nested_index_conversion`, `boxed_dig_splat_keys`,
`poly_recv_dig_splat`, `poly_value_dig_recv_hold`); manifest delta 8 programs and
the targeted 8-program corpus run reports **8 PASS**, 0 regressions, no new
DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,602 expected / DIFF 32
(0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 271 expected / REFUSED
7,252**. Recorded in `experiments/2026-11-05-dig-splat-and-conversion.md`.

### M3 iteration 703: fresh-literal push lift to the boxed carrier (1 BUILDFAIL→PASS) (2026-11-05)

`p [1, 2].push("x")` emitted `[1_i64, 2_i64].tap { |t| sp_store_any(t, "x") }`,
but `sp_store_any` has only `Array(SpValue)` (boxes) and `Array(T), x : T`
(keeps a concrete element) overloads, so a concrete `Array(Int64)` receiving a
String matched neither — Crystal rejected the call where Ruby widens the fresh
array at run time. `cr_lit_push_needs_lift` now detects a non-empty `NK_ArrayNode`
receiver with no splat element whose mapped element types do not include the
argument's mapped type (or whose argument has no concrete spelling), and the
store path emits the literal as the boxed carrier
`([sp_box(e0), sp_box(e1)] of SpValue)`; the elements still evaluate before the
arguments, preserving Ruby's order. Same-type pushes (`[1,2].push(3)`,
`["a"].push("b")`) are untouched, keeping the blast radius to genuinely widening
shapes. `test_bundle_int_a` BUILDFAIL→**PASS**, byte-identical to CRuby; manifest
delta exactly ONE program, no exposure, no new DIFF. The append residual stays
REFUSED (`[*a].append("s")`, `("1 2".split << 3)` and the multi-argument push)
because those need the same lift for a non-literal receiver or a separate arm.
Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,598 expected / DIFF 32
(0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 271 expected / REFUSED
7,256**. Recorded in `experiments/2026-11-05-fresh-literal-push-lift.md`.

### M3 iteration 702: one-argument `Array#append` follows `push` (1 REFUSED→PASS, 1 exposure) (2026-11-05)

Iteration 686 gated the `append`→`push` translation to two or more arguments
after the one-argument forms exposed five failures. Re-measured, the decisive
seam is the BOXED-STORE arm's receiver-name map: it renamed `prepend`→`unshift`
but left `append` spelled `append`, which Crystal does not define; and the
emitter's own name-keyed SCANS (`cr_find_pushed_elem` and the related push
scans) listed `push`/`<<`/`unshift` but not `append`, so a typed literal pushed
a foreign value with `append` was never widened to the boxed carrier. The map
now spells `append`→`push` and every push name-keyed scan also accepts
`append`; the EMISSION arms are otherwise untouched, so an `append` whose
push-shaped receiver the push arm does not cover keeps the named refusal.
`test_array_local_append_prepend_widen` REFUSED→**PASS**, byte-identical to
CRuby. Manifest delta exactly TWO programs: that PASS plus one recorded
REFUSED→BUILDFAIL exposure (`test_ptr_array_push_poly_value`; replacing its
`append` line with `push` emits the same failing code, so the alias now behaves
exactly like its target). The other three measured programs stay REFUSED
because the push arm does not cover their shapes either. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,597 expected / DIFF 32 (0
fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 272 expected / REFUSED 7,256**.
Recorded in `experiments/2026-11-05-array-append-one-arg.md`.

### M3 iteration 701: run `20261105-071355` adopted (1,596 PASS) (2026-11-05)

The driver's full corpus run at the iteration-700 HEAD confirms **PASS 1,596 /
DIFF 32 / EXITDIFF 2 / BUILDFAIL 271 / REFUSED 7,258** over 9,159 programs, and
`crystal_corpus_gate.sh` reports PASS (1,596 baselined, 0 regressions). Its four
transitions against the previous baseline are exactly iterations 696–700:
`test_splat_builtin_predicate_family` (REFUSED→PASS, the Hash arity table + split
limit), `test_object_spaceship_default` (BUILDFAIL→PASS, Ruby's Object#<=> rule),
`test_sort_by_bool_key` (BUILDFAIL→PASS, `sort_by!` via the Ruby comparator) and
`test_hash_flatten_depth` (REFUSED→PASS, the literal-depth `flat_map` lowering).
The baseline is re-baselined IN PLACE with exactly those four rows; the DIFF
inventory is clean at **32 classified rows: 0 fixable, 26 structural, 6
environmental**. Gate green (`JOBS=12`; manifest PASS, inventory PASS, ledger
agree=107 refuse=19 diverge=2). No experiment note: this step changed no emitter
or runtime code.

### M3 iteration 700: `Hash#flatten(depth)` through one-level `flat_map` rounds (1 REFUSED→PASS) (2026-11-05)

Ruby's `Hash#flatten(depth = 1)` IS `to_a.flatten(depth)`: 0 keeps the
`[key, value]` pairs, 1 (the default) interleaves them, a deeper count expands
Array values one level per count, and a negative count flattens completely.
Crystal's Hash has no `flatten` and its `Array#flatten` takes no depth (probed:
`given 1, expected 0`), which is why iteration 688 reverted a `.flatten`-chained
spelling — the negative depth had no bounded form. The emitted form now builds
the pairs as Ruby Arrays (`recv.to_a.map { |kv| [kv[0], kv[1]] }`) and applies
one `flat_map { |e| e.is_a?(Array) ? e : [e] }` round per literal depth level
(zero rounds = the pairs array), using Crystal's full `.flatten` for a negative
depth. `flat_map` was probed to flatten exactly one level on a union that
contains an Array member and on the nested pairs array, so no boxed carrier is
introduced and the result keeps its element union. A NON-literal depth is
refused by name (the round count must be static). Manifest delta exactly ONE
program (`test_hash_flatten_depth`, NEW-EMIT) and its seven `p` lines are
byte-identical to CRuby; no new DIFF. Gate green (`JOBS=12`; manifest PASS,
inventory PASS at 32 rows, ledger agree=107 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,596 expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 271 / REFUSED 7,258**. Recorded in
`experiments/2026-11-05-hash-flatten-depth.md`.

### M3 iteration 699: `sort_by!` through the Ruby comparator + Bool/nil `<=>` (1 BUILDFAIL→PASS) (2026-11-05)

`test_sort_by_bool_key`'s `b.sort_by! { |x| false }` failed inside Crystal's own
stdlib (`crystal/src/array.cr:1765`: `undefined method '<=>' for Bool`), because
Crystal's `sort_by!` compares its keys with `<=>`. Ruby's `sort_by` is a STABLE
Schwartzian transform that calls the key block once per element in input order,
and the backend already spells that as `sp_sort_by_any`. `sort_by!` with a block
on an Array now emits `sp_sort_by_bang_any(recv) { … }`, which sorts a fresh
array with that lowering and `replace`s the receiver's contents, so the
receiver's identity, aliases and self-answer all hold. Completing the comparator:
`sp_cmp_any` gained the Bool arm (0 for equal values, the cmp_failed
ArgumentError otherwise — Ruby's Object#<=>) and the two-nil arm, `sp_cmp_user`
renders `true`/`false`/`nil` on the right by inspect, and a value-position
Bool-pair `<=>` is spelled `(recv == arg ? 0 : nil)` in `cr_emit_binop_call`.
Manifest delta 40 programs (the shared comparator prelude plus the `sort_by!`
route); a targeted 40-program corpus run reports 36 PASS / 4 BUILDFAIL and the
target is the ONLY status change against the baseline (BUILDFAIL→PASS) — **0
PASS regressions**, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory
PASS at 32 rows, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,595 expected / DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 271
expected / REFUSED 7,259**. Measured residual, recorded in the note: Crystal's
`sort` invokes the comparator in the opposite operand order from CRuby's on a
two-element receiver, so an incomparable pair's error text names the operands
reversed; no corpus program prints one through the new arms.

### M3 iteration 698: Ruby's Object#<=> rule for user-object operands (1 BUILDFAIL→PASS) (2026-11-05)

`test_object_spaceship_default` (`o <=> o`, `o <=> C.new`, `o <=> D.new`) could
not build: the emitter's `<=>` matrix deliberately kept an object-kind pair on
the native call ("an object kind has Ruby's Object#<=>"), but Crystal's Object
defines no `<=>` at all. CRuby's rule (probed: a class whose `==` is always true
answers 0 for two distinct instances, so it is `self == other ? 0 : nil`, not
identity) is now emitted for a pair of user objects whose class defines no
`<=>` of its own: `(recv == arg ? 0 : nil)` when the classes match or either
side defines `==`, and the static `nil` for different classes with no `==` of
their own. The Bool key case in `test_sort_by_bool_key` is a different seam —
Crystal's own stdlib `sort_by!` requires a Comparable key — so nothing there
changed. Manifest delta exactly ONE program,
`test_object_spaceship_default` **BUILDFAIL→PASS**, byte-identical to CRuby; no
new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows,
ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,594 expected /
DIFF 32 (0 fixable; 0 rows owed) / EXITDIFF 2 / BUILDFAIL 272 expected /
REFUSED 7,259**. Recorded in
`experiments/2026-11-05-object-spaceship-default.md`.

### M3 iteration 697: run `20261105-055305` adopted (1,592 PASS) (2026-11-05)

The driver's delta run at the iteration-695 HEAD (`910b7f96a`) confirms **PASS
1,592 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 274 / REFUSED 7,259** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (0 regressions). Its two
delta programs are `test_hash_value_p` (iteration 692's `value?` → `has_value?`
alias, **REFUSED→PASS**) and `test_splat_builtin_predicate_family` (iteration
694's recorded exposure, still BUILDFAIL at that HEAD; iteration 696 turned it
into a PASS afterwards). The baseline is re-baselined IN PLACE with exactly ONE
changed row (`test_hash_value_p` REFUSED→PASS); the splat row is left REFUSED
because the run's BUILDFAIL state predates 696, so HEAD reads **PASS 1,593 /
BUILDFAIL 273 / REFUSED 7,259** (the corpus gate only floors baselined PASSes,
and `test_splat_builtin_predicate_family` is now a PASS at HEAD). The DIFF
inventory is clean at **32 classified rows: 0 fixable, 26 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
No experiment note: this step changed no emitter or runtime code.

### M3 iteration 696: Hash arity table + splat-expanded `split` limit (1 REFUSED→PASS) (2026-11-05)

The splat desugar widens a builtin name's arity across every class that spells
it (`delete` is `String#delete`'s "1+" as well as `Hash#delete`'s exactly 1), so
a splatted Hash call gets one arm per count and Crystal rejects the extra
argument at compile time where Ruby raises `ArgumentError` at run time.
`cr_emit_call` now emits Ruby's `wrong number of arguments (given N, expected
X)` for a Hash receiver whose count is outside the name's own arity — `[]`,
`key?`, `has_key?`, `include?`, `member?`, `delete`, `key`, `value?`,
`has_value?` exactly 1, `fetch` 1..2 (a blanket count rule regressed `fetch`'s
legitimate two-argument form at iteration 693, so the table is per name). The
same program's next seam was the splat-expanded `String#split` limit: Ruby's
limit goes through `to_int`, so the split arm now emits Ruby's `TypeError`
(`no implicit conversion of String/Symbol into Integer`,
`no implicit conversion from nil to integer`) for a String/mutable
String/Symbol/nil limit and truncates a Float limit with `.to_i64`; every other
limit type keeps the old emission. Manifest delta exactly ONE program,
`test_splat_builtin_predicate_family` **REFUSED→PASS**, and the emitted program
is byte-identical to CRuby (both exit 0); no new DIFF. Gate green (`JOBS=12`;
manifest PASS, inventory PASS at 32 rows, ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,593 expected / DIFF 32 (0 fixable; 0 rows
owed) / EXITDIFF 2 / BUILDFAIL 274 expected / REFUSED 7,258**. Recorded in
`experiments/2026-11-05-hash-arity-table-split-limit.md`.

### M3 iteration 695: run `20261105-035440` adopted (1,591 PASS) (2026-11-05)

The driver's delta run at the iteration-689 HEAD confirms **PASS 1,591 / DIFF 32
/ EXITDIFF 2 / BUILDFAIL 273 / REFUSED 7,261** over 9,159 programs, and
`crystal_corpus_gate.sh` reports PASS (1,588 baselined, 0 regressions). Its four
transitions are exactly iterations 686–687: `test_array_push_multi_arg`,
`test_hash_replace_variants` and `test_hash_transform_keys_bang`
REFUSED→PASS plus 687's recorded REFUSED→BUILDFAIL exposure
(`test_hash_block_valued_next`). Iteration 692 (`Hash#value?` → `has_value?`) and
692's exposure landed after this run's HEAD, so HEAD expects **PASS 1,592 /
BUILDFAIL 274 / REFUSED 7,259**. The baseline is re-baselined IN PLACE (four
changed status rows, order and row count unchanged); the DIFF inventory is
already clean at **32 classified rows: 0 fixable, 26 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No
experiment note: this step changed no emitter or runtime code.

### M3 iteration 694: Hash per-name arity table for the splatted-builtin raises — measured and reverted (no source change) (2026-11-05)

Iteration 693's recorded correction was implemented: instead of a blanket "count
other than one", each Hash name's own Ruby arity decides (`[]`/`key?`/
`has_key?`/`include?`/`member?`/`delete`/`key`/`value?`/`has_value?` exactly 1,
`fetch` 1..2), and a call outside its range emits Ruby's
`ArgumentError: wrong number of arguments (given N, expected X)`. Manifest delta:
exactly ONE program (`test_splat_builtin_predicate_family`), and the eleven
PASS→DIFF regressions of 693 are GONE — the arity table fixed them as predicted.
But the target still does not pass: it moves REFUSED→BUILDFAIL and stops at its
next seam (`expected argument #3 to 'sp_ruby_split' to be (Int64 | Nil), not
String`, a splatted String limit that Ruby answers with a TypeError). No gain,
one exposure ⇒ reverted. Conclusion: the arity table is correct but needs to
land TOGETHER with the splat-expanded `split` limit type check (Ruby's TypeError)
so the program reaches PASS instead of a new exposure. Gate green (`--fast`;
manifest PASS, inventory PASS at 32 rows). Counts unchanged: **PASS 1,592 / DIFF
32 / BUILDFAIL 274 / REFUSED 7,259**. Recorded in
`experiments/2026-11-05-hash-arity-table.md`.

### M3 iteration 693: Hash wrong-arity raises for a splatted call — measured, REGRESSED, reverted (no source change) (2026-11-05)

`test_splat_builtin_predicate_family` fails at compile time where Ruby raises at
run time: a splatted `Hash#delete(*[a, b])` / `Hash#[](*[a, b])` expands to two
arguments and Crystal's own methods reject the extra one (Ruby answers
`ArgumentError: wrong number of arguments (given N, expected 1)`). An arm
emitting that raise for a Hash receiver whose `delete`/`[]`/`fetch`/`key?` call
had a count other than one was measured: the first subset run reported ELEVEN
PASS→DIFF regressions (`test_empty_hash_key_context`,
`test_hash_fetch_block_nil_int_key`, `test_hash_fetch_keyerror`,
`test_hash_fetch_keyerror_message`, `test_hash_literal_conditional_receiver_key`,
`test_issue_3028`, `test_poly_arg_int_keyed_hash`,
`test_poly_hash_fetch_with_default`,
`test_poly_recv_string_shortcut_beside_class_method`,
`test_poly_recv_str_transform_class_method`,
`test_yield_receiver_builtin_hash_pair_enumerable`) plus two
REFUSED→BUILDFAIL exposures — `fetch(key, default)` legitimately takes two
arguments, and the blanket rule misfired on shapes the emitting paths already
lower. Reverted immediately (never land a regression). The next attempt must key
on a per-name ARITY TABLE (Ruby's `[]`/`key?` are 1, `fetch` is 1..2, `delete`
is 1), not a blanket count. Gate green (`--fast`; manifest PASS, inventory PASS
at 32 rows). Counts unchanged: **PASS 1,592 expected / DIFF 32 / BUILDFAIL 274
expected / REFUSED 7,259**. Recorded in
`experiments/2026-11-05-hash-arity-raises.md`.

### M3 iteration 692: `Hash#value?` is `has_value?` (1 REFUSED→PASS, 1 exposure) (2026-11-05)

Ruby's `Hash#value?(v)` IS `Hash#has_value?(v)`, which Crystal defines — a pure
alias, no helper. The Hash `value?` refusal entry was removed from
`cr_missing_method` (20 programs name it) and `cr_translate_name` maps
`value?` → `has_value?` for a hash receiver with no user method of the name.
Probe: `{a: 1, b: 2}.value?(2)` → `true`, `value?(3)` → `false`, identical to
CRuby. Manifest delta 2 programs: `test_hash_value_p` **REFUSED→PASS** plus one
recorded REFUSED→BUILDFAIL exposure (`test_splat_builtin_predicate_family`, which
then fails at `Hash(Symbol, Int64)#delete` with two arguments — a different
seam), **0 PASS regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,592 expected / DIFF 32 / EXITDIFF 2 /
BUILDFAIL 274 expected / REFUSED 7,259** (the 1,588/272/7,265 adopted baseline
plus iterations 686, 687 and 692). Recorded in
`experiments/2026-11-05-hash-value-alias.md` (only two of the naming programs
reach the alias; the rest refuse earlier).

### M3 iteration 691: a poly `count` dispatched in a `case` — measured and reverted (no source change) (2026-11-05)

`test_poly_string_count_object_count` needs a runtime dispatch for a
zero-argument `count` on a poly receiver whose program defines its own
`Object#count`: String/mutable-String arms raise Ruby's ArgumentError (Crystal's
`String#count` cannot compile without a set — iteration 680's definite-String
arm), an Array/Hash arm is the size, and everything else answers the program's
own method. A `case` was emitted at the CALL SITE (not a helper, so the else arm
could name the program's method), gated on a scope named `count` that is an
instance method of `Object` (or a top-level def). The arm fired and the emitted
`case` covered the arms, but the else arm `count()` does not resolve: the
program's `class Object; def count = …; end` is emitted as an instance method
inside a `class Object` reopen, not as a top-level function, and a
receiver-typed call in the else arm is the same wall (no common `count` on the
union). Reverted. This shape needs the boxed/kind dispatch model
(`sp_box_send` on the value's run-time class). Gate green (`--fast`; manifest
PASS, inventory PASS at 32 rows). Recorded in
`experiments/2026-11-05-poly-count-dispatch.md`.

### M3 iteration 690: run `20261105-023427` adopted (1,588 PASS) (2026-11-05)

The driver's delta run at the iteration-684 HEAD (`e3d73c4b3`) confirms **PASS
1,588 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 272 / REFUSED 7,265** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,586 baselined, 0
regressions). Its two transitions are exactly iteration 684
(`test_frozen_string_global_survives_gc`, `test_string_dedup_frozen_self`, both
REFUSED→PASS); iterations 686 (multi-argument `Array#append`) and 687
(`Hash#replace` with matching K/V) landed AFTER this run's HEAD and are still to
be confirmed by the next one — expected at HEAD: **PASS 1,591 / BUILDFAIL 273
(687's one exposure) / REFUSED 7,261**. The baseline is re-baselined IN PLACE
(two changed status rows, order and row count unchanged); the DIFF inventory is
already clean at **32 classified rows: 0 fixable, 26 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No
experiment note: this step changed no emitter or runtime code.

### M3 iteration 689: `Hash#update` with a block as `merge!` — implemented, measured and reverted (no source change) (2026-11-05)

Ruby's `Hash#update` IS `merge!` — with or without a conflict block, whose
callback is `|key, old, new|` in both languages (probed: Crystal's
`merge!(other) { |k, o, n| }` answers the same values), while Crystal's own
`update` yields only the old value. The block form of `update` on a Hash receiver
was therefore translated to `merge!` in `cr_translate_name`; the probe matched
CRuby (`{a: 1}` updated with `{a: 5}` under `o - n` → `{a: -4}`). Manifest delta
3 programs, all emitted and run: **zero gains** — `test_hash_block_valued_next`
(687's exposure, the target) then fails at `argument #2 of yield expected to be
SpValue, not (Int64 | SpValue)` (the boxed merge-block value model) and the second
program exposes a new seam — three downgrades and no PASS, so it was reverted.
The translation is exact but cannot land before the value-model rung; recorded
for it. Gate green (`--fast`; manifest PASS, inventory PASS at 32 rows). Counts
unchanged: **PASS 1,591 / DIFF 32 / BUILDFAIL 273 / REFUSED 7,261**. Recorded in
`experiments/2026-11-05-hash-update-block.md`.

### M3 iteration 688: `Hash#flatten` implemented, measured and REVERTED (no source change) (2026-11-05)

Ruby's `Hash#flatten(depth = 1)` answers its `[key, value]` pairs flattened (the
pairs array at depth 0, one level down by default, deeper for a larger depth).
Crystal's `Hash#to_a` yields Tuples (which `Array#flatten` does not descend) and
its `flatten` takes NO depth argument (probed), so the emission was
`(h).to_a.map { |kv| [kv[0], kv[1]] }.flatten` repeated `depth` times for a
literal depth; the probe matched CRuby at depths 0/1/2. Manifest delta: exactly
ONE program — `test_hash_flatten_depth`, REFUSED→BUILDFAIL, because its
`h.flatten(-1)` (Ruby's "flatten completely") has no bounded Crystal spelling and
fell through to the raw call. The other `Hash#flatten`-refusing programs never
reach the arm (an earlier obstacle), so the change had no gain and one exposure;
reverted. Conclusion: `Hash#flatten` is corpus-neutral today and needs either an
explicit refusal of the negative depth or a small recursive helper. Gate green
(`--fast`; manifest PASS, inventory PASS at 32 rows). Counts unchanged: **PASS
1,591 / DIFF 32 / BUILDFAIL 273 / REFUSED 7,261**. Recorded in
`experiments/2026-11-05-hash-flatten-measured.md`.

### M3 iteration 687: `Hash#replace` with matching K/V goes through a helper (2 REFUSED→PASS, 1 exposure) (2026-11-05)

Ruby's `Hash#replace(other)` swaps the receiver's CONTENTS in place and answers
the receiver; Crystal's Hash has no such method (10 programs first-refused on
it). A helper over one K/V pair — `h.clear; other.each { |k, v| h[k] = v }; h` —
is exact: the receiver is cleared and refilled, so its identity and every alias
stay valid and it answers the receiver as in CRuby. `cr_missing_method` now keeps
the Hash `replace` refusal only when the call's single argument does not share the
RECEIVER's analyzer type (a mismatched K/V would not compile through the helper),
and `cr_emit_call_special` routes a matching `replace` through the gated
`sp_hash_replace`. Probe: `h.replace({b: 2, c: 3})` prints `{b: 2, c: 3}` /
`true` for `r.equal?(h)`, exactly CRuby. Manifest delta 3 programs:
`test_hash_replace_variants` and `test_hash_transform_keys_bang`
**REFUSED→PASS**, plus one recorded REFUSED→BUILDFAIL exposure
(`test_hash_block_valued_next`, unblocked by the same shape and failing later),
**0 PASS regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2 — the first run hit the documented difference-test flake and passed on
the re-run with `--jobs 12`). Recorded in
`experiments/2026-11-05-hash-replace.md`.

### M3 iteration 686: a multi-argument `Array#append` is `push` (1 REFUSED→PASS) (2026-11-05)

`append` was refused by the container table with the self-contradictory message
`Crystal spells Array#append `push`` — the emitter knew the translation but
refused it, because the push arm's boxed/lifted receiver machinery came later.
Translating EVERY `Array#append` was measured first: 7 programs moved with one
REFUSED→PASS (`test_array_push_multi_arg`) and FIVE REFUSED→BUILDFAIL exposures
(the one-argument receivers still hit lifted/boxed shapes the push arm does not
cover). The translation is therefore gated to the MULTI-argument form
(`argc >= 2`), where Ruby's `append(a, b, …)` and Crystal's `push(a, b, …)` agree
exactly: `cr_missing_method` keeps the named refusal below two arguments and
`cr_translate_name` maps `append` → `push` for an Array/object-array receiver
with two or more. Manifest delta exactly 1 program, REFUSED→PASS, **0
regressions**, no exposures. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Recorded in `experiments/2026-11-05-array-append-multi-arg.md`.

### M3 iteration 685: `"lit".frozen?` answers from the literal's frozen flag (corpus-neutral, probe-verified) (2026-11-05)

The static `frozen?` arm (iteration 480) answers `true` for the immediate kinds
and `false` for every other kind once the program contains no `freeze` call, but
deliberately EXCLUDES a String receiver because the source-level
`# frozen_string_literal: true` pragma was thought invisible to the emitter. It
is not: Prism records the pragma per literal in the node's `fzl` flag, so a String
LITERAL's answer is exact — the arm now answers `true`/`false` from
`nt_int(g->nt, recv, "fzl", 0)` for a `NK_StringNode` receiver (still gated on no
`freeze` call anywhere), while any other String value (computed, `dup`, `SpStr`)
keeps its refusal since its frozen-ness is unbounded. Manifest delta: ZERO
programs (no corpus program calls `frozen?` on a direct literal); kept and
documented as corpus-neutral, exactly as iteration 680's `String#count` arm.
Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,588 expected / DIFF
32 / BUILDFAIL 272 / REFUSED 7,265**. Recorded in
`experiments/2026-11-05-string-literal-frozen.md`.

### M3 iteration 684: `x.freeze` on an immutable String is a no-op (2 REFUSED→PASS) (2026-11-05)

`freeze` was refused by the "not available on this receiver" gate (84 programs
name it as their first obstacle). In this model an IMMUTABLE String cannot be
mutated in place — mutation goes through the mutable `SpStr` handle or is refused
— so the frozen bit is unobservable except through `frozen?`, and a program
containing a `freeze` call already gets `frozen?` refused for a
String/Range/Regexp receiver (iteration 480's deliberate split). A zero-argument
`freeze` on a definite immutable String/Integer/Float/Symbol receiver (not an
`SpStr`, not a user method) now emits its receiver unchanged; a mutable `SpStr`
receiver keeps the refusal, since Ruby's `FrozenError` on a later mutation is not
modelled. Manifest delta exactly 2 programs, both **REFUSED→PASS**
(`test_frozen_string_global_survives_gc`, `test_string_dedup_frozen_self`), **0
PASS regressions**, no exposures. Gate green (`JOBS=12`; ledger agree=107
refuse=19 diverge=2). Recorded in `experiments/2026-11-05-freeze-noop.md`.

### M3 iteration 683: `Enumerator#peek` and the StopIteration name — measured and reverted (no source change) (2026-11-05)

`test_issue_3229` (BUILDFAIL) uses `next`, `peek`, `rewind` and finally reports
the exhausted iterator's class (`p (g.next rescue $!.class)` → `StopIteration`).
`peek` was implemented as a gated helper (`def sp_enum_peek(it); it.next; end`,
valid because an iterator's state is its STRUCT, so a by-value parameter answers
the next element without consuming the receiver) plus a `TY_ENUMERATOR` arm, and
the exhaustion name needed a `"StopIteration"` special case in
`sp_ruby_class_name` (Crystal raises `Iterator::Stop`, which the generic
`…Iterator…`→Enumerator rule was reporting as "Enumerator"). Two blockers kept it
from landing: (1) `sp_ruby_class_name` lives in the UNCONDITIONAL prelude, so the
one-line name mapping changed EVERY emitted program's hash (1,892 rows — a
whole-corpus delta that cannot be reviewed or subset-run) and would need its own
`uses_…` gate; (2) `e.rewind` is the NEXT seam
(`undefined method 'rewind' for Range::ItemIterator`) and needs the source
re-evaluated — the re-iterable enumerator value, not a method alias. With only
`peek` the program still cannot pass, so both edits were reverted. Gate green
(`--fast`; manifest PASS, inventory PASS at 32 rows). Counts unchanged: **PASS
1,586 / DIFF 32 / BUILDFAIL 272 / REFUSED 7,267**. Recorded in
`experiments/2026-11-05-enumerator-peek-and-stop.md`.

### M3 iteration 682: `obj.method(:m).call(args)` rewritten at the call site — measured and reverted (no source change) (2026-11-05)

Frontier item (2) is the first-class `method(:m)` value (134 corpus programs
mention `.method(:`; 130 are REFUSED); the corpus uses it in **385 `.call` sites**
and **51 `&` sites**. Since Crystal has no Method value, the smallest faithful
piece is a call-site rewrite: `X.method(:lit).call(args)` (a literal Symbol, no
block) emits the direct dispatch `X.m(args)`, with the call's own block carried
through (probed: `A.new.method(:f).call(4)` prints 8 like CRuby). Measured over
the manifest's 5 affected programs: **zero gains** — every one of them ALSO uses
the bound value in another way (stored, passed, `&`-converted, `arity`/`name`
read), so the rewrite only unblocks them into their next seam: four
REFUSED→BUILDFAIL exposures and one REFUSED→DIFF. Reverted. Conclusion:
`method(:m)` needs the VALUE model (receiver + name + arity, with
`call`/`to_proc`/`arity`), not a call-site rewrite; the measured shape counts are
recorded in `experiments/2026-11-05-bound-method-call-rewrite.md`. Gate green
(`--fast`; manifest PASS, inventory PASS at 32 rows). Counts unchanged: **PASS
1,586 / DIFF 32 / BUILDFAIL 272 / REFUSED 7,267**.

### M3 iteration 681: run `20261105-014357` adopted (1,586 PASS) (2026-11-05)

The driver's delta run at the iteration-680 HEAD (`94c61037a`) confirms **PASS
1,586 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 272 / REFUSED 7,267** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,583 baselined, 0
regressions). Its three transitions are exactly iteration 679, all
BUILDFAIL→PASS (`test_ivar_recv_before_call_arg`, `test_generator_element_cycle`,
`test_reader_operands_pure_read`); iteration 680's `String#count` arm is
corpus-neutral as recorded. The baseline is re-baselined IN PLACE (three changed
status rows, order and row count unchanged); the DIFF inventory is already clean
at **32 classified rows: 0 fixable, 26 structural, 6 environmental**. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No experiment note: this step
changed no emitter or runtime code.

### M3 iteration 680: a zero-argument `String#count` raises Ruby's ArgumentError (corpus-neutral, probe-verified) (2026-11-05)

Crystal's own `String#count` does not COMPILE with no arguments (its stdlib body
calls `in_set?()`; the compiler rejects it inside `string.cr`), while Ruby raises
`ArgumentError: wrong number of arguments (given 0, expected 1+)` at run time —
so `"…".count` was a compiler-crash-shaped BUILDFAIL. The 0-argument `count` arm
(Array/Hash/Range → `.size`) gained the String/mutable-String case, emitting
`(raise ArgumentError.new("wrong number of arguments (given 0, expected 1+)"))`
with Ruby's exact class and text (probed: byte-identical to CRuby). The manifest
delta is ZERO programs — the corpus's zero-argument `count` sites all sit on
POLY/union receivers (whose String arm still needs the per-kind dispatch,
`test_poly_string_count_object_count`) — but the arm is kept because it removes a
real mistranslation for a construct Ruby answers at run time. Gate green
(`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger agree=107 refuse=19
diverge=2). Counts unchanged: **PASS 1,586 expected / DIFF 32 / BUILDFAIL 272
expected / REFUSED 7,267**. Recorded in
`experiments/2026-11-05-string-count-zero-args.md`.

### M3 iteration 679: `Array.new(n) { |i| … }` binds its index as an Integer (3 BUILDFAIL→PASS) (2026-11-05)

`junk = []; 200.times { |k| junk << Array.new(64) { |q| q + k } }` emitted an
`Array.new(64_i64) do |q| q + k end` whose index is Crystal's **Int32** while
Ruby's is an Integer (this backend's Int64), so the element arithmetic stayed
Int32 and the `Array(Array(Int64))` slot rejected the result
(`expected argument #1 to 'Array(Array(Int64))#<<' to be Array(Int64), not
Array(Int32)`). `cr_emit_block` now emits the parameter through a temp
(`__spaiN`) and binds the real parameter as `i = __spaiN.to_i64` at the top of
the block when the call is `Array.new` on the Array constant. (The first version
tested the array's ADDRESS (`if (array_new_idx && i == 0)`), always true, which
blanked every block parameter — caught by building the target and fixed to
`array_new_idx[0]`.) The target is byte-identical to CRuby; the manifest delta is
13 programs, all emitted and run: 10 PASS, 3 BUILDFAIL at their baseline
statuses and THREE BUILDFAIL→PASS transitions
(`test_ivar_recv_before_call_arg`, `test_generator_element_cycle`,
`test_reader_operands_pure_read`), **0 regressions**. Gate green (`JOBS=12`;
ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-05-array-new-block-index.md`.

### M3 iteration 678: a nilable getter's maybe-nil receiver — two candidates measured, neither landed (no source change) (2026-11-05)

Both remaining `undefined method '<<' for Nil` BUILDFAILs have a nilable receiver
at a non-nil-safe use (`errors().<< "…"` from an inherited lazy-init getter, and
`h[:k].<< "!"` from a hash element). Two candidates were measured:
(1) widening `cr_emit_recv`'s maybe-nil assert gate to array/object-array/hash
and then to `TY_POLY_ARRAY`/`TY_POLY` — the assert still did not fire because the
callee lookup for a BARE call to an INHERITED getter does not find the callee
scope, so `cr_call_may_nil` returns 0; (2) a lazy-init assert on the getter's own
tail read (`cr_body_lazy_inits` recognises `@n = <v> if @n.nil?`), which DID emit
`@errors.not_nil!` and made the getter non-nilable, but the program's next error
is the push into the boxed element (`no overload matches 'Array(T)#<<(value : T)'`)
because the receiver is a CALL over a pinned `Array(SpValue)` and
`cr_recv_pin_kind` cannot see through a getter call. Manifest delta exactly one
program, no status change; both reverted. Conclusion: these need the boxed-element
store seen through a getter call plus a chain-wide bare-call callee lookup — the
boxed-container model, not a standalone assert. Gate green (`--fast`; manifest
PASS, inventory PASS at 32 rows). Counts unchanged: **PASS 1,583 / DIFF 32 /
BUILDFAIL 275 / REFUSED 7,267**.

### M3 iteration 677: `.lazy` on a step enumerator measured and reverted; two-arg raise checked (no source change) (2026-11-05)

Crystal's iterators are lazy already and `Iterator#lazy` does not exist (probed),
so `n.step.lazy.map { … }.first(2)` (`test_step_noarg_boxed_recv`) failed at the
call. A candidate in `cr_emit_call_special` dropped `.lazy` when the receiver is
a `step` call; measured, the next error was
`MapIterator(StepIterator(Int64, …), Int64, Float64).new … Proc(Float64, Float64)`
— the receiver is a UNION of two StepIterator instantiations and the block
parameter carried one instantiation's element type, i.e. the member-list problem
again. The change bought nothing (manifest delta exactly that program) and was
REVERTED. Also checked: `raise ArgumentError, "boom"` already emits
`raise(ArgumentError.new("boom"))` and agrees with CRuby, so the corpus's
remaining `wrong number of arguments for 'raise'` program is the parked
class-value surface (`k = WidgetError; raise k, "one"`), not this arm. Gate green
(`--fast`; manifest PASS, inventory PASS at 32 rows). Counts unchanged: **PASS
1,583 / DIFF 32 / BUILDFAIL 275 / REFUSED 7,267**.

### M3 iteration 676: run `20261105-005838` adopted (1,583 PASS) (2026-11-05)

The driver's delta run at the iteration-675 HEAD (`d3b76eeb0`) confirms **PASS
1,583 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 275 / REFUSED 7,267** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,579 baselined, 0
regressions). Its five transitions are exactly iterations 672–675:
`test_while_tail_return_type`, `test_method_param_destructure`, `test_issue_2930`
and `test_raise_only_method_more_positions` BUILDFAIL→PASS, plus iteration 673's
recorded REFUSED→BUILDFAIL exposure (`test_local_read_before_widen`). The
baseline is re-baselined IN PLACE (five changed status rows, order and row count
unchanged); the DIFF inventory is already clean at **32 classified rows: 0
fixable, 26 structural, 6 environmental**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). No experiment note: this step changed no emitter
or runtime code.

### M3 iteration 675: a block whose value is built from a raise-only call answers nil (1 BUILDFAIL→PASS) (2026-11-05)

`def version = raise(NotImplementedError, …)` is typed VOID (every path raises),
so `ms.map { |mm| mm.version.size + 1 }` emitted a block whose value Crystal
cannot type (`NoReturn`): `can't infer block return type`. Ruby never reaches
that value (the call raises), so any concrete type is faithful.
`cr_subtree_has_void_call` scans a whole subtree (single refs AND array
children) for a CallNode typed TY_VOID, and `cr_emit_block` appends a trailing
`nil` statement when the block's TAIL contains one. The rescue shapes are
EXCLUDED (`RescueModifierNode`/`RescueNode` in the tail): a tail that is a
rescue answers the rescue's value, and appending nil there regressed
`test_block_body_rescue` and `test_block_tail_rescue_modifier` in the first
measurement (both restored and re-run PASS). The target is byte-identical to
CRuby; the manifest delta is 12 programs, all emitted and run, with exactly one
transition — `test_raise_only_method_more_positions` **BUILDFAIL→PASS** — and
**0 PASS regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Recorded in `experiments/2026-11-05-block-void-tail.md`.

### M3 iteration 674: a 2+-parameter block over a poly receiver auto-splats (1 BUILDFAIL→PASS) (2026-11-05)

`[[[1, 2], [3, 0]]].map { |r| r.reject { |a, b| b == 0 } }` emitted
`r.reject() do |a, b|` — `r` is a block parameter of the outer `map`, so its
analyzer type is TY_POLY, and Crystal's `Array(Array(Int64))#reject` yields ONE
value (the pair Array), so two parameters are an error; Ruby auto-splats that
element across them. The block emitter already has this shape (`splat`:
`do |__cr_elemN|` plus `a, b = __cr_elemN`), but its condition asked
`ty_block_yield(recv_ty, meth, …)`, which answers nothing for a POLY receiver.
The `splat` condition gained the POLY/UNKNOWN case for the element-yielding
iterators (`each`/`map`/`collect`/`select`/`filter`/`reject`/`filter_map`) when
the block has 2+ parameters (a Hash element, a Tuple at run time, destructures
the same way). The target is byte-identical to CRuby; the manifest delta is 9
programs, all emitted and run, with exactly one transition —
`test_issue_2930` **BUILDFAIL→PASS** — and **0 PASS regressions**. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-05-poly-block-autosplat.md` (iteration 673's exposure,
`test_local_read_before_widen`, is measured there as the per-kind dispatch
family — Integer bit read vs String character read — not a local nilability
fix).

### M3 iteration 673: a splat multiple assignment from a non-literal Array value (1 BUILDFAIL→PASS, 1 exposure) (2026-11-05)

`def rest3((a, *r)); [a, r]; end` emitted `a = __destr_…` (the WHOLE array into
`a`, `r` never bound): the analyzer's destructuring desugar produced the right
MultiWriteNode (`lefts=[a]`, `rest=*r`), but the emitter's splat arm is gated on
a LITERAL array RHS and on `cr_masgn_real()`, which deliberately answers 0 for
the synthesized `__destr_*` parameter masgn, so the fallthrough emitted only the
plain lefts. A new case handles a splat assignment whose RHS is a non-literal
Array VALUE (a real masgn or the `__destr_*` source) with a rest and no post
targets: the RHS is evaluated once into a temp and Ruby's rule is emitted per
element — `a = __sp_mwN[0]?` (nil past the end) and
`r = __sp_mwN.size > 1 ? __sp_mwN[1..] : __sp_mwN[0, 0]` (an empty Array of the
same element type). The target is byte-identical to CRuby; the manifest delta is
exactly 2 programs: the target **BUILDFAIL→PASS** and one recorded
REFUSED→BUILDFAIL exposure (`test_local_read_before_widen`, unblocked by the same
shape and then failing at `undefined method '[]' for Int64` — a nilable/union
read, not this arm), **0 PASS regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-05-splat-masgn-value.md`.

### M3 iteration 672: a maybe-nil method call asserts at an arithmetic operand; a loop tail answers nil (1 BUILDFAIL→PASS) (2026-11-05)

`def count_up(x); until false; return x * 2 if x > 3; x += 1; end; end` then
`puts count_up(1) + 10` failed with `undefined method '+' for Nil`: Crystal types
a loop tail `T | Nil` (the normal exit answers nil) while the analyzer's
shared-handle tail walk said the tail answers no nil. Two probes pinned the
halves — `def f(x) = x > 0 ? 1 : nil` DID assert at the operand, a `until` tail
did not, and no maybe-nil user-method CALL was asserted at a binop at all.
`cr_emit_operand_nn` is split (`cr_emit_operand_nn_cmp(..., cmp)`, old name kept
as the `cmp = 0` wrapper) and its last resort is `cr_call_may_nil(g, id)` — a
user method whose tail may answer nil asserts at an arithmetic operand exactly
where Ruby raises NoMethodError, while a COMPARISON keeps the union (`x == nil`
is legal). `cr_call_may_nil` now also answers maybe-nil when the callee's body
TAIL is a `while`/`until` node (its normal exit is nil; a `break` value is the
only other answer). The target is byte-identical to CRuby; the manifest delta is
44 programs (the operand assert is broad), all emitted and run, with exactly one
transition — `test_while_tail_return_type` **BUILDFAIL→PASS** — and **0 PASS
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-05-maybe-nil-operand-and-loop-tail.md`.

### M3 iteration 671: run `20261105-000407` adopted (1,579 PASS) (2026-11-05)

The driver's delta run at the iteration-670 HEAD (`b37dcdc0d`) confirms **PASS
1,579 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 278 / REFUSED 7,268** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,575 baselined, 0
regressions). Its four transitions are exactly iterations 667–668, all
REFUSED→PASS (`test_string_byteslice`, `test_poly_byteslice_range`,
`test_source_encoding_binary_literal`, `test_slice_length_overflow`). The
baseline is re-baselined IN PLACE (four changed status rows, order and row count
unchanged); the DIFF inventory is already clean at **32 classified rows: 0
fixable, 26 structural, 6 environmental**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). No experiment note: this step changed no emitter
or runtime code.

### M3 iteration 670: per-kind String transforms on a union receiver — three gate variants measured, all reverted (no source change) (2026-11-04)

The cheapest concrete sub-piece of the boxed/kind dispatch model is a
zero-argument String transform (`strip`/`lstrip`/`rstrip`/`upcase`/`downcase`/
`capitalize`) on a poly/union receiver, dispatched with a runtime
`case` (probed standalone: it compiles and dispatches even when neither arm is in
the static type). Three gates were measured:
poly/unknown/union (20 programs; **two PASS→DIFF** regressions —
`test_poly_dispatch_mutated_string`, `test_toplevel_def_private_on_object`),
union-or-poly-SpStr (5 programs; the same `test_poly_dispatch_mutated_string`
regression), and union-only (3 programs, **no transition at all** — neutral).
All three were reverted. The poly gates are unsafe because a widened/`SpValue`
receiver's own runtime method surface is what answers those names today; the
union-only gate is safe but buys nothing, since Crystal's own static union
dispatch already answers the corpus's shapes arm by arm when every arm has the
method. The durable fix needs the emitted union's MEMBER LIST (one `case` arm per
member), not just the boolean `cr_value_emitted_union`. Recorded in
`experiments/2026-11-04-union-string-transform-dispatch.md`. Counts unchanged:
**PASS 1,579 expected / DIFF 32 / BUILDFAIL 278 / REFUSED 7,268**.

### M3 iteration 669: render propagation into a block measured and reverted; three dead ends recorded (no source change) (2026-11-04)

The non-render `.class` family (53 programs) includes the very common
`p a.map { |x| x.class }`: the class-name shim is a DISPLAY value and the block
body sees `class_render = 0`. A candidate that captures
`g->cur_ctx.class_render` at the top of `cr_emit_call` (the children clobber
`cur_ctx`) and re-sets it around `cr_emit_block` for
`map`/`collect`/`each`/`select`/`reject`/`filter`/`flat_map`/`each_with_index`
made the probe print `[Float]` like CRuby, but the manifest delta's four
programs produced NO gain (`test_boxed_tms_times` REFUSED→BUILDFAIL — it then
fails at its next seam, Process::Tms `utime`) and one exposure, so it was
REVERTED. Three more dead ends are recorded in
`experiments/2026-11-04-render-propagation-measured.md`: a compile-time
`define_method` needs an analyzer-side scope (the analyzer reports `methods=0`,
so an emission arm alone cannot make the call sites resolve); `nil << x` on a
hash-element receiver needs the parked nil-extension model (no assert site
covers a hash element); and emitting a raise for "a name that is neither a
builtin nor a program method" is unsound because the emitter's allowlist is
deliberately incomplete. Gate green (`--fast`; manifest PASS, inventory PASS at
32 rows). Counts unchanged: **PASS 1,579 expected / DIFF 32 / BUILDFAIL 278 /
REFUSED 7,268**.

### M3 iteration 668: an ARGV element's `to_i` reads past the end as nil, then 0 (1 REFUSED→PASS) (2026-11-04)

Iteration 667 left `test_slice_length_overflow` at REFUSED→DIFF: it starts with
`n = ARGV[0].to_i`, the corpus runs with no arguments, and the emitted
`sp_to_i_arg(ARGV[0], 10)` raised Crystal's IndexError where Ruby answers nil
(and `nil.to_i` is 0). The `String#to_i` arm now emits the ARGV element read
nil-tolerantly (`ARGV[i]?`) when the receiver is an `ARGV[i]` index read, and
`sp_to_i_arg` gains a `Nil` overload answering 0. The target now agrees with
live CRuby line for line (its pinned `.expected` assumes `n == INT64_MAX`, an
ARGV-dependent oracle drift — the corpus judge is the live run). The manifest
delta is 52 programs, the shared helper block only; all were emitted and run:
44 PASS, 8 BUILDFAIL (their baseline statuses) and exactly one transition —
`test_slice_length_overflow` **REFUSED→PASS**, **0 regressions**, and the
iteration-667 owed inventory row is no longer needed. Gate green (`JOBS=12`;
ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-argv-to-i-nil.md`.

### M3 iteration 667: `String#byteslice` through Crystal's `byte_slice?` (3 REFUSED→PASS) (2026-11-04)

`byteslice` was refused by the allowlist (12 programs), so those programs
emitted nothing. Ruby's forms were probed on the live oracle (Ruby 4.0.6): the
(start, count) pair and a Range slice exactly as Crystal's `byte_slice?` does
(same nil past the end), while the ONE-integer form is the single byte at that
index (`"hello".byteslice(1)` is `"e"`, nil out of range). A definite-String
receiver's `byteslice` with one or two arguments now emits
`recv.byte_slice?(a [, b])`, spelling the count as `, 1` for the single
non-Range argument. Manifest delta 4 NEW-EMIT programs, all run:
`test_string_byteslice`, `test_poly_byteslice_range` and
`test_source_encoding_binary_literal` **REFUSED→PASS**, and
`test_slice_length_overflow` REFUSED→DIFF whose inventory row is **owed** to the
adoption iteration (it is REFUSED in the committed baseline, so the row would be
stale now; the cause is measured: `ARGV[0].to_i` with no argument raises where
Ruby answers nil — a nil-tolerant `ARGV[i]` read plus an `sp_to_i_arg(s : Nil,
base)` overload fixes it). Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Recorded in `experiments/2026-11-04-byteslice.md`.

### M3 iteration 666: run `20261104-225924` adopted (1,575 PASS) (2026-11-04)

The driver's delta run at the iteration-665 HEAD (`61a3d0131`) confirms **PASS
1,575 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 278 / REFUSED 7,272** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,571 baselined, 0
regressions). Its four transitions are exactly iterations 662–665, all
BUILDFAIL→PASS (`test_module_function_through_nested_include`,
`test_inherited_cmethod_self_call_override`, `test_step_nil_limit_boxed_recv`,
`test_time_require_alone_stays_native`). The baseline is re-baselined IN PLACE
(four changed status rows, order and row count unchanged); the DIFF inventory is
already clean at **32 classified rows: 0 fixable, 26 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No
experiment note: this step changed no emitter or runtime code.

### M3 iteration 665: `Time.iso8601`/`Time.xmlschema` class parsers (1 BUILDFAIL→PASS) (2026-11-04)

The instance formats (`t.iso8601`, `t.httpdate`, `t.rfc2822`) were already
emitted through the Time-field arm and `sp_time_iso`/`sp_time_rfc2822`, but the
`require "time"` CLASS parsers had no arm, so `Time.iso8601("…")` emitted a
Crystal call that does not exist. `cr_call_remap` now emits
`Time.parse_rfc3339(<arg>)` for `Time.iso8601`/`Time.xmlschema` with one
argument and no block (a program's own class method of the name wins): Crystal's
RFC 3339 parser reads the same text the ISO 8601 dialect uses, offsets and
fractional seconds included, and keeps the string's own offset as Ruby does. The
target is byte-identical to CRuby; the manifest delta is exactly that program
(`test_time_require_alone_stays_native` **BUILDFAIL→PASS**) and a 17-program
`iso8601`/`xmlschema` subset shows exactly that one transition with **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-04-time-class-parsers.md` (the `Time.parse` /
`rfc2822` / `httpdate` class parsers remain: Crystal has no free-form or
RFC 2822/HTTP-date readers, so they need their own format strings).

### M3 iteration 664: a literal nil step limit takes the lazy step form (1 BUILDFAIL→PASS) (2026-11-04)

The poly/union `step` arm has an EAGER helper family (`sp_step2`, a materialized
Array) and a LAZY one (`sp_step2_i`, a Crystal Range iterator).
`int_or_float.step(nil, 3)` — Ruby's endless step — chose the eager form, whose
Float overload called `limit.to_f` on the nil limit (`undefined method 'to_f' for
Nil`). The arm now takes the lazy form whenever the LIMIT argument (argv[0]) is
a literal `nil`, and `sp_step2_i`'s Int/Float overloads return the endless
iterator (`(x..).step(by)` / `(x..Float64::INFINITY).step(by)`) when the limit is
nil (a `limit : Nil` overload does not win Crystal's overload resolution against
the unrestricted one — measured — so the check is in the body). The target is
byte-identical to CRuby; the manifest delta is exactly 2 programs, both run — the
target `test_step_nil_limit_boxed_recv` **BUILDFAIL→PASS** and the baselined
`test_boxed_endless_float_step` holding its PASS, **0 regressions**. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-step-nil-limit.md` (with three measured dead ends:
`const_defined?(variable)`, a non-render `.class` inside a block, and zero-arg
`String#count`).

### M3 iteration 663: a bare `filter` keeps the program's method and a bare `select()` is qualified (1 BUILDFAIL→PASS) (2026-11-04)

`p([to_s, filter, pick])` emitted `p([self.to_s(), select(), pick()])`: `filter`
was renamed to Crystal's `select`, and a BARE `select()` parses as Crystal's
channel-`select` keyword (`unexpected token: "("`); qualifying it then exposed
that the call and the `def self.filter` definition disagreed (the call renamed,
the def not); and the receiverless form still renamed because
`cr_user_method_ok` was asked with `bare = 0`. The bare-call arm now emits
`self.select(...)` when the emitted name is Crystal's `select` and the enclosing
method's class chain defines the Ruby name (singleton chain for a cmethod,
instance chain otherwise), and the `filter`/`filter!` translation asks
`cr_user_method_ok` with `recv < 0` and consults the named class's
singleton/instance chains for a CONSTANT (class value) receiver. The target is
byte-identical to CRuby; the manifest delta is exactly that program
(`test_inherited_cmethod_self_call_override` **BUILDFAIL→PASS**) and a
36-program filter/select/cmethod subset shows exactly that one transition with
**0 regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Recorded in `experiments/2026-11-04-bare-select-and-filter.md`.

### M3 iteration 662: `module_function` methods get their instance copy (1 BUILDFAIL→PASS) (2026-11-04)

`module_function` methods were emitted only as `def self.x`, but Ruby makes each
of them BOTH a module method and a private instance method — so `module
Formatting; include Labels; end` plus `class Registry; include Formatting; end`
gets `short_label` through the mixin chain, and with only the module-function
half the include contributed nothing (`undefined method 'short_label' for
Registry`). `cr_emit_class`'s module body loop now emits a `module_function`
scope twice: the `def self.x` and an instance copy (`s->is_cmethod` cleared for
the second `cr_emit_method` and restored), whose bare calls resolve to the
module's own instance methods as Ruby's did. The target
(`test_module_function_through_nested_include`) is byte-identical to CRuby; the
manifest delta is exactly 9 programs, all emitted and run — the target
**BUILDFAIL→PASS** and the eight other `module_function`/`define_method`
programs holding their status, **0 regressions**. Gate green (`JOBS=12`;
ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-module-function-instance-copy.md`.

### M3 iteration 661: run `20261104-220316` adopted (1,571 PASS) (2026-11-04)

The driver's delta run at the iteration-660 HEAD (`6e1507804`) confirms **PASS
1,571 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 282 / REFUSED 7,272** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,559 baselined, 0
regressions). Its twelve transitions are exactly iterations 653 and 655–660:
`test_poly_sub_regexp_user_method_name` and
`test_cmethod_default_new_subclass` and
`test_namespaced_class_named_like_builtin_module` REFUSED→PASS, the four
`enumerator-values`/`blockless-enumerator-value` DIFF→PASSes,
`test_hash_key_user_hash_only` DIFF→PASS, and
`test_poly_gsub_str_arm`/`test_io_puts_print_binary`/`test_issue_3062`/
`test_dynamic_new_skips_modules` BUILDFAIL→PASS. The baseline is re-baselined IN
PLACE (twelve changed status rows, order and row count unchanged) and the five
PASS-flipped inventory rows are removed: the DIFF inventory is now **32
classified rows: 0 fixable, 26 structural, 6 environmental**. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No experiment note: this step
changed no emitter or runtime code.

### M3 iteration 660: an included module's `initialize` is not shadowed by the nil seed (1 BUILDFAIL→PASS) (2026-11-04)

`class Box; include Sized; end` with `Sized#initialize(n)`, called as
`Box.new(3)` through a class VALUE (`[Box].map { |c| c.new(3).n }`, emitted as
Crystal's metaclass array), failed with `wrong number of arguments for
'Sp_Box.new' (given 1, expected 0)`: the class carried the emitter's synthesized
nil seed `def initialize; @n = nil; end` (added for a class with ivars but no
`initialize` of its own), which SHADOWED the mixin's constructor. A new
`cr_class_include_init` walks `included_mods`/`prepended_mods` transitively and
`synth_init` now requires no such module to define `initialize` — Crystal's
mixin already supplies it, and the ivar stays declared `T?`. The target is
byte-identical to CRuby; the manifest delta is exactly that program
(`test_dynamic_new_skips_modules` **BUILDFAIL→PASS**) and a 190-program
include/inheritance subset shows exactly that one transition with **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-04-included-module-initialize.md`.

### M3 iteration 659: a top-level qualified class declaration opens its declaring module (1 REFUSED→PASS) (2026-11-04)

`class Text::Comparable` at the top level (its `module Text` declared elsewhere)
was emitted as `class Text__Comparable` AFTER the module had closed, while every
use site spells the constant `Text::Text__Comparable` — the build error
`undefined constant Text::Text__Comparable` that iteration 658's per-argument
print fix exposed (the program used to be REFUSED by a later `p` argument). The
nested-in-a-body path already opens the declaring module for a qualified
`class D::Foo`; Pass 1's top-level declaration loop now does the same, wrapping
the class in `module <enclosing emitted name>` … `end` when the constant path is
qualified and the enclosing type is emitted (the box/`sp_box_send` overloads
stay at the top level). Manifest delta is exactly 3 programs, all emitted and
run: `test_namespaced_class_named_like_builtin_module` **REFUSED→PASS**, with
`test_class_named_like_builtin_module_path` and
`test_class_named_like_native_class` holding their PASSes — **0 regressions**;
the iteration-658 exposure is gone. Gate green (`JOBS=12`; ledger agree=107
refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-toplevel-qualified-class.md`.

### M3 iteration 658: per-argument print context and a program `hash` fed to Crystal's hasher (2 PASS) (2026-11-04)

`cr_emit_call`'s output-helper arm set `g->nil_ok` (and `class_render`) ONCE
before the argument loop, but every child emission clears the flag, so every
argument after the first lost Ruby's nil-tolerant read: `p h[:missing]` emitted
`h[:missing]?` while `p 0, h[:missing]` emitted `h[:missing]` and raised
KeyError. The flags are now set per ARGUMENT. Separately, a program's
0-parameter `def hash` was emitted as `def hash()` — which Crystal's Hash never
calls (it calls `hash(hasher)`, answered by the default Object implementation) —
so it never ran and its side effects (a counter) never happened; a program class
(`cr_rb_builtin_class_name` keeps a reopened builtin's own hasher) now also
emits `def hash(hasher); hasher.int(hash); end`, which buckets with the
program's own hash (Ruby's collisions included). The manifest delta is 24
programs, all emitted and run: `test_hash_key_user_hash_only` **DIFF→PASS**,
`test_cmethod_default_new_subclass` **REFUSED→PASS** (its `method 'class' is not
in the Crystal subset` refusal came from a non-first `p` argument), and one
recorded REFUSED→BUILDFAIL exposure
(`test_namespaced_class_named_like_builtin_module`), **0 PASS regressions**. Gate
green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-print-args-and-user-hash.md`.

### M3 iteration 657: blockless `select`/`reject` answers Ruby's Enumerator (1 BUILDFAIL→PASS) (2026-11-04)

Ruby's blockless `select`/`reject`/`find_all`/`filter` answers an Enumerator
over the receiver's own elements (until a block is given its `each` re-runs the
method, so `next` walks every element and `class` is Enumerator), while
Crystal's `Array#select`/`Range#select` refuse to be called without a block —
`x = (1..3).select` was a build error. Crystal's blockless `each` iterator IS
that enumerator, so `cr_emit_call_special` emits `<recv>.each` for a blockless,
argument-less `select`/`reject`/`find_all`/`filter` on a concrete
Array/object-array/Range with no user override, and
`cr_blockless_enum_sel` / `cr_local_binds_blockless_enum_sel` make the `.class`
arm answer `SpClassName.new("Enumerator")` for the immediate or single-write
local shape (as the blockless `Range#sort_by` sibling already did). The target
is byte-identical to CRuby; the manifest delta is exactly that program
(`test_issue_3062` **BUILDFAIL→PASS**) and a 345-program
select/reject/find_all/filter subset shows exactly that one transition with **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-04-blockless-select-enumerator.md`.

### M3 iteration 656: the first-class Enumerator value — its inspect label and a stored `with_index` (4 DIFF→PASS) (2026-11-04)

Ruby prints a blockless `[1, 2, 3].each` as `#<Enumerator: [1, 2, 3]:each>`,
while the emitter's spelling of the same chain is the SOURCE collection (a
`tap` for a block form, Crystal's iterator otherwise), so `p v` printed the
collection; and a STORED enumerator's `with_index { }` answered `nil`
(Crystal's `Iterator#with_index`) where Ruby answers the source receiver of its
`each`. Both need only the (literal source, `each`-family label) pair:
`cr_enum_value_src` walks block forms of `reverse_each`/`each_slice`/
`each_cons`/`each_entry` down to a blockless `each`/`each_index`/
`each_with_index` over a literal array or range, following the two desugar hops
transparently (`enum_self_result`, which names the enumerator an `each_entry`
rewrite answers, and the `enum_recv` marker of the `to_a` interposed by the
`reverse_each` fold). `cr_emit_enum_label` renders a `p`/`puts`/`print`
argument of that shape as `SpClassName.new("#<Enumerator: " + <src>.inspect +
":<label>>")` (the class-name shim already writes its name for both `inspect`
and `to_s`), emitting a non-local chain first so its blocks still run; and
`cr_emit_with_index` emits `(tmp = <src>; tmp.each_with_index(off) { … }; tmp)`
for a local bound to one, Ruby's answer instead of Nil. Gated to LITERAL
sources so nothing with side effects is re-evaluated. Manifest delta exactly 4
programs — `test_enumerator_block_returns_self`,
`test_enumerator_each_entry_receiver`, `test_enum_reverse_each_answer` and
`test_enum_with_index_value`, all **DIFF→PASS** — and a 291-program `*enum*`
run reports 27 PASS with the status diff exactly those four transitions and
**0 regressions**. Their inventory rows stay until the driver's full run
re-baselines. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-04-enumerator-value-label.md`.

### M3 iteration 651: a user-method CALL receiver asserts its maybe-nil result at the use site (2 BUILDFAIL→PASS) (2026-11-04)

`def maybe(b) = b ? [1] : nil` makes Crystal infer `T | Nil` for the call's
value even though the analyzer typed it `T`. Iteration 648 landed the assert for
a local bound to such a call; the direct call receiver (`maybe(1).m`,
`s.set(x).name`) still emitted the raw union and failed to compile. `cr_call_
may_nil(call)` is now checked in `cr_emit_recv` for a receiver whose analyzer
type is a user object, appending the same `.not_nil!` (Ruby raises
`NoMethodError` there; the assert raises before the doomed call). The first
attempt let `cr_local_write_may_nil()` accept a `CallNode`, which widened the
**concat** nil guard and reordered argument/receiver evaluation (three PASS
regressions), so the predicate was split out and the concat arm kept local-only.
Manifest delta 32 programs, two **BUILDFAIL→PASS**
(`test_setter_value_nil_into_typed_writer`, `test_nil_tested_recv_root`), **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-04-call-receiver-maybe-nil.md`.

### M3 iteration 650: an IO element of an array literal gets the IO method surface (1 BUILDFAIL→PASS) (2026-11-04)

`box = [$stdout, $stderr]; box[0].putc 51` and `pair = [r, w]; pair[0].read`
read an IO out of an array literal, but the analyzer's TyKind for the element is
not `TY_IO`, so the IO-only arms did not fire (and the broad `TY_POLY` gate
measured in 646 misroutes other poly receivers). `cr_recv_is_io_elem()` is a
precise predicate — an `x[i]` whose receiver resolves to an array literal whose
elements are known IO streams or statically `TY_IO` — added to the `putc`,
`read` (both arities) and `write` (one and many arguments) arms;
`sp_io_putc` is the gated helper (Integer codepoint or a String's first
character, answering the argument). The target is byte-identical to CRuby;
manifest delta 2 programs (the target **BUILDFAIL→PASS**, `test_io_pipe_sync_write`
holds its PASS), **0 regressions**. Gate green (`JOBS=12`; ledger agree=107
refuse=19 diverge=2). Recorded in `experiments/2026-11-04-io-element-gate.md`.

### M3 iteration 648: a maybe-nil user-method binding asserts at a receiver read (1 BUILDFAIL→PASS) (2026-11-04)

`cr_local_write_may_nil()` already recognised a local whose single write is a
bare call to a user method whose tail may answer nil (`def maybe(b) = b ? io :
nil`), but it was only consulted for an array `concat` argument. Crystal infers
such a local as `T | Nil` while the analyzer typed the call concretely, so a
receiver read (`s.puts`) had no method on Nil. The function now accepts a WRITE
node as well as a read, and the first-binding rule that marks
pop/shift/read/wait_readable/getter locals as `nilable_locals` also marks such a
call binding (guarded by "some read is not nil-safe"), so a receiver read
asserts (Ruby's NoMethodError on nil) and a nil-tolerant read keeps the union.
Manifest delta 81 programs (the pin changes `.not_nil!` emission), the targeted
run keeps its 56 PASSes and moves `test_poly_string_aref_regexp`
**BUILDFAIL→PASS**, **0 regressions**. `test_poly_io_handle_methods` still needs
its `putc`/`write`/`read` run-time dispatch. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-maybe-nil-return-binding.md`.

### M3 iteration 647: run `20261104-173625` adopted (1,555 PASS) (2026-11-04)

The driver's full run at the iteration-646 HEAD (`dbd0e51aa`) reports **PASS
1,555 / DIFF 37 / EXITDIFF 2 / BUILDFAIL 290 / REFUSED 7,275** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,553 baselined, 0
regressions). Its two transitions are exactly iterations 644–645, both
BUILDFAIL→PASS (`test_yield_receiver_builtin_reopened`,
`test_io_readpartial_negative_length`). The baseline is re-baselined IN PLACE
(two changed status rows, order and row count unchanged); the DIFF inventory
was already clean at **37 classified rows: 0 fixable, 31 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
No experiment note: this step changed no emitter or runtime code.

### M3 iteration 645: `IO#readpartial` with Ruby's order of checks (1 BUILDFAIL→PASS) (2026-11-04)

Crystal's `IO` has no `readpartial` at all. Ruby's `readpartial(n)` checks a
negative length FIRST (before reading or checking the stream — even a closed
handle says the same), answers "" for 0, and otherwise returns the available
bytes up to n (EOFError at EOF). `readpartial` on an IO/poly receiver now
routes through a gated `sp_readpartial` (IO overload: negative-length
ArgumentError, "" for 0, `io.read(buf)` and `IO::EOFError` at EOF; a non-IO
overload raises Ruby's NoMethodError). The target is byte-identical to CRuby;
manifest delta is exactly that program (HASH-only), **0 regressions**. Gate
green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-io-readpartial.md`.

### M3 iteration 644: reopened-builtin methods lifted to helpers (1 BUILDFAIL→PASS) (2026-11-04)

A literal-bodied method of a reopened `Integer`/`Float` must not be re-opened in
place: `Int#abs` overrides the method Crystal's own stdlib calls
(`self >> count.abs`, a build error), and Crystal's unary minus bypasses a
reopened no-arg `-` entirely (probed: `p(-5)` stays -5 with the def present).
`cr_literal_body()` recognises a single-literal body and
`cr_reopen_literal_method()` a literal-bodied zero-parameter method of a
reopened builtin; such a method named `abs`, `itself`, `-@` or `magnitude` is
lifted to a top-level helper (an overload per builtin class answering its
literal, plus Ruby's fallback: identity for `itself`, `abs` for
`abs`/`magnitude`, unary minus for `-@`), and its zero-argument calls route
there (the `-@` routing in the unary-operator arm, so the receiver is evaluated
once). The helpers are flushed at the end of the program. The target is
byte-identical to CRuby; manifest delta is exactly that program (HASH-only),
**0 regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-04-reopened-builtin-helpers.md`.

### M3 iteration 642: run `20261104-164942` adopted (1,553 PASS) (2026-11-04)

The driver's full run at the iteration-641 HEAD (`d609976f5`) reports **PASS
1,553 / DIFF 37 / EXITDIFF 2 / BUILDFAIL 292 / REFUSED 7,275** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,548 baselined, 0
regressions). Its five transitions are exactly iterations 638–641:
`test_zip_many_operands`, `test_issue_3223`,
`test_poly_recv_str_transform_class_method` and `test_hash_reader_as_key`
BUILDFAIL→PASS, plus
`test_poly_recv_string_shortcut_beside_class_method` REFUSED→PASS. The baseline
is re-baselined IN PLACE (five changed status rows, order and row count
unchanged); the DIFF inventory was already clean at **37 classified rows: 0
fixable, 31 structural, 6 environmental**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). No experiment note: this step changed no
emitter or runtime code.

### M3 iteration 641: a user `hash` reader and `eql?` keyed Hash (1 BUILDFAIL→PASS) (2026-11-04)

Crystal's Hash calls the key's 0-argument `hash` and requires an Integer, so a
class whose `hash` is an `attr_reader` over `@hash = nil` (`Int64?`) failed to
build for every key type; Ruby raises TypeError ("no implicit conversion of nil
into Integer"), which the test rescues. And Ruby's Hash compares keys with
`eql?` while Crystal's uses `==`, so a class defining `eql?` with Object's
identity `==` had structurally-equal keys looking distinct. A generated reader
named `hash` over a nilable ivar now answers through a guard raising Ruby's
TypeError (with a gated `class TypeError`), and a class that defines `eql?` and
no `==` gets a synthesized `def ==(other); eql?(other); end`. The target is
byte-identical to CRuby; manifest delta 2 programs (one PASS holds), target
**BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-hash-reader-eql-key.md`.

### M3 iteration 640: String transforms on a union receiver (2 PASS: 1 BUILDFAIL→PASS, 1 REFUSED→PASS) (2026-11-04)

`value = options.fetch(:protocol, "http")` reads a `Hash(Symbol,
Int64|String)`, so `value` emits as `Int64 | String`; `value.sub(…)` and its
siblings had no single Crystal method on the union. A poly/union receiver's
`sub`/`gsub`/`tr`/`squeeze`/`delete_prefix` (one or two plain-String arguments,
no block) now routes through a gated `sp_strx_any` (String arm uses Crystal's
spellings, `delete_prefix` is `lchop`; anything else raises Ruby's
NoMethodError). The first version misrouted a user class's `squeeze(value)` with
an SpStr argument (`test_share_strings_builtin_fallback_arguments` regressed)
and a Regexp `sub`, so the arm now requires plain `TY_STRING` arguments —
that PASS is restored and the Regexp program stays refused. Manifest delta 2
programs: the target **BUILDFAIL→PASS** and
`test_poly_recv_string_shortcut_beside_class_method` **REFUSED→PASS**, **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-04-union-string-transforms.md`.

### M3 iteration 639: `[].transpose` on a boxed empty literal (1 BUILDFAIL→PASS) (2026-11-04)

Crystal's `Array#transpose` derives its element type with
`Enumerable.element_type`, which calls `each` on an element; the emitter boxes
an empty literal (`[]`) as `Array(SpValue).new` in that call context, so
`[].transpose` ran the macro on an `SpValue` and failed to compile. A
`transpose` call whose receiver is a provably empty array literal now emits
`([] of Int64)` — Ruby's empty answer, with no element type for the library
macro to inspect. `test_issue_3223` is byte-identical to CRuby; manifest delta
is exactly that program (HASH-only), **0 regressions**. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-empty-transpose.md`.

### M3 iteration 638: `zip` on a union receiver, and Ruby's padding (1 BUILDFAIL→PASS) (2026-11-04)

Two seams in `zip_many_operands`: `[[0,1], "s"][0].zip(…)` has the type
`Array(Int64) | String` and no single Crystal `zip`, and Crystal's concrete
`Array#zip` raises IndexError when an operand is SHORTER than the receiver
while Ruby pads with nil. A poly/union `zip` (no block) now routes through
`sp_zip_any` (an Array arm uses Crystal's padded `zip?(*others).map(&.to_a)`,
anything else raises Ruby's NoMethodError); and in the typed Array arm a
statically shorter literal operand (fresh literal or a local bound to one, via
`cr_lit_array_len`) selects the `zip?` padding form (a longer operand is
truncated by both languages, so it does not need it). The target is
byte-identical to CRuby; manifest delta 3 programs (one PASS holds, one
BUILDFAIL stays), target **BUILDFAIL→PASS**, **0 regressions**. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-union-zip-and-padding.md`.

### M3 iteration 637: run `20261104-155711` adopted (1,548 PASS) (2026-11-04)

The driver's full run at the iteration-635 HEAD (`ccca0037a`) reports **PASS
1,548 / DIFF 37 / EXITDIFF 2 / BUILDFAIL 296 / REFUSED 7,276** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,546 baselined, 0
regressions). Its two transitions are exactly iterations 634–635, both
BUILDFAIL→PASS (`test_boxed_time_round_ctime`,
`test_poly_times_block_param_typed`). The baseline is re-baselined IN PLACE
(two changed status rows, order and row count unchanged); the DIFF inventory
was already clean at **37 classified rows: 0 fixable, 31 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
No experiment note: this step changed no emitter or runtime code.

### M3 iteration 635: `times` and `*` on a poly/union receiver (1 BUILDFAIL→PASS) (2026-11-04)

`n = [3, "s", nil][i]` has the emitted type `Int64 | String | Nil`;
`n.times { |i| … }` has no Crystal spelling (only `Int#times`) and `j * 10` has
no `*` either. A poly/union `times` with a block now routes through
`sp_times_any` (`n.times { |i| yield i.to_i64 }` for an Int, else Ruby's
NoMethodError), and `*` through `sp_mul_any` (Int/Float products, String/SpStr
repeat, Array repeat, else NoMethodError). The Array arm was added after the
targeted run caught `test_yield_receiver_builtin_star_plusat_prepend_slice_bang`
regressing (`yield * 2` on an Array); with it that PASS is restored. The target
is byte-identical to CRuby; manifest delta 43 programs (the `*` arm is broad),
the targeted run keeps its 27 PASSes and 15 other BUILDFAILs, target
**BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-poly-receiver-times-and-mul.md`.

### M3 iteration 634: Time reads on a maybe-Time union receiver (1 BUILDFAIL→PASS) (2026-11-04)

`b = [t, 1][0]` has the emitted type `Int64 | Time`; the Time field arm requires
a statically Time receiver, so `b.round`/`b.ctime` were emitted raw and failed
on the union. `cr_expr_may_time()` now recognises a Time node, an index read of
an array literal carrying a Time element, a single-write local bound to either,
and the RESULT of round/floor/ceil on one (`cr_expr_is_time_result`, which keeps
the `to_i` poly arm from rerouting a plain union local). A may-Time arm routes
round/floor/ceil to `sp_time_round_any` (an `is_a?(Time)` branch into the
existing `sp_time_round`, else Ruby's NoMethodError) and ctime/asctime to
`sp_time_ctime_any`; the Time field arm accepts a Time-result receiver so
`.nsec`/`.to_i` on it use the existing translations. The target is
byte-identical to CRuby; manifest delta 3 programs (2 PASSes hold), target
**BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-maybe-time-union-reads.md`.

### M3 iteration 632: run `20261104-144734` adopted (1,546 PASS) (2026-11-04)

The driver's full run at the iteration-631 HEAD (`eab4dfe34`) reports **PASS
1,546 / DIFF 37 / EXITDIFF 2 / BUILDFAIL 298 / REFUSED 7,276** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,543 baselined, 0
regressions). Its three transitions are exactly iterations 629–631, all
BUILDFAIL→PASS (`test_yield_receiver_builtin_more_array_hash_shared`,
`test_frozen_nul_literal_cache`, `test_boxed_float_array_empty_sum`). The
baseline is re-baselined IN PLACE (three changed status rows, order and row
count unchanged); the DIFF inventory was already clean, so no row is removed
and it stays at **37 classified rows: 0 fixable, 31 structural, 6
environmental**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
No experiment note: this step changed no emitter or runtime code.

### M3 iteration 631: `sum` on a poly/union receiver starts at Integer 0 (1 BUILDFAIL→PASS) (2026-11-04)

CRuby's `Enumerable#sum` starts its accumulator at Integer 0 and only a Float
element promotes it, so an EMPTY Float array answers `0` (Integer) while
Crystal's `Array#sum` answers `0.0`; a union receiver (`box[0]` with Arrays and
a scalar) has no single Crystal `sum` to call at all, so
`test_boxed_float_array_empty_sum` did not build. A poly/union receiver's
`sum` (zero or one argument) now routes through a gated `sp_sum_any` (no seed:
`x.empty? ? 0 : x.sum`; with a seed: `x.sum(seed)`; a non-Array arm raises
Ruby's NoMethodError). The target is byte-identical to CRuby; manifest delta 13
programs, the targeted run keeps its 12 PASSes and moves the target
**BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-poly-receiver-sum-integer-zero.md`.

### M3 iteration 630: SpStr prefix/suffix predicates and `delete` (1 BUILDFAIL→PASS) (2026-11-04)

The backend's mutable Ruby String is `SpStr`, whose curated read surface lacks
`start_with?`/`end_with?` and `delete`. The frozen-NUL program stores the
result of `a + "pad\0"` into an array typed `Array(SpStr)`, so
`s.start_with?(...)` and `res[0].delete("\0")` failed to build. A gated
`class SpStr` reopen (emitted when a `start_with?`/`end_with?` call is emitted)
supplies `starts_with?`/`start_with?`/`ends_with?`/`end_with?` (Ruby accepts
several candidates; Crystal's predicate takes one, so `any?` over them on
`@io.to_s`) and `delete(*others)` (chained deletes, answering a fresh String as
Ruby does). The target is byte-identical to CRuby; manifest delta 17 programs
(every `start_with?`/`end_with?` user gets the small reopen), the targeted run
keeps its 11 PASSes and 5 other BUILDFAILs and moves the target
**BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-spstr-prefix-delete.md`.

### M3 iteration 629: poly-receiver `first`/`shift`/`flatten`/`slice`/`assoc`/`rassoc` (1 BUILDFAIL→PASS) (2026-11-04)

A method whose `yield` has a Hash site beside Array sites is emitted once and
monomorphized per call site; the worksheet's calls were emitted RAW on the poly
`yield`, so the Hash instantiation hit `Hash#flatten` (no such method) and the
Array instantiations hit `Array#slice(i)`/`assoc`/`rassoc` (none in Crystal).
A poly/unknown receiver's `first`/`shift`/`flatten`/`slice`/`assoc`/`rassoc`
now routes through gated `sp_*_any` helpers that dispatch on the concrete kind
and answer Ruby's shape (a Hash's `first`/`shift` as a `[k, v]` pair Array,
`Hash#flatten` as the flat pair list, `Array#slice(i)` as the index read,
`assoc`/`rassoc` as the pair search). A concrete receiver and a program's own
method keep their paths. The target is byte-identical to CRuby; manifest delta
6 programs, the targeted run keeps its 2 PASSes and 3 other BUILDFAILs and
moves the target **BUILDFAIL→PASS**, **0 regressions**. Gate green (`JOBS=12`;
ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-poly-receiver-pair-array-helpers.md`.

### M3 iteration 628: run `20261104-135404` adopted (1,543 PASS) (2026-11-04)

The driver's full run at the iteration-627 HEAD (`77cff98d7`) reports **PASS
1,543 / DIFF 37 / EXITDIFF 2 / BUILDFAIL 301 / REFUSED 7,276** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,538 baselined, 0
regressions). Its five transitions are exactly iterations 624–627: the DIFF
`test_issue_2983` and the four BUILDFAIL→PASS
(`test_yield_receiver_builtin_dig`,
`test_yield_receiver_builtin_hash_pair_enumerable`,
`test_str_str_hash_nullable_bracket_assign`,
`test_symbol_reopen_string_names`). The baseline is re-baselined IN PLACE
(five changed status rows, order and row count unchanged) and the stale
`test_issue_2983` inventory row is removed, leaving **37 classified rows: 0
fixable, 31 structural, 6 environmental** with a clean inventory check. Gate
green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No experiment note:
this step changed no emitter or runtime code.

### M3 iteration 627: a reopened builtin struct is emitted as `struct` (1 BUILDFAIL→PASS) (2026-11-04)

Crystal's `Symbol` and `Float64` are structs, so a Ruby reopen
(`class Symbol …`, `class Float …`) emitted as `class <name>` failed with
"Symbol is not a class, it's a struct". The builtin-reopen header already
special-cased `Integer` → `struct Int`; it now also spells `Float` →
`struct Float64` and `Symbol` → `struct Symbol`.
`test_symbol_reopen_string_names` is byte-identical to CRuby (its reopen's own
`index`/`<`/`count`/`[]` answer and the untouched Symbol methods keep their
String-rewrite answers); manifest delta 2 programs, the targeted run gives the
target **BUILDFAIL→PASS** and leaves `test_yield_receiver_builtin_reopened`
BUILDFAIL one step later (its `Int#abs` reopen breaks Crystal's internal
`abs` call — the reopened-builtin dispatch model), **0 regressions**. Gate
green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-reopened-builtin-struct.md`.

### M3 iteration 626: a local bound from a nilable getter asserts at a receiver read (1 BUILDFAIL→PASS) (2026-11-04)

`m = hh.h` binds a local to a getter over a nilable ivar, so the emitted type
is `Hash(String, String) | Nil`. The next `m["a"]` is a nil-tolerant use (an
argument of `puts`), so the index arm emitted `m["a"]?` — but `Nil` has no
`[]?` and the build failed. The local was not registered as nilable, so no
`.not_nil!` was emitted at the receiver position. The first-binding rule that
already marks pop/shift/read/wait_readable locals as `nilable_locals` now also
marks a local whose value `cr_recv_nilable_getter`/`cr_recv_nilable_reader`
recognises (a getter over a nilable ivar), guarded by "some read is not
nil-safe"; `cr_emit_recv` then spells `(m).not_nil!["a"]?`.
`test_str_str_hash_nullable_bracket_assign` is byte-identical to CRuby;
manifest delta is exactly that program (HASH-only), **0 regressions**. Gate
green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-getter-local-receiver-assert.md`.

### M3 iteration 625: `Hash#uniq` on a poly receiver answers its pairs (1 BUILDFAIL→PASS) (2026-11-04)

A method whose `yield` has a Hash site beside an Array site is emitted once and
monomorphized per call site; the `uniq` arm routes a poly receiver through
`sp_uniq_eql`, which only accepted an Array, so the Hash instantiation failed
to build. Ruby's `Hash#uniq` enumerates `[key, value]` pairs, so a gated Hash
overload now materializes them (`a.to_a.map { |pair| [pair[0], pair[1]] }`)
and delegates to the Array helper (keeping the eql? dedupe rule and the pair
Arrays' Ruby shape). `test_yield_receiver_builtin_hash_pair_enumerable` is
byte-identical to CRuby; manifest delta 6 programs, the targeted run keeps its
3 PASSes and the other BUILDFAIL, target **BUILDFAIL→PASS**, **0 regressions**.
Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-hash-uniq-pairs.md`.

### M3 iteration 624: `Array#dig` has Ruby's answers (3 PASS: 1 DIFF→PASS, 2 BUILDFAIL→PASS) (2026-11-04)

Ruby's `Array#dig` answers nil when a step is missing or the value being dug
into is nil, and raises TypeError when an intermediate value has no `#dig`
(`2.dig(3)`); a non-Integer Array index raises the conversion TypeError.
Crystal's `Array#dig` raises IndexError for the nil/missing cases, so
`test_issue_2983`'s `rescue => e; e.class` printed `IndexError` and the nil-step
lines aborted. An Array/poly receiver's `dig` now routes through a gated
`sp_dig` (one step: nil → nil, Array needs an Int, Hash → `[]?`, else TypeError
"X does not have #dig method"; the variadic form returns nil on a nil step and
recurses). A Hash receiver keeps its own path and a program's own `dig` wins.
Manifest delta 3 programs; the targeted run gives the target **DIFF→PASS** and
`test_yield_receiver_builtin_dig`,
`test_yield_receiver_builtin_hash_pair_enumerable` **BUILDFAIL→PASS**, **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-04-array-dig-ruby-answers.md`.

### M3 iteration 623: run `20261104-124609` adopted (1,538 PASS) (2026-11-04)

The driver's full run at the iteration-622 HEAD (`c1108ea0b`) reports **PASS
1,538 / DIFF 38 / EXITDIFF 2 / BUILDFAIL 305 / REFUSED 7,276** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,534 baselined, 0
regressions). Its four transitions are exactly iterations 619–622, all
DIFF→PASS (`test_safe_nav_blockless_enumerator`,
`test_parentheses_hash_fallback`, `test_str_index_cmp_multibyte`,
`test_root_constant_shadowed_by_module`). The baseline is re-baselined IN PLACE
(four changed status rows, order and row count unchanged) and the four stale
inventory rows are removed, leaving **38 classified rows: 0 fixable, 31
structural, 7 environmental** with a clean inventory check. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No experiment note: this
step changed no emitter or runtime code.

### M3 iteration 622: a method-tail class value renders Ruby's name (1 DIFF→PASS) (2026-11-04)

`test_root_constant_shadowed_by_module`'s whole diff was two rendered class
values: `::Hash.new.class` in a method tail printed `Hash(SpValue, SpValue)`
where Ruby prints `Hash`, and `def j = ::Integer` returned the type `Int`
where Ruby's caller prints `Integer`. The emitter already spells a class
constant as `SpClassName.new("Name")` inside array elements/hash values and
uses the name shim for `.class` in `p`/`puts`/`name`/`to_s`; the missing link
is the method TAIL (a returned value is the caller's value). The
`ConstantReadNode` `store_elem` rule now also accepts a `DefNode` body tail,
and a `.class` that is a method tail renders too — gated to CONTAINER
receivers, because a user object's `.class` tail is a usable class value
(callers may call `.new`; an ungated version exposed two REFUSED programs as
BUILDFAIL). The target is byte-identical to CRuby; manifest delta is exactly
that program (HASH-only), **0 regressions**. Gate green (`JOBS=12`; ledger
agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-method-tail-class-value.md`.

### M3 iteration 621: equality never asserts a nil operand (1 DIFF→PASS) (2026-11-04)

Ruby never raises on `nil == x` (false) or `nil != x` (true). The equality arm
already avoided `.not_nil!` on a LOCAL/ivar operand, but a nested maybe-missing
read (`s[i]`) is emitted by the `[]` arm, which picks `[]?` vs `[]` from
`g->nil_ok`; the equality arm never set it, so `"abc"[5] == "b"` emitted
`sp_str_at_exact(...).not_nil!` and raised NilAssertionError where CRuby prints
false. The `cmp_nil` branches now emit their operands with `nil_ok = 1` (for
`==`, `!=`, `===` and the `<=> nil` test); ordering comparisons keep the
asserting operand. `test_str_index_cmp_multibyte` is byte-identical to CRuby;
manifest delta 10 programs, the targeted 10-program run keeps its 8 PASSes and
moves the target **DIFF→PASS**, **0 regressions**. Gate green (`JOBS=12`;
ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-equality-nil-operand.md`.

### M3 iteration 620: a POLY global is tested for Ruby truthiness in `||` (1 DIFF→PASS) (2026-11-04)

`$c = nil; h = $c || (puts :fb; {})` must evaluate the fallback because Ruby's
nil is falsy, but a POLY global's `SpGlob` slot is a boxed `SpValue` and a
boxed nil is a TRUTHY object in Crystal, so the emitted `SpGlob.c || …`
answered the boxed nil and the next `h[:k] = 1` reached `[]=` on an SpValue
(`undefined method '[]='`). `cr_or_needs_truthy` only asked
`cr_node_is_spvalue`, which covers boxed locals/ivars but not a POLY global; it
now also answers true for `cr_recv_boxed_global`, so the `||` emits the
runtime's `sp_or(SpGlob.c) do … end`. `test_parentheses_hash_fallback` is
byte-identical to CRuby; manifest delta is exactly that program (HASH-only),
**0 regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Recorded in
`experiments/2026-11-04-poly-global-or-truthiness.md`.

### M3 iteration 619: a safe-navigated blockless filter is an Enumerator over its receiver (1 DIFF→PASS) (2026-11-04)

Ruby's blockless `select`/`reject`/`find_all`/`filter_map` answers an
Enumerator over the receiver's OWN elements, while Crystal's `Hash#select()`
with no block answers an EMPTY Hash (probed) and its Array form wants a block.
The safe-navigation arm emitted `v.try { |t| t.select() }`, so the hash branch
printed `Hash` / `0`. Two pieces: `x.class` on a nilable receiver now emits its
receiver with `nil_ok = 1` (Ruby's `nil.class` is NilClass), and a blockless
filter in the safe-nav arm routes through a gated `sp_enum_self` that wraps the
receiver's own elements in the runtime's `Enumerator` class (`Array(T)` as-is;
`Hash(K,V)` as `[k, v]` pair Arrays). The target is byte-identical to CRuby;
manifest delta 7 programs, the targeted 7-program run keeps the three PASSes
and three BUILDFAILs and moves the target **DIFF→PASS**, **0 regressions**.
Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-safe-nav-blockless-filter-enumerator.md`.

### M3 iteration 618: run `20261104-114614` adopted (1,534 PASS) (2026-11-04)

The driver's full run at the iteration-617 HEAD (`df784f97c`) reports **PASS
1,534 / DIFF 42 / EXITDIFF 2 / BUILDFAIL 305 / REFUSED 7,276** over 9,159
programs, and `crystal_corpus_gate.sh` reports PASS (1,528 baselined, 0
regressions). Its six transitions are exactly iterations 614–617: four
DIFF→PASS (`test_string_index_multibyte_offsets`,
`test_times_chain_boxed_receiver`, `test_cmethod_yield_method_object_block`,
`test_safe_nav_arg_iterators`) and the two incidental BUILDFAIL→PASS from 615
(`test_each_cons_with_index_map_no_double_gets`,
`test_struct_member_size_reader`). The baseline is re-baselined IN PLACE (six
changed status rows, order and row count unchanged) and the four stale
inventory rows are removed, leaving **42 classified rows: 0 fixable, 34
structural, 8 environmental** with a clean inventory check. Gate green
(`JOBS=12`; ledger agree=107 refuse=19 diverge=2). No experiment note: this
step changed no emitter or runtime code.

### M3 iteration 617: a safe-navigated self-returning iterator answers its receiver (1 DIFF→PASS) (2026-11-04)

Ruby's self-returning iterators answer their RECEIVER when given a block, but
the safe-navigation arm emitted `recv.try { |t| t.each_slice(2) { } }`, and
Crystal's Array/Hash `each_slice`/`each_cons` with a block answer Nil. The arm
now wraps the call in `tap` (`recv.try { |t| t.tap { |r| r.each_slice(2){ } } }`),
skipped when the block subtree can `break` (Ruby's answer is then the break
value). The break test is the depth-limited `cr_node_has_kind`: the unbounded
`cr_subtree_has_kind` segfaulted on this safe-nav subtree (a cycle in the node
refs), and the cap handles it. `test_safe_nav_arg_iterators` is byte-identical
to CRuby; manifest delta is exactly that program (HASH-only), **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-04-safe-nav-self-return-receiver.md`.

### M3 iteration 616: `&method(:name)` is a real block (1 DIFF→PASS) (2026-11-04)

A call taking `&method(:name)` handed the emitter a BlockArgumentNode, which
`cr_emit_block` read as a block with no parameters/body and emitted as an EMPTY
block: `K.go`'s `run("one", &method(:show))` became `run("one") do\nend`, so the
method was never invoked. Crystal has no Method type, but at a block-taking call
the conversion is direct. `cr_method_block_arg_target()` recognises
`&method(:name)` / `&self.method(:name)` with a Symbol argument, and
`cr_emit_block` emits a real block whose arity is the callee's `yield` arity (a
user method's scope, or `ty_block_yield`'s single-value form for a builtin) and
whose body calls `name`. A bare call inside a class method prefers the
class-method twin of the name for that arity (measured: the scope table returned
`K#run` beside `K.run`, arity 0). Manifest delta is exactly the target (1
program, HASH-only); it is byte-identical to CRuby, **0 regressions**. Gate
green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Recorded in
`experiments/2026-11-04-method-object-block-argument.md`.

### M3 iteration 615: a blockless Integer-iterator `map` is materialized (3 PASS: 1 DIFF→PASS, 2 BUILDFAIL→PASS) (2026-11-04)

Ruby's `Enumerator#map`/`#collect` is EAGER, while Crystal's `Iterator#map`
is lazy and answers a `MapIterator` that `p` renders as the iterator object.
A blockless Integer-iterator chain (`n.times`, `a.upto(b)`, `b.downto(a)`, and
the same through `.each`/`.with_index`) is exactly such a lazy source, so
`test_times_chain_boxed_receiver` printed `Iterator::MapIterator(...)` where
CRuby prints `[10, 8, 6, 4]` / `[0, 2, 4]`. `cr_chain_over_int_iter()`
recognises the chain (a concrete Integer receiver under the pairing links) and
the `map`/`collect` arm appends `.to_a`, beside the existing blockless
`with_index` materialization. Manifest delta is 4 programs, all HASH-only (no
status flips); the targeted 4-program run gives the target **DIFF→PASS**,
`test_each_cons_with_index_map_no_double_gets` and
`test_struct_member_size_reader` **BUILDFAIL→PASS**, and
`test_int_step_blockless_enumerator` stays BUILDFAIL (a `step` seam), **0
regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
Recorded in `experiments/2026-11-04-blockless-int-iterator-map-eager.md`.

### M3 iteration 614: `String#[Integer]` answers nil at `index == length` (1 DIFF→PASS) (2026-11-04)

Ruby's one-character String read `s[i]` answers nil exactly at `i == length`
(and past it). The emitter spelled it as Crystal's two-argument slice
`s[i, 1]?`, which answers the EMPTY STRING at that one boundary; every other
position, slice, negative index, NUL and multibyte character already agreed
(the target's whole diff was nine occurrences of `""` where CRuby writes
`nil`). A gated `sp_str_at_exact(s, i)` keeps the String answer
(`s[i, 1]`) and returns nil first when `i == s.size`; the emitter routes a
single-index String read through it and appends the helper only then, so the
manifest delta is 18 programs, all HASH-only (no status flips). The targeted
18-program subset gives 15 PASS / 1 DIFF / 2 BUILDFAIL against 14 / 2 / 2:
`test_string_index_multibyte_offsets` **DIFF→PASS**,
`test_str_index_cmp_multibyte` stays DIFF (a different comparison seam),
**0 regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19
diverge=2). Recorded in
`experiments/2026-11-04-string-index-one-past-end.md`.

### M3 iteration 613: run `20261104-005506` adopted (1,528 PASS) (2026-11-04)

The delta run at the iteration-612 HEAD (`1cfc28acb`) reran the 15-program
manifest delta and confirms **PASS 1,528 / DIFF 46 / EXITDIFF 2 / BUILDFAIL 307 /
REFUSED 7,276** over 9,159 programs. Its three transitions are exactly the owed
rows: `test_regexp_pike_capture_and_bol` (609), `test_regexp_split_compat` (610)
and `test_hash_nil_key_local_copy` (612), all DIFF→PASS.
`crystal_corpus_gate.sh` reports PASS (1,525 baselined, 0 regressions); the
baseline is re-baselined IN PLACE (three changed status rows, order and row
count unchanged) and the three stale inventory rows are removed, leaving **46
classified rows: 0 fixable, 38 structural, 8 environmental** with a clean
inventory check. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
No experiment note: this step changed no emitter or runtime code.

### M3 iteration 612: the `__enum_` call carries the receiver as argument 0, which is the element-iterator link (1 DIFF→PASS) (2026-11-03)

600–611 walked the node table (literal → its `[]` caller → a `recv` local → the
block-bearing `each`) and ended at the enumerator TEMPLATE. The link is the
REWRITTEN call instead: `[DBG enum 2133 name=__enum_each_with_index__0 a0=2134
k=6]` shows `desugar_builtin_enum_calls` moving the receiver to ARGUMENT 0 (an
`ArrayNode`) with the block ON the call. `cr_mark_iterator_element_reads()` (a
post-pass over the nil-use tally) now finds those calls: when argument 0 (directly
or through the `[]` element read) is an array literal and the block's first
parameter is all-nil-safe (599's widened-hash-key rule), each element READ is
marked nil-safe, so `b` in `[3, b]` may be nil and the literal becomes
`Array(Int64?)`. No analyzer change was needed. `test_hash_nil_key_local_copy` is
byte-identical to CRuby; the manifest delta is exactly that program, 0
regressions. The next adoption should read **1,528 PASS / DIFF 46**. Recorded in
`experiments/2026-11-03-enum-call-carries-receiver.md`.

### M3 iteration 611: the `recv` block call belongs to the `builtins/enumerator.rb` TEMPLATE (measured; no source change) (2026-11-03)

The last two iterations walked the node table (literal → its `[]` caller → a
`recv` local → the block-bearing `each`) looking for the block that binds an
array-literal element. The probe found where `recv` comes from:
`builtins/enumerator.rb` has `def __enumw_map(recv); recv.each { |x| acc <<
yield(x) }`, and those helpers are spliced into every program that uses them. The
block-bearing `each` is therefore the TEMPLATE's body, not the user's call (whose
node names no block — 600's `blk=-1`), so every node-table route was walking the
wrong call. The element-iterator binding exists only in the ANALYZER, which
rewrote the call: it must be recorded there (`desugar_builtin_enum_calls` /
`desugar_enum_walk_calls`) and exposed as a node flag; no emitter walk can
substitute. That one flag plus a per-call-site `Array(SpValue)`/`Array(T?)`
conversion is the single piece behind `value_leaves_logic`,
`nested_while_shared_header` and `hash_nil_key_local_copy`. No source change;
counts unchanged. Recorded in
`experiments/2026-11-03-recv-is-enumerator-template.md`.

### M3 iteration 610: `String#split` on a REGEXP separator gets CRuby's field rules (1 DIFF→PASS) (2026-11-03)

Seven of `test_regexp_split_compat`'s sixteen lines differed with a regex
separator: Crystal's `split(re, 0)` and `split(re, -1)` do not split at all, while
`split(re)` splits and KEEPS the trailing empty, and Ruby's default (0) strips
trailing empty fields, a negative limit keeps them, an empty subject answers
`[]`, and `//` splits into characters (plus a trailing empty under a negative
limit). A gated `sp_regex_split(s, re, limit = nil)` mirrors CRuby: a positive
limit keeps Crystal's own call (which agrees), a negative one uses the no-limit
split plus `""` for a zero-width pattern, and the default takes the no-limit split
and pops trailing empty fields; the emitter routes `String#split` with a REGEX
separator and an Integer-or-absent limit through it. The program is
byte-identical to CRuby; the manifest delta is 6 programs, all re-run (5 keep
their verdicts, the target **DIFF→PASS**), 0 regressions. The next adoption should
read **1,527 PASS / DIFF 47**. Recorded in
`experiments/2026-11-03-regex-split-fields.md`.

### M3 iteration 609: an anchored regex literal takes PCRE2's `m` (1 DIFF→PASS) (2026-11-03)

Ruby's `^`/`$` are ALWAYS line anchors (`\A`/`\z` are the absolute ones) while
PCRE2's are the string ends unless MULTILINE is on, so `"a\nb\n".scan(/^/)`
found 1 where CRuby finds 2 and `"a\nb".scan(/^./)` found `["a"]` where CRuby
finds `["a", "b"]`. `cr_regex_has_line_anchor()` scans a literal pattern
(skipping `\` escapes and character classes) for `^`/`$`, and the literal
emission appends `m` when it finds one (Ruby's /m bit was already mapped); a
literal without anchors keeps its exact spelling, so only programs whose regex
literals use anchors change. Probed: Crystal's `/^/m` agrees with Ruby on
`"a\nb\n"` (2, no spurious match at the very end) and `\A` is unaffected;
Ruby's /m is DOTALL and Crystal has no `s` flag ("unknown regex option: s"), so
that mapping is unchanged. `test_regexp_pike_capture_and_bol` is byte-identical
to CRuby; the manifest delta is 8 programs, all re-run — 7 keep their PASS, the
target **DIFF→PASS**, 0 regressions. The next adoption should read **1,526 PASS /
DIFF 48**. Recorded in `experiments/2026-11-03-ruby-line-anchor-m.md`.

### M3 iteration 608: run `20261104-001804` adopted (1,525 PASS) (2026-11-04)

The driver's full run at the iteration-606 HEAD (`dad83ccbd`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,525 /
DIFF 49 / EXITDIFF 2 / BUILDFAIL 307 / BUILDTIMEOUT 0 / REFUSED 7,276** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
1,524 baseline. Its single transition is exactly the owed row:
`test_or_default_never_nil` (iteration 606), DIFF→PASS. The baseline is
re-baselined IN PLACE (one changed status row, order and row count unchanged) and
the stale inventory row is removed, leaving **49 classified rows: 0 fixable, 40
structural, 9 environmental** with a clean inventory check. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No experiment note (no source
change).

### M3 iteration 607: the local gap model meets the parameter wall; a nil-test read rule is corpus-dead (measured; no source change) (2026-11-03)

`test_nested_while_shared_header`'s growth store `a[a.size + j] = a[i] + j` lives
in `def grow(a, n)`, so `a` is a PARAMETER: `Array(T?)` there needs every call
site widened, the same caller-widening wall `value_leaves_logic` hits, which the
local gap scan cannot decide alone. The local gap shape that DOES exist
(`test_user_eq_on_nil_slot`: `a[2] = Tag.new(4)` then `a[1] == nil`) is driven by
nil TESTS; a `cr_gap_read_ok` arm tolerating `a[i] == nil` / `!= nil` / `.nil?` /
`.equal?(nil)` / `.eql?(nil)` (at the read and one level up through its `[]` call)
compiles and regenerates ZERO changed programs — those reads never occur inside a
gap-pinned local — so it is churn and was reverted. Both canaries stayed green.
Conclusion: the three block-parameter rungs (`value_leaves_logic`,
`nested_while_shared_header`, `hash_nil_key_local_copy`) are ONE analyzer piece
(element-iterator binding flag + per-call-site `Array(SpValue)`/`Array(T?)`
conversion), not emitter patches. Recorded in
`experiments/2026-11-03-gap-local-param-wall.md`.

### M3 iteration 606: the gap-ivar path learns `[x] * n` and an element-read arm, and the `||` right operand is nil-safe (1 DIFF→PASS) (2026-11-03)

Two pieces, both proved by 605's hand-patch. (A) A post-pass
(`cr_mark_or_right_reads`) marks the RIGHT operand of a `||` nil-safe when the
whole expression is the value of a local whose reads are all nil-safe
(`d = [3][ARGV.size]? || a` with `p d`), giving `a : Int64?`. (B) The nil-gap ivar
model now reaches `@ram = [0] * 4`: `cr_scan_gap_ivars` accepts a one-element
literal repeated by a literal count (the count is the length; the member list is
tracked separately so the SpStr test does not walk past it),
`cr_emit_gap_literal` emits `Array(T?).new(n) { x }`, and `cr_gap_read_ok` gained
an arm for an ELEMENT read of an ivar whose `[]` call is consumed nil-tolerantly
one level up. That arm is gated to IVAR reads: applied to locals too it turned the
baselined PASS `test_user_eq_on_nil_slot` into a named refusal (measured).
`test_or_default_never_nil` is byte-identical to CRuby; `test_user_eq_on_nil_slot`
is PASS again; the manifest delta is exactly the target. The next adoption should
read **1,525 PASS / DIFF 49**. Recorded in
`experiments/2026-11-03-gap-ivar-repeated-literal.md`.

### M3 iteration 605: `or_default_never_nil` needs exactly two pieces, and the gap-ivar machinery does not reach them (measured; no source change) (2026-11-04)

Hand-patching the EMITTED Crystal for `test/or_default_never_nil` with exactly two
changes makes it byte-identical to CRuby: the first read nilable
(`a : Int64? = [1_i64, 2_i64][ARGV.size() + 3_i64]?`, the local being used only
nil-tolerantly) and the ivar store padded (`@ram : Array(Int64?)`, the `[0] * 4`
initializer as `Array(Int64?).new(4, 0_i64)`, and `@ram[i % 8] = v` through an
`sp_aset_pad` that grows with nil). Nothing else is missing. The emitter's
nil-gap ivar model (`cr_scan_gap_ivars` → `Array(T?)`, `cr_emit_gap_literal`,
`sp_arr_gap_store`) does not fire for two measured reasons: the initialize value
`[0] * 4` is a CALL, not an `NK_ArrayNode` (accepting the `[x] * n` shape there
compiled but pinned nothing), and `cr_gap_read_ok` has no arm for an ELEMENT read
of the ivar (`@ram[i]`, whose parent is the `[]` call) even when that call is
consumed nil-tolerantly one level up. Reverted; counts unchanged. Recorded in
`experiments/2026-11-03-or-default-needs-gap-write.md`.

### M3 iteration 604: the rest of the `Index out of bounds` cluster is the nil-extension WRITE (measured; no source change) (2026-11-03)

Re-running the remaining members and reading their sources puts them all on one
missing model: `test_or_default_never_nil` fails on `@ram[i % 8] = v` (a WRITE
past the end of a four-element array; Ruby pads with nil),
`test_nested_while_shared_header` on `a[a.size + j] = a[i] + j` (a growth write
in a loop), `test_hoisted_arg_keeps_nil` on the callee's `a + b` having to raise
`NoMethodError` for a nil operand (a dynamic `+`), and
`test_hash_nil_key_local_copy` on the analyzer element-iterator flag (602). So
the remainder is the NIL-EXTENSION representation — an array a store can grow
needs `T?` elements and a grow-and-pad store — not another tally gap; 592
measured that making the READ nilable alone regresses six programs. The cheapest
next experiment is `@ram : Array(Int64?)` for an ivar whose only write is a
literal and whose stores can exceed its length, with an `sp_aset_pad` store. No
source change; counts unchanged. Recorded in
`experiments/2026-11-03-nil-cluster-remaining-is-writes.md`.

### M3 iteration 603: run `20261103-234328` adopted (1,524 PASS) (2026-11-03)

The driver's full run at the iteration-599 HEAD (`aa640782e`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,524 /
DIFF 50 / EXITDIFF 2 / BUILDFAIL 307 / BUILDTIMEOUT 0 / REFUSED 7,276** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
1,523 baseline. Its single transition is exactly the owed row:
`test_hash_nil_key_program_last_print` (iteration 599), DIFF→PASS. The baseline is
re-baselined IN PLACE (one changed status row, order and row count unchanged) and
the stale inventory row is removed, leaving **50 classified rows: 0 fixable, 41
structural, 9 environmental** with a clean inventory check. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No experiment note (no source
change).

### M3 iteration 602: the lowered iterator's source is a synthetic local `recv`, and its write does not resolve (measured; no source change) (2026-11-03)

One more hop from 601: `[DBG chain call=8 name=each r=9(LocalVariableReadNode)]` —
the block-bearing `each` takes a LOCAL READ named `recv` (the desugarer's
synthetic receiver slot), not the literal and not the `[]` call. A post-pass
followed the documented path from there (`cr_local_single_write_value` → the
write's value → its receiver → the array literal, directly or through the `[]`
element read), requiring the block's first parameter to be all-nil-safe (599's
widened-hash-key rule). It compiled and did not fire: `b` stayed `Int64` and
`[3, b]` stayed `Array(Int64)`. The synthetic write is not reachable through
`cr_local_single_write_value` at that point, so the chain cannot be rebuilt from
the node table by that route; the ANALYZER node flag for the element-iterator
binding is the only remaining route. Reverted; counts unchanged. Recorded in
`experiments/2026-11-03-iterator-lowering-recv-local.md`.

### M3 iteration 601: the iterator lowering hides the literal — the block-bearing call is `each` over a synthetic `recv` (measured; no source change) (2026-11-03)

Listing every block-bearing `CallNode` with its receiver explained 600's
`blk=-1`:

```
[DBG iter call=8  name=each recv=9  rk=CallNode rname=recv lit=9  lk=CallNode]
```

The analyzer's iterator lowering replaces `[...].each_with_index { |x, i| … }`
with a block-bearing **`each`** call whose receiver is a SYNTHETIC call named
`recv`, while the literal's parent is an `[]` call with no block. The chain is
`literal -> [] -> recv -> each{}`; neither the parent map nor the block-bearing
call's receiver reaches both ends in one hop, so a post-pass keyed on the
literal's parent never fires. The durable fix is to record the element-iterator
binding in the ANALYZER's block lowering (where the original call, block and
receiver are in hand) and expose it as a node flag — the same place
`enum_self_result` comes from — which the `value_leaves_logic` block-parameter
widening needs as well. Reverted; the tree is at HEAD and the counts unchanged.
Recorded in `experiments/2026-11-03-iterator-lowering-hides-literal.md`.

### M3 iteration 600: the array-literal element flow — the call's `block` ref is absent for this shape (measured; no source change) (2026-11-03)

`test_hash_nil_key_local_copy`'s `b` is only read as an ELEMENT of `[3, b]`,
which an element iterator binds to `x` and uses as the key of a widened-hash
`[]=`. A post-pass (`cr_mark_iterator_element_reads`) found the literal (node
2122, parent CallNode 2121, receiver == 2122) and then asked the call for its
block, measured as

```
[DBG bail blk id=2122 blk=-1 k=-1]
```

— `nt_ref(call, "block")` is **-1** even though the emitted program carries the
block (`[3_i64, b].each_with_index() do |x__bp19, __spwi0|`): the analyzer's block
lowering gives the emitted call a block the original call node does not name, so
a pre-pass keyed on the original call cannot see it. `b`'s tally before the
attempt was one unsafe read (`2136:s0`). Next attempt: reach the block through
the same path the emission uses (the desugared call, or the block scope's
`Scope.block_node`), or record the element-iterator binding during the analyzer's
block lowering. Reverted; the tree is at HEAD and the counts are unchanged.
Recorded in `experiments/2026-11-03-array-literal-element-flow-measured.md`.

### M3 iteration 599: a read used as a key of a widened hash is nil-safe (1 DIFF→PASS) (2026-11-03)

`test_hash_nil_key_program_last_print`: `b = [5,6][ARGV.size + 7]` is nil, then
`seen[b] = 1` stores a nil KEY (legal). The emitted program died on the first
line because `b`'s only read — the key of `seen[...] = ...` — was not on the
nil-use list, so the read kept the raising form. Measured: `seen = {}` is emitted
`Hash(SpValue, SpValue).new` and the store goes through `sp_hash_store_any`, but
the AST node the scan sees is still the `[]=` call; the emitter's boxed-hash pin
(`cr_recv_pin_kind == 2`) is registered at EMISSION time for an empty literal and
is not visible to the pre-pass, while the analyzer type `TY_POLY_POLY_HASH` is
and answers for the same carrier. The nil-use scan now counts a read used as the
KEY of a `[]=` on such a receiver (pin kind 2 or `TY_POLY_POLY_HASH`) as
nil-safe; a concrete `Hash(Int64, V)` is untouched. The program is byte-identical
to CRuby; the manifest delta is exactly that one program, so the one-program
subset is the whole regression surface (it PASSes). The sibling
`test_hash_nil_key_local_copy` still differs (the key arrives through a local
copy) and `test_or_default_never_nil` still needs a nil-extension WRITE plus a
nil-safe `||` right operand. The next adoption should read **1,524 PASS / DIFF 50**
and must REMOVE the `test_hash_nil_key_program_last_print` row. Recorded in
`experiments/2026-11-03-hash-nil-key-nil-safe.md`.

### M3 iteration 598: run `20261103-223716` adopted (1,523 PASS) (2026-11-03)

The driver's full run at the iteration-597 HEAD (`81d84db14`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,523 /
DIFF 51 / EXITDIFF 2 / BUILDFAIL 307 / BUILDTIMEOUT 0 / REFUSED 7,276** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
1,521 baseline. Its two transitions are exactly the owed rows:
`test_dir_glob_slash_and_dedup` (iteration 595) and
`test_array_literal_range_past_end` (iteration 597), both DIFF→PASS. The baseline
is re-baselined IN PLACE (two changed status rows, order and row count unchanged)
and the two stale inventory rows are removed, leaving **51 classified rows: 0
fixable, 42 structural, 9 environmental** with a clean inventory check. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No experiment note (no source
change).

### M3 iteration 597: the nil-use tally is re-keyed by read node, and a `T?` local keeps its nil-tolerant reads (1 DIFF→PASS) (2026-11-03)

The tally the last two iterations measured is redesigned as 596 named:
`NilUseTally` now keeps a `NilUseRec { name, node, safe }` per READ NODE
(idempotent — a repeat visit only turns `safe` on), with `nrec` saved/restored
alongside `n` around a method's pre-pass; every path that marks a read safe hands
over the node id, and `cr_all_reads_nil_safe` requires at least one record with
all of them safe. With that, an `&.` call's receiver counts as nil-safe (it skips
the call on nil) and the predicate of `if x` / `unless x` IS the nil test. The
remaining piece: `test_array_literal_range_past_end` declares
`x : Array(Int64)? = a[4..]?` from the first binding, but a REBIND (`x = a[rng]`)
took the raising read again because the `missing` logic lives in the first-binding
branch only; a new `miss_locals` set records every local declared `T?` that way
and a rebind emits its value with `nil_ok`. The program is byte-identical to
CRuby; the manifest delta is 11 programs, all re-run — 9 PASS stay PASS, 2 DIFF
stay DIFF, the target **DIFF→PASS**, 0 regressions. The next adoption should read
**1,523 PASS / DIFF 51** and must REMOVE the `test_dir_glob_slash_and_dedup` and
`test_array_literal_range_past_end` rows. Recorded in
`experiments/2026-11-03-nil-use-per-read-tally.md`.

### M3 iteration 596: the nil-use tally needs a per-read set, not incremental patches (measured; no source change) (2026-11-03)

Follow-up to 594 with a walk log that pinpoints the duplicate: the read `x` in
`p x.size if x` sits in BOTH a REF slot and an array slot of its `CallNode`
parent (`x.size`'s receiver), so the generic nil-use walk counts it twice as
unsafe and `x` reads `7 / 6` — `cr_all_reads_nil_safe` (`reads == safe`) can
never accept it. Marking each visited child in the per-call `handled` array (so
the second slot is skipped) is the obvious fix and makes the tally WORSE:
`reads=7 safe=3` instead of `7/6`, because the narrowed-region mark bumps `safe`
only by design and pairs with the generic walk's `reads` bumps through exactly
those visits. The tally is a pair of counters per NAME; it needs a per-READ-NODE
set (ids, plus a safe-id set) so a read is counted once wherever it is reachable
from and the `if x` / `&.` reads can be added correctly. Both patches reverted;
the tree is at HEAD and the counts are unchanged. Recorded in
`experiments/2026-11-03-nil-use-tally-needs-per-read-set.md`.

### M3 iteration 595: `Dir.glob` with a trailing separator follows symlinked dirs and walks `**/` (1 DIFF→PASS) (2026-11-03)

`test_dir_glob_slash_and_dedup` (issue #4258) needed two CRuby glob facts the
gated `sp_glob` helper missed: `a/*/` keeps the separator and FOLLOWS a symlinked
directory (`["a/b/", "a/link/"]`, where Crystal's trailing-slash glob lists only
real directories), and `**/` lists every directory below the prefix once with the
separator, WITHOUT descending a symlink, where Crystal's own trailing-slash glob
raises `Unreachable`. `sp_glob` now handles a pattern ending in a separator
itself: a non-`**` one globs the base and keeps the entries `File.directory?`
accepts (following symlinks), appending the separator; a `**/` one runs a
recursive walk that uses `File.info(path, follow_symlinks: false)` so a symlinked
directory is listed but not descended. A `**` pattern not ending in a separator
keeps Crystal's walk (those lines already matched). `test_dir_glob_slash_and_dedup`
is byte-identical to CRuby; the manifest delta is 7 programs (every `Dir.glob`
user), all re-run — 6 PASS stay PASS, the target **DIFF→PASS**, 0 regressions. The
next adoption should read **1,522 PASS / DIFF 52** and must REMOVE the
`test_dir_glob_slash_and_dedup` row. Recorded in
`experiments/2026-11-03-dir-glob-trailing-separator.md`.

### M3 iteration 594: the nil-use tally counts a guarded read twice (measured; no source change) (2026-11-03)

The nil-flow machinery is already in place: the statement-write arm declares
`T?` and sets `nil_ok` when `cr_maybe_missing(val) &&
cr_all_reads_nil_safe(&g->nil_uses, name)`, and `cr_maybe_missing` already covers
an ARRAY `[]` read. Instrumenting the tally for
`test_array_literal_range_past_end` printed `x reads=7 safe=6 mm=1`; printing each
visit showed the SAME read node (the `x` in `p x.size if x`) visited twice with
`safe=0`. `cr_mark_narrowed_reads` deliberately bumps only `safe` for reads the
plain scan did not mark, relying on the generic walk to count the read once — so
a second unsafe visit can never be balanced. Three individually-correct additions
were tried and dropped with it (`&.` receivers are nil-safe; the `if x` predicate
IS the nil test; the child walk dedupes a repeated slot): none moved the tally,
so the second visit comes from the narrowed region being walked twice. Reverted;
the tree is at HEAD and the counts are unchanged. Recorded in
`experiments/2026-11-03-nil-use-tally-double-visit.md`.

### M3 iteration 593: run `20261103-214926` adopted (1,521 PASS) (2026-11-03)

The driver's full run at the iteration-591 HEAD (`84b105590`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,521 /
DIFF 53 / EXITDIFF 2 / BUILDFAIL 307 / BUILDTIMEOUT 0 / REFUSED 7,276** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
1,519 baseline. Its two transitions are exactly the owed rows:
`test_struct_index_dynamic` (iteration 589) and `test_inject_symbol_root`
(iteration 591), both DIFF→PASS. The baseline is re-baselined IN PLACE (two
changed status rows, order and row count unchanged) and the two stale inventory
rows are removed, leaving **53 classified rows: 0 fixable, 43 structural, 10
environmental** with a clean inventory check. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). No experiment note (no source change).

### M3 iteration 592: two more measured dead ends — the static array length is not a `nil_ok` fact, and a parameter widening needs the emitter annotation too (no source change) (2026-11-03)

(A) `test_array_literal_range_past_end` crashes on `x = a[4..]` (`a = [1, 2,
3]`): Ruby answers nil, Crystal's `[]` raises. Extending the index arm's
statically-out-of-range rule — which today reads only a CONSTANT's literal
length — to a LOCAL whose only write is an array literal fixes the crash but
REGRESSES six programs (four baselined PASSes to BUILDFAIL, two DIFFs to
BUILDFAIL: `test_int_array_array`, `test_issue_3151`,
`test_issue_3227_container_read_mutation`, `test_string_array_insert_element`,
`test_hoisted_arg_keeps_nil`, `test_tail_ivar_write_nullable_number`). The
reason is structural: `[]?` makes the read `T?`, which only a nil-TOLERANT use
accepts, and `nil_ok` is the emitter's call-site answer to that question — a
static length is not. (B) `test_value_leaves_logic`: adding "also widen the
callers' arguments" where the push-evidence pass widens a `TY_POLY_ARRAY`
parameter (via `widen_boxed_local_sources`) compiles but changes nothing, because
the emitter leaves a `TY_POLY_ARRAY` parameter UNANNOTATED — Crystal still
monomorphizes it from concrete call sites. The rung needs the `Array(SpValue)`
annotation as well. Both reverted; the tree is at HEAD and the counts are
unchanged. Recorded in
`experiments/2026-11-03-static-length-and-param-widening-measured.md`.

### M3 iteration 591: a seedless symbol fold answers nil on an empty receiver (1 DIFF→PASS) (2026-11-03)

`test/inject_symbol_root`'s edge block (`make_empty.inject(:+)`) died with
`Enumerable::EmptyError`: Crystal's seedless `reduce` raises on an empty receiver
where CRuby answers nil. Three pieces, each measured: (1) a seedless symbol fold
emits the gated `sp_reduce_sym_opt` (first element as accumulator, nil when there
is none); a receiver that is a literal with elements and no splat is never empty,
so it keeps the plain `reduce` and its NON-nil type — routing the literal shapes
through the helper regressed two baselined PASSes
(`test_inject_symbol_to_proc`, `test_reduce_symbol_only_method`) with
`undefined method 'size' for Nil`, and a seeded fold keeps `reduce(seed)`;
(2) a callee parameter that receives a fold at a call site is nilable only when
the callee's body TESTS it for nil (the broader rule regressed the same two);
(3) a two-argument String/SpStr slice under `nil_ok` emits `[]?` (Ruby's
`str[start, len]` is nil exactly there), and an INTERPOLATED expression sets
`nil_ok` because Ruby renders nil as the empty string. `test_inject_symbol_root`
is byte-identical to CRuby; the manifest delta is 21 programs, all re-run, the
only transition the target **DIFF→PASS**, 0 regressions. The next adoption should
read **1,521 PASS / DIFF 53** and must REMOVE the `test_struct_index_dynamic` and
`test_inject_symbol_root` rows. Recorded in
`experiments/2026-11-03-seedless-symbol-fold-nil.md`.

### M3 iteration 590: two measured dead ends — the push-evidence widening chain and `with_index`'s value (no source change) (2026-11-03)

`value_leaves_logic`: instrumenting `push_escape_widen` showed ZERO calls for that
program — the store `q << "s"` is folded by the pass that walks pushes directly,
which DOES widen a typed array PARAMETER to `TY_POLY_ARRAY`. The gap is
downstream and has two links: a `TY_POLY_ARRAY` parameter is emitted
UNANNOTATED (`cr_map_type` has no spelling), so Crystal monomorphizes `q` from
call sites that still pass `Array(Int64)`; and those call sites pass a BLOCK
PARAMETER (`[...].each { |a| use(a) }`), which `widen_arg_array` returns 0 for.
`test_enum_with_index_value`: a stored Enumerator's `with_index` was made to
answer its source receiver (`src.tap { |s| e.with_index(...) { ... } }`), which
fixed two of the three lines, but `acc` stayed `[]` — Crystal's `[1,2,3].each` is
a SINGLE-USE Iterator, so the second `with_index` on the same enumerator yields
nothing where Ruby re-runs the source (the "drains the snapshot" model the test
names). Both changes were reverted; the tree is at HEAD and the counts are
unchanged. Recorded in
`experiments/2026-11-03-push-evidence-and-with-index-measured.md`.

### M3 iteration 589: a Struct index miss carries CRuby's message (1 DIFF→PASS) (2026-11-03)

`test_struct_index_dynamic` asked for four struct reads' errors: CRuby answers
`offset -9 too small for struct(size:2)` / `offset 9 too large for struct(size:2)`
for an out-of-range Integer and `no member 'zz' in struct` for an unknown key
(the `[]=` forms have the same texts; probed against ruby 4.0.6, and
`offset #{key}` quotes the ORIGINAL index while the bound tests are
`key < -size` / `key >= size`). The synthesized Struct/Data `[]` and `[]=`
raised `IndexError.new("bad index")` and `NameError.new("no member")`; they now
write CRuby's texts, with the bound check split in two so each side names its own
offset. `test_struct_index_dynamic` is byte-identical to CRuby. The methods are
generated per type, so the manifest delta is 49 programs (every emitted program
with a Struct/Data class); all 49 were re-run: 31 PASS stay PASS, 18 stay
BUILDFAIL, the only transition is the target **DIFF→PASS**, 0 regressions. The
next adoption should read **1,520 PASS / DIFF 54** and must REMOVE the
`test_struct_index_dynamic` row. Recorded in
`experiments/2026-11-03-struct-index-miss-message.md`.

### M3 iteration 588: run `20261103-205854` adopted (1,519 PASS) (2026-11-03)

The driver's full run at the iteration-587 HEAD (`fcf860919`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,519 /
DIFF 55 / EXITDIFF 2 / BUILDFAIL 307 / BUILDTIMEOUT 0 / REFUSED 7,276** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
1,515 baseline. Its five transitions are exactly the owed steps of iterations
584–587: `test_array_sort_by_schwartzian` BUILDFAIL→PASS,
`test_exception_backtrace_empty`, `test_random_float_seed` and
`test_random_inspect` DIFF→PASS, and `test_nil_narrowing_flag_window`
BUILDFAIL→DIFF (the build now succeeds; the remaining divergence is the parked
nil-extension model for an index write past the end). The baseline is
re-baselined IN PLACE (five changed status rows, order and row count unchanged);
the three stale inventory rows are removed and the
`test_nil_narrowing_flag_window` row is added, leaving **55 classified rows: 0
fixable, 44 structural, 11 environmental** with a clean inventory check. Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No experiment note (no
source change).

### M3 iteration 587: a Float `Random` seed is hashed to an integer seed (1 DIFF→PASS) (2026-11-03)

`test_random_float_seed` printed nothing: the emitted program died with
`Arithmetic overflow (OverflowError)` on `Random.new(1e300)`. CRuby truncates a
Float seed to an integer and still yields a reproducible generator for an
out-of-range value, and the test asks only for reproducibility, that two
different huge seeds differ, and that a draw is non-negative — never for a
particular sequence. The `Random.new` call arm now emits
`Random.new((<arg>).hash)` when the one argument is a Float and the class is the
builtin `Random`: `hash` is deterministic within a run, distinct for distinct
values (so `1e300`/`2e300` differ), and cannot overflow. An Integer seed keeps
the plain call and its own sequence. `test_random_float_seed` is byte-identical
to CRuby; the manifest delta is exactly that one program. The next adoption
should read **1,519 PASS / DIFF 55** and must REMOVE the
`test_exception_backtrace_empty`, `test_random_inspect` and
`test_random_float_seed` rows and ADD the `test_nil_narrowing_flag_window` row.
Recorded in `experiments/2026-11-03-random-float-seed.md`.

### M3 iteration 586: `Random#inspect`/`#to_s` render Ruby's `#<Random:0x...>` (1 DIFF→PASS) (2026-11-03)

`test_random_inspect` asks that `Random.new(5).inspect`/`#to_s` start with
`#<Random:0x` and that `inspect.length` be 28; Crystal renders its own PCG32
type and state (66 characters), so all three answers were false. Measured:
Crystal types `Random.new` (seeded and unseeded) as `Random::PCG32`, and `Random`
is a MODULE (`class Random` does not reopen) while `class Random::PCG32` does.
A pre-pass sets `uses_random_inspect` when the program names the `Random`
constant, and the prelude reopens `Random::PCG32` with Ruby's
`inspect`/`to_s` (`#<Random:0x` + a 16-digit hex object id + `>`); `rand` keeps
working and the address itself is never compared. `test_random_inspect` is
byte-identical to CRuby. Manifest delta is three programs; all re-run: the target
**DIFF→PASS**, `test_random_float_seed` stays DIFF, `test_box_random_argf` stays
BUILDFAIL, 0 regressions. The next adoption should read **1,518 PASS / DIFF 56**
and must REMOVE the `test_exception_backtrace_empty` and `test_random_inspect`
rows and ADD the `test_nil_narrowing_flag_window` row from 584. Recorded in
`experiments/2026-11-03-random-inspect-render.md` (which also records the
`value_leaves_logic` analyzer attempt that was measured and REVERTED: the direct
store path never reaches `widen_arg_array`'s block-parameter walk).

### M3 iteration 585: a top-level raise carries Ruby's backtrace frame (1 DIFF→PASS) (2026-11-03)

`test_exception_backtrace_empty` (issue #895) printed Crystal's own call stack
where CRuby prints `["test/exception_backtrace_empty.rb:6:in '<main>'"]`.
Crystal has no `Exception#set_backtrace` (probed), so the frame is carried by the
emitter: a pre-pass sets `uses_rb_backtrace` when the program names
`backtrace`/`backtrace?`; the prelude then reopens `Exception` with a `sp_bt`
property and a `backtrace` that calls `previous_def` when it is unset (so every
other exception keeps Crystal's answer), and the `raise Cls, msg` arm appends
`.tap { |__spbt| __spbt.sp_bt = ["<file>:<line>:in '<main>'"] }` when the raise is
in the TOP-LEVEL scope (the file from `nt_file_path`/`source_file`, the line from
`node_line`; the corpus runs oracle and emitter with the same relative path). A
raise inside a method keeps Crystal's stack — its Ruby frame list has the callers
behind it, which the emitter does not model, so no partial list is invented.
`test_exception_backtrace_empty` is byte-identical to CRuby. Manifest delta is
three programs; all re-run: the target **DIFF→PASS**,
`test_exception_backtrace_wired` keeps its PASS, `test_poly_set_backtrace` stays
BUILDFAIL (`set_backtrace` remains refused), 0 regressions. The next adoption
should read **1,517 PASS / DIFF 57** and must REMOVE the
`test_exception_backtrace_empty` row and ADD the `test_nil_narrowing_flag_window`
row carried over from 584. Recorded in
`experiments/2026-11-03-ruby-backtrace-frame.md`.

### M3 iteration 584: a block over a concrete array receiver stops unboxing a concrete element (1 BUILDFAIL→PASS, 1 BUILDFAIL→DIFF) (2026-11-03)

The BUILDFAIL survey on run `20261103-201552` showed a two-program cluster
`expected argument #1 to 'sp_unbox_i' to be SpValue, not Int64` — the shape 581
fixed for an identity-forwarder CALL receiver, here with a plain array PARAMETER
(`arr.sort_by { |x| … }`, `arr` monomorphized `Array(Int64)`). `cr_emit_block`
widens a block parameter when `(recv_ty == TY_POLY_ARRAY && yt[0] == TY_POLY) ||
recv_pinned`, and `recv_pinned` can carry a STALE boxing decision: the analyzer
type is already the concrete `TY_INT_ARRAY`, so the emitted array is
`Array(Int64)` and the yielded element is an `Int64`. The pinned arm now requires
that the receiver is NOT a concrete array kind, so the element is bound directly;
a genuinely boxed carrier keeps `TY_POLY_ARRAY` and keeps its unbox.
`test_array_sort_by_schwartzian` is byte-identical to CRuby
(**BUILDFAIL→PASS**). The manifest delta is exactly two programs:
`test_nil_narrowing_flag_window` now BUILDS and differs only on `b[5] = 9`
growing the array an `each_slice`/`each_cons` block answers (nil gaps — the
parked nil-extension model), so it is a BUILDFAIL→DIFF step and the next adoption
must ADD `test_nil_narrowing_flag_window nil-extension structural` to the
inventory. The next adoption should read **1,516 PASS / DIFF 58** (58 adopted
rows + this new one), BUILDFAIL 308, REFUSED 7,276. Recorded in
`experiments/2026-11-03-concrete-array-block-receiver.md`.

### M3 iteration 583: run `20261103-201552` adopted (1,515 PASS) (2026-11-03)

The driver's full run at the iteration-582 HEAD (`fb6d6ddf5`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,515 /
DIFF 57 / EXITDIFF 2 / BUILDFAIL 309 / BUILDTIMEOUT 0 / REFUSED 7,276** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
1,511 baseline. Its four transitions are exactly the owed steps of iterations
579–582: `test_array_sum_kahan` and `test_regexp_unsupported_escapes` DIFF→PASS,
`test_reduce_seed_kinds` and `test_array_sum_float_init` BUILDFAIL→PASS. The
baseline is re-baselined IN PLACE (four changed status rows, order and row count
unchanged) and the two stale INVENTORY rows (`test_array_sum_kahan`,
`test_regexp_unsupported_escapes` — the BUILDFAIL→PASS rows never had one) are
removed, leaving **57 classified rows: 0 fixable, 43 structural, 14
environmental** with a clean inventory check. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). No experiment note (no source change).

### M3 iteration 582: the regexp unknown-escape dialect closes the last regexp row (1 DIFF→PASS) (2026-11-03)

`test_regexp_unsupported_escapes` had eleven escaping differences, each measured
in CRuby and Crystal first: `\X` and `\p{Hiragana}` are PCRE2 features Spinel's
engine merely lacks (and the engine-only version differs from Ruby);
`\p{Word}` is an Onig name PCRE2 does not know (`Xwd` is the same set);
a bare `\g`/`\p`/`\P`, `\pL` and in-class `\R`/`\K`/`\X` are the LETTER in Ruby;
`\K` inside a look-around is refused by PCRE2; and `a\Kb =~ "ab"` is 0 in CRuby
(the matching attempt's start) versus 1 in Crystal (the post-`\K` start).
`cr_re_rewrite_dialect()` now does one pass over a `Regexp.new`/`Regexp.compile`
STRING literal (after 574's control escapes and 575's class flattening): bare
`\g`/`\p`/`\P` become the letter, in-class `\R`/`\K`/`\X` become the letter,
`\p{Word}` becomes `\p{Xwd}`, and `\K` is dropped inside a look-around and when
the regex is the receiver of `=~`/`!~`. The 573 guard now distinguishes an ENGINE
GAP from a Ruby error: if masking the constructs PCRE2 carries (`\X` → `.`,
`\p{Name}` → `\p{Alpha}`, `\K` removed) makes the engine compile the pattern, the
original text is emitted; anything else still raises `RegexpError` with the
engine's message. `test_regexp_unsupported_escapes` is byte-identical to CRuby;
manifest delta exactly that one program, and the six-program regexp subset is all
PASS with 0 regressions. It is the last regexp row. The next adoption should read
**1,515 PASS / DIFF 57** (4 rows owed), BUILDFAIL 309, REFUSED 7,276. Recorded in
`experiments/2026-11-03-regexp-unknown-escape-dialect.md`.

### M3 iteration 581: a block over an identity-forwarder call binds the concrete element (1 BUILDFAIL→PASS) (2026-11-03)

`test_array_sum_float_init` still failed after 580 because
`ai([1,2,3]).sum(0.0) { |x| ... }` bound `x` through `sp_unbox_i` while the
receiver is `Array(Int64)`. `def ai(x); x; end` is monomorphized
`x : Array(Int64)` and returns that array, so the yielded element is an `Int64`.
`cr_emit_block` decides `widen_block` from `(recv_ty == TY_POLY_ARRAY &&
yt[0] == TY_POLY) || recv_pinned`; a debug print showed `recv_ty` is the
concrete `TY_INT_ARRAY`, but `recv_pinned` (which `cr_recv_pin_kind`'s call-node
branch reports for a call it believes answers a container) is 1 and wrong for an
identity forwarder. `cr_call_param_array_ty()` now answers the callee parameter's
type when a call's whole body is a single read of one parameter and that
parameter is a CONCRETE array kind, and `widen_block` is turned off for such a
receiver: the call emits the parameter's own array, so the element is concrete
and the binding is the identity. `test_array_sum_float_init` is byte-identical to
CRuby (**BUILDFAIL→PASS**). Manifest delta is exactly that one program, so the
one-program subset run is the complete regression surface. The next adoption
should read **1,514 PASS / DIFF 58** (3 rows owed), BUILDFAIL 309, REFUSED 7,276.
Recorded in `experiments/2026-11-03-identity-forwarder-block-element.md`.

### M3 iteration 580: an empty array literal takes the callee's array type, and a string-seed `sum` keeps its seed (1 BUILDFAIL→PASS) (2026-11-03)

Entered from `test_array_sum_float_init`, whose first error was
`ai(Array(SpValue).new)` where `ai` is monomorphized `x : Array(Int64)` from its
non-empty call sites: the EMPTY literal at `ai([])` fell through to the boxed
carrier because the analyzer left that node poly. The empty-literal arm now asks
the callee's own parameter type (`cr_arg_param_type`: parent ArgumentsNode →
CallNode → callee scope → param LocalVar type) and emits `Array(<elem>).new`
when it maps to a concrete array. That did NOT make the row pass (it exposed a
second obstacle: the block forms bind their parameter as a boxed element while
the receiver emits concrete), but running every emission-changed program showed
`test_reduce_seed_kinds` now builds, and then crashed at
`[1,2,3].sum("") { |x| x.to_s }`: the block-fold arm emitted `sp_sum_block(recv)`
and IGNORED the seed, starting from Integer 0. It now emits a new gated
`sp_sum_block_seed(recv, seed)` (`sp_box(init)` accumulator; `sp_add_any`'s String
arm concatenates), so Ruby's String seed works. `test_reduce_seed_kinds` is
byte-identical to CRuby (**BUILDFAIL→PASS**). Manifest delta 12 programs, all
re-run: five held PASSes stay PASS (including the other two seed-`sum` programs),
the target PASS, five BUILDFAILs unchanged, 0 regressions. The next adoption
should read **1,513 PASS / DIFF 58** (2 rows owed), BUILDFAIL 311→310, REFUSED
7,276. Recorded in
`experiments/2026-11-03-empty-array-arg-pin-and-sum-seed.md`.

### M3 iteration 579: `Array#sum` on a float array is Neumaier-compensated (1 DIFF→PASS) (2026-11-03)

CRuby's float `sum` is compensated; the rule was measured before writing any
Crystal. A naive left fold gives `0.6000000000000001` for `[0.1, 0.2, 0.3]` and
`0.9999999999999999` for ten `0.1`s (the two differing lines). Kahan's
`c = (t - sum) - y` still misses `[1e16, 1.0, -1e16]` and 12 of 200 random
arrays; **Neumaier's** branch (`c += |sum| >= |x| ? (sum - t) + x : (x - t) +
sum`, answering `sum + c`) matches CRuby on every probed case, including the
seed and block forms. Crystal's `Array#sum` is the naive fold, so a gated arm
now takes `sum` on a `TY_FLOAT_ARRAY` receiver with no argument or a FLOAT seed
(and a Float-tailed block) and emits `sp_sum_f(recv[, seed])`; `uses_sum_f`
appends four overloads implementing the measured fold. An Integer seed is
excluded (Ruby keeps an Integer answer for an empty array; that is the separate
`test_array_sum_float_init` rung). `test_array_sum_kahan` is byte-identical to
CRuby and a generated 21-array/84-sum probe is byte-identical; manifest delta 9
programs, all re-run: four held PASSes stay PASS, the target **DIFF→PASS**, four
BUILDFAILs unchanged, 0 regressions. The next adoption should read **1,512 PASS /
DIFF 58** (1 row owed), BUILDFAIL 311, REFUSED 7,276. Recorded in
`experiments/2026-11-03-array-sum-float-neumaier.md`.

### M3 iteration 578: run `20261103-185540` adopted (1,511 PASS) (2026-11-03)

The driver's full run at the iteration-577 HEAD (`750da4c15`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,511 /
DIFF 59 / EXITDIFF 2 / BUILDFAIL 311 / BUILDTIMEOUT 0 / REFUSED 7,276** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
1,500 baseline. Because iteration 577 edited the unconditional prelude, the run
re-emitted and re-ran all 1,883 emitted programs (9,084 verdicts reused), so the
manifest and the ledger are re-based on the same text. Its 11 transitions are
exactly the owed rows: `test_block_autosplat`, `test_float_to_s_fixed_1e15`,
`test_interp_single_buffer`, `test_nested_table_iter`,
`test_regexp_class_open_bracket`, `test_regexp_control_escape`,
`test_regexp_empty_group_quantified`, `test_regexp_error_catchable`,
`test_regex_posix_class`, `test_setter_value_oint_temp_per_call` and
`test_string_scan_literal`, all DIFF→PASS. The baseline is re-baselined IN PLACE
(11 changed status rows, order and row count unchanged) and the 11 stale
inventory rows are removed, leaving **59 classified rows: 0 fixable, 44
structural, 15 environmental** with a clean inventory check. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No experiment note (no source
change).

### M3 iteration 577: `String#scan` with a String pattern and a block yields its matches (1 DIFF→PASS) (2026-11-03)

The queued item (`\K`'s `=~` position model) was measured last turn as a
match-semantics rung; this turn took the `String#scan` block defect instead —
same +1, two lines of runtime plus a static-shape extension, and a measurable
surface (151 programs use `scan`). `"cababa".scan("ba") { |m| ... }` printed
`[]`: the emitted block helper `sp_scan_ruby_scanstr(s, pat, &)` collected its
entries and returned them without ever calling `yield`, so
`sp_scan_ruby(s, pat) { |e| yield e }` iterated over nothing (which is also why
the block was never type-checked). It now yields each entry, mirroring the Regex
sibling. A String pattern is converted to a regex verbatim, so
`cr_scan_nocap_pattern` now answers the capture count for a String LITERAL and
for a local whose only write is one; with no captures the program takes the
existing `sp_scan_ruby_nocap` path (mutable `SpStr` entries), which gains
String-pattern overloads. `test_string_scan_literal` is byte-identical to CRuby;
the 44 non-REFUSED `scan` programs were re-run with **0 PASS regressions** and
three DIFF→PASS (this one plus 573/574's owed regexp rows). The scan helpers sit
in the UNCONDITIONAL prelude, so this edit re-emits all 1,883 emitted programs;
the manifest was regenerated (the diff is exactly the three helpers) and the next
loop-owned FULL run must confirm the baseline. The next adoption should read
**1,511 PASS / DIFF 59** (11 rows owed), BUILDFAIL 311, REFUSED 7,276. Recorded
in `experiments/2026-11-03-scan-string-block-yield.md`.

### M3 iteration 576: a setter assignment in value position answers its argument even when the argument is a call (1 DIFF→PASS) (2026-11-03)

The queued item (`test_regexp_unsupported_escapes`) was measured first and is
NOT closeable by a translation table: CRuby's `Regexp#=~` on a `\K` pattern
answers the start of the matching ATTEMPT (`Regexp.new("a\\Kb") =~ "ab"` is 0)
where Crystal answers the post-`\K` match start (1). The pattern text is
identical, so no dialect rewrite moves that line; the program keeps a DIFF until
`\K`'s `=~` position model exists (the same rung `test_regexp_keep.rb`, REFUSED,
is parked on). Its other seven lines are each translatable, so it is worth one
later turn only together with that model.

The landed item is the setter-value family. CRuby answers the assigned value for
`o.x = v` whatever the writer returns; Crystal answers the writer's return value
(`nil` when the writer ends in `puts`). The emitter wrapped the assignment form
only for a side-effect-free argument, because it re-emits the argument as the
value; `bus.lines = maybe(n)` and `bus.flag = x > 1000` are a call and a
comparison, so they printed `nil`. In VALUE position, with a non-pure argument
and a pure receiver, the emitter now emits
`(<arg>).tap { |__spset| <recv>.x=(__spset) }` — `tap` evaluates the argument
once and answers it, and the purity gate makes the receiver's later read
unobservable. Statement position keeps the plain call. Manifest delta is 7
programs; all re-run: four held PASSes stay PASS, the target goes **DIFF→PASS**,
two BUILDFAILs stay BUILDFAIL, 0 regressions. The next adoption should read
**1,510 PASS / DIFF 60** (10 rows owed), BUILDFAIL 311, REFUSED 7,276. Recorded
in `experiments/2026-11-03-setter-value-tap.md`.

### M3 iteration 575: nested character classes in `Regexp.new("<literal>")` are flattened (1 DIFF→PASS) (2026-11-03)

Second half of 574's dialect rung. `test_regexp_class_open_bracket` differed on
three lines, all character-class shapes CRuby reads as a union and PCRE2 does
not: `[[a][b]]` and `[a[b]c]` are accepted by Crystal but match nothing (the
inner brackets become members), and the collating/equivalence forms
`[[.a.]]`/`[[=a=]]` are refused by Spinel's engine and answered `ArgumentError`
by PCRE2 (CRuby matches `a` in both). `cr_re_rewrite_nested_class()` rewrites a
pattern that is EXACTLY one character class: nested brackets are dropped, a
`[.X.]`/`[=X=]` splices its characters in as escaped members, a POSIX bracket is
copied verbatim. Anything unbalanced, an empty nested class or a failed POSIX
scan returns 0 and the original text and verdict stand; if the flattened class
does not compile, the ORIGINAL message is reported. Manifest delta is exactly
`test_regexp_class_open_bracket`, now byte-identical to CRuby; a probe of eight
further class shapes agrees byte for byte, and the six-program subset gives
5 PASS / 1 DIFF with 0 regressions. The next adoption should read **1,509 PASS /
DIFF 61** (9 rows owed), BUILDFAIL 311, REFUSED 7,276. Recorded in
`experiments/2026-11-03-regexp-nested-class-flatten.md`.

### M3 iteration 574: Ruby control escapes in `Regexp.new("<literal>")` are rewritten to the byte they name (1 DIFF→PASS) (2026-11-03)

573 left `test_regexp_control_escape` DIFF on two lines, and State called it an
engine gap; the probe says Spinel's engine reads `\C-A` and `\c\n` exactly as
CRuby does. The gap is at the other end: the emitted program hands the same text
to Crystal's PCRE2, which answers `\C-A` with ArgumentError and reads `\c\n` as a
control of the two characters `\` and `n`. Exactly one corpus program passes a
`\c`/`\C-` escape inside a `Regexp.new` literal, so a rewrite moves one
program's emission.

`cr_re_rewrite_control()` walks the literal pattern (skipping `\\` pairs) and
replaces each RECOGNIZED `\cX`/`\C-X` with the byte it names (`X & 0x1f`,
`\c?` = DEL, and a `\` in the X position opening the same small escape table the
engine's `parse_control_escape` uses). An unrecognized X (octal, hex,
multi-byte) returns 0 and the pattern is kept as written. The engine check runs
FIRST on the original pattern, so a rejected one still raises `RegexpError`
carrying the original text (`\M-\C-a` keeps `/\\M-\\C-a/`). Manifest delta is
exactly `test_regexp_control_escape`, now byte-identical to CRuby (its bad lines
were `new-C-A` and `new-c-esc`); the other five regexp programs from 573 keep
their verdicts, and the subset re-run gives 4 PASS / 2 DIFF against an all-DIFF
baseline with 0 regressions. The next adoption should read **1,508 PASS / DIFF
62** (8 rows owed), BUILDFAIL 311, REFUSED 7,276. Recorded in
`experiments/2026-11-03-regexp-control-escape-rewrite.md`.

### M3 iteration 573: `Regexp.new("<literal>")` raises CRuby's catchable RegexpError (3 DIFF→PASS) (2026-11-03)

Fourth probe of the regexp-error rung, and the first with a source change. The
three earlier "program-dependent SEGFAULT" findings (565, 566, 572) were a NULL
field read: `nt_str(..., "unescaped")` is a `RegularExpressionNode` field and
answers NULL on a `StringNode`, so the probe's `strlen(NULL)` crashed. The engine
call itself is fine at the emitter: given `content` + `nt_str_len` it answers
CRuby's exact text from inside `cr_emit_call_special`.

The `Regexp.new`/`Regexp.compile` one-argument String arm now asks
`sp_re_literal_error()` before emitting. An error emits
`raise(SpNamedError.new("RegexpError", "<engine text>"))` — the existing carrier
that makes `e.class` render the Ruby name and `e.message` the engine text — and a
valid pattern keeps `Regex.new(...)`. Emission moves for exactly the six corpus
programs that pass a literal invalid pattern: **3 DIFF→PASS**
(`test_regexp_error_catchable`, `test_regex_posix_class`,
`test_regexp_empty_group_quantified`) and three held DIFFs whose engine verdict
disagrees with CRuby on some OTHER construct (`\X`, `\cA` spellings,
`?(...)`-adjacent brackets) — a pre-existing engine-compatibility gap, not a
regression. Manifest delta 6 programs, all re-run through the corpus harness
(0 regressions). The next adoption should read **1,507 PASS / DIFF 63** (7 rows
owed), BUILDFAIL 311, REFUSED 7,276. Recorded in
`experiments/2026-11-03-regexp-error-literal-string-at-emitter.md`.

### M3 iteration 572: the regexp-engine crash depends on the PROGRAM, not the call site (no source change) (2026-11-03)

Third probe of the regexp-error rung. New finding: the crash is a property of the
PARSED PROGRAM. `sp_re_literal_error("[invalid", 8, 0)` returns CRuby's text from
`main`'s frame before parsing, and from right after `sp_parse_file` for a program
whose only regexp is a LITERAL — but it SEGFAULTS for
`test/regexp_error_catchable.rb` (the program that calls
`Regexp.new("[invalid")`), at every call site including a pre-pass in `main` just
before codegen. A valid `Regexp.new("hello")` in the same engine works (the
pre-pass answered NULL), so only the ERROR path dies. The pre-pass design (scan
after parsing, store the engine message, let the emitter emit the raise) is sound
in shape but cannot be exercised: the engine call dies for exactly the programs it
would serve. The next probe should separate "the compile fails" from "the
longjmp/handler is unsafe here" by calling the engine on an invalid pattern with
NO handler installed (the engine then prints and exits) on the same program.
Reverted; tree at HEAD. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts unchanged at HEAD: **PASS 1,504 / DIFF 66 (0 fixable, 4 rows
owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-regexp-engine-crash-is-program-dependent.md`.

### M3 iteration 571: auto-splat nil-fill for `each` over pairs, via the nil-use analysis (2 DIFF→PASS) (2026-11-03)

Iteration 567 measured this rung as blocked (nilable splat parameters regressed 22
window-row programs). Two pieces now land it for the measured row. (1)
`cr_gap_read_ok` accepts an array-literal element read when the literal is STORED
as a value — an argument of `<<`/`push`/`concat`/`unshift`/`insert` — because
`out << [a, b, c]` is a legal nil carrier. (2) `slice_row` (the `sp_masgn_at`
nil-filling destructure) is taken by a `splat` row whose method is `each`, in
addition to the existing `each_slice` rule. MEASURED: gating on all `splat` rows
still regresses 7 programs (`each_cons`/window bodies with `Int64#+` given
`Int64 | Nil`), so the method gate stays; with `each` only, `test_block_autosplat`
is byte-identical to CRuby and the 10-program delta gives **2 DIFF→PASS**
(`test_block_autosplat`, `test_nested_table_iter`) with **0 regressions**. Both
rows are owed. (The driver's run `20261103-162333` was a NULL run — its counts
equal the adopted baseline exactly, 0 transitions — so nothing was adopted; the
next run should pick up iterations 569–571.) Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,504 / DIFF 66 (0
fixable, 4 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-autosplat-nil-fill-each.md`.

### M3 iteration 570: the float `to_s` shim learns Ruby's fixed-vs-scientific rule (1 DIFF→PASS) (2026-11-03)

Iteration 569's residual: Ruby prints a 16-digit FRACTIONAL value in plain
decimal where Crystal goes scientific. Measured first on 24 CRuby values; the rule
that fits every row (in dtoa terms — `digits` the shortest round-trip digits,
`decpt` the decimal-point position) is `scientific iff decpt < -3 || decpt > 16 ||
(decpt == 16 && ndigits <= 16)`: below 1e-4 and at/above 1e16 scientific, and a
16-digit integer part scientific UNLESS it carries fractional digits
(`4503599627370495.5` fixed, `1234567890123456.0` scientific). The gated
`struct Float64` shim now derives `digits`/`decpt` from Crystal's own shortest
text (leading zeros stripped adjusting `decpt`, trailing zeros stripped), applies
the rule and renders either form Ruby's way (fixed: zero padding for `decpt <= 0`,
`digits`+zeros+`.0` for `decpt >= nd`, else a split at `decpt`; scientific:
`d.dd…e±NN` with at least two exponent digits), keeping `-0.0`/`Infinity`/`NaN`
verbatim. The 24-value probe is byte-identical to CRuby. Manifest delta is the same
81 programs; all re-run: **`test_float_to_s_fixed_1e15` DIFF→PASS** (and
`test_interp_single_buffer`, landed at 569, also reads DIFF→PASS against the
adopted baseline), **0 regressions**. Both rows are owed. Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,502 / DIFF 68 (0
fixable, 2 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-float-to-s-threshold.md`.

### M3 iteration 569: a `Float64#to_s` shim pads Ruby's two-digit exponent (1 DIFF→PASS) (2026-11-03)

Iteration 568's call-site rewrite regressed 19 programs because a helper answers a
String where the site may need the VALUE. The padding is a RENDER-ONLY fact, so it
belongs to the type: a gated `struct Float64` reopen emits `to_s(io)` (computing
Crystal's own text with `previous_def`, then padding a single-digit exponent to
two) plus a no-arg `to_s` (Crystal's `Float64#to_s : String` does not route
through `to_s(io)`). It is emitted ONCE, when the program renders a Float
anywhere — a print position, an interpolation, or an explicit `Float#to_s` — which
is the same detection 568 used, now only setting a flag. Probed against CRuby on
`p 1.0e-5`, `p 1.5`, `p 1.0e-15`, `p 1.5e+20`, an interpolation, `puts
1.0e-5.to_s` and `2.5e-7.to_s`: byte-identical. Manifest delta is 81 programs; all
were re-run through the corpus harness and the only transition is
`test_interp_single_buffer` **DIFF→PASS** with **ZERO regressions**. Its inventory
row is owed. Residual: `test_float_to_s_fixed_1e15` also needs the
fixed-vs-scientific THRESHOLD. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,501 / DIFF 69 (0 fixable, 1 row owed) /
EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-float-to-s-shim.md`.

### M3 iteration 568: Float exponent padding — the call-site hooks regress 19 programs (REVERTED, no source change) (2026-11-03)

The float-format family (`test_interp_single_buffer`, `test_float_to_s_fixed_1e15`):
Ruby's `Float#to_s` writes at least TWO exponent digits (`1.0e-05`) where Crystal
writes one (`1.0e-5`), and the exponent-digit rule alone is exact. A gated
`sp_flt_s(x : Float64)` padding a single-digit exponent was wired into three
places: interpolation of a Float (WORKS), `p`/`puts`/`print`/`pp` with one
statically-Float argument, and an explicit `Float#to_s`. With all three the target
`test_interp_single_buffer` is byte-identical to CRuby, but the 79-program sweep
shows **19 regressions** (18 PASS→BUILDFAIL): the `to_s`/print hooks fire where a
helper cannot stand in for the VALUE (`to_s` answers a String where the site
expects the Float, and `p`/`puts` interact with the array/nil rendering arms).
Reverted: the padding belongs in a `to_s(io)`-level shim for the emitted program
(a RENDER-ONLY fact), not in call-site rewrites. No source change; gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,500 /
DIFF 70 (0 fixable, 0 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**.
Recorded in `experiments/2026-11-03-float-exponent-padding-reverted.md`.

### M3 iteration 567: the auto-splat nil-fill — blanket nilable params measured and REVERTED (no source change) (2026-11-03)

`test_block_autosplat`'s `triple([["p", 1]])` is a THREE-parameter block over
2-element elements: Ruby binds `c = nil`, while the emitter's `splat` path keeps
the plain Crystal destructure (`a, b, c = __cr_elem`), which raises IndexError.
Two variants were measured. (1) `slice_row = splat` (every splat row uses
`sp_masgn_at`, assertions kept): the program BUILDS but a `.not_nil!` fires where
Ruby nil-fills, because `cr_target_all_nil_safe` answers "unsafe" for
`out << [a, b, c]` (an array-literal element use). (2) `slice_row = splat` with
no assertion: the target is byte-identical to CRuby, but the corpus run over the
38 changed programs shows **22 PASS→BUILDFAIL regressions** — every window row
(`each_slice`/`each_cons` chains) needs CONCRETE parameters. Reverted: the rung
needs `cr_target_all_nil_safe` to accept the array-literal / `sp_box([...])`
element use, a change to the shared nil-use analysis rather than a gate. No
source change; gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).
Counts unchanged: **PASS 1,500 / DIFF 70 (0 fixable, 0 rows owed) / EXITDIFF 2 /
BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-autosplat-nil-fill-reverted.md`.

### M3 iteration 566: the regexp-error engine check — two hypotheses disproved, still SEGFAULTS in the compiler (no source change) (2026-11-03)

Follow-up on iteration 565. Hypothesis 1 (the wrong length: `strlen` on a node-table
slice) was re-tested with the stored length (`nt_str_len`) — the call still
SEGFAULTS. Hypothesis 2 (the engine needs a prior successful compile / some init)
was tested with an ISOLATED program linked against the same objects: it answers
`valid=(null)` and then exactly CRuby's text, `premature end of char-class:
/[invalid/`, so the function works — yet the same call placed at the very TOP of
`codegen_program_crystal` (no emission yet, with a flushed print before it) still
crashes, while the C target's `re_lit_index` reaches it successfully in the same
binary for `/[invalid/`. The difference is therefore compiler PROCESS STATE, not
the call shape; the cheapest next step is a tiny `sp_re_check_literal` helper
called from `main` BEFORE codegen (reproducing the standalone context), or
diffing the engine's TLS state against the C path's first successful call. No
source change; tree at HEAD. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts unchanged: **PASS 1,500 / DIFF 70 (0 fixable, 0 rows owed) /
EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-regexp-error-engine-context.md`.

### M3 iteration 565: RegexpError from a literal `Regexp.new` pattern — attempted, compiler SEGFAULTS (no source change) (2026-11-03)

`test_regexp_error_catchable` and `test_regex_posix_class` call
`Regexp.new("<invalid literal>")`: CRuby raises `RegexpError` with the engine's
text (`premature end of char-class: /[invalid/`, `invalid POSIX bracket type:
/[[:bogus:]]/`) while Crystal's `Regex.new` raises `ArgumentError` with a
different message. The pattern is a compile-time constant, so the plan was to ask
the repo's own engine (`sp_re_literal_error`, the checker the C backend links from
`re_lit_index`) and emit a gated `class RegexpError < Exception` plus
`(raise RegexpError.new("<engine text>"))`. MEASURED: the arm fires (the argument
is a StringNode whose `content` holds the pattern — Prism omits `unescaped` when
the literal has no escapes), but the `sp_re_literal_error` call **SEGFAULTS the
compiler** (exit 139, no output) on both programs, before any emission; the C
backend calls the same function from its own emitter, so the engine's state is
initialised there but not on the Crystal path. Reverted; the tree is at HEAD. The
cheapest unblock is a small `sp_re_check_literal` helper that performs the
engine's init itself (or mirroring whatever the C emitter path initialises).
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts unchanged:
**PASS 1,500 / DIFF 70 (0 fixable, 0 rows owed) / EXITDIFF 2 / BUILDFAIL 311 /
REFUSED 7,276**. Recorded in
`experiments/2026-11-03-regexp-error-check-segfault.md`.

### M3 iteration 564: run `20261103-152509` adopted (1,500 PASS) (2026-11-03)

The driver's delta run at the iteration-563 HEAD (`67403b0d3`) is adopted:
**PASS 1,500 / DIFF 70 / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276** over 9,159
programs, with `crystal_corpus_gate.sh` reporting **PASS (1,496 PASS baselined, 0
regressions)**. Its 4 transitions are exactly iterations 559, 562 and 563:
`test_exception_nonstring_message` and `test_call_plan_renderer_result` (559),
`test_poly_array_readers` (562) and `test_poly_filter_bang_stmt_block` (563), all
DIFF→PASS. The baseline is re-baselined IN PLACE (4 changed status rows, order and
row count unchanged) and the four stale inventory rows the run named are removed,
leaving **70 classified rows: 0 fixable, 51 structural, 19 environmental** with a
clean inventory check. HEAD equals the adopted run (no iteration landed after it),
so the counts read **PASS 1,500 / DIFF 70 / BUILDFAIL 311 / REFUSED 7,276** with
**0 rows owed**. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No
experiment note: this step changed no emitter or runtime code.

### M3 iteration 563: in-place filters answer nil when nothing was removed (1 DIFF→PASS) (2026-11-03)

`test_poly_filter_bang_stmt_block` differed on one line:
`b.reject! { … }.nil?` is true in CRuby when the block removes nothing (reject!
answers nil), while Crystal's `Array#reject!`/`select!` always answer the
receiver and the emitted program printed false. A helper taking
`&block : T -> Bool` with `forall T` does not compile here (`undefined constant
T` for the block restriction), so the VALUE-position emission is inline with
temps that evaluate the receiver once:

```crystal
(begin
__spa3 = <recv>
__spn4 = __spa3.size
__spa3.reject! do |x| … end
__spa3.size == __spn4 ? nil : __spa3
end)
```

gated on the VALUE position plus an array-ish/POLY receiver, so the statement form
(`items.reject! do … end`) keeps the plain spelling; `delete_if`/`keep_if` always
answer the receiver in Ruby and are untouched. Manifest delta is exactly one
program, which goes **DIFF→PASS** (byte-identical to CRuby). Its inventory row is
owed. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,500 / DIFF 70 (0 fixable, 4 rows owed) / EXITDIFF 2 / BUILDFAIL
311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-in-place-filter-nil-when-unchanged.md`.

### M3 iteration 562: `first(n)` / `last(n)` answer Ruby's negative-count error (1 DIFF→PASS) (2026-11-03)

`test_poly_array_readers` differed on one line: `a.first(-1)` must raise
`ArgumentError("negative array size")`, where Crystal raises `"Negative count:
-1"`. Two earlier forms were measured and rejected: a helper restricted to
`Array` failed to compile for a POLY receiver whose Crystal type is a lazy
`step`/`cycle` Iterator, and an untyped helper WITHOUT materialization regressed
two baselined PASSes by answering a `FirstIterator` object (Crystal's
`Iterator#first(n)` is lazy). The landed pair takes an untyped receiver, raises
Ruby's text on a negative count and materializes the answer
(`a.first(n.to_i32).to_a`); `first`/`last` with one integer argument on an
array/obj-array/POLY/UNKNOWN receiver (not a lazy window chain) emit it with the
receiver parenthesized. Manifest delta is 21 programs, all re-run: the target goes
**DIFF→PASS** with **no regressions** (the two programs the earlier forms broke
are PASS again). Its inventory row is owed. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,499 / DIFF 71 (0
fixable, 3 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-first-last-negative-count.md`.

### M3 iteration 561: `message` on an override-less exception answers `to_s` (latent divergence closed, no corpus move) (2026-11-03)

Iteration 559's residual: `Exception#message` IS `#to_s`, so a class with NO
`message` override answers `to_s` — the program's own, or the message/class-name
fallback. 559 covered only a class that overrides `to_s`; a class with neither
kept Crystal's internal field, which is **nil** for a bare `raise A` while CRuby
answers the class name (`begin; raise A; rescue => e; p e.message; end` → "A",
and `raise A, "x"` → "x"). The per-class rule is widened: ANY user exception
class that does not define `message` emits `def message; to_s; end`, which is
exactly Ruby's answer (the user's `to_s` where there is one, otherwise 547's
synthesized message/class-name fallback); a class defining `message` keeps its
own. Manifest delta is 34 programs, all re-run through the corpus harness with
**ZERO transitions** (no PASS lost, no new DIFF, no gain), and the probe is
byte-identical to CRuby. A latent divergence closed with no corpus move. Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD
unchanged: **PASS 1,498 / DIFF 72 (0 fixable, 2 rows owed) / EXITDIFF 2 /
BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-message-is-to-s-all-exceptions.md`.

### M3 iteration 560: run `20261103-143658` adopted (1,496 PASS) (2026-11-03)

The driver's delta run at the iteration-558 HEAD (`bf08b173b`) is adopted:
**PASS 1,496 / DIFF 74 / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276** over 9,159
programs, with `crystal_corpus_gate.sh` reporting **PASS (1,494 PASS baselined, 0
regressions)**. Its 2 transitions are exactly iterations 554 and 557
(`test_issue_3221` and `test_issue_2873`, both DIFF→PASS). The baseline is
re-baselined IN PLACE (2 changed status rows, order and row count unchanged) and
the two stale inventory rows the run named are removed, leaving **74 classified
rows: 0 fixable, 56 structural, 18 environmental** with a clean inventory check.
Iteration 559's two gains landed after the run, so HEAD expects **PASS 1,498 /
DIFF 72 / BUILDFAIL 311 / REFUSED 7,276**, with the two owed rows
(`test_exception_nonstring_message`, `test_call_plan_renderer_result`). Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No experiment note: this step
changed no emitter or runtime code.

### M3 iteration 559: Ruby's `Exception#message` IS `#to_s` (2 DIFF→PASS) (2026-11-03)

`test_exception_nonstring_message` differed on four lines: a class overriding
`to_s` (returning `:sym`, or `42`) must answer `message` with that SAME value,
because Ruby's `rb_exc_message` calls `to_s`; Crystal's `message` is the internal
field, so the emitted program answered the raise-time string ("TS"/"TI"). Routing
the `.message` READ at the call site was tried first and cannot fire: the existing
arm's global gate is off whenever ANY class defines `message` (this program's `TM`
does) and the receiver is typed `TY_EXCEPTION`, so the answering class is not
statically known. Landed per CLASS instead, next to iteration 547's synthesized
`to_s(io)`: an exception class that defines `to_s` but not `message` emits
`def message; to_s; end`, so both answer dynamically; a class defining `message`
keeps its own and one defining neither keeps the synthesized fallback. Manifest
delta is 5 programs, all re-run through the corpus harness: **2 DIFF→PASS**
(`test_exception_nonstring_message`, `test_call_plan_renderer_result`) and the
three held PASSes include iteration 547's and 518's canaries. Both inventory rows
are owed. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,498 / DIFF 72 (0 fixable, 4 rows owed) / EXITDIFF 2 / BUILDFAIL
311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-exception-message-is-to-s.md`.

### M3 iteration 558: a one-parameter pair block over a POLY receiver (latent divergence closed, no corpus move) (2026-11-03)

The residual measured in iteration 557: a ONE-parameter block over a Hash that
reaches the emitter through a POLY/UNKNOWN receiver kept the Crystal Tuple, so
Ruby's `[key, value]` rendering was wrong whenever the receiver's static kind was
not a hash. Crystal resolves the block parameter per INSTANTIATION, so a
run-time test suffices — probed with a Tuple, an Array and an Int instantiation
(and inside `map`): `x.is_a?(Tuple) ? [x[0], x[1]] : x` compiles for all three
and the impossible branch is pruned by `is_a?` narrowing. `cr_emit_block` now
emits exactly that for the same pair-yielding method list, gated to a
POLY/UNKNOWN receiver with ONE required parameter. Manifest delta is 22 programs;
all 22 were re-run through the corpus harness and give **ZERO transitions** (no
PASS lost, no new DIFF, no gain — those programs were already answering Ruby's
value or are non-PASS for other reasons), while the probe is byte-identical to
CRuby. A latent divergence closed with no corpus move, like iterations
513/522/527. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts
at HEAD unchanged: **PASS 1,496 / DIFF 74 (0 fixable, 2 rows owed) / EXITDIFF 2 /
BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-poly-pair-block-array.md`.

### M3 iteration 557: a one-parameter Hash block sees the pair Array (1 DIFF→PASS) (2026-11-03)

`test_issue_2873` differed on one line: `p h.map { |pair| pair.inspect }` answers
`["[\"x\", 1]", ...]` in CRuby because a Hash iterator yields ONE `[key, value]`
Array per step, while Crystal yields a `{key, value}` Tuple whose `inspect`
renders `{"x", 1}`. The emitter bound the single parameter straight to the Tuple;
the two-parameter form already auto-splats. In `cr_emit_block`, a block with
exactly ONE required parameter over a HASH receiver of a pair-yielding iterator
(`each`, `map`/`collect`, `select`/`filter`, `reject`, `each_pair`, `sort_by`,
`min_by`, `max_by`, `filter_map`) is now bound as a destructured Tuple and rebuilt
as the Array at the top of the body (`|__spk0, __spv1| ; pair = [__spk0,
__spv1]`); `splat`/`widen_block` keep their own paths and `each_value`/`each_key`
are excluded. Manifest delta is exactly one program, which goes **DIFF→PASS**
(byte-identical to CRuby), and the co-checked hash-block programs keep their
verdicts. Its inventory row is owed. Residual: a one-parameter block over a
POLY/unknown receiver (pair kind not static) keeps the old spelling. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,496 /
DIFF 74 (0 fixable, 2 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**.
Recorded in `experiments/2026-11-03-hash-single-param-pair-array.md`.

### M3 iteration 556: the builtin-class VALUE surface — measured and REVERTED (no change) (2026-11-03)

Frontier item (3), `.class` of a container value
(`test_root_constant_shadowed_by_module`), was measured twice and left at HEAD.
First, what the shape DOES: a probe (`def h = [1,2].class` / `p([1].class ==
Array)`) shows the WHOLE program is REFUSED at HEAD (`method 'class' is not in
the Crystal subset` on the comparison) — the `.class` name shim only answers in a
RENDER context, so this is a named refusal, not a silent divergence. Attempt 1
(container literals always take the shim) had a manifest delta of **ZERO
programs** and turned the refused comparison into a WRONG answer
(`sp_class_of_exc([1]) == Array` answers false where Ruby answers true).
Attempt 2 (exempt comparison operands) merely restored HEAD's refusal. Both were
reverted: the correct fix is the parked class-value model (every `.class` answers
an `SpClassName`, and a class constant compared against it is an `SpClassName`
too). The program also needs a class constant in a method's VALUE position
(`p(C.new().j())` renders `Int` for `Integer`), i.e. two seams of that one model.
No source change; gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).
Counts unchanged at HEAD: **PASS 1,495 / DIFF 75 (0 fixable, 1 row owed) /
EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-builtin-class-value-refused.md`.

### M3 iteration 555: run `20261103-134719` adopted (1,494 PASS) (2026-11-03)

The driver's delta run at the iteration-553 HEAD (`7105d9f7f`) is adopted:
**PASS 1,494 / DIFF 76 / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276** over 9,159
programs (9 emit-changed), with `crystal_corpus_gate.sh` reporting **PASS (1,490
PASS baselined, 0 regressions)**. Its 4 transitions are exactly iterations
549–553: `test_int_min_range_begin`, `test_class_in_collection`,
`test_issue_2884` and `test_issue_2966`, all DIFF→PASS. The baseline is
re-baselined IN PLACE (4 changed status rows, order and row count unchanged) and
the four stale inventory rows the run named are removed, leaving **76 classified
rows: 0 fixable, 56 structural, 20 environmental** with a clean inventory check.
Iteration 554's `rand` gain landed after the run, so HEAD expects **PASS 1,495 /
DIFF 75 / BUILDFAIL 311 / REFUSED 7,276**, with one owed row
(`test_issue_3221`). Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). No experiment note: this step changed no emitter or runtime code.

### M3 iteration 554: `rand` over an empty integer range answers nil (1 DIFF→PASS) (2026-11-03)

`test_issue_3221` lost its last two lines: `b = (5..2); p rand(b)` is nil in
CRuby, while Crystal raises `ArgumentError("Invalid range for rand: 5..2")`.
Measured first: CRuby answers nil for `rand(5..2)` and `rand(5...5)`, and 5/5/–2
for `rand(5..5)`, `rand(5...6)`, `rand(-3..-1)` — Crystal agrees on every
NON-empty shape. The `rand` arm now folds a statically EMPTY integer range to
`nil` when the argument is a Range literal, directly or through a local whose
only write is one (`cr_local_single_write_value`); a literal range has no side
effect to skip. Manifest delta is exactly one program, which goes
**DIFF→PASS** (byte-identical to CRuby), and two co-checked programs keep their
PASSes. Its inventory row is owed. The turn also re-checked iteration 553's
residual note: `x.is_a?(TrueClass)` is ALREADY folded (`(true == false)` is
emitted) and `test_bool_is_a_true_false` is a baselined PASS — the note was
wrong. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,495 / DIFF 75 (0 fixable, 5 rows owed) / EXITDIFF 2 / BUILDFAIL
311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-rand-empty-range.md`.

### M3 iteration 553: `TrueClass === x` / `FalseClass === x` are exact tests (1 DIFF→PASS) (2026-11-03)

`test_issue_2966` differed on one line: `p(TrueClass === f)` with `f = false`
answered true. The emitter maps BOTH `TrueClass` and `FalseClass` to Crystal's
`Bool`, so `TrueClass === x` reached Crystal as `Bool === x`, true for either
boolean. Measured first: `p(TrueClass === b)` (b = true) was already right by
coincidence, and Crystal's `Object#==` is defined across types (`5 == true` is
false, a `Int64 | Bool | Nil` union compares fine), so `x == true` /
`x == false` is faithful for any operand kind. The `===` arm now emits exactly
that for a `TrueClass`/`FalseClass` test (operand emitted once, nil answers false
as Ruby's `===` does). Manifest delta is exactly one program, which goes
**DIFF→PASS** (byte-identical to CRuby); three co-checked class-test programs keep
their verdicts. Its inventory row is owed. Residual: `x.is_a?(TrueClass)` takes
the same Bool fold and no corpus program uses it. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,494 / DIFF 76 (0
fixable, 4 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-trueclass-eqq-exact.md`.

### M3 iteration 552: `uniq` on objects that override only `==` keeps both (1 DIFF→PASS) (2026-11-03)

`test_issue_2884` differed on one line: `[Point.new(1), Point.new(1),
Point.new(2)].uniq` answers `[1, 1, 2]` in CRuby because `Object#eql?` is
IDENTITY for a class that overrides only `==`, while the emitter's
`sp_uniq_eql`/`sp_eql` dedupe compared with `==` and collapsed the pair. The
first attempt — making `sp_eql`'s fallback identity-based for Crystal
`Reference`s — was measured over all 26 programs whose emission changed and
REVERTED: three baselined PASSes went to DIFF (`test_issue_3040`,
`test_regexp_eql_hash_by_source`, `test_struct_value_equality`), because Crystal
`Regex` and the emitted Struct are `Reference`s too and a class that DOES define
`eql?` keeps its own answer. Landed instead at the CALL SITE: `uniq` on an ARRAY
LITERAL of `<UserClass>.new(...)` calls, all one class, where the class is not a
Struct/Data and defines no `eql?`, emits the gated `sp_uniq_ident` (dedupe by
`object_id`, Ruby's identity rule). Manifest delta is exactly that one program,
which goes **DIFF→PASS** (byte-identical to CRuby), and the three programs the
reverted change had broken are PASS again. Its inventory row is owed. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,493 /
DIFF 77 (0 fixable, 3 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**.
Recorded in `experiments/2026-11-03-uniq-identity-for-eq-only-class.md`.

### M3 iteration 551: run `20261103-125748` adopted (1,490 PASS) (2026-11-03)

The driver's delta run at the iteration-548 HEAD (`ce6cad0d9`) is adopted:
**PASS 1,490 / DIFF 80 / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276** over 9,159
programs (9,084 verdicts reused, 75 re-run), with `crystal_corpus_gate.sh`
reporting **PASS (1,485 PASS baselined, 0 regressions)**. Its 5 transitions are
exactly iterations 544–548: `test_with_index_enumerator` BUILDFAIL→PASS and four
DIFF→PASS (`test_enumerator_with_index_gc`, `test_dir_handle_objects`,
`test_exception_interpolated_user_to_s`, `test_class_named_like_builtin_module_path`).
The baseline is re-baselined IN PLACE (5 changed status rows, order and row count
unchanged) and the four stale inventory rows the run named are removed, leaving
**80 classified rows: 0 fixable, 60 structural, 20 environmental** with a clean
inventory check. Iterations 549 and 550 landed after the run, so HEAD expects
**PASS 1,492 / DIFF 78 / BUILDFAIL 311 / REFUSED 7,276**, with the two owed rows
(`test_int_min_range_begin`, `test_class_in_collection`). Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). No experiment note: this step changed no
emitter or runtime code.

### M3 iteration 550: a builtin class constant STORED IN a literal is a class value (1 DIFF→PASS) (2026-11-03)

`test_class_in_collection` differed on six lines: a class constant in a container
was spelled with Crystal's TYPE (`Int`, `Array(T)`, `Hash(SpValue, SpValue)`), so
the container held metaclasses that render Crystal's names, where Ruby prints
`Integer`/`Array`/`Hash`. Measured first: `{ "a" => String }` already rendered
"String" (Crystal's spelling is the same), so only the differently-spelled names
diverged — the fix is the STORED VALUE, not the render site.
`cr_is_builtin_class_name` adds the Ruby core CLASS names (a user class of the
same name wins), complementing `cr_core_class_name`, and a class constant that is
an ARRAY element or a hash VALUE (the parent map decides; a hash KEY is excluded
because a shim there would need Ruby's `Class#hash`/`#eql?`) is emitted as
`SpClassName.new("<Ruby name>")`. `SpClassName` is the existing class-value shim,
so storage, rendering and equality all keep Ruby's name. Manifest delta is
exactly one program, which goes **DIFF→PASS** (byte-identical to CRuby), and
three co-checked class-value programs keep their verdicts. Its inventory row is
owed. Residual: `test_root_constant_shadowed_by_module` keeps its DIFF on `.class`
of a CONTAINER VALUE (a raw Crystal `.class` renders `Hash(SpValue, SpValue)`) —
the next seam. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).
Counts at HEAD: **PASS 1,492 / DIFF 78 (0 fixable, 6 rows owed) / EXITDIFF 2 /
BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-builtin-class-value-in-literal.md`.

### M3 iteration 549: `String#[range]` is the nilable read (1 DIFF→PASS) (2026-11-03)

`test_int_min_range_begin` died with Crystal's `IndexError` at `p s[(m..)]`
(`s = "abcdef"`, `m = -2**63`): Ruby answers nil when a String slice's range
starts outside `[-len, len]`, and Crystal's `String#[]?` with a Range agrees on
all six probed shapes (`[-9..]`, `[9..]`, `[2..]`, `[-4..-2]`, `[2..7]`,
`[-9..-2]`), while `[]` raises. The emitter already widened the RANGE-index read
for ARRAY receivers under `nil_ok`; String receivers were excluded, so a
print-position String slice kept the raising form. The same rule now covers
`TY_STRING`/`TY_STRBUF` with a Range index (a nil-intolerant use keeps the
raising `[]`, the array rule's existing discipline). Manifest delta is 6
programs; all were re-run and the only transition is the target **DIFF→PASS**
(byte-identical to CRuby), 0 regressions (`test_string_index_multibyte_offsets`
keeps its own unrelated DIFF). Its inventory row is owed. The two remaining
class-rendering DIFFs were examined and need the parked builtin-class VALUE
surface (a class constant stored in a container), not a render rewrite. Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,491 / DIFF 79 (0 fixable, 5 rows owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED
7,276**. Recorded in `experiments/2026-11-03-string-range-nilable-read.md`.

### M3 iteration 548: `.class` on a BUILTIN module answers Module (1 DIFF→PASS) (2026-11-03)

`test_class_named_like_builtin_module_path` differed on one line:
`puts Comparable.class` answers Module in CRuby and Class in the emitted program.
A USER module already rendered Module (`comp_class_is_module` in the `.class`
arm), but a BUILTIN module constant fell through to
`sp_class_of_exc(Comparable)`, and `sp_ruby_class_name` reads
`Comparable.class.name`, which Crystal spells "Class" for a module's metaclass.
A `cr_builtin_module_name` table now answers `SpClassName.new("Module")` for the
names that are modules in BOTH languages — `Comparable`, `Enumerable`, `Math`,
`GC`, `Process`, `Signal` (each verified to compile in a value position) — with a
user class of the same name still winning (`comp_class_index` runs first). Names
that are Ruby modules but not Crystal identifiers (`Kernel`, `FileTest`,
`Marshal`, ...) are deliberately left out: they do not build in a value position
today, so answering Module there would be an unmeasured change. Manifest delta is
exactly that one program, which goes **DIFF→PASS** (byte-identical to CRuby); the
three co-checked class-rendering programs keep their verdicts. Its inventory row
is owed. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,490 / DIFF 80 (0 fixable, 4 rows owed) / EXITDIFF 2 / BUILDFAIL
311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-builtin-module-class.md`.

### M3 iteration 547: exception `to_s` reads the INTERNAL message (1 DIFF→PASS) (2026-11-03)

`test_exception_interpolated_user_to_s` differed on one line: a class that
overrides only `message` (`class G < StandardError; def message; "msg"; end`)
keeps Ruby's DEFAULT `to_s`, and `Exception#to_s` reads the exception's INTERNAL
message (nil → the receiver's class name), where Crystal's `Exception#to_s(io)`
dispatches to the overridable `message` and printed "msg". A user exception class
whose EMITTED superclass is the builtin exception base
(`cr_emitted_parent < 0 && cr_exception_superclass != NULL`) and that has no
`to_s` of its own now gets a synthesized `to_s(io)` reading `@message` directly
and falling back to `sp_ruby_class_name(self)` on nil (`nil?`, not `empty?`, so
an explicit `""` stays empty). Subclasses inherit it and the fallback name is the
receiver's. Manifest delta is 39 programs (every emitted user exception class
without its own `to_s`); all 39 were re-run through the corpus harness and the
only transition is the target **DIFF→PASS** (byte-identical to CRuby), with 0
regressions. Its inventory row is owed. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,489 / DIFF 81 (0 fixable, 3 rows
owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-exception-to-s-internal-message.md`.

### M3 iteration 546: `Dir#entries` / `Dir#children` rewind first (1 DIFF→PASS) (2026-11-03)

`test_dir_handle_objects` differed on one line: after `d2.each_child { }`,
`d2.entries` answers `[]` where CRuby answers the whole listing. Measured both
ways (CRuby and Crystal on the same script): Ruby's `Dir#entries`/`#children`
REWIND the handle before reading (the listing is complete even at EOF and the
position ends at EOF), while Crystal's read from the CURRENT position and answer
nothing after an `each`; Ruby's `Dir#each`/`#read` keep the current position and
are untouched. An arm for `entries`/`children` on a `TY_DIR` receiver now
evaluates the handle once into a temp and rewinds first
(`(begin; __spdirN = <recv>; __spdirN.rewind; __spdirN.entries; end)`). Manifest
delta is exactly that one program, which goes **DIFF→PASS** and is byte-identical
to CRuby; its inventory row is owed to the next adoption (with iteration 544's
`test_enumerator_with_index_gc`). Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,488 / DIFF 82 (0 fixable, 2 rows
owed) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,276**. Recorded in
`experiments/2026-11-03-dir-entries-rewind.md`.

### M3 iteration 545: run `20261103-110723` adopted (1,485 PASS) (2026-11-03)

The driver's full run at the iteration-543 HEAD (`212f3b06b`, started one minute
after that commit) is adopted: **PASS 1,485 / DIFF 84 / EXITDIFF 2 / BUILDFAIL
312 / REFUSED 7,276** over 9,159 programs, with `crystal_corpus_gate.sh`
reporting **PASS (1,475 PASS baselined, 0 regressions)** against the previous
1,475 baseline. Its 14 transitions are exactly iterations 534–543: nine gains
(BUILDFAIL→PASS: `test_handle_nil_equality`, `test_hash_store_through_widened_param`,
`test_io_pipe_sync_write`, `test_rescue_arms_share_a_name`; REFUSED→PASS:
`test_hash_key_mutate_rehash`, `test_index_op_write_int_operand_float_elem`,
`test_reader_read_only_no_copy`, `test_self_new_pins_its_own_class`,
`test_setbyte_handle_in_place`; DIFF→PASS: `test_poly_enumerator_size`) plus four
REFUSED→BUILDFAIL exposures from the `setbyte` rung
(`test_embedded_nul_promoted_handle`, `test_hash_one_class_values_param`,
`test_invalid_utf8_split_one_and_setbyte`,
`test_update_typed_and_boxed_param_sources`). The baseline is re-baselined IN
PLACE (14 changed status rows, order and row count unchanged) and the stale
`test_poly_enumerator_size` inventory row is removed, leaving **84 classified
rows: 0 fixable, 63 structural, 21 environmental**. Iteration 544's two gains
landed after the run, so HEAD expects **PASS 1,487 / DIFF 83 / BUILDFAIL 311 /
REFUSED 7,276**, with `test_enumerator_with_index_gc`'s row owed to the next
adoption. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). No
experiment note: this step changed no emitter or runtime code.

### M3 iteration 544: the pair-Enumerator family — Int64 index, materialized value, eager map (2 PASS) (2026-11-03)

Three measured pieces close the blockless pair-`Enumerator` family.
(1) Crystal's `*_with_index` yields its index as **Int32** while Ruby's index is
an Integer and the analyzer types the block parameter `TY_INT`; the mismatch
shows wherever the Crystal type is inferred (`a << [x, i]` into a pinned
`Array(Array(Int64))` becomes `Array(Int32 | Int64)` and hits `sp_store_any`).
`cr_emit_block` now binds the second parameter of a 2-parameter
`each_with_index`/`with_index` block as `__spwiN` and opens the body with
`i = __spwiN.to_i64` — 35 programs re-emitted, and a corpus run over exactly
those programs against the adopted baseline gives **0 transitions**.
(2) A blockless pair chain in VALUE position that is not another call's receiver
(checked with `g->parent`) is Ruby's MATERIALIZED `Enumerator`
(`Enumerator.new(arr.each_with_index(off).map { |x, i| [x, i.to_i64] }.to_a)`):
`size` is the pair count and `peek`/`rewind` exist. Chains (`.to_a`, `.map { }`)
keep the lazy spelling, because a Tuple auto-splats in a later block.
(3) `Enumerator#map` is EAGER: a `map`/`collect` block on a blockless pair chain
now emits the chain, the block and `.to_a`, so the printed answer is an Array of
pairs rather than the iterator object. Measured over every changed program (37
programs): `test_with_index_enumerator` **BUILDFAIL→PASS** and
`test_enumerator_with_index_gc` **DIFF→PASS**, 0 regressions. Both inventory rows
are owed. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at
HEAD: **PASS 1,487 / DIFF 83 (0 fixable, 2 rows owed) / EXITDIFF 2 / BUILDFAIL
313 / REFUSED 7,274**. Recorded in
`experiments/2026-11-03-pair-enumerator-family.md`.

### M3 iteration 543: `Enumerator#size` counts the whole collection (1 DIFF→PASS) (2026-11-03)

`test_poly_enumerator_size` differed on one line: `f = [1,2,3].each` then
`f.size` is 2 after one `next` in the emitted program (Crystal's lazy
`Iterator#size` counts what is LEFT) where CRuby answers 3 (Ruby's
`Enumerator#size` is the collection's size at any point of the walk; the
`each_slice` enumerator in the same file, a materialized runtime `Enumerator(T)`,
already agreed). A `size`/`length` arm now traces the receiver: a LOCAL whose
single write in scope is a blockless `each` (`cr_local_single_write_value`)
answers the SOURCE collection's size, and the source must be side-effect free
(a single-write local, an ivar read, an array literal or a constant) because it
is re-evaluated; Range/String receivers stay out. Manifest delta is exactly that
one program, which goes **DIFF→PASS** and is byte-identical to CRuby; its
inventory row is owed to the next adoption. Two neighbouring attempts were
measured and reverted: materializing the blockless pair Enumerator (it works,
but `test_with_index_enumerator` then fails on a PRE-EXISTING block-index typing
bug — Crystal's `each_with_index` index is `Int32` while the analyzer types it
`Integer`, so `a << [x, i]` into a pinned `Array(Array(Int64))` hits
`sp_store_any`, reproduced without the change), and the SpStr call-site marking
fixpoint (no measured program needs it). The fresh build-fail survey over all 306
baselined BUILDFAILs at this HEAD reports 305 (iteration 538's program is PASS
now) with no cluster larger than 2. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,485 / DIFF 84 (0 fixable, 1 row
owed) / EXITDIFF 2 / BUILDFAIL 314 / REFUSED 7,274**. Recorded in
`experiments/2026-11-03-enumerator-size-whole-collection.md`.

### M3 iteration 542: a reader of a mutable-string ivar marks a String parameter (1 REFUSED→PASS) (2026-11-03)

Iteration 539's third `setbyte` exposure, `test_self_new_pins_its_own_class`,
failed on `Ctx.new(h.buf, 1, 2)`: `Ctx#initialize(buf : String)` while the
argument is `String | SpStr`. Copying at the call site would be wrong — Ruby
keeps the live handle, and the program asserts it (`w.poke(0, 66)` is then
visible through `ctx.peek(0)`) — so the parameter has to carry the union. The
parameter marking (`cr_scan_spstr_params` via `cr_scan_is_spstr`) knew `+@`,
`dup`, `+`, `String.new` and `spstr_returns`, but not a READER of a
mutable-string ivar; the emission-time twin it could reuse reads `spstr_ivars`,
which the scan fills after its call-site walk. Landed a scan-time pair instead
of reordering: `cr_scan_ivar_written_spstr` walks the ivar's own write nodes in
the receiver's class chain (so the forwarding constructor `@buf = buf` is
answered from the call-site walk's source order) and
`cr_scan_call_returns_spstr_ivar` accepts a declared reader or a hand-written
single-ivar body. Measured: the parameter and ivar become `String | SpStr`, the
program BUILDS and is byte-identical to CRuby, the manifest delta is exactly
that one program (**REFUSED→PASS**), and four co-checked `SpStr` programs hold.
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,484 / DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 314 / REFUSED
7,274**. Recorded in
`experiments/2026-11-03-spstr-reader-param-marking.md`.

### M3 iteration 541: `**=` on a Float element carrier (1 REFUSED→PASS) (2026-11-03)

`test_index_op_write_int_operand_float_elem` was refused at `@v[2] **= d` on an
`Array(Float64)` field (a concrete carrier and a single index, but `**` was
outside the compound-assignment operator list). Two neighbouring items were
MEASURED and rejected first: (1) the `Packed` rename plus `bytes` on a
`String | SpStr` receiver turns `test_embedded_nul_promoted_handle` from BUILDFAIL
into a DIFF (its `"\0" * 8` is a plain immutable String, so the receiver reaches
the generic SpStr arm and no-ops — the parked immutable-String mutability model),
so both pieces were reverted; (2) the rest of the `index_op_write` bucket
(`test_issue_3168` et al.) has a receiver the analyzer types **TY_POLY**
(instrumented), i.e. the boxed-container rung. Landed: the operator list gains
`**` ONLY for a `TY_FLOAT_ARRAY` receiver — Ruby's `Float#**` and Crystal's are
the same double-precision power — while an INTEGER carrier keeps the refusal
(`1 << 63` / `2 ** 64` are Bignums in Ruby and wrap or raise in Crystal's Int64).
Measured through the corpus harness: **REFUSED→PASS**
(`test_index_op_write_int_operand_float_elem`), the two co-checked shape siblings
hold (`index_opassign_fused`, `issue_3168` still REFUSED), and the manifest delta
is exactly that one program. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Counts at HEAD: **PASS 1,483 / DIFF 85 (0 fixable) / EXITDIFF 2 /
BUILDFAIL 314 / REFUSED 7,275**. Recorded in
`experiments/2026-11-03-float-index-pow-assign.md`.

### M3 iteration 540: a mutable String hash key is passed by value (1 REFUSED→PASS) (2026-11-03)

Iteration 539's `setbyte` rung exposed `test_hash_key_mutate_rehash` as
`expected argument #1 to 'Hash(String, Int64)#[]=' to be String, not SpStr`. The
program is exactly Ruby's hash-key rule: `Hash#[]=` duplicates and freezes a
String key and every lookup compares by CONTENT, so a key mutated afterwards
(`s.setbyte(0, 66)`) is stored as the SNAPSHOT taken at the store — the emitted
`Hash(String, Int64)` simply rejects the `SpStr` handle. Hand-patching the
emitted `.cr` to `h[(s).to_s]` / `h[(s).to_s] = 9` (and the same for the later
`replace` key) was measured first: it builds and its stdout/exit status are
byte-identical to CRuby. `cr_str_keyed_hash(TyKind)` now names the kinds spelled
`Hash(String, V)` (`TY_STR_INT_HASH`, `TY_STR_STR_HASH`, `TY_STR_POLY_HASH`) and
the index READ and STORE sites pass a definite `SpStr` key by value; the boxed
`box_key` spellings are untouched. Manifest delta is exactly one program, which
goes **REFUSED→PASS** (`test_hash_key_mutate_rehash`); the four co-checked
programs keep their statuses. The same conversion for `fetch`/`key?`/`delete`/
`include?`/`dig` is measured as not a corpus gain today and stays untouched.
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,482 / DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 314 / REFUSED
7,276**. Recorded in
`experiments/2026-11-03-hash-key-mutable-string-snapshot.md`.

### M3 iteration 539: `String#setbyte` on the mutable-String model (2 REFUSED→PASS) (2026-11-03)

The verbatim sole-obstacle survey at HEAD found `method 'setbyte' is not in the
Crystal subset` as a 10-program sole-obstacle bucket, and every program in the
whole 15-program `setbyte` family is a mutable-String (`SpStr`) program.
`setbyte` was already listed as a String mutator in `cr_local_mutated_string`, so
the receiver side of the model already existed; only the translation was missing.
Ruby's rules were measured first: `setbyte(i, v)` writes `v`'s LOW BYTE, answers
the ARGUMENT (not the byte, and a Float stays a Float), counts a negative index
from the end, raises `IndexError` naming the ORIGINAL index, and sizes the
receiver by its byte LENGTH (a NUL-prefixed buffer keeps its stored length). A
narrow gate (definite `SpStr` only) was measured first and gave **0 PASS**: most
receivers are typed `String | SpStr` (an ivar read, an `attr_reader` result, an
`Array#pack` result, a `+` result). The landed form is a gated
`sp_str_setbyte(s : SpStr, …)` (seek in the `SpStr`'s `IO::Memory`, write one
byte, restore the position) plus a generic overload that writes when the runtime
value `is_a?(SpStr)` — the same defensive arm `sp_mut_shovel`/`sp_mut_concat`
already have — and `cr_local_write_is_spstr_reader`, which follows a local whose
SINGLE write is a call that may answer the mutable handle (`b = h.buf`).
Manifest delta is exactly six programs (all REFUSED at the baseline): **2
REFUSED→PASS** (`test_reader_read_only_no_copy`, `test_setbyte_handle_in_place`)
and 4 REFUSED→BUILDFAIL exposures that move to their next seam. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,481 /
DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 314 / REFUSED 7,277**. The 9
remaining `setbyte` refusals have a plain immutable String receiver (a literal, a
`+`/`pack` result, a multi-write local) — the parked immutable-String mutability
model, not a second seam. Recorded in
`experiments/2026-11-03-setbyte-mutable-string.md`.

### M3 iteration 538: a rescue variable shared by two clauses asserts at its message read (1 BUILDFAIL→PASS) (2026-11-03)

`test_rescue_arms_share_a_name`: two rescue clauses binding the SAME name share
one Crystal local, which Crystal types `T?` (an arm need not assign it), so the
emitted `(e).message` did not compile. The emitter cannot see that nilability (the
analyzer says TY_EXCEPTION and the local is not in `nilable_locals`), so
`cr_emit_rescue` now records the clause names bound by more than one clause of the
same chain (`g->dup_rescue`), and the exception `message`/`to_s` arm asserts
(`.not_nil!`) exactly for those — the arm that runs HAS bound the variable, so the
assert is exact. Manifest delta is exactly that one program; over all 93
`*rescue*` programs: **1 BUILDFAIL→PASS, 0 regressions**. Note: the driver's run
`20261103-000556` is CORRUPTED (`results.txt`, `corpus-gate.txt`, `delta-run.log`
and `meta.tsv` all 0 bytes after a server restart, though `COMPLETE` exists and the
driver log records PASS 1,478 / BUILDFAIL 311 / DIFF 85 / EXITDIFF 2 / REFUSED
7,283); it is not adopted and the next driver run must re-produce a usable
`results.txt`. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts
at HEAD: **PASS 1,479 / DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 310 / REFUSED
7,283**. Recorded in
`experiments/2026-11-03-shared-rescue-var-message-assert.md`.

### M3 iteration 537: the array twin of the widened-parameter call site — measured and REVERTED (no change) (2026-11-03)

The array half of iteration 534's rung (`Array(Int64)#push given String`). The
call-site scan was extended to `TY_POLY_ARRAY` parameters whose callee body
pushes into them: the argument literal emits `[sp_box(e), …]` and a
literal-backed local joins `poly_arrays`. Manifest delta 2 programs and **both
stay BUILDFAIL** — instrumenting the parameter shows `f(o) = o.push("Z")` has two
call sites with different array kinds, so it collapses to the poly SCALAR
(`ptype=poly`), where (a) the scan's gate skips it and (b) even a boxed argument
would not compile because the body's `o.push("Z")` is emitted raw. Only
single-kind parameters box, and none makes its program pass. Reverted; this is the
same model blocker as the hash family (one emitted spelling per widened
parameter), now recorded with its measured array side in `BLOCKERS.md`. No source
change, tree at HEAD, gate green (`JOBS=12`). Counts unchanged: **PASS 1,478 /
DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,283**.

### M3 iteration 536: IO readiness — `wait_readable`, `IO.select`, and the pipe-tuple receiver (2 BUILDFAIL→PASS) (2026-11-02)

`test_handle_nil_equality` failed on `r.wait_readable(0)` and
`test_io_pipe_sync_write` on `IO.select([r], nil, nil, 0)`: Ruby's `io/wait` API,
which Crystal has no binding for on a plain descriptor. Measured first: Crystal's
`LibC` does not bind `poll`, and the bound `select(2)` path with a hand-built
`FdSet` returned 0 on a pipe that already held a byte (silently never readable),
while a hand-written `poll(2)` binding (reopening `lib LibC` with a 8-byte
`PollFd`) answers POLLIN exactly like CRuby. The landed pieces, all conditional:
the poll binding and `sp_io_readable`/`sp_io_wait_readable`/`sp_io_select`
(`uses_io_wait`); the `wait_readable` and `IO.select(reads, nil, nil, t)` arms;
`cr_value_maybe_nil` + a `nilable_locals` pin for their results (the analyzer
types them UNKNOWN, which the general rule excludes); `eql?`/`equal?` on a
NILABLE receiver through `sp_eql`/`sp_ident`; and `cr_recv_is_io_pipe_element`
for `pair = IO.pipe; w = pair[1]`, whose `sync`/`write` take the existing IO arms.
A BROADER `write` arm was measured first and broke
`test_share_strings_class_value_builtin_io` (a block parameter over a mixed list
where the user classes have their own `write`), so the predicate is the
pipe-tuple shape only.

Manifest delta 5 programs: the two targets BUILDFAIL→**PASS** and three whose
verdicts hold. Over all 828 IO-named corpus programs only
`test_io_pipe_sync_write` moved, no regressions. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,478 / DIFF 85 (0
fixable) / EXITDIFF 2 / BUILDFAIL 311 / REFUSED 7,283**. Recorded in
`experiments/2026-11-02-io-readiness-wait-readable-select.md`.

### M3 iteration 535: the boxed-hash single spelling — measured and REVERTED (no change) (2026-11-02)

Iteration 534's lifted refusal left two programs as BUILDFAILs. Three findings,
each measured on `test/hash_one_class_values_param`, and the change reverted:

1. Their hash parameter is `TY_POLY` — the poly SCALAR a parameter collapses to
   when its call sites disagree (a boxed `{}` and a concrete literal) — not
   `TY_POLY_POLY_HASH`, which is why 534's call-site scan skipped it. Extending
   the scan to `TY_POLY` makes the program BUILD where it was a BUILDFAIL, but it
   then crashes at run time: `n = env["n"]` is an `SpValue` for the boxed
   instantiation while `sp_add_any(n, 1_i64)` matches only the generic `(x, y)`
   overload and raises `TypeError` where Ruby answers 8.
2. Boxing the operand fixes that instantiation and breaks the other: the callee
   body is emitted ONCE and monomorphized per call site, so for a concrete call
   site `n` is `Int64` and `sp_add_any(Int64, SpValue)` again hits the generic.
   A union receiver must keep its raw operand (that runtime dispatch is what makes
   Ruby's per-kind answer work), so the two cases cannot share a spelling.
3. The natural honest refusal ("a boxed value stored into a Hash whose typed kinds
   cannot hold it") cannot fire: the value node is not an SpValue expression — the
   emitter boxes it because ANOTHER call site's carrier is boxed.

The unblock is one emitted spelling per poly-hash parameter (annotate
`Hash(SpValue, SpValue)` and box every call site: the parked boxed-container
model); `BLOCKERS.md` gains that row. No source change, tree at HEAD, gate green
(`JOBS=12`). Counts unchanged: **PASS 1,476 / DIFF 85 (0 fixable) / EXITDIFF 2 /
BUILDFAIL 313 / REFUSED 7,283**.

### M3 iteration 534: the caller's hash takes the boxed spelling from the callee's store (1 BUILDFAIL→PASS) (2026-11-02)

The rung iteration 532's refusal exposed. Instrumenting the parameter showed the
analyzer cannot separate the two shapes by its own evidence (`def st(z) =
(z["k"] = "v"; z)` and `def poly_poly(h) = h.to_a` both reach `TY_POLY_POLY_HASH`
with `push_widened` clear): the discriminating fact is the callee BODY. So
`cr_scan_hash_arg_boxing` walks every call, resolves the callee, and for an
argument whose parameter is `TY_POLY_POLY_HASH` AND is stored into by the callee
(`cr_callee_stores_into_param`: a `[]=` on that parameter in the callee's scopes)
marks the argument's boxed spelling: a non-empty hash literal (through
parentheses/sequences) joins `hash_box_lits`; a local whose every write is such a
literal joins `hash_box_locals` and the `poly_hashes` pin (so its stores box the
key/value and its index reads box the key — the empty-`{}` pin's policy). The
literal arm emits `{ sp_box(k) => sp_box(v), … }`; the value is the caller's hash
object, so the callee's stores stay visible (a copy would break that, iteration
170). Iteration 532's refusal is REMOVED — its premise no longer holds.

Manifest delta 5 programs. Over all 587 hash-named corpus programs: **1
BUILDFAIL→PASS** (`test_hash_store_through_widened_param`) and 2
REFUSED→BUILDFAIL — the two programs 532 refused, which are now boxed and fail at
their real next seam, so the old refusal would be a false statement. No PASS
regression. The method-answer / mixed-write arguments of the family cannot be
boxed here (a method's return spelling is its own decision) and stay BUILDFAILs.
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD:
**PASS 1,476 / DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 313 / REFUSED
7,283**. Recorded in
`experiments/2026-11-02-caller-hash-boxed-from-store-evidence.md`.

### M3 iteration 533: run `20261102-230352` adopted (1,475 PASS) (2026-11-02)

The driver's full run at the iteration-532 HEAD is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,475 / DIFF 85
/ EXITDIFF 2 / BUILDFAIL 312 / BUILDTIMEOUT 0 / REFUSED 7,285** over 9,159
programs, `crystal_corpus_gate.sh` reporting PASS (1,475 baselined, 0
regressions) and `crystal_diff_inventory.sh` a clean ledger (85/85 DIFFs: 0
fixable, 64 structural, 21 environmental, 0 rows owed). Its nine transitions are
exactly iterations 525 and 528–532: the three class-body REFUSED→PASS of 525, the
`test_array_pad_through_sequence_receiver` DIFF→PASS of 528, the
`test_catch_throw_string_value` and `test_else_runs_ensure` BUILDFAIL→PASS of 529
and 530, the `test_exception_subclass_result_slot` BUILDFAIL→PASS of 531, and the
two BUILDFAIL→REFUSED of the typed-Hash argument rung at 532. The baseline diff is
those nine status rows only (9,159 rows, order preserved), and the
`test_array_pad_through_sequence_receiver` inventory row — stale since 528 — is
removed here. Gate green (`JOBS=12`). Next item: the boxed-spelling rung the 532
refusal exposes, bounded by that iteration's 35-program experiment.

### M3 iteration 532: a typed Hash argument to a widened parameter is refused by name (2 BUILDFAIL→REFUSED) (2026-11-02)

The typed-container store family (`expected argument #N to 'Hash(…)#[]=' to be
…`, ~12 programs). Measured first: `p st({})` already works (an empty literal at
a widened slot is emitted `Hash(SpValue, SpValue).new`), while `p st({a: 1})`,
`h = {a: 1}; p st(h)`, the sequence form and the method-answer form all fail, even
though the analyzer types the literal AND the local `TY_POLY_POLY_HASH` — the
emitter's non-empty literal arm keeps the literal's own key/value types. A
candidate fix (box every poly-typed non-empty literal) was built and MEASURED:
35 programs change and it answers +3 PASS / 7 PASS→BUILDFAIL / 2 PASS→DIFF, since
the analyzer marks many literals poly for reasons a widened slot never sees
(`{1 => 2, "a" => "b"}`, `Hash#to_a`, `==`, regexp keys). Reverted.

The interim honest step is a named refusal in `cr_emit_arg1`, fired only when the
callee parameter is `TY_POLY_POLY_HASH` AND carries `push_widened` (the flag set
when a store THROUGH the parameter could not fit its variant) AND the argument is
a non-empty hash literal / a local whose only writes are such literals and is not
a pinned boxed slot — the shapes whose emitted spelling is a concrete
`Hash(K, V)`. Manifest delta exactly two programs, both baselined BUILDFAIL
(`test_hash_one_class_values_param`,
`test_update_typed_and_boxed_param_sources`); re-measured over all 587
hash-named corpus programs: **2 BUILDFAIL→REFUSED, 0 regressions**. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS 1,475 /
DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 312 / REFUSED 7,285**. Recorded in
`experiments/2026-11-02-typed-hash-arg-widened-param-refusal.md`.

### M3 iteration 531: a StopIteration subclass attaches to the synthetic class (1 BUILDFAIL→PASS) (2026-11-02)

`test_exception_subclass_result_slot` (`class BoundedStop < StopIteration`, then
`e.result`) was picked from the survey's singleton tail after measuring that
iteration 530's ensure-return residual gates are unreachable in the corpus (the
run's build logs name exactly one program for `can't return from ensure`, and it
is now PASS). Two misses: a user class with a BUILTIN Ruby parent was emitted
`< Exception` even when the backend defines that parent itself (the runtime's
synthetic `StopIteration` from the Enumerator shim), losing both the
`rescue StopIteration` relationship and the parent's accessors; and the synthetic
class had no `result`.

`cr_exception_superclass` now spells `< StopIteration` when the class's Ruby
parent is that one name (every other builtin parent keeps `Exception`, the base
carrying the message constructor), and a `uses_stop_iter_result` pre-pass emits a
CONDITIONAL reopen with Ruby's `getter result : SpValue?` and an
`initialize(msg = "iteration reached an end", @result = nil)` the subclass's
`super("stop")` reaches. A conditional block, not a `src/crystal_runtime.h` edit,
so no other program's runtime text moves.

The program prints CRuby's two lines exactly. Manifest delta exactly one program;
an 18-program exception-subclass / `.result` subset re-measured **1
BUILDFAIL→PASS, 0 regressions**. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,475 / DIFF 85 (0 fixable) /
EXITDIFF 2 / BUILDFAIL 314 / REFUSED 7,283**. Recorded in
`experiments/2026-11-02-stopiteration-subclass-result.md`.

### M3 iteration 530: `return` inside `ensure` (1 BUILDFAIL→PASS), and Crystal's else+ensure bug (2026-11-02)

`test_else_runs_ensure` — the program that exercises every begin/rescue/else/
ensure combination — built up to `can't return from ensure`. Two Crystal 1.21
facts were measured first (probes in the experiment note): raising from an ensure
DOES replace an exception raised by the begin BODY, but (a) it is DISCARDED when
the same begin's `else` raised, and (b) worse, **Crystal does not run the ensure
at all when the same begin's else raises** (`begin 1 rescue; else raise "x" end
ensure puts "e" end` prints nothing where Ruby prints `e`).

So the emitter now gives the ensure a begin of its own whenever the clause set
has both an `else` and an `ensure` (`W` holds the ensure, `I` is the body with
its rescue/else), which turns the else's exception into an ordinary body
exception of `W` — the case Crystal handles correctly. On top of that, a
`return` in the ensure is rewritten as `raise SpEnsureReturn.new(<boxed value>)`
and the whole thing is wrapped in a `C` level whose `rescue __sp_er :
SpEnsureReturn` answers the value; the raise also stops the rest of the ensure
body, as Ruby's return does. Gates: the rewrite applies only when every
same-scope return in that ensure carries a value a scalar unbox can spell and
they agree (`cr_ensure_returns_ok`); otherwise the program keeps today's build
error. The class is emitted behind `uses_ensure_return`, and a Symbol value is
unboxed by cast (Crystal 1.21 has no `String#to_sym`, so the old `sp_unbox_sym`
string arm was dead code).

The program's last line also exposed a separate nil-boundary bug: `p value, $!`
asserted `.not_nil!` on `$!` for the SECOND and later print arguments (that call
shape does not go through the p/puts `nil_ok` path). A print-argument position is
now nil-tolerant by itself, which is what Ruby prints (`nil`).

Manifest delta is exactly four programs: the canary (BUILDFAIL→**PASS**) and
`test_begin_else_value`, `test_begin_rescue_else_clause`,
`test_rescue_return_with_ensure` (all baselined PASS, all still PASS). A
176-program targeted subset (`*begin*`, `*ensure*`, `*rescue*`) re-measured
**1 BUILDFAIL→PASS, 0 regressions**. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,474 / DIFF 85 (0 fixable) /
EXITDIFF 2 / BUILDFAIL 315 / REFUSED 7,283**. Recorded in
`experiments/2026-11-02-return-inside-ensure.md`.

### M3 iteration 529: `sum` on a boxed catch value (1 BUILDFAIL→PASS) (2026-11-02)

The last open seam of the `catch`/`throw` rung (iteration 171) except the
`return`-inside-`ensure` transform: `n = catch(:num) { throw :num, [1, 2, 3] }`
then `n.sum`. `sp_catch` answers a boxed `SpValue` whatever was thrown, and the
catch arm unboxes only the scalar kinds (`cr_unbox_fn` has no Array spelling), so
`n` is an `SpValue` at run time while the analyzer types it `Array(Int64)` — the
emitted `n.sum()` was invalid Crystal.

Two pieces, each gated so no other program's emission moves:

1. the local-write wedge pins a `catch(...)` destination whose analyzer type has
   no scalar unbox into `g->catch_boxed` (scope-keyed, user-`catch` excluded), and
   the `sum` arm treats such a receiver as a boxed carrier;
2. a `uses_sum_boxed_any`-gated `sp_sum_boxed(v : SpValue)` overload opens the box
   and folds through the existing `sp_add_any`, starting from Ruby's Integer 0 —
   so an empty array answers 0, a Float element promotes, and a non-numeric
   element raises Ruby's `TypeError` text (a nil raw included). The Hash arm
   folds `[k, v]` pairs, which is exactly the non-coercible pair `Hash#sum`
   raises on, and an empty Hash answers 0.

The canary prints CRuby's output byte-identically. Manifest delta is exactly that
one program (the overload's block is behind its own switch, so the programs that
already emit `sp_sum_boxed` keep byte-identical emission). Re-measured over the
63-program `*catch*`/`*sum*` subset: **1 BUILDFAIL→PASS, 0 regressions**. Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts at HEAD: **PASS
1,473 / DIFF 85 (0 fixable) / EXITDIFF 2 / BUILDFAIL 316 / REFUSED 7,283**, so the
`catch` family is 7 PASS / 1 BUILDFAIL (`test_else_runs_ensure`, the parked
`return`-inside-`ensure` transform). Recorded in
`experiments/2026-11-02-sum-on-a-boxed-catch-value.md`.

### M3 iteration 528: the nil-gap widening reaches computed indices, `<<` chains and ivars (1 DIFF→PASS, M2 `fixable` row closed) (2026-11-02)

Iteration 527 closed only the literal-index half of the M2 `fixable` row
`test_array_pad_through_sequence_receiver`; the program still raised, because
each of its remaining stores hit a different gap. Five pieces land together:

1. **A COMPUTED integer index counts as a hole.** The scan accepted only an
   `IntegerNode` index, so `i = 4 + ARGV.size; (lg(:a1); a)[i] = 7` stayed
   `Array(Int64)` and raised. A computed index may land past the end, where Ruby
   pads, so an index the analyzer types `TY_INT` now widens the element type; an
   in-range store writes the same slot, so the widening is neutral there. The
   read-safety walk still decides whether the widening is admissible.
2. **A sequence grown by `<<`/`push` answers the array.** `((lg(:e1); e) << 2)[i]
   = 6` stores into `e` in both languages, so `cr_seq_local_read` climbs the call
   and `cr_gap_read_ok` climbs it on the way out to the `[]=`.
3. **A lone-statement parentheses body** (Prism leaves `(c)`'s body as the
   expression, not a StatementsNode) is read the same way: `cr_body_value` gives
   the value of either shape, and one helper (`cr_store_seq_value`) now answers
   both the store scan's and the read walk's question.
4. **Dead nodes are ignored.** The analyzer rewrites a parenthesised store
   receiver to its inner expression and leaves the old subtree in the node table;
   its reads are still found by a whole-table name scan but can never be emitted,
   so their shape gated the widening. `cr_node_live` (the ancestor chain must
   reach the ProgramNode) skips them.
5. **The ivar gap model.** `@a = [1]` in `initialize` + a store past the end (or
   at a computed index) through `@a` / `(log << 1; @a)` now declares
   `@a : Array(T?)` and emits the initialize literal `[...] of T?`. It is gated
   hard: one write only (a second would hand a narrow `Array(T)` to the widened
   slot), the write must be a literal in `initialize`, the slot must be
   top-level-owned (not inherited, not a struct/Data member, not an SpStr array,
   not an empty-literal pin), and every read of it in the class must tolerate nil
   — which needed one new read arm: the value of a method body is Ruby's implicit
   return, so it is as nil-tolerant as an explicit `return a`. The store goes
   through `sp_arr_gap_store`, whose helper gains an `Int32` index overload
   (Crystal's `size` is Int32, Ruby's analyzer says Int64).

Measured over the 10-program manifest delta: **1 DIFF→PASS**
(`test_array_pad_through_sequence_receiver`) and 9 emission-only changes, all of
which keep their verdict — six baselined PASSes (`test_array_gap_is_nil`,
`test_array_index_gap`, `test_int_array_bracket_assign_expr`,
`test_int_array_foreign_values`, `test_user_eq_on_nil_slot`,
`test_zip_block_nil_elem`) still PASS, and three baselined BUILDFAILs
(`test_map_bang_nil_elem`, `test_nil_narrowing_flag_window`,
`test_tail_iter_receiver_more`) stay BUILDFAIL on their own first errors. That
subset is the review of the manifest diff. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Counts at HEAD: **PASS 1,472 / DIFF 85 (0 fixable) /
EXITDIFF 2 / BUILDFAIL 317 / REFUSED 7,283**. The inventory row for the program
is now stale and must be removed at the next adoption. Recorded in
`experiments/2026-11-02-nil-gap-computed-index-and-ivar.md`.

### M3 iteration 527: a gap store through a parenthesised sequence receiver (no corpus move) (2026-11-02)

Part (1) of the M2 `fixable` row `test_array_pad_through_sequence_receiver`: a
store whose receiver is a parenthesised SEQUENCE (`(log << 1; a)[i] = v`) was not
seen by the nil-gap pre-pass, so `a` stayed `Array(Int64)` and the emitted store
raised Crystal's IndexError where Ruby pads with nils (a silent divergence, the
refusal path never involved). Keyed on a new `cr_seq_local_read` (the local read
that a parenthesised sequence's VALUE is), `cr_scan_gap_arrays` now looks through
the sequence, `cr_recv_gap_array` answers for such a receiver (emitting
`sp_arr_gap_store(<sequence>, i, v)` with the sequence evaluated once), and
`cr_gap_read_ok` accepts the sequence's value read. The probe prints
`[1, nil, nil, 5]`, exactly CRuby; the emission manifest is UNCHANGED, so this
closes a latent divergence. Residual: a DOUBLY parenthesised receiver still misses
(the read-safety walk does not climb the extra statement layer), and a store through
an IVAR behind a sequence needs the nilable-ivar gap model (parked). Gate green
(`JOBS=12`). Counts unchanged: **PASS 1,471**, DIFF **86**, BUILDFAIL **317**,
REFUSED **7,283**. Recorded in
`experiments/2026-11-02-gap-store-through-parenthesised-sequence.md`.

### M3 iteration 526: a top-level method named like a Crystal macro is named (exposure → refusal) (2026-11-02)

Iteration 525's exposure (`test_const_hash_seed_widened_by_store`) was measured
again: the emitted failure is a macro EXPANSION, not the `struct a` line —
Crystal's built-in `record` macro expands at every call site of the program's
top-level `def record(name, v)`, so that method can never be called. A top-level
method named like a Crystal macro is now refused by name, and the class-body risky
gate refuses a body statement that calls one. Two cuts were MEASURED and discarded:
the first listed `record`/`getter`/`setter`/`property`/`delegate`/… and turned FIVE
baselined PASSes into refusals (the class-body macros do not expand at a top-level
call), and the second used `class_id <= 0` for "top level", which also matched
class-method scopes (`def self.record`). The landed form is `record` only with
`class_id < 0`. `test_const_hash_seed_widened_by_store` is REFUSED again, so
iteration 525's rung now reads 3 REFUSED→PASS and 0 exposures. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS
1,471**, DIFF **86**, BUILDFAIL **317**, REFUSED **7,283**. Recorded in
`experiments/2026-11-02-crystal-macro-named-def-refusal.md`.

### M3 iteration 525: class-body statements at their source position (3 REFUSED→PASS, 1 exposure) (2026-11-02)

The class/module-body statement rung (164 sole-obstacle programs), which iteration
470 prototyped and reverted (5 PASS / 1 BUILDFAIL / 3 DIFF). Pass 1 now RECORDS a
top-level class body's non-declaration statements (`cb_cls`/`cb_node`, capped at
64; more keeps the refusal) and Pass 2, walking the top-level statements in source
order, reopens the type at the class statement's own position and emits them inside
`class <emitted> … end`. Probed: `puts "before"; class Foo; puts "in body"; def x
= 1; end; puts "after"` prints `before / in body / after`, exactly CRuby (emitting
inside the HOISTED body printed `in body` first — the reorder the detach exists to
avoid). Gating, each MEASURED against iteration 470's degradations: a class whose
body mentions `include`/`prepend`/`extend`, or that declares the same method name
twice (a method VERSION), keeps the refusal — the analyzer resolves both ahead of
emission — and nested classes keep it too. Manifest delta is 5 programs, all
REFUSED: **3 REFUSED→PASS** (`test_body_local_invented_name_spelling`,
`test_eval_with_method_block`, `test_global_read_by_class_body_call`) and 1
REFUSED→BUILDFAIL exposure (`test_const_hash_seed_widened_by_store`, a `struct a`
body statement Crystal rejects); `test_method_version_poly_class` stays REFUSED via
the version gate. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).
Expected at HEAD: **PASS 1,471**, DIFF **86**, BUILDFAIL **318**, REFUSED **7,282**.
Recorded in `experiments/2026-11-02-class-body-statements-two-phase.md`.

### M3 iteration 524: `Array#insert(index, obj)` helper — measured and REVERTED (no change) (2026-11-02)

A gated `sp_arr_insert(a, i, v)` spelling Ruby's rule (a negative index counts
from the end + 1, the value is inserted BEFORE the index, `i == size` appends, the
receiver is the answer) plus an arm for a two-argument `insert` on an Array
receiver was built and measured over the four programs that mention `insert`: 0
PASS gained, 2 REFUSED→BUILDFAIL exposures — none of the four reaches it as its
last blocker (`test_int_array_full_queue` stops on `Array(Int32)#<<` receiving an
Int64, `test_shared_string_into_typed_array` on `Array(String)#<<` receiving an
SpStr, the other two use String#insert on an immutable String). Its past-the-end
case raises where Ruby pads with nils, so it must land with the nil-extension
rung. Reverted; counts stand: **PASS 1,468**, DIFF **86**, BUILDFAIL **317**,
REFUSED **7,286**. Recorded in
`experiments/2026-11-02-array-insert-helper-reverted.md`.

### Adoption: run `20261102-174632` re-baselined (1,468 PASS), owed inventory rows removed (2026-11-02)

The driver's delta run at HEAD `edc764c27` is adopted: **PASS 1,468 / DIFF 86 /
EXITDIFF 2 / BUILDFAIL 317 / BUILDTIMEOUT 0 / REFUSED 7,286** over 9,159 programs
(9,031 verdicts reused, 128 re-run). The corpus gate reports **PASS (1,464 PASS
baselined, 0 regressions)**; its 4 transitions are all gains — 2 BUILDFAIL→PASS
(`test_exception_detailed_message`, `test_exception_message_nul`, iteration 519's
`SpNamedError`) and 2 DIFF→PASS (`test_modifier_rescue_standard_error`, iteration
521's modifier-rescue filter, and `test_raise_reraise_in_def`, an extra gain the
loop had not credited). The baseline is re-baselined IN PLACE (4 changed status
rows only, order preserved) and the two owed inventory rows are removed, leaving
86 classified rows (1 fixable, 64 structural, 21 environmental) with a clean
inventory check. The run is authoritative over the loop's 1,467/87 expectation.

### M3 iteration 522: a bare `rescue` catches StandardError only (no corpus move) (2026-11-02)

The BLOCK form of `rescue` has the same semantics the modifier form got at
iteration 521 — Ruby's bare `rescue` catches StandardError and descendants only,
while the emitted Crystal clause is a catch-all. The catch-all clause now
re-raises a non-StandardError exception at the top of its handler
(`raise <vn> unless sp_std_error?(<vn>)`) using the same gated helper, and
`uses_std_filter` no longer requires a modifier rescue so the block form is
filtered too; an EXPLICIT `rescue SomeClass => e` is untouched. Probed: a
`raise NotStd` (a subclass of Exception) now propagates through a bare `rescue`
exactly as Ruby does, while `raise ArgumentError` is still caught, and
`test_modifier_rescue_standard_error` still PASSes. The emission manifest is
UNCHANGED — no corpus program both defines a non-StandardError class and carries a
bare catch-all clause — so this closes a latent divergence. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Counts unchanged: **PASS
1,467**, DIFF **87** (1 row owed), BUILDFAIL **317**, REFUSED **7,286**. Recorded
in `experiments/2026-11-02-bare-rescue-std-filter.md`.

### M3 iteration 521: modifier `rescue` catches StandardError only (DIFF→PASS) (2026-11-02)

Retry of iteration 520's parked item; the blocker (the emitter could not answer a
user class's RUBY ancestry) fell without an analyzer change: `ClassInfo.parent` is
-1 for a BUILTIN parent, but the class's own declaration is in the AST, so
`cr_class_ruby_parent` reads the `class X < Parent` header's `superclass` ref
(walking a constant PATH to its last segment) and `cr_class_non_std_exc` walks that
chain against Ruby's non-StandardError roots (Exception, ScriptError, SyntaxError,
LoadError, NotImplementedError, NoMemoryError, SystemExit, SignalException,
Interrupt, SystemStackError, SecurityError, fatal). The filter is emitted only when
the program defines such a class AND contains a modifier `rescue` (one corpus
program): the arm re-raises with `raise _sp_rm unless sp_std_error?(_sp_rm)` and
the gated `sp_std_error?` names each non-standard class. `rescue NotStd => e`
still catches it; the modifier form no longer does.
`test_modifier_rescue_standard_error` **DIFF→PASS**, manifest delta exactly that
one program. Its inventory row is OWED to the next adoption (the baseline still
records it as DIFF). Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Expected at HEAD: **PASS 1,467**, DIFF **87** (1 row owed), BUILDFAIL
**317**, REFUSED **7,286**. Recorded in
`experiments/2026-11-02-modifier-rescue-std-filter-landed.md`.

### M3 iteration 520: modifier `rescue` StandardError filter — measured and PARKED (no change) (2026-11-02)

`test_modifier_rescue_standard_error` (a DIFF) has
`(raise(NotStd, "x") rescue "should-not-catch")` swallowing a subclass of
`Exception`: Crystal's `rescue` is a catch-all while Ruby's modifier form catches
StandardError and descendants only. A re-raise guard
(`raise _sp_rm unless sp_std_error?(_sp_rm)`, with `sp_std_error?` false for a user
class whose RUBY ancestry is not under StandardError) was written gated on "the
program defines a NON-StandardError exception class AND has a modifier rescue",
but it cannot fire: the emitter cannot answer the ancestry question — every user
exception class has the same Crystal base (`cr_exception_superclass` maps both
`Exception` and `StandardError` to `Exception`) and `ClassInfo.parent` is -1 for a
BUILTIN parent, so the Ruby parent NAME is unreachable (`comp_super_name` resolves
METHOD supers, not class parents). Parked in BLOCKERS.md with its unblock: record
the Ruby parent name (or a `std_error_lineage` flag) on `ClassInfo`. No source
change; counts stand: **PASS 1,466**, DIFF **88**, EXITDIFF 2, BUILDFAIL **317**,
REFUSED **7,286**. Recorded in
`experiments/2026-11-02-modifier-rescue-parked.md`.

### M3 iteration 519: `SpNamedError` — a raised builtin keeps its RUBY class name (2 BUILDFAIL→PASS) (2026-11-02)

The backend maps Ruby's builtin exception classes onto Crystal's
(`cr_exception_name`: `StandardError` → `Exception`, `ZeroDivisionError` →
`DivisionByZeroError`), so `raise StandardError, "bad state"` produced an object
whose class rendered `Exception` — `e.class`, `detailed_message` and the
message-less fallback all answered Crystal's name. All of it is now GATED (no
unconditional runtime edit): a pre-pass (`cr_scan_named_errors`) finds such a
raise BEFORE emission and a raise site emits `SpNamedError.new("<Ruby name>",
<msg>.to_s)`; a bare `raise <builtin>` passes the Ruby name as the message (Ruby's
answer — Crystal's default for ArgumentError is "Argument error") while a USER
class keeps `Cls.new` (measured: passing the name there regressed
`test_exception_super_message`, whose `raise E` must call E's own
`initialize(m = "def")`). `sp_exc_name`/`sp_class_of_exc` read the stored name,
the `message`/`to_s` fallback now tests `nil?` only (an EXPLICIT `""` stays empty,
as Ruby has it), and `Exception#==`/`#!=` on two exception receivers goes through
`sp_exc_eq` (Ruby compares class and message; Crystal's `==` is identity).
`test_exception_detailed_message` and `test_exception_message_nul`
BUILDFAIL→**PASS**; manifest delta is 100 programs, re-run in full through the
corpus harness with the two gains and no PASS regression and no new DIFF. Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS
1,466**, DIFF **88**, BUILDFAIL **317**, REFUSED **7,286**. Recorded in
`experiments/2026-11-02-named-exception-class.md`.

### M3 iteration 518: restoring the regressed baseline — a user `to_s` may return a Symbol (1 PASS restored) (2026-11-02)

The driver's run `20261102-165321` reported `REGRESSION test_exception_own_to_s:
PASS → BUILDFAIL` against the adopted 1,464-PASS baseline. Cause: iteration 514's
`Exception#message`/`#to_s` class-name fallback emits
`(__m = (e).to_s; __m.nil? || __m.empty? ? sp_ruby_class_name(e) : __m)` and its
guard `!cr_user_method_ok(g, name, TY_EXCEPTION, 0)` does NOT see a method on the
receiver's own user class when the analyzer types the receiver as the generic
`TY_EXCEPTION`; `class TS < StandardError; def to_s; :sym; end` therefore sent a
SYMBOL through `__m.empty?` (`undefined method 'empty?' for Symbol`). The fallback
is now claimed only when the program defines no method of that NAME anywhere
(`!cr_any_method_named(g, name)`) — a user `to_s`/`message` may answer anything, so
wrapping it is unsound; the narrowing costs nothing measurable because iteration
514 gained no status. Verified: the program is PASS again, the three programs whose
emission changed hold their baseline statuses, and the WHOLE 100-program set
iteration 514 touched re-runs with ZERO transitions. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Baseline restored: **PASS 1,464**, DIFF **88**,
EXITDIFF 2, BUILDFAIL **319**, REFUSED **7,286**. Recorded in
`experiments/2026-11-02-restore-baseline-exception-own-to-s.md`.

### M3 iteration 517: frontier audit — every remaining item is parked (no change) (2026-11-02)

After the adoption of run `20261102-161018` the frontier was audited with the repo's
own tools. Every actionable item left needs a representation rung, an analyzer
change, or an unconditional runtime edit with a full loop-owned run: the obstacle
survey's large `only` buckets are the method-name long tail (531, headed by
Proc/lambda, class objects and Rational), the exception-class bucket (176),
class-body statements (164), poly/unknown ivars (149), the immutable-String `<<`
family (91), lambda/proc (83), pattern matching (71) and 64-bit overflow (57); the
319 BUILDFAILs repeat the boxed-hash/array store mismatches and `[]? for Nil`; and
the 88 DIFFs sit in method-version (12), regexp (9), enumerator-values (5),
poly-container (4), fs-engine (4), core-semantics (4) and smaller families. The
three `class-display-name` rows were measured this turn: a BUILTIN class used as a
VALUE renders Crystal's spelling (`Integer` -> `Int`, `Array` -> `Array(T)`, a
module -> `Class`), which is the class-object surface; the row is parked in
BLOCKERS.md with its unblock (route a builtin class constant in a value position
through `SpClassName.new("<Ruby name>")`). No source change; counts stand: **PASS
1,464**, DIFF **88**, EXITDIFF 2, BUILDFAIL **319**, REFUSED **7,286**. Recorded in
`experiments/2026-11-02-frontier-all-parked.md`.

### Adoption: run `20261102-161018` re-baselined (1,464 PASS), owed inventory rows removed (2026-11-02)

The driver's delta run at HEAD `827924fce` is adopted: **PASS 1,464 / DIFF 88 /
EXITDIFF 2 / BUILDFAIL 319 / BUILDTIMEOUT 0 / REFUSED 7,286** over 9,159
programs (9,144 verdicts reused, the 15 programs whose emitted `.cr` or source
changed re-run). `crystal_corpus_gate.sh` reports **PASS (1,464 PASS baselined, 0
regressions)** against the 1,431 baseline; the 47 transitions are all forward — 39
earlier REFUSED→PASS, 3 BUILDFAIL→PASS (`test_share_strings_boxed_puts`,
`test_step_boxed_operands`, `test_string_mutation_plus`), 2 DIFF→PASS
(`test_obj_array_map_element_root`, `test_yield_block_tail_num_iter`) and 9
REFUSED→BUILDFAIL/REFUSED exposures from iterations 496–510, with no PASS lost and
no new DIFF. `test/crystal_corpus_baseline.txt` is re-baselined IN PLACE from the run (47
changed status rows only, order preserved) and the two OWED inventory rows are
removed, leaving 88 classified rows (1 fixable, 66 structural, 21 environmental)
with a clean inventory check. The run reads BUILDFAIL **319** / REFUSED **7,286**,
one better than the loop's own count: `test_time_in_container_accessors` was
counted as a build-failure exposure by the loop but the harness records REFUSED,
so the run is authoritative. Recorded here; no experiment note (no source change).

### M3 iteration 515: `Exception#detailed_message` built and REVERTED (blocked on the exception-class rung) (2026-11-02)

Ruby 3.2's `detailed_message` (no keywords) is `"<message> (<ClassName>)"` with
the class-name fallback for a message-less exception (probed:
`RuntimeError.new("q\0r").detailed_message` is 18 bytes; `E2.new` renders
`"E2 (E2)"`). A gated `sp_detailed_message` helper emitting exactly that, plus an
arm for the read on a pure exception receiver, made BOTH affected programs build —
and both then DIFFed on the CLASS NAME alone (`"bad state (StandardError)"` vs
`"bad state (Exception)"`), because `raise StandardError` is emitted as
`Exception.new(...)` (the backend maps Ruby's builtin exception classes onto
Crystal's). That is the parked missing-exception-classes rung, and a new DIFF is
not landable, so the change was reverted and PARKED in BLOCKERS.md with its
unblock: land it together with a per-name exception class (`SpNamedError <
Exception` carrying the Ruby name, `sp_ruby_class_name` reading it) — an
UNCONDITIONAL runtime edit needing a full loop-owned run. No source change; counts
unchanged: **PASS 1,464**, DIFF **88** (2 rows owed), BUILDFAIL **320**, REFUSED
**7,285**. Recorded in `experiments/2026-11-02-detailed-message-reverted.md`.

### M3 iteration 514: `Exception#message`/`to_s` answer Ruby's class-name fallback (no status change) (2026-11-02)

Measured: Ruby's message/to_s for a message-less user exception is the CLASS NAME
(`raise E2` → "E2"), while Crystal's `message` is NILABLE (a caller's `.bytes`
does not compile) and its `to_s` is `""`. A read of `message`/`to_s` on a pure
EXCEPTION receiver with no program override now emits
`(__m = (recv).message; __m.nil? || __m.empty? ? sp_ruby_class_name(recv) : __m)` —
non-nil, with Ruby's class-name fallback. `test_exception_message_nul` builds past
its first seam and stops on `detailed_message` (a separate Ruby-3.2 method). The
change touches **100 programs** (every program reading `e.message` on an
exception), so all 100 were re-run through the corpus harness: 70 PASS, 9 DIFF, 21
BUILDFAIL, with the only transitions against the adopted baseline being
pre-existing gains from iterations 488/493/501/507/510 and iteration 510's two
exposures — no PASS regression, no new DIFF. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,464**, DIFF **88**
(2 rows owed), BUILDFAIL **320**, REFUSED **7,285**. Recorded in
`experiments/2026-11-02-exception-message-class-name-fallback.md`.

### M3 iteration 513: a store at the literal length is the append Ruby performs (no status change) (2026-11-02)

Crystal's `Array#[]=` does not append at `index == size` (`b = [1]; b[1] = 2`
raises IndexError; it only appends into an EMPTY array, which hid the gap), while
Ruby's store GROWS the array — a silent divergence in every program that stores at
the length. The index-store arm now emits `recv << value` when the receiver is a
LOCAL whose single write is an array literal, nothing else mutates that local (no
`<<`/`push`/`concat`/`unshift`/`insert`/`pop`/`shift`/`clear`/`delete_at`/`[]=`
and no call that hands it to a callee) and the index is a LITERAL equal to the
literal's length; an index PAST the length still needs Ruby's nil padding (the
nil-extension rung) and keeps the old spelling. The probe now matches CRuby; the
manifest check is UNCHANGED (no corpus program emits this shape), so this closes a
latent divergence rather than moving a status. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,464**, DIFF **88**
(2 rows owed), BUILDFAIL **320**, REFUSED **7,285**. Recorded in
`experiments/2026-11-02-store-at-literal-length-appends.md`.

### M3 iteration 512: a call-site `case` for `map`/`each` on a union — measured and REVERTED (no change) (2026-11-02)

Second attempt at the union-receiver exposure, with the shape iteration 511
concluded was needed: a per-kind call-site `case` (`when Array then
__spi0.map { … }; when Range then __spi0.to_a.map { … }; else raise
NoMethodError`). Probed in isolation first: Crystal's `case x; when Array` DOES
narrow a union member and the arm compiles. Over the same 29-program affected set
the run gave **11 BUILDFAIL, 9 DIFF, 9 PASS** — the DIFFs being the point: a
union that contains a HASH (or any other iterable kind) lands in the `else` arm
and raises where the old spelling worked. The emitter does not know the emitted
union's MEMBERS, so it cannot emit an arm per member; a blanket Array/Range case
is wrong for every other member. Both spellings therefore fail for one root
cause, now parked in BLOCKERS.md with the unblock (carry the emitted member list
and emit one `case` arm per member). Reverted; no source change; counts
unchanged: **PASS 1,464**, DIFF **88** (2 rows owed), BUILDFAIL **320**, REFUSED
**7,285**. Recorded in `experiments/2026-11-02-union-dispatch-case-reverted.md`.

### M3 iteration 511: `map`/`each` on a union receiver — measured and REVERTED (no change) (2026-11-02)

Attempted the union-receiver `map`/`each` exposure with a gated
`sp_map_any`/`sp_each_any` dispatch (Array/Range/Hash arms plus a raising
catch-all). Reverted for two measured reasons: the POLY/union gate is far too
wide — 29 programs changed emission and the subset gave 19 BUILDFAIL, 2 DIFF and 8
PASS including a PASS REGRESSION (`test_poly_each_mutating_block`) — and Crystal
cannot express the catch-all's block arity (`&block` declares a zero-argument
block, so `{ |x| ... }` fails; the generic `&block : *T -> U` / `Proc(*T, R)`
spellings are parse/scope errors because a `forall` variable cannot be introduced
by a block restriction). A correct shape needs a per-kind call-site `case` with
the block call inside each arm, or a positional `Proc` argument — both bigger than
a rung. No source change; counts unchanged: **PASS 1,464**, DIFF **88** (2 rows
owed), BUILDFAIL **320**, REFUSED **7,285**. Recorded in
`experiments/2026-11-02-iter-any-dispatch-reverted.md`.

### M3 iteration 510: `super` in a user exception's `initialize` (9 REFUSED→PASS, 5 exposures) (2026-11-02)

`cr_super_ok` refused every `super` in a class whose Ruby parent is a BUILTIN
(`cr_emitted_parent` answers only for user parents). An EXCEPTION class is
different: `cr_exception_superclass` gives it a Crystal superclass anyway
(`class MyError < Exception`), so `super("boom")` resolves against Exception's
message constructor. The arm now allows `super` in an exception class's
`initialize` (arity ≤ 2) with two MEASURED guards: the class must not call `super`
from another method and must not override `message`/`to_s`/`inspect`/`==`/`!=`
(Ruby's Exception#to_s/#message/#== consult the DYNAMIC override, which the
emitted parent does not — `exception_message_override` and
`gc_fresh_receiver_eq_exc_rooted` diverged without the guard). A third piece fixes
a bare `raise SomeClass` whose Crystal spelling is a DIFFERENT class
(`StandardError` rides `Exception`): the Ruby class name is now passed as the
message, because Ruby answers `"StandardError"` where the old spelling rendered
`"Exception"`. Manifest delta is 14 programs, all REFUSED at the baseline: **9
REFUSED→PASS** (`exception_subclass_ivar`, `..._ivar_reraise`, `..._p_inspect`,
`..._raise_2arg`, `exception_super_interpolated_message`,
`exception_super_message`, `ivar_array_slot_inherited`,
`namespaced_exception_boxed_method`, `rescue_var_subclass_method`), 5
REFUSED→BUILDFAIL exposures, and 0 DIFF. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Expected at HEAD: **PASS 1,464**, DIFF **88** (2 rows owed),
BUILDFAIL **320**, REFUSED **7,285**. Recorded in
`experiments/2026-11-02-exception-initialize-super.md`.

### M3 iteration 509: a mutating `map`/`each` block walks the live array (DIFF→PASS, a SEGFAULT fixed) (2026-11-02)

Ruby's `map` re-reads the collection's LENGTH at every step, so a block that
MUTATES the receiver sees a live array (`@pack.map { |m| @pack.clear; ...; m.hp }`
answers `[1]`); Crystal's `map` captures the size up front and then reads freed
slots, which made the emitted program SEGFAULT. A gated index-driven walk
(`sp_map_live`/`sp_each_live`: a `while i < a.size` loop calling the block with
`a[i]`) now handles `map`/`each` whose block mentions the receiver in a
length-changing call (`clear`, `pop`, `shift`, `delete`, `delete_at`, `push`,
`<<`, `concat`, `unshift`, `insert`, `[]=`), matched by the receiver's local/ivar
name and limited to ARRAY receivers. Measured trap: the first cut also fired for a
HASH receiver, where the Array-only helper does not apply — two baselined PASSes
(`test_hash_each_next`, `test_poly_each_mutating_block`) became BUILDFAIL; the arm
is now array-only and both hold. `test_obj_array_map_element_root`
**DIFF→PASS**; manifest delta is exactly that one program, and the four-program
subset is 3 PASS + 1 unchanged BUILDFAIL. Its inventory row is OWED (with
iteration 507's) to the next adoption, when the full run re-baselines. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS
1,455**, DIFF **88** (2 rows owed), BUILDFAIL **315**, REFUSED **7,299**.
Recorded in `experiments/2026-11-02-mutating-map-live-walk.md`.

### M3 iteration 508: `Array#insert` named for its real blocker; two items parked (no status change) (2026-11-02)

`insert` was refused as "not in the Crystal subset", which hides why: Ruby's
`Array#insert(index, *objs)` GROWS the array — an index past the end pads with
nils (`[1,2].insert(5, 9)` is `[1, 2, nil, nil, nil, 9]`) and a negative index
counts from the end + 1 (`insert(-1, x)` appends) — while Crystal's own `insert`
takes one value and reads a negative index differently, and a concrete `Array(T)`
cannot hold the padding. The refusal now names that (message only; the emitted set
is unchanged, so the manifest check is identical). Two items were measured and
PARKED in BLOCKERS.md: emitting `Array#insert` (blocked on the nil-extension
rung), the multi-assign INDEX targets (the analyzer/desugarer lowers the masgn's
own index stores into `[]=` CALL nodes beside the MultiWriteNode, so the emission
point is unclear — an analyzer question needing `make test`), and a `map` whose
block MUTATES the receiver (`test_obj_array_map_element_root` SEGFAULTS: Ruby
re-reads the length each step, Crystal captures it up front). `String#insert` on a
mutable String already works; the two programs in that bucket use an immutable
String receiver (the mutability rung). Gate green (`JOBS=12`). Counts unchanged:
**PASS 1,454**, DIFF **89** (1 row owed), BUILDFAIL **315**, REFUSED **7,299**.
Recorded in `experiments/2026-11-02-array-insert-refusal-and-two-parks.md`.

### M3 iteration 507: `Integer#step` self-return and non-numeric operand land (2 PASS) (2026-11-02)

Retrying iteration 506's program with the notes it left. Two pieces in the
numeric `step` arm: a non-numeric STEP operand compares-with-0 raise
(`ArgumentError: comparison of String with 0 failed`, via the gated
`sp_step_bad`), and `step`'s SELF-RETURN — the generic self-return wrap cannot be
used (it re-emits the raw POSITIONAL arguments, which Crystal's `Int#step`
rejects with `given 2, expected 0`), so the arm wraps its OWN keyword spelling in
`tap` with BOTH `to:` and `by:` re-emitted; only a block that cannot BREAK takes
the wrap, since a breaking block already propagates its value through Crystal's
own block. `test_step_boxed_operands` BUILDFAIL→**PASS** and
`test_yield_block_tail_num_iter` **DIFF→PASS** (its submitted `step` value
answered nil). Manifest delta is exactly those two programs. The DIFF→PASS leaves
a STALE inventory row (`test_yield_block_tail_num_iter`, yield-value/structural)
which is removed at the next adoption, when the full run re-baselines the corpus
(the iteration-326/327 precedent: removing it now makes
`crystal_diff_inventory.sh` report an unclassified DIFF). Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS 1,454**, DIFF
**89**, BUILDFAIL **315**, REFUSED **7,299**. Recorded in
`experiments/2026-11-02-step-self-return-landed.md`.

### M3 iteration 506: `Integer#step`'s self-return and non-numeric step operand — measured and REVERTED (no change) (2026-11-02)

`test_step_boxed_operands` (BUILDFAIL) was taken on. Three pieces were measured:
the non-numeric step operand (`f.step(3, "s")` raises Ruby's
`ArgumentError: comparison of String with 0 failed`; a gated `sp_step_bad`
helper emits that raise and the program builds past the seam); `step`'s
SELF-RETURN (Ruby answers the receiver, Crystal nil — but the keyword spelling
`step(by:, to:)` is claimed by a SPECIAL arm that runs BEFORE the self-return
wrap, so adding `step` to the wrap's integer list alone never fires); and moving
the wrap ahead of the special arms, which then emits POSITIONAL arguments that
Crystal's `Int#step` rejects (`given 2, expected 0`). A fourth attempt wrapping
the arm's own spelling in `tap` repeated the block too often because the wrapped
call must re-emit `by:` as well as `to:`. Every route produced a BUILDFAIL
exposure or a new DIFF, so all were reverted. Notes for a later attempt are in
the experiment note: the keyword `step` arm must wrap itself (keeping `to:` AND
`by:`), and only the no-break case needs `tap` because a breaking block already
propagates its value through Crystal's own block. No source change; counts
unchanged: **PASS 1,452**, DIFF **90**, BUILDFAIL **316**, REFUSED **7,299**.
Recorded in `experiments/2026-11-02-step-self-return-reverted.md`.

### M3 iteration 505: a user class named `Channel` under the `Sp_` spelling (3 REFUSED→PASS) (2026-11-02)

The stdlib-collision rename landed at iteration 292 only for `Value`/`Box`; this
turn found the remaining spellings a renamed class needs and landed the one name
the corpus exercises. A user class named `Channel` cannot be opened in Crystal
(`Channel(T)` is a generic), and besides the declaration three sites emitted the
bare Ruby name: `cr_emitted_class_name` (the per-class `sp_box`/`sp_box_send`
helpers) had its own hardcoded `Value`/`Box` test — now the shared
`cr_sp_renamed_leaf` predicate applied to the class's own leaf; the const path's
parent segment and leaf; and the CONSTRUCTOR receiver, because `c = Channel.new`
reaches the constant read through `cr_emit_expr`'s `NK_ConstantReadNode` case
BEFORE the const-path tail, so a renamed user-class constant is now spelled by
`cr_class_type_name` at the top of that case. `test_rows_value_dropped_begin`,
`..._case` and `..._elsif` REFUSED→**PASS** (byte-identical); manifest delta is 4
programs (the three gains plus `test_module_function_namespace`, whose emission
changed and which still passes). Measured and NOT included: renaming `Slice` too
gave 3 PASS but one REFUSED→BUILDFAIL
(`test_poly_dispatch_struct_arg_arm`: the widened element union `Sp_Slice | Tag`
needs a boxed `[]?` dispatch), so the rename list is limited to the names measured
end to end (`Value`, `Box`, `Channel`). Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Expected at HEAD: **PASS 1,452**, DIFF **90**, BUILDFAIL
**316**, REFUSED **7,299**. Recorded in
`experiments/2026-11-02-user-class-named-channel.md`.

### M3 iteration 504: index-target masgn with a static-length simulation — measured and REVERTED (no change) (2026-11-02)

Second attempt at the INDEX-target shape, this time simulating the receiver's
length statically from its own array-literal write so no nil padding is needed
(`a[i] = v` for `i < len`, `a << v` for `i == len`, anything past the simulated
length refused). The arm never fired: the mutator scan that protects the
simulation found `[]=` CALL nodes on the receiver in the same scope — the
analyzer/desugarer lowers the masgn's own index stores into `[]=` calls beside
the MultiWriteNode (they are SIBLINGS, not descendants, so an ancestor test does
not exclude them). The shape needs that lowering understood first: either the
desugared `[]=` calls are the real emission point (and the MultiWriteNode is a
leftover to ignore) or the simulation must account for them; emitting both would
double-assign. Reverted with no source change; the three `require`/`load` word
tests keep their named refusal. Counts unchanged: **PASS 1,449**, DIFF **90**,
BUILDFAIL **316**, REFUSED **7,302**. Recorded in
`experiments/2026-11-02-index-target-length-sim-reverted.md`.

### M3 iteration 503: index-target multiple assignment — measured and REVERTED (no change) (2026-11-02)

The rest of the `multi-assign with a non-local target` bucket: the INDEX-target
shape three `require`/`load` word tests share (`r = [+"q"]; r[0], r[1] = +"ab",
+"cd"`). Ruby evaluates every RHS value and then assigns left to right, so the arm
emitted a temp per value and then a native store per target (notes for a later
attempt: an index target has no enum kind in the node table — the Prism type
string `IndexTargetNode` is the handle — and its `arguments` field is the
ARGUMENTS NODE, so the index is `nt_arr(target's arguments, "arguments")`). All
three programs then DIFFed: the emitted `r[1_i64] = ...` raises Crystal's
IndexError because **Crystal's `Array#[]=` does not append at index == size**,
while Ruby's store grows the array and PADS WITH NILS past the end. A grow helper
can append for `i == a.size` but cannot pad a concrete `Array(T)`, which is the
parked nil-extension rung; a helper that raises past the end would turn three
REFUSED programs into DIFFs. Reverted — no source change; the three programs keep
their named refusal. Counts unchanged: **PASS 1,449**, DIFF **90**, BUILDFAIL
**316**, REFUSED **7,302**. Recorded in
`experiments/2026-11-02-index-target-masgn-reverted.md`.

### M3 iteration 502: a nested multiple-assignment target (1 REFUSED→PASS) (2026-11-02)

`print`/`p` routing was measured first and is already correct for render-only
parameters (a probe over an SpStr, an Integer and nil matches CRuby), so that
frontier item closed as a no-op. The turn took the `a multi-assign with a
non-local target` bucket and landed its first honest slice: one level of nesting
with all-local leaves. `(t, u), v = [s, 1], 2` now destructures STATICALLY out of
the RHS array literal — each element bound to a temp once, in Ruby's
left-to-right order, and a nested group's own literal destructured the same way,
so the types stay exact (a union array would break a later `t << "!"`). A nested
element that is a CALL (`x, (y, z) = s.upcase!, [...]`, which binds a `String?`)
keeps the refusal. Implementation notes: the analyzer's node table has no enum
kind for a nested target (the Prism type string `MultiTargetNode` is the handle),
and the RHS of the multi-rights form arrives as ONE `ArrayNode` in `value` (the
`rights` list is empty). `test_string_nested_masgn_target` REFUSED→**PASS**,
byte-identical; the deeper/effects co-cases keep their status. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS
1,449**, DIFF **90**, BUILDFAIL **316**, REFUSED **7,302**. Recorded in
`experiments/2026-11-02-nested-masgn-target.md`.

### M3 iteration 501: CRuby's `rb_invcmp` for `String#<=>` with a foreign operand (1 BUILDFAIL→PASS) (2026-11-02)

`test_string_cmp_object_operand` documents CRuby's reverse-comparison protocol:
`"abc" <=> obj` tries the operand's `to_str`, else asks the OPERAND to compare
itself with the string and NEGATES the (rb_cmpint-normalised) answer — nil when
the operand has no `<=>` or answers nil — and an ORDERED comparison raises
ArgumentError (`comparison of String with Bare failed`). Crystal's `String#<=>`
and `String#<` take only a String, so two gated helpers now carry it:
`sp_str_cmp_other` (to_str, then invcmp with normalisation and Ruby's
ArgumentError for a non-Integer answer) and `sp_cmp_str_fail` (the guaranteed
raise, rendering the operand by VALUE for the immediate kinds and by class name
otherwise, as `cmp_failed` does). Both arms fire only for a definite non-String
operand; the known-scalar matrix keeps its static nil fold and a poly/unknown
operand is left alone. Measured trap: a SYMBOL comparison is desugared to a
String one (`:s <=> y` arrives as `:s.to_s <=> y`), so the rewritten receiver was
read as a String and answered -1 where Ruby answers nil; the arm now skips a
`to_s` call whose receiver is a SymbolNode. `test_string_cmp_object_operand`
BUILDFAIL→**PASS**, byte-identical on all 17 lines; manifest delta is exactly
that one program. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).
Expected at HEAD: **PASS 1,448**, DIFF **90**, BUILDFAIL **316**, REFUSED
**7,303**. Recorded in `experiments/2026-11-02-string-spaceship-invcmp.md`.

### M3 iteration 500: `test_share_strings_boxed_puts` lands (1 BUILDFAIL→PASS) (2026-11-02)

Four pieces, each measured. (1) `str = (value || TEXT).dup` followed by
`str.gsub!` was a build error because the dup-to-SpStr binding arm demanded a
TY_STRING receiver and the analyzer leaves `(value || TEXT)` poly; the arm now
also accepts the `||` DEFAULT shape (Crystal's `||` drops the Nil arm, so a
String on one side makes the emitted value a String — `cr_dup_or_stringish`),
while widening it to ANY poly receiver was measured to break
`test_dup_untyped_index_write_shape` (`SpStr.new(node)` on an `Array(SpValue)`).
(2) `puts copy_text(...)` needs the call in `spstr_returns`, so the returns scan
also asks the emitter's own dup rule: a tail LOCAL whose write is a
`dup`/`clone` of a String-ish value the scope then MUTATES is the mutable buffer.
(3) A parameter whose EVERY body use is a mere RENDER (the single receiverless
argument of puts/print/p/pp) now DROPS its `String | SpStr` mark instead of being
refused — the untyped parameter monomorphizes per call site, exactly Ruby's
dynamic typing. (4) `puts` on such a parameter asks the gated `sp_puts_val`, whose
SpStr arm keeps Ruby's trailing-newline rule for the SpStr instantiation while a
generic arm answers the others. Manifest delta is EXACTLY one program:
`test_share_strings_boxed_puts` BUILDFAIL→**PASS**, byte-identical on all 13
lines. Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at
HEAD: **PASS 1,447**, DIFF **90**, BUILDFAIL **317**, REFUSED **7,303**. Recorded
in `experiments/2026-11-02-share-strings-puts-landed.md`.

### M3 iteration 499: an SpStr arm in the `sp_puts` Array flattener (no PASS move) (2026-11-02)

`Kernel#puts` flattens an Array argument through `sp_puts`, whose element arm
called Crystal's generic `puts` — which always appends a newline — so an SpStr
element that already ends with one (`puts [+"b\n", 8]`) printed an extra blank
line where CRuby prints one. The flattener now has an `e.is_a?(SpStr)` arm
spelling `puts(e.to_s)`, the same String-overload rule the direct
`puts <SpStr>` arm already used. Manifest delta is 6 programs, all of which use
the flattener: 5 baselined PASSes hold and 1 pre-existing DIFF
(`test_class_own_to_s_inspect_display`, a user-class `to_s`/`inspect` gap) is
unchanged, so no status moves — this closes a latent divergence no baselined PASS
exercised. `test_share_strings_boxed_puts` still needs the dup-to-SpStr binding
arm to accept a POLY receiver and the marked-parameter widening. Gate green
(`JOBS=12`, manifest regenerated with those 6 rows, DIFF inventory unchanged,
ledger agree=107 refuse=19 diverge=2). Counts unchanged: **PASS 1,446**, DIFF
**90**, BUILDFAIL **318**, REFUSED **7,303**. Recorded in
`experiments/2026-11-02-puts-flattener-spstr.md`.

### M3 iteration 498: a `<=>` on a nilable receiver with a user-class operand named (1 BUILDFAIL→REFUSED) (2026-11-02)

`test_boxed_reopened_spaceship` (`p int_or_nil <=> Co.new`) has a NILABLE
receiver (`Int64 | Nil`) with a user-class operand: Ruby answers nil for the nil
arm and, for the non-nil arm, the receiver class's own `<=>` if it has one and
otherwise the OPERAND's (`rb_invcmp`, negated; nil when that answers nil). The
emitted value is a Crystal `T?` union, so the native call does not compile, and
the reversal protocol is not modelled — the shape is now refused by name. A
measured alternative, reverted: emitting `(x.nil? ? nil : x <=> y)` builds but
DIFFs, because Crystal's `Int64#<=>(Co)` resolves to the stdlib overload (nil),
not the program's reopened `Integer#<=>` (7). The same turn sized two other
rungs without landing them: `test_share_strings_boxed_puts` needs the
dup-to-SpStr binding arm to accept a POLY receiver (`(v || TEXT).dup`) so the
mutable handle exists, an SpStr arm in the `sp_puts` Array flattener (a latent
extra-blank-line divergence), and the marked-parameter widening; and
`test_splat_into_fixed_arity_builtin`'s `two(*k)` splat is gated inside
`analyze.c` (`splat_builtin_arity` of a non-builtin name), an ANALYZER change
that needs `make test`. Gate green (`JOBS=12`, manifest regenerated with that one
row, DIFF inventory unchanged, ledger agree=107 refuse=19 diverge=2). Expected at
HEAD: **PASS 1,446**, DIFF **90**, BUILDFAIL **318**, REFUSED **7,303**. Recorded
in `experiments/2026-11-02-nilable-receiver-spaceship.md`.

### M3 iteration 497: a comparator overload for a reopened `Integer` (no PASS move) (2026-11-02)

A program that reopens `class Integer` and defines `<=>` is declared as
`struct Int` (the existing native-reopen rule), but the comparator overload the
`sp_cmp_any` machinery emits for a class defining `<=>` was spelled from the
RUBY name: `def sp_cmp_user(x : Integer, y : Integer)`, which Crystal rejects
(`undefined constant Integer`). The overload now maps `Integer` to Crystal's
native `Int`, the same spelling the declaration uses; the program
(`test_boxed_reopened_spaceship`) then stops on its next seam (a NILABLE Integer
receiver), so no status moves. Extending iteration 496's `sp_cmp_nil_any` arm to
a nilable local was measured and reverted: the program's own `Integer#<=>` must
answer 7 for `int_or_nil <=> Co.new` while the helper's generic path answers nil,
so the faithful spelling needs a nil-tolerant dispatch onto the program's method.
The other two `<=>` exposures were sized: `test_string_cmp_object_operand` needs
CRuby's `rb_invcmp` protocol (the operand compares itself, negated, plus `to_str`
coercion and answer normalisation) and `test_time_cmp_nilable_operand` needs a
Time arm in the SpValue `Raw` union (an UNCONDITIONAL runtime edit that wants a
full run). Gate green (`JOBS=12`, manifest regenerated with that one row, DIFF
inventory unchanged, ledger agree=107 refuse=19 diverge=2). Counts unchanged:
**PASS 1,446**, DIFF **90**, BUILDFAIL **319**, REFUSED **7,302**. Recorded in
`experiments/2026-11-02-integer-comparator-overload.md`.

### M3 iteration 496: `<=>` with a nil or boxed operand (4 REFUSED→PASS, 4 exposures) (2026-11-02)

The survey's largest cheap-looking sole-obstacle bucket (15 programs): the
emitter refused every `<=>` with a nil or boxed (poly) operand because Crystal's
`Nil` has no `<=>` and a boxed value has no Int-returning one. Ruby's rules are
`nil <=> nil` = 0, `nil <=> x` / `x <=> nil` = nil, and nil for any incomparable
pair — `<=>` never raises. A gated `sp_cmp_nil_any(x, y) : Int32?` now answers
that (0 for two nils, nil when either is nil, else `sp_cmp_any`'s answer or nil
where it would raise), with both operands emitted nil-tolerantly. A first cut
that used it inside sort blocks exposed a SORT-ORDER divergence
(`test_string_sort_block_param_handle`: a comparator that mutates an element
observes CRuby's comparison order), so the comparator position
(`sort`/`sort!`/`sort_by`/`min`/`max`/`min_by`/`max_by`/`minmax` blocks, found
through the parent map) keeps its named refusal. Manifest delta is 8 programs:
**4 REFUSED→PASS** (`test_issue_3311_time_poly_compare`,
`test_nil_spaceship_variable`, `test_spaceship_incomparable_nil`,
`test_yield_receiver_spaceship_site_kinds`) and 4 REFUSED→BUILDFAIL exposures
recorded as debt (`test_array_spaceship`, `test_boxed_reopened_spaceship`,
`test_string_cmp_object_operand`, `test_time_cmp_nilable_operand`). Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS
1,446**, DIFF **90**, BUILDFAIL **319**, REFUSED **7,302**. Recorded in
`experiments/2026-11-02-spaceship-nil-boxed.md`.

### M3 iteration 495: `Thread.current[...]` named; three dead ends measured (2 BUILDFAIL→REFUSED) (2026-11-02)

`test_poly_class_writer_value` and `test_thread_current_storage_only` died on
`undefined method '[]' for Thread`: Ruby's `Thread.current[:k]` /
`Thread.current[:k] = v` is a MAP on the current thread, Crystal's Thread has no
such map and the backend models no per-thread slots. The call-special path names
the shape beside the existing `Fiber[...]` refusal, so both programs become
honest refusals (manifest delta exactly those two rows). Three other rungs were
measured and reverted: `Integer#pred` in the allowlist (0 PASS, 1 new DIFF on the
64-bit promote family); the `undefined constant NoMethodError` seam behind
`test_time_to_f_nanosecond_count` (builds, then DIFFs on Crystal's shortest
`Float#to_s` versus CRuby's, plus a missing `sp_to_f_any(x : Time)` arm); and a
leaf-based `Sp_` rename for user classes named `Channel`/`Slice` (0 PASS, 4
REFUSED→BUILDFAIL — the constructor call site still spells the bare name). Gate
green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS
1,442**, DIFF **90**, BUILDFAIL **315**, REFUSED **7,310**. Recorded in
`experiments/2026-11-02-thread-current-refusal.md`.

### M3 iteration 494: Time arithmetic with Ruby's exact-number operand (1 REFUSED→PASS) (2026-11-02)

The exposure iteration 492's `between?` rung left behind
(`test_time_operand_type_errors`, whose first seam was `Time + Time`). Ruby's
Time arithmetic reads its operand as an EXACT NUMBER, probed directly: `t + t`
raises TypeError `time + time?`, `t + "x"` raises TypeError `can't convert
String into an exact number`, `u - t` is the FLOAT seconds between the instants
(86400.0), `t + 60` is a Time sixty seconds later and `t - 1.5` keeps the
fraction. Crystal's `Time#+` takes only a `Time::Span` and defines no
`Time + Time`, so every shape was a build error. An arm before the Time
comparison arm now dispatches on the operand's STATIC kind so each helper keeps a
concrete return type (a union would break `(u - t).to_i`, which Ruby answers as
an Integer): `sp_time_add_time` (raises `time + time?`), `sp_time_add_num` /
`sp_time_sub_num` (`x ± y.seconds`), `sp_time_diff` (`(x - y).total_seconds`,
Float64) and `sp_time_arith_bad` (the exact-number TypeError for any other
definite kind). POLY/unknown operands keep the old path; the helpers are gated
and pull in `class TypeError < Exception` through the existing flag.
`test_time_operand_type_errors` REFUSED→**PASS**, byte-identical on all 6 lines.
Manifest delta is exactly two programs (that one and
`test_time_to_f_nanosecond_count`, which stays BUILDFAIL on a pre-existing
unrelated `NoMethodError` seam). Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Expected at HEAD: **PASS 1,442**, DIFF **90**, BUILDFAIL
**317**, REFUSED **7,308**. Recorded in
`experiments/2026-11-02-time-arithmetic.md`.

### M3 iteration 493: `clamp` with a union/nil bound, and Ruby's comparison-error text (1 REFUSED→PASS) (2026-11-02)

The union-bound `clamp` seam left behind by iteration 492's `between?` rung
(`test_str_between_boxed_bound`). Ruby's rules, probed: `"12".clamp("1", 99)`
raises `comparison of String with 99 failed`, `"12".clamp(99, "z")` raises
`comparison of Integer with String failed`, an inverted pair raises `min argument
must be less than or equal to max argument`, and a nil bound means "no bound"
(`"12".clamp(nil, "1")` is `"1"`). Three things were missing: a clamp spelling
that compares through Ruby's `<=>` (Crystal's `Comparable#clamp` demands one
comparable type, so a `String | Int64` bound does not compile), the
min-versus-max range check ahead of the value compares, and Ruby's
comparison-error TEXT — `sp_cmp_user` (used by sort and `between?`) printed the
CLASS NAME for both sides, while Ruby renders the right operand by VALUE for the
immediate kinds (`99`, `1.5`, `:sym`) and by class name otherwise (`String`).
Landed: `sp_cmp_user` follows Ruby's rule; a gated `sp_clamp_any` does the
min/max check and the nil-bound compares through `sp_cmp_any`; and the
all-String `sp_clamp_str` takes `String?` bounds (the analyzer types a nilable
String bound as TY_STRING, so the arm fired and Crystal rejected it) with the
same nil-bound rule. `test_str_between_boxed_bound` REFUSED→**PASS**,
byte-identical on all 8 lines. Manifest delta is 34 programs (that gain plus 33
whose helper text moved); the whole subset re-ran through the corpus harness with
28 PASS (23 held + 5 gains), 5 BUILDFAIL and 1 DIFF, none changed. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS
1,441**, DIFF **90**, BUILDFAIL **317**, REFUSED **7,309**. Recorded in
`experiments/2026-11-02-clamp-union-bound.md`.

### M3 iteration 492: `Comparable#between?` (4 REFUSED→PASS, 2 exposures) (2026-11-02)

Ruby's `between?(min, max)` is `self >= min && self <= max` after evaluating the
receiver and then both bounds; Crystal's `Comparable` has no `between?` at all
(measured: `undefined method 'between?' for Money/String`), which is why the name
sat in the refusal bucket and was a sole obstacle for three programs. The emitter
now spells it through a gated `sp_between?` helper whose compares go through the
existing `sp_cmp_any` (Ruby's `<=>` semantics and its ArgumentError for an
incomparable pair) rather than Crystal's `>=`, because a bound can be a UNION at
run time (`Int64 | String` from one local) that no single `>=` overload accepts;
the operands are function arguments, so receiver-then-both-bounds evaluation
order is Ruby's by construction. The nil test sits exactly where Ruby's compare
would run, so the first compare's `false` still short-circuits before the second
bound's nil is looked at. The arm fires for an Integer/Float/String/Time
receiver, a user class defining `<=>`, and a POLY/unknown receiver when no
program method is named `between?`. Manifest delta is 8 programs: **4
REFUSED→PASS** (`test_issue_2961`, `test_issue_3170`,
`test_str_between_nil_bound`, `test_time_between_clamp`), 2 REFUSED→BUILDFAIL
exposures that move to their next seam (`test_str_between_boxed_bound` →
`String#clamp` with a union bound; `test_time_operand_type_errors` → `Time +
Time`), and 2 baselined PASSes whose spelling changed and still pass
(`test_symbol_clamp`, `test_matchdata_value_varargs_symstr`). The same turn
triaged the M2 `fixable` row `test_array_pad_through_sequence_receiver` and
measured it as NOT a parenthesis fix: the gap pre-pass only recognises a store
whose receiver is a bare local, and the program's third case stores through an
IVAR, which has no nilable-gap model at all — two representation pieces, recorded
in the experiment note. Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Expected at HEAD: **PASS 1,440**, DIFF **90**, BUILDFAIL **317**,
REFUSED **7,310**. Recorded in
`experiments/2026-11-02-comparable-between.md`.

### M3 iteration 491: the `String | SpStr` parameter prune reaches scalar kinds (5 BUILDFAIL→REFUSED) (2026-11-02)

`cr_scan_spstr_params` marks a parameter `String | SpStr` when a call site hands
it a mutable String, and `cr_spstr_param_prune` unmarks it — refusing the call
site by name — when another call site hands a **user object**; a SCALAR kind
(Integer, Float, Symbol, Bool, a container, a Time, ...) slipped through and
became a Crystal build error. The prune now covers every DEFINITE kind other
than String/StrBuf/nil/void (poly and unknown still pass, since such a value may
be a String at run time). The measured trap: extending it naively turned the
baselined PASS `test_primitive_eq_user_class` into a refusal — its
`Sp_Box#==(other : (String | SpStr)?)` is reached from `b == ms` as well as
`b == 5`, and the emitted program compiles because Crystal's `Object#==` is a
GENERIC fallback, so a class that narrows its `==` parameter still answers a
non-matching operand (false), exactly what Ruby's own guard does. `==`/`!=` call
sites are therefore skipped by the prune and the PASS holds. Manifest delta is
exactly five programs, all BUILDFAIL at the baseline and all now REFUSED with
the named reason (no PASS lost, no new DIFF):
`test_share_strings_boxed_puts`, `test_yield_inplace_face_receiver`,
`test_split_poly_recv_regexp`, `test_share_strings_boxed_hash_key`,
`test_index_op_write_user_class`. Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Expected at HEAD: **PASS 1,436**, DIFF **90**, BUILDFAIL
**315**, REFUSED **7,316**. Recorded in
`experiments/2026-11-02-spstr-param-prune-scalars.md`.

### M3 iteration 490: Time's `tv_*` / `gmt?` accessor aliases (1 REFUSED→PASS, 1 exposure) (2026-11-02)

`test/time_subsec_utc` was REFUSED at `g.gmt?`. Ruby's Time has four exact
aliases the backend lacked: `gmt?` IS `utc?`, `tv_sec` IS `to_i` (Crystal's
`to_unix`), and `tv_usec`/`tv_nsec` are `usec`/`nsec`. `tv_sec`/`gmt?` are
renames keyed on a `TY_TIME` receiver (a user method of the same name wins);
`tv_usec`/`tv_nsec` join the existing zero-argument `usec`/`nsec` arms. A
POLY/unknown receiver keeps the refusal — the emitted Crystal type is a union
there, and the one corpus program that would benefit
(`test_time_in_container_accessors`) is blocked immediately after by
`Time#to_r`, which needs the parked Rational representation. That program was
refused ONLY on `tv_sec`, so the rename makes it emit and stop on `to_r`
(REFUSED→BUILDFAIL, recorded as a debt to the Rational rung);
`test/time_subsec_utc` becomes PASS, byte-identical on all 9 lines. Manifest
delta is exactly those two programs. The same turn measured and REJECTED an
`Array#append` → `push` rename: over the 51 corpus programs mentioning
`.append` it gives 1 PASS and 9 REFUSED→BUILDFAIL exposures (the
mixed-container widening tails), the trade iteration 480 reverted. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS
1,436**, DIFF **90**, BUILDFAIL **320**, REFUSED **7,311**. Recorded in
`experiments/2026-11-02-time-accessor-aliases.md`.

### M3 iteration 489: a parenthesised binding in value position (3 REFUSED→PASS) (2026-11-02)

STATE's top item (`String#gsub` with a `Regex | String` pattern) was measured
first and is a multi-rung program, not one fix: Ruby's blockless `gsub` answers
an Enumerator of the matches and the backend has no such model (Crystal's
`gsub(pattern)` is the Hash/NamedTuple form), and beside it the program needs the
String-pattern block form (Crystal yields a `Char`), the arity errors and the
bang forms. Re-measuring the frontier with the repo's own surveys left the
`LocalVariableWriteNode` bucket (14 programs whose ONLY obstacle is an assignment
in an expression position the value-path gate excludes). Three pieces were
measured over that subset: assignment CHAINS produced a new DIFF
(`test_cached_element_literal_eq`, its nil-extension gap reads diverge behind the
refusal); control predicates with a `!(x = v).nil?` truthiness spelling (probed:
Crystal still narrows `x` in the branch) produced one PASS but two new DIFFs
(the `regexp` dialect's `^`/`$` line anchors) and an EXITDIFF; only the
**parenthesised binding** shape came out clean. It now translates wherever the
wrapper stands in an ARGUMENT LIST (`s << (s = +"b")`) or as the value of a
wider local/ivar/global assignment (`$g = (t = s)`) — Ruby's answer is the
assigned value in every one of those positions. The global-slot pre-pass looks
through that binding and knows a local read whose own single AST write is a
mutable String (it runs before emission, so the tracking sets are still empty),
and `cr_scan_is_spstr` answers for a global read whose slot is the
`String | SpStr` union so a receiving method is marked with the same union
instead of a plain `String`. Manifest delta is EXACTLY three programs, all
REFUSED at the baseline and all gains: `test_string_receiver_snapshot_copy`,
`test_string_global_after_mutations` and
`test_string_global_identity_after_mutations` REFUSED→**PASS**; the 14-program
subset reports 3 PASS / 11 still REFUSED / 0 BUILDFAIL / 0 DIFF. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS
1,435**, DIFF **90**, BUILDFAIL **316**, REFUSED **7,313**. Recorded in
`experiments/2026-11-02-parenthesised-binding-value-positions.md`.

### M3 iteration 488: Ruby's unary minus on a String, and the index bound it hid (1 BUILDFAIL→PASS) (2026-11-02)

The first of iteration 487's three exposures. `-@` on a String was emitted as
Crystal's unary minus, which no String type has, so
`test/string_mutation_plus` (`p(-"minus")`) was BUILDFAIL. Ruby's `String#-@`
answers a FROZEN, deduplicated copy whose bytes equal the receiver's; the
backend already models a String as immutable, so the operand itself is the
value-faithful spelling, and the frozen bit / dedup identity stay unmodelled
(`freeze`/`frozen?`/`dedup` keep their refusals). A MUTABLE `SpStr` operand must
not hand back the buffer (Ruby answers a frozen copy), so it spells the
immutable copy `(recv).to_s`; a program-defined `-@` keeps the old spelling,
which calls the emitted `def -`. Landing that piece alone turned the build error
into a nearly complete run and exposed a SECOND, previously hidden seam: a
Ruby `String#[]=` with an integer index outside `[-size, size]` raises
`IndexError` naming the ORIGINAL index (`"abc"[5] = "x"` → `index 5 out of
string`) while `SpStr#[]=` slices with Crystal's clamping, so `oob[5] = "x"`
silently appended. A mutable-String store with a single INTEGER index now goes
through a gated `sp_mut_aset(s, i, v)` that checks `i > size || i < -size`
first (allowing `i == size`, Ruby's append) and answers the assigned value;
Range/String/Regexp indexes keep their own overload and the unconditional
runtime is untouched. Manifest delta is exactly four programs: the target
BUILDFAIL→**PASS** (byte-identical on all 19 lines) plus the three baselined
PASSes that also store through an integer index on a mutable String
(`test_string_alias_accessor_read`, `test_string_index_assign_forms`,
`test_string_index_assign_through_container`), which the targeted subset holds
(4/4 PASS, no new DIFF). Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Expected at HEAD: **PASS 1,432**, DIFF **90**, BUILDFAIL **319**,
REFUSED **7,316**. Recorded in
`experiments/2026-11-02-string-uminus-and-index-bounds.md`.

### M3 iteration 487: `String#dup` emits the shared-mutable buffer (1 REFUSED→PASS, 3 exposures) (2026-11-02)

Ruby's `String#dup` is a MUTABLE copy; Crystal's answers an immutable `String`,
so `s = "hot".dup; s << "!"` kept the `String is immutable` refusal. Emitting
`SpStr.new(recv)` for EVERY String `dup`/`clone` is manifest-wide and would hand
an SpStr back to programs that treat the copy as a String, so the emitter asks
the one question that matters at the binding site: is this LOCAL the receiver of
a String mutator anywhere in its scope? Only then does the mutable buffer exist
in the program's semantics. The new `cr_local_mutated_string` predicate covers
the mutator family (`<<`, `concat`, `[]=`, `replace`, `insert`, `clear`, the bang
forms, `setbyte`, `prepend`), and the write emits
`name = SpStr.new(<receiver>)` and registers the local in `spstr_locals`.
Manifest delta is four programs, all REFUSED at the baseline:
`test_strbuf_local_fresh_rewrite` REFUSED→**PASS** and three
REFUSED→BUILDFAIL exposures (`test_share_strings_boxed_puts` on a
`(SpStr | String | Nil)` parameter receiving an Integer,
`test_splat_gsub_runtime_length` on `String#gsub` with a `Regex | String` union
argument, `test_string_mutation_plus` on Ruby's unary minus on a String) — the
same shape of trade iteration 478 rejected (2 PASS / 7 exposures), measured here
at 1/3 and recorded as a debt against M3. The rest of the parked rung
(`map(&:dup)`/`dup` of an SpStr array tracked as `Array(SpStr)`, Ruby's
out-of-range text in `SpStr#[]=`) is untouched. Gate green (`JOBS=12`, ledger
agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS 1,431**, DIFF **90**
(2 fixable), BUILDFAIL **320**, REFUSED **7,316**. Recorded in
`experiments/2026-11-02-string-dup-mutable-buffer.md`.

### M3 iteration 486: a setter assignment's value keeps the argument's handle (1 REFUSED→PASS) (2026-11-02)

`test/attr_assign_value_interp_order` interpolates
`"#{(o.a = s) << "1"}#{o.a = s}"`. The emitter already answers a setter
assignment with its RHS (the write's own return value is discarded, as in Ruby),
so `(o.a = s)` evaluates to `s` — but the tracking predicates did not know the
result is a mutable String, so the `<<` on that value kept the `String is
immutable` refusal. `cr_value_is_spstr` now answers for a CallNode whose name is
a setter (`…=`, not a comparison operator) with exactly one argument: the value is
that argument, so its mutable handle is kept; the two-argument `[]=` form answers
its VALUE argument, which is Ruby's rule too. Probing the other half of the item
(constructor argument that is an already-tracked local:
`s = String.new("x"); t = S.new(s); u = t.a; u << "!"`) showed it already passes
at HEAD — iteration 485's call-site scan plus the local tracking cover it.
Manifest delta is exactly ONE program, the target, REFUSED→**PASS**. Gate green
(`JOBS=12`, ledger agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS
1,430**, DIFF **90** (2 fixable), BUILDFAIL **317**, REFUSED **7,320**. Recorded
in `experiments/2026-11-02-setter-value-spstr.md`.

### M3 iteration 485: Struct members built from a mutable String (2 REFUSED→PASS) (2026-11-02)

`S = Struct.new(:a); s = S.new(+"x"); t = s.a; t << "!"` failed twice: the
synthesized member was declared `@a : String` (and the constructor
`@a : String`) while the call site passes `SpStr.wrap("x")`, and the member read
was not recognized as a mutable String, so `<<` kept the immutability refusal. A
Struct has no user-written `initialize`, so the emitter's ivar write-tracking
(`spstr_ivars`, `c<cid>@<name>`) never records its members — the assignment is
synthesized from the constructor call sites. `cr_ivar_is_spstr` now answers for a
Struct member by reading those call sites (any `S.new(...)` passing a known
mutable String at that position makes the member a mutable slot, which routes
through the existing `String | SpStr` declaration path), the synthesized
constructor spells the same union, and `cr_value_is_spstr` answers for a
zero-argument Struct member read (`s.a`) when the member is such a slot — with a
program-defined method of the same name (a non-synthesized scope) shadowing the
reader and keeping the old path. Manifest delta is exactly two programs, both
gains: `test_attr_assign_value_shared_string` and
`test_struct_member_block_param_store`, REFUSED→**PASS**. Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS 1,429**, DIFF
**90** (2 fixable), BUILDFAIL **317**, REFUSED **7,321**. Recorded in
`experiments/2026-11-02-struct-member-spstr.md`.

### M3 iteration 484: object arrays reach the slice/enumerator block (no PASS move) (2026-11-02)

The slice-family and combinatorial enumerator translations (`each_entry`,
`each_slice`, `each_cons`, `slice_before`/`slice_after`,
`repeated_permutation`/`repeated_combination`, `each_index`, …) are guarded on
`ty_is_array(recv)`, which answers only for the SCALAR element kinds. An array of
user objects (`[H.new]`, TY_OBJ_ARRAY) is an Array too, so the guard skipped the
translation and the emitted program kept Ruby's `each_entry`, which Crystal does
not define — measured on `test_object_array_walk_param`
(`a.each_entry { |r| r["C"] = 2 }`) and on a matching probe. The guard now also
accepts `ty_is_obj_array`. Manifest delta is exactly one program, which moves
from that untranslated-name build error to its NEXT seam (`hh[k] = v` with a
String index on an `Array(Int64)`, a poly-receiver store), so the corpus status
does not move: **PASS 1,427 / DIFF 90 / BUILDFAIL 317 / REFUSED 7,323** at HEAD.
Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).

Three dead ends were measured against the immutable-String `<<` bucket (95
sole-obstacle) and recorded rather than landed: the container-ELEMENT read already
works at HEAD (`a = [+"x"]; a[0] << "!"` builds and matches CRuby), and the
remaining `<<` sites are plain local appends fed by a method return, a Struct
member or an attribute read (the Struct case needs the member typed `SpStr` AND a
new read fact — a value-model change); `Hash.new(default)` is always left poly by
the analyzer, so neither the concrete nor the boxed spelling works today; and the
`class` bucket is the parked class-value rung. See
`experiments/2026-11-02-object-array-enumerator-guard.md`.

### M3 iteration 483: self-returning iterators with a conditional break (1 REFUSED→PASS) (2026-11-02)

Ruby's self-returning element iterators answer the BREAK value when the block
breaks and the RECEIVER when it never does; Crystal's `each` answers the break
value but nil otherwise, so the call's value alone cannot tell "broke with nil"
from "did not break", and `tap` (the break-free wrap) cannot express a break at
all — which is why the emitter skipped the whole call. It now emits
`(t = recv; hit = false; v = t.each { …; hit = true; break 9 }; hit ? v : t)`:
the receiver is evaluated once into a temp, and the block's own `break` sites set
`hit` first (the NK_BreakNode arm does it when the break's nearest enclosing
block is the wrapped one; a break inside a nested block or a `while`/`until`/`for`
is left alone). Probed against CRuby on all three shapes before implementing.
Three gates keep it honest and type-safe: an ALWAYS-breaking block keeps the
plain spelling (`test_valued_break_deep` is `[1,2,3].each { break deep(n-1)+1 }`
and measured PASS→BUILDFAIL without this gate, `Int64#+` rejecting
`Array(Int64) | Int64`); a call the analyzer typed concretely keeps it too; and
the union is only emitted where the value is merely RENDERED (a
`p`/`puts`/`print`/`pp`/`inspect` argument). The `each_with_index` passthrough
uses the same form. Manifest delta is exactly two programs:
`test_valued_break_recv` REFUSED→**PASS** and `test_block_next_value_join`
(PASS→PASS, answer unchanged). Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Expected at HEAD: **PASS 1,427**, DIFF **90** (2 fixable),
BUILDFAIL **317**, REFUSED **7,323**. Recorded in
`experiments/2026-11-02-self-return-conditional-break.md`.

### M3 iteration 482: `each_with_index` through the enum passthrough (6 REFUSED→PASS) (2026-11-02)

`each_with_index` is served by the analyzer's Ruby-level `Enumerable` fallback:
every call site is rewritten onto a cloned `__enum_each_with_index__<k>`, and the
Crystal backend answers those through `cr_enum_passthrough`. The name was missing
from that table, so **even `[1, 2].each_with_index { |x, i| ... }` on a plain
Array was refused**. It is now mapped for an Array or Range receiver (Crystal
yields `(element, index)`, exactly Ruby's); a Hash receiver keeps the refusal
(Ruby yields its `[k, v]` Array where Crystal yields a Tuple), and the blockless
form keeps it too (Ruby answers an Enumerator, Crystal an Iterator). A third
difference was measured and handled: Ruby's `each_with_index` answers its
RECEIVER where Crystal's answers nil, so a value-position use evaluates the
receiver once into a temp and answers it. Manifest delta is exactly 12 programs,
all REFUSED at the baseline: **6 PASS** (`test_bundle_int_array`,
`test_each_return_value`, `test_enum_own_arm_typed_receiver`,
`test_issue_3190`, `test_issue_3227_iteration_var`,
`test_zip_typed_recv_poly_arg`), 3 REFUSED→DIFF
(`test_hash_nil_key_local_copy`, `test_nested_table_iter`,
`test_valued_break_recv`) whose inventory rows are OWED to the next adoption
(the baseline still records them as REFUSED), and 3 REFUSED→BUILDFAIL exposures
(`test_frozen_nul_literal_cache`, `test_issue_3172`,
`test_object_array_walk_param`). Gate green (`JOBS=12`, ledger agree=107
refuse=19 diverge=2). Expected at HEAD: **PASS 1,426**, DIFF **91** (2 fixable),
BUILDFAIL **317**, REFUSED **7,323**. Recorded in
`experiments/2026-11-02-each-with-index-passthrough.md`.

### M3 iteration 481: `Array.new(n)` fills nils; frontier histogram corrected (2 BUILDFAIL→PASS) (2026-11-02)

The one-argument **size** form of `Array.new` emitted a bare `Array.new(n)`,
which Crystal cannot type: every such program was a build failure ("can't infer
the type parameter T for the generic class Array(T)"). `Array(T).new(n)` is not
the fix either — Ruby fills with NIL (`Array.new(3) #=> [nil, nil, nil]`) and
Crystal's one-argument `Array(T).new(n)` is a CAPACITY hint that leaves the array
empty (measured). The fill now goes through the existing Ruby-faithful
constructor helper, `sp_arr_new(n, SpValue.new(nil))`, which fills the boxed
carrier with nils and answers Ruby's `negative array size` text. Manifest delta is
exactly two programs, both gains: `test_array_new_bare_receiver` (iteration 480's
exposure) and `test_bundle_poly_b1`, BUILDFAIL→**PASS**. Gate green (`JOBS=12`,
ledger agree=107 refuse=19 diverge=2). Expected at HEAD: **PASS 1,420**,
DIFF **88** (2 fixable), BUILDFAIL **314**, REFUSED **7,335**.

Same iteration: iteration 480's "sole-obstacle" counts were re-measured and are
CORRECTED. That iteration aggregated only the first-obstacle summary line, so
programs with forty reasons counted as one; re-running the whole refused set with
`SPINEL_CRYSTAL_WHYS=1` and aggregating both prefixes (what
`crystal_obstacle_survey.sh` does) gives 2,024 sole-obstacle programs, headed by
the class-body statement (155), the poly/unknown ivar (144), the immutable-String
`<<` (95), lambda/proc (77), pattern matching (70), 64-bit overflow (57), a
keyword-argument hash in a positional position (47), `method` (39) and `proc`
(38). Keyword/rest parameters are 32 sole-obstacle, not 540, and the `Set` name
bucket is a mirage (17-24 reasons each, all from `packages/set/set.rb`). The
frozen?/swapcase/Array.new arms landed on `first`-obstacle evidence and stand,
but no frontier claim from iteration 480's table should be trusted; the corrected
table is in `experiments/2026-11-02-array-new-size-and-frontier-correction.md`.

### M3 iteration 480: `frozen?` answered statically; rest parameters measured and reverted (1 REFUSED→PASS, 2 exposures) (2026-11-02)

The frontier was rebuilt from the corpus run's own first-obstacle logs (the
STATE queue's top item had reverted twice). Clustering every REFUSED program's
first reason gives the histogram in `experiments/2026-11-02-rest-params-reverted-frozen-predicate.md`;
the largest genuine rung is **keyword/rest parameters**, with 540 of its 551
programs carrying it as their ONLY obstacle, and the whole **freeze/frozen?**
bucket (133) is sole-obstacle.

`String#frozen?` has no Crystal form and was refused on every receiver. Ruby's
answer is static in most programs: an immediate value is always frozen, and no
other object is frozen unless something calls `freeze`. The emitter now pre-scans
for a `freeze` call (or a user method of that name) and answers `true` for the
immediate kinds (Integer/Bigint/Float/Symbol/nil/true/false/Rational/Complex) and
`false` for every other kind whose answer is then static. Deliberately excluded:
String (`Spinel`'s literal model freezes literals while CRuby does so only under
`# frozen_string_literal: true`, and the parser option is forced on in every file,
so the pragma is not observable from the node table), Range and Regexp (their
literal forms are frozen at creation, `dup`/`Regexp.new` are not), poly/unknown
receivers (may hold an immediate) and boxed ones. Manifest delta is exactly three
programs, so no emitted program changes answer. The 50 `frozen?`-sole-obstacle
programs give one gain (`test_issue_3004`) and two REFUSED→BUILDFAIL exposures
(`test_array_new_bare_receiver` on `Array.new` generic inference,
`test_poly_str_hash_keys_boxed` on `sp_store_any`); 47 keep the refusal (String
and boxed receivers). Gate green (`JOBS=12`, ledger agree=107 refuse=19
diverge=2). Expected at HEAD: **PASS 1,418**, DIFF **88** (2 fixable),
BUILDFAIL **316**, REFUSED **7,335**.

Also measured and REVERTED in the same iteration: emitting a Ruby rest parameter
(`*args`) as Crystal's splat rebounded to the boxed Array. Over the 157
rest/optional-only programs it gives **2 PASS, 1 DIFF, 11 REFUSED→BUILDFAIL and
5 BUILDTIMEOUT** — the build failures are the next seams (bare `Array#index`,
`Tuple#last(n)` on a 64-element tuple, `Array.new` inference), so clearing the
first obstacle buys exposures faster than PASSes. Recorded for a later attempt:
the def-side binding is sound; the 64+-argument/Tuple tail must be handled first.

### M3 iteration 479: `String#swapcase` applies full case mapping (1 DIFF→PASS) (2026-11-02)

`test_string_case_map_default_i` (the last `fixable` row in the `string-faces`
family) differed on exactly three of its seventeen lines, all `swapcase`: the
emitted helper flipped each character with `c.uppercase? ? c.downcase :
c.upcase` on a Crystal `Char`, i.e. SIMPLE one-codepoint case mapping, while
Ruby's `String#swapcase` applies FULL mapping (`"ß".swapcase == "SS"`,
`"İ".swapcase == "i̇"`, `"Straße".swapcase == "sTRASSE"`). The other case
methods already agreed because Crystal's String-level `upcase`/`downcase` are
full mappings.

The helper now maps through the character's String and takes the direction from
that character's own full downcase — a character with no lowercase mapping
(`ß`, the `ﬀ` ligature, the Roman numerals, `ẞ`) uppercases, everything else
downcases. A 26-character probe against CRuby (`ß İ ı ǅ ǆ Ǆ µ ﬀ ẞ ŉ ΐ Ⅰ ⓐ ſ Σ ς
ω Ω ᾈ ᾀ ǰ A a 1 _ space`) shows the new rule reproduces Ruby everywhere the old
one did and additionally on `Ⅰ` (`"ⅰ"`) and `ß`/`ﬀ`/`ŉ`/`ΐ`/`ǰ` expansions;
`Char#uppercase?` was the wrong axis (it is false for titlecase codepoints).
The known residual is titlecase (`Lt`) characters: Ruby maps `ǅ` down-then-up
(`"dŽ"`) and `ᾈ` to `"ἀΙ"`, where the emitter now answers the plain full
downcase, because Crystal's Char predicates expose no titlecase distinction. No
corpus program exercises `Lt` under `swapcase`, so the limit is recorded rather
than chased with a category table.

`sp_str_swapcase_bang` takes the same rule (its only user,
`test_bang_result_through_shared_handle`, is ASCII and unchanged). The option
forms still go through the `sp_case_op0` poly arm, untouched. Manifest delta is
exactly the four programs that emit the helper and are not refused
(`test_string_case_map_default_i`, `test_bang_result_through_shared_handle`,
`test_string_case_delete_affix`, `test_unicode_case_latin1`). A 31-program
`swapcase` subset run gives the target DIFF→**PASS** with all five baselined
PASSes holding and no new DIFF; the two option-form programs are unchanged.
Gate green (JOBS=12, ledger agree=107 refuse=19 diverge=2). Expected at HEAD:
**PASS 1,417**, DIFF **88** (2 fixable), BUILDFAIL 314, REFUSED 7,338. Recorded
in `experiments/2026-11-02-swapcase-full-mapping.md`.

### M3 iteration 475: run `20261101-193803` adopted (1,405 PASS) (2026-11-01)

The driver's delta run at the iteration-472 HEAD is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,405 /
DIFF 93 / EXITDIFF 2 / BUILDFAIL 314 / BUILDTIMEOUT 0 / REFUSED 7,345** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the 1,404 baseline and a clean inventory (`inventory_rc 0`). Its single
transition is iteration 472's `test_yield_receiver_sort_reverse_site_kinds`
BUILDFAIL→PASS (a poly `sort` answers a Hash's pairs). Iteration 474's
eleven-gain `String.new` rung landed after this run, so HEAD reads **1,416** and
the next full run must confirm and re-baseline it. The baseline diff is that one
status row and every gate is green.

### M3 iteration 474: the zero-argument `String.new` rung lands (11 PASS) (2026-11-01)

The parked rung landed with its measured co-dependencies: (1) a zero-argument
`String.new` now emits `SpStr.new("")` (Crystal's `String.new()` is immutable, so
every later `<<` was a silent no-op); (2) the empty-literal element pin treats a
pushed mutable string — or a local whose single write is a fresh mutable String,
asked through the write's VALUE because the name sets are filled in emission
order — as `TY_STRBUF`, which `cr_array_elem_type` spells `SpStr`, and the two
declaration sites use that spelling for the kind instead of `cr_map_type`;
(3) `cr_recv_is_spstr_array` also answers for such a local, so a plain String
pushed into the array goes through the existing `SpStr.wrap(...)` arm; (4) a
String mutator answers its receiver in `cr_value_is_spstr`, so a chained shovel
has an SpStr value; (5) the `String | SpStr` parameter marking runs to a fixpoint
and a forwarding parameter is marked through a same-name fallback — restricted to
a MODULE constant receiver, because the unrestricted form marked a parameter in
`test_primitive_eq_user_class` and turned a baselined PASS into a DIFF (measured
while bisecting); (6) `String#bytes` on a mutable receiver uses a gated
`sp_str_bytes`. Manifest delta is 31 programs: **11 gains (4 DIFF→PASS, 7
REFUSED→PASS), 0 PASS regressions, 0 other moves**. Gate green. Expected at HEAD:
**PASS 1,416**, DIFF **89** (3 fixable), BUILDFAIL **314**, REFUSED **7,338** —
to be confirmed by the driver's next full run, since a `String.new` receiver now
changes type wherever it appears. Recorded in
`experiments/2026-11-01-string-new-rung-landed.md`.

### M3 iteration 472: `sort` on a poly receiver sorts Hash pairs (1 BUILDFAIL→PASS) (2026-11-01)

`test_yield_receiver_sort_reverse_site_kinds` calls `yield.sort` with an Array
site and a Hash site: Ruby's `Hash#sort` answers the `[key, value]` PAIRS, and
Crystal's Hash has no `sort` at all, while the existing Hash-pairs arm keys on a
concrete hash receiver (a `yield` is poly). A gated `sp_sort_any` now dispatches:
a Hash becomes `to_a.map { |kv| [kv[0], kv[1]] }` sorted with the Ruby
comparator `sp_cmp_any` (so an incomparable pair raises ArgumentError as Ruby
does), and an `Array(T)` keeps the native `sort`. A zero-argument `sort` with no
block on a POLY/UNKNOWN receiver routes through it (a user-defined `sort` keeps
its path). Manifest delta is 5 programs; the targeted run gives exactly one
transition — the target BUILDFAIL→**PASS**, byte-identical on all four lines —
with the four baselined PASSes holding (`test_issue_2928`, `test_issue_2935`,
`test_yield_receiver_builtin_shuffle`,
`test_yield_receiver_builtin_sort_still_hand_written`). Gate green. Expected at
HEAD: **PASS 1,405**, DIFF 93 (3 fixable), BUILDFAIL **314**, REFUSED 7,345.
Recorded in `experiments/2026-11-01-poly-sort-hash-pairs.md`.

### M3 iteration 471: run `20261101-182517` adopted (1,404 PASS) (2026-11-01)

The driver's delta run at the iteration-468 HEAD is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,404 /
DIFF 93 / EXITDIFF 2 / BUILDFAIL 315 / BUILDTIMEOUT 0 / REFUSED 7,345** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the 1,402 baseline and a clean inventory (`inventory_rc 0`, 93/93: 3 fixable,
69 structural, 21 environmental). Its two transitions are exactly iterations
466–467, both BUILDFAIL→PASS with no PASS lost:
`test_nested_class_inherits_outer_same_name` (a qualified class declaration is
emitted inside its declaring type) and `test_module_relative_constant_path`
(that reopening follows the declaring type's kind). The baseline diff is those
two status rows only and every gate is green. Iterations 468–470 changed nothing
in the verdicts (468's static class names moved eleven emission hashes but no
status; 469 and 470 were measured and reverted). Next item: the class-body
ordering rung, which needs the analyzer to become order-aware.

### M3 iteration 468: class names come from the entity, not the runtime de-mangler (no PASS change) (2026-11-01)

A class declared through a QUALIFIED path (`class D::Foo` inside `module B`) is
emitted inside a reopening of `D`, so its Crystal name is `B::D::B__D__Foo`, and
the runtime `sp_demangle_class_name` — which strips a segment prefix only when it
matches the PREVIOUS path segment — cannot rebuild Ruby's `B::D::Foo`. The
compiler already answers it: `class_ruby_name` walks the enclosing chain and
takes the segment after the last `__`. `superclass`, `ancestors` and the
`.name`/`.to_s`/`.inspect` arm on a class constant now spell names with it
statically (the runtime de-mangler stays only as the fallback when no user class
resolves). Manifest delta is 11 programs; the targeted run of all eleven gives
no PASS regression, no new DIFF and no status change beyond iteration 466's own
gain, and the probe that started the item now matches CRuby
(`p B::D::Foo.name` is `"B::D::Foo"`). The two remaining co-cases
(`test_compact_path_ancestor_parent`, `test_compact_path_object_parent`) keep
their BUILDFAIL on the next seam: a doubly-qualified path
(`Document::Invoice::Document__Invoice__Line`) whose declaration is emitted in
the wrong module. Gate green. Expected at HEAD: PASS 1,404, DIFF 93 (3
fixable), BUILDFAIL 315, REFUSED 7,345. Recorded in
`experiments/2026-11-01-class-ruby-name-static.md`.

### M3 iteration 467: a reopened declaring type may be a CLASS (1 BUILDFAIL→PASS) (2026-11-01)

`test_module_relative_constant_path` declares `class A::B` inside `module M`
where `A` is a CLASS, and `module N::P` where `N` is a module. Iteration 466's
reopening wrap always wrote `module <leaf>`, so Crystal rejected the first with
`A is not a module, it's a class`. The wrap's keyword now follows the enclosing
type (`comp_class_is_module` on the declaring class index), so it writes
`class A` for a class and `module N` for a module. Manifest delta is exactly 1
program: the target BUILDFAIL→**PASS**, byte-identical to CRuby. Gate green.
Expected at HEAD: **PASS 1,404**, DIFF 93 (3 fixable), BUILDFAIL **315**,
REFUSED 7,345. Recorded in
`experiments/2026-11-01-qualified-declaration-class-enclosing.md`.

### M3 iteration 466: a qualified class declaration is emitted in its declaring module (1 BUILDFAIL→PASS) (2026-11-01)

`test_nested_class_inherits_outer_same_name` used `B::D::Foo` where the class is
declared `class D::Foo` inside `module B`: the uses were spelled
`B::D::B__D__Foo` (the class table's `enclosing_class` comes from the qualified
path, so `cr_emitted_class_name` answers that) while the DECLARATION was placed
by lexical nesting in `module B` (`class B__D__Foo`), so the constant did not
exist. At the nested class/module emission site the body is now opened as
`module <leaf of the class's enclosing name>` inside the current module (a
reopening) when the declaration's constant path is QUALIFIED and names a
different module — so both spellings agree. A first cut wrapped on any name
mismatch and doubled `module C` for a lexically nested class; requiring a
`ConstantPathNode` declaration path fixes that. Manifest delta is 2 programs:
the target BUILDFAIL→**PASS**, byte-identical, with
`test_module_relative_constant_path` keeping BUILDFAIL. A known rendering-only
follow-up (probe): a qualified class rendered by `.name` gives
`B::D::B__D__Foo` where Ruby says `B::D::Foo`, because the runtime demangler
strips only a prefix matching the PREVIOUS path segment. Gate green. Expected at
HEAD: **PASS 1,403**, DIFF 93 (3 fixable), BUILDFAIL **316**, REFUSED 7,345.
Recorded in `experiments/2026-11-01-qualified-class-declaration.md`.

### M3 iteration 465: run `20261101-170453` adopted (1,402 PASS) (2026-11-01)

The driver's delta run at the iteration-463 HEAD is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,402 /
DIFF 93 / EXITDIFF 2 / BUILDFAIL 317 / BUILDTIMEOUT 0 / REFUSED 7,345** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the 1,397 baseline and a CLEAN inventory (`inventory_rc 0`, 93/93: 3 fixable,
69 structural, 21 environmental). Its five transitions are exactly iterations
459 and 462–463, all gains, with no PASS lost:
`test_yield_receiver_builtin_star_plusat_prepend_slice_bang` BUILDFAIL→PASS
(the poly `slice!`), `test_class_superclass` and `test_class_paren_superclass`
REFUSED→PASS (`Klass.superclass` as a class value),
`test_superclass_named_where_header_stands` and
`test_superclass_self_in_class_body` BUILDFAIL→PASS, and
`test_class_paren_superclass` also covers iteration 463's `ancestors` arm. The
baseline diff is those five status rows only and every gate is green. Next item:
the class table's `enclosing_class`/`parent` for a qualified declaration.

### M3 iteration 463: `Klass.ancestors` as an array of class values (1 REFUSED→PASS) (2026-11-01)

The class-value surface beside `superclass`: `test_nested_class_inherits_outer_same_name`
stopped on `A::Foo.ancestors.take(2)`. Crystal types have no `ancestors`, and
Ruby answers the ancestry as Class values rendered by name (`[A::Foo, Foo,
Object, Kernel, BasicObject]`; a class with an include carries it after the
class). `ClassInfo` records the parent chain and the includes, but the ORDER
among includes is Ruby-lookup detail the emitter does not model, so the arm
fires only when no class in the chain includes or prepends anything and keeps
the old path otherwise. It emits a parenthesized `[...] of SpClassName` literal
(the parentheses are required: `[...] of T.first(2)` parses as a type
expression) built from the demangled chain plus `Kernel` and `BasicObject`.
Manifest delta is 2 programs: `test_class_paren_superclass` REFUSED→**PASS**,
while `test_nested_class_inherits_outer_same_name` gets past `ancestors` and
stops on a nested constant-path spelling bug (`class D::Foo` inside `module B`
is used as `B::D::B__D__Foo`; `undefined constant`). Gate green. Expected at
HEAD: **PASS 1,402**, DIFF 93 (3 fixable), BUILDFAIL **317**, REFUSED **7,345**.
Recorded in `experiments/2026-11-01-ancestors-class-values.md`.

### M3 iteration 462: `Klass.superclass` answered as a class value (3 PASS) (2026-11-01)

Three survey-tail programs failed with `undefined method 'superclass' for
X.class`: a Crystal type has no `superclass`, although the chain is static (the
class header already spells the parent). CRuby renders the parent as a Class
value (`Store::Promise::Complete.superclass` is `Store::Promise`,
`Outer::J.superclass` is `Outer::B`, and a class with no explicit parent answers
`Object`). `comp_class_index` resolves the constant and `ClassInfo.parent` is the
parent index; `cr_emitted_class_name` gives its emitted spelling
(`Outer::Outer__B`), which the existing runtime `sp_demangle_class_name` turns
into Ruby's `Outer::B` — so the arm emits
`SpClassName.new(sp_demangle_class_name("<emitted parent>"))` (or
`SpClassName.new("Object")` with no parent index), setting `uses_demangle_class`.
A COMPARISON of the result (`Named.superclass == Base`) needs a class value on
BOTH sides, which the backend does not model; with the arm firing there
`test_class_new_without_block` went REFUSED→DIFF (a wrong `false`), so a
comparison parent keeps the old path and that program keeps its named refusal.
Manifest delta is 4 programs; the targeted run gives three gains and no
degradation: `test_class_superclass` REFUSED→**PASS**,
`test_superclass_named_where_header_stands` and
`test_superclass_self_in_class_body` BUILDFAIL→**PASS** (all byte-identical),
with `test_nested_class_inherits_outer_same_name` staying BUILDFAIL on
`ancestors`. Gate green. Expected at HEAD: **PASS 1,401**, DIFF 93 (3 fixable),
BUILDFAIL **317**, REFUSED **7,346**. Recorded in
`experiments/2026-11-01-superclass-class-value.md`.

### M3 iteration 461: run `20261101-153116` adopted (1,397 PASS) (2026-11-01)

The driver's delta run at the iteration-456 HEAD is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,397 /
DIFF 93 / EXITDIFF 2 / BUILDFAIL 320 / BUILDTIMEOUT 0 / REFUSED 7,347** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the 1,395 baseline and the inventory 93/93 (3 fixable, 69 structural, 21
environmental). Its two transitions are exactly iterations 455 and 456, both
DIFF→PASS, with no PASS lost: `test_primitive_eq_user_class` (the numeric `==`
delegation) and `test_static_class_test_on_array_class_eqq` (a program-defined
`Class#===`). The two rows leave `test/crystal_diff_inventory.tsv` (the driver
recorded `inventory_rc 1`; it is `0` now). Iteration 459's
`yield.slice!` gain landed after the run, so HEAD expects **1,398**. Next item:
the Hash-miss nil boundary, per the previous iteration's measurement.

### M3 iteration 459: `slice!(start, len)` on a poly receiver (1 BUILDFAIL→PASS) (2026-11-01)

The remaining blocker of iteration 458's program was
`yield.slice!(1, 2)`: SpStr has no `slice!` at all, and the existing arm claims
only ARRAY receivers (`sp_slice_bang2`/`sp_slice_bang_r`). Ruby's rule for both
String and Array was probed on ten start/length pairs (`st = start < 0 ? len +
start : start`; nil when `st < 0 || st > len || length < 0`, mutating nothing;
otherwise the run from `st` clamped to the end, with `st == len` answering `""`/
`[]`), and Crystal's `[st, cnt]?` matches it, so the gated
`sp_slice_bang_any` (`uses_slice_bang_poly`) only computes the clamped count and
mutates: `x.replace(...)` for SpStr, `cnt.times { x.delete_at(st) }` for an
`Array(T)`, and a generic arm raising Ruby's NoMethodError. (A bare `Array?`
return type is rejected by Crystal; `x : Array(T) : Array(T)? forall T` is
required.) A two-argument `slice!` on a POLY/UNKNOWN receiver routes through it
with nil-tolerant operands. Manifest delta is exactly 1 program, which becomes
BUILDFAIL→**PASS**, byte-identical on all 17 lines (the `*`, `+@`, zero-argument
`prepend` and `slice!` site kinds together). Gate green. Expected at HEAD:
**PASS 1,398**, DIFF 93 (3 fixable), BUILDFAIL **319**, REFUSED 7,347. Recorded
in `experiments/2026-11-01-slice-bang-poly.md`.

### M3 iteration 458: a zero-argument `prepend` on a poly receiver answers the receiver (no PASS change) (2026-11-01)

The frontier was rebuilt from `scripts/crystal_buildfail_survey.sh` on run
`20261101-141218`: the largest clusters are the parked poly-hash stores and the
tail is singletons. This one is the tail singleton
`test_yield_receiver_builtin_star_plusat_prepend_slice_bang`, whose
`yield.prepend` (no arguments) was emitted as the raw Crystal call and failed
("wrong number of arguments for 'SpStr#prepend'"). CRuby answers the receiver
itself for a String or an Array and raises NoMethodError otherwise, so a gated
`sp_prepend_none(x)` spells exactly that (String/SpStr/Array arms; a generic arm
raising Ruby's NoMethodError) and a zero-argument `prepend` on a POLY/UNKNOWN
receiver routes through it. Manifest delta is exactly 1 program, which stays
**BUILDFAIL** on the next seam (`yield.slice!(1, 2)`: SpStr has no `slice!` at
all), so this rung removes one of that program's two blockers with no status
change, no PASS regression and no new DIFF. Gate green. Expected at HEAD:
**PASS 1,397**, DIFF **93** (3 fixable), BUILDFAIL 320, REFUSED 7,347. Recorded
in `experiments/2026-11-01-prepend-noargs-poly.md`.

### M3 iteration 456: a program's own `Class#===` decides every class test (1 DIFF→PASS) (2026-11-01)

`test_static_class_test_on_array_class_eqq` reopens `class Class` with
`def ===(other) = true`, so CRuby answers true for every `K === v` (including
`Hash === a` and `Integer === a`, and the trailing `unless Integer === a` never
runs). The emitter folded those two to `a.is_a?(Hash)` / `a.is_a?(Int)` — the
narrowing fold from the `Klass === x` rung — so they answered false and the
`unless` line printed. The reopening is emitted as the module `Class__reopen`,
whose `===` nothing could call (a module's instance method has no receiver
here). That module is now emitted with `extend self`, which makes its instance
methods callable as module functions, and before the static folds a `K === v`
whose receiver is a class constant and whose program defines `Class#===` is
emitted as `Class__reopen.===((v))` (operand read nil-tolerantly: Ruby's `===`
never raises on nil). Manifest delta is exactly 1 program: the target
DIFF→**PASS**, byte-identical to CRuby on all three lines including the
suppressed `unless`. Gate green. Expected at HEAD: **PASS 1,397**, DIFF **93**
(3 fixable), BUILDFAIL 320, REFUSED 7,347. Recorded in
`experiments/2026-11-01-class-reopen-eqq.md`.

### M3 iteration 455: a numeric `==` delegates to the other operand's `==` (1 DIFF→PASS) (2026-11-01)

`test_primitive_eq_user_class` differed on ONE line: `5 == Wrapper.new(5)` is
true in CRuby and false in the emitted `5_i64 == Wrapper.new(5_i64)`. CRuby's
`Integer#==` (and `Float#==`) is `rb_equal(other, self)` for a non-Numeric
operand — it calls the OTHER operand's `==` with the number — while Crystal's
`Int#==` is simply false for a non-number; `String#==`, `Symbol#==` and `nil#==`
do not delegate, and those lines already agreed. `cr_emit_binop`'s comparison
block now emits `(<arg>) == (<recv>)` for `==`/`!=` with an Int/BigInt/Float
receiver, a user-object argument and a side-effect-free receiver (a literal or a
local read, so swapping the evaluation order cannot be observed). The same
spelling keeps the sibling `Box` class correct: its emitted `==` parameter is
narrowed (`(String | SpStr)?`), so Crystal resolves `box == 5` to `Object#==`
(false), which is what Ruby's `Box#==(5)` answers through `other.is_a?(Box)`.
Manifest delta is exactly 1 program: the target DIFF→**PASS**, byte-identical on
all 50 lines (both directions, every primitive, and `!=`). Gate green. Expected
at HEAD: **PASS 1,396**, DIFF **94** (4 fixable), BUILDFAIL 320, REFUSED 7,347.
Recorded in `experiments/2026-11-01-numeric-eq-delegation.md`.

### M3 iteration 454: run `20261101-141218` adopted (1,395 PASS) (2026-11-01)

The driver's delta run at the iteration-453 HEAD is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,395 /
DIFF 95 / EXITDIFF 2 / BUILDFAIL 320 / BUILDTIMEOUT 0 / REFUSED 7,347** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the 1,391 baseline and the inventory 95/95 (5 fixable, 69 structural, 21
environmental). Its four transitions are exactly iterations 450–453, all
DIFF→PASS, with no PASS lost: `test_array_zip_empty_hash_arg` (the Hash argument
of `zip`), `test_optional_float_operand_hold` (multi-`%p` formats and printed
nil elements), `test_optional_format_operand_hold` (a `%` over a nilable global)
and `test_route_bang_to_s_arg` (the `to_s` handle). The four rows leave
`test/crystal_diff_inventory.tsv` (the driver recorded `inventory_rc 1`; it is
`0` now), so the baseline diff is those four status rows only and every gate is
green. Next item: the remaining 5 fixable DIFF rows.

### M3 iteration 453: `to_s` handed to a `String | SpStr` parameter keeps the handle (1 DIFF→PASS) (2026-11-01)

`test_route_bang_to_s_arg` printed `"b"` where CRuby prints `"b!"`:
`grow(t.strip!.to_s)` handed the callee a Crystal String (a COPY of the buffer),
so the append never reached `t`. Ruby's `String#to_s` answers the receiver
itself, and the backend's mutable String (SpStr) IS that String; the callee's
parameter is already spelled `String | SpStr` (the mutation pin), so it can take
the handle. A probe showed the plain-local shape was already emitted as the
handle but a MUTATOR answer was not — and that shape is not a plain identity:
Ruby's mutators answer nil when they changed nothing, and `nil.to_s` is a FRESH
`""` (an append to it must not touch the receiver), while a mutator that did
change the string answers self. `cr_arg_is_spstr_param` (mirroring
`cr_arg_is_spstr_array_param`) finds the argument position, and a zero-argument
`to_s` there now emits the gated `sp_mut_to_s(<recv>)`, whose overloads answer
`v.nil? ? "" : v` for `SpStr?`, the value for a String and `to_s` otherwise.
Manifest delta is exactly 1 program: the target DIFF→**PASS**, byte-identical to
CRuby. Gate green. Expected at HEAD: **PASS 1,395**, DIFF **95** (5 fixable),
BUILDFAIL 320, REFUSED 7,347. Recorded in
`experiments/2026-11-01-to-s-spstr-param-identity.md`.

### M3 iteration 452: `String#%` with a nilable global argument (1 DIFF→PASS) (2026-11-01)

`test_optional_format_operand_hold` raised `NilAssertionError` before printing
anything: `p(counted() % SpGlob.n.not_nil!)`. `$n` is only assigned
conditionally, so the analyzer keeps the global's kind `Int` while the emitted
slot is `Int64?` and every non-nil-tolerant read asserts — but Ruby's format
takes nil (`"%p|" % nil` is `"nil|"`, `"%s" % nil` is `"|"`), and the receiver
is a METHOD, so iteration 451's literal-format rewrite cannot see the format
(Crystal's sprintf also has no `%p`). A gated `sp_percent_any(fmt, v)` spells
Ruby's `%p` (`gsub("%p","%s")` over `.inspect`) and takes nil through Crystal's
`%`; a one-argument `%` on a String receiver whose argument is a GLOBAL read
with a concrete (therefore nilable) slot now routes through it, reading the
argument nil-tolerantly. The global lookup reuses the emitted table and skips a
boxed slot. (`cr_emit_recv` resets `g->nil_ok`, so the flag is re-set right
before the argument emission — the first cut still asserted.) Manifest delta is
exactly 1 program: the target DIFF→**PASS**, byte-identical to CRuby. Gate
green. Expected at HEAD: **PASS 1,394**, DIFF **96** (6 fixable), BUILDFAIL 320,
REFUSED 7,347. Recorded in `experiments/2026-11-01-percent-nilable-global.md`.

### M3 iteration 451: `format("%p|%p", …)` and printing a nilable array element (1 DIFF→PASS) (2026-11-01)

`test_optional_float_operand_hold` printed two lines and died with
`Malformed format string - %'p'`: the format arm handled only the exact
single-directive `format("%p", x)`. Hand-patching the emitted `.cr` isolated
three seams, and patching all three made the program byte-identical: (1) a
multi-directive `%p` format, (2) the single-`%p` argument read asserting on a
nilable slot although `.inspect` answers Ruby's `"nil"` for nil, and (3) a
nilable value inside an ARRAY literal that is only being printed (`p [$gf, g]`
asserted, while Ruby prints `[nil, 1]`; the nil-use tally already treats such an
element as safe, the emission did not). `cr_fmt_p_inspect` rewrites a literal
format whose conversions are all BARE into its `%s` form and records which
1-based argument takes `.inspect` (answering 0 for formats with no `%p`, so
every other format keeps its emission; a padded `%p` keeps the old path). Both
`%p` emissions read their argument nil-tolerantly, and the non-empty
array-literal arm sets `g->nil_ok` for its elements when the literal is a direct
argument of `p`/`puts`/`print`/`pp`. Manifest delta is 4 programs; a targeted
run of all four gives exactly the target DIFF→**PASS**, byte-identical to CRuby
on all nineteen lines, with the other three holding their statuses. Gate green.
Expected at HEAD: **PASS 1,393**, DIFF **97** (7 fixable), BUILDFAIL 320,
REFUSED 7,347. Recorded in
`experiments/2026-11-01-format-percent-p-multi.md`.

### M3 iteration 450: `Array#zip` with a Hash argument (1 DIFF→PASS) (2026-11-01)

`test_array_zip_empty_hash_arg` produced no stdout at all: `[1, 2].zip({})` was
emitted with the raw Hash argument and Crystal's `zip` reads its argument
positionally, so the binary died with `Index out of bounds` inside
`hash.cr`. Ruby enumerates a Hash as its `[key, value]` pairs and pads a short
argument with nil, which is Crystal's `zip?`. Both `zip` arms now materialize a
Hash argument as `(<arg>).to_a.map { |kv| [kv[0], kv[1]] }` and take the
padding form (`zip?`, or `sp_zip_pad` in the block arm). Three shapes the test
exercises had to be covered: the parenthesis through which `zip(({}))` passes
(the hash test peeks), a POLY receiver — `[[1], [2]].map { |a| a.zip({}) }`
types its block parameter `poly` although the element is an Array — and the
block form's own all-Arrays guard. Manifest delta is exactly 1 program: the
target DIFF→**PASS**, byte-identical to CRuby on all nine lines including the
block form's yields. Gate green. Expected at HEAD: **PASS 1,392**, DIFF **98**
(8 fixable), BUILDFAIL 320, REFUSED 7,347. Recorded in
`experiments/2026-11-01-zip-hash-argument.md`.

### M3 iteration 449: run `20261101-131056` adopted (1,391 PASS) (2026-11-01)

The driver's delta run at the iteration-448 HEAD is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,391 /
DIFF 99 / EXITDIFF 2 / BUILDFAIL 320 / BUILDTIMEOUT 0 / REFUSED 7,347** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the 1,388 baseline and the inventory 99/99 (9 fixable, 69 structural, 21
environmental). Its three transitions are exactly iterations 445 and 448, all
DIFF→PASS, with no PASS lost: `test_poly_string_append_integer` and
`test_string_lshift_int_codepoint` (the `s << int` codepoint rule) and
`test_string_replace_prepend_insert_clear` (the negative-`insert` rule). The
three rows leave `test/crystal_diff_inventory.tsv` (the driver recorded
`inventory_rc 1` for them; it is `0` now, 102 rows over the 99 DIFFs), so the
baseline diff is those three status rows only. Next item: the remaining 9
fixable DIFF rows.

### M3 iteration 448: `String#insert` with a negative index (1 DIFF→PASS) (2026-11-01)

`test_string_replace_prepend_insert_clear` printed six of its seven lines and
died on `s5.insert(-2, "X")`: the emitted `SpStr#insert` slices with the raw
index (`s[0, i] << other << s[i..]`), so a negative index reached Crystal's
`String#[]` as a NEGATIVE COUNT ("Negative count: -2"). CRuby's rule is
`pos = i < 0 ? len + i + 1 : i` with `IndexError("index N out of string")` past
either end (measured: -1 is the end, -2 lands before the last character, -len-1
is the start, and +len..+len+1 are the two out-of-range texts). The mutable-
String mutator block gains an `insert` arm emitting the gated
`sp_mut_insert(s, i, other)`, which applies that rule and then calls the
existing `SpStr#insert`; `s.size` is Ruby's character count and `IndexError` is
Crystal's own class, so nothing else is declared. The unconditional
`SpStr#insert` body is untouched. Manifest delta is 4 programs; a targeted run
of all four gives exactly the target DIFF→**PASS**, byte-identical to CRuby,
with two baselined PASSes holding and one BUILDFAIL unchanged. Gate green.
Expected at HEAD: **PASS 1,391**, DIFF **99** (9 fixable), BUILDFAIL 320,
REFUSED 7,347. Recorded in
`experiments/2026-11-01-string-insert-negative-index.md`.

### M3 iteration 445: `s << int` appends the codepoint, not its digits (2 DIFF→PASS) (2026-11-01)

`test_string_lshift_int_codepoint` (issue #882) was a DIFF because a mutable
String's `<<` went through `sp_mut_shovel`, whose `SpStr#<<` does
`@io << other.to_s` — the DECIMAL DIGITS (`"hello" << 33` gave "hello33" where
Ruby answers "hello!"). Ruby's `String#<<` with an Integer appends that
codepoint's UTF-8 character, and an out-of-range value raises
`RangeError("1114112 out of char range")`, while Crystal's `Int#chr` raises
`ArgumentError` with a different text. `cr_emit_str_append_arg` now wraps an
Integer argument of the `sp_str_shovel`/`sp_mut_shovel`/`sp_mut_concat` arms in
the gated `sp_str_chr_of(n : Int) : Char`, which checks Ruby's range and then
answers `n.chr`; `RangeError` is declared by the existing conversion block, so
that block also tags on `uses_str_chr_of`. Ruby's `String#concat(Integer)` has
the same rule (measured), so `concat` takes the same spelling. The `SpStr#<<`
runtime body is untouched (a Char already reaches it as the character), so
programs that never append an Integer to a mutable String are unaffected.
Manifest delta is 3 programs; a targeted run of all three gives two DIFF→**PASS**
(`test_string_lshift_int_codepoint` and `test_poly_string_append_integer`, whose
`a << -1` now raises Ruby's RangeError and `c << 0x3042` appends あ), with
`test_string_append_boxed_integer` keeping its BUILDFAIL and no PASS regression.
Gate green. Expected at HEAD: **PASS 1,390**, DIFF **100** (10 fixable),
BUILDFAIL 320, REFUSED 7,347. Recorded in
`experiments/2026-11-01-shovel-int-codepoint.md`.

### M3 iteration 444: run `20261101-120700` adopted (1,388 PASS) (2026-11-01)

The driver's delta run at the iteration-443 HEAD is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,388 /
DIFF 102 / EXITDIFF 2 / BUILDFAIL 320 / BUILDTIMEOUT 0 / REFUSED 7,347** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the 1,380 baseline and the inventory 102/102 (11 fixable, 70 structural, 21
environmental). Its eight transitions are exactly iterations 436–443, all
BUILDFAIL→PASS or DIFF→PASS, with no PASS lost:
`test_block_next_value_join`, `test_issue_3227_container`,
`test_array_concat_nil_operand`, `test_stored_filter_enumerator_with_index`,
`test_range_blockless_sort_by_enumerator`,
`test_each_with_index_to_a_ignores_block`,
`test_array_new_size_before_literal_fill` and `test_boxed_string_to_i_cruby`.
The three DIFF→PASS rows leave `test/crystal_diff_inventory.tsv` (the driver
recorded `inventory_rc 1` for them), so the file is 105 rows over the 102
DIFFs. The baseline diff is those eight status rows only and every gate is
green. Next item: the remaining 11 fixable DIFF rows and the concat
element-type programs.

### M3 iteration 443: Ruby's underscore-tolerant `String#to_i` on a boxed value (1 DIFF→PASS) (2026-11-01)

`test_boxed_string_to_i_cruby` was a DIFF because the boxed helper
`sp_to_i_any(x : String)` used Crystal's `to_i64`, which stops at the first
underscore, while Ruby's `String#to_i` reads a single `_` BETWEEN digits
(`"1_000"` is 1000, `"7__8"` is 7, `" -12_3x"` is -123). Probed: the typed arm
already agrees (`sp_to_i_arg` → `sp_int_scan`, whose underscore arm requires a
preceding and a following digit under the base), so only the boxed spelling was
wrong. `sp_to_i_any` now calls the same non-strict scan, and the block holding
`sp_int_scan`/`sp_conv_base`/`TypeError`/`RangeError` also tags on
`uses_to_i_any`. Past the Int64 word both spellings still raise `RangeError`
where CRuby answers a Bignum (the test records that limitation). Manifest delta
is 9 programs (every `sp_to_i_any` emitter now carries `sp_int_scan`); a
targeted run of all nine gives exactly the target DIFF→**PASS**, byte-identical
to CRuby, plus iteration 436's still-un-adopted `test_block_next_value_join`
BUILDFAIL→PASS, with no PASS regression and no other move. Gate green. Expected
at HEAD: **PASS 1,388**, DIFF **102** (11 fixable), BUILDFAIL 320, REFUSED
7,347. Recorded in `experiments/2026-11-01-boxed-to-i-underscore.md`.

### M3 iteration 442: `Array.new`'s negative-size message (1 DIFF→PASS) (2026-11-01)

`test_array_new_size_before_literal_fill` was a DIFF with exactly one wrong
byte-range: the evaluation order its name is about already agreed, and the only
difference was Crystal's `ArgumentError` text (`"Negative array size: -1"`)
against Ruby's (`"negative array size"`). Ruby also evaluates the FILL value
before the size check (the probe log reads `:size, :fill` for the failing call),
so a check must come after both operands. A gated helper
`sp_arr_new(n : Int, v : T) : Array(T) forall T` raises Ruby's text and then
calls `Array(T).new(n, v)`; Crystal evaluates call arguments left to right, so
the order matches. The emitter takes the helper only for a two-argument
`Array.new` on the builtin `Array` constant with an Int/BigInt size that is not
a literal non-negative Integer, so the common `Array.new(2, x)` spelling does
not move. Manifest delta is 2 programs: the target DIFF→**PASS**, byte-identical
to CRuby, and `test_narrowed_element_local_pin`, which keeps its PASS status. No
regression, no new DIFF. Gate green. Expected at HEAD: **PASS 1,387**, DIFF
**103** (12 fixable), BUILDFAIL 320, REFUSED 7,347. Recorded in
`experiments/2026-11-01-array-new-negative-size-message.md`.

### M3 iteration 441: `to_a`/`entries` never call a block (1 DIFF→PASS) (2026-11-01)

`test_each_with_index_to_a_ignores_block` was a DIFF because the emitter passed
the user's block on to Crystal's `to_a(&)`, which MAPS, while Ruby's
`Array#to_a`/`Enumerable#entries` take no block at all and never call one (the
program's `calls` counter must stay 0). The blockless `each_with_index` had
already been materialized to `...each_with_index().to_a`, so the user's `.to_a { }`
became a second, mapping `to_a`. Probed: the block is already dropped for
Array-typed receivers but not for a Hash receiver (`h.to_a { }` also maps in
Crystal), so the rule belongs to the method, not the chain. `to_a`/`entries`
with zero arguments and a block whose name is not a user method now emit the
receiver alone; that subsumes iteration 440's Range#sort_by special case (the
range program re-ran PASS). Manifest delta is exactly 1 program (only four
top-level tests pass a block to `to_a`/`entries`; two refuse earlier):
DIFF→**PASS**, byte-identical to CRuby including `calls == 0`. A 42-program
targeted run gives no PASS regression and no other move. Gate green. Expected
at HEAD: **PASS 1,386**, DIFF **104** (13 fixable), BUILDFAIL 320, REFUSED
7,347. Recorded in `experiments/2026-11-01-to-a-ignores-block.md`.

### M3 iteration 440: a blockless `Range#sort_by` enumerator (1 BUILDFAIL→PASS) (2026-11-01)

Crystal's `Range` has no `sort_by` (nor `sort`: both live on `Indexable`, not on
the Enumerable face a Range exposes), so `test_range_blockless_sort_by_enumerator`
failed for both forms. Ruby's blockless `sort_by` answers an Enumerator over the
elements, and the backend represents a Range Enumerator eagerly (the same model
the blockless `Range#each` arm uses). `sort_by` with zero arguments on a
`TY_RANGE`/`RangeNode` receiver now emits `(recv).to_a.sort`, and with a block
`(recv).to_a.sort_by { }`; the stored-enumerator desugar from iteration 439
already rewrites `e.each { }`/`.with_index { }` into that block form. Two seams
followed from CRuby's answers (measured): `Enumerator#to_a` IGNORES a block while
Crystal's `to_a(&)` maps, so `to_a`/`entries` with a block over this value drops
the block; and the render-position `.class` of a local bound to the blockless
call answers `SpClassName.new("Enumerator")`, since the value is the materialized
Array. Manifest delta is exactly 1 program (the target was already emitted as a
BUILDFAIL; no other corpus program calls `sort_by` on a Range): BUILDFAIL→**PASS**,
byte-identical to CRuby. A targeted run of 157 programs (every top-level test
mentioning `sort_by` plus the Range-walking tests) gives exactly this one
transition, no PASS regression, no new DIFF. Gate green. Expected at HEAD:
**PASS 1,385**, BUILDFAIL 320, REFUSED 7,347. Recorded in
`experiments/2026-11-01-range-blockless-sort-by.md`.

### M3 iteration 439: a stored blockless `select`/`reject` driven by `.with_index` (1 BUILDFAIL→PASS) (2026-11-01)

`test_stored_filter_enumerator_with_index` stores a blockless stage call and
drives it later (`e = h.select; e.with_index { |kv, i| i.odd? }`, and the same
for `Array#select`/`#reject` and the `send(:select)` rewrite). A blockless
`select` has no Crystal value, so the stage local could not be built. The
`desugar_hash_iter_with_index` walk already lowered `<stage>.with_index { }`
into a counter-driven walk, but it accepted only a direct `CallNode` receiver
and treated an empty argument list as real arguments. `hwi_stored_value` now
resolves a receiver local that is written exactly once and read exactly once
(name-wide counts, so any same-named local elsewhere blocks the transform) to
the call it was bound from, through `ParenthesesNode`; the argument test is
"a non-empty argument list", so `h.select` and the rewrite's `h.select()` both
qualify; a STORED `select`/`filter`/`reject` joins the
one-block-call-per-element set (a direct one stays with the typed emitter), and
the stored local's now-dead initializer is replaced by `nil` so the blockless
stage is never emitted and the receiver runs once. `each` over a stored stage
stays out. The change is in the shared analyzer desugar, so `make test`
validates the C corpus. It landed in the `checkpoint` commit `3a6e41265`; this
iteration re-validated it. Manifest delta is exactly 1 program: the target
BUILDFAIL→**PASS**, byte-identical to CRuby. A re-run of all 109 top-level
`with_index` programs (the whole blast radius) gives exactly this one
transition, no PASS regression, no new DIFF. Gate green. Expected at HEAD:
**PASS 1,384**, BUILDFAIL 321, REFUSED 7,347. Recorded in
`experiments/2026-11-01-stored-filter-with-index.md`.

### M3 iteration 438: concat with a nilable array operand (1 PASS) (2026-11-01)

`test_array_concat_nil_operand` binds `x = maybe_array(false)`, whose method has
a nil branch: Crystal infers `Array(Int64)?`, and `a.concat(x)` has no overload
for the union (Ruby raises TypeError for the nil argument). `cr_local_write_call`
resolves the call behind a local's single write, and `cr_local_write_may_nil`
asks the analyzer's tail-nil walk (`an_tail_answers_nil`) plus
`ret_obj_may_nil`; a one-argument blockless `concat` on an array then emits an
explicit nil guard that raises Ruby's `no implicit conversion of nil into Array`
for the nil arm and keeps the raw concat otherwise, so a non-matching array arm
still keeps its honest build error. `TypeError` is gated. Manifest delta is
exactly 1 program: `test_array_concat_nil_operand` BUILDFAIL→**PASS**,
byte-identical to CRuby; no other emission moved, no PASS regression, no new
DIFF. Gate green. Expected at HEAD: **PASS 1,383**, BUILDFAIL 322, REFUSED
7,347. Recorded in `experiments/2026-11-01-concat-nil-operand.md`.

### M3 iteration 437: a mixed String/SpStr literal: element size, sort and class (1 PASS) (2026-11-01)

`test_issue_3227_container` reads elements of `box = [a, "z", 1]` (a stored
`+"abc"` handle next to plain Strings) and had four seams on that element
union: `.length` (no single Crystal overload), `["b", seed, "a"].sort` (`<=>`
on `SpStr | String` fails inside `slice/sort.cr`), `seed * 2` (`SpStr` has no
`*`) and `p box[0].class` (Crystal names the wrapper `SpStr`; Ruby answers
`String`). `cr_mixed_literal_elem` (via `cr_array_literal_of`) recognises an
element read of a heterogeneous literal or of a local bound to one and routes
`size`/`length` through `sp_len_any`; `cr_literal_mixes_str` recognises a
literal mixing a plain String with an `SpStr`-emitted element and routes
`sort`/`sort!`/discarded `min`/`max` through `sp_cmp_any` (which gained a
`String|SpStr` arm); `String#*` on a definite `SpStr` uses the gated
`sp_str_mul`; and render-position `.class` on a value that may be `SpStr` uses
the gated `sp_class_of_mut`. All helpers are gated, so `crystal_runtime.h` is
untouched. Manifest delta is 19 programs: `test_issue_3227_container`
BUILDFAIL→**PASS**, byte-identical to CRuby; thirteen PASSes and one baselined
DIFF hold; five BUILDFAILs stay BUILDFAIL. No PASS regression; no new DIFF.
Gate green. Expected at HEAD: **PASS 1,382**, BUILDFAIL 323, REFUSED 7,347.
Recorded in `experiments/2026-11-01-mixed-literal-str.md`.

### M3 iteration 436: to_i on a yield-bound local answers Ruby's nil as 0 (1 PASS) (2026-11-01)

`v = yield e` is typed `Int64 | Nil` by Crystal even when the analyzer typed the
yield `Int`; `v.to_i` was raw, and Crystal's Nil has no `to_i` (Ruby's
`nil.to_i` is 0). `cr_local_binds_yield` recognises a local whose single write is
a `yield` expression; the poly `to_i` arm (`sp_to_i_any`) now also fires for it,
and `sp_to_i_any` gained a `Nil` arm answering `0_i64` (its String arm is
already Ruby-lenient; other kinds keep Ruby's NoMethodError). Manifest delta is 9
programs: `test_block_next_value_join` BUILDFAIL→**PASS**, byte-identical to
CRuby; the four baselined PASSes in the set hold;
`test_boxed_string_to_i_cruby` keeps its baselined DIFF and the three other
BUILDFAILs stay BUILDFAIL. No PASS regression; no new DIFF. Gate green. Expected
at HEAD: **PASS 1,381**, BUILDFAIL 324, REFUSED 7,347. Recorded in
`experiments/2026-11-01-yield-to-i.md`.

### M3 iteration 435: run `20261101-050157` adopted (1,380 PASS) (2026-11-01)

The driver's full delta run at the iteration-434 HEAD reports **PASS 1,380 /
DIFF 105 / EXITDIFF 2 / BUILDFAIL 325 / BUILDTIMEOUT 0 / REFUSED 7,347** over
9,159 programs, with the corpus gate 0 regressions against the 1,376 baseline
and the inventory 105/105 (14 fixable, 70 structural, 21 environmental). Its
four transitions are exactly iterations 431–434, all BUILDFAIL→PASS:
`test_io_stdout_tty_chain` (IO#isatty), `test_boxed_match_user_method` (poly
`match?`), `test_time_predicates_getgm` (Time#getgm) and
`test_file_pipe_io_operand` (File.pipe?); no PASS was lost.
`test/crystal_corpus_baseline.txt` is re-baselined from this run with the
previous row order kept, so the diff is only the four status rows. HEAD now
equals the adopted counts.

### M3 iteration 434: File.pipe? accepts a path or an IO (1 PASS) (2026-11-01)

`File.pipe?(r)` with `r` an open `IO.pipe` descriptor failed
(`undefined method 'pipe?' for File.class`). Ruby's `File.pipe?` accepts a path
(true for a FIFO, false for a missing path) and an open IO (checks the
descriptor). A `pipe?` class method on the builtin `File` constant now emits the
gated `sp_file_pipe_p(arg)`: a String arm asks `File.info(x).type.pipe?` and
answers false on `File::NotFoundError` (Ruby's ENOENT answer); an
IO::FileDescriptor arm asks `x.info.type.pipe?`. A user-defined `File` class
keeps its own method (`comp_class_index("File") < 0` gates the arm). Manifest
delta is exactly 1 program: `test_file_pipe_io_operand` BUILDFAIL→**PASS**,
byte-identical to CRuby. No other emission moved; no new DIFF. Gate green.
Expected at HEAD: **PASS 1,380**, BUILDFAIL 325, REFUSED 7,347. Recorded in
`experiments/2026-11-01-file-pipe.md`.

### M3 iteration 433: Time#getgm is #utc under another name (1 PASS) (2026-11-01)

`t.getgm` failed (`undefined method 'getgm' for Time`). Ruby's
`getgm`/`getutc` answer a new Time in UTC; Crystal spells that `to_utc`. The
zero-argument Time zone-conversion arm now also covers `getgm` and `getutc`,
both emitting `.to_utc` (the in-place `gmtime` stays refused by the receiver
table, since Crystal's Time is immutable). Manifest delta is exactly 1 program:
`test_time_predicates_getgm` BUILDFAIL→**PASS**, byte-identical to CRuby. No
other emission moved; no new DIFF. Gate green. Expected at HEAD: **PASS 1,379**,
BUILDFAIL 326, REFUSED 7,347. Recorded in
`experiments/2026-11-01-time-getgm.md`.

### M3 iteration 432: match? on a poly receiver dispatches at run time (1 PASS) (2026-11-01)

`test_boxed_match_user_method` calls `x.match?(/ab/)` where `x` is a poly
parameter (String, Symbol, or a user class with its own `match?`). The arm only
handled a String/Regex receiver via `sp_match_p`, so the generic path emitted
`x.match?(...)` and the String call site failed (Crystal has no
`String#match?`). With one String/Regex pattern and a Poly/Unknown (or
emitted-union) receiver, the call now goes through the gated
`sp_match_any(recv, pat)`: String/SpStr/Symbol/Regex arms reuse `sp_match_p`;
Nil and the common scalar/container builtins raise Ruby's NoMethodError; the
generic arm calls the receiver's OWN `match?` (the body is monomorphized per
call site, so a user method resolves). Manifest delta is exactly 1 program:
`test_boxed_match_user_method` BUILDFAIL→**PASS**, byte-identical to CRuby. No
other emission moved; no new DIFF. Gate green. Expected at HEAD: **PASS
1,378**, BUILDFAIL 327, REFUSED 7,347. Recorded in
`experiments/2026-11-01-poly-match.md`.

### M3 iteration 431: IO#isatty is #tty? under another name (1 PASS) (2026-11-01)

`STDERR.isatty` failed (`undefined method 'isatty' for IO::FileDescriptor`);
Crystal spells the predicate `tty?` and Ruby has both names. A zero-argument
`isatty` on an IO receiver (`srt == TY_IO` or an IO global constant) now emits
`(recv).tty?`, unless a user method owns the name. Manifest delta is exactly 1
program: `test_io_stdout_tty_chain` BUILDFAIL→**PASS**, byte-identical to CRuby
(the harness redirects the streams, so both predicates answer false). No other
emission moved; no new DIFF. The mutable-value Hash ivar prototype is recorded
in `experiments/2026-11-01-mutable-hash-ivar-probe.md`: it makes the class
consistent but the program then stops on the union HASH STORE, which needs the
parked poly-hash model; moved no status and was reverted. Gate green. Expected
at HEAD: **PASS 1,377**, BUILDFAIL 328, REFUSED 7,347. Recorded in
`experiments/2026-11-01-io-isatty.md`.

### M3 iteration 430: run `20261101-035803` adopted (1,376 PASS) (2026-11-01)

The driver's full delta run at the iteration-429 HEAD reports **PASS 1,376 /
DIFF 105 / EXITDIFF 2 / BUILDFAIL 329 / BUILDTIMEOUT 0 / REFUSED 7,347** over
9,159 programs, with the corpus gate 0 regressions against the 1,371 baseline
and the inventory 105/105 (14 fixable, 70 structural, 21 environmental). Its
five transitions are exactly iterations 426–429, all BUILDFAIL→PASS:
`test_bang_result_through_shared_handle` (String#swapcase!),
`test_nil_time_return_narrow_logic` (nilable `&&` left),
`test_append_hash_literal_through_untyped_index` and
`test_append_through_reader_reached_twice` (union element-op split plus
`Array(SpStr)` ivars), and `test_issue_3298` (String push into Array(SpStr) and
puts' newline rule); no PASS was lost. `test/crystal_corpus_baseline.txt` is
re-baselined from this run with the previous row order kept, so the diff is only
the five status rows. HEAD now equals the adopted counts.

### M3 iteration 429: a String pushed into an Array(SpStr), and puts' newline rule (1 PASS) (2026-11-01)

`test_issue_3298` (`@cookies = [+""]`, declared `Array(SpStr)` by iteration
428) failed on `@cookies.push(line)` with a plain String; after that it printed
an extra blank line because Crystal's generic `puts(obj)` always adds a newline
while Ruby's adds one only when the string does not already end with `\n`. A
push (`<<`/`push`/`unshift`) of a String/StrBuf into a receiver whose emitted type
is `Array(SpStr)` now wraps the argument in `SpStr.wrap(...)`; `puts` with one
definite SpStr argument emits `puts((arg).to_s)`, selecting the String overload
whose trailing-newline rule matches Ruby. Manifest delta is 10 programs: the
target BUILDFAIL→**PASS** (byte-identical to CRuby), the eight baselined PASSes
in the set hold, and `test_string_append_boxed_integer` keeps BUILDFAIL. No PASS
regression; no new DIFF. Gate green. Expected at HEAD: **PASS 1,376**, BUILDFAIL
329, REFUSED 7,347. Recorded in
`experiments/2026-11-01-spstr-array-push-puts.md`.

### M3 iteration 428: a union element op split + a mutable-string array ivar (2 PASS) (2026-11-01)

`folder = fetch_any(1)` is a `Hash | Jar` union, so `folder["devices"]` is
`Array(SpValue) | String`; a `<<`/`concat` on it relied on Crystal's overload
unification, which picks the generic `(Array(T), v : T)` with a union element and
fails (measured in `experiments/2026-11-01-union-shovel.md`). The receiver is now
split at the call site (`cr_union_elem_recv` + `cr_emit_union_elem_op`): the
`Array(SpValue)` arm boxes (or `sp_concat_any`s), a string-ish argument appends
on the `SpStr` arm, and the immutable-String/nil/non-String arms raise at the use
site; the receiver is evaluated once, then the argument in the taken arm. The
first program then failed on a class's `@items = [+"x"]`: the literal is
`Array(SpStr)` but the declaration said `Array(String)`;
`cr_ivar_spstr_array` now spells such an ivar `Array(SpStr)`. Manifest delta is 5
programs: `test_append_hash_literal_through_untyped_index` and
`test_append_through_reader_reached_twice` BUILDFAIL→**PASS**;
`test_inner_container_alias_string_mutated` (baselined PASS) holds; two others
keep BUILDFAIL with changed emission
(`test_hash_each_value_into_mutable_string_param` now stops on its
`Hash(String, String)#[]= SpStr`). No PASS regression; no new DIFF. Gate green.
Expected at HEAD: **PASS 1,375**, BUILDFAIL 330, REFUSED 7,347. Recorded in
`experiments/2026-11-01-union-elem-split.md`.

### M3 iteration 427: a nilable left of `&&` answers nil, not its truthy type (1 PASS) (2026-11-01)

`def self.maybe(s); (s && Time.at(0).utc) || nil; end` answers `Time | Nil` in
Ruby (a `String?` left's only falsy value is nil), but Crystal types
`s && time` as `String? | Time`, so a caller's `else` arm after `a.nil?` is
`String | Time` and `.year` failed. The `&&` arm now emits
`(left ? right : nil)` when the left is a known nilable local/parameter of a
non-Bool kind (not Poly/Unknown): the truthy arm's type is dropped and nil
represents the falsy path, which is exact for a non-Bool nilable value. Bool
lefts keep the plain `&&`. Manifest delta is 4 programs:
`test_nil_time_return_narrow_logic` BUILDFAIL→**PASS** (byte-identical to CRuby);
the three baselined PASSes in the set hold. No PASS regression; no new DIFF. The
union-`<<` case-split retry is recorded in
`experiments/2026-11-01-union-shovel.md` (it builds but exposes the union concat
and mutable-value Hash seams, so it was reverted). Gate green. Expected at HEAD:
**PASS 1,373**, BUILDFAIL 332, REFUSED 7,347. Recorded in
`experiments/2026-11-01-nilable-and-left.md`.

### M3 iteration 426: String#swapcase! on a shared mutable handle (1 PASS) (2026-11-01)

`u.swapcase!` on an `SpStr` read out of a shared Hash failed (SpStr carries
every in-place mutator the emitter routes to it, but not swapcase!). A
`swapcase!` arm for a definite SpStr emits the gated
`sp_str_swapcase_bang(s : SpStr)`, which flips each character's case through the
same Ruby-exact predicate `sp_str_swapcase` uses, answers nil when nothing
changed, and otherwise replaces the buffer on the receiver (keeping its identity
for the shared handle). A user-defined `swapcase!` is left alone. Manifest delta
is exactly 1 program: `test_bang_result_through_shared_handle`
BUILDFAIL→**PASS** (byte-identical to CRuby on all sixteen lines). No other
emission moved; no new DIFF. The abandoned union-`<<` experiment is recorded in
`experiments/2026-11-01-union-shovel.md`: Crystal unifies the generic
`(Array(T), v : T)` element with the argument, so a universal fallback does not
rescue a union receiver — the union must be split at the call site. Gate green.
Expected at HEAD: **PASS 1,372**, BUILDFAIL 333, REFUSED 7,347. Recorded in
`experiments/2026-11-01-swapcase-bang.md`.

### M3 iteration 425: run `20261101-024715` adopted (1,371 PASS) (2026-11-01)

The driver's full delta run at the iteration-424 HEAD reports **PASS 1,371 /
DIFF 105 / EXITDIFF 2 / BUILDFAIL 334 / BUILDTIMEOUT 0 / REFUSED 7,347** over
9,159 programs, with the corpus gate 0 regressions against the 1,365 baseline
and the inventory 105/105 (14 fixable, 70 structural, 21 environmental). Its six
transitions are exactly iterations 421–424, all BUILDFAIL→PASS:
`test_issue_3319_comparable_mixed_sort` (non-empty min/max),
`test_valued_break_deep` (valued-break assert),
`test_case_when_class_scalar_predicate`, `test_map_obj_array_poly_field` and
`test_setter_value_nil_int_param_returned` (remapped type names), and
`test_setter_value_temp_many_inlines` (yield of a nilable reader); no PASS was
lost. `test/crystal_corpus_baseline.txt` is re-baselined from this run with the
previous row order kept, so the diff is only the six status rows. HEAD now
equals the adopted counts.

### M3 iteration 424: a yield of a nilable reader asserts at the yield (1 PASS) (2026-11-01)

`class Box; attr_reader :v; def v=(x) = @v = x; end; end` has no `initialize`, so
`@v` is declared `Int64?` and the reader answers `Int64?`; `yield @b.v` handed
the block a nilable value and `x * 2` failed. Ruby passes nil only if the getter
is read before any setter (the block would then fail at its own use). The yield
emitter now asserts `.not_nil!` on an argument that is a nilable reader,
hand-written getter or ivar read: the analyzer typed the yielded value by the
ivar's inferred kind, and the emitter's `T?` is declaration-time conservatism, so
the assert keeps the block parameter concrete — the same contract the rest of
the emitter trusts for operands and receivers. Manifest delta is exactly 1
program: `test_setter_value_temp_many_inlines` BUILDFAIL→**PASS**, byte-identical
to CRuby on all twenty sums. No other emission moved; no new DIFF. Gate green.
Expected at HEAD: **PASS 1,371**, BUILDFAIL 334, REFUSED 7,347. Recorded in
`experiments/2026-11-01-yield-nilable-reader.md`.

### M3 iteration 423: stdlib-collision class names in type positions (3 PASS) (2026-11-01)

Three BUILDFAIL programs declared an ivar/local of a user class whose emitted
name is remapped (`class Box` emits as `Sp_Box`, because `Box(T)` is a Crystal
stdlib generic). `cr_class_type_name` handled class headers, parents and
`is_a?` positions, but `cr_map_type` and `cr_array_elem_type` wrote the RAW class
name, so `@box : Box` failed with "can't declare variable of generic
non-instantiated type Box(T)". Both now spell a user class through
`cr_class_type_name` (object, object-array, and array-element cases); a class
not remapped is unchanged. Manifest delta is 7 programs, all BUILDFAIL at
baseline: `test_case_when_class_scalar_predicate`,
`test_map_obj_array_poly_field` and
`test_setter_value_nil_int_param_returned` BUILDFAIL→**PASS**; the other four
keep BUILDFAIL with changed emission (`test_setter_value_temp_many_inlines` is
now on a `Nil` arithmetic seam). No baselined PASS was in the set; no new DIFF.
Gate green. Expected at HEAD: **PASS 1,370**, BUILDFAIL 335, REFUSED 7,347.
Recorded in `experiments/2026-11-01-remapped-type-names.md`.

### M3 iteration 422: a valued break through a method's tail iterator (1 PASS) (2026-11-01)

`def once; [1,2,3].each { |x| break x * 10 if x == 2 }; end` is inferred by
Crystal as `Int32 | Nil` (the conditional break leaves a no-break path modelled
with Nil), so `sum += once` did not compile even though the runtime answer is
the break value. `cr_call_valued_break` recognises a call whose callee body tail
is an iterator with a `break <non-nil value>` (analyzer kind not Nil/Unknown) and
`cr_emit_operand_nn` asserts `.not_nil!` in operand position: Ruby's iterator
answers the break value or the receiver, never nil for a non-nil break value.
The block subtree is walked structurally, so a break nested in an `if` is found.
Manifest delta is exactly 1 program: `test_valued_break_deep` BUILDFAIL→**PASS**
(byte-identical to CRuby, including the 40-deep recursion and the 50-deep relay
chain). No other emission moved; no baselined PASS could regress; no new DIFF.
Gate green. Expected at HEAD: **PASS 1,367**, BUILDFAIL 338, REFUSED 7,347.
Recorded in `experiments/2026-11-01-valued-break.md`.

### M3 iteration 421: min/max on a non-empty literal keep the element type (1 PASS) (2026-11-01)

`shapes = [Rectangle.new(3), Circle.new(1), Rectangle.new(2)]; shapes.min.area`
answers `Shape` in Ruby, but the min/max arm routed every poly/union array
through `sp_arr_min`/`sp_arr_max`, which box the answer as `SpValue` to
represent Ruby's nil on empty; `.area` then failed. When the receiver is a local
whose ONLY write in its scope is a non-empty array literal and it is not a boxed
carrier, the arm now emits the native `recv.min?.not_nil!` /
`recv.max?.not_nil!` — a non-empty literal can never answer Ruby's nil, and the
element type survives. The first cut regressed
`test_empty_array_pop_shift_minmax_nil` (a drained `[3.5]`); the predicate now
rejects a local any later call drains or replaces (`pop`, `shift`, `clear`,
`delete*`, `reject!`, `select!`, `filter!`, `keep_if`, `slice!`, `replace`,
`compact!`, `uniq!`). Manifest delta is 6 programs:
`test_issue_3319_comparable_mixed_sort` BUILDFAIL→**PASS**, four baselined
PASSes hold, and `test_array_push_value_poly_elem` keeps its BUILDFAIL status
with changed emission. No baselined PASS changed status; no new DIFF. Gate
green. Expected at HEAD: **PASS 1,366**, BUILDFAIL 339, REFUSED 7,347. Recorded
in `experiments/2026-11-01-nonempty-min-max.md`.

### M3 iteration 420: run `20261101-014921` adopted (1,365 PASS) (2026-11-01)

The driver's full delta run at the iteration-419 HEAD reports **PASS 1,365 /
DIFF 105 / EXITDIFF 2 / BUILDFAIL 340 / BUILDTIMEOUT 0 / REFUSED 7,347** over
9,159 programs, with the corpus gate 0 regressions against the 1,353 baseline
and the inventory 105/105 (14 fixable, 70 structural, 21 environmental). Its 15
transitions are exactly iterations 416–419: eight REFUSED→PASS (the
Comparable/Math mixin programs, the user-class comparator's
`test_issue_3188`, and `test_range_object_bounds_limit`), four BUILDFAIL→PASS
(`test_and_arm_returns_nil`, `test_ivar_write_value_ptr_array`,
`test_class_includes_builtin_module`, `test_const_builtin_mixin_presence`), and
three REFUSED→BUILDFAIL exposures (`test_multi_assign_ivar_type`,
`test_call_plan_poly_operator_override`,
`test_issue_3319_comparable_mixed_sort`); no PASS was lost.
`test/crystal_corpus_baseline.txt` is re-baselined from this run with the
previous row order kept, so the diff is only the 15 status rows. HEAD now equals
the adopted counts.

### M3 iteration 419: a user-class comparator for `sp_cmp_any` (1 PASS) (2026-11-01)

`sp_cmp_any` (the poly-array sort comparator) had no user-object arm, so a
heterogeneous array of user classes raised `ArgumentError` even though the
class defines `<=>`. Per-class `sp_box_send` arms cannot help: they exist only
for zero-argument methods. `sp_cmp_any` now falls through to `sp_cmp_user(x, y)`:
a generic overload keeps Ruby's ArgumentError, and every top-level user class
whose own `<=>` returns an Integer gets a specific
`sp_cmp_user(x : C, y : C)` that calls `x <=> y`, raises the same ArgumentError
on nil, and narrows to Int32. `sp_cmp_any` is monomorphized, so the most-specific
overload is picked and a common ancestor accepts a subclass pair. The Comparable
include guard no longer refuses a class with subclasses (the comparator covers
that heterogeneous sort); the `Object`-reopen guard and the nil-`<=>` guard stay
(Crystal's Comparable compares the spaceship result directly). Manifest delta is
18 programs: `test_issue_3188` REFUSED→**PASS**; every baselined PASS holds and
the only movement elsewhere is two REFUSED→BUILDFAIL exposures
(`test_call_plan_poly_operator_override`,
`test_issue_3319_comparable_mixed_sort`, which needs the boxed-shape array to be
a common-ancestor `Array(Shape)` first). No new DIFF. Gate green. Expected at
HEAD: **PASS 1,365**, BUILDFAIL 340, REFUSED 7,347. Recorded in
`experiments/2026-11-01-user-class-comparator.md`.

### M3 iteration 418: `include Comparable` / `include Math` in a class body (9 PASS) (2026-11-01)

Two clusters hinge on a class-body mixin: `include Comparable` is a build error
(Crystal's Comparable is generic), and `include Math` in a class was skipped so a
bare `PI` did not resolve; `SomeModule.class` also rendered `Class` instead of
Ruby's `Module`. `cr_include_decl` (now given the owning `ClassInfo`, since the
class body has no `cur_class`) emits `include Comparable(<Class>)` when the
class defines `<=>`, and the include plus a raising `<=>` when it does not
(Ruby's use-site failure for a class with no spaceship). It deliberately leaves
the include refused when the includer is `Object`, when a `<=>` class has
subclasses (a heterogeneous sort needs the parked boxed comparator), and when
the `<=>` can answer nil (Ruby raises ArgumentError; a generic Comparable would
silently diverge). `include Math` is emitted as Crystal's own mixin (PI/E
resolve), and a user module's `.class` answers `SpClassName.new("Module")`.
Manifest delta is 10 programs: 9 PASS gains (seven REFUSED→PASS, two
BUILDFAIL→PASS) and one REFUSED→BUILDFAIL exposure. The first cut emitted the
include unconditionally and made four new DIFFs; the guards leave all four
REFUSED, so no new DIFF lands and no baselined PASS changed status. Gate green.
Expected at HEAD: **PASS 1,364**, BUILDFAIL 338, REFUSED 7,350. Recorded in
`experiments/2026-11-01-include-comparable.md`.

### M3 iteration 417: an endless `initialize` counts as assigning its ivars (1 PASS) (2026-11-01)

`test_ivar_write_value_ptr_array` declares `@hp`/`@herd` from endless
initializers (`def initialize(hp) = (@hp = hp)`). `cr_ivar_assigned_in_init`
scanned only the `StatementsNode` array, so the parenthesized assignment inside
an endless body looked "never assigned": both ivars became nilable, `m.hp`
answered `Int64?`, and `t += m.hp` failed. A recursive `cr_find_ivar_write`
looks through the parentheses and `cr_ivar_assigned_in_init` uses it; the
nilable half (`cr_ivar_gets_nilable_param`) got the same recursion, so a literal
nil or a nil-passed parameter in an endless initializer still marks the slot
nilable. (Iteration 349 probed this shape and reverted it for moving no
program; this program is the case it was waiting for.) Manifest delta is 13
programs: the target BUILDFAIL→**PASS** (byte-identical to CRuby), the other
twelve keep their status (four PASS, two DIFF, six BUILDFAIL). No baselined PASS
changed status; no new DIFF. Gate green. Expected at HEAD: **PASS 1,355**,
BUILDFAIL 339, REFUSED 7,358. The other `Int64#+ ... not (Int64 | Nil)` program,
`test_valued_break_deep`, needs the valued-break return model instead. Recorded
in `experiments/2026-11-01-endless-init-ivar.md`.

### M3 iteration 416: a provably truthy local short-circuits `||` (1 PASS) (2026-11-01)

`p((a || a.analyze).name)` with `a = Att.new` answers `a` in Ruby (truthy, so
the right arm never runs), but Crystal types `a || a.analyze()` as
`Att | Nil` and `.name` does not compile; the same file's
`att && att.analyze` failed on the bare generated reader being `Att | Nil`.
`cr_lit_truthiness` now answers 1 for a local with exactly ONE unconditional
write to a provably non-nil value (a constructor call or a non-nil
literal/array/hash), so `a || a.x` emits `a`; and
`cr_recv_nilable_reader` recognises a BARE reader call of the enclosing class,
so `att.analyze` in the guarded arm asserts `.not_nil!` (safe: the arm runs only
when `att` is truthy). The first cut folded on the local's `TyKind` alone, which
is unsound for a local that can hold nil: three baselined PASSes regressed and
one DIFF appeared; a second cut ignored conditional writes and turned
`test_or_default_never_nil` (a DIFF) into a BUILDFAIL. Both were replaced by the
write proof above. Manifest delta is 5 programs: the target BUILDFAIL→**PASS**
(byte-identical to CRuby), three baselined PASSes hold, one BUILDFAIL keeps its
status with changed emission. No baselined PASS changed status; no new DIFF.
Gate green. Expected at HEAD: **PASS 1,354**, BUILDFAIL 340, REFUSED 7,358.
Recorded in `experiments/2026-11-01-truthy-local-or.md`.

### M3 iteration 415: run `20261101-012456` adopted (1,353 PASS) (2026-11-01)

The driver's full delta run at the iteration-414 HEAD reports **PASS 1,353 /
DIFF 105 / EXITDIFF 2 / BUILDFAIL 341 / BUILDTIMEOUT 0 / REFUSED 7,358** over
9,159 programs, with the corpus gate 0 regressions against the 1,346 baseline
and the inventory 105/105 (14 fixable, 70 structural, 21 environmental). Its 10
transitions are exactly iterations 410–414: six BUILDFAIL→PASS (the class-value
literal fold, the multi-line conditional receivers, the heterogeneous-literal
parameter, and String#getbyte), one REFUSED→PASS
(`test_source_encoding_latin1_literal`), and three REFUSED→BUILDFAIL exposures
(`test_array_set_ops_poly_operand`, `test_singleton_parent_object_poly_dispatch`,
`test_ivar_recv_before_call_arg`); no PASS was lost.
`test/crystal_corpus_baseline.txt` is re-baselined from this run with the
previous row order kept, so the diff is only the 10 status rows. HEAD now equals
the adopted counts.

### M3 iteration 414: String#getbyte translates through a runtime dispatch (2 PASS) (2026-11-01)

Two programs failed on `undefined method 'getbyte' for String`: Crystal has no
`String#getbyte`, and in `test_poly_dispatch_arity_mismatch_collision` the call
also has to beat the builtin stand-down for a name a user class owns
(`Shadow#getbyte(a, b)`), with a poly receiver (`pick("abc")`) whose Crystal
instantiation is a String. A `getbyte` arm now emits `sp_getbyte(recv, i)` for a
String/SpStr/poly/unknown receiver and one Int argument, asserting `.not_nil!`
in a nil-intolerant position (Ruby raises there) and keeping the nilable answer
otherwise. The gated `sp_str_getbyte` applies Ruby's negative-index and
nil-out-of-range rule (`to_slice[i]`), and `sp_getbyte` dispatches String/SpStr
and raises NoMethodError for any other class, so a poly parameter compiles while
an integer receiver still fails at run time. Manifest delta is 4 programs:
`test_poly_dispatch_arity_mismatch_collision` BUILDFAIL→**PASS** and
`test_source_encoding_latin1_literal` REFUSED→**PASS**;
`test_string_append_boxed_integer` keeps BUILDFAIL (its next seam is `bytesize`
on the same `String | Int64` parameter); `test_ivar_recv_before_call_arg` is a
REFUSED→BUILDFAIL exposure. No baselined PASS changed status; no new DIFF. Gate
green. Expected at HEAD: **PASS 1,353**, BUILDFAIL 341, REFUSED 7,358. Recorded
in `experiments/2026-11-01-string-getbyte.md`.

### M3 iteration 413: a heterogeneous literal reaching a mutating parameter is boxed (1 PASS) (2026-11-01)

`test_poly_array_concat_unshift_rindex` passes `[1, "x"]` and `[:y, 2]` to
untyped parameters that `concat`/`unshift`, so Crystal specialises the receiver
to `Array(Int64 | String)` and the argument to another union, and `Array#concat`
has no such overload. The iteration-409 poly-array machinery now also accepts a
heterogeneous literal as a boxed source (`cr_boxed_array_src`), marks a
parameter only when its body writes elements or stores it into an ivar (the
write may sit in a block, so it resolves to the reader's owner scope, and
`@a = a` counts for the constructor widening of #4480), emits a direct literal
argument as `[sp_box(e), ...] of SpValue`, widens a heterogeneous local literal
when a later store introduces a third kind, and makes `sp_concat_any` snapshot
its source so `a.concat(a)` is safe. Empty literals are deliberately not boxed
sources: that exposed a pre-existing `case/when` identity DIFF. The first cut
regressed six scan/typed-array PASSes by missing writes inside blocks and the
ivar-store flow; both were fixed and re-verified. Manifest delta is 15 programs:
the target BUILDFAIL→**PASS** (byte-identical to CRuby), six baselined PASSes
hold, and two REFUSED→BUILDFAIL exposures. No baselined PASS changed status; no
new DIFF. Gate green. Expected at HEAD: **PASS 1,351**, BUILDFAIL 341, REFUSED
7,360. Recorded in `experiments/2026-11-01-poly-array-literal-param.md`.

### M3 iteration 412: multi-line conditional receivers in helper calls (2 PASS) (2026-11-01)

Both `expecting token ')', not ','` programs pass a multi-line `if`/`case` where
Crystal needs one expression. `sp_ident`'s operands and the two
`sp_hash_store_any(receiver, ...)` spellings now parenthesize a multi-line
`if`/`unless`/`case` operand, so the comma after `end` is not parsed as part of
the control expression. The generic index read parenthesizes such a receiver
before `[` (`(c ? {} : {})[5]` previously emitted the `if ... end` and `[5]` as
two statements, answering the hash where Ruby answers nil), and a conditional
receiver whose analyzer kind is `TY_POLY_POLY_HASH` takes the boxed-key read and
the miss-to-nil coalescing, matching Ruby's nil for a missing key. The
parentheses are conditional on a control-expression operand/receiver, so other
programs keep a byte-identical prelude. Manifest delta is exactly 2 programs,
both BUILDFAIL→**PASS** and byte-identical to CRuby:
`test_hash_literal_conditional_receiver_key` and
`test_identity_conditional_poly_arms`. No baselined PASS changed status; no new
DIFF. Gate green. Expected at HEAD: **PASS 1,350**, BUILDFAIL 340, REFUSED
7,362. Recorded in `experiments/2026-11-01-multiline-conditional-receivers.md`.

### M3 iteration 411: run `20261101-000720` adopted (1,346 PASS) (2026-11-01)

The driver's full delta run at the iteration-409 HEAD reports **PASS 1,346 /
DIFF 105 / EXITDIFF 2 / BUILDFAIL 344 / BUILDTIMEOUT 0 / REFUSED 7,362** over
9,159 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the 1,314 baseline and the difference inventory 105/105 (14 fixable, 70
structural, 21 environmental). Its 33 transitions are exactly iterations
400–409: 32 programs gained a PASS (the SpStr scan family, the ivar/getter
mutator dispatches, the boxed-carrier pushes, the exception message identity,
the begin hoisting and live scan, the poly-array literal/parameter widening,
the class-value literal fold) and `test_poly_splice_float_array_keeps_integer`
became a named REFUSED. No PASS was lost. `test/crystal_corpus_baseline.txt` is
re-baselined from this run, keeping the previous file's row order so the diff is
the 33 status rows only. Iteration 410's two class-value-fold PASSes land after
the run, so HEAD expects **1,348 PASS / BUILDFAIL 342**; the next driver run
records them.

### M3 iteration 410: a class-value literal read folds to the class constant (2 PASS) (2026-11-01)

`k = [Cfg, 0][0]; k.key` builds the literal as `Array(Cfg.class | Int64)`; the
constant-index read answers that union, so `k.key` was emitted raw and failed on
the Int64 arm. The fresh-literal narrowing rung (iterations 364/371) casts only
SCALAR element kinds, so a class value stayed a union. The index-read emission
now folds a fresh `ArrayNode` of side-effect-free elements (constants and
literals only) at a constant index that selects a `ConstantReadNode` to that
constant expression directly: `[Cfg, 0][0]` emits `Cfg`, whose metaclass type
answers the class method (inherited class methods too). Direct literal receivers
only, and constants only, so no call or side effect is skipped. Manifest delta
is 2 programs, both BUILDFAIL→**PASS**: `test_exception_accessor_dispatch_class`
(byte-identical to CRuby) and `test_exception_subclass_allocate_override`. No
baselined PASS changed status; no new DIFF. Gate green. Expected at HEAD:
**PASS 1,348**, BUILDFAIL 342, REFUSED 7,362. Recorded in
`experiments/2026-11-01-class-value-literal-fold.md`.

### M3 iteration 409: a boxed-array call site widens its callee parameter (3 PASS) (2026-11-01)

`def grow(out) = out.concat([1.5, 2.5]); def blank = Array.new(0, 0);
o = blank; grow(o)` fails because the emitter builds `blank`'s array concrete,
so `grow`'s untyped parameter specialises to `Array(Int64)` and its `concat`
fails. The analyzer already carries the chain (`ret_poly_array_pin` on `blank`,
`poly_array_pin` on `o`, #4480) and iteration 408 honoured the local pin; this
rung adds the two missing pieces. `Array.new(size, default)` inside a method
with `ret_poly_array_pin` is emitted as the boxed carrier, guarded to a SCALAR
default (the first cut also boxed `Array.new(2, [])` and regressed the
baselined PASSes `array_new_container_default`/`array_new_fill_rooted` with an
`SpValue` shovel; the scalar guard restores them). A new pre-scan
`cr_scan_poly_array_params` marks a user-method parameter when EVERY visible
call site hands it a boxed carrier (`cr_boxed_array_src`); the annotation is
`Array(SpValue)` and `cr_recv_pin_kind` reports it boxed, so `concat`/pushes box.
A mixed call-site set is left alone. Manifest delta is 6 programs:
`test_typed_array_into_mutated_poly_param` BUILDFAIL→**PASS** and
`test_typed_array_kept_by_ivar_into_boxed_param_store`/
`..._mutated_param` REFUSED→**PASS**;
`test_poly_splice_float_array_keeps_integer` BUILDFAIL→**REFUSED**; the two
PASSes in the set hold. No baselined PASS changed status; no new DIFF. Gate
green. Expected at HEAD: **PASS 1,346**, BUILDFAIL 344, REFUSED 7,362. Recorded
in `experiments/2026-11-01-boxed-array-param.md`.

### M3 iteration 408: a literal handed to a widening parameter is built boxed (1 PASS) (2026-10-31)

`def add(list, x); list << x; end` with `nums = [1, 2]; add nums, "three"`
emits `sp_store_any` through the parameter (whose analyzer slot is poly) but
builds the caller's literal as `Array(Int64)`, so the runtime store has no
`Array(Int64), String` instantiation. The analyzer already knows the array must
widen (`LocalVar.poly_array_pin` from `widen_array_sources`, #4480) and the C
backend honours it. `cr_literal_store_widens` now answers for that pin, so the
non-empty literal takes the existing boxed-carrier spelling (`Array(SpValue)`
with `sp_box` per element), and `cr_recv_pin_kind` reports the slot as a boxed
array so its stores and reads take the boxed path. No new helper or runtime
change. Manifest delta is 4 programs: the target BUILDFAIL→**PASS**
(byte-identical to CRuby), the other three keep their BUILDFAIL status with
changed emission. No baselined PASS changed status; no new DIFF. Gate green. A
fresh survey of the old 363-program BUILDFAIL set at this HEAD reports 16 of
them now PASS and 347 BUILDFAIL; the largest remaining cluster is the 4-program
concat element-type widening, then the 3+3+2 poly-hash stores. Expected at
HEAD: **PASS 1,343**, BUILDFAIL 346, REFUSED 7,363. Recorded in
`experiments/2026-10-31-poly-array-pin-literal.md`.

### M3 iteration 407: a getter over a poly ivar answers a boxed value (1 PASS) (2026-10-31)

`test_bundle_classd_51` ends with `Holder.new.poly.n` where `@poly` is assigned
`10` then a `Box`, so the ivar is `@poly : SpValue`. The getter call was not
recognised as a boxed VALUE, so `.n` was emitted raw
(`undefined method 'n' for SpValue`), even though the per-class `sp_box_send`
arm for `Box` already carries `when "n" then sp_box(v.val.n())` and the
zero-argument `sp_send_any` seam exists. `cr_getter_answers_boxed_ivar` now
answers for a zero-argument generated `attr_reader` or hand-written single-ivar
getter whose class declares the ivar POLY (walking the emitted parent chain),
and `cr_recv_boxed` returns 1 for it. Manifest delta is 3 programs: the target
BUILDFAIL→**PASS** (byte-identical to CRuby, prints `5`),
`test_if_ivar_generated_writer` keeps its BUILDFAIL status with changed
emission, and the baselined PASS `test_user_class_aset_dispatch` stays PASS. No
baselined PASS changed status; no new DIFF. Gate green. Expected at HEAD:
**PASS 1,342**, BUILDFAIL 347, REFUSED 7,363. The other two
`undefined method 'n' for SpValue` programs need the one-class hash unbox at the
slot/container-read seam instead. Recorded in
`experiments/2026-10-31-getter-poly-ivar-boxed.md`.

### M3 iteration 406: hoisted begin assignments and a live SpStr scan loop (3 PASS) (2026-10-31)

Two exposed programs hit Crystal's flow rule that a local assigned inside
`begin` is `T?` in the same begin's `rescue`/`ensure`:
`test_ivar_nil_guard_reads_slot_not_hold` (`saved = @out` then
`ensure; @out = saved`) and `test_scan_param_subject_implicit_calls`
(`acc = []` read from the rescue). `cr_hoistable_assign` now lifts a local
assignment whose value cannot raise (literal, array/hash literal, ivar/local/
constant read) out of a protected begin body with 2+ statements, so the clauses
see it non-nil without changing the begin's value. The second program then
DIFFed: the block's `"#@o"` upcases the subject in place (same byte length) and
Ruby's scan continues on the modified string, while iteration 400's SpStr helper
scanned one snapshot. The helper is now a live loop — snapshot, match with
`Regex#match`, yield, check byte length (the measured `"string modified"` rule),
re-snapshot and resume at the match end; a zero-length match advances one
character. Manifest delta is 30 programs, all PASS after the change: both targets
and `test_ensure_runs_on_return` BUILDFAIL→**PASS**, while the whole scan family
(the previous raise cases and the new equal-length-mutation case) and five
already-PASS begin/ensure programs keep their PASSes. No baselined PASS changed
status; no new DIFF. Gate green. Expected at HEAD: **PASS 1,341**, BUILDFAIL
348, REFUSED 7,363. Recorded in
`experiments/2026-10-31-begin-hoist-live-scan.md`.

### M3 iteration 405: an exception's mutable message keeps its identity (1 PASS) (2026-10-31)

`test_scan_subject_exception_to_s` has `t = +"abc"; ex = RuntimeError.new(t);
s = ex.to_s`, then the block grows `t` and the scan must raise
`"string modified"` because Ruby's `Exception#to_s` answers the SAME String
object. At HEAD the program was BUILDFAIL (`RuntimeError.new` takes a Crystal
`String`, not an `SpStr`), and a `.to_s` snapshot would lose the alias, which
was measured in CRuby (`s` sees `"abcz"` after `t << "z"`). The emitter now
takes the shape only when it can prove no escape: the write
`ex = Cls.new(arg)` is a BUILTIN exception with an SpStr argument, and every
read of `ex` in the same scope is a zero-argument `to_s`/`message` receiver
(`cr_exception_local_msg_spstr`/`cr_exc_new_alias_arg`). The constructor emits
`Cls.new(arg.to_s)` and those reads emit the original SpStr expression, so the
identity survives. Any other use (a user exception class, an escaping local, a
different call) keeps the old path. Manifest delta is exactly 1 program: the
target BUILDFAIL→**PASS**, byte-identical to CRuby. No other emission moved; no
new DIFF. Gate green. Expected at HEAD: **PASS 1,338**, BUILDFAIL 351,
REFUSED 7,363. Recorded in
`experiments/2026-10-31-exception-message-identity.md`.

### M3 iteration 404: an SpStr-array parameter pins its annotation and call site (2 PASS) (2026-10-31)

Both remaining `scan_param_subject_*` programs push the scan's mutable match
entry into an accumulator parameter while the call site passes `[]`. At HEAD the
parameter was wrongly marked `String | SpStr` by the "String parameter whose own
body mutates it" heuristic, which only checked the pushed value's kind, so the
empty literal could not typecheck. A new pre-scan
(`cr_scan_spstr_array_params`, after `cr_scan_scan_blocks`) finds a parameter
whose own body pushes an SpStr (the receiver is resolved through the block scope
to its owner scope via `LocalVar.owner`) and records it; `cr_emit_param_ann`
spells it `Array(SpStr)`, and a direct empty-literal argument of such a
parameter is emitted `Array(SpStr).new`. The heuristic now requires the
parameter's own type to be String/STRBUF. The push arm suppresses the
boxed/`sp_store_any` paths for such a parameter (the empty-array pin flow had
also put it in `poly_arrays`, which boxed the element into `Array(SpStr)`); that
regression of two iteration-400 PASSes was caught and fixed before landing.
Manifest delta is 12 programs: both targets BUILDFAIL→**PASS** (byte-identical
to CRuby, including `"string modified"` in `_grow_and_clear`); the other PASSes
in the set hold, the BUILDFAIL rows and the existing DIFF are unchanged. No
baselined PASS changed status; no new DIFF. Gate green. Expected at HEAD:
**PASS 1,337**, BUILDFAIL 352, REFUSED 7,363. Recorded in
`experiments/2026-10-31-spstr-array-param.md`.

### M3 iteration 403: a getter returning an SpStr ivar joins the mutator dispatch (1 PASS) (2026-10-31)

`test_scan_call_subject_mutated_in_block` (`attr_reader :s` over
`@s = +"ab"`, then `b.s << "z"`) stopped on
`undefined method '<<' for String (compile-time type is (SpStr | String))`: the
getter's emitted return type is the ivar's `String | SpStr`, but the mutator arm
only knew local reads, ivar reads and container reads. An `attr_reader` has no
DefNode scope (it is emitted from the class's `readers[]` list), so the first
`cr_callee_scope`-based predicate never fired; `cr_call_returns_spstr_ivar` now
walks the receiver's emitted class chain and checks the generated reader list
and a hand-written single-ivar getter (`cr_method_scope_in_chain` +
`cr_single_ivar_body`), then asks `cr_ivar_is_spstr` of the owning class.
`b.s << "z"` now emits `sp_mut_shovel(b.s(), "z")` (the helper already has the
SpStr and generic arms). Manifest delta is 2 programs: the target
BUILDFAIL→**PASS** (byte-identical to CRuby) and
`test_share_stub_raise_target_handle`, which keeps its BUILDFAIL status. No
baselined PASS changed status; no new DIFF. Gate green. Expected at HEAD:
**PASS 1,335**, BUILDFAIL 354, REFUSED 7,363. Recorded in
`experiments/2026-10-31-getter-spstr-mutator.md`.

### M3 iteration 402: an SpStr pushed into a boxed carrier is boxed (1 PASS) (2026-10-31)

The last parenthesized scan subject, `test_scan_paren_subject_kept_match`, ran
`acc = (n += 1; [])` then `acc << SpStr-match` and stopped on
`expected argument #1 to 'Array(SpValue)#<<' to be SpValue, not SpStr`. The
literal emits `Array(SpValue).new`, but the push arm keeps an SpStr argument on
the String#<< path for a poly receiver, and `cr_local_binds_empty_array` only
recognised a bare empty literal, not the parenthesized sequence. It now peeks
through parentheses/statement tails; the push arm takes `sp_store_any` for
`local << spstr` when the local is bound to an empty array literal, and a gated
`sp_box(v : SpStr)` (SpBox wrapper) is emitted when such a store happened.
Manifest delta is 18 programs: the target BUILDFAIL→**PASS**; the previously
PASS scan accumulators and the four `string_returned_arg_stored*`/
`string_array_chained_push` PASSes stay PASS; `test_mutable_str_into_str_array`
keeps its baselined DIFF. No baselined PASS changed status; no new DIFF. Gate
green. Expected at HEAD: **PASS 1,334**, BUILDFAIL 355, REFUSED 7,363. Recorded
in `experiments/2026-10-31-boxed-spstr-push.md`.

### M3 iteration 401: instance-variable SpStr mutators dispatch at run time (4 PASS) (2026-10-31)

The scan exposure `test_scan_ivar_subject_mutated_in_block` stopped on
`undefined method 'concat' for String (compile-time type is (SpStr | String))`:
`@s = +"abc"` already spells the ivar `String | SpStr` (iteration 400's scan
helper made the block work), but the mutator arm only consulted the LOCAL SpStr
sets, so `@s.concat("z")` was emitted raw. `cr_read_may_spstr` now also answers
for an instance-variable read whose class marked it in `spstr_ivars`, routing
`<<`/`concat`/`[]=`/bang mutators through the existing `sp_mut_*` runtime
dispatch. Manifest delta is 7 programs: the target BUILDFAIL→**PASS** plus
`test_issue_3227_cross_method`, `test_scan_ivar_subject_method_in_block` and
`test_share_strings_rule_locals` REFUSED→**PASS**; two REFUSED→BUILDFAIL
exposures and one unchanged-BUILDFAIL emission change. The first cut also
unblocked `test_ptr_array_push_poly_local` into a new DIFF at
`unless Text === t` (`t` is an `Array(SpValue)` element; the arm emitted a
always-false `t.is_a?(Text)`). That shape is now refused by name
(`cr_local_binds_boxed_elem` + `cr_expr_is_boxed_elem`), so the rung lands no
new DIFF; the refusal is a named construct, not a placeholder. No baselined
PASS changed status; gate green. Expected at HEAD: **PASS 1,333**, BUILDFAIL
356, REFUSED 7,363. Recorded in `experiments/2026-10-31-ivar-spstr-mutator.md`.

### M3 iteration 400: String#scan on the mutable-String representation (15 PASS) (2026-10-31)

The survey's two largest BUILDFAIL clusters are one seam: `String#scan` was
emitted only for a `TY_STRING` receiver and the helper took only a Crystal
`String`, so a Ruby-mutable subject (`+`/`String.new` → `SpStr`) failed with
`expected argument #1 to 'sp_scan_ruby' to be String, not SpStr` (8 programs),
and a subject read out of a mixed literal (`[t,1].first`, `cond ? 1 : t` →
`Int64 | SpStr`) failed before the arm (`undefined method 'scan'`, 5 programs).
The block form also needs mutable match Strings. The arm now also fires for a
maybe-SpStr local, and with a block and a no-capture literal pattern emits
`sp_scan_ruby_nocap`, whose block form yields `SpStr.new(whole_match)` (a
pre-emission scan marks the block parameter as an SpStr local, so an empty
accumulator that the block pushes it into pins `Array(SpStr)`). Ruby's
"string modified" rule was measured to be byte-length based (equal-length
replacement and mutate-and-restore do not raise), so the SpStr arm scans a
snapshot and raises `RuntimeError` after a yield when `s.bytesize` changed.
`cr_regex_ncaps` counts a literal pattern's groups (escapes/classes tracked;
unmodelled `(?...)` answers "unknown") and only a zero count takes the
narrowing. Manifest delta is 21 programs: 13 BUILDFAIL→**PASS**, `test_issue_2912`
BUILDFAIL→**PASS**, `test_string_scan_block_kept_mutation` REFUSED→**PASS**, and
six REFUSED→BUILDFAIL exposures whose receivers now translate and stop on
downstream shapes. No baselined PASS changed status; no new DIFF. Expected at
HEAD: **PASS 1,329**, BUILDFAIL 355, REFUSED 7,368. Recorded in
`experiments/2026-10-31-scan-spstr.md`.

### M3 iteration 398: nested-class boxing plus boxed `.class` still needs a third piece (reverted) (2026-10-31)

Implementing iteration 397's two pieces together (the top-level nested `sp_box`
overload post-pass with the constant-segment validity check, and
`cr_node_is_spvalue` on the `.class` boxed arm) makes the program build and makes
the non-local spelling `N::Doc.new.frag.d.class` emit `sp_class_of_boxed(...)`,
but the LOCAL-receiver spelling `f.d.class` still emits
`sp_class_of_exc(f.d())` and answers `SpValue`. `cr_scan_returns_boxed` also
missed an endless def (`def d = @d` has no StatementsNode; routed through
`cr_tail_stmt` it now marks `N::Frag#d`), yet `cr_callee_scope` for `f.d` with
`f : MyFrag` (a subclass) does not resolve to the `N::Frag#d` key. Three pieces
are needed, not two — the third is inherited-getter callee-scope resolution for
`returns_boxed`. Reverted; no source change, no regression. Recorded in
`experiments/2026-10-31-nested-boxing-three-pieces.md`. Counts hold (PASS 1,267,
DIFF 66, BUILDFAIL 288, REFUSED 6,315).

### M3 iteration 397: nested-class `sp_box` overloads probed (reverted) (2026-10-31)

`test/subclass_ctor_local_beside_path_new` fails on `@d = sp_box(d)` with
`d : N::Doc`: `cr_emit_sp_box_overload` returns early for an enclosing module, so
a namespaced class has no boxing overload. A namespaced class is emitted INSIDE
its module, where a body `def` is a module instance method (probed), so the
overload must be emitted at the TOP LEVEL (a post-pass after Pass 1, named
through `cr_emitted_class_name`: `N::Doc`). With that the program BUILDS and then
answers `SpValue` for `f.d.class` where CRuby answers `MyDoc` — the ivar is the
boxed carrier and a `.class` on a boxed GETTER-returned value needs the
`sp_class_of_boxed` unbox, which is a second piece. A first cut also emitted an
overload for a stdlib-collision-mangled name (`_Foo__Mutex`, not a constant) and
regressed `test_class_named_like_native_class` PASS→BUILDFAIL; a segment validity
check fixed that. Net over HEAD the only movement is the target
BUILDFAIL→**DIFF** (a new silent divergence), so the change is reverted: the
overload lands together with the boxed-`.class` unbox. Recorded in
`experiments/2026-10-31-nested-class-boxing.md`. Counts hold (PASS 1,267,
DIFF 66, BUILDFAIL 288, REFUSED 6,315).

### M3 iteration 396: a namespaced superclass is carried into the header (2 PASS) (2026-10-31)

`class Fair < Jobs::Queue; end` emitted a bare `class Fair` (no parent) and
synthesized its own `initialize`, so `f.push` did not build.
`cr_emitted_parent` declined any parent whose nesting differs from the child's
because the header used the bare name — but the header spells the parent through
its EMITTED name, so a cross-nesting parent is nameable: relaxing the guard gives
`class Fair < Jobs__Queue` (undefined at the top level, because the class is
emitted inside `module Jobs`), and spelling it through `cr_emitted_class_name`
(the chain walk the type position already uses) gives
`class Fair < Jobs::Jobs__Queue`, which builds and is byte-identical to CRuby.
Manifest delta 12 programs; targeted: `test_subclass_namespaced_builtin_name`
BUILDFAIL→**PASS** and `test_super_qualified_superclass` REFUSED→**PASS**, three
REFUSED→BUILDFAIL (the refusal had hidden a downstream gap: same-name nesting, a
ctor parameter box, a `superclass` call on a nested class), no PASS regression
and no new DIFF. The trade follows iterations 309/317; the three exposed gaps are
the next work items. Recorded in `experiments/2026-10-31-namespaced-superclass.md`.

### M3 iteration 395: run `20261031-131033` adopted (1,265 PASS) (2026-10-31)

The driver's full run at HEAD (`5cbc0b0e2`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,265 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 286 / BUILDTIMEOUT 0 / REFUSED 6,320** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
1,264 baseline. Its two transitions are exactly iterations 391 and 392:
`test_io_pwrite_binary_seek_errno` BUILDFAIL→PASS and
`test_string_split_element_read_mutation` BUILDFAIL→REFUSED (iterations 393–394
changed no status: they are the reverted `select`-keyword probes). DIFF holds at
66 with every row classified, so the inventory is unchanged; the baseline diff is
those two rows and every gate is green.

### M3 iteration 394: the `self.select` rewrite cannot be placed yet (reverted) (2026-10-31)

Continuing iteration 393: the `self.select` arm placed at the TOP of
`cr_emit_call_special` does not fire either, and a debug print at the very top of
`cr_emit_call` shows ZERO calls for that node — the `select()` inside `p([…])` is
not emitted through `cr_emit_call` at all. The `p`/argument path has its own
emitter for the literal's elements (the same one that renders `self.to_s()` for
the sibling bare call), so a rewrite in either call emitter cannot reach it. The
next attempt must identify that path (the array-literal emission used by `p`) or
refuse the bare `select` at its source. Reverted; no source change, no
regression. Recorded in
`experiments/2026-10-31-select-keyword-unreachable.md`. Counts hold (PASS 1,265,
DIFF 66, BUILDFAIL 286, REFUSED 6,320).

### M3 iteration 393: the `select` keyword parse error probed (reverted) (2026-10-31)

`test/inherited_cmethod_self_call_override.rb` is a BUILDFAIL whose error is a
SYNTAX error in the emitted program: `p([self.to_s(), select(), pick()])` —
Crystal's `select` is the channel keyword. An arm in `cr_emit_call` for a bare
`select()` inside a method (`self.select(args)`) does NOT fire: a debug print
shows the arm is never reached — the call sits inside an ARRAY LITERAL argument,
and that path reaches `cr_emit_call_special` directly without passing
`cr_emit_call`'s default branch, so the rewrite must live at the expression
emission site (or in `cr_emit_call_special`). With the parse fixed the program
would reach `AddTest.select()`, which iteration 346 already refuses by name, so
the gain is BUILDFAIL→REFUSED. Reverted; no source change, no regression.
Recorded in `experiments/2026-10-31-select-keyword-path.md`. Counts hold
(PASS 1,265, DIFF 66, BUILDFAIL 286, REFUSED 6,320).

### M3 iteration 392: a String bang mutator on an untracked array element is refused (1 BUILDFAIL→REFUSED) (2026-10-31)

`a = "x,y".split(","); a[0].upcase!` fails with `undefined method 'upcase!' for
String`: Ruby mutates the element in place, while the emitted element is an
immutable Crystal String (the test's own comment says the shape is "Refused").
Iteration 367's broad bang-mutator refusal regressed seven PASSes because it
could not see the mutable-String tracking; this one fires only when the receiver
is an index read of a LOCAL array that is not registered SpStr-holding
(`spstr_arrays`/`spstr_maybe`) and whose analyzer kind is a String or poly array.
Manifest delta is exactly `test_string_split_element_read_mutation`
BUILDFAIL→**REFUSED**; in particular `test_string_alias_out_of_container`, whose
`rows[0].upcase!` runs on an SpStr array, keeps its PASS. No PASS change, no
regression, no new DIFF. Recorded in
`experiments/2026-10-31-array-element-bang-refusal.md`.

### M3 iteration 391: IO#pwrite and IO#seek answer Ruby's values (1 BUILDFAIL→PASS) (2026-10-31)

`test/io_pwrite_binary_seek_errno.rb` failed on `undefined method 'pwrite' for
File`. Ruby's `IO#pwrite(s, off)` writes at an offset without moving the stream
position and answers the byte count (embedded NULs are data); `IO#seek` answers 0
and raises `Errno::EINVAL` for a refused offset. Crystal has no pwrite, its
`write` answers nil (the count comes from the slice) and its `seek` answers the
stream and raises `IO::Error`. `sp_io_pwrite` saves/restores `pos` and writes
`s.to_s.to_slice`; `sp_io_seek` answers 0 and raises a program-local `SpEINVAL`
that the class shim maps to `Errno::EINVAL` — the shim line is emitted **only**
when the seek helper is emitted, so the other programs that read `e.class` keep
a byte-identical prelude (the first cut changed all 118 of them textually and was
narrowed). Manifest delta is two programs: the target BUILDFAIL→**PASS**
(byte-identical to CRuby on all 36 values) and `test_file_seek_tell_rewind`,
which stays PASS. No regression, no new DIFF. Recorded in
`experiments/2026-10-31-io-pwrite-seek.md`.

### M3 iteration 390: run `20261031-121604` adopted (1,264 PASS) (2026-10-31)

The driver's full run at HEAD (`577052bb8`, iteration 389) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,264 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 288 / BUILDTIMEOUT 0 / REFUSED 6,319** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
1,262 baseline. Its two transitions are exactly iterations 386 and 389:
`test_file_pid_closed` and `test_issue_2968` BUILDFAIL→PASS (iterations 387–388
changed no status: 387 is the neutral `$!.class` shim, 388 a reverted probe).
DIFF holds at 66 with every row classified, so the inventory is unchanged; the
baseline diff is those two rows and every gate is green.

### M3 iteration 389: `Dir#pos = 0` rewinds and answers 0 (1 BUILDFAIL→PASS) (2026-10-31)

`test/issue_2968.rb` failed on `undefined method 'pos=' for Dir`. Ruby's
`Dir#pos = 0` rewinds the directory stream and answers 0, and raises
`IOError "closed directory"` on a closed Dir; Crystal's Dir has `rewind` but no
pos/pos=/tell and no `closed?` (the closed check comes from `rewind` raising).
`sp_dir_pos_set(d, 0)` rewinds, answers `0_i64` (a bare `0` is Int32 and the
declared Int64 return rejected it) and maps a rewind failure to the Ruby-named
`IOError` subclass the IO#pid helper already emits. Only the literal `0` takes
the arm — other positions are opaque in Ruby and not modelled. Manifest delta is
exactly `test_issue_2968` BUILDFAIL→**PASS** (byte-identical to CRuby). No
regression, no new DIFF. Recorded in `experiments/2026-10-31-dir-pos-set.md`.

### M3 iteration 388: IO#putc on a container-held stream probed (reverted) (2026-10-31)

`test/poly_io_handle_methods.rb` fails on `box[0].putc 51` (Crystal's IO has
`print`/`puts` but no `putc`). A `sp_io_putc(io, x)` mapping (an Integer's low
byte or a String's first character, answering the argument) plus an extension of
`cr_recv_is_io_const` to follow a constant-index read of a fresh array of IO
constants was measured: a debug print showed the arm is reached with
`kind=poly` and the receiver predicate never true — `box = [$stdout, $stderr]`
is resolved by the analyzer to a poly array whose element read is `poly`, and
neither the literal-follow nor an element-type check matched. `print`/`puts`
work on the same receiver only because Crystal's IO has them natively. Reverted;
the seam is the poly container element's EMITTED type (the same emitted-union
tracking gap BLOCKERS records for `sub`/`split`). No source change, no
regression. Recorded in `experiments/2026-10-31-io-putc-poly.md`. Counts hold
(PASS 1,263, DIFF 66, BUILDFAIL 289, REFUSED 6,319).

### M3 iteration 387: `$!.class` renders through the class shim (neutral) (2026-10-31)

Iteration 386 exposed that `$!.class` prints the RAW Crystal class name
(`SpErr.last.not_nil!.class()`), while a `.class` read on an exception LOCAL
routes through `sp_class_of_exc`; Crystal spells several exception classes
differently (`DivisionByZeroError`, `IO::Error`, `File::NotFoundError`), so the
raw read diverges wherever the class is rendered. The `.class` arm's `render`
flag now also fires for the `$!` global read. Probe: `begin; 1/0; rescue => e;
p e.class, $!.class; end` printed `ZeroDivisionError` / `DivisionByZeroError`
before and `ZeroDivisionError` twice after, matching CRuby. Manifest delta 40
programs; a targeted run over exactly those shows no status change (29 PASS
held, 1 DIFF and 10 BUILDFAIL unchanged). No regression, no new DIFF. Recorded
in `experiments/2026-10-31-last-error-class.md`.

### M3 iteration 386: IO#pid answers Ruby's nil (after its closed-stream check) (1 BUILDFAIL→PASS) (2026-10-31)

`test/file_pid_closed.rb` failed on `undefined method 'pid' for File`. Ruby's
`IO#pid` answers the child's pid for a popen pipe and nil for a regular file,
and raises `IOError "closed stream"` on a closed stream; the model carries no
child pids, so the answer is nil after Ruby's own closed-stream check —
`sp_io_pid(io)` raises when `io.closed?` and otherwise answers nil. The
program's `$!.class` prints the RAW Crystal class name (`SpErr.last…class()`),
so a program-local `class IOError < IO::Error` is emitted with the helper; it
prints `IOError` and still catches as an `IO::Error`. Manifest delta is exactly
`test_file_pid_closed` BUILDFAIL→**PASS** (byte-identical to CRuby). The seam —
`$!.class` should route through `sp_class_of` like every other `.class` read —
is recorded for a later rung. No regression, no new DIFF. Recorded in
`experiments/2026-10-31-io-pid.md`.

### M3 iteration 385: run `20261031-100955` adopted (1,262 PASS) (2026-10-31)

The driver's full run at HEAD (`29cb3ad8d`, iteration 384) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,262 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 290 / BUILDTIMEOUT 0 / REFUSED 6,319** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
1,262 baseline. Its only transition is iteration 384:
`test_yield_receiver_builtin_succ_symbol` BUILDFAIL→REFUSED (all other programs
are byte-identical to the previous run — iterations 381–383 changed no status).
DIFF holds at 66 with every row classified, so the inventory is unchanged; the
baseline diff is that one row and every gate is green.

### M3 iteration 384: `succ` on a yield whose blocks answer a Symbol is refused (1 BUILDFAIL→REFUSED) (2026-10-31)

`def succ_of = yield.succ; p succ_of { 5 }; p succ_of { :a }` fails with
`undefined method 'succ' for Symbol`: Crystal specializes the unannotated method
per call site, so the `:a` block builds a `Symbol#succ` specialization, and
Crystal cannot mint symbols at run time. The existing Symbol#succ refusal only
fires for a `TY_SYMBOL` receiver; a `yield` receiver is poly. A new
`cr_yield_answers_symbol` scans the blocks passed to a call of the enclosing
method (a `SymbolNode` or `TY_SYMBOL` tail) and the `succ` arm refuses by name.
Manifest delta is exactly `test_yield_receiver_builtin_succ_symbol`
BUILDFAIL→**REFUSED**; an Integer/String-only `yield.succ` keeps its existing
emission. No PASS change, no regression, no new DIFF. Recorded in
`experiments/2026-10-31-yield-succ-symbol.md`.

### M3 iteration 383: the tail `[]?` rule regresses four PASSes (reverted) (2026-10-31)

Following iteration 382, a method whose TAIL is an array index read was made to
emit the `[]?` form (Ruby's nil for an out-of-range index) so the nilable-case
subject would carry the nil. Manifest delta 18 programs and a targeted run over
exactly those gives **four PASS regressions**
(`test_array_index_range_variable`, `test_issue_2887`,
`test_poly_int_bitops_auto_unify`, `test_range_index_unbounded_receiver`): those
methods' answers are consumed concretely, so a nilable return type breaks them.
The nil must be consumed at the CALLER (the parked nil-flow-through-returns
rung), not by a blanket tail rule. Reverted; no source change. Both measured
rules for `test_case_nilable_int_subject` are wrong alone (382's case lowering
creates a new DIFF, 383's tail rule regresses four PASSes), so the program waits
for the nil-flow model. Recorded in
`experiments/2026-10-31-tail-index-nilable.md`. Counts hold (PASS 1,262, DIFF 66,
BUILDFAIL 291, REFUSED 6,318).

### M3 iteration 382: the nilable-subject case lowering builds but still diverges (reverted) (2026-10-31)

A `case` over a nilable subject with Range labels emitted `when (..1_i64)` on
`Int64?`, which Crystal's `Range#===`/`includes?` cannot take. A lowering that
guards the subject (`if v.nil? then <nil label body> else case v.not_nil! … end
end`) was written and measured: the first cut lost the inner `else` (it is the
NON-NIL case's else and must always be emitted), and with that fixed the program
BUILDS and matches every line except its last two — `fetch` emits `@code[i]`,
and the loop reads past the 7-element array, where Crystal raises IndexError and
Ruby answers nil (the index-read `[]?` rule). The lowering alone turns the
program BUILDFAIL→DIFF (a NEW divergent DIFF needing an inventory row), so it is
reverted; it lands together with the index-read piece or not at all. No PASS
change, no regression. Recorded in
`experiments/2026-10-31-nilable-case-lowering.md`.

### M3 iteration 381: a one-sided Range keeps Crystal's spelling (neutral) (2026-10-31)

A beginless range's missing bound was written as a literal `nil`
(`nil..1_i64`), giving the Range a nilable begin that Crystal's own
`Range#includes?` asserts on (`range.cr:280`). The RangeNode arm now omits a
missing bound (`..1_i64`, `9_i64..`), the spelling Crystal 1.21 types natively.
37 programs change (every one with a one-sided range) and a targeted run over
exactly those shows no status change at all (30 PASS held, 2 DIFF, 5 BUILDFAIL
unchanged). The case that exposed it still fails one layer deeper: a `case` over
a NILABLE subject with a Range label emits `when (..1_i64)` on `Int64?`, and
`Range#===`/`includes?` cannot take a nilable value — the nil-guard lowering is
the recorded follow-up. No regression, no new DIFF. Recorded in
`experiments/2026-10-31-one-sided-range-spelling.md`.

### M3 iteration 380: run `20261031-090731` adopted (1,262 PASS) (2026-10-31)

The driver's full run at HEAD (`666354fa3`, iteration 379) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,262 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 291 / BUILDTIMEOUT 0 / REFUSED 6,318** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
1,260 baseline. Its three transitions are exactly iterations 375, 378 and 379:
`test_hash_min_max_find` REFUSED→PASS (the non-empty-hash fact),
`test_io_nul_bytes` BUILDFAIL→PASS (the IO#read nil-unsafe-use assert) and
`test_string_range_include_walk` BUILDFAIL→REFUSED (the String-range `member?`
refusal). DIFF holds at 66 with every row classified, so the inventory is
unchanged; the baseline diff is those three rows only and every gate is green.

### M3 iteration 379: a local bound from IO#read asserts at a nil-unsafe use (1 BUILDFAIL→PASS) (2026-10-31)

`data = r.read(100)` is Crystal's `String?` while Ruby answers a String (nil only
at EOF), so `data.length` shipped `undefined method 'size' for Nil`. Ruby raises
NoMethodError at exactly that use when the read hit EOF, so an asserting
receiver read is the faithful translation — the `pop`/`shift` rule. The
declaration wedge now registers such a local in `nilable_locals` only when a
later read is not nil-safe (the existing `cr_all_reads_nil_safe` tally), so a
program that only prints or nil-checks the value keeps the plain binding.
Manifest delta is two programs: `test_io_nul_bytes` BUILDFAIL→**PASS**
(byte-identical to CRuby, NUL bytes and the File round trip included) and
`test_string_embedded_nul_core`, unchanged PASS. A relaxation of the
iteration-378 Hash pair-find arm was also probed and reverted (no gain;
`test_hash_solo_block_pair` then failed on a solo-parameter pair). Recorded in
`experiments/2026-10-31-io-read-nilable-use.md`.

### M3 iteration 378: Hash#min_by/#max_by over a provably non-empty hash (1 REFUSED→PASS) (2026-10-31)

Iteration 377 measured that the synthesized `__enum_min_by__N` /
`__enum_max_by__N` helper can be materialized as the hash's pair Arrays, but the
`.try` answer is nilable and a caller's `pair[0]` cannot compile. The arm is now
taken only when the receiver provably never answers nil: a NON-EMPTY hash
literal, or a PARAMETER whose every call site (resolved to the same scope)
passes one — a new `cr_all_calls_nonempty_hash` scan; anything else keeps the
refusal. `min_by`/`max_by` then use the non-`?` Crystal form and `.not_nil!`
(exact for a non-empty receiver), while `find`/`detect` keep the `.try` form
because "nothing matched" is a real nil Ruby also answers. Manifest delta is one
program: `test_hash_min_max_find` REFUSED→**PASS**, byte-identical to CRuby on
all ten lines (min/max by value, by String value, by `v.length`, by Integer key,
plus find/detect including the no-match nil and the `pair[0]`/`pair[1]` reads).
The other two programs of the family stay REFUSED. No regression, no new DIFF.
Recorded in `experiments/2026-10-31-hash-pair-find-nonempty.md`.

### M3 iteration 377: Hash#min_by/#max_by/#find probed and reverted (no source change) (2026-10-31)

The analyzer lowers Ruby's `h.min_by { |k, v| … }` / `max_by` / `find` to a
synthesized `__enum_min_by__N` helper whose first argument is the hash. An arm
routing that helper to
`(h).to_a.min_by(?) { |k, v| … }.try { |kv| [kv[0], kv[1]] }` (the
pair-materialization of iteration 373) fired for three previously REFUSED
programs and made **all three worse** (REFUSED→BUILDFAIL): inside the method the
argument is the PARAMETER `h`, so the `.try` answer stays nilable and the
callers' `pair[0]` / comparison uses cannot compile. Appending `.not_nil!` when
the helper's argument is a non-empty hash literal is sound but never fires (the
literal is at the call site, not in the method). Reverted; the three stay
REFUSED. The real requirement — a whole-program "every call site passes a
non-empty hash" fact — is recorded in
`experiments/2026-10-31-hash-pair-find-probe.md` so the next attempt starts from
the measured failure. Counts hold (PASS 1,260, DIFF 66, BUILDFAIL 292,
REFUSED 6,319).

### M3 iteration 376: run `20261031-075347` adopted (1,260 PASS) (2026-10-31)

The driver's full run at HEAD (`784067377`, iteration 374) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,260 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 293 / BUILDTIMEOUT 0 / REFUSED 6,318** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against the
1,253 baseline. Its nine transitions are exactly iterations 371–374: six PASS
gains (`test_each_codepoint_with_index_boxed`, `test_string_index_negative_start`,
`test_string_rpartition_empty_separator`, `test_issue_2935`,
`test_array_member_empty_var` and the two REFUSED→PASS Hash pair programs
`test_hash_int_int_nested`, `test_hash_sort_by`) plus two BUILDFAIL→REFUSED
(`test_struct_values_at_float_offset`, `test_poly_hash_key_p_kinds`). Iteration
375's String-range `member?` refusal landed AFTER the run, so the baseline still
records that program as BUILDFAIL; the next run should read PASS 1,260 /
BUILDFAIL 292 / REFUSED 6,319. DIFF holds at 66 with every row classified, so the
inventory is unchanged; every gate is green.

### M3 iteration 375: String-range `member?` refused; the `upto` walk is not reproducible (1 BUILDFAIL→REFUSED) (2026-10-31)

Ruby's `Range#include?`/`#member?` on a STRING range is the `String#upto` walk,
not `cover?`. Three measured attempts to reproduce it with Crystal's
`String#succ` fail: CRuby's walk and `String#succ` disagree (`("A".."c").each`
steps `Z` to `[` while `"Z".succ` is `"AA"`), a length-aware comparison
reproduces every test line except `("A".."c").include?("_")`, and a byte-step
rule at equal lengths breaks `("1".."10").include?("10")`. The exact stepping is
inside `rb_str_upto_each` and encoding/flag dependent. A refusal covering both
`include?` and `member?` was measured and narrowed: it also refused
`test_range_string_cover`, a baselined PASS, so only `member?` (which has no
Crystal spelling — Range has `includes?`, i.e. cover?) is refused. Manifest
delta is exactly `test_string_range_include_walk` BUILDFAIL→**REFUSED**. No PASS
change, no regression, no new DIFF. Recorded in
`experiments/2026-10-31-string-range-walk.md`.

### M3 iteration 374: `member?` is the include?/key? alias (1 PASS, 1 refusal) (2026-10-31)

Ruby's Array#member? is an exact alias of include?, and Hash#member? of
key?/include?; the rename table handled `include?` but not the alias, so three
programs failed on `undefined method 'member?'`. `member?` now translates for a
CONCRETE container receiver (`Hash` → `has_key?`, `Array` → `includes?`); a
receiver the analyzer leaves poly is refused by name — its union may hold a Hash
(has_key?) or an Array (includes?), and no single name resolves both (the same
rule the `include?` arm follows). `Range#member?` is deliberately NOT covered:
on a String range Ruby's member? is the `String#upto` walk, not `cover?`, so
mapping it to Crystal's `includes?` would silently diverge. Manifest delta is
two programs: `test_array_member_empty_var` BUILDFAIL→**PASS** and
`test_poly_hash_key_p_kinds` BUILDFAIL→**REFUSED**. No regression, no new DIFF.
Recorded in `experiments/2026-10-31-member-alias.md`.

### M3 iteration 373: Hash#sort/#min/#max/#sort_by materialize their pairs (3 PASS) (2026-10-31)

Ruby's `Hash#sort`/`#min`/`#max`/`#sort_by` answer the hash's PAIRS as
two-element Arrays, sorted/compared element-wise; Crystal's Hash has none of
them and enumerates Tuples (rendering `{k, v}`). The pairs are materialized
through `.to_a.map { |kv| [kv[0], kv[1]] }` (then `.sort`, or `.min?`/`.max?`
so an empty hash answers Ruby's nil); `sort_by` runs on the Tuple array, whose
two-parameter block auto-splats a Tuple, and maps to Arrays afterwards. The
receiver's analyzer type is often poly (`[{20 => 2, 3 => 1}].first` reads
`poly_array`), so the arm also follows a LOCAL bound to a constant-index read of
an array literal — the same fresh-literal fact iterations 364/371 use. Manifest
delta is three programs, all gains, no regression, no new DIFF:
`test_hash_int_int_nested` and `test_hash_sort_by` REFUSED→**PASS** (the old
Hash#sort refusal arm no longer applies) and `test_issue_2935`
BUILDFAIL→**PASS**. Recorded in `experiments/2026-10-31-hash-pairs-sort.md`.

### M3 iteration 372: Struct#values_at is refused by name (1 BUILDFAIL→REFUSED) (2026-10-31)

`test_struct_values_at_float_offset` calls `s.values_at(...)` with Float offsets,
Ranges and non-integer arguments. Ruby truncates a Float toward zero, expands a
Range and raises with exact texts (`offset 3 too large for struct(size:3)`,
`no implicit conversion of String into Integer`); the synthesized Crystal struct
has no such method and Crystal's argument model cannot take a Float index. The
call is now refused by name with that surface. (A first, broader attempt — a
refusal for String bang mutators on untracked receivers — was measured and
reverted: it changed 11 programs, 7 of them baselined PASSes whose receivers ARE
emitted as SpStr, which the predicate could not see.) Manifest delta is exactly
`test_struct_values_at_float_offset`, BUILDFAIL→**REFUSED**. No PASS change, no
regression, no new DIFF. Recorded in
`experiments/2026-10-31-struct-values-at-refusal.md`.

### M3 iteration 371: a mixed array literal's constant-index read is narrowed (3 BUILDFAIL→PASS) (2026-10-31)

Iteration 364 narrowed a constant-index read of a CALL that returns a fresh
mixed array literal; an array LITERAL receiver is the same case one step
shorter — `[s, 0][0]` creates the array and reads it immediately, so the
element's kind is exactly the literal's. `cr_fresh_literal_elem_ty` now accepts
an `ArrayNode` receiver (same homogeneous/mixed and in-range checks, `.as(T)` at
the read), which the emitter previously only used to choose union dispatch. The
manifest delta is 19 programs, all mixed-literal constant-index reads; a targeted
run over exactly those gives three BUILDFAIL→**PASS**
(`test_each_codepoint_with_index_boxed`, `test_string_index_negative_start`,
`test_string_rpartition_empty_separator`) and holds every other status (10 PASS,
9 still BUILDFAIL on their own next seams). No regression, no new DIFF.
Recorded in `experiments/2026-10-31-literal-index-narrow.md`.

### M3 iteration 370: run `20261031-063957` adopted (1,253 PASS) (2026-10-31)

The driver's full run at HEAD (`08390abbf`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,253 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 300 / BUILDTIMEOUT 0 / REFUSED 6,318** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the 1,251 baseline. Its six transitions are exactly iterations 366–369:
`test_issue_2879` BUILDFAIL→PASS (the constant hash block-store pin) and
`test_map_bang_widens_element_type` BUILDFAIL→PASS (the `map!` widening), plus
four BUILDFAIL→REFUSED from the two refusal rungs
(`test_array_transpose_nil`, `test_dup_untyped_index_write_shape`,
`test_string_boxed_reader_copied_too_late`,
`test_string_boxed_reader_copy_reopened_dup`). DIFF holds at 66 with every row
classified, so the inventory is unchanged; the baseline diff is those six rows
only and every gate is green.

### M3 iteration 369: `map!` with a foreign block answer widens the receiver (1 BUILDFAIL→PASS) (2026-10-31)

`a = [1, 2]; a.map! { |x| x.to_s }` replaces every element with a String, but
`Array(Int64)#map!` rejects the block's answer. The pinned-carrier arm for
`map!`/`collect!` (`sp_map_bang_boxed`, which boxes each answer) already
existed; only the declaration scan was missing, so `map!`/`collect!` now widen
a homogeneous array literal whose block tail names a foreign boxable kind —
the push/`[]=` rule of iterations 361–362. The block then reads the WIDENED
element (SpValue), which broke `c.map! { |s| s.length }` on `s.size`; the
analyzer's array type of the local is the POST-mutation one, so the original
element kind comes from the literal (`cr_literal_local_elem`) and the map! arm
picks `sp_map_bang_boxed_i/_s/_f`, which unbox the element before yielding and
box the answer. Each typed fold is emitted only when used. Manifest delta is two
programs: `test_map_bang_widens_element_type` BUILDFAIL→**PASS** (byte-identical
to CRuby on all seven lines) and `test_map_bang_empty_receiver`, which stays
PASS. No regressions, no new DIFF. Recorded in
`experiments/2026-10-31-map-bang-widen.md`.

### M3 iteration 368: a call on a polymorphic parameter is refused by name (2 BUILDFAIL→REFUSED) (2026-10-31)

`test_array_transpose_nil` calls `a.transpose` on a parameter used with `[1]`,
`nil` and `[]`. The emitter treats a poly local as a boxed `SpValue`, so the
no-argument dispatch arm emitted `sp_send_any(a, "transpose")` — but a PARAMETER
is emitted unannotated and Crystal specializes it per call site, so the receiver
is `Array(Int64)`: `expected argument #1 to 'sp_send_any' to be SpValue, not
Array(Int64)`. Dropping the arm only moves the error (`Array(Int64)#transpose`
needs `Array(Array(T))`), and Ruby answers three different things here (TypeError
for `[1]`, NoMethodError for nil, `[]` for the empty array), which one emitted
body cannot give; the runtime seam has no container arm (that is the parked
boxed-dispatch rung). The call is now refused by name, keeping the `SpValue`
behaviour for a genuinely boxed local (`boxed_locals`). Manifest delta is two
programs, both BUILDFAIL→**REFUSED**: `test_array_transpose_nil` and
`test_dup_untyped_index_write_shape`. No PASS change, no regression, no new
DIFF. Recorded in `experiments/2026-10-31-poly-param-send-refusal.md`.

### M3 iteration 367: a String-mutating parameter called with an object is refused by name (2 BUILDFAIL→REFUSED) (2026-10-31)

`def tidy(str); str = str.to_s; str << "!"; … end` is called with a user object
and with an SpStr. The body mutates the parameter with `<<`, so the emitter
marks it SpStr-carrying and emits `def tidy(str : String | SpStr)`, which the
object call site cannot satisfy. Dropping the mark (the obvious fix) makes the
signature generic but the body then fails — `str = str.to_s` reassigns the
local, Crystal types it `T | String`, and `str << "!"` is
`undefined method '<<' for String`; wrapping the body's `to_s` in `SpStr.wrap`
does not help either because the local stays a union with `T`. The shape needs
per-call-site specialization with the mutable-String treatment on top, which the
representation does not carry, so the mark is dropped and the call site is named
instead. Manifest delta is exactly the two measured programs, both
BUILDFAIL→**REFUSED** (`test_string_boxed_reader_copied_too_late`,
`test_string_boxed_reader_copy_reopened_dup`). No PASS change, no regression, no
new DIFF. Recorded in `experiments/2026-10-31-spstr-param-object-call.md`.

### M3 iteration 366: a constant hash filled inside a block pins K/V from its first store (1 BUILDFAIL→PASS) (2026-10-31)

`TBL = {}` filled by `each_char.with_index { |ch, i| TBL[ch] = i }` emitted the
boxed carrier, so every read answered `SpValue` and `acc * base + TBL[ch]` did
not build. The analyzer types a constant's empty-hash literal from stores in the
SAME scope (`T2 = {}; T2["a"] = 1` already emits `Hash(String, Int64).new`), but
a store inside a BLOCK is not propagated. The constant-write arm now pins K/V
from the first `C[k] = v` store found anywhere (`cr_const_stored_kv`) and spells
`TBL = Hash(String, Int64).new` (a Crystal constant takes no type annotation;
the constructor spells it), and `cr_bare_empty_value` follows the same pin so
reads and stores stop boxing their key. A sibling probe showed the boxed ARRAY
carrier already answers arithmetic through `sp_add_any`, so only the hash key
boxing needed the pin. Manifest delta is one program: `test_issue_2879`
BUILDFAIL→**PASS**, byte-identical to CRuby on all 24 lines. No regressions, no
new DIFF. Recorded in `experiments/2026-10-31-const-hash-block-store.md`.

### M3 iteration 365: run `20261031-052522` adopted (1,251 PASS) (2026-10-31)

The driver's full run at HEAD (`02d18cd20`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,251 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 306 / BUILDTIMEOUT 0 / REFUSED 6,314** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the 1,244 baseline. Its seven transitions are exactly iterations 361–364, all
BUILDFAIL→PASS: `test_array_mutator_capture_widens`,
`test_hash_eq_empty_literal`, `test_int_array_foreign_values`,
`test_local_rebind_after_self_returning_mutator` (the foreign-store literal
widening, iteration 361), `test_array_index_gap` (the index-store widening, 362),
`test_concat_source_evaluated_once` (the boxed multi-argument `concat`, 363) and
`test_tuple_elem_local` (the fresh mixed-literal tuple read, 364). DIFF holds at
66 with every row classified, so the inventory is unchanged; the baseline diff is
those seven rows only and every gate is green.

### M3 iteration 364: a fresh mixed-literal tuple read is narrowed (1 BUILDFAIL→PASS) (2026-10-31)

`def two = ["a", 7]` answers Crystal's `Array(Int64 | String)`, so every read is
the element union: `two[0].upcase` did not build and `@v = two[0]` could not be
stored into the `String?` slot the analyzer derived. A call whose body is a
single ArrayNode literal creates the array and is read immediately, so a
constant index (negative counted from the end, proven in range) has exactly the
literal's element kind; the read is emitted with `.as(T)`. A homogeneous
literal needs nothing and is left alone, and a LOCAL or constant receiver is
deliberately not covered — a callee could mutate that array between its
creation and the read. The nilable `[]?` form takes the cast too (an in-range
index of a fresh literal can only answer the element). Manifest delta is one
program: `test_tuple_elem_local` BUILDFAIL→**PASS**, byte-identical to CRuby on
all 20 lines. No regressions, no new DIFF. Recorded in
`experiments/2026-10-31-fresh-tuple-read.md`.

### M3 iteration 363: multi-argument `concat` onto the boxed carrier (1 BUILDFAIL→PASS) (2026-10-31)

The largest surviving BUILDFAIL cluster (four programs) is `Pointer#copy_from`
inside Crystal's `Array#concat`. `test_concat_source_evaluated_once` does not
reach `concat` through a bare parameter — `b = []; b.concat(src, src)` has a
PINNED receiver, so the multi-argument fold called
`sp_concat_n(b, src(), src())` and then `Array(SpValue)#concat(Array(Int64))`
did not build. A boxed multi-argument helper now keeps the snapshot rule and
boxes each element (`sp_concat_n_any`), and an exact `Array(UInt8)` overload of
`sp_concat_any` closes the `ambiguous call, implicit cast of UInt8 matches all of
Float64, Int64, Int32` gap for `String#bytes` sources (it boxes `x.to_i64`,
which renders as Ruby's Integer). Manifest delta is four programs — the helpers
are emitted only by programs already using `sp_concat_any`/`sp_concat_n` — and a
targeted run over exactly those turns
`test_concat_source_evaluated_once` BUILDFAIL→**PASS** with every other status
held. The other three `Pointer#copy_from` programs reach `concat` through
parameters (`Array(Int64)#concat(Array(Float64))`, the union-to-union and the
nilable forms), which is the parked poly/nil boundary rung. No new DIFF.
Recorded in `experiments/2026-10-31-concat-boxed-multi.md`.

### M3 iteration 362: an index store widens a non-empty array literal (1 BUILDFAIL→PASS) (2026-10-31)

The iteration-361 scan covered `push`/`<<`/`unshift`/`insert`/`concat`, not a
single-index store: `b = [0, 0]; b[1] = x` with `x` an `Int64 | String` read
stayed `Array(Int64)` and did not build, though the pinned store arm already
emits `sp_arr_idx_store(a, i, sp_box(v))`. `[]=` now counts, but ONLY the
single-INTEGER-index form: adding slice stores widened four programs whose
`a[1..2] = [...]` is deliberately refused on a boxed receiver, so the scan
requires `argc == 2` and an integer index. The gap store then needed two more
pieces: its value is boxed on a pinned carrier, and when the local is in
`gap_arrays` the widening branch spells `Array(SpValue | Nil)` — `sp_arr_gap_store`
pads with `nil`, which a plain `Array(SpValue)` rejects
(`expected argument #1 to 'Array(SpValue)#<<' to be SpValue, not Nil`). Manifest
delta is two programs: `test_array_index_gap` BUILDFAIL→**PASS** (byte-identical
to CRuby, gap and negative index included) and `test_tuple_elem_local`, still
BUILDFAIL on the next seam (`@v = two[0]` emits `Int64 | String` into a
`String?` slot — the tuple literal-index read typing). No regressions, no new
DIFF. Recorded in `experiments/2026-10-31-array-index-store-widening.md`.

### M3 iteration 361: a foreign store widens a non-empty array literal (4 BUILDFAIL→PASS) (2026-10-31)

`a = [1, 2]; a.push(:x)` widened the ANALYZER type but not the emitted one: the
push arm already emits the boxed store (`sp_store_any(a, :x)`), while the
declaration wedge only pinned EMPTY literals, so the local stayed
`Array(Int64)` and the store had no overload. A homogeneous scalar literal that
receives a store of a different element kind is now emitted as the boxed
carrier (`a : Array(SpValue) = [sp_box(1_i64), sp_box(2_i64)] of SpValue`) and
registered in `poly_arrays`; Crystal does not widen a literal to a union
annotation (`type must be Array(SpValue), not Array(Int64)`), so the elements are
boxed explicitly. `concat` onto that carrier goes through a conditional
`sp_concat_any(a : Array(SpValue), other : Array(T)) forall T` (it boxes a
concrete source's elements), and `sp_store_insert_any` now answers the array, as
Ruby's `Array#insert` does (a value-position insert answered nil). The scan
compares `concat`'s argument ELEMENT kind (from the AST for a literal) and skips
`insert`'s index; a first cut that compared whole argument kinds widened
`x.concat(y, x, y)` and regressed `test_concat_self_alias_snapshot`. Manifest
delta is 47 programs; a targeted run over exactly those gives four
BUILDFAIL→PASS (`test_array_mutator_capture_widens`,
`test_hash_eq_empty_literal`, `test_int_array_foreign_values`,
`test_local_rebind_after_self_returning_mutator`) and zero regressions. No new
DIFF. Recorded in `experiments/2026-10-31-literal-widening-store.md`.

### M3 iteration 360: run `20261031-035023` adopted (1,244 PASS) (2026-10-31)

The driver's run at HEAD (`5891e598e`) is adopted and
`test/crystal_corpus_baseline.txt` is re-baselined from it: **PASS 1,244 /
DIFF 66 / EXITDIFF 2 / BUILDFAIL 313 / BUILDTIMEOUT 0 / REFUSED 6,314** over
7,939 programs, with `crystal_corpus_gate.sh` reporting 0 regressions against
the 1,243 baseline. Its three transitions are exactly iterations 356–357:
`test_call_arg_eval_order_scalar` BUILDFAIL→PASS (the guarded pop/shift `T?`
helpers) and `test_hash_new_block_container` plus
`test_hash_new_block_key_type` BUILDFAIL→REFUSED (the block-only `Hash.new`
carrier naming `counts["x"] += 1`). DIFF holds at 66 with every row classified,
so the inventory is unchanged; the baseline diff is those three rows only and
every gate is green.

## Ruby → Crystal divergences handled

These are real semantic differences between the two languages that the emitter
translates for the supported surface:

- **Integer division.** Ruby's `/` on two integers truncates; Crystal's `/`
  always yields a `Float`. The emitter emits `//` when both operands are integer
  types, `/` otherwise.
- **Method names.** A flat translation table rewrites the unambiguous ones:
  `length` → `size` (Array/Hash/String), `include?` → `includes?`.
- **Indexing.** `h[k]` is a `CallNode` named `[]`; emitted as Crystal bracket
  syntax `h[k]`, not `h.[](k)`.
- **Empty arrays.** Crystal cannot infer an empty literal's element type. When
  the inference leaves it poly (the common `a = []` then `a << x` inside a
  block), the emitter looks ahead to the first push and pins `[] of T`.
- **Ranges.** Emitted parenthesised (`(1..5)`) because `..` binds looser than a
  method call; the exclusive-end flag is bit 2 of the Prism range flags.
- **`Struct.new`.** A top-level `X = Struct.new(:a, :b)` becomes a Crystal
  reference-type `class`: a positional `def initialize(@a : T, @b : T)` assigns
  the members in order, and a reader/writer pair is generated for each. Ruby's
  `Struct` is a reference object, so a `class` (not the value-type `struct`
  keyword) matches its aliasing/mutation semantics. `Data.define` is *refused*,
  not translated: it is a value type with member-wise `==`, which a plain class
  answers by identity — emitting it would silently change `a == b`.

## What the corpus covers (and passes)

Two corpora, deliberately. `examples/crystal_poc/` is the 18-program
feasibility probe — each program compared against CRuby, proving the analysis
contract is backend-agnostic. The measurement is the C backend's own corpus:
7,939 top-level `test/*.rb` programs, run against the committed baseline
(`test/crystal_corpus_baseline.txt`). The PoC probe is small enough to read; the
measurement corpus is where a regression or a gain actually shows. It covers
literals, arithmetic (incl. `**`, int vs float division), `while`/`until`,
`if`/`elsif`/`else`/`unless`/ternary, recursion, top-level and class methods,
classes with ivars + `attr_accessor` + `initialize`, Array/Hash/String
operations, string interpolation, ranges (inclusive/exclusive), boolean logic,
and blocks (`each`/`map`/`select`/`sum`/`times`, `next`, nested blocks).

## Results

Measured 2026-10-19 on Crystal 1.21.1 / LLVM 20.1.8, CRuby as the oracle, after
the fourth upstream sync (merging `upstream/master` at `78f436e06`, 839 commits;
`Makefile` was the only conflict, and upstream's analyzer churn cost the emitter
no compile errors):

```
programs: 7939   PASS 715   DIFF 104   BUILDFAIL 521   REFUSED 6599
gate: PASS (686 PASS baselined, 0 regressions; the gate ran against the pre-merge baseline)
difference-test: PASS (agree=82 refuse=20 diverge=5)
```

**Fifth upstream merge and re-baseline (2026-10-31).** `upstream/master` moved
from `78f436e06` to `00abb4825` (3,077 commits). Three files conflicted --
`Makefile`, `docs/README.md`, `src/main.c` -- and all three were resolved by
keeping both sides: the new analyzer objects plus `codegen_crystal.o`, both
README bullets, and both the space-separated `--target` and the accepted-and-
ignored `--string-repr=handle` forms. Upstream deleted `src/share_check.c` and
removed it from `SPINEL_OBJ`, so the merge follows that deletion. The backend
compiled against the new analyzer unchanged, but upstream's one-string rewrite
(`34bc89d2b` "Every String slot holds the handle", `a2eb878c1` "Delete the
String promote passes") removed the per-node promotions the Crystal emitter had
used as its mutable-String signal, and the new method-version/main-singleton
tables changed whose name a call sees. The first full run measured **1,293 PASS
/ 102 DIFF / 365 BUILDFAIL / 7,397 REFUSED** with 16 PASS regressions.

The adaptations are all in the emitter and runtime, never the analyzer:
`cr_value_reads_spstr` recognises a String element read out of a tracked
mutable-String container (`[]`, `first`, `last`, `fetch`, `dig`, `sample`,
`min`, `max`, and the count forms' arrays), `+@`/`String.new` establish the
tracking, and `prepend`/`Array#sample` join the mutable arms; `TY_STRING` and
`TY_STRBUF` are one element kind when an array literal widens; `map!`/
`collect!` do not unbox a second time inside their own fold; a poly-typed
literal receiver still widens for `concat([.., nil])`; an empty array passed to
a parameter the analyzer widened to `Array(SpValue)` is pinned to the boxed
carrier; `out += poly` on a handle-typed local goes through `sp_str_plus`; a
pinned element the block tests for nil unboxes through the new
`sp_unbox_as?`; and main's own singleton method beside Object's of the name is
spelled `k__main<n>` from the shared `Scope.main_n` pass at both def and call
sites. A user global Hash that stores a mutable String keeps a poly-value slot
so the handle survives the store.

A fresh run of the 9,159-program list (`20261031-174500`) measures **PASS 1,314 /
DIFF 105 / EXITDIFF 2 / BUILDFAIL 363 / BUILDTIMEOUT 0 / REFUSED 7,375**, with
**zero regressions** against the pre-merge 1,265-PASS baseline (the committed
baseline had not yet adopted iterations 396/399's 1,268; the merge run's 1,314
is +46 over that expected HEAD). The 1,220 new upstream programs split 39 PASS /
33 DIFF / 76 BUILDFAIL / 1,072 REFUSED. The inventory grew by 40 rows (33 new
DIFFs plus 7 newly divergent old programs) and dropped one stale row:
`crystal_diff_inventory.sh` is 105/105. The ledger is unchanged in shape
(agree=107 refuse=19 diverge=2). The baseline is this run.

**Harness correction (2026-10-20).** The corpus runner now requires
byte-identical stdout *and* a matching exit status, and reports a hang or a
build timeout as its own status instead of folding it into `PASS`/`BUILDFAIL`.
Rechecking every baseline `PASS` moved four programs that the old stdout-only
comparison had counted as passing:

- `test_at_exit_hook_raises_and_exits` — stdout matches, exit status is 5 in
  Crystal and 1 in CRuby (`EXITDIFF`);
- `test_stack_overflow_unhandled` — stdout matches, exit status is 11 in Crystal
  and 1 in CRuby (`EXITDIFF`);
- `test_fiber_capture_no_leak_to_sibling` and `test_fiber_wide_router` — the
  generated binary prints the expected prefix and then hangs
  (`HANG`, killed at the 30 s run timeout).

The committed baseline is therefore `PASS 711, DIFF 102, BUILDFAIL 521,
HANG 4, EXITDIFF 2, REFUSED 6599` on the same 7,939 programs. The two programs
the old inventory had filed under the `timeout` DIFF family (`i1007` and
`times_chain_boxed_receiver`) are two of the four `HANG`s; they had been killed
at the run timeout and compared on their partial output. The 715 row above is
retained as the stdout-only measurement that preceded the harness change. The
pure-spelling batch below then moves the committed baseline to `PASS 727,
DIFF 102, BUILDFAIL 506, HANG 4, EXITDIFF 2, REFUSED 6598`; the honesty pass
after it lands at `PASS 727, DIFF 101, BUILDFAIL 479, HANG 1, EXITDIFF 2,
REFUSED 6629`; the cheap-tail batch lands at `PASS 730, DIFF 103,
BUILDFAIL 465, HANG 0, EXITDIFF 2, REFUSED 6639`; the mutable-String rung
lands at `PASS 850, DIFF 98, BUILDFAIL 396, HANG 0, EXITDIFF 2, REFUSED 6593`.

The corpus grew by 465 programs upstream reorganized into `test/` (29 PASS,
3 DIFF, 49 BUILDFAIL, 384 REFUSED among them). Across the 7,474 programs that
existed before, the merge was behaviorally transparent except for two shapes
where upstream deliberately changed the analysis and the emitter followed:

- Safe navigation is now the node FLAG `nt_safe_nav`, and the call-operator
  string it used to carry is gone; an emitter still reading `call_operator`
  sees `.` and silently turns every `&.` into a plain call — the ledger's
  `safe_nav_nilable_ivar` pin caught the wrong value as a build error, and both
  read sites moved to the predicate.
- A block on `str.each_char/each_line.with_index { }` whose source is no
  variable to read again is now spliced into the synthesized call
  `__enumw_str_chars_with_index(str, off)`, which the C backend answers with a
  loop. The emitter rebuilds the walk over a `tap` — the one spelling that
  answers the String the Ruby call answers while evaluating the source once —
  as the ARRAY of Strings, `chars.map(&.to_s)` / `lines(chomp: false)`, because
  Crystal's own `chars` yields `Char` and Ruby's `each_line` keeps the newline.
  A block that BREAKS stays refused: that splice answers the break's value
  through the call's own break wrapper, which `tap` cannot answer. The ledger
  pins the shape agreeing (`str_walk_splice_with_index`) and its break form
  refusing. `test_enum_chain_with_index_object` returned from refusal to PASS,
  and `test_issue_2879` un-refused to its own pre-merge status, BUILDFAIL — the
  splice had masked its `SpValue` + `Int64` gap. The remaining old-program
  shifts were `reader_shadows_inherited_def` and `strbuf_object_return_element`
  moving BUILDFAIL → REFUSED and `test_block_param_rebound_string_mutation`
  REFUSED → BUILDFAIL, all upstream-driven. The blast radius was proven by
  whole-corpus emission diffs, twice: the splice fix changed the emitted
  Crystal of exactly the two splice-touching programs, and all 1,338 other
  emitted programs were byte-identical to the pre-fix run.

Measured 2026-10-19 on Crystal 1.21.1 / LLVM 20.1.8, CRuby as the oracle, after
the blockless-window round (a block on `coll.each_cons(n)` / `coll.each_slice(n)`
is fed the ONE window Array Ruby feeds it, and Ruby's eager Enumerator is restored
at the source when the source is already in memory and at the consumer when it is
not — described under E8 below):

```
programs: 7474   PASS 686   DIFF 101   BUILDFAIL 473   REFUSED 6214
gate: PASS (686 PASS baselined, 0 regressions)
difference-test: PASS (agree=81 refuse=19 diverge=5)
```

Net against the previous baseline: **+7 PASS, −7 BUILDFAIL**, DIFF unchanged at
101, REFUSED unchanged, gate PASS and no baselined PASS regressed. DIFF held
because one divergence closed (`test_map_untyped_block_result`) as one BUILDFAIL
became a divergence (`test_next_value_each_slice`, whose short last slice raises
where Ruby binds nil). Emission changed in exactly 14 of the 7,474 programs,
established by diffing the emitted Crystal of the whole corpus before and after:
every one of them drives `each_cons` / `each_slice` / a blockless enumerator, so
no status outside that set could move, and within it six went BUILDFAIL → PASS
(`test_each_cons_map_types`, `test_issue_2915`, `test_each_slice_map`,
`test_map_each_cons_typed`, `test_each_slice_cons_to_a`,
`test_range_each_slice_cons`), one DIFF → PASS and one BUILDFAIL → DIFF.

Measured 2026-10-19 on Crystal 1.21.1 / LLVM 20.1.8, CRuby as the oracle, after
the receiver-pin consolidation (the store gates ask ONE question,
`cr_recv_pin_kind`, which now also honors a constant read of an empty container,
a getter that answers one and a second name bound to a boxed container —
described under E8 below):

```
programs: 7474   PASS 679   DIFF 101   BUILDFAIL 480   REFUSED 6214
gate: PASS (679 PASS baselined, 0 regressions)
difference-test: PASS (agree=77 refuse=19 diverge=3)
```

Net against the previous baseline: **+5 PASS, −5 BUILDFAIL**, DIFF and REFUSED
unchanged, gate PASS, and no baselined PASS regressed. All five are programs that
could not build at all, each now byte-identical to CRuby:
`test_module_const_array_widen` (a module constant initialized from `[]`),
`test_issue_3139` (a push through an `attr_reader`),
`test_hash_write_through_getter_alias` (a store through a getter that answers the
container), `test_def_tail_empty_literal` (a method whose every return path is a
bare empty literal) and `test_hash_empty_literal_alias_mixed_keys` (a second name
bound to a boxed hash). Re-measured after the ledger-driven class-getter arm
described below: identical totals and identical per-program statuses, so the
committed baseline is that second run and the arm is corpus-neutral — it exists
because the ledger pins the spelling, not because a corpus program needed it.

Measured 2026-10-19 on Crystal 1.21.1 / LLVM 20.1.8, CRuby as the oracle, after
the store-boxing round 3 (the conditional empty literal fold and pin, the
value-position `Hash.new`/`Array.new` constructors, and the nilable scalar
parameter — described under E8 below):

```
programs: 7474   PASS 674   DIFF 101   BUILDFAIL 485   REFUSED 6214
gate: PASS (674 PASS baselined, 0 regressions)
difference-test: PASS (agree=72 refuse=19 diverge=3)
```

Net against the previous baseline: **+3 PASS, +1 DIFF, −4 BUILDFAIL**, REFUSED
unchanged, and no baselined PASS regressed. The three BUILDFAIL → PASS are
`test_and_or_empty_literal`, `test_conditional_empty_hash_or_array` and
`test_poly_dispatch_value_type_to_s`, all now byte-identical to CRuby; the one
BUILDFAIL → DIFF is `test_root_constant_shadowed_by_module`, whose remaining
divergence is the pre-existing `::Integer` rendering.

Measured 2026-10-19 on Crystal 1.21.1 / LLVM 20.1.8, CRuby as the oracle, after
the E8 round-2 parse-error arms land (the block-call argument parenthesization
and the `recv[k] ||=` lowerings — the assignment-operand parens, the boxed
`sp_or`/`sp_and` truthiness and the boxed-nil miss — described under E8 below):

```
programs: 7474   PASS 671   DIFF 100   BUILDFAIL 489   REFUSED 6214
gate: PASS (669 PASS baselined, 0 regressions)
difference-test: PASS (agree=69 refuse=19 diverge=3)
```

Net against the previous baseline: **+2 PASS, +0 DIFF, −2 BUILDFAIL**, REFUSED
unchanged, and no baselined PASS regressed. The only two transitions are
`test_hash_delete_block_value` and `test_index_or_write_user_recv`, both
BUILDFAIL → PASS and both now byte-identical to CRuby.

Measured 2026-10-18 on Crystal 1.21.1 / LLVM 20.1.8, CRuby as the oracle, after
the E8 arms land (the E8 section below: the unary `+x` identity and the
program-defined `+@`/`-@` renames, the MatchData read wrapper and the two prelude
reopens, and the ivar-receiver and builtin-accumulator store-boxing arms):

```
programs: 7474   PASS 669   DIFF 100   BUILDFAIL 491   REFUSED 6214
gate: PASS (648 PASS baselined, 0 regressions)
difference-test: PASS (agree=66 refuse=19 diverge=3)
```

Net against the committed baseline: **+21 PASS, +2 DIFF, −23 BUILDFAIL**,
REFUSED unchanged, and no baselined PASS regressed. Every gain is a BUILDFAIL
that now builds (twenty run byte-identically, one DIFF is promoted to PASS), and
the three new DIFFs are the classified residuals named under the E8 arms. The
gains break down as unary plus 3, MatchData reads 3, the two prelude reopens 4
(one of them, `inspect_result_survives_gc`, a DIFF promoted to PASS), the ivar
store-boxing receiver 7 (plus one DIFF), and the builtin accumulator 4.

Measured 2026-10-17 on Crystal 1.21.1 / LLVM 20.1.8, CRuby as the oracle, after
the cheap per-name method rung lands (above; `inject`, `format`/`sprintf`,
`rand`, `scan`, `match?`, `each_line`, `chr`, `rand` shapes, `downto`/`upto`,
and the `block_given?` def pair), with the NUL-literal escape fix and the
`%c`-argument rewrite:

```
programs: 7474   PASS 612   DIFF 107   BUILDFAIL 499   REFUSED 6256
gate: PASS (579 PASS baselined, 0 regressions)
difference-test: PASS (agree=50 refuse=19 diverge=7)
```

Net against the re-baseline below: +33 PASS, +8 DIFF, +28 BUILDFAIL, −69
REFUSED — 119 programs stopped being refused; the ones that remain refused in
this rung's names are the named shapes (poly patterns, separator forms,
Ruby-only directives), and the BUILDFAIL/DIFF growth is the corpus machinery
making the *second* obstacle of the unmasked programs visible. The re-baseline
is the merge-transparent state measured earlier the same day:

```
programs: 7474   PASS 579   DIFF 99   BUILDFAIL 471   REFUSED 6325
gate: PASS (528 PASS baselined, 0 regressions)
difference-test: PASS (agree=50 refuse=19 diverge=7)
```

The re-baseline itself was the third upstream merge (498 commits,
bcba2dbd7 → 8a51e2822) measured the same day — behaviourally transparent to the
emitter: the corpus gate ran against the previous baseline with zero
regressions on every one of the 528 baselined PASSes, and the only transitions
on the 127 new upstream programs are 6 PASS, 1 DIFF, 11 BUILDFAIL, 109 REFUSED.
Two ledger divergences (`each_returns_nil`, `param_type_name`) were measured
agreeing pre-merge and post-merge and are promoted to `expect_agree` (the pins
predate the P22u self-returning-iterator rewrite and the P22-era Ruby-like
`.class` name shim).

Measured 2026-10-16 on Crystal 1.21.1 / LLVM 20.1.8, CRuby as the oracle, after
the R2 container rung landed (below):

```
programs: 7347   PASS 573   DIFF 98   BUILDFAIL 460   REFUSED 6216
gate: PASS (528 PASS baselined, 0 regressions)
```

Measured 2026-10-15 on Crystal 1.21.1 / LLVM 20.1.8, CRuby as the oracle, after
P25.0 landed:

```
programs: 7347   PASS 528   DIFF 89   BUILDFAIL 374   REFUSED 6356
gate: PASS (484 PASS baselined, 0 regressions)
```

The 18-program PoC corpus (`examples/crystal_poc/`) remains the feasibility
probe; the 7,474-program corpus above is the measurement.

Every program's stdout is byte-identical to CRuby. `poly_sites` counts expression
nodes the inference left as `TY_POLY`/`TY_UNKNOWN`; `unsupported` counts
constructs outside the subset. Both are near zero across the corpus, which is the
core feasibility signal: **the analysis output was sufficient for a second
backend without modification.**

**Full-corpus baseline.** Run against the C backend's own corpus (top-level
`test/*.rb`), the Crystal target emits cleanly on a subset and refuses the rest
with a line-anchored diagnostic. The C backend compiles all of them, so the gap
is entirely the Crystal subset.

Measured 2026-10-15 on Crystal 1.21.1 / LLVM 20.1.8, CRuby as the oracle, as
the P24 baseline (`test/crystal_corpus_baseline.txt`, 7,347 rows):

```
PASS 484   DIFF 86   BUILDFAIL 347   REFUSED 6,430
```

The gate's rule, and the one every phase above is held to: a change may add
PASSes and may turn a DIFF/BUILDFAIL into a named refusal, but **must never
make a previously-PASSing program stop passing**.

Working through Crystal 1.21's removal of `untyped` revealed that the earlier
"defer to dynamic dispatch on untyped receivers" strategy was not viable (there
is no `untyped` type). As a result, we converted poly-receiver calls and poly
containers to honest refusals rather than emitting parse errors. While this
lowered the emit-clean count relative to the Phase 2 interim (851 → 682), it
removed a large class of silent build failures and moved the boundary to honest,
measurable refusals.

Phase 2 lifted coverage by translating optional parameters, multi-assign, index
reads/writes, constants/constant-paths, modules (and nested ones),
`case`/`when`, `self`, and a widened method table; it also turned side-effecting
class/module bodies into honest refusals rather than silently reordered output.

Of the programs that still emit, the main build failures are now concentrated in
nilability mismatches (type is `(T | Nil)` but code expects `T`), a few method
differences, and the remaining poly/unknown container cases that we continue to
refuse. The top remaining refusal reasons are poly containers, unknown method
calls, keyword/rest parameters, block parameters, and `yield`. Driving the
emit-clean count up while keeping refusals honest is the work that follows.

**Measured results.** The table below is a same-corpus, same-harness before/after
so the deltas are meaningful: the baseline is commit `bd1f9b4a` built in a
worktree, and both sides run the top-level `test/*.rb` corpus through the fixed
`scripts/crystal_corpus.sh`. Building each emitting program and comparing its
output against CRuby gives:

| outcome | baseline | P2 | P3 | P4 | P5 | P6 | P7 | P8 | P9 | P10 | P11 | P12 | P13 | P14 | P15 | P16 | P17 | P18 | P19 | P20 | P21 | P22c | P22d | P22e | P22f | P22g | P22h | P22i | P22j | P22k | P22n | P22o+p | P22q | P22r | P22s | P22t | P24 | **P25.0 (current)** | meaning |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| corpus | 4417 | 4417 | 4418 | 4398 † | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | 4398 | **4398** | programs run |
| emit-clean | 757 | 786 | 787 | 778 | 778 | 778 | 778 | 777 | 777 | 777 | 777 | 777 | 734 | 673 | 663 | 664 | 664 | 663 | 656 | 644 | 642 | 645 | 646 | 648 | 656 | 671 | 678 | 681 | 681 | 680 | 680 | 688 | 687 | 691 | 691 | 691 | **691** | emits Crystal at all (the rest refuse) ‡ |
| PASS | 196 | 256 | 257 | 264 | 268 | 278 | 289 | 294 | 297 | 300 | 303 | 305 | 307 | 307 | 308 | 315 | 321 | 325 | 325 | 327 | 327 | 328 | 333 | 340 | 348 | 364 | 365 | 366 | 369 | 369 | 378 | 396 | 397 | 401 | 402 | 403 | **404** | builds and output is byte-identical to CRuby |
| DIFF | 70 | 102 | 102 | 89 | 88 | 78 | 67 | 61 | 58 | 55 | 52 | 50 | 49 | 49 | 50 | 50 | 50 | 50 | 50 | 49 | 49 | 50 | 51 | 53 | 53 | 56 | 56 | 56 | 57 | 57 | 55 | 55 | 55 | 55 | 54 | 53 | **52** | builds, but disagrees with CRuby |
| BUILDFAIL | 491 | 428 | 428 | 425 | 422 | 422 | 422 | 422 | 422 | 422 | 422 | 422 | 378 | 317 | 305 | 299 | 293 | 288 | 281 | 268 | 266 | 267 | 262 | 260 | 252 | 258 | 257 | 259 | 255 | 254 | 247 | 237 | 235 | 235 | 235 | 235 | **235** | the emitted Crystal does not compile |
| REFUSED | 3659 | 3631 | 3631 | 3620 | 3620 | 3620 | 3620 | 3621 | 3621 | 3621 | 3621 | 3621 | 3664 | 3725 | 3735 | 3734 | 3734 | 3735 | 3742 | 3754 | 3756 | 3753 | 3752 | 3745 | 3745 | 3720 | 3720 | 3717 | 3717 | 3718 | 3718 | 3710 | 3711 | 3707 | 3707 | 3707 | **3707** | refused at the Ruby line, with a reason |

‡ From P22h on, `emit-clean` is exactly PASS+DIFF+BUILDFAIL; earlier columns were
counted independently and can drift by a few programs (P22g shows 671 against 678).
P22l was tried and reverted (−3 PASS / 0 gained), and P22m is metrics-neutral, so
neither gets a column.

**Post-merge re-baseline (upstream `matz/spinel`, 2026-10-13).** The fork was
merged with `upstream/master` (7576 commits ahead of the fork base) as
`73fede85a`. The Crystal backend compiled unchanged — the analyzer API it uses
survived the rewrite — but the analyzer's *inference and desugaring* changed,
shifting the same 4398-program corpus from 404/52/235/3707 to 401/53/237/3707.
Backend-addressable regressions were then fixed in two rounds: `find_index`→`index`
and `Range#%`→`step` (`62c841df`, giving 403/54/236/3705), then the union-receiver
`slice` refusal, `minmax`→`.minmax?.to_a`, `entries`→`to_a`, the `Range#step`
block-form receiver (`5e229d84`), and Ruby-style `.class` rendering via a runtime
name shim (`b9a123bd`, gated to rendered uses), giving **413 PASS / 53 DIFF /
239 BUILDFAIL / 3693 REFUSED** before the 7 `.class`-unmasked latent gaps were
then refused (`f78a086b`), giving **413 PASS / 53 DIFF / 226 BUILDFAIL / 3706
REFUSED**. The remaining transitions are upstream-driven
(Float inference to `10.0`, new synthesized `GlobalVariableReadNode`s from the
load-path preamble), an upstream test change, or spun's own expected output
(`ruby_engine_dead_branch`); two behavior-preserving refactorings of the call
emitter followed (`cr_emit_args`/`CrCall`/`cr_emit_index_call`). The corpus was
re-baselined in place to this state.

**Full-list re-baseline (2026-10-15).** The upstream merge also brought ~2,765 new
top-level `test/*.rb` programs, but `crystal_corpus_list.sh`'s output and the
committed baseline were never reconciled: every count above (and every reported
metric since the merge) described only the fork's 4,398-program subset, leaving
39% of the current corpus outside every metric — including programs the backend
already passes. The *full* list is now 7,162 programs; a fresh run of it
(`scripts/crystal_corpus.sh "$(scripts/crystal_corpus_list.sh)" …`) measures
**468 PASS / 73 DIFF / 322 BUILDFAIL / 6,299 REFUSED**, and
`test/crystal_corpus_baseline.txt` is re-baselined to that result (7,162 rows).
The 4,398-program subset reproduced its baseline with **zero transitions**,
which is the determinism check on the harness; the 2,765 newly included programs
split 47 PASS / 21 DIFF / 113 BUILDFAIL / 2,584 REFUSED, so the re-baseline adds
47 free PASSes to the gate's protection. One dead row
(`test_byref_poly_receiver_keeps_value_abi`, deleted upstream in `cc510f850`) was
dropped. From here on, "the corpus" means the full 7,162-program list.

**Second upstream merge and re-baseline (2026-10-15).** `upstream/master` moved
another 597 commits (`4983b60dc` → `bcba2dbb7`) and rewrote the shared analyzer
and codegen again. The merge was clean, the backend compiled unchanged, and the
7,162 programs already baselined showed **zero transitions attributable to the
merge** — the only twelve transitions among them are P24's own (above). The list
grew to **7,347** programs (185 new upstream tests); a fresh run of it measures
**484 PASS / 86 DIFF / 347 BUILDFAIL / 6,430 REFUSED**, and
`test/crystal_corpus_baseline.txt` is re-baselined to that result (7,347 rows).
The 185 new programs split 3 PASS / 3 DIFF / 7 BUILDFAIL / 172 REFUSED; the
emitting few are upstream `.class`/poly-container tests and their BUILDFAILs are
the same allowlisted-call gaps the corpus already tracks, not merge damage.

**A flaky upstream test the merge picked up (2026-10-15).** The merge also
brought `test/thread_sleep_wakeup_short.rb`, an upstream timing test. Its
fastest-of-50 assertion can fail on a saturated runner, and it did: macOS CI
failed it on the pushed merge, while upstream's own master CI failed it
*identically* at `bcba2dbb7` — the commit merged here — and passed on a re-run,
so the fork is not implicated (the merge leaves every shared source the test
exercises untouched). Upstream has since rewritten the assertion in PR #9252
(`4a55d4581`): count how many of 200 sleeps woke within 0.9 ms and ask for at
least 20 — tolerant of a busy virtual runner, yet still failing the pre-condvar
runtime 40 runs of 40. `04bdd4f2d` cherry-picks that fix. It touches only the
test and its `.expected`, and the program is `REFUSED` under the Crystal target
either way, so no metric in this document moves.

(Phase commits, for the column headers: P2 `a8455324`, P3 `2b722b6d`,
P4 `42923c6d`, P5 `d115b402`, P6 `a5eb7684`, P7 `f8ba43ac`, P8 `bc5dd918`,
P9 `a3fc1ffd`, P10 `d06db81e`, P11 `e35d1fb3`, P12 `9f4e8772`,
P13 `7725fc9d`, P14 `3adf0168`, P15 `c2f2eb1d`, P16 `ed1ea4ae`,
P17 `9c616578`, P18 `9b7ec7d3`, P19 `0c1b225c`; the P19 → P20 deltas in the
table above belong to the honesty pass `f1234994`, not to the boxed runtime,
which is metrics-neutral — P20 adds the runtime and its staged emitter seam and
is measured below. The P20 → P21 deltas are the container half: **+0 PASS,
+0 DIFF, −2 BUILDFAIL, +2 REFUSED**, zero PASS regressions.)

† Phase 4 drops `test/promote_*.rb` (20 programs) from the list — the same filter
the Makefile applies to the C backend's raise/wrap runs, because those tests only
have defined output under `--int-overflow=promote` and the Crystal target has no
promote mode. To keep the deltas honest they are measured on the same list:
Phase 3 restricted to the 4398 shared programs is PASS 257 / DIFF 99 /
BUILDFAIL 426 / REFUSED 3616. Against that, Phase 4 is **+7 PASS, −10 DIFF,
−1 BUILDFAIL, +4 REFUSED, with zero PASS regressions** — every changed program
moved from DIFF to PASS (a fixed translation), DIFF to a named refusal, or
BUILDFAIL to a named refusal. Phase 5 adds **+4 PASS, −1 DIFF, −3 BUILDFAIL,
+0 REFUSED**, Phase 6 **+10 PASS, −10 DIFF, +0 BUILDFAIL, +0 REFUSED**, and
Phase 7 **+11 PASS, −11 DIFF, +0 BUILDFAIL, +0 REFUSED**, Phase 8
**+5 PASS, −6 DIFF, +0 BUILDFAIL, +1 REFUSED**, Phase 9
**+3 PASS, −3 DIFF, +0 BUILDFAIL, +0 REFUSED**, Phase 10
**+3 PASS, −3 DIFF, +0 BUILDFAIL, +0 REFUSED**, Phase 11
**+3 PASS, −3 DIFF, +0 BUILDFAIL, +0 REFUSED**, Phase 12
**+2 PASS, −2 DIFF, +0 BUILDFAIL, +0 REFUSED**, and Phase 13
**+2 PASS, −1 DIFF, −44 BUILDFAIL, +43 REFUSED**, Phase 14
**+0 PASS, +0 DIFF, −61 BUILDFAIL, +61 REFUSED**, Phase 15
**+1 PASS, +1 DIFF, −12 BUILDFAIL, +10 REFUSED**, Phase 16
**+7 PASS, +0 DIFF, −6 BUILDFAIL, −1 REFUSED**, Phase 17
**+6 PASS, +0 DIFF, −6 BUILDFAIL, +0 REFUSED**, Phase 18
**+4 PASS, +0 DIFF, −5 BUILDFAIL, +1 REFUSED**, Phase 19
**+0 PASS, +0 DIFF, −7 BUILDFAIL, +7 REFUSED** — all with zero PASS regressions
and no change to any program other than the ones named below. The P20 runtime is
separately metrics-neutral (see [P20](#p20-the-boxed-value-runtime)); the
`+2 PASS, −1 DIFF, −13 BUILDFAIL, +12 REFUSED` the table shows against P19 is the
`f1234994` honesty pass. P21 (see [P21](#p21-widened-scalar-arrays)) is
**+0 PASS, +0 DIFF, −2 BUILDFAIL, +2 REFUSED** — the two BUILDFAILs whose
heterogeneous array held a container element are now honest refusals at the
offending push. P22c (see [P22](#p22-object-boxing-via-spbox)) is
**+1 PASS, +1 DIFF, +1 BUILDFAIL, −3 REFUSED** — the widened array now accepts a
boxable object/container element, which turns `poly_array_range_aref` into a PASS
and, on two other programs, unblocks the rest of a file whose remaining code
touches a pre-existing auto-splat / `with_index` gap (now visible). P22d is
**+5 PASS, +1 DIFF, −5 BUILDFAIL, −1 REFUSED** — the `with_index` chain
translation (see [P22](#p22-object-boxing-via-spbox)) closes the larger of those
two gaps. P22e is **+7 PASS, +2 DIFF, −2 BUILDFAIL, −7 REFUSED** — boxed
instance variables, gated so every trade is an improvement (see [P22](#p22-object-boxing-via-spbox)). P22f is **+8 PASS, +0 DIFF, −8 BUILDFAIL, +0 REFUSED** — class/module-body declarations, again with no REFUSED→BUILDFAIL trade (8 REFUSED → PASS and 8 BUILDFAIL → REFUSED). P22g is **+16 PASS, +3 DIFF, +6 BUILDFAIL, −25 REFUSED** — `yield` methods (see [P22](#p22-object-boxing-via-spbox)); it exposes 7 separate pre-existing gaps as REFUSED → BUILDFAIL, documented in its section. P22h is **+1 PASS, +0 DIFF, −1 BUILDFAIL, +0 REFUSED** — a comparison at a widened parameter boundary, the first step of the boundary-boxing direction P22b pointed at (see [P22](#p22-object-boxing-via-spbox)). P22i is **+1 PASS, +0 DIFF, +2 BUILDFAIL, −3 REFUSED** — compound assignment to a scalar instance variable, a weak trade whose two build errors are pre-existing gaps documented in its section. P22j is **+3 PASS, +1 DIFF, −4 BUILDFAIL, +0 REFUSED** — a conditionally-assigned ivar declared nilable, plus the `&.` → `try` rewrite that fix exposed (see [P22](#p22-object-boxing-via-spbox)); it clears one of P22i's two trades and adds no new ones. P22k is **+0 PASS, +0 DIFF, −1 BUILDFAIL, +1 REFUSED** — a call to a user-defined method on a statically unknown receiver is refused by name rather than emitted as a build error, closing P22i's second trade (see [P22](#p22-object-boxing-via-spbox)). P22l was tried — receiver dispatch on a widened parameter — measured at **−3 PASS / 0 gained**, and reverted (see its post-mortem in the P22 section). P22m is **metrics-neutral** (+0 everywhere) — the `SpBox#sp_send` seam, landed additive and verified by direct execution. P22n is **+9 PASS, −2 DIFF, −7 BUILDFAIL, +0 REFUSED** — the superclass carried into the class header. P22o+p is **+18 PASS, +0 DIFF, −10 BUILDFAIL, −8 REFUSED** — the inheritance call path completed and `super` translated (see [P22](#p22-object-boxing-via-spbox)); four latent build errors the newly-real relation exposed became named refusals, one DIFF became a PASS, and the single remaining REFUSED→BUILDFAIL (`class_value_new_optional_param`) is the documented class-value-constructor limitation. P22q is **+1 PASS, +0 DIFF, −2 BUILDFAIL, +1 REFUSED** — parse-clean emission (symbol quoting, do/end-block calls in operand position) plus the implicit-parent `super` whitelist, landed with one BUILDFAIL→PASS and one BUILDFAIL→REFUSED (see [P22](#p22-object-boxing-via-spbox)). P22r is **+4 PASS, +0 DIFF, +0 BUILDFAIL, −4 REFUSED** — the first desugared-Enumerable passthrough, scoped to the methods whose Crystal stdlib form is byte-identical; the broader candidate set was measured at 21 PASS / 5 DIFF / 25 BUILDFAIL and rejected as dishonest (see [P22](#p22-object-boxing-via-spbox)). P22s is **+1 PASS, −1 DIFF, +0 BUILDFAIL, +0 REFUSED** — a DIFF-cluster pass that inventoried all 55 `DIFF`s by root cause and fixed the one clear emitter bug (adjacent interpolated literals were emitted empty); the other 54 are analysis- or runtime-level gaps recorded in the plan (see [P22](#p22-object-boxing-via-spbox)). P22t is **+1 PASS, −1 DIFF, +0 BUILDFAIL, +0 REFUSED** — a `{ **h, k: v }` hash literal is now emitted as a `.merge` chain (Crystal has no hash-literal double-splat; the splat was previously emitted as `nil => h`), plus a defensive refusal for an unmodeled interpolation part (see [P22](#p22-object-boxing-via-spbox)). P22u is **+1 PASS, −1 DIFF, +0 BUILDFAIL, +0 REFUSED** — a value-position signal lets the emitter answer Ruby's receiver for a self-returning element iterator whose value is used (`recv.tap { |r| r.m { … } }`), instead of Crystal's `nil` (see [P22](#p22-object-boxing-via-spbox)).

Phases 1–2 together are **+60 PASS over the baseline with zero PASS regressions**
(every program that passed on the baseline still passes), and Phase 3 adds a further
+1 (`test/struct_member_write.rb`) on a corpus one program larger — 4417 → 4418 — also
with zero PASS regressions and **no status change on any of the 4417 shared programs**.
The emit-clean count rose by 29 through Phase 2: the honesty-gate work
below turns programs that previously emitted broken Crystal into line-anchored
refusals, and the method sweep, regex-literal support, the `attr_accessor` fix
(below), and the `Struct.new` translation (below) add most of them back. Phase 3
left emit-clean unchanged — `[]=` needs no new typing — and the newly agreeing cases
are the focused `[]=` tests. The new
DIFFs are the remainder — programs
that now compile but disagree with CRuby on an edge case (empty `min`/`max`,
`Array#fill` with a Range, blockless `each_index`, `String#tr` ranges,
numeric-string `upto`, `squeeze` with a charset argument, `transform_values` block
form, `chunk_while` on a Range, and a few regex edge cases; the `min`/`max`,
`tr`-range and `squeeze`-charset ones were cleared by the later phases below). A
DIFF is a strictly better state than a BUILDFAIL: the translation compiles, and
the remaining gap is a named, measurable behavior difference rather than a broken
file.

Phase 4 then went after the worst DIFFs — the ones where the emitted Crystal
*raises at run time* while CRuby completes — and found that all of them were bugs
in our own translations rather than inference gaps, so each has a small,
line-anchored fix:

- **`String#chars`.** Ruby yields an array of one-character **Strings**; Crystal
  yields `Char`. The analyzer already models the result as a string array, so a
  later use of the element as a String (a hash lookup, `==` against a literal)
  raised. The blockless form now emits `.chars.map(&.to_s)`; the *block* form
  cannot be rewritten without changing what the block parameter is, so it is
  refused. This fixed `issue_2903` and `issue_2929`.
- **Named format references.** `"%<n>d" % {n: 9}` is passed through to Crystal's
  `String#%` (i.e. `sprintf`), whose named references index the hash with a
  **String** key (`string/formatter.cr`). Ruby reads the symbol-keyed hash we emit,
  so it raised `KeyError`. A literal format with `%<name>` / `%{name}` now emits
  `arg.transform_keys(&.to_s)`. This fixed `format_named`.
- **`String#to_i(base)`.** Crystal's `to_i` is `strict: true` by default (raising
  `ArgumentError` where Ruby answers `0`) and rejects base `0` and `_` separators.
  An explicit-base call now emits `strict: false, underscore: true` and, for base
  `0`, `prefix: true, leading_zero_is_octal: true` (Crystal rejects base 0, so the
  default valid base is kept and prefix detection does the autodetect per string),
  with a `{ 0 }` block for Ruby's "no valid digits means 0". This fixed
  `string_to_i_base` and `string_to_i_base_zero`. The same `strict` default affects
  bare `s.to_i`; that shape is far more common (114 programs) and is left for a
  separate pass.
- **`Float#to_i`.** Crystal's `Float#to_i` returns an `Int32` and raises past
  2³¹; Ruby's returns a full Integer. Float receivers now emit `.to_i64`, which
  matches Ruby across the Int64 range; a float literal outside that range is
  refused (Ruby returns a Bignum, Crystal raises `OverflowError`).
- **Named capture reads.** `s[/re/, "name"]` answers `nil` in Ruby when the group
  did not participate; Crystal's `String#[]` declares a non-nilable `String` and
  asserts. It now emits the `[]?` form. This fixed `issue_3082`.
- **`min`/`max` on empty.** Crystal raises `Enumerable::EmptyError`; Ruby answers
  `nil`. In a nil-tolerant position (`min?` / `max?`) it now answers nil. This
  fixed `empty_int_array_min_max`.

Two constructs that could only differ at run time are now refused rather than
shipped as a crash. A `sub`/`gsub` replacement using Ruby's `\&` (whole match) or
`\k<name>` (empty when the group did not participate) is refused: Crystal's
replacement parser leaves `\&` literal and *raises* for a non-participating
`\k<name>`, so the two languages are not interchangeable. And an integer that
would overflow `Int64` at run time cannot be caught — see the integer-width
limitation below — so the `promote_*` tests, which exist only to exercise
`--int-overflow=promote`, are excluded from the Crystal corpus as they already are
from the C backend's raise-mode runs.

Also fixed along the way: the exception-class refusal now **names the class** it
is refusing (`the exception class 'FrozenError' has no Crystal equivalent: …`),
where before the message only listed what Crystal *does* define.

Phase 5 closed two follow-ups that Phase 4 surfaced:

- **Operator precedence in receiver position.** The emitter never parenthesized
  a subexpression that is itself an infix/prefix operator, so `(2 * 3).to_s`
  emitted `2_i64 * 3_i64.to_s()` (which Crystal parses as `2 * (3.to_s)`) and
  `(h[1] + h[2]).to_s` compiled to something else entirely. Ruby and Crystal
  share operator precedence, but Crystal binds `.` (and `[`) tighter than every
  operator, so an operator node in receiver *or operand* position (`a * (b + c)`)
  needs explicit parentheses. `cr_emit_recv` now wraps such a node at every
  receiver site (`[]`, `[]=`, `at`, the generic call, `min`/`max`, `chars`,
  `to_i`) and on both operands of a binary operator. This turned three
  BUILDFAILs and one DIFF into PASS (`empty_hash_int_int_promote`, `gsub_sub_block`,
  `at_exit_hook_survives_collection`, `issue_2913`) with no output change
  anywhere else.
- **Bare `String#to_i`.** Phase 4 fixed only the explicit-base form; a bare
  `s.to_i` still raised `ArgumentError` on non-numeric input where Ruby answers
  `0`. It now emits `s.to_i(strict: false, underscore: true) { 0 }`, matching
  Ruby on trailing garbage, `_` separators, empty strings, and whitespace, while
  leaving the default base in place.

Phase 6 then cleared the largest remaining coherent DIFF clusters:

- **User-defined `to_s`/`inspect` were ignored.** Crystal renders an object
  through `to_s(io : IO)` / `inspect(io : IO)`, and every Ruby `to_s`/`inspect`
  is no-arg, so an emitted no-arg override was what `obj.to_s` returned but never
  what `puts obj`, `"#{obj}"` or `p obj` reached — those used Crystal's default
  `#<Obj:0x…>`. For a no-arg `to_s`/`inspect` the emitter now also emits a
  delegating `def to_s(io : IO) : Nil; io << to_s; end` (same for `inspect`), so
  the program's method is the one the formatters use. Fixed `value_type_interp_to_s`,
  `puts_object_to_s_poly`, `value_obj_boxed_to_s`, `puts_object_nested_new_arg`
  and `i994`.
- **Nested `Array#join`.** Ruby's `join` recursively flattens nested Arrays;
  Crystal's renders a nested Array with its inspect form. Array receivers now
  emit `.flatten.join(…)`, and `flatten` recurses through exactly the same set
  (Arrays, not other enumerables). Fixed `array_join_nested`.
- **Charset arguments.** Ruby's `tr` expands `a-z` ranges; Crystal's does not, so
  a literal charset is expanded at emit time. And a lone `"^"` is a literal caret
  in Ruby while Crystal's `delete`/`count`/`squeeze` negate the empty set and
  match everything, so it is emitted escaped. Fixed `string_charset_escape`,
  `string_charset_range_notation`, `str_delete_count_negation` and `str_squeeze_arg`.

Phase 7 closed the **Hash inspection** cluster — the single largest remaining
group. Crystal prints a symbol-keyed hash as `{:a => 1}`; CRuby 4.0 prints
`{a: 1}` for a plain-label key and `{"a-b": 1}` for one that is not, and `p`,
`puts` and `#{}` all go through `inspect`/`to_s`. Since the C backend already
reproduces CRuby's spelling byte-for-byte, every generated program now carries a
small `Hash#inspect`/`#to_s` shim that matches it (a key is a label when it is a
letter or `_` — or any non-ASCII codepoint — followed by letters/digits/`_`, with
an optional trailing `?`/`!`; operators, `@x`, `$y` and `1abc` stay quoted). This
is the one place the emitted program reopens a core class; it changes only
formatting, and the full corpus shows no PASS regression. It resolved
`array_to_h_pairs`, `begin_value_body_local`, `each_with_index_to_h`,
`hash_block_methods_variants`, `hash_inspect_poly`, `hash_transform_keys_cross`,
`issue_3138`, `p_as_expression`, `print_puts_expression_and_kinds`,
`to_h_with_block` and `typed_hash_inspect_and_each_value`, and let the
`struct_to_h_print` difference-ledger entry be promoted from DIVERGE to AGREE.

Phase 8 closed most of the **Regexp** cluster:

- **`Regexp#to_s` / `#inspect`.** CRuby renders a pattern as `(?<on>-<off>:src)`
  for `to_s` (and `"#{/re/}"`), with the flag letters in the order `m,i,x`
  enabled-first, and as `/src/flags` for `inspect`. Crystal prints
  `(?-imsx:...)` — its own flag set (`s` for dotall) and order — and orders
  inspect's flags `i,m,x`. The emitted `Regex#to_s` / `#inspect` shim reproduces
  CRuby's exact spelling (and its `/`-escaping). Fixed `issue_3061`,
  `regexp_render_source_variable`, `regexp_string_interpolation`.
- **`Regexp#options`.** Ruby returns the Integer bitmask (1=IGNORECASE,
  2=EXTENDED, 4=MULTILINE); Crystal returns its `Regex::Options` enum, which the
  stdlib uses internally and so cannot be overridden. `.options` on a regex
  receiver is rewritten to the shim's `ruby_options`. Fixed `regexp_source_options`.
- **`\h` / `\H`.** Ruby's are the hex-digit class; PCRE2 reads them as horizontal
  whitespace (and its negation), so the pattern is rewritten at emit time,
  splicing the members inside a character class and wrapping them outside. Fixed
  `regex_hex_shorthand`.
- **Sub/gsub pre/post-match backreferences.** `` \` `` and `\'` (and `\+`, the
  last group) are expanded by Ruby and left literal by Crystal, so they join
  `\&` and `\k<name>` in the honest refusal. `sub_prematch_backref` moves
  DIFF → REFUSED.

`test/regexp_split_compat.rb` stays a documented DIFF: CRuby's `split(regex)`
(zero-width matches split into characters, capture groups included, trailing
empties dropped unless the limit is negative) cannot be reproduced by Crystal's
own `split`, and a blanket refusal would regress the passing
`test/string_split_capture.rb`, so the one program is left visible rather than
traded for a correct one.

Phase 9 cleared three Ruby-shape mismatches:

- **`Array#values_at` / `zip`.** Crystal answers a Tuple (and, for `zip`, an
  Array of Tuples) where Ruby answers an Array, so the result was rendered and
  compared with `{}` instead of `[]`. Both are now followed by `.to_a` /
  `.map(&.to_a)`, which keeps a later `|a, b|` destructuring working. Fixed
  `values_at` and `issue_2995`.
- **`String#split(" ")`.** A literal single space selects Ruby's whitespace
  (awk) mode — leading whitespace stripped, runs collapsed — which is exactly
  Crystal's no-argument `split`; the literal-space form was splitting on spaces.
  It is rewritten to the no-arg form (carrying a limit when present). Fixed
  `str_split_space_whitespace`.

The rest of the tuple/iterator tail (`each_with_index` and `chunk` yielding
Tuples, `each`/`each_slice` returning nil instead of the receiver, un-materialized
lazy iterators) needs the emitter's iterator/materialization machinery reworked,
and is left as tracked DIFFs (the whitespace/limit/trailing-empty `split` cases
were later closed by Phase 11).

Phase 10 was a contained batch of two stdlib-semantics fixes:

- **`ENV[k]`.** Ruby's `ENV` is a String-keyed Hash: a missing key answers `nil`.
  Crystal's `ENV[]` raises, but `ENV[]?` answers nil and `ENV[]=` already accepts
  nil to delete — so the read is emitted with `?`. Fixed `env_nil_string_to_s` and
  `env_string_inference`, and closes the `ENV[]` entry in the gap list below.
- **`Math.lgamma`.** Ruby answers `[log|Gamma(x)|, sign]`; Crystal answers the log
  alone. The emitted call is paired with a synthesized `sp_lgamma_sign` (the sign
  is `-1` on the negative intervals where `floor(x)` is odd and at `-0.0`, `+1`
  otherwise), which reproduces CRuby's `lgamma_r` convention at the poles. Fixed
  `issue_3116`.

Phase 11 closed the **`String#split`** cluster (everything but the regex-
separator case). Ruby and Crystal's `split` disagree on three axes at once — a
single-space or `nil` separator is whitespace (awk) mode with leading whitespace
stripped and runs collapsed; the default limit drops trailing empty fields; and
a positive limit caps the field count with the unsplit remainder last while a
negative limit keeps trailing empties. The Crystal emitter now routes a String
(or `nil`, or no) separator through `sp_ruby_split`, a direct port of the C
backend's `sp_str_split_{ws,ws_limit,drop_trailing,limit}` pair (so the two
backends share one definition of the semantics), and a block form yields each
field via `.each`. Fixed `str_split_trailing_empty`,
`str_split_space_dynamic_limit` and `string_split_block`. A Regexp or Char
separator keeps the plain path, so `regexp_split_compat` remains a DIFF.

Phase 12 took on the **iterator / Tuple** cluster. Two contained fixes landed: a
blockless `each_index` is a lazy `Iterator` in Crystal, so `each_index.map { }`
returned a `MapIterator` where Ruby returns an Array — it is now materialized
with `.to_a`; and `Enumerable#first(n)` on an iterator answers a lazy iterator, so
`first(n)` now gets a trailing `.to_a` (identity for an Array). Together these
fixed `issue_3160` and `issue_3171`.

The rest of the cluster is genuinely blocked, and the reason is worth recording
because it is the same shape in every case: **Crystal's Tuple is Ruby's pair
Array, and the two are only interchangeable on one side.** `each_with_index`,
`with_index`, `zip` and `chunk` yield `{a, b}` Tuples where Ruby yields `[a, b]`
Arrays. A whole-capture or `p` of the pair wants the Array spelling (`{}` vs
`[]`), but a destructuring block (`|a, b|`) works on a Tuple by auto-splat and
fails on an Array (Crystal does not auto-splat arrays). Since Ruby's `Pair` has
no static type, no single emission is right for both uses of the same call —
`enumerator_with_index_gc` even contains both in one program. Converting to an
Array also erases the positional types (`Tuple#to_a` is a union element type),
so `chunk { } .map { |k, xs| ... }` stops compiling. The remaining programs
(`each_with_index_reduce_seed`, `enumerator_with_index_gc`, `issue_3225`,
`poly_builtin_arm_container_read`) need either a per-`Tuple` inspect override,
which Crystal does not allow (`Tuple` cannot be reopened), or a context-aware
shape choice in the emitter. The `each`/`each_slice`-returns-the-receiver cases
(`range_each_slice_returns_receiver`, `enumerator_*`) are blocked for a second
reason: the desugarer materializes the receiver to `.to_a` before the call, so
wrapping the call in `.tap` would return the materialized array, not Ruby's
original receiver — and Ruby's `Enumerator` inspect format has no Crystal
counterpart anyway.

Phase 13 was an **honesty pass on the `BUILDFAIL` bucket**, which had grown to
422 — larger than PASS. The dominant cause (206 of 422) was `undefined method`:
the honesty gate is a *name* allowlist plus a 2-entry receiver-typed table, so a
method Crystal lacks on the *receiver's type* slipped through whenever the
receiver was a local rather than a bare constant — `t.value` on a Thread,
`t.utc`/`strftime` on a Time, `re.match?(..)` on a Regex, a Fiber transfer. Those
compiled to "undefined method" instead of refusing at the Ruby line. The
receiver-typed table now carries the Thread / Time / Fiber / Regex methods
Crystal genuinely lacks (the class-receiver shapes — `Thread.value`,
`Time.mktime` — were already in its `mod` table). Two Time methods Crystal *does*
have equivalently are remapped rather than refused (`utc` → `to_utc`,
no-argument `getlocal` → `to_local`); the mutating `gmtime`/`localtime` and the
argument-taking `getlocal(offset)` have no equivalent and are refused. Net:
**42 BUILDFAILs became line-anchored refusals, 2 became PASS, 1 DIFF became a
refusal, and no PASS regressed** — emit-clean fell (777 → 734) by design, since
those 42 programs were never actually building.

The same phase made the metrics reproducible and regression-proof:

- `scripts/crystal_corpus_list.sh` emits the corpus list deterministically
  (top-level `test/*.rb`, minus `test/promote_*.rb` and `test/crystal_struct.rb`),
  so the numbers above can be rebuilt from a clean tree.
- `test/crystal_corpus_baseline.txt` is a committed snapshot, and
  `scripts/crystal_corpus_gate.sh <results.txt>` fails if any baselined PASS
  stops passing (other transitions are reported, not failed). This is the
  zero-regression rule every phase here has been held to, now executable.

Phase 14 continued the same honesty sweep on the remaining `undefined method`
tail. The receiver-typed table grew three kinds of rule:

- **Class-object reflection** — `Dog.ancestors`, `Dog.superclass`,
  `M.const_get`, `Dog.method_defined?`, … checked *before* the user-class shadow
  test, because reflection over the program's own class has no Crystal form
  either.
- **Container methods Crystal lacks** — `Array#slice!`/`#append`/`#prepend`,
  `Hash#default=`/`#replace`/`#fetch_values`/`#flatten`/`#value?`/`#key?`,
  `String#sum`, keyed on the container *family* so every element type is covered.
- **Methods Crystal's Object simply has not** — `respond_to?`, `eql?`,
  `equal?`, `then`, `yield_self`, `freeze`, `frozen?`, `send`, `public_send` —
  refused by name, since a concrete receiver is already caught by the allowlist
  but a poly/untyped one reaches dynamic dispatch and fails to compile. `Integer#[]`
  (a bit read) and `String#[]=` (immutable) are guarded directly, because `[]`
  and `[]=` are special-cased ahead of the table.

The safety property is simple: a method Crystal lacks can never appear in a PASS
program, so these refusals cannot regress one. Net **61 `BUILDFAIL`s became
refusals, with zero PASS or DIFF change** — emit-clean fell 734 → 673, again by
design.

Phase 15 fixed two real emitter bugs in string interpolation and refused the
missing Ruby exception classes:

- **Literal `#{` in a string.** A Ruby string holding a literal `#{` (from a
  single-quoted literal or an escaped interpolation) was emitted verbatim into a
  Crystal double-quoted string, where `#{` opens an interpolation — so the
  literal was `Unterminated string interpolation`. `cr_emit_escaped` now escapes
  the `#` of a literal `#{`.
- **Multi-statement interpolation.** `"#{a; b; c}"` was emitted as several
  statements inside `#{}`, which Crystal's grammar does not accept. The sequence
  is now wrapped in `begin ... end` (a Crystal expression whose value is the last
  statement), preserving Ruby's run-every-statement / value-is-the-last rule.
  Fixed `interpolation_multistmt` (BUILDFAIL → PASS) and moved
  `interp_single_buffer` to a DIFF (its remaining difference is Float notation).
- **Ruby exception classes with no Crystal name** — `StandardError`,
  `TypeError`, `NameError`, `ZeroDivisionError`, `LocalJumpError`,
  `SignalException`, `UncaughtThrowError` and ~15 more — are now refused in a
  *value* position (constructing one, `is_a?`, a class value). A `rescue` clause
  still maps `StandardError → Exception` and `ZeroDivisionError →
  DivisionByZeroError`; only the bare reference has no Crystal form.

Phase 16 fixed **symbol folds** — the most PASS-productive phase since the
DIFF work. Ruby's `reduce(:+)` / `inject(seed, :&)` names the fold by a Symbol.
The shared desugarer rewrites an identifier-named symbol (`:gcd`, `:merge_with`)
to a block, but deliberately leaves an **operator** symbol for the C backend's
typed fold emitters — which the Crystal emitter does not have, so it emitted
`reduce(:+)`, invalid in Crystal. The Crystal emitter now spells those as a
block (`reduce { |a, b| a + b }`), and maps the `inject` name to `reduce`
(Crystal has no `inject`). A symbol fold over a **Hash** is refused: Ruby folds
`[k, v]` pair Arrays, Crystal's `Hash#reduce` yields `{k, v}` Tuples whose `+`
grows the Tuple type. Net **6 BUILDFAIL → PASS and 1 REFUSED → PASS** (a program
that was refused only because it used `inject`), with zero regressions.

Phase 17 took the small **wrong-arity** remaps where Ruby's form differs from
Crystal's by an argument Crystal does not take:

- `Enumerable#count` with no argument and no block is the size; Crystal's
  `count` requires an item or a block. Emitted as `.size`.
- `Hash#fetch(key)` with no default raises `KeyError` on a miss — exactly
  Crystal's `h[key]`; Crystal's own `fetch` requires a default.
- `Array#values_at` with no index is `[]`; emitted as `.first(0)`, an empty
  Array of the right element type (Crystal's `values_at` needs an index).
- `File.delete` / `File.unlink` with no path delete nothing and answer `0`.
- `exit(true)` / `exit(false)` map to status `0` / `1`.

**6 `BUILDFAIL → PASS`**, zero regressions.

Phase 18 implemented the **`ndigits` rounding** forms:

- **`Integer#round/ceil/floor/truncate(n)`.** Crystal's take no argument. `n >= 0`
  is self; `n < 0` rounds to `10**(-n)` with *exact* integer arithmetic (a float
  form loses precision above 2⁵³, and round is half-away-from-zero) via emitted
  `sp_int_*` helpers. A literal `n` past `10**18` needs a Bignum, so it is
  refused (`int_round_large_precision`).
- **`Float#round/ceil/floor/truncate(n)`.** Crystal has `Float#round(n)` (which
  accepts negative `n`) but no digit-taking ceil/floor/truncate, so `sp_flt_*`
  scale-round-scale. CRuby returns an **Integer** for a literal `ndigits <= 0`
  and for the no-argument forms, while Crystal's `Float#round/ceil/floor` answer
  a `Float64` and it has no `truncate` — so `.to_i` is appended in exactly those
  cases.

**4 `BUILDFAIL → PASS`** (plus a bonus: the long-standing `issue_2926` DIFF on
`round` of a poly value now agrees), −5 BUILDFAIL, +1 refusal, zero regressions.

Phase 19 refused three constructs Crystal structurally cannot host:

- **A user-defined `!`.** Crystal's `!` is a pseudo-method the compiler refuses
  to let a program redefine, so a Ruby `def !` has no equivalent.
- **A blockless `loop`.** In Ruby it is an infinite Enumerator (yielding nil);
  Crystal's `loop` requires a block and has no equivalent enumerator.
- **`is_a?` / `kind_of?` / `instance_of?` with a runtime class value.** Crystal's
  take a *type*, so a variable holding a class cannot be passed (a constant is
  still emitted as-is).

Also fixed a latent emitter bug: Crystal rejects `_` as a *method-parameter*
name (only block params may be `_`), so a lone underscore is now renamed
consistently at every binding site. **7 `BUILDFAIL → REFUSED`**, zero regressions.

Phase 20 was the final honesty pass — a mix of refusals and one last remap:

- **Refused, no Crystal counterpart:** `Marshal`, the `MatchData` constant
  (Crystal spells it `Regex::MatchData`), `Fiber.yield` (Crystal's takes no
  value), `Float::MAX`/`MIN`/`EPSILON`, `Process::CLOCK_MONOTONIC`/`CLOCK_REALTIME`,
  the `File::RDONLY`-family open flags, and `Time.utc`/`Time.gm` with the 7th
  (microseconds) argument.
- **Translated:** Ruby's `Numeric#step(limit, step)` takes positional bounds;
  Crystal's takes named `to:`/`by:`, so the two are rewritten across. This
  turned `float_step_block` and `range_step_endless` into PASS (the latter's
  `10.step(1, -2)` / `1.step(5)` lines were the build failure); `float_step_to_a`
  becomes a DIFF because Crystal's `step` walks *toward* `to` regardless of sign
  while Ruby walks only in the sign's direction.

Net **+2 PASS, −1 DIFF, −13 BUILDFAIL, +12 REFUSED**, zero PASS regressions. Two
Fiber programs moved DIFF → REFUSED (they were emitting non-deterministic output
for an out-of-subset feature).

Regex literals (`/pattern/`, including `/i /m /x` flags and `#{}` interpolation)
translate to Crystal's native regex literal, which is the same syntax; the pattern
text drops in verbatim with only the `/` delimiter re-escaped (the unescaped source
resolves `\/` and `%r{}` slashes to a bare `/`). This unblocked 57 programs. Most of
the new BUILDFAILs it exposed are not regex bugs: the dominant one is a nilable
`MatchData` — `m = str.match(/re/); m[1]` fails because Crystal types the result as
`(Regex::MatchData | Nil)` and will not dispatch a method on it without a guard. That
is the separate nilability gap, now visible instead of hidden behind a regex refusal;
the rest are patterns Crystal's engine genuinely cannot compile (named backreferences
 `\k<n>`) or a `MatchData` constant that needs a `Regex::MatchData` remap.

A top-level `X = Struct.new(:a, :b)` is emitted as a Crystal reference-type
`class`: the analyzer already models it as a user class (`is_struct`, members as
ordered ivars with readers/writers), so the emitter adds one synthesized
`def initialize(@a : T, @b : T)` whose ivar-params assign the members positionally,
and suppresses the verbatim `X = Struct.new(…)` write. A `class` (not Crystal's
value-type `struct` keyword) is deliberate: Ruby `Struct` instances are reference
objects, so aliasing and in-place mutation (`arr[i].x = …`) must survive. On top of
the constructor and readers/writers the emitter generates the feature surface:
`to_a`/`values` (member values in order), `.members` (symbol list), `to_h`
(symbol-keyed, `=>` form), member-wise `==` (typed to the class so a foreign
operand still falls through to identity), and `[]` / `[]=` by symbol / string /
integer position (negative counts from the end). Methods written in a block-form
`Struct.new(…) do … end` are emitted too. This moves the pure-Struct programs from a
broken verbatim emit to PASS. `[]=` is emitted as **one overload set per distinct
member type** — grouped by the *mapped* Crystal spelling, so `Int32` and `Int64`
members share one — and each overload's `case` arms list only that type's members.
That keeps it cast-free: a heterogeneous struct needs no `union` and no `.as`, and a
store of the wrong type fails overload resolution rather than writing a value under a
mislabelled member. Each arm ends in the assignment, so the setter answers the stored
value, matching Ruby's `s[k] = v`. `to_h` prints with CRuby's symbol-key spelling
because the emitted `Hash#inspect` shim renders `{a: 1}` (Phase 7; it was a
documented DIFF before). One Crystal/Ruby printing difference remains a documented
DIFF: `puts <struct>` uses Crystal's default object formatting rather than a
custom `to_s`. A third difference is the *class* of the error for an
unknown member **name**: Ruby raises `NameError`, but Crystal 1.21 defines no such
class (its whole hierarchy is `Exception`/`ArgumentError`/`IndexError`/`KeyError`/…),
so `[]` and `[]=` answer `IndexError`. Both are errors; only the class differs, and it
is pinned in `scripts/crystal_difference_test.sh` as
`expect_diverge "struct_member_name_error"`. An out-of-range **index** is `IndexError`
on both sides, so that case agrees.

Still not translated (they build-fail on the missing method): `dig` (recursing into
a member needs every member type to answer `dig`, which a heterogeneous struct cannot
offer), `values_at`, and a
`Struct#new` called with fewer arguments than members (Ruby fills the rest with
nil — nilable ivars would break every member that is read in arithmetic, so that
trade was measured and rejected). `Data.define` is deliberately *not* translated: it is a value type whose `==`
compares members, and a plain class answers `==` by identity, so emitting it would
silently change results; it stays an honest refusal until member-wise equality lands.

Reproduce with `scripts/crystal_corpus_list.sh` (the deterministic file list) and
`scripts/crystal_corpus.sh` (the runner):
`scripts/crystal_corpus.sh "$(scripts/crystal_corpus_list.sh)" /tmp/run 12`.
The list is every top-level `test/*.rb` except `test/promote_*.rb` and
`test/crystal_struct.rb`; as of the 2026-10-15 re-baseline it is **7,162
programs**, and the committed baseline covers all of them.
Check the result against the committed baseline with
`scripts/crystal_corpus_gate.sh /tmp/run/results.txt`, which fails on any PASS
regression. The runner gives every build its own `CRYSTAL_CACHE_DIR` (a shared
cache across parallel builds corrupts itself and manufactures ~90 bogus "compiler
bug" reports) and compares outputs serially after the builds finish. The harness keys work files by repo-relative path, not
basename: the corpus has duplicate basenames in subdirectories
(`test/main.rb`, `test/require/main.rb`, `test/collect/seed/main.rb` all basename
to `main`), and a basename key silently overwrote one with another, so four
programs were never built or compared and every reported total was short by four.
It also reads the file list on a dedicated file descriptor and gives each program
`/dev/null` on stdin, so a program that reads stdin cannot consume the list and
truncate the run.

### The honesty gate: refuse, do not ship broken Crystal

Crystal's type system and stdlib differ from Ruby's enough that a direct
translation of a name can produce Crystal that either fails to compile with a
message about the wrong thing, or compiles and silently disagrees. The emitter
therefore refuses a construct it cannot translate, at the Ruby source line, and
says why. Two receiver-aware tables drive this, consulted after the program's own
methods and classes have had priority:

- `cr_missing_const` refuses a constant Crystal's stdlib does not define
  (`Data`, `Enumerator`, `Queue`, `Socket`, `TCPServer`, `RUBY_ENGINE`,
  `Float::NAN`, ...). `Float::INFINITY` is the one constant with an exact Crystal
  spelling (`(1.0 / 0.0)`), so it is remapped rather than refused. A program's own
  `class Data` still wins, because the check runs after the user-class lookup.
- `cr_missing_method` refuses a method that does not exist on *this* receiver,
  which a name-only allowlist cannot see: `String#<<` is undefined in Crystal
  while `Array#<<` is fine, `GC.start`/`GC.stat`/`Thread#value`/`File.stat`/
  `File.lstat`/`Range#lazy`/`Mutex#locked?`/`Hash#freeze` have no counterpart, and
  the receiver may be a class (`Time.at`), a constructor call
  (`Thread.new{}.value`), or a typed value.
- `cr_call_remap` rewrites the few calls whose Crystal form has a different shape
  rather than a different name: `Time.at(n)` → `Time.unix(n).to_local` (Ruby's is
  local time, Crystal's is UTC, so the zone is carried explicitly),
  `Time.now` → `Time.local`, `Dir.rmdir` → `Dir.delete`. `Time.at` is only
  rewritten for a single integer argument; a fractional or sub-second argument has
  no Crystal form and is refused.

A few names are emittable for some shapes and refused for others, because the
Crystal form would be wrong rather than merely missing:

- `String#chars` with a **block** is refused (Crystal yields `Char` where Ruby
  yields a one-character String); the blockless form is rewritten to
  `.chars.map(&.to_s)`.
- A `sub`/`gsub` replacement literal using `\&` or `\k<name>` is refused; Crystal's
  replacement language leaves `\&` literal and raises for a non-participating
  `\k<name>`.
- `Float#to_i` on a literal outside the Int64 range is refused (Ruby answers a
  Bignum; Crystal raises `OverflowError`).

The method allowlist was extended only with names verified by a build-and-run
comparison against Ruby, not merely by compiling. The first batch: `match`, `=~`,
`Exception#message`, `Class#name`, `Kernel#at_exit`, and the data methods
`fill`/`each_index`/`max`/`min`/`map!`/`slice_when`/`upto`/`itself`/`dig`/`tr`.
A second sweep added `compact`/`flatten`/`chunk_while`, the Hash methods
`each_key`/`each_value`/`transform_values`/`transform_keys`/`invert`/`clear`, and
`squeeze`/`succ`. Each was exercised on a realistic receiver and its output diffed
byte-for-byte against CRuby.

Names whose Crystal version is *not* Ruby's are deliberately left refused —
`Object#class` (`5.class` is `Integer` in Ruby, `Int32` in Crystal), `String#scan`
(Ruby yields Strings, Crystal yields `MatchData`), `String#chr`/`each_char`/`lines`
(Char vs String, line terminators), the methods Crystal simply lacks (`match?`,
`freeze`, `frozen?`, `inject`, `slice`, `slice!`, `lazy`, `send`, `equal?`,
`union`, `difference`, `take`, `except`, `default`, `delete_if`, `pow`, `ord`,
`casecmp`, `swapcase`, `chop`, `to_sym`, `intern`, `delete_suffix`,
`reverse_each`, `then`, `yield_self`), and the methods that return a Tuple where
Ruby returns an Array (`product`, `divmod`, `rpartition`, `partition`, `minmax`).
Three more were verified on their natural receiver but left out because the
allowlist is name-based, not receiver-aware: `chomp` (fails once allowed on a
nilable receiver such as `gets.chomp`), `modulo` (Crystal's `%` needs matching
Int/Float types), and `to_h` (fails on a Struct receiver). For each of those a
clear refusal is better than the build error it would cause.
`scripts/crystal_reject_test.sh` pins the refusal messages.
`scripts/crystal_difference_test.sh` goes further: for each named Ruby-vs-Crystal
difference it pins the honest disposition — AGREE (translated, output matches
CRuby), REFUSE (cleanly refused, naming the construct), or DIVERGE (emitted but
known to differ on an edge). It is a regression net for the subtle translations
(nil-on-miss `[]`, string quoting, block autosplat, `exist?`→`exists?`, trailing
`while`) and an honesty ledger for the gaps that cannot be closed (no runtime
metaprogramming, no `untyped`).

Two independent codegen bugs surfaced while building the refusal tables and were
fixed:

- **Crystal-keyword locals.** `out`, `in`, `as` and `with` are ordinary Ruby
  identifiers but reserved in Crystal, so `out = ""` emitted Crystal that failed
  with "expecting variable or instance variable after out". `cr_local` renames
  such a local consistently at every binding site (write, read, block parameter,
  multi-assign target, method parameter).
- **Flat multi-param blocks over a one-value iterator.** Ruby auto-splats
  `[[1,2],[3,4]].each { |a, b| }`; Crystal yields one value and rejects
  `do |a, b|` with "too many block parameters". The emitter now binds one
  synthetic param and destructures it in the body, gated on
  `ty_block_yield(...) == 1` so the genuinely pair-yielding iterators
   (`Hash#each`, `each_with_index`) are untouched. The in-body assignment is
   element-shape agnostic, so it also handles a Tuple from `zip`.
- **`attr_accessor` calls refused.** The analyzer resolves `attr_reader`/
  `attr_writer`/`attr_accessor` into the class's `readers[]`/`writers[]` (emitted
  as `def x` / `def x=`), but those names never create a `def` scope, so a call to
  the generated accessor (`c.x`, `c.x = v`) was refused as "not in the Crystal
  subset". `cr_user_method_ok` now also accepts a name found in the receiver
  class's `readers[]` (getter) or `writers[]` (setter, matched on the base name
  with the trailing `=` stripped). This unblocked 29 programs; the ones that still
  build-fail do so on unrelated pre-existing gaps (`Struct.new`, Crystal's strict
  ivar initialization, unary-operator defs), which the old accessor refusal had
  been masking.



### Nilability: consumption-site inference

Ruby's `h[k]` answers `nil` for a missing key and `a[i]` for an out-of-range
index; Crystal's `h[k]` and `a[i]` raise. The fix is not to make *every* read
nilable — that breaks `h[k] + 1`, which is the overwhelmingly common case — but to
make a read nilable **where its result is consumed as possibly-nil**, using
`h[k]?` / `a[i]?`. Spinel's `TyKind` carries no nilability, so the emitter
tracks this structurally:

- **Nil-tolerant positions** set a one-node flag around the read: a `.nil?`,
  `inspect`, `to_s` or `to_a` receiver; the left arm of `||`; the left operand of
  `== nil` / `!= nil`; a bare argument to `p`/`puts`/`print`/`pp`; and a read whose
  value is discarded as a statement.
- **The flag never propagates into a subtree.** In `p(h[k] + 1)` the argument to
  `p` is the `+`, so the operand of `+` must keep the raising form; in `t[k][j]`
  making the inner read nilable would change the outer receiver's type.
- **Range slices keep the raising form.** `a[1..3]` is a slice, not an element
  read, so it is never given a `?`.
- **`Array#at` maps to `[]?`**, because Ruby's `at` answers `nil` out of range
  where Crystal's `at` raises.
- **`min` / `max` map to `min?` / `max?`** in a nil-tolerant position, because
  Ruby answers `nil` on an empty collection where Crystal raises
  `Enumerable::EmptyError`. The same one-node hand-off the index read uses carries
  the flag into the call (the flag is otherwise cleared before any call, so it can
  never reach a receiver).
- **A named capture read always uses `[]?`.** `s[/re/, "name"]` answers `nil`
  whenever the group did not participate, so — unlike the index read — the nilable
  form is unconditionally correct and does not depend on the surrounding context.
- **A local bound from a maybe-missing read is declared `T?` only when every read
  of it tolerates nil.** A pre-pass tallies, per local, how many reads sit in a
  nil-tolerant position versus how many reads it has in all. `v = h[k]` followed
  by `v.nil?` and `v || d` is all-safe, so `v` is `T?`; `x = c.last` followed by
  `x + 1.0` is not, so `x` stays `T` and the arithmetic stays monomorphic. One
  plain read anywhere in the method vetoes the `T?`.
- **A method's or block's trailing expression is its return value, not a
  discarded read**, so it never picks up the discarded-value rule. Converting a
  trailing `h[k]` to `[]?` would widen the return type to a union that every
  caller then has to absorb.

This is deliberately partial: it cannot express the refinement that a guarded
program implies (`v = h[k]; return unless v.nil?; v + 1`). Those cases still fail
to build rather than producing wrong output, which is the same honest-failure
discipline the rest of the backend follows.

**Compile time.** Each `crystal build --release` takes ~10 s, dominated by
compiling the Crystal stdlib (not the generated program). This is the main
practical cost of the target versus the C backend's millisecond-scale `cc` link,
and it would dominate any real-world use.

### `rescue` / `ensure`: structure translates, the exception hierarchy does not

Crystal's `begin/rescue/else/ensure` is structurally the same as Ruby's, so the
control flow ports directly — including the implicit form, where a method with
its own `rescue`/`ensure` clauses is a `BeginNode` wrapping the body. Prism's
`RescueNode` chain (`subsequent`) maps onto consecutive Crystal `rescue`
clauses, `else_clause` and `ensure_clause` onto `else` and `ensure`.

The clause *syntax* is not Ruby's, and getting it wrong produces files that parse
but do not compile:

| Ruby | Crystal |
| --- | --- |
| `rescue A, B => e` | `rescue e : A \| B` |
| `rescue => e` | `rescue e` |
| `rescue` | `rescue` |

The variable comes *before* a colon, and a catch-all clause that binds a name
takes no colon at all (`rescue e :` does not parse). `raise Class, message` also
needed work: Crystal's `raise` takes a single value, so it becomes
`raise(ArgumentError.new("message"))`; a bare `raise` re-raises `$!`, which
Crystal spells `raise e`, so a clause that binds no name gets a synthesized one.

**The exception hierarchy is the real limit.** Crystal 1.21 defines only
`Exception`, `ArgumentError`, `IndexError`, `KeyError`, `RuntimeError`,
`DivisionByZeroError`, `OverflowError`, `TypeCastError`, `NotImplementedError`,
`NilAssertionError` and `InvalidByteSequenceError`. Ruby has around forty, and
the ones the corpus rescues most — `NoMethodError`, `TypeError`, `FrozenError` —
have no counterpart at all. The mapping covers the exact names plus
`ZeroDivisionError` → `DivisionByZeroError` and `StandardError` → `Exception`;
anything else is refused at its own Ruby line, naming the class.

Mapping a missing class onto a broad one instead would not be a compromise, it
would be a bug: `rescue TypeError` becoming `rescue Exception` catches everything,
so a clause that should fall through would take the handler branch. That is a
silent wrong answer, so it is refused — the same discipline the rest of the
backend follows for anything outside the subset.

**A class the program defines is a different matter and now carries a Crystal
base (P24).** The missing *stdlib* classes above are still refused, but a user
class (`class MyErr < StandardError`) is emitted with the closest Crystal base —
the exact Crystal name where one exists, else `Exception`
(`cr_exception_superclass`) — so it inherits Crystal's `Exception#initialize` and
can be raised with a message, and a namespaced class (`rescue App::Error`)
resolves the qualified name the emitter wrote. The `Exception` fallback is
unobservable in the subset (`is_a?`/`superclass`/`ancestors` are refused, and the
one broad rescue already maps to `Exception`); the residual differences are in
the message *text* (see [P24](#p24-user-exception-classes-carry-a-ruby-exception-base)).

One ordering is refused for the same reason. A catch-all clause followed by a
specific one is meaningful in Ruby, because a bare `rescue` matches only
`StandardError` and its subclasses, leaving a later `rescue Exception` reachable
for a `ScriptError` or a bare `Exception`. Crystal's bare `rescue` already
matches everything, which makes the later clause dead, and the compiler rejects
the order outright. Reordering would silently change which clause runs, so
`test/bare_rescue_standard_error_only.rb` is refused rather than mistranslated.

The remaining divergence is documented rather than fixed: a bare `rescue` widens
from `StandardError` to `Exception`. This is observable only when a non-
`StandardError` is raised, and it accounts for most of the `Exception` versus
`StandardError` diffs among the newly emitting programs.

`$!` is now translated (see [P23](#p23--the-last-error-slot)): a rescue clause
records the exception it caught in a runtime slot, so `$!.class`, `$!.message`
and `$!` itself work inside the clause, and the slot is restored when the clause
exits. The class *name* it renders is still Crystal's, not Ruby's, so a
`rescue` that catches a Ruby exception class the mapping covers reports it
correctly, while one that catches a builtin raise (a `TypeError` from an
operation that Crystal type-checks away) cannot be reproduced at all.

## Known gaps and limitations

These are where a full port would have to do real work. Most of them are now
**hard refusals** (the [rejection discipline](#rejection-discipline) names the
construct at its Ruby line instead of shipping wrong output); the exceptions are
the *semantic divergences* below, where a method exists in both languages and the
program compiles but can differ on edge inputs.

- **Semantic divergence of shared methods.** A method that exists in both stdlibs
  but answers differently on edge inputs. These compile and run, so the rejection
  discipline never sees them; closing each needs receiver-type-aware translation
  plus a per-method check. Several are now closed: `String#to_i` (both forms) via
  Crystal's `strict`/`underscore`/`prefix` flags, `ENV[k]` via `ENV[]?`, and
  `Math.lgamma` via the emitted `sp_lgamma_sign`. Still open: `Array#sum` on
  floats (Ruby uses Kahan-Babuška-Neumaier compensation), `Float#to_s` fixed vs
  scientific notation, and the like.
- **`puts <collection>`.** Ruby's `puts` splats an array/hash (one element per
  line); Crystal's prints the container via `to_s`. Not translated — the corpus
  uses `.join` instead. A general fix needs receiver-type-aware emission.
- **Integer width.** `TY_INT` maps to `Int64`; Ruby integers are arbitrary
  precision. Values beyond 2⁶³ overflow (Spinel's C backend auto-promotes to
  Bigint; the Crystal path does not). A **literal** past 64 bits is already
  refused at its source line, and the same is done for a float literal whose
  `to_i` is out of range, but an arithmetic result that overflows only at run time
  cannot be caught without range analysis — the analyzer's own widen-to-bigint
  detection only fires under `--int-overflow=promote`, which the Crystal target
  does not implement. The `promote_*` tests therefore stay out of the Crystal
  corpus by the same rule that keeps them out of the C backend's raise-mode runs.
  `test/range_unbounded_bounds.rb` (infinite/nil Range bounds, which CRuby sizes as
  Infinity) remains a documented DIFF for the same reason.
- **Poly containers.** When the inference leaves a container poly — notably a
  nested array literal whose *outer* array is not narrowed (`[[1,2],[3,4]]` →
  `poly_array`, so the inner block param is `poly`) — the element type is
  unresolvable and Crystal has no `[] of untyped`. The look-ahead handles
   concrete pushes; genuinely-poly elements still fail to build. This is the
   sharpest *inference* gap surfaced by the PoC.
  - **`Struct` feature surface.** The core definition (positional constructor,
    readers, writers) plus `to_a`/`values`, `.members`, `to_h`, member-wise `==`,
    and `[]`/`[]=` by symbol/string/index all translate; `[]=` emits one cast-free
    overload set per distinct member type, so a heterogeneous struct writes without
    a union. Still not translated: `dig`, `values_at`, and a `Struct#new`
    called with fewer arguments than members (Ruby nil-fills the rest — nilable
    ivars would break members read in arithmetic, a measured net loss). An unknown
    member *name* answers `IndexError` where Ruby answers `NameError`, since Crystal
    1.21 has no `NameError`; that difference is pinned in the difference-test ledger.
    Programs using the missing methods build-fail on them. `Data.define` is refused
    outright (value-type `==`), not partially translated.
 - **Non-local block control flow.** `break`/`return` out of a *yielding* method's
  block (and `catch`/`throw`, `retry`) are not handled. Crystal `Proc`s cannot
  break out of the enclosing method, so these would need emulation (exceptions /
  CPS). This is the sharpest *semantic* gap for a full port and was deliberately
  left out of the corpus.
 - **String index reads answer `Char` natively in Crystal — translated.**
  `s[0]` is `"a"` in Ruby and `'a'` natively in Crystal; rung #3 routes the
  emitter's String arm of `[]` through `sp_str_at` (the `s[i, 1]` shape, same
  out-of-bounds `nil`), so pinned and widened index reads agree; the ledger pin
  (`string_index_read`) was promoted to agree. Encoding itself remains
  unobservable (`.encoding` and `.valid_encoding?` are refused) and `bytes`
  agrees either way.
- **Out of subset entirely:** class inheritance (`< Parent`) and `super`, FFI,
  Thread/Fiber (the concurrency model is not replicated — `Thread#value`,
  `Fiber#transfer`, `Thread#join(timeout)` and the like are refused, Phase 13),
  `for` loops, `retry` inside a rescue clause, pattern matching (`case`/`in` —
  plain `case`/`when` does translate), most of the Ruby exception classes (see
  the `rescue` section above), and dynamic metaprogramming (which Spinel itself
  does not support). Regexp literals, rendering and the common matching methods
  *do* translate (Phases 2 and 8); only the pattern dialect differences (`\h`,
  which is rewritten, and named backreferences, which are refused) remain.

## Effort to go beyond the PoC

The emitter is 6,352 LOC against an 88k-LOC C emitter, but the C emitter encodes
decades of edge cases. A production Crystal backend would need: receiver-type-
aware method translation (not a flat table), poly-container representation,
non-local control-flow emulation, integer-width promotion, and the exact-output
surface (`inspect`, `sprintf`, Regexp dialect, Marshal) that the C runtime
reproduces byte-for-byte. The PoC shows the *architecture* is sound — the
analysis contract is backend-agnostic — but the long tail of Ruby semantics is
where the cost lives, and it is largely independent of the choice of target
language (an LLVM-IR backend would face the same semantic gaps without a second
type system in between).
