# respond_to?(:literal) on a CLASS-VALUE receiver (iteration 43)

## The item

The sibling class-object reflection bucket the iteration-42 census arm left
refused: `String.respond_to?(:private)`, `Struct.respond_to?(:new)`,
`S.respond_to?(:members)`, `GC.respond_to?(:count)`. Sized at 41 corpus
programs that query a capitalized constant's respond_to?, all REFUSED today
(scan: `[A-Z]\w*\.respond_to\?` over `test/*.rb`), six of them named
sole-obstacle last turn.

## Probes (before any source change)

- **All six named programs refuse on the respond_to? line itself**:
  `cr_missing_method`'s refl[] list rejects `respond_to?` for any receiver
  whose constant it can name (`mod`), BEFORE the program-class shadow test.
  The reported obstacle is the first line that queries the class object.
- **The receiver's kind**: a bare class constant is `TY_UNKNOWN` (the comment
  at the `mod` resolution says so; the census arm maps nothing for it), so
  the call is never claimed by the iteration-42 arms and falls to the
  refusal. The CALL itself is `TY_BOOL` (analyze.c:6993), so the fold's
  type gate passes.
- **`GC.count`/`GC.total_time`** emit as bare `GC.count()` today
  (unsupported=0) and fail to build: `undefined method 'count' for
  GC:Module`. Crystal's `GC.stats` is `GC::Stats(heap_size, free_bytes,
  unmapped_bytes, bytes_since_gc, total_bytes)` — NO collections counter
  and no time, so Ruby's values cannot be answered. `GC.start` already
  translates to `GC.collect`. So gc_count/gc_total_time need NAMED
  refusals for the two VALUE reads (they stay REFUSED; the respond_to? fold
  alone would turn them into BUILDFAILs).
- **BAC rows are the builtin cmethod census** (`BAC("Integer","sqrt")`,
  `BAC("Hash","[]")`, `BAC("GC","count")`, `BAC("Math","sqrt")`; BAK is
  keyword-positional instance rows, not class rows — tools generator line
  409). But BAC is NOT complete: `CRuby.singleton_methods(false)` vs BAC
  gives missing names per class (Hash `ruby2_keywords_hash`, Fiber
  `blocking?`, Thread `kill`, Kernel ~50 module functions, Math `expm1`/
  `log1p`, IO `popen`, Dir `chdir`, File `birthtime`..., Regexp `compile`,
  Random `seed`, Process ~24). So a core-class MISS is not provably false in
  general.
- **Completeness whitelist, measured against the corpus's CRuby
  (`singleton_methods(false)`)**: String(new,try_convert), Integer
  (sqrt,try_convert), Float(-), Array([],new,try_convert), Range(-),
  Symbol(all_symbols), Mutex(-), Comparable(-), Enumerable(-),
  Struct(new), Data(define), Time(at,gm,local,mktime,now,utc), NilClass(-),
  TrueClass(-), FalseClass(-), MatchData(-), Rational(-), Queue(-),
  Proc(new), Object(-) — each fully covered by BAC + the three specials
  (Struct.new/Struct.members=false/Data.define/Symbol.all_symbols) +
  Class's universal surface + Object's. A miss on one of these answers
  CRuby's exact false; every other core receiver (Hash, Fiber, Thread,
  Kernel, Math, IO, Process, GC, Regexp, Random, Dir, File, Exception,
  Enumerator, Complex, Warning-no-row, Monitor-stdlib) keeps the named
  refusal.
- **Class/Module private surface split** (answering core_class_respond_to_private's
  12 lines): `private` is Class/Module-private (include_all only);
  `inherited` is CLASS-only private; `module_function`/`refine`/
  `append_features`/`extend_object` are MODULE-only. So the two lists must
  be consulted separately (`class_object_private_method(qm, is_module)`
  and its `!is_module` twin), and `class_only_method` names (`new`,
  `superclass`, ...) are exact as `!is_module`. All 12 expected answers
  (false/true/true/true/false/false/true/true/false/true/true/true)
  reproduce; the CRuby probe in the transcript agrees on 21 spot checks
  (Comparable:attr_reader=true, :new=false, :inherited(true)=false;
  Kernel:new=false; String:try_convert=true; Struct:new=true,
  :members=false; Data:define=true; Symbol:all_symbols=true; Mutex:new=true;
  Enumerable:new=false; Warning:warn=true; Process:exec=true;
  GC:count=true; Math:sqrt=true, :pi=false; Integer:sqrt=true; Hash:[]=true;
  Float:nonexistent_thing=false; Range:all_symbols=false; Fiber:new=true).
- **The C backend's fold** (`respond_to_static_answer`'s ConstantReadNode
  arm, codegen_call.c:31579) answers the same queries through
  `class_responds_to` + `class_object_universal_method`/
  `class_object_private_method`/`class_only_method` + synthesized probes
  (`rt_probe_answer`) for the builtin cmethods the tables miss. The three
  surface helpers are `static` in codegen_call.c — NOT exported (the handoff
  asked to check). Exporting them (drop `static`, declare in
  codegen_internal.h) is the minimal C-side touch; `make test` validates it.

## Not claimable (measured, stays refused)

- `class_named_like_monitor` — `Monitor.new.respond_to?(:hi)`: the receiver
  is a CallNode over a stdlib constant Crystal has no form for; the refl[]
  refusal (which resolves one `new` hop) keeps firing.
- `object_new_singleton_reopened_object` — both halves are non-constant
  receivers (`pattern.respond_to?`, `Object.new.respond_to?`); the fold's
  gate (peeled ConstantReadNode/ConstantPathNode) leaves the refl[]
  refusal in place.
- `respond_to_self_undef_method` — the name is computed (`self.respond_to?(n)`),
  not a literal.
- gc_count / gc_total_time — refused at the VALUE reads (new named
  refusals), before their respond_to? lines are reached.

## Design

One static fold arm in `cr_emit_call`, before the iteration-42 census arm,
gated on: literal Symbol/String name, optional literal-Bool include_all,
`comp_ntype(call) == TY_BOOL`, `!cr_program_respond_override(g)` (a
program-defined respond_to?/respond_to_missing? stands down, as iteration 42
does), and the receiver a peeled ConstantReadNode/ConstantPathNode. The
answer function `cr_respond_class_static` resolves the constant to a
program class (`comp_class_index`), a builtin row (`builtin_class_id != 0`)
or a builtin module (`is_builtin_module_name`), and answers from:
specials, the program cmethod chain (+visibility, sg reader/writer,
Struct/Data `members`), the BAC census (by name, so a reopen answers the
builtin's own), `class_only_method` as `!is_module`, the universal list,
Object's public surface, a program method on Object, and to include_all the
kind's private list (the other kind's is exact false), Object's private
surface and every top-level def. Miss: program class → exact false; a
complete-whitelist core receiver → exact false; otherwise -1 (the call keeps
its named refusal).

## Results

- **6 REFUSED -> PASS** over the 41-program bucket subset
  (`crystal_corpus.sh`, 4 jobs, against the committed baseline):
  `test_core_class_respond_to_private`,
  `test_respond_to_struct_data` (the two named sole-obstacle targets),
  plus `test_respond_to_class_builtins`,
  `test_respond_to_core_class_and_module`,
  `test_respond_to_core_class_surface`,
  `test_respond_to_def_self_method` (the program-class/module folds carried
  four more than the named pair). 0 PASS lost, 0 new DIFF, 0
  BUILDFAIL exposures -- the other 35 stay REFUSED at their next seams
  (`class_named_like_monitor`, `object_new_singleton_reopened_object` among
  them, plus the Math/Kernel/Process/Hash receivers whose misses keep the
  named refusal).
- **`GC.count`/`GC.total_time`** are now NAMED refusals ("Crystal's GC
  exposes no collections counter / no time spent collecting"), so
  `test_gc_count` and `test_gc_total_time` stay REFUSED instead of turning
  into BUILDFAILs when their respond_to? lines are claimed.
- Manifest delta: exactly the 6 newly-emitted programs. Difference ledger
  green with a new `respond_to_literal_class_object` expect_agree case
  (agree=124 refuse=16 diverge=0). Full agent gate green.
- The two targets were byte-compared against CRuby before the subset run:
  both identical.
- `make test` after the codegen_call.c export: only `rbs-seed-test`'s
  `untyped_recv_string_surface` fails, and it fails IDENTICALLY at HEAD
  with the change stashed (a pre-existing failure, recorded in the commit).

