# Loop state

claim: pass=2430 diff=34 exitdiff=2 buildfail=106 refused=6587 measured=20261201-132011

## NEXT

**Status (iteration 43, phase n186): `self.new(<keywords>)` in a Data class method, and a nil-only Struct member** — **+4 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. The item's `test/cls_fact_data_bare_new_members` carried TWO independent seams, and its handoff reduction (receiverless twin + no `Pair`) reproduced only the first. (a) `def self.explicit = self.new(name: "self", size: Size.new(w: 5, h: 6))` is a `SelfNode` receiver and the Data keyword-constructor arm (`cr_own_data_class`) required `recv < 0`, so the explicit spelling fell through to the generic path where the keyword hash refused; Ruby's `self` in a class method IS the class, so the arm now accepts `NK_SelfNode` and keeps the BARE `new(...)` emission (inside the emitted `def self.explicit()` a bare `new` resolves to the metaclass ctor), with the member list still required to be a literal symbol-keyed list naming every member exactly once. (b) A Struct member whose only value is `nil` (`Pair = Struct.new(:left, :right)` with `new(Size.new(...), nil)`) is typed POLY, and the ivar DECLARATION answered `SpValue` only when the program-wide `cr_ivar_reads_safe` guard held — that guard refuses when ANY poly local read is the receiver of a concrete call (`[Pair.build.left].each { |o| p o.w }`), even though `@right` has no reads at all; a Struct/Data member is declared from its own construction sites and its synthesized ctor already boxes (`@right = sp_box(right)`), and the read/write paths key on "poly" alone (they never consult the guard), so the declaration now takes the boxed slot for `ci->is_struct`. Manifest delta is exactly **7 programs, all NEW-EMIT, no CHANGED row** (2,599 → 2,606 emitted / 6,560 → 6,553 refused): four REFUSED→**PASS** byte-identical to CRuby 4.0.9 (`test/cls_fact_data_bare_new_members`, `test/const_path_struct_class_value`, `test/boxed_setter_scalar_kinds`, `test/poly_recv_bytes_boxed_local`) plus three REFUSED→BUILDFAIL exposures at unrelated seams (`test/boxed_hash_local_walk_params` = `transform_keys` on a boxed hash; `test/class_value_new_block_param_literal` = `[]` on a class value; `test/struct_attr_accessor_dynamic_new` = a Struct `new` given 1 argument where the class takes 2), 0 regressions over the whole 294-program `*data*`/`*struct*` family. Gate green, ledger `agree=176 refuse=18 diverge=0` (new case `data_self_new_keyword_ctor_and_nil_member`). **HEAD expects PASS 2,457 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 113 / REFUSED 6,553** (the claim stays measured at `20261201-132011`, now 8 emitter commits of drift). Note `experiments/2026-12-01-self-new-data-member.md`.

**NEXT ITEM: a statically resolvable `**` splat into a Data/Struct constructor — `test/data_new_kwsplat`** (the keyword-splat member of the n184 keyword-hash bucket). MEASURED this turn: the program has exactly TWO refusing sites, `Point.new(**h)` (line 3, `h = { x: 1, y: 2 }` on line 2) and `Point.new(**{ x: 3, y: 4 })` (line 4), both reported as `a keyword-argument hash in a positional position`; Crystal cannot splat a `Hash` with `**` at all (its `**` needs a NamedTuple), so the rung is to RESOLVE the splat source statically and emit the same keyword form the n184/n186 arms emit (`Point.new(x: 1_i64, y: 2_i64)`): the source is a symbol-keyed hash LITERAL (`cr_local_single_write_value`-style resolution for a single-write local, as the `cr_scan_*` family already does) whose keys are literal Symbols naming every Data member exactly once — a runtime hash, a computed key, a merged/partial source, or a missing/unknown key keeps the named refusal (the statically decidable ArgumentError shapes are `cr_emit_data_ctor_raise`'s, already written). Measure the manifest delta first (my grep found 29 test files with `new(**`; do NOT fold in the bigger sub-family: `test/kw_splat_struct_data_arg_order` and `test/kw_splat_struct_data_key_check` refuse on 9 resp. 6 keyword-hash sites PLUS the `keyword_init` spelling refusal and the short-ctor refusal — source-order merging and Ruby's key checks, a separate rung — and `test/kw_splat_merged_in_source_order` additionally needs block parameters). Its sibling `test/hash_spread_other_variant` refuses on a `lambda/proc` site (parked). Do NOT re-pick `round(half:)` (the decimal tie-break family), `warn(category:)` (the `Warning[]` flag table), the three exposures listed above, or the parked value models.

***(done at n186)* NEXT ITEM: `self.new(<keywords>)` inside a Data class's own class method — `test/cls_fact_data_bare_new_members`**

**Status (iteration 42, phase n185): `String.new(content?, capacity:, encoding:)` — the two keyword hints Ruby accepts and ignores** — **+1 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. `test/string_new_capacity.rb` refused only on its keyword hash (`a keyword-argument hash in a positional position` at lines 5, 9, 19 and 27), because the emitter's two `String.new` arms (argc 0 and argc 1 with a definite String) left a trailing keyword hash to the generic path. Ruby takes an optional content positional plus `capacity:` (a sizing hint, never observable) and `encoding:` (the buffer's encoding) and answers a MUTABLE String; the backend's String is UTF-8 and `SpStr.new(str)` copies, so both keywords are the identity under `cr_str_new_kw_hints`: every element an `AssocNode` with a literal Symbol key named `capacity` or `encoding`, at most once each, `capacity:` side-effect-free and STATICALLY NUMERIC (the probed Ruby protocol: `to_int` accepts an Integer or a truncating Float, while a String/Symbol/Bool/nil raises TypeError), `encoding:` a literal naming UTF-8 (`cr_enc_utf8_literal`, the n181 rule — probed that Ruby's `encoding:` goes through `to_str`, so a SYMBOL raises). The emission is the keyword-less spelling (`SpStr.new(<content>)` / `SpStr.new("")`), and `cr_scan_is_spstr_d`'s `String.new` arm answers the same two shapes so `s = String.new("ab", capacity: 8)` is a mutable handle at the following `<<` (measured: `sp_mut_shovel(s, "c")`, prints "abc"). The same arm closes the latent divergence it sits beside: Ruby has no Integer form of `String.new`, and Crystal's `String.new(capacity : Int)` printed "" where Ruby raises `TypeError: no implicit conversion of Integer into String`, so a definite Integer positional content now emits that raise (a side-effecting value keeps the old spelling). Manifest delta is exactly **1 program** (2,598 → 2,599 emitted / 6,561 → 6,560 refused of 9,159): `test/string_new_capacity` REFUSED→**PASS** byte-identical to CRuby 4.0.9 (all six lines), 0 regressions over the 97-program `String.new` subset, 0 new DIFF. Kept refused by name: any other keyword, a computed keyword value, a duplicate key, an `encoding:` that is not a literal UTF-8 String, and a content that is neither a String nor a mutable String. Gate green, ledger `agree=175 refuse=18 diverge=0` (new case `string_new_capacity_and_encoding_hints`). **HEAD expects PASS 2,453 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 6,560** (the claim stays measured at `20261201-132011`, now 7 emitter commits of drift). Note `experiments/2026-12-01-string-new-keyword-hints.md`.

**NEXT ITEM: `self.new(<keywords>)` inside a Data class's own class method — `test/cls_fact_data_bare_new_members`** (the n184 keyword-hash bucket's next coherent member). MEASURED this turn with a 10-line reduction (`/tmp` probe, not corpus): the program's two keyword-hash sites are BOTH on line 5, `def self.explicit = self.new(name: "self", size: Size.new(w: 5, h: 6))`; the outer `self.new(...)` is a **`SelfNode` receiver**, and the only Data keyword-constructor arm (`cr_own_data_class`, ~src/codegen_crystal.c:42717) requires `recv < 0` (a receiverless `new`), while the constant-receiver arm requires a `ConstantReadNode`. Ruby's `self.new` in a Data class method IS the constructor, so the rung is to accept a `SelfNode` receiver there (and in `cr_own_data_class`'s caller-side gate) and emit Crystal's keyword form exactly as the receiverless arm does; the ARGUMENT list must still name every member exactly once (else the parked `cr_emit_data_ctor_raise` shapes). Measured: the receiverless twin (`def self.default = new(...)`) already translates and `p Box.default.size.w` is byte-identical, so only the `self.` spelling is missing. Measure the manifest delta (should be that one program) and re-run the `*data*`/`*struct*` family subset. Its sibling `test/data_new_kwsplat` (`Point.new(**h)`, a `**` element in the constructor's keyword list) is a DIFFERENT rung (the keyword-splat model: the member list has no static key) and `test/hash_spread_other_variant` refuses on a `lambda/proc` site (parked). Do NOT re-pick `round(half:)` (the decimal tie-break family), `warn(category:)` (the `Warning[]` flag table) or the parked value models.

***(done at n185)* NEXT ITEM: `String.new(<content>, capacity: / encoding:)` — the two keyword HINTS Ruby accepts and ignores**

**Status (iteration 41, phase n184): a bare keyword hash in a POSITIONAL position, decided from the callee** — **+8 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. Ruby passes a trailing bare keyword hash as one more POSITIONAL argument when the callee declares no keywords (`f(a: 1)` is `f({a: 1})`), and the emitter refused every shape but a Hash receiver's `merge`/`update`/`merge!`. `cr_kw_callee_positional_hash` now claims the hash as a Hash literal only when some program scope of the call's name exists, EVERY such scope declares no keyword parameter / no `**kwrest` / no `...` forward (`cr_scope_takes_keywords`), and the receiver is not a definite builtin kind — so `round(half:)` and `warn(category:)` keep their refusals. Measured fallout, all byte-identical to CRuby 4.0.9: a RECEIVERLESS `new(<keywords>)` inside a Data class's own class method (Ruby's `self.new`) is emitted as the Data constructor's keyword form (`def initialize(*, @ram : Int64)`) when a literal symbol-keyed list names every member exactly once; the analyzer's `h.replace(h.transform_values { })` lowering of `transform_values!` goes through `sp_hash_replace` on a POLY receiver (Crystal monomorphizes it per call site, where the transform's answer type is the receiver's); and `cr_member_arg_may_nil` counts a receiverless ctor site in the class's own class method. Manifest delta is exactly **10 programs** (2,588 → 2,598 emitted / 6,571 → 6,561 refused of 9,159), every one REFUSED at the baseline: **8 PASS** (`test_poly_hash_merge_beside_user_method`, `test_each_pair_boxed_receiver_key`, `test/data_reopen_beside_colliding_const`, `test/data_bare_new_in_factory`, `test_poly_merge_arm`, `test_struct_block_singleton_class`, `test_struct_member_from_poly_send`, `test_kwarg_value_hoist_ordered`) plus 2 honest REFUSED→BUILDFAIL exposures at their own next seam (`test_cmethod_self_call_nullable_boxed` = the parked boxed-nil member read; `test_param_nil_default_narrowed` = the parked nilable member whose `.class` read keeps the concrete slot). Gate green, ledger `agree=174 refuse=18 diverge=0` (new case `keyword_hash_as_positional_argument`). **HEAD expects PASS 2,452 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 6,561** (the claim stays measured at `20261201-132011`, now 6 emitter commits of drift). Note `experiments/2026-12-01-keyword-hash-positional-callee.md`.


**Status (iteration 40, phase n183): `File::SEPARATOR` is a String, and `Process.spawn` with `out:`/`err:` redirects** — **+1 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. `test/file_null_constant` carried two independent seams. (a) Crystal's `File::SEPARATOR` is a `Char` and it has no `File::PATH_SEPARATOR` at all, so `[File::NULL, File::SEPARATOR]` printed `["/dev/null", '/']` where Ruby prints `"/"`; `cr_const_remap` now answers Ruby's String payloads (`"/"` and `":"`), gated on no program class named `File` (the open-flag arm's rule). (b) Crystal has no `Process.spawn`; its asynchronous spawner is `Process.new`, whose stream arguments are an `IO` or a `Process::Redirect` and whose DEFAULT is `Redirect::Close` where Ruby INHERITS. The new `cr_call_remap` arm claims `Process.spawn(cmd, *args, out: <path|io>, err: <path|io>)` and emits `(begin __spspoN = File.open(<path>, "w"); __spsppN = Process.new(<cmd>, [<args>] of String, input: Process::Redirect::Inherit, output: <io|__spspoN|Inherit>, error: ...); <close the parent's copies>; __spsppN.pid end)` — Ruby's asynchronous pid, the parent's own copies closed once the child holds them, `Redirect::Inherit` for every unnamed stream. Kept refused by name: a third option (`in:`, `chdir:`), a `**` splat / computed / duplicate key, a stream value that is neither a String nor an IO, and a command that is not a plain String literal (Ruby runs a single-string command through `/bin/sh` when it carries whitespace or a metacharacter; `Process.new` cannot). Manifest delta is exactly **1 program** (2,588 emitted / 6,571 refused of 9,159): `test/file_null_constant` REFUSED→**PASS** byte-identically to CRuby 4.0.9 (hand-patched before any source changed), and the 24-program `Process.spawn` family re-ran with that single transition. Gate green, ledger `agree=173 refuse=18 diverge=0` (new case `file_separator_and_spawn_redirect`). **HEAD expects PASS 2,444 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 108 / REFUSED 6,571** (the claim stays measured at `20261201-132011`, now 5 emitter commits of drift). Note `experiments/2026-12-01-file-separator-and-spawn-redirect.md`.




**Status (iteration 39, phase n182): a `Data.define` constructor's statically invalid shapes are Ruby's `ArgumentError`** — **+1 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. `test/data_new_validation` refused on ONE site (`P.new(x: 1, y: 2, z: 3)`, "a keyword-argument hash in a positional position"), but all four of its calls are statically invalid in CRuby and the program rescues `ArgumentError` at each. Ruby's Data constructor is `(*args, **kwargs)`; the probed 4.0.9 answers (every one reproduced exactly) are `missing keyword: :y` for a short positional list (`missing keywords: :x, :y` when more are absent), the MISSING check BEFORE the unknown-keyword one (`P.new(x: 1, z: 2)` is `missing keywords: :y`), `unknown keyword: :z` / `unknown keywords: :q, :r`, `wrong number of arguments (given 2, expected 0)` for positional arguments beside a keyword list, and `(given 3, expected 0..2)` for too many positionals (`given 1, expected 0` for an empty `Data.define()`). Crystal's synthesized constructor rejects each at COMPILE time, so the new `cr_emit_data_ctor_raise` decides the shape at emission and emits the raise Ruby runs; it answers 0 (the ordinary arm) for the well-formed shapes, a splat, a non-Symbol/computed/duplicate key, an impure argument (Ruby evaluates the arguments before raising) and a class chain with a program `self.new`. `Struct` is deliberately untouched (its ctor is a different rule set: `S.new(1, y: 2)` makes `y` the positional value `{y: 2}`, `S.new(x: 1)` leaves the rest nil, `S.new(1,2,3)` is `struct size differs`). Manifest delta is exactly **1 program** (2,587 emitted / 6,572 refused of 9,159): `test/data_new_validation` REFUSED→**PASS** byte-identically to CRuby 4.0.9; the 74-program `*data*`/`*struct*` subset re-ran with that single transition. Gate green, ledger `agree=172 refuse=18 diverge=0` (new case `data_ctor_static_argument_error`). **HEAD expects PASS 2,443 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 108 / REFUSED 6,572** (the adopted run is `20261201-132011` at 2,430 PASS). Note `experiments/2026-12-01-data-ctor-static-argumenterror.md`. Residual (no corpus program): an EMPTY `Data.define()` emits only its `initialize`, so `inspect` is Crystal's `#<Q:0x...>` where Ruby prints `#<data Q>`.

**NEXT ITEM: `test/file_null_constant.rb` — `File::SEPARATOR` is a String, and `Process.spawn(..., out:, err:)` redirects.** MEASURED this turn by stripping the spawn lines and emitting the rest: the program then BUILDS and is byte-identical to CRuby 4.0.9 except `[File::NULL, File::SEPARATOR]` printing `"/dev/null", '/'` (Crystal's `File::SEPARATOR` is a Char; Ruby's is the String "/"). So the item is two pieces: (a) a constant arm spelling `File::SEPARATOR` (and check `File::PATH_SEPARATOR` = ":" in the same sweep) as the String Ruby answers; (b) `Process.spawn("cmd", arg, out: File::NULL, err: File::NULL)` — Crystal has no `Process.spawn` (it is `Process.new`/`Process.run`); Ruby answers a PID and runs ASYNCHRONOUSLY, so the likely spelling is `Process.new(cmd, [args], output: <path-or-io>, error: <path-or-io>).pid` (probe Crystal 1.21 for the keyword names and that `File::NULL` the String works as a path), gated on the `out:`/`err:` keywords being a literal File::NULL or a String path and a `Process.spawn` the program defines nowhere. The LAST line is `puts "redirected"` after `sleep 0.3`, so the child never reaches stdout. Do NOT re-pick the rest of the n181 keyword bucket without measuring its WHOLE program first — this turn stripped the keyword site of three of them and each has an unrelated second seam: `test/matchdata_methods` then fails `MatchData#regexp` (Crystal's `Regex::MatchData` has no `regexp`), `test/time_new_zone_argument` then fails `Time.new(..., "UTC")` (Crystal takes a `Time::Location`, so every zone spelling `"UTC"`/`"Z"`/`"+0900"`/`"+09:00:30"`/`in:` needs its own helper — a multi-rung program), and the `**{k: v}` yield family is the parked keyword-splat model. Also do NOT re-pick `round(half:)`, `warn(category:)`, the `super` residuals or the parked value models.

*(previous)* **Status (iteration 38, phase n181): the `chomp:`/`encoding:` keyword family on IO/File line reads** — **+4 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. All six programs of the bucket refused ONLY on `a keyword-argument hash in a positional position`, but the bucket is not one seam: `test/io_lines_chomp_paragraph.rb` alone exercises Ruby's whole `IO#gets` surface. The claimed shapes: `File.readlines(path, chomp: <v>)` → `File.read(path).lines(chomp: <truthiness>)`, an `encoding:` keyword accepted only for a side-effect-free literal naming UTF-8, a `File.readlines(path, sep[, chomp:])` separator carried by the existing `sp_rb_lines` helper (paragraph mode, nil "do not split", multi-byte separators); `gets`/`ARGF.gets`/`$stdin.gets`/bare `gets` with `chomp:` → Crystal's same keyword (the DEFAULT is opposite: Crystal chomps unless told), with Ruby's TRUTHINESS through `sp_truthy` because `chomp: 0`/`""` chomp and `nil`/`false` do not (probed); an EMPTY separator gets the new gated `sp_rb_io_gets_para(io, limit, chomp)` — the probed paragraph model (skip leading `"\n"`, end at two CONSECUTIVE `"\n"`, `"\r\n"` is content, `chomp: true` strips every trailing `"\n"`/`"\r\n"`, a limit caps the bytes), because Crystal's `gets("")` reads the whole stream; `each_line(chomp: <v>)` in statement position → Crystal's `each_line(chomp:)`. A nil separator and a String separator beside a limit now REFUSE by name instead of emitting a call Crystal has no overload for. Manifest delta is exactly **4 programs** (2,586 emitted / 6,573 refused of 9,159): `test/argf_gets_chomp`, `test/file_readlines`, `test/file_readlines_long_line`, `test_io_stdin_lines_chomp_paragraph` all REFUSED→**PASS** byte-identically to CRuby 4.0.9 under the corpus's `/dev/null` stdin (the ARGF test still evaluates its `chomp:` argument, printing `flag` before its nil). Gate green, ledger `agree=171 refuse=18 diverge=0` (new case `io_gets_chomp_and_paragraph`). **HEAD expects PASS 2,442 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 108 / REFUSED 6,573** (the adopted run is `20261201-132011` at 2,430 PASS; n179/n180 added three + five PASS with one BUILDFAIL exposure each, both before this phase). Note `experiments/2026-12-01-io-read-chomp-keywords.md`. The bucket's remaining two: `test/boxed_file_gets_args` needs the parked emitted-union dispatch (its handle is a MIXED-literal element read `[File.open(p), 0][0]`, i.e. `File | Int64`) plus an `IO::EOFError` → `EOFError` arm in `sp_demangle_class_name`; `test/io_lines_chomp_paragraph` needs the full Ruby line-reader (separator+limit spans, a limit inside a character, invalid UTF-8 leads, `foreach`, `lineno`).

*(done at n182)* **NEXT ITEM: `Data`/`Struct#new` with keyword arguments — the statically-decidable shapes are Ruby's `ArgumentError`.** Measured at the n181 HEAD (a fresh `SPINEL_CRYSTAL_WHYS` pass over all 9,159 programs): `test/data_new_validation.rb` refuses ONLY on `P.new(x: 1, y: 2, z: 3)` (one site), and all four of its calls are statically invalid in Ruby — `P.new(1)`, `P.new`, the unknown keyword `z:`, and a positional beside a keyword — each rescued as `ArgumentError` by the program itself, so the translation is a static raise for those shapes and the synthesized positional constructor for the well-formed keyword form (`P.new(x: 1, y: 2)` → `P.new(1, 2)`). The same fresh pass gives the bucket's 15 single-site programs and their measured second-rung shapes, each a different item: `Time.new(2020,1,1,0,0,0,"UTC")`/`"Z"`/`"+09:00"`/`in:` (`test_time_new_zone_argument`), `MatchData#named_captures(symbolize_names:)` (`test_matchdata_methods`), `Process.spawn(..., out: File::NULL, err: File::NULL)` (`test_file_null_constant`), a `**{k: v}` splat into a yield (`test_string_kwsplat_last_yieldblock`, `test_string_kwsplat_literal_yield`), the boxed `each_pair` key type (`test_each_pair_boxed_receiver_key`), a Data/Struct constant reopened beside a colliding one (`test_data_reopen_beside_colliding_const`), and a poly-hash merge beside a user method (`test_poly_hash_merge_beside_user_method`). Do NOT re-pick `round(half:)` (7 programs — Ruby's decimal tie-break model) or `warn(category:)` (the `Warning[]` flag table), the `super` residuals, or the parked value models.

*(previous)* **Status (iteration 37, phase n180): `raise ..., cause: <c>`** — **+5 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. The `a keyword-argument hash in a positional position` bucket was re-emitted per program at the n179 HEAD and grouped by the call the keyword sits under: **57** programs refuse on it ALONE, headed by `round/floor(half:)` (7), `raise ..., cause:` (6), `gets/readlines/read(..., chomp:/encoding:)` (6) and `warn(category:/uplevel:)` (5); the `Data/Struct` hits I first grouped are NOT one family (a bare `new(...)` in a Struct factory, a boxed-hash `each_pair`) and each is its own seam. The `cause:` family is the smallest whose runtime model already exists on both sides (`SpCause`/`sp_raise`/`sp_exc_cause`, phase n868), so it is the rung. A `raise`'s trailing `NK_KeywordHashNode` sits in `arguments.arguments`, so every raise arm saw one argument too many and the generic tail emitted the hash as a positional value. `cr_raise_cause_kw` accepts the hash only when it is EXACTLY one `cause:` association (a double-splat, a computed key or a second keyword keeps the named refusal), `cr_emit_raise_payload` builds the exception VALUE without the raise verb (`Cls.new` / `Cls.new("Cls")` / `Cls.new(msg)` / `SpNamedError.new(...)` for a constant class, `RuntimeError.new(msg)` for a String literal, the value itself otherwise; a computed class value and a computed String message keep their own arms' refusals), and the call becomes `sp_raise_cause(<payload>, <cause>)`. `sp_raise_cause` applies CRuby's rules, each probed on 4.0.9 and matched by a hand-written Crystal probe before any source changed (`experiments/2026-12-01-raise-explicit-cause.md`): an explicit cause REPLACES whatever cause the object carries (the implicit chain is never consulted), `cause: nil` suppresses it, a non-Exception cause is `TypeError: exception object expected`, a cause whose chain leads back to the object is `ArgumentError: circular causes`, and the object named as its own cause leaves its cause as it is; the final `raise` is Crystal's own, NOT `sp_raise`, or `cause: nil` inside a rescue would pick the handled exception back up. The payload's own non-exception value gets Ruby's `TypeError: exception class/object expected`. The same pre-pass exposed a second seam the keyword refusal had hidden: `raise <maybe-nil object>` emitted `sp_raise(x)` on a `T | Nil` slot, which cannot build, so that shape goes through the gated `sp_raise_obj` (nil is Ruby's `exception class/object expected`). Manifest delta is exactly **12 programs** (2,582 emitted / 6,577 refused of 9,159): the six `cause:` programs, of which 5 go REFUSED→**PASS** byte-identically to CRuby 4.0.9 (`test_ensure_keeps_string_raise_cause`, `test_exception_circular_cause`, `test_issue_2990`, `test_raise_cause_nil_through_ensure`, `test_raise_cause_nullable_float`) and `test_raise_boxed_cause` is a REFUSED→BUILDFAIL exposure at its own next seam (a rescued exception pushed into an `Array(SpValue)` literal: `sp_box` has no `Exception` arm — the parked boxed-container model); the other six re-emit only because the `uses_exc_cause` prelude block grew and all hold PASS. **HEAD expects PASS 2,438 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 106 / REFUSED 6,577** (the claim stays measured at `20261201-132011`, now 2 emitter commits of drift).

**NEXT ITEM: the `chomp:`/`encoding:` keyword family on IO/ARGF/File reads — 6 sole-obstacle programs, the next coherent group of the same keyword-hash bucket.** The measured file list (each refuses ONLY on the keyword hash): `test/argf_gets_chomp.rb`, `test/boxed_file_gets_args.rb`, `test/file_readlines.rb`, `test/file_readlines_long_line.rb`, `test/io_lines_chomp_paragraph.rb`, `test/io_stdin_lines_chomp_paragraph.rb`. The facts already in the emitter: the `gets` arms at `src/codegen_crystal.c` ~41130–41175 require `argc == 0` and emit Crystal's `.gets(chomp: false)` in EVERY position (Ruby keeps the terminator, Crystal strips it), and the same keyword-stripping shape just landed for `raise` is the mechanism to reuse — `cr_raise_cause_kw`'s `elements`/`AssocNode`/`SymbolNode` read is the pattern. The shapes to size first: `gets(chomp: true)` (a computed `chomp:` value is in `argf_gets_chomp`), `gets(sep, chomp: true)`, `gets(len, chomp: true)`, `gets(nil)`, `readline(...)` (same keyword), `readlines(path, chomp: true)`, `readlines(path, "", chomp: true)`, `each_line(chomp: true) { }`, and `readlines(path, encoding: 'utf-8')` / `File.read(path, external_encoding:, internal_encoding:)` (a no-op on this UTF-8 source, but measure CRuby's answer). `test/file_read_utf8_options.rb` and `test/io_lines_chomp_paragraph.rb` carry both shapes, so count them as one item. Do NOT re-pick `round(half:)` (7 programs, but it needs Ruby's decimal tie-break model ported across Float/Integer/Rational — `sp_flt_dec`/`sp_int_round`/`SpRational#round` all take no mode today) or `warn(category:)` (`test/warning_category.rb` alone needs the whole `Warning[]` flag table). Also do NOT re-pick the `super` residuals or the parked value models listed in the census block below.

*(previous)* **Status (iteration 36, phase n179): a `super` that reaches a program MODULE** — **+3 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. `cr_super_ok` only walked the SUPERCLASS chain, so a `super` in a method overriding an INCLUDED module's method refused with "a `super` in a class whose superclass has no superclass" — although `cr_include_decl` emits `include ::M` and Crystal's lookup order matches Ruby's (probed: `include M1; include M2` looks M2 up first; `module N; include M; class C; include N; end` answers C, N, M). Four helpers (`cr_anc_module`, `cr_anc_after`, `cr_own_instance_def`, `cr_chain_def_after`) build Crystal's lookup order for a class, and `cr_super_via_module` proves the target before the verbatim `super` is used: for a CLASS's method it walks everything after the class (its includes, then the emitted superclass chain); for a MODULE's method it requires EVERY class that reaches the module to answer the name after it (a disagreement keeps the refusal, because one emission serves them all). The arity/block guards are factored into `cr_super_shape_ok`, shared with the superclass walk. Two shapes are emitted as the raise Ruby runs instead of the verbatim `super`, because Crystal would fail to BUILD them where Ruby raises at run time (its error is deferred until the method is instantiated): a module mixed into nothing, and a class with no written superclass whose chain has no such name. `cr_emit_super_dead` spells CRuby's own text — "super: no superclass method '<name>' for an instance of <Class>" (probed on 4.0.9) — through `sp_nmethod_recv_name(self)`; names Object answers (its public surface, or the private protocol list in `cr_object_private_name`) and an exception class's Crystal superclass keep the old refusal, and a module mixed in only through `extend`/`prepend`/`singleton_class` keeps it too (that chain is the metaclass, which this walk does not model). Manifest delta is exactly **4 programs** (2,576 emitted / 6,583 refused of 9,159): **3 REFUSED→PASS** byte-identically to CRuby 4.0.9 (`test_super_into_included_module`, `test_unresolved_super_value`, `test_byref_param_rebound_fresh_handed_on`) plus one REFUSED→BUILDFAIL exposure (`test_super_arg_handle_pull`, next seam the SpStr handle). The difference ledger gains `super_into_included_module` (AGREE, `agree=170 refuse=18 diverge=0`), gate green. **HEAD expects PASS 2,433 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 106 / REFUSED 6,584** (2,576 emitted; the claim stays measured at `20261201-132011`, 1 emitter commit of drift). Note `2026-12-01-super-into-program-module.md`.

*(previous)* **Status (iteration 34, phase n177): a `Struct.new`/`Data.define` factory at a QUALIFIED constant** — **+5 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. A `Name = Struct.new(...)` / `Data.define(...)` written inside a `module` or `class` body is already registered by the analyzer as a class at that lexical depth (`stamp_const_write_encl` sets `sg_encl_class`, `register_structs` copies it into `ClassInfo.enclosing_class`), so `comp_class_index` + `cr_emitted_class_name` already spelt every use site `R::Cam`; only the Crystal emitter lacked the arm — a class-body `NK_ConstantWriteNode` took the "pure declaration" path and emitted the write VERBATIM, which names Crystal's own `Struct.new` factory and hit the hard refusal "only a top-level S = Struct.new(..) is translated". `cr_struct_def_nested_ci` (over the existing `cr_struct_def_ci` + `enclosing_class`, forward-declared beside `cr_emitted_class_name`) gates one new arm in `cr_emit_class`'s body walk that emits the generated type at the write's own position with its leaf name, exactly as a nested `class X` node is emitted. The splatted member list needs nothing extra (`resolve_symbol_list` already follows a constant written once to a symbol array), and the `do ... end` body rides `class_def_body`. Manifest delta is exactly **7 programs** (2,572 emitted / 6,587 refused of 9,159) — two more than the handoff's six, because `test_block_param_widen_multi_struct` and `test_compact_class_alias_head_scope` also carried a nested Struct constant among their obstacles. All seven re-ran: **5 REFUSED→PASS** byte-identically to CRuby 4.0.9 (`test_block_param_widen_multi_struct`, `test_compact_class_alias_head_scope`, `test_nested_struct_name_collision`, `test_struct_new_splat_constant`, `test_tail_iter_call_receiver`) and 2 REFUSED→BUILDFAIL exposures at their own next seam — `test_const_get_literal_resolves` (`k = Object.const_get("R::Cam")` then `p k.new(1.5)`: the class value in a LOCAL emits fine, but Ruby's Struct ctor accepts FEWER members than the class has and `cr_struct_short_ctor` only finds a short site whose receiver is a `ConstantReadNode`, and even then `j.new(4.5).t + 1` reads a member as an arithmetic OPERAND, which `cr_member_reads_accept_nil` refuses) and `test_nested_class_named_like_untabled_builtin` (three leaf classes named `Monitor` plus the stdlib `Monitor#synchronize`, which has no model). `test_each_with_index_sum_block` stays REFUSED: its factory is bound to a LOCAL, and a Crystal local cannot hold a type (the parked class-value model). Gate green, ledger `agree=169 refuse=18 diverge=0`. **HEAD expects PASS 2,430 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 106 / REFUSED 6,587** (the claim stays measured at `20261201-072754`, now 10 emitter commits of drift — the driver's next run is due). Note `2026-12-01-nested-struct-constant.md`.

**NEXT ITEM: `a keyword-argument hash in a positional position` — 57 sole-obstacle programs at the n178 census, the next pure SPELLING bucket now that the `super` one closed to its metaclass residue.** The refusal is `cr_kind_why`'s generic `NK_KeywordHashNode` row (src/codegen_crystal.c ~20938), i.e. the emitter met a bare keyword hash where it wanted a positional value, and it is HETEROGENEOUS by construction: the named shapes are `ARGF.gets(chomp: true)` (a builtin whose Crystal spelling differs), `Data.new(**h)` (a double-splat keyword hash) and builtin calls whose keyword Crystal spells differently. MEASURE FIRST: re-emit the bucket (`SPINEL_CRYSTAL_WHYS=1` per program, aggregating the reason per file), group the 57 by the CALL they sit under and the receiver kind, and hand-patch the cheapest group to byte-identical CRuby output before writing an arm; one builtin name's arm is the right size for one turn. If the bucket dissolves into many singletons, re-run `scripts/crystal_obstacle_survey.sh` and take the next pure spelling bucket. Do NOT re-pick the remaining `super` members — each is a MEASURED different chain (`experiments/2026-12-01-super-into-program-module.md`): the METACLASS side (`extend`ed modules, `class <<`, `singleton_class.prepend`) needs the singleton ancestor list, `extend_inherited_module_and_yield_chain` additionally hits Crystal's block-overload resolution (a later module that YIELDS wins a call the first-looked-up non-yielding one answers in Ruby — a divergence no chain walk fixes), `cls_fact_super_builtin_answers_self` / `respond_to_*` need Ruby's `self`/table answer for a name Object owns, `poly_new_struct_arm` a Struct block's `initialize super`, and the three exception-`super` programs stay refused on purpose (n510's measured DIFFs).

*(previous)* **Status (iteration 33, phase n176): `Integer#pow` and `**` with a literal negative exponent** — **+3 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. Ruby's `**`/`Integer#pow` with a NEGATIVE exponent answers an Integer for a base of 1 or -1 (whatever the exponent's size), the Rational `1/base**|e|` for every other non-zero base, and `ZeroDivisionError: divided by 0` for a zero base; Crystal's `Int#**` compiles and then raises `ArgumentError` at run time for EVERY negative exponent (the emitter's spelling for `2 ** -2` today — a latent divergence no corpus program reached because the four `*pow*` files refused first), and `pow` has no Crystal method at all. `cr_int_pow_base_lit` resolves a side-effect-free base to an Integer literal (an `IntegerNode`, parentheses, a local whose only write is one, a constant-index read of an array literal — inline, or a local whose only write is the literal with no direct mutator, the rule `cr_expr_definite_nil` already uses — a `lit * lit` product, and `Integer.sqrt(lit)`), and `cr_emit_int_pow_neg` decides it at emission: ±1 as the Integer literal, 0 as `(raise DivisionByZeroError.new("divided by 0"))`, anything else as `sp_rat_make(±1, |base|**|e|)` with the denominator computed and overflow-checked in the compiler (a denominator past Int64 is a named refusal). `cr_emit_int_pow` also claims `pow` with a NON-negative literal exponent (plain `**` on a numeric receiver) and both arms stand down for a program-defined `pow`/`**`. One `.class` fold rides along: a statically answered Rational is Ruby's `Rational` while the emitted value's Crystal class name is `SpRational`, so `cr_pow_static_class` answers the class directly. Manifest delta is exactly **three programs** (2,565 emitted / 6,594 refused of 9,159): `test/integer_pow_negative_unit`, `test/integer_pow_negative_unit_huge_exponent` and `test/integer_pow_zero_negative_literal` all REFUSED→**PASS** byte-identically to CRuby 4.0.9; a 12-program `*pow*`/rational subset re-ran with exactly those three transitions. The ledger gains `integer_pow_negative_literal` (AGREE; `agree=169 refuse=18 diverge=0`), gate green. Measured residual (do NOT re-derive): a base the emitter only knows is an Integer (`def f(n) = n ** -2`) keeps today's native spelling — the runtime form was built and measured this turn as a `Int64 | SpRational`-returning `sp_int_pow_neg`, which prints and `p`-es byte-identically but whose `.class` renders `SpRational` where Ruby answers `Rational` (probe in the note), so it needs the Rational class name in the always-emitted shim first (a whole-corpus re-emission window); `pow(e, mod)` stays refused (the C backend spells the modular arms `sp_powmod*`). **HEAD expects PASS 2,425 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,594** (the claim stays measured at `20261201-072754`, now 9 emitter commits of drift). Note `2026-12-01-integer-pow-negative-exponent.md`.

*(done at n177)* **NEXT ITEM: a `Struct.new(...)` factory at a QUALIFIED constant** — landed as the `cr_struct_def_nested_ci` gate in `cr_emit_class`'s body walk: 5 REFUSED→PASS over a 7-program manifest delta, 2 measured exposures, the LOCAL-binding form left refused on purpose (the parked class-value model).

*(previous)* **Status (iteration 32, phase n175): the read-only `Hash.new(default)` local** — **+1 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. n173 built and reverted this rung because the emitted program then crashed on the mixed-width integer arithmetic `k.size + m` triggered; n174 fixed that family, so the two pieces are re-applied here and `test/hash_fetch_block_int_min` turns REFUSED→**PASS** byte-identically to CRuby 4.0.9. A `Hash.new(d)` local the analyzer leaves `TY_POLY` is nameable when the binding is READ-ONLY: K comes from the reads (`cr_find_hash_read_key`), V is the default's own kind (a miss answers the default, so every visible value is a V); `cr_local_index_stored` keeps the branch off a binding the program stores into, and `cr_reads_default_proc` (factored out of `cr_hash_dflt_claim`) off a program that reads `default_proc`/`to_proc`. The declaration emits `e : Hash(Int64, Int64) = sp_hash_dflt(Hash(Int64, Int64).new, m)`. The same program exposed the seam the refusal had hidden: `d.fetch(1)` on a block-form `Hash.new { ... }` local is the runtime's `SpDefaultHash`, so a gated `sp_hash_fetch(h : SpDefaultHash(K, V), k)` arm (inner `h.h.fetch(k)` with a block — Ruby's `fetch` IGNORES the default proc) is appended only when a one-argument scalar-key fetch was emitted on a `default_hashes` local (`cr_local_block_dflthash` + `uses_hash_fetch_dflthash`). Manifest delta is exactly **one program** (2,562 emitted / 6,597 refused of 9,159); a 379-program `Hash.new`/`fetch` subset shows that single REFUSED→PASS and no PASS→anything row. Residual: `sp_hash_fetch_any` still has no `SpDefaultHash` arm (no corpus program emits one). **HEAD expects PASS 2,422 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,597** (the claim stays measured at `20261201-072754`, now 8 emitter commits of drift). Note `2026-12-01-hash-read-only-default-local-relad.md`.

*(done at n176)* **NEXT ITEM: `Integer#pow` and a literal-negative-exponent `**` — Ruby's exact answer (3 sole-obstacle programs + 1 exposure).** Measured at the n175 HEAD: `test/integer_pow_negative_unit.rb`, `test/integer_pow_negative_unit_huge_exponent.rb` and `test/integer_pow_zero_negative_literal.rb` each refuse ONLY on `method 'pow' is not in the Crystal subset` (their whole obstacle set is `pow` sites: 5, 1 and 11), and `test/integer_pow_negative_exponent.rb` needs it too plus the parked `rescue RangeError` catch (so do NOT fold that one in). Crystal's `Int` has no `pow`, and `x ** -2_i64` — which the emitter spells TODAY for `2 ** -2` — builds and then CRASHES at run time with `Cannot raise an integer to a negative integer power` (probed: `p 2 ** -2` is a latent divergence, no corpus program currently exercises it because the four files above all refuse first). Ruby's answers (probed on CRuby 4.0.9): `**`/`pow` with a NEGATIVE Integer exponent answers an Integer for a base of 1 or -1 (`1.pow(-1)`=1, `(-1).pow(-1)`=-1, `(-1).pow(-2)`=1, `(-1) ** -9223372036854775807`=-1 — no huge intermediate), a Rational `1/base**|e|` for every other non-zero base (`2 ** -2`=`(1/4)`, `a[2] ** -1`=`(1/2)`), and `ZeroDivisionError: divided by 0` for a zero base; `pow` with a NON-negative Integer exponent is `**`; a Float exponent is real exponentiation (Float); `pow(e, mod)` is modular and a NEGATIVE exponent with a modulus raises `RangeError` (its exact text is CRuby's; the C backend spells the mod arms `sp_powmod*` and the literal-negative arm in `src/codegen_call_recv.c` around line 9693). The static answer type is the rung's crux: a LITERAL base and a literal negative exponent are statically decidable (`[1, -1]`→Int64, else SpRational via the existing `SpRational`/`sp_rat_make`, zero→the inline raise), while a non-literal base (`a[1] ** -1`, `(z * 5).pow(-2)`, `Integer.sqrt(0).pow(-2)`) answers Integer-or-Rational by VALUE, which the test only RENDERS (`p`, `.class`) — so measure whether a boxed `SpValue`-returning helper (`sp_int_pow_neg`) prints and `.class`-es exactly as CRuby before designing anything bigger, and refuse a result used ARITHMETICALLY by name. Implement as an arm in `cr_emit_call_special`/`cr_emit_binop_call` keyed on the node's `pow` name with argc 1 and a literal negative IntegerNode argument, plus the same rule for the `**` operator; keep a Float exponent and the 2-argument modular form on their own arms (the modular `RangeError` text belongs to the exposure program above, which stays refused on its catch). Measure the manifest delta, re-run every changed program plus the four `*pow*` files, and add the ledger case.

*(done at n175)* **NEXT ITEM: re-land the parked read-only `Hash.new(default)` local — `test/hash_fetch_block_int_min`** — landed exactly as n173 spelled it (the separate wedge branch + the factored `cr_reads_default_proc` + the gated `sp_hash_fetch(SpDefaultHash)` arm), one REFUSED→PASS, manifest delta one program.

*(previous)* **Status (iteration 31, phase n174): mixed-width integer arithmetic — the Int32 receiver promotes** — **0 PASS change** (a latent-divergence fix), 0 regressions, 0 new DIFF, 0 inventory rows owed. Crystal's integer operators do NOT promote: the result takes the RECEIVER's width and the argument is overflow-checked, so `Int32#+(Int64)` answers Int32 and raises `Arithmetic overflow` for a value that does not fit (`1 + Int64::MIN` raises; `Int64::MIN + 1` is fine). Spinel maps every Ruby Integer to Int64 (literals are `_i64`, every slot `Int64`), but the builtin readers Crystal answers as Int32 — `size`/`length`/`bytesize`/`count` on a String, a mutable String, an Array or a Hash — reach the operator as an Int32 RECEIVER, so `k.size + m` was narrowed where Ruby answers the sum (this is the seam n173 measured: `s.fetch("z") { |k| k.size + m }` raised). `cr_expr_emits_i32` claims only a call the emitter spells NATIVELY (a concrete String/Strbuf/Array/Hash receiver kind, no block, no program-defined same name; `Range#size` and poly/union receivers are excluded because they spell `sp_range_size`/`sp_len_any`), through parentheses and a local whose ONLY write is one of those, and `cr_emit_binop_call`'s infix tail appends `.to_i64` to such a receiver for the arithmetic operators (`+ - * / % ** & | ^`). Comparisons are untouched (Crystal compares Int32 against an Int64 exactly). The manifest delta is exactly **42 programs** (2,561 emitted / 6,598 refused of 9,159), all 42 re-ran on one clean build: 35 baselined PASS held, 5 BUILDFAIL and 1 DIFF (`test_tail_iter_receiver_more`, the parked nil-extension row) held, and the one REFUSED (`test_env_fetch_default_value`) is n171's post-adoption gain — **0 regressions, 0 new DIFF, 0 exposures**. The ledger gains `integer_width_receiver_promotes` (AGREE, `agree=168 refuse=18 diverge=0`), gate green. Measured residual: a COMPOUND assignment on a local bound to an Int32 reader still overflows (`n = s.size; n += big`), because Crystal infers the local's declared width and the WRITE, not the operand, would have to carry the conversion (a wider rung; the local's type is shared by every assignment, so one converted use beside an unconverted declaration makes it a union). **HEAD expects PASS 2,421 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,598** (unchanged by this phase; the claim stays measured at `20261201-072754`, now 7 emitter commits of drift). Note `2026-12-01-mixed-width-int-arithmetic-n174.md`.

**NEXT ITEM (landed at n175): re-land the parked read-only `Hash.new(default)` local — `test/hash_fetch_block_int_min`** (its blocker is now measured as CLOSED at n174). n173 built and REVERTED exactly this rung: a separate wedge branch (`hdefarg >= 0 && hblock < 0 && lt == TY_POLY`, no `e[k] = v` store via `cr_local_index_stored`, K from `cr_find_hash_read_key`, V from the default's own comp type, no `default_proc`/`to_proc` read in the program) emitting `e : Hash(Int64, Int64) = sp_hash_dflt(Hash(Int64, Int64).new, m)`, plus the factored-out `cr_reads_default_proc` from `cr_hash_dflt_claim`; the manifest delta was exactly that one program. It then needed a gated `sp_hash_fetch(h : SpDefaultHash(K,V), k)` overload (inner `h.h.fetch(k)` with a block, because Ruby's `fetch` IGNORES the default proc and raises KeyError), appended only when a `cr_local_block_dflthash` fetch was emitted. Both pieces are spelled in `experiments/2026-12-01-hash-new-default-read-only-local-n173.md`; the remaining crash (`k.size + m`) is fixed by n174, so re-apply the two pieces, re-measure the manifest delta (should be exactly that program again) and re-run it byte-identically to CRuby 4.0.9. Do NOT fold in the parked neighbours (`default_proc` value-default reads, the boxed-parameter/conditional-alias/boxed-key models).

*(done at n174)* **NEXT ITEM: the mixed-width integer arithmetic family (the blocker n173 measured).** Crystal's integer operators do NOT promote: `Int32#+(Int64)` answers Int32 and converts the argument with an overflow check, so an Int32 VALUE (the builtin readers Crystal returns as Int32 — `size`/`length`/`bytesize`/`index`/`rindex`/`count`/`ord`, and any `.to_i32`) combined with an Int64 value silently narrows and can raise `Arithmetic overflow` where Ruby answers the exact Integer. Spinel's analyzer types both sides TY_INT, so the emitter has no width fact at the operator: the fix belongs at the arithmetic-operand emission (`cr_emit_binop_call`'s generic tail, or the operand emitters it calls) with an explicit "is this emitted expression Int32?" predicate, appending `.to_i64` to the Int32 side when the peer is Int64. Measure the manifest delta FIRST (a loose grep finds 598 corpus programs with a size-family call in an arithmetic expression; the emitter-level delta is smaller but still the blast radius) and re-run every changed program before landing; if the delta is too wide for one turn, narrow to the operators that can overflow (`+ - * / %`) and the definite builtin-reader receivers, and record the residual. This unblocks the parked `Hash.new(default)` read-only local (its wedge branch and the `sp_hash_fetch(SpDefaultHash)` overload are spelled in `experiments/2026-12-01-hash-new-default-read-only-local-n173.md`, ready to re-land on top). Do NOT fold in the other parked neighbours (`default_proc` value-default reads, the boxed-parameter/conditional-alias/boxed-key models).

*(previous)* **Status (iteration 28, phase n171): ENV's enumeration surface is Crystal's `ENV.to_h` snapshot** — **+2 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. `desugar_env_enum` (src/analyze_desugar.c) retargets `ENV.keys`/`ENV.each`/`ENV.select`/`ENV.count { }`/`ENV.fetch { }`/`ENV.to_h`/`ENV.assoc` and the rest of the read-only surface at a receiverless `__env_to_h` call typed `TY_STR_STR_HASH` (the C backend emits `sp_env_to_h()` for it), and the Crystal emitter had no arm for that helper, so every one of those calls hit the synthesized-helper refusal before the Hash machinery could serve it. Crystal's own `ENV.to_h` IS that value — a `Hash(String, String)` copied at call time, so a later `ENV[k] = v` is not seen by an earlier snapshot, which is Ruby's rule too — so the arm is one line of emission (`ENV.to_h`); mutators and the direct read/write arms never reach the helper (the desugar leaves them on the real environment), and `ENV.to_h` itself rides the analyzer's `to_h` hop onto the existing Hash `#to_h` identity arm. The census was re-run before any code (`JOBS=16 bash scripts/crystal_obstacle_survey.sh` over the 90 programs that mention ENV: 81 refused, 17 sole) and found **5 programs that refuse SOLELY on `__env_to_h`** — the handoff's three were a grep heuristic and each carries a second seam (`dyn_ref_class_sources` → `to_sym` on a run-time String; `env_fetch_block_result` → immutable-String `<<`; `env_full_surface` → `hash`, and measured further it needs six more ENV arms: `dup`/`clone`/`freeze` texts, three arity raises and the non-String-key TypeError). Two of the five go REFUSED→**PASS**, byte-identical to CRuby 4.0.9: `test/env_fetch_default_value` (every `ENV.fetch` default kind, the block form, the bare KeyError) and `test/issue_3000` (non-String-key TypeErrors plus assoc/key/slice/values_at). The other three move to their measured next seam: `env_assoc_argument`/`env_rassoc_argument` need the mutable-String shared-handle model (`ENV.assoc` keeps the ARGUMENT as the pair's key — Ruby does not copy it, the test's `p key, pair` shows the mutation through both — and `pair[i] << "!"` mutates it) and `env_as_value` needs ENV-as-a-VALUE (the C backend's `env_value` flag, `sp_env_value()`; first Crystal error is a boxed `SpValue` index read). A narrow `ENV.hash` arm was written, measured corpus-inert and reverted. Manifest delta is exactly those five programs (2,552 → 2,557 emitted / 6,602 refused of 9,159); the 90-program ENV family re-ran with exactly those five transitions and no regression. The ledger gains `env_enumeration_is_a_snapshot` (AGREE) (`agree=165 refuse=18 diverge=0`). **HEAD expects PASS 2,417 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,602** (2,557 emitted of 9,159; the claim stays measured at `20261201-072754`, now 4 emitter commits of drift). Note `2026-12-01-env-to-h.md`.

*(done at n172 — the `__hash_new_default` half landed, the eight value-position programs measured as the parked boxed-container model; see the status above)* **NEXT ITEM: the `Hash.new(default)` VALUE position (census bucket 12 sole programs).** Take the two halves together: 8 programs refuse ONLY on `Hash.new(default) in value position (Crystal cannot infer the key type; only a first-binding local is pinned concretely)` — `array_conditional_alias_widening`, `hash_fetch_block_int_min`, `hash_merge_boxed_argument`, `hash_new_default_local_beside_object_arg`, `hash_new_default_proc`, `hash_param_boxed_arg_by_reference`, `hash_return_backprop_polypoly`, `issue_2911` — and 4 refuse ONLY on the analyzer's `__hash_new_default` helper — `array_store_empty_container_widens`, `hash_new_default_empty`, `hash_new_param_default`, `hash_respond_to_to_hash`. The machinery already exists: `cr_hash_dflt_claim` resolves a CONCRETE `Hash(K, V)` from the program's own stores/reads and emits `sp_hash_dflt(<K, V>.new, <default>)`, whose reopen gives Ruby's `[]` default and `default=`. What the refusal covers is the call whose K the analyzer left poly/unknown at that node (a conditional arm, an argument, a return, a parameter default). Measure first, cheapest first: (a) whether the RETURN case (`hash_return_backprop_polypoly`) is already back-propagated from the callers' stores — its name says the analyzer knows the return type; (b) whether the `__hash_new_default` four are the SAME node one desugar later (so one k-inference fixes both halves); (c) whether a boxed `Hash(SpValue, SpValue)` + a gated `default` reader is enough for the shapes the analyzer cannot name (the runtime already has `sp_hash_dflt` and the `Hash` reopen with `sp_default=`; the parked `Hash.new(default)` bucket has been refused twice for the KEY kind, so do not re-derive that). Probe each program's emitted form by hand before landing; the `.expected` oracle is CRuby.

*(previous)* **Status (iteration 27, phase n170): `Kernel#__dir__` is the source file's directory** — **+3 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. Two pieces, both measured before landing. (a) `__dir__` had no arm in the Crystal emitter, so the name fell into `cr_emit_call_inner`'s `name[0]=='_' && name[1]=='_'` synthesized-helper block and reached its final refusal; the new arm answers `an_node_dir(g->nt, id, dir, sizeof dir)` through `cr_emit_escaped` as a Crystal string literal — the same compile-time fact the C backend gives (the node's `src_file`, realpath'd, so a required file answers its OWN directory), gated on `!cr_program_defines_method(g, "__dir__")` because a program's own `__dir__` on Object shadows Kernel's. (b) The same probe exposed a second seam the two require programs carry: `$LOAD_PATH.unshift ...` read an uninitialized SpGlob slot (`@@LOAD_PATH : Array(String)? = nil`, the read asserts `.not_nil!`), so the emitted program died with `Nil assertion failed` before any output, where Ruby's `$LOAD_PATH` is an Array from the start. `$LOAD_PATH` now joins `$DEBUG`/`$VERBOSE` as a builtin-predefined global and starts as an EMPTY `[] of String`, which is exact for a MUTATION because every `require` is resolved at compile time; the new `cr_load_path_read_ok` (the read's parent is a call whose RECEIVER is the read, named `unshift`/`prepend`/`push`/`append`/`<<`/`insert`/`clear`) keeps a NAMED refusal for a read that hands the Array itself to the program (`p $LOAD_PATH`, `.size`, `-`, `include?`), which would observe Ruby's installation's own default entries. Both statements were hand-measured first: with only (a), `kernel_dir` was byte-identical and the other two crashed; with a patched slot all three were byte-identical. 3 REFUSED→PASS byte-identical (`test/kernel_dir`, `test/autoload_literal_path`, `test/require_rewrites_tree`); manifest delta is exactly those three programs (2,552 emitted / 6,607 refused), which also proves no other corpus program carries a `$LOAD_PATH` global; the 112-program `*require*`/`*autoload*`/`*dir*` family subset re-ran with exactly those three transitions and no regression. The ledger gains `kernel_dir_is_a_source_literal` (AGREE) and `load_path_value_read` (REFUSE) (`agree=164 refuse=18 diverge=0`). **HEAD expects PASS 2,415 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 101 / REFUSED 6,607** (2,552 emitted of 9,159; the claim stays measured at `20261201-072754`, now 3 emitter commits of drift). Note `2026-12-01-kernel-dir-literal.md`.

*(previous)* **Status (iteration 26, phase n169): the Enumerable quantifiers reach the passthrough** — **+3 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. The frontier census was re-run first (`JOBS=24 scripts/crystal_obstacle_survey.sh`: 9,159 programs, 6,623 refused, 2,294 sole-obstacle) and every big bucket is the parked value models (`method 'X' not in the Crystal subset` 477, exception-catch 198, poly/unknown ivar 164, pattern matching 80, lambda/proc 79, 64-bit overflow 64, immutable-String `<<` 61, keyword-hash 55, class-body statement 43, keyword/rest 38, poly-yield 37, multi-assign 34, class value 34, Object-no-such-method 32); the first bucket with a pure spelling gap in it is the compiler-synthesized helper family — `__enum_any?__0` 5, `__enum_all?__0/__1` 5, `__enum_one?` — i.e. the analyzer's desugaring of `recv.any? { }` and friends, which `cr_enum_passthrough` reconstructs as Crystal's own call but whose allowlist lacked `any?`/`all?`/`one?`. Crystal's quantifiers answer Ruby's on an Array or a Range in all three forms (block predicate, `===` pattern argument, no-block truthiness; probed on CRuby 4.0.9 and Crystal 1.21 — every row identical), so the new arm keeps the same Array/Range gate `each_with_index` uses (a Hash receiver yields its `[k, v]` Tuple where Ruby yields a pair Array, and a widened receiver could be one). 3 REFUSED→PASS byte-identical (`test/is_a_string_narrow_to_primitive`, `test/raise_only_method_value_overridden`, `test/range_blockless_predicates`) and 3 REFUSED→BUILDFAIL exposures at their next seam (`test/issue_3046` → `Process::PRIO_PROCESS`; `test/predicates_on_boxed_array` → a `(Array(...) | Int64 | Nil)` receiver's `map`; `test/while_hoist_skips_block` → a block call inside a `while` condition, spelled `do ... end`). Manifest delta is exactly those six (2,549 emitted / 6,610 refused); the whole 205-program `__enum_any?/all?/one?` family (every one REFUSED at baseline) re-ran 3 PASS / 3 BUILDFAIL / 199 REFUSED with exactly those transitions. The ledger gains `enum_quantifier_passthrough` (`agree=163 refuse=17 diverge=0`). **HEAD expects PASS 2,412 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 101 / REFUSED 6,610** (the claim stays measured at `20261201-072754`, now 2 emitter commits of drift). Note `2026-12-01-enum-quantifier-passthrough.md`.

*(previous)* **Status (iteration 25, phase n168): a reopened `class Struct` / `class Data` is inherited by every generated class** — **+3 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. The handoff's `to_h` bucket was TWO seams: the name allowlist accepted `to_h` only on a struct (`cl->is_struct && !cl->is_data`) although the emitter synthesizes `def to_h` into every generated Struct AND Data class (so even `Data.define(:a).new(1).to_h` refused), and the two REOPEN programs refused because Ruby makes every `Struct.new`/`Data.define` class a subclass of `Struct`/`Data` while the emitter wrote a reopened `class Struct` as a literal `class Struct` body (Crystal: "Struct is not a class, it's a struct") and the generated classes inherited nothing. Measured before any code: the analyzer ALREADY records a per-class COPY of each reopening method (`is_include_copy`, sharing the def node, `origin_module_ci` = the reopening), and a hand-patched emitted `.cr` with the reopening deleted and its `def as_json` injected into `class Point` builds and answers CRuby's `42` — so distribution is the right spelling; an emitted Crystal superclass cannot work (the reopening's body calls `to_h`/`to_a`, which a superclass would have to give one fixed return type the per-class member types contradict). `cr_core_copy_origin` recognises the copy, and `cr_emit_class` emits it into the generated class, typed against that class's own member surface (an own def, a member or an attr wins, as in Ruby). `cr_core_reopen_distributable` skips emitting the PURE reopening (instance defs only, no ivars, no singleton methods, every other use of the constant being the `Struct.new`/`Data.define` factory); anything else keeps today's emission, and a copied `initialize` is never injected (it would fight the generated constructor). 3 REFUSED→PASS byte-identical (`test/data_reopen_method`, `test/struct_reopen_method`, `test/issue_2890`); manifest delta exactly those 3 (2,543 emitted / 6,616 refused); the 550-program `Struct.new`/`Data.define`/`to_h` family subset re-ran with exactly those 3 transitions. Ledger gains `struct_data_reopen_method_inherited (agree=162 refuse=17 diverge=0)`. **HEAD expects PASS 2,409 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 98 / REFUSED 6,616** (the claim stays measured at `20261201-072754`, now 1 emitter commit of drift). Note `2026-12-01-reopen-core-struct-data.md`.
*(previous)* **Status (iteration 24, phase n167): ADOPTION of driver run `20261201-072754`.** The delta run taken at the iteration-23 HEAD (`381c1852e`, dirty=0, 45 programs re-run) is re-baselined in place from its `results.txt` (9,159 rows, same keys, same order, 43 changed status rows), the 34 DIFF programs match the clean inventory (28 structural, 6 environmental), the claim line now points at the run and the emitter-commit drift is reset to zero. Its 43 transitions are exactly the forward steps of phases n157–n166 (40 PASS gains — one BUILDFAIL→PASS and 39 REFUSED→PASS — and 3 REFUSED→BUILDFAIL exposures: `test_str_param_borrow`, `test_class_macro_reached_by_forwarding_or_op_assign`, `test_extend_module_ivar`), 0 regressions. HEAD now EQUALS the adopted run: **PASS 2,406 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 98 / REFUSED 6,619** (2,540 emitted of 9,159). Note docs phase n167.

*(previous)* **Status (iteration 23, phase n166): a nilable argument reaching a `module_function`'s parameter** — **+1 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. `module_function` makes a method BOTH a module method and a private instance method, so `class Foo; extend Coordinates; include Coordinates; end` gets it twice while the emitter spells the module's def once; `def self.parse(arg)` is itself widened to `Int64?` (a call site passes nil), and `coordinate(arg)` resolved — through the extend — to the module's instance def typed `Int64` from the module's own `Coordinates.coordinate(5)` site, so Crystal refused the call where CRuby runs the module's own `raise ArgumentError, "bad" if value.nil?` guard. An assertion at the call is the wrong translation (it would raise a nil crash where Ruby answers `ArgumentError`), so the landed fix is the existing widening rule with the two facts it lacked: the new `cr_arg_read_may_nil` (a READ of a local the emitter declares `T?` — `nullable_int`/`obj_may_nil`/`cr_param_is_nilable`, through parentheses and a statements tail) joins the scan's nil detection, and the new `cr_callee_scope_mixin_copy` resolves a bare call inside a class body through the analyzer's per-class MIXIN COPY (`is_include_copy`/`is_extend_copy`/`is_prepend_copy`, which share the module def's node) back to the module's own scope via `cr_scope_for_def` — the scope whose parameter type is written (a class body resolves through `extend`, an instance body through `include`/`prepend`). `test_module_function_extend_include` BUILDFAIL→**PASS** byte-identical to CRuby 4.0.9 and to its `.expected`. Manifest delta is exactly ONE program (2,540 emitted / 6,619 refused); the 117-program `module_function`/`extend` family subset re-ran with that single transition. The ledger gains `module_function_nilable_param_through_mixin` (`agree=161 refuse=17 diverge=0`). **HEAD expects PASS 2,406 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 99 / REFUSED 6,618** (the claim stays measured at `20261201-003930`, now exactly 10 emitter commits of drift). Note `2026-12-01-module-function-nilable-arg.md`.

*(previous)* **(done at n168)** the `to_h` bucket — 3 programs whose ONLY obstacle is `method 'to_h' is not in the Crystal subset` on a Data/Struct receiver** (`test/data_reopen_method.rb`, `test/struct_reopen_method.rb`, `test/issue_2890.rb`; the fourth `to_h` program, `test/nil_method_scalar_join.rb`, is the separate nil-joined-scalar seam — do NOT fold it in). Measured this turn: the emitter ALREADY synthesizes `def to_h` into every generated Data and Struct class (two sites in `cr_emit_class`), and `Data#with`/`Struct#with` is emitted too, so the refusal is at a receiver the emitter cannot NAME (a bare `to_h` on `self` inside a REOPENED `class Data`/`class Struct` body, and the value of `Data#with`), not at a missing method. First probes: `SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/data_reopen_method.rb -S` (one site, `to_h` in the reopened body) then hand-patch the emitted `.cr` to see what the reopening's `self` type actually is — where a method of a reopened `Data`/`Struct` is emitted and what the analyzer types its receiver as decides whether this is a spelling arm (emit `to_h` bare) or needs the class-value/model rung. If it turns out multi-seam, refuse honestly and re-survey (`bash scripts/crystal_buildfail_survey.sh <run>`: 95 live BUILDFAIL rows measured this turn — one 2-program `Hash(…)#[]=` SpStr-key cluster (the parked mutable-String identity family) and 93 singletons, every one previously parked or multi-seam).
**NEXT ITEM: `__env_to_h` — ENV's enumeration surface reads a `Hash(String, String)` snapshot** — 3 programs refuse SOLELY on it in a fresh scan at the n170 tree (`for f in $(grep -rln 'ENV' test/*.rb)`, counting `__env_to_h` sites against the total): `test/dyn_ref_class_sources.rb` (2), `test/env_fetch_block_result.rb` (2) and `test/env_full_surface.rb` (5); 18 programs in all mention it (`env_as_value` 8, `env_snapshot_argument_order` 17, `env_nul_bytes` 13, `env_mutation_surface` 6, ...), so it is the largest remaining member of the synthesized-helper family and each of those programs has further ENV seams behind it. `src/analyze_desugar.c` (`desugar_env_enum`, ~4190) rewrites `ENV.keys`/`ENV.each`/`ENV.select`/`ENV.count{ }`/`ENV.fetch{ }`/`ENV.to_h` into `__env_to_h.<m>`, `src/analyze_infer.c:9323` types the helper `TY_STR_STR_HASH`, and Crystal's own `ENV.to_h` answers a `Hash(String, String)` that agrees with CRuby's on `keys.sort`/`[]?` (probed this turn: both print `Hash`/`Hash(String, String)`, `true`, `true`) — so the arm is `recv < 0 && argc == 0 && name == "__env_to_h"` → emit `ENV.to_h` (receiverless only; `ENV.to_h` is a SNAPSHOT in both languages, so mutations after the call must not be seen). Measure what each of the 3 sole programs needs NEXT before assuming a one-liner (their sites are `ENV.keys`, `.count { }`, `.fetch { }` — the Hash machinery the desugar comment says already serves them), then the whole 18-program ENV family subset, the manifest delta (should be exactly the programs whose emitted `.cr` changes) and the BUILDFAIL exposures that appear; a program whose next seam is Ruby's `ENV.dup`/`clone` refusal, NUL-byte keys or frozen pair strings is an honest exposure at a separate rung, so name them rather than folding them in.

Census facts a future turn should NOT re-derive (n169, fresh at HEAD): the big sole-obstacle buckets are ALL parked value models — `method 'X' not in the Crystal subset` 477 whose names are proc 41 / method 39 / Complex 26 / class 25 / ffi_func 18 / define_method 10 then singletons, exception-catch 198, poly/unknown ivar 164, pattern matching 80, lambda/proc 79, 64-bit overflow 64, immutable-String `<<` 61, keyword-argument hash 55, class-body statement 43, keyword/rest 38, poly-yield 37, multi-assign non-local 34, class value 34, `Crystal's Object has no such method` 32 (frozen? 8 / freeze 7 / respond_to? 6 / public_send 2 / send 1 — all parked), Hash#key? on a boxed value 10 (measured: 1 PASS for 8 crashing programs), `Hash.new(default)` in value position 9, and the other `__xxx` synthesized helpers (`__to_enum_run` 8 = the Enumerator value model, `__env_to_h` 5 = ENV-as-value, `__hash_new_default` 4, `__dir__` 3 = the item above). The rest of the `__enum_*` family the n169 rung did NOT claim stays refused ON PURPOSE: `filter_map` 4 (Crystal's compact_map drops only nil), `partition` 3 (Crystal answers a Tuple), `flat_map` 2, `tally` 2, `chain` 2, `each_with_index` 4 (their receivers are poly/repeated), and the poly-receiver half of any?/all? (6 sole programs) waits on adding the quantifier delegations to the `Enumerator(T)` wrapper — that wrapper lives in the UNCONDITIONAL prelude, so changing it re-emits all 2,549 programs and needs a full-run window. Also do NOT re-pick the programs listed in the standing "Measured — do not re-derive it" block below.

*(previous)* **Status (iteration 22, phase n165): a class-body `extend <Constant>` emits Crystal's mixin** — **+13 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. A bare `extend M` used to fall into the generic class-body branch (its argument is not a Symbol or `self`), where the body `risky` scan refused the whole body with `a side-effecting statement in a class/module body`; seven programs refused solely on that line and the census bucket held sixteen. `cr_extend_shape`/`cr_extend_decl` now recognise `extend <program constant>` (one or more ConstantRead/ConstantPath arguments, no receiver, every leaf a program class/module) and write Crystal's `extend <emitted name>` into the type body: one statement per argument, in Ruby's REVERSE order (`extend A, B` makes A win — forward order was a measured DIFF on `sclass_include_module_methods`), and spelled the way the DECLARATION is (`Flags` is emitted `Sp_Flags`, else the bare name resolved to Crystal's builtin `Flags` annotation). The `risky` scan no longer counts a consumable extend. Kept refused: a builtin mixin (Forwardable/Enumerable/Comparable), a non-constant argument, a mixed list, `extend` of a program CLASS (Crystal's takes a module) and of a REOPENED module. Manifest delta is exactly 16 programs: 13 REFUSED→PASS byte-identical (`class_macro_never_called`, `class_macro_called_from_another_macro`, `class_macro_keyword_param_attr_reader`, `class_macro_named_only_where_it_goes`, `class_macro_through_superclass`, `class_body_macro_reverse`, `class_macro_self_name`, `macro_inspect_runtime`, `define_method_computed_name_implicit_rescue`, `extend_module`, `extend_module_local_to_sibling`, `issue_3177`, `sclass_include_module_methods`) and 3 REFUSED→BUILDFAIL exposures at their next seam (`class_macro_reached_by_forwarding_or_op_assign`, `extend_module_ivar` — Crystal cannot hold an ivar in a module a class extends; `module_function_extend_include` — an `Int64?` argument reaching an `Int64` module_function parameter). The ledger gains `class_body_extend_constant_decl` (`agree=160 refuse=17 diverge=0`); gate green. **HEAD expects PASS 2,405 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 100 / REFUSED 6,618** (2,540 emitted of 9,159; the claim stays measured at `20261201-003930`, 9 emitter commits of drift). Note `2026-12-01-extend-constant-decl.md`.

*(previous)* **NEXT ITEM (done at n166): `module_function_extend_include` — a nilable argument reaching a module_function's concrete parameter** (1 program, the only cheap member of n165's three exposures). The emitted `def self.parse(arg : Int64?)` calls `coordinate(arg)`, which resolves to the module's `def coordinate(value : Int64)` (typed from the module's own `Coordinates.coordinate(5)` site), so the build fails with `expected argument #1 to 'Foo.coordinate' to be Int64, not Nil`; CRuby answers the module's own `ArgumentError, "bad"` for the nil. Two routes to measure, cheapest first: (a) the module's body NIL-TESTS its parameter (`raise ArgumentError if value.nil?`), which is exactly iteration 885's rule for widening a callee parameter to `T?` — check whether `cr_scan_nilable_params` simply does not reach this callee through the module_function indirection (the bare call inside `def self.parse`, and the include copy), or (b) the call site asserts (`.not_nil!`) because the callee raises first. Refuse honestly if the next seam is another rung's. The other two exposures are PARKED in BLOCKERS (Crystal allows no ivar in an extended module: `@instance_vars are not yet allowed in metaclasses` / `can't declare instance variables in M because C extends it`; they need per-class cloning of the module's methods). Census facts a future turn should NOT re-derive: the remaining sole buckets are all parked or deliberately refused — `method 'X' is not in the Crystal subset` 143 (proc 28, class 9, method 8, ffi_func 5, define_method 4, Complex 3, then singletons such as `to_h` 3 — the Data/Struct REOPEN seams — `pack` 3, `insert` 3, `sample` 2, `lazy` 2), exception-catch 119, poly/unknown ivar 100, immutable-String `<<` 39, class-body statement 30 (13 `include Comparable` declined on purpose for a nilable/raising `<=>`, 7 the extend family CLOSED at n165), lambda/proc 27, pattern matching 23, keyword/rest 23, poly-yield 23, multi-assign non-local 17, keyword-arg hash 14, poly-array push 13. The BUILDFAIL tail is 100 live rows, all parked but the three named here.

*(previous)* **Status (iteration 20, phase n163): the `Regexp` constant in a class test and `case ... when Regexp`** — **+7 PASS**, 0 PASS regressions, 0 new DIFF, 0 inventory rows owed. All eight programs of the n162 census bucket refused on one reason — `the constant 'Regexp'` — read in two positions the emitter did not remap: `Regexp === exp` (the `send_local_literal_names` family plus `_begin`/`_logic`/`_rescue_modifier`/`_sequence`) and `case x when Regexp` (`_case` and `regexp_compile_boxed_source`). Two spelling arms, no runtime helper: the `===` constant arm maps `Regexp` to Ruby's Module#=== instance test, `(operand).is_a?(Regex)` (NOT `Regex#===`, which takes only a String; Module#=== accepts any operand kind and never sets `$~`; guarded on no program class named `Regexp` and a non-boxed operand); and a bare `Regexp` constant read whose direct parent is a `WhenNode` emits Crystal's `Regex` — a when condition is the only position where the constant has no value meaning, and keeping the `case` (instead of an if/elsif chain) preserves the subject narrowing each arm needs (`when String then Regexp.compile(formatted)`). The same measurement exposed a latent prelude bug: `sp_match_any` raises `NoMethodError`, but `uses_match_any` was missing from the NoMethodError declaration gate, and its nilable-receiver shape (`Regex | Nil` from a method answering a regexp or nil) fell to the generic arm where Crystal's `Regex` has no `match?` — the gate now lists `uses_match_any` and the helper gains an `x : Regex?` overload (`sp_match_p` for the non-nil, Ruby's nil NoMethodError otherwise). Manifest delta is exactly 8 lines (7 new emits plus one re-hashed prelude user, `test_boxed_match_user_method`, still PASS); the whole blast radius (every `match?` user plus every `*regexp*`/`*regex*`/`*match*` program, 288 files) re-ran with exactly those seven REFUSED→PASS and no other move, all byte-identical to CRuby 4.0.9; the ledger gains `regexp_constant_class_test` (`agree=158 refuse=17 diverge=0`). **HEAD expects PASS 2,391 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 97 / REFUSED 6,635** (2,523 emitted; the claim stays measured at `20261201-003930`, 7 emitter commits of drift). Note `2026-12-01-regexp-class-test.md`.

*(previous)* **NEXT ITEM: `Klass.try_convert(x)`, the last member of the left-over `Regexp` bucket — `test/try_convert_boxed_argument.rb`.** It refuses on `Regexp.try_convert(v)` today, but its first BUILD seam after that is the whole family: `Array.try_convert`/`Hash.try_convert`/`String.try_convert`/`Integer.try_convert`/`IO.try_convert`/`Regexp.try_convert` are emitted literally and Crystal has NO such class methods (`undefined method 'try_convert' for Array(T).class`, measured this turn), so claiming the Regexp read alone buys nothing. The model to port is the C backend's: `src/codegen_call.c`'s `emit_try_convert_boxed` (`sp_poly_class_try_convert(sp_box_class_name("Array"), …)`) plus its typed arms (`String.try_convert`/`Integer.try_convert`/`Array.try_convert`/`Hash.try_convert` at ~line 15597); Ruby's rules were probed this turn on CRuby 4.0.9 — a value of the class answers itself, everything else nil, `Integer.try_convert(2.5)` TRUNCATES through `to_int` (the program prints `Integer.try_convert([2.9, 1][0])`, answering 2), `File.try_convert`/`IO.try_convert` accept an IO, and `Regexp.try_convert` is a plain type test — a class defining `to_re` answers NIL (probed), so no `to_re` protocol is needed. Measure the manifest delta (the calls emit a bare name now, so the delta is exactly the `*try_convert*` programs) and re-run that family. If it turns out multi-seam, the honest alternative is a re-survey: `bash scripts/crystal_obstacle_survey.sh` over a fresh corpus run (the n162 census's other sole-obstacle buckets are ALL parked value models: poly/unknown ivar 100, `rescue NoMethodError/TypeError/NameError` 115, immutable-String `<<` 39, class-body statement 30, proc/lambda 55, pattern matching 23, keyword/rest params 23, yielding method on a poly receiver 23, multi-assign non-local target 17, keyword-arg hash 14, poly-array push 13 — do NOT re-derive them). The BUILDFAIL tail is unchanged and all parked (95 live rows: one 2-program `Hash(…)#[]=` cluster and 93 singletons).


*(previous)* **Status (iteration 15, phase n158): a COMPUTED `send`/`public_send` dispatches over the analyzer's arms** — **+4 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. The assigned item ("`send`/`public_send` with a LITERAL method name rewritten to a direct call") was DISPROVED before any code landed: a literal Symbol/String send is already lowered by the analyzer (`shop.send(:arrive)` emits `shop.arrive()`), so all seven `send`/two `public_send` sole-obstacle programs carry a COMPUTED name that `desugar_dynamic_send` lowers into one synthesized `recv.m(args)` arm per candidate under `dyn_send_arms`+`dyn_send_complete`. The C backend renders that as a switch (`emit_dynamic_send`); the Crystal emitter ignored it, so `cr_missing_method`'s `gone[]` table refused `send`. The new `cr_emit_dyn_send` (in `cr_emit_call_inner`, before every name-keyed arm) emits `(begin __spdsrN = <recv>; __spdswN = <name>; __spdsnN = case __spdswN when String/SpStr/Symbol -> to_s else raise SpNamedError TypeError "<inspect> is not a symbol nor a string"; case __spdsnN when "<dyn_name>" then <arm> … else raise SpNamedError NoMethodError "undefined method '<name>' for " + sp_nmethod_recv_name(__spdsrN) end end)`. Gates: no block; no `sock_send` (a BasicSocket `send` is a datagram write); receiver and every argument AFTER the name side-effect-free (the selected arm re-emits them), the name bound once; unresolved arms dropped exactly as the C backend drops them; `public_send` only on a program-object receiver whose candidate names are all public in its chain (emitted Crystal methods carry no visibility). Four REFUSED→**PASS** byte-identically (`attr_op_write_method_value`, `range_index_anything_receiver`, `send_dead_code`, `send_name_past_1024_receiver_names` — 1030 arms, 12 s build) and `str_param_borrow` REFUSED→BUILDFAIL (the dispatch answers a union, then an arithmetic operand rejects it). The other four keep the named refusal honestly: `method_runtime_name_call` (an arm needs frozen?/freeze/hash/class), `socket_send_boxed_initialize` (socket send), the two `public_send` ones (poly / builtin receivers). Manifest delta is exactly those 5 programs (2,503 emitted / 6,656 refused); the 487-program `send`-named subset re-ran 39 PASS / 4 BUILDFAIL / 444 REFUSED with no PASS lost; the ledger gains `computed_send_name_dispatch` (`agree=153 refuse=17 diverge=0`). **HEAD expects PASS 2,371 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 96 / REFUSED 6,656** (2,503 emitted; the claim stays measured at `20261201-003930`, two emitter commits of drift). Note `2026-12-01-send-literal-name.md`.

*(previous)* **NEXT ITEM (done at n159): `class << obj; def m; ...; end; end` on a LOCAL/valued receiver — shipped as one REFUSED→PASS (the census bucket was a generic name for every singleton-class refusal; only one corpus program had a non-self receiver).**

*(previous)* **Status (iteration 14, phase n157): the immediate classes have no allocator, and a Bool has no `=~`** — **+1 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. `test_bool_nil_immediate_edges` (the one program n155 turned into a BUILDFAIL) emitted `Bool.new()`/`Bool.new()`/`Nil.new()` for `TrueClass.new`/`FalseClass.new`/`NilClass.new` and `true.!~(/x/)` where CRuby raises NoMethodError. A hand-patched emitted program with the four `raise NoMethodError.new(...)` lines plus the `NameError`/`NoMethodError` declarations was byte-identical to CRuby BEFORE any source changed, and the landed form reproduces that exactly. Two arms at the top of `cr_emit_call_special`: (a) `new` on a `ConstantReadNode` receiver named TrueClass/FalseClass/NilClass (with no program class of that name) evaluates every argument, then raises `undefined method 'new' for class <Name>` — keyed on the CONSTANT, because both boolean classes are spelled `Bool`; (b) `=~`/`!~` on a definite Bool receiver (a `true`/`false` literal, or the analyzer's BOOL kind, read once into `__spbN` so the message can name true/false at run time) evaluates the receiver and the operand, then raises `undefined method '=~' for true|false`; a program method of the name and a reopened TrueClass/FalseClass stand it down, and nil is excluded (NilClass defines both: `nil =~ /x/` is nil, `nil !~ /x/` is true). `g->rb_exc_no_method` declares the exception classes. Manifest delta is exactly ONE program (2,498 emitted unchanged), the target BUILDFAIL→**PASS** byte-identical to CRuby (12/12 lines); a 67-program subset (every `!~` user plus every `*clone*`/`*immediate*`/`*bool*` test) re-ran with that one transition and no PASS lost; the ledger gains `immediate_allocators_and_bool_match` (`agree=152 refuse=17 diverge=0`). **HEAD expects PASS 2,367 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 95 / REFUSED 6,661** (2,498 emitted; the claim stays measured at `20261201-003930`, one emitter commit of drift). Note `2026-12-01-immediate-allocators.md`.

*(previous)* **NEXT ITEM (done at n158): `send`/`public_send` with a LITERAL method name, rewritten to a direct call.**

*(previous)* **Status (iteration 13, phase n156): ADOPTION of driver run `20261201-003930`.** The baseline is re-baselined in place from the run's `results.txt` (9,159 rows, same keys, same order, 31 status changes: 24 REFUSED→PASS, 7 REFUSED→BUILDFAIL, 0 regressions), the 34 DIFF programs match the clean inventory, and the claim line now points at the run. HEAD equals it: **PASS 2,366 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 96 / REFUSED 6,661** (2,498 emitted). The NEXT item below (the immediate class allocators) is unchanged and is the next feature turn's work.

*(previous)* **Status: iteration 12 of the 2026-12-01 driver run landed phase n155 — Ruby's `Object#clone` on a builtin receiver** — **+1 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. Two measurements reshaped the item before any code landed. Adding "clone" to `cr_builtin_ok` and rebuilding gave **0 PASS** over the whole 62-program `.clone` bucket, and the census's one "sole obstacle" program (`test_hash_default_through_derived_hashes`) turned out to be multi-rung: its receiver is a `SpDefaultHash` (a wrapper whose `Object#dup` would share the inner Hash) and its emitted `SpDefaultHash(Int64, String)` block stores an Array (the parked boxed-container seam), so it stays REFUSED. Crystal's own copy IS Ruby's for the builtin receivers (probed: a Hash keeps its default BLOCK through `clone`, an Array/String copies, an immediate answers itself), so the landed surface is only the frozen bit and the `freeze:` flag: `cr_emit_builtin_clone` (after `cr_emit_object_copy`, which keeps nil and user objects) claims `clone` on the immediates (`Int`/`BigInt`/`Float`/`Symbol`/`Bool` — the receiver itself, or Ruby's exact `ArgumentError: can't unfreeze <Class>` for a literal `freeze: false`, a Bool needing a literal receiver to name TrueClass/FalseClass) and on an immutable String / Array / plain Hash (`(recv).dup`; an SpStr, a boxed value, a default-proc Hash and a nilable receiver keep the refusal). The frozen bit is answered STATICALLY at a direct `frozen?` read of a clone result (`cr_clone_node_flag`), exact because the emitter spelled the copy itself; `freeze: true` on a CONTAINER is claimed only when the program mutates no container at all (the new `cr_scan_container_mutation`, since a frozen copy mutated later would succeed where Ruby raises FrozenError), and a flagless clone only when the program has no `freeze` call. THE measured trap: answering the flag at every clone result regressed `test_data_dup_clone_frozen` PASS→DIFF (a Data stays frozen through `clone(freeze: false)`), so the static arm mirrors the emitter's own receiver gate and a user class falls through to the Data arm. Manifest delta is exactly TWO programs (2,496 → 2,498 emitted / 6,661 refused): `test_object_defaults_parity` REFUSED→**PASS** byte-identical to CRuby 4.0.9, and `test_bool_nil_immediate_edges` REFUSED→BUILDFAIL at its next, unrelated seam; the 62-program bucket re-ran with no other transition. Ledger gains `clone_freeze_flag_on_builtins` plus the refusal `clone(freeze: true) where a container is mutated` (`agree=151 refuse=17`). Gate green. **HEAD expects PASS 2,366 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 97 / REFUSED 6,661** (2,498 emitted; the claim stays measured at `20261130-193614`, now exactly **10 emitter commits** of drift — at the limit). Note `2026-12-01-object-clone-surface.md`. Run `20261201-003930` then confirmed it: 2,366 PASS and 2,498 emitted exactly as projected, with BUILDFAIL 96 (one lower than the projection — a projected REFUSED→BUILDFAIL stayed REFUSED) and both named programs in their projected states.

*(previous)* **NEXT ITEM: the immediate CLASS ALLOCATORS and `Bool#!~`, from `test_bool_nil_immediate_edges` (measured this turn: it is the one program n155 turned into a BUILDFAIL, and two small spelling arms close it).** Its emitted `TrueClass.new`/`FalseClass.new` both spell `Bool.new()` and its `NilClass.new` spells `Nil.new()`, where CRuby raises `NoMethodError` with the text `undefined method 'new' for class <TrueClass|FalseClass|NilClass>`; and `true !~ /x` currently emits `true` where CRuby raises `NoMethodError`. A hand-patched emitted `.cr` with those three allocators as `raise NoMethodError.new("undefined method 'new' for class …")` (plus a `NoMethodError` class) builds, and over the whole program the ONLY remaining line that differs from CRuby is the `!~` one, so the two arms together make it **+1 PASS**. Probe CRuby for each message first (the `.expected` file is the oracle and is never edited): the `NoMethodError` class must be emitted (its own `uses_*` gate), the arm must key on the CONSTANT's name (both `TrueClass` and `FalseClass` emit `Bool`), and a program-defined class of the same name or a `Class.new`-style dynamic receiver must keep its refusal. Measure the manifest delta and re-run the whole immediate/reflect family subset before landing; `test/*.expected` is the oracle.

Measured residuals from earlier turns that a future turn should NOT re-derive: ~~(a) the `sp_to_f_any` catch-all ... measure the delta before landing~~ — FIXED at n153 (the gate now lists `uses_to_f_any`; manifest delta 3 programs, no status move); ~~(b) an unannotated module method included by two classes ...~~ — FIXED at n154 (the include-aware callee resolution plus the static-nil trigger; the target is PASS); (c) a `Kernel.<name>` call inside an instance method `<name>` is emitted as the bare `<name>` and recurses (pre-existing); (d) Crystal's Object methods SHADOW a module's included method, so `gets`/`clone` in a top-level-included module cannot be made to win (measured at n155: no corpus program needs it); (e) `const_toplevel_include_colliding_leaf` needs the constant model (a module constant registered under its bare name), not a falsy-include rung; (f) the `Object#clone` dispositions measured at n155 that a future turn should NOT re-derive: n155's `clone` surface covers only builtin receivers; a `SpDefaultHash` clone/dup needs its own pair-copying helper (its `Object#dup` aliases the inner Hash), `Object#new`-shaped allocators on a builtin class are `test_issue_3033`'s separate rung, and the 15 non-sole `.clone` programs each carry a parked second seam (poly ivars, `extend`, `self.class`, a Hash `freeze`, `instance_variable_defined?`, `coerce`/`to_int`/`intern`, `__callee__`, OpenStruct, Proc); (g) `bsearch` mode detection needs the BLOCK's return kind (Ruby decides find-minimum vs find-ANY per call from the block's answers), and a block returning nil is Ruby's "false" for find-minimum. (h) n157's measured frontier: the BUILDFAIL tail is ALL parked or multi-seam (2-program `Hash(…)#[]=` cluster + 93 singletons), and the sole-obstacle name histogram of the 469-program `method 'X' is not in the Crystal subset` bucket is the parked value models (proc/method/Complex/class/ffi_func/define_method); the 38-sole `Crystal's Object has no such method` bucket is frozen? 16 / freeze 15 / send 7 / respond_to? 6 / public_send 2. `TrueClass.allocate` is `TypeError: allocator undefined for TrueClass` (not landed; no corpus program needs it).

*(previous)* **Status: iteration 9 of the 2026-11-30 driver run landed phase n152 — the safely-navigated push on a nil receiver** — **+1 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. `test_step_prelude_order`'s last line `n&.push(begin; $log << :begin; 2; end)` reached the boxed-store arm of `cr_emit_poly_call` BEFORE any safe-navigation test, so it emitted `n.tap { |__spz0| sp_store_any(__spz0, ...) }` and `sp_store_any` received a Nil (no overload accepts it). Ruby's `&.` answers nil and does NOT evaluate the argument when the receiver is nil (CRuby-probed), so the wrap now sits inside `try`: `.try { |__crsnN| __crsnN.tap { |__spzN| ... } }`, with the receiver read emitted `nil_ok = 1`; the lift arms (fresh literal / fresh builtin array) are non-nil and keep their spelling. Manifest delta is exactly TWO programs, both re-run: the target REFUSED→PASS byte-identical to CRuby 4.0.9 (all eleven printed lines) and `test_safe_nav_push_nil_array` holds BUILDFAIL at its next seam (`sp_store_any` over the corpus's element union). Gate green (build, refusal, manifest, inventory all ok; `agree=148`). A new ledger case `safe_nav_push_nil_receiver` pins it. **HEAD expects PASS 2,364 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 97 / REFUSED 6,662** (2,496 emitted of 9,159; the claim stays measured at `20261130-193614`, 7 emitter commits of drift). Note `2026-11-30-safe-nav-push-nil.md`.


*(previous)* **Status: iteration 3 of the 2026-11-30 driver run landed phase n146 — Ruby's `Time#min` and `Time#utc_offset` are Time accessors, renamed to Crystal's `minute`/`offset`** — **+2 PASS**, 0 regressions, 0 new DIFF, 0 inventory rows owed. `cr_translate_name` gains a zero-argument `min`→`minute` / `utc_offset|gmtoff|gmt_offset`→`offset` arm for a receiver the emitter PROVES is a Time (definite `TY_TIME`, a Time arithmetic result, or an element read of an all-Time literal), and the `{ TY_TIME, "min", ... }` row leaves `cr_missing_method`. Crystal 1.19.1 was probed first: `Time#minute` is the minute of the hour and `Time#offset` is an Int32 of whole seconds, so the two are the same rename shape. Manifest delta is exactly the five programs whose only refusal was this call (0 collateral): a targeted run goes 0 PASS / 5 REFUSED → **2 PASS / 3 BUILDFAIL** — `test_time_shift_typeerror` and `test_time_local_before_1900` REFUSED→**PASS** (byte-identical to CRuby 4.0.9), and `test_bundle_misc_c_33` (next seam `Time#wday`, then `isdst` and `Time.new(2026)`), `test_time_new_year_string` (`Time.new(String)`) and `test_time_min_poly_slot` (a union-member `min` on `(String | Time | Nil)`, the parked member-list dispatch) are recorded REFUSED→BUILDFAIL exposures. A new ledger case `time_min_is_the_minute` pins the rename. Gate green (`agree=142 refuse=16 diverge=0`; build, refusal, manifest, inventory all ok). **HEAD expects PASS 2,344 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 92 / REFUSED 6,687** (2,472 emitted of 9,159; the claim stays measured at `20261130-193614`, 1 emitter commit of drift). Note `2026-11-30-time-min-rung.md`.

*(previous)* **NEXT ITEM: re-run the sole-obstacle census (`SPINEL_CRYSTAL_WHYS=1` per program, scratch under `~/.cache`) before trusting any count — it is stale by n141–n146 — then take `Hash.new(default)` in VALUE position (the `__hash_new_default` synthesized helper) or `retry` (a control-flow lowering), whichever the fresh census still ranks highest** — the n140 census listed both at 11 sole obstacles. Measured residuals this turn that a future turn should NOT re-derive: Ruby's `Time#wday`/`#yday` are `day_of_week.value`/`day_of_year` (Crystal `day_of_week` is a `Time::DayOfWeek` ENUM, so `wday` needs `.value` and is an expression, not a rename), `Time#dst?`/`#isdst` have no Crystal accessor (the zone is reachable as `location.lookup(t).dst?`), and both `Time.new(2026)` (a single year) and `Time.new("2021")` (a String, with Ruby's per-shape ArgumentError texts) are separate constructor seams — so `bundle_misc_c_33` and `time_new_year_string` are multi-rung programs, not follow-ups.


*(previous)* **Status: iteration 2 of the 2026-11-30 driver run is the ADOPTION of run `20261130-193614` (phase n145)** — the driver's FULL run at HEAD `761ea48b2` (dirty=0) is re-baselined in place, its twelve transitions exactly phases n142–n144, 0 regressions; **HEAD equalled it at PASS 2,342 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 89 / REFUSED 6,692** (2,467 emitted of 9,159) and the FULL backstop was satisfied by that run.

*(the paragraphs below are the earlier live-block notes, kept as history; archived blocks are further down)*

*(previous)* **NEXT ITEM: Ruby's `Object#clone`** — 5 programs refuse SOLELY on `method 'clone' is not in the Crystal subset` (census taken this turn, so it is current): `test_dup_in_proc_declares_pool`, `test_dup_drops_singleton_methods`, `test_hash_default_through_derived_hashes`, `test_nil_object_dup_clone`, `test_object_dup_initialize_copy`. `dup` already translates and iteration 916's `SpFrz` identity registry is where clone's frozen-state copy belongs. Pieces, cheapest first, one per turn if they do not all fit: (a) the immediates — `nil`/`true`/`false`/Integer/Float/Symbol `clone` answers like `dup`, plus Ruby's `clone(freeze: false)` `ArgumentError`; (b) `Hash#clone` keeps the DEFAULT PROC (the `dup` path already models defaults through `sp_hash_default_set`); (c) `initialize_copy`, which Ruby calls for `dup` AND `clone` — check the `dup` path answers it too; (d) a receiver with a singleton class: Ruby's `clone` copies it, `dup` drops it — if that piece does not close, refuse `clone` on such a receiver BY NAME and land the rest. Probe CRuby for every answer first (`test/*.expected` is the oracle and is never edited).

*(previous)* **Status: iteration 115 landed phase n141 — Ruby's `rationalize`, the continued-fraction port of `rational.c`, plus `to_r` on a nilable/union receiver** — **+5 PASS**, 0 regressions, 0 new DIFF, 0 exposures: manifest delta exactly the 5 newly emitted programs (`issue_3224`, `float_to_r`, `float_rationalize_simplest`, `issue_3057`, `rationalize_epsilon_nil_boxed`), all REFUSED→**PASS** byte-identical to CRuby 4.0.9; 2,455 emitted / 6,704 refused of 9,159. Gate green (`agree=141 refuse=16 diverge=0`), `crystal_status.sh --check` PASS. **Ledger re-baselined this turn** from the loop-owned delta run `20261127-064315` (9,159 programs; `crystal_corpus_gate.sh`: 2,313 baselined PASS, **0 regressions**; inventory rc 0): HEAD is **measured** at **PASS 2,330 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 89 / REFUSED 6,704** — no longer an expectation. Its 21 transitions against `20261126-211001` are 17 REFUSED→PASS (the 5 here plus the 12 phases n136–n140 expected but no run had measured) and 4 REFUSED→BUILDFAIL exposures of those earlier rungs (`test_array_arg_through_sequence`, `test_respond_to_boxed_regexp`, `test_respond_to_poly`, `test_string_handle_assign_raise_gate`), none of which touches `rationalize`/`to_r`. The FULL backstop run is 147 h old against the 168 h limit — the driver owes one.

Status: iteration 114 landed **phase n140 — the block FORWARD, `def outer(&blk); inner(&blk); end`** (**+2 PASS**, 0 regressions, 0 new DIFF, 0 exposures: the manifest delta is exactly the 2 newly emitted programs, `test_block_forward_block_arg` and `test_anon_block_forward`, both REFUSED→**PASS** byte-identically; 2,450 emitted / 6,709 refused). n139 named the block parameter and refused the forward ON PURPOSE; the probes this turn showed why the forward needed its own rule — Crystal builds `def forward(&blk); inner(&blk); end` only when the FORWARDER carries the restriction too (unrestricted: "wrong number of block parameters (given 1, expected 0)"), so **Case B takes the type from the CALLEE** by running `cr_blkparam_rung` on it — resolved with `cr_callee_scope_of_node` under `g->cur_class = s->class_id`, because `cr_emit_method` sets `cur_class` only after the signature is out (the first version missed every in-class bare forward), requiring every forward site to agree and bounding the recursion at depth 3 so a forward cycle refuses. Soundness hinge: `cr_block_sites_pass` accepts a `&name` call site only when `comp_scope_of` proves the name IS the enclosing def's own block parameter AND that def's `cr_bp_reads` is a pure forward — a forwarder the rung does not claim is refused, so the program never emits, while a `&pr` over an ordinary Proc-holding local still refuses. `cr_bp_reads` records the forward call in `CrBpUse.fw` (instead of setting `valread`, which is what made BOTH defs of a pair refuse) and sets `odd` when a nested block re-declares the name; `cr_call_forwards_blkparam` keeps the builtin call arms off such a call (its target is a program method) and the generic tail appends `&name` INSIDE the parentheses, dropping the trailing block. A def that both `.call`s and forwards keeps the refusal (one restriction cannot serve both, and no corpus program asks), and so does a nilable block (`blk.nil?`, `blk&.call`) — Crystal rejects a default on a RESTRICTED block parameter, so that waits on the Proc value model, as does a forward into a builtin or into a def with optional parameters (no restriction to copy). The parser synthesizes the name `__anon_block` for Ruby 3.1's anonymous `&`, so `test/anon_block_forward.rb` rides the rung as a measured bonus, not the target. Gate green (`agree=141 refuse=16 diverge=0`). **HEAD reads PASS 2,325 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 89 / REFUSED 6,709** (next adoption confirms; the claim stays measured at `20261126-211001`, 5 emitter commits of drift; the FULL backstop is due ~2026-11-28, last full `20261121-030624`). Note `2026-11-27-block-forward-g-blk.md`. **NEXT ITEM — the Rational rung: `Float#to_r` and `Float#rationalize` / `Rational#rationalize(eps)`**, on the value model that ALREADY exists (`SpRational`, `sp_rat_make`, `uses_rational`, `TY_RATIONAL` → `SpRational`, the arithmetic arms and `sp_rat_step`): 5 programs refuse ONLY on `method 'rationalize' is not in the Crystal subset` — `test/float_to_r.rb` (the EXACT double→rational, routed through `def id(x) = x` so no fold applies), `test/float_rationalize_simplest.rb` (the SIMPLEST rational that round-trips, explicitly NOT the exact bit ratio: `0.1.rationalize` is `(1/10)`), `test/issue_3224.rb` (`rationalize(eps)` with Float and Rational epsilons), `test/issue_3057.rb` (`Rational#rationalize(eps)`) and `test/rationalize_epsilon_nil_boxed.rb` (a boxed mixed-array receiver; `nil.rationalize(anything)` answers `(0/1)` and still EVALUATES the epsilon). Measure first which algorithm buys which program: `to_r` is exact (frexp → mantissa·2^53 over 2^(53−exp), reduced — CRuby prints `0.1.to_r` as the 57-bit monster), `rationalize` with no epsilon is the continued-fraction simplest value in the round-trip neighbourhood, and with an epsilon the simplest within it — three algorithms, so do not write the second before the first is measured against the five. Alternatives, same or cheaper: `clone` (5 sole — `dup` plus Ruby's frozen bit plus `initialize_copy`, `nil.clone`, and `dup` dropping singleton methods, that last being the parked singleton model), `to_h` (4 sole: `test/issue_2890.rb`, `test/data_reopen_method.rb`, `test/struct_reopen_method.rb`, `test/nil_method_scalar_join.rb`) and the 2-program `String#center` (`test/bundle_string_a.rb`, `test/step_prelude_order.rb`) — a pure spelling rung, Crystal's String has no `center`. **The frontier census was RE-RUN this turn at the n140 tree** (9,159 programs, 2,450 emitted / 6,709 refused, **2,334 sole-obstacle**; per-program WHYS logs were in `/tmp/whys114/`, which does not survive): the sole buckets are `method 'X' not in the Crystal subset` **491** — but the names ARE the parked models (`proc` 41, `method` 39, `Complex` 25, `class` 24, `ffi_func` 18, `define_method` 10; only the ≤5-name tail is spelling gaps like the ones above), exception-catch mapping **194** (parked: per-class exception ancestry), poly/unknown ivar **159** (parked), pattern matching 79, lambda/proc 79 (n30 landed the LITERAL; the tail is the Proc value model), 64-bit overflow 64 (parked promote), class-body statement 62, immutable-String `<<` 59 (the mutable-String identity model), keyword-hash-in-positional 53, keyword/rest params 38, poly-union yielding method 37, multi-assign non-local target 34, class value 33. `a block parameter` still shows 13+50+45 sole under `(&blk)`/`(&b)`/`(&block)` — those are n140's parked shapes (mixed call+forward, nilable block, builtin target), NOT a fresh item. *(previous)* Iteration 113 landed **phase n139 — Ruby's named block parameter `def m(&blk)`** (**+6 PASS**, 0 regressions, 0 new DIFF, 0 exposures: the manifest delta is exactly the 6 newly emitted programs and all six PASS byte-identically). Probes, not prose, decided the design: Crystal ACCEPTS a restricted named block (`&blk : (Int64) -> _`), REJECTS a default on it (`| Int64 | Nil = nil` → "block parameter with restriction cannot have default value", so an optional block stays refused), and rejects a declared RETURN that disagrees with a call site — hence `_`. The parameter types come from the def's own body because the analyzer leaves `block.call(…)` UNTRANSLATED (a `CallNode` over a `BlockParamNode`), so `cr_blkparam_rung` reads the arity and each argument type through `cr_map_type` at the body's `.call` sites. THE measured trap: `s->yields` is NOT "the body yields" — the analyzer sets it when a *call site* hands the name a block — so claiming Crystal's anonymous `&` (iteration 107's route) broke 17 programs with `undefined local variable or method 'block'`; the gate therefore walks the BODY (no `yield`, no `block_given?`/`iterator?`, no `&blk` value use, no `proc` form, one arity across every site, a mappable argument type, at most one SpStr argument, no nested `def`). `g->cur_blkparam` then lets `cr_emit_call_special` emit `blk.call(x)` as `blk(x)`, in an arm placed BEFORE `cr_emit_poly_call`, which would otherwise route the `TY_PROC` receiver to the boxed `SpValue#call`. Over the whole 538-program `def …(&x)` family: PASS 10, REFUSED 527, BUILDFAIL 1 (already in the adopted baseline). **NEXT ITEM — the block FORWARD, `g(&blk)`** (26 of the 33-program `def …(&x)` bucket cite it as their other obstacle): Crystal spells a forward as `foo(a, &blk)` INSIDE the parentheses and no call-site path emits that — the emitter's block handling only ever appends `do … end` after the call — while Crystal's parser also rejects `g(&blk, 1)`, so Ruby's in-place argument order needs its own rule. Cheapest discriminating probe: `test/block_forward_self_call.rb` (`def inner(&block); …block.call("x")…; end` beside `def forward(n, &block); inner(&block); end`) — the def half now translates, the forward does not. Same size: `retry` (11 sole obstacles), `Hash.new(default)` in VALUE position (11 sole), Time's `localtime`/`utc` renames (7 and 4). The obstacle census is stale by n137–n139 (the emit side is now 2,448 emitted / 6,711 refused of 9,159), so re-run it before picking. *(previous)* Iteration 112 landed **phase n138 — `respond_to?` on a receiver the emitter spells as a UNION** (**+1 PASS**, 0 regressions, 0 new DIFF, 3 REFUSED→BUILDFAIL exposures). The census was re-run first (9,159 programs: 2,438 emitted / 6,721 refused, 2,125 sole-obstacle) and the `respond_to?` bucket held **12 programs whose ONLY obstacle is that call**; the blocker was NOT the name table — iterations 41–44 built it — but its PARAMETER TYPE: `sp_respond_any(v : SpValue, name)` cannot be called with a Crystal union (a mixed-literal element read, a union-pinned local), the n125 lesson that the fact must come from the EMITTED spelling and not the analyzer type. The runtime block now emits the generated `case` as `sp_respond_name(k : String, name : String)` plus two one-line overloads — the boxed `SpValue` one, and a GENERIC `(v, name : String)` that touches no member of its argument, only `sp_ruby_class_name(v)`, which is why it type-checks for any union — and the table gained the two kinds no named arm covered (`is_a?(Nil)` → NilClass's surface, `is_a?(Range)` → Range's). The new arm in `cr_emit_call_special` sits AFTER every existing `respond_to?` arm, so only a call that was refused can change; a computed name, a non-literal `include_all`, a program that owns `respond_to?`/`respond_to_missing?` (4 of the 12) and a `TY_UNKNOWN` receiver keep the refusal — the broadest gate (poly + unknown + union) was measured and turned a refused program into a WRONG answer. Two measurements shaped the gate: `test_object_new_singleton_reopened_object` shows a synthesized `def (h).m` singleton is not merely unrendered (the table answers the BASE class, so `p class_eval` prints `false` where Ruby prints `true`), and standing the fold down for such a program REGRESSED `test_singleton_parent_object_poly_dispatch` — with the fold off, its boxed `o.respond_to?(:show)` falls through to the generic `sp_box_send`, which raises `respond_to?() given 1 arguments, expected 0` at run time — so the stand-down applies only to the new arm and the base-class answer stays where it already applied. **Manifest delta 6 lines** (2,442 emitted / 6,717 refused): `test_range_respond_to_empty` REFUSED→**PASS**; `test_respond_to_poly` (`value.to_css`), `test_respond_to_boxed_regexp` (`re.match` on a `Regex` read out of a union) and `test_string_handle_assign_raise_gate` (`self.to_json(opts)`) REFUSED→BUILDFAIL at their own next seam — all the parked union-member dispatch; `test_singleton_parent_object_poly_dispatch` holds PASS. Gate green (`agree=141 refuse=16 diverge=0`). **HEAD reads PASS 2,317 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 89 / REFUSED 6,717** (next adoption confirms; claim stays measured at `20261126-211001`, 3 emitter commits of drift; note phase n137's line was one REFUSED low — 2,316+34+2+86+6,721 is 9,159). The 7 remaining `respond_to?` sole-obstacle programs stay refused on purpose: 4 define `respond_to?`/`respond_to_missing?` themselves, and the rest are class-object (`Klass.respond_to?`) or `TY_UNKNOWN` receivers. The 15-program `Enumerator` generator bucket stays parked: Crystal 1.19.1 here has **no `Enumerator` constant at all and no `require "enumerator"`**, so it is a runtime-class build (iterations 882/883 built the partial `Enumerator` the stored-pair shape uses), not a translation. *(previous)* Iteration 111 landed **phase n137 — `class << self` whose body is plain defs** (**+2 PASS**, 0 regressions, 0 new DIFF, 0 exposures). The census read the bucket first (171 programs mention `class <<`, **19 refuse on it as their ONLY obstacle**) and a C-backend probe disproved the "needs the singleton-class naming model" premise: the analyzer already attaches each `class << self; def m; end; end` def to the enclosing class as a **cmethod** (`sp_C_s_cls_method`, the same spelling `def self.m` gets), so this was an EMISSION gap — `cr_emit_class`'s body walk simply had no `NK_SingletonClassNode` branch, so the node fell into the class-body detach and Pass 2 refused it as a statement. `cr_sclass_self_defs` gates the arm on four facts: receiver `self` through parentheses, body a `StatementsNode` of ≥1 receiver-less `NK_DefNode`, every def's scope `is_cmethod` with `class_id` == this class, and the enclosing class NOT one the emitter reopens under a different Crystal name (`cr_cls_core_reopen_name`: `class Float` → `struct Float64`, a generic container, the module-form `Class`) — measured, a def written in `struct Float64` is NOT reachable as `Float.big?` ("undefined method 'big?' for Float.class") and `struct Float` reopens a SEPARATE type losing `Float::INFINITY`/`Float.new`, so `test_builtin_reopen_self_const` keeps its named refusal until the parked class-value rung. The branch emits each def through `cr_emit_method` and the singleton node emits nothing; `class << obj`/`class << Const`, `attr_*`, a visibility wrapper, a conditional def and a body statement in the singleton body keep the named refusal, so the other 17 bucket programs are untouched. **Manifest delta exactly 2** (2,438 emitted / 6,721 refused): `test_class_singleton_def` + `test_nested_module_singleton_name` REFUSED→**PASS** byte-identically. **HEAD reads PASS 2,316 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 86 / REFUSED 6,720** (next adoption confirms; claim stays measured at `20261126-211001`, 2 emitter commits of drift). One hazard hit and recorded: two concurrent `make` jobs left a `bin/spinel` whose emission did not match the committed source (a stale `codegen_crystal.o`), so all numbers were re-taken from one clean build — never start a second build before the first finishes. Note `2026-11-26-class-self-plain-defs.md`. *(previous)* Iteration 110 landed **phase n136 — `x ||= v` on only-bound locals** (**+1 PASS**, 0 regressions, 0 new DIFF, 1 REFUSED→BUILDFAIL exposure). `cr_orwrite_mode` classifies each `LocalVariableOrWriteNode`: native `x ||= v` (a real prior binding at the def level or an ancestor block), plain write (SOLE binding — Ruby reads nil exactly once at program order — and not under a `while`/`until`/`for`, `cr_in_loop_of_owner`), or named refusal (same-block/sibling-block bindings, RHS reads the local, RHS is a mutable SpStr). Bindings group by the nearest enclosing `DefNode`; mode 1 rides the `cr_orwrite_view` one-node view. **Ivar `||=` stays refused on purpose** — Ruby reads `@x` through a program-defined reader (`test_hash_or_write_getter_redirect`), so the 7 sole-`InstanceVariableOrWriteNode` programs need the reader-aware model, not this rung. Manifest delta exactly 2 (2,436 emitted / 6,723 refused): `test_nil_local_or_assign_empty_container_return` REFUSED→**PASS**; `test_array_arg_through_sequence` REFUSED→BUILDFAIL (next seam `sp_store_any` — the parked boxed-container model, no inventory row). **HEAD reads PASS 2,314 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 86 / REFUSED 6,722** (next adoption confirms; the claim stays measured at `20261126-211001`, 1 emitter commit of drift). *(previous)* Iteration 109 is the **ADOPTION** (phase n135) — the driver's delta run `20261126-211001` (taken at the n134 HEAD `5536b9ceb`, dirty=0, gate + inventory green) is adopted: `test/crystal_corpus_baseline.txt` re-baselined in place (12 status rows — ten PASS gains from iterations 129–134 plus the two named n134 exposures, 0 PASS regressions), the claim re-pointed at the run, and `.agent-loop/ADOPT` removed. **HEAD now equals the adopted run: PASS 2,313 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 85 / REFUSED 6,725.** The next item is the op-assign-or bucket below. *(previous)* Iteration 108 landed **phase n134 — `for ... in` lowers to the enclosing-scope loop** (**+6 PASS**, 0 regressions, 0 new DIFF, 2 REFUSED→BUILDFAIL exposures). It took the census's largest coherent SPELLING gap and landed it as a STATEMENT-position lowering: `cr_emit_for` (src/codegen_crystal.c, +274 lines with 7 helpers, `case NK_ForNode` in `cr_emit_stmt`) emits the collection's own `each` / `each_with_index` and **assigns** the loop variable — Ruby's `for` binds the ENCLOSING scope's local, not a block parameter — pre-declaring it (`nil`, or the collection's first literal element, Ruby's pre-loop value) only when the name is READ after the loop, nothing writes it before it, and `nameset_has(&g->locals, ...)` is false. Gate: a literal Array/Hash, a Range, or a READ whose analyzer type is Array/Hash/Range; a POLY/UNKNOWN collection and the VALUE position (Ruby answers the collection there — the parked self-returning-iterator model) keep named refusals. A `MultiTargetNode` goes through `cr_for_target_form`: index target over a Hash, Range or scalar-element collection; `sp_masgn_at` destructure over array elements with the target's arity, over unsizable-Array elements, or over a Hash pair — the nil-safe assertions only where the existing `cr_target_all_nil_safe` agrees; a mixed element or a splat in the target is refused by name. **Manifest delta exactly 8 programs** (2,434 emitted / 6,725 refused of 9,159) — the authoritative blast radius, which CORRECTS the census's nine names: seven of those refuse for other reasons now (`SPINEL_CRYSTAL_WHYS` shows no `for` reason) and `test_format_arg_rooting` / `test_scan_subject_held_by_array` already PASS. Six go REFUSED→**PASS** byte-identically (`for_index_other_writes`, `for_multi_index_over_range`, `for_over_paren_collection`, `for_var_two_element_types`, `attr`, `scan_subject_for_target`); `bundle_misc_c_35` (array literal `* String`) and `loop_value_break_classes` (parked nilable-receiver `map`) are honest exposures at their next seam. Ledger: the pinned `expect_refuse "a `for ... in` loop"` becomes TWO `expect_agree` cases (`for_in_binds_the_enclosing_local`, `for_in_multi_target_and_hash`), so the surface is asserted, not just un-pinned; gate green, `agree=141 refuse=16 diverge=0`. Four bugs the probes caught before landing are in the note — an earlier `for` and an in-block write both counted as "declaring" the name (Crystal binds both as block-locals), a one-name `MultiTargetNode` (`for x, in [[1, 2]]`) took the single-name path, the assertion was applied to an unsizable element (that regressed a baselined PASS), and a body-written target element left the widened type. Note `2026-11-26-for-in-lowering.md`.

*(previous)* Iteration 107 was MEASUREMENT-ONLY: it **disproved** the `%f`/`%e`/`%g` rounding rung's premise — CRuby resolves a float directive's last retained digit by NEITHER the exact binary value (that is Crystal's `sprintf`: 831 wrong of 126,909 rows) NOR the shortest round-trip decimal (13,564 of 150,588), and no hybrid beats 163 of 141,010; the residuals go BOTH ways (`%.1f` of 0.05 is `0.1`, of 0.45 is `0.4`) — that is Gay `dtoa` modes 2/3/4 with the `Bformat`/`aadj` bias. Parked in BLOCKERS with its unblock (port modes 2/3/4 into a gated `sp_fmt_float_ruby`); grids in `experiments/2026-11-26-ruby-float-directive-rounding-needs-dtoa.md`. It also re-ran the frontier census (per-program `SPINEL_CRYSTAL_WHYS=1` over all 9,159: 2,426 emitted / 6,733 refused, 2,127 sole-obstacle). **The census is stale by n134: re-run it before picking** — post-n134 the emit side is 2,434 / 6,725 and the `for` bucket is gone.

**Inventory: nothing is owed.** n134 adds no DIFF (six REFUSED→PASS, two REFUSED→BUILDFAIL), so the committed 34-row inventory still matches HEAD's projected DIFF set exactly and `crystal_diff_inventory.sh` passes. Nothing from earlier turns is owed either (the `setter-value` row iteration 104 left is VOID — that program is PASS at HEAD; `test_float_range_step_to_float` is **not a program in the tree** — `crystal_corpus.sh` answers REFUSED for a file it cannot read, the standing trap).

**~~Next item: `respond_to?`~~ (SUPERSEDED — n138 landed it, n139 followed with the named block parameter; see the NEXT ITEM above)** — 12 sole obstacles, the largest spelling bucket now that `class << self` plain-def bodies are closed (n137 took 2 of the 19 `class <<` programs; the other 17 are NOT this item: 8 are `class << self; attr_*` on a MODULE — module-singleton accessor dispatch, the parked boxed-dispatch family — 4 are `class << obj`/`class << Const`, and the rest are `attr_*`/visibility/constant/conditional bodies). Phases 41–44 already built the `respond_to?` machinery (the builtin-receiver census as data, Object's public surface, the per-class `sp_respond_any` tables, the CLASS-OBJECT twin with its measured completeness whitelist, and the plain-IO surface) — so measure first: `SPINEL_CRYSTAL_WHYS=1` per program over the bucket, read each WHOLE, and check which receiver kind each one's receiver is (a `class << self`-defined method is now a real cmethod, so some `respond_to?` refusals may have moved on their own). **Alternatives, in census order:** `retry` (11 sole), `Hash.new(default)` in value position (11 sole), Time `localtime`/`utc` renames (7 + 4 sole). **Re-run the frontier census before picking** — it is stale by n134/n136/n137 (emit side now 2,438 / 6,721). One measured follow-up from n136: `test_enum_ctor_receiver_root` top-level `wrong = nil` then `wrong ||= s` inside blocks still refuses — the same-block rule fires against the top-level binding; if a future turn revisits `||=`, the top-level (owner −1) block-binding case is the only local shape left, and `test_local_or_write_first_assign` (`while memo ||=`) is its deliberate counter-test. Two buckets that LOOK like work and are not: `Hash#key?` on a boxed value (10 sole — its own refusal comment at src/codegen_crystal.c:35987 records the measurement: 1 PASS for 8 programs that crash where CRuby answers), and `rescue NoMethodError` / `rescue TypeError` (96 + 47 sole — honest refusals until every builtin raise site carries Ruby's class; the parked class-value / exception-ancestry rung). BLOCKERS holds the parked rungs (class-value / virtual dispatch, the emitted-union member list, nil-extension writes, the boxed-container model, per-class exception ancestry, the `dtoa` float renderer). And the residue n137 leaves refused ON PURPOSE: `class << obj` / `class << Const`, `attr_*` and visibility macros in a singleton body, a conditional def or a body statement there, and any `class << self` def inside a reopened builtin (the class-value call site).

**Adoption done — HEAD equals the adopted run** `20261126-211001`: **PASS 2,313 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 85 / REFUSED 6,725**, claim measured there, drift reset to 0 emitter commits. The next feature turn picks the item below; the FULL backstop is due ~2026-11-28 (last full `20261121-030624`).

**Environment hazard, sixth occurrence:** the sandbox restored the tree mid-turn again — this turn it ate a DIFFERENT, fully measured item (a union-`each`/`to_proc` rung: manifest delta 2, subset PASS 3 / BUILDFAIL 1, gate green) and left the tree on this turn's earlier in-flight printf edit. Everything that matters survived only because it was re-measured after the restore. **Commit as soon as the gate is green**, and re-run `git diff --stat` + one subset before trusting any verdict. Two more measured traps: (a) `pgrep -f crystal_agent_gate` matches the DRIVER's own command line, which prints the whole handoff — never use it; (b) a long-running command that exceeds the tool timeout takes its background subshell with it — launch the gate with `setsid nohup … > /tmp/gate.log 2>&1 < /dev/null &`.

**Standing note from iteration 103 — read this before touching the ledger script:** iteration 102's `float_decimal_ceil_floor` case had been inserted **inside the `expect_agree` function body** of `scripts/crystal_difference_test.sh`, so the function recursed and the whole difference ledger died with a stack-overflow SIGSEGV, printing NOTHING (`rc=139`, `GATE FAIL: difference ledger`). Both that case and `math_domain_errors` now live in the `---- AGREE ----` list (~line 275+). Symptom to remember: a ledger leg that prints no case lines at all is a script-level crash, not a case failure — run it with `bash -x` to see the last traced line.

**Environment hazard measured this turn:** the sandbox rolled back /tmp AND
uncommitted tree edits TWICE mid-turn (once restoring a 5.5k-line uncommitted
drift that had never been compiled — the committed tree, not that drift, is the
truth). Commit src + the experiment note EARLY, and keep backups under
`.agent-loop/experiments/` (this turn: `n127-helper.cr`, `n127-gen_probe.py`,
`n127-grid_Rb.rb`, `n127-codegen-backup.c`).

**Standing rule, re-confirmed thirteen times: re-emit and `crystal build` a
BUILDFAIL row at HEAD before treating it as work.** The adopted run's verdict is
a cache entry, not a measurement of the current tree. Iteration 99 rebuilt ALL
84 rows (`/tmp/screen99`, ~80 s): all 84 are still live, the largest first-error
cluster is still ONE 2-program pair (`Hash(…)#[]=` value kind SpStr — the parked
mutable-String-identity family) and the other 82 are singletons. A turn should
budget for FINDING a live error, not for fixing a cluster. The cheap rebuild:
`awk '$1=="BUILDFAIL"{print $2}' <run>/results.txt | sed 's/^test_/test\//;
s/$/.rb/' > /tmp/subset.txt` then `bash scripts/crystal_corpus.sh /tmp/subset.txt
/tmp/screen 16` and `bash scripts/crystal_buildfail_survey.sh /tmp/screen`.
**Type the list from that file, never from memory**: `crystal_corpus.sh` reports
REFUSED for a file it cannot read, which reads as a batch of false sibling
regressions. The manifest delta is the authoritative sibling measurement.

**Item A: the M3 frontier, 85 live BUILDFAIL rows (one 2-program pair + 83
singletons).** Take a SPELLING gap; a value-model gap is parked, not forced.
1. **Re-screen before choosing** (the command above) and read the survey's
   biggest first-error cluster yourself — cluster keys like `#[]=` key kind and
   `Array(SpValue)` store are the parked model, so skim past them for a builtin
   method that simply does not exist in Crystal, a wrong arity, or a missing
   error. **Read the whole program before sizing it: the survey's FIRST error
   understates badly.** Iterations 95, 97 and 99 hand-patched rows the survey
   made look like one-liners; each was two or three independent seams.
2. If the screen yields only value-model rows, land a **measured
   latent-divergence rung** — the pattern n120/n121/n122/n124/n125 used (a probe
   byte-identical to CRuby, a manifest delta you can name, a zero-or-small corpus
   move, the residual seam written down, and where possible a new `expect_agree`
   ledger case so it cannot regress silently). The next candidate must be probed
   fresh, and the surfaces n125 already probed clean are listed in its note.
   The n124 residual is measured but is NOT a quick pick: `u.split(sep) { }`
   where `sep` is a union value leaves the special arms, yields the pieces
   correctly and answers **nil** where Ruby answers the receiver; its right
   translation also has to raise Ruby's `TypeError` for a non-String separator,
   so it belongs with the parked coercion/union-member model.

Triage done at iterations 99–100 that the next turn should NOT repeat:
the exception-constructor candidate (`test_exception_bare_new_in_class_method`)
was BUILT and measured at iteration 100 — 0 PASS, and the target lands on two
parked rungs (Errno's strerror text, Ruby's builtin-exception ancestry for
`is_a?`) — so it is in BLOCKERS with its diff kept verbatim; do not re-derive it.
`test_hash_block_valued_next` + `test_merge_block_value_setup_per_pair` — the
`update`→`merge!` rename works per site but both then fail inside Crystal's
`hash.cr` (`yield expected to be SpValue, not (Int64 | SpValue)`), because
`sp_hash_merge_any`'s `forall K` cannot unify `Hash(SpValue, SpValue)` with
`Hash(Symbol, Int64)`: three pieces, not one. `test_const_alias_class_case_when`
— after deduping the duplicate `when`, `undefined constant Shop::Money` (the
constant-alias naming rung). `test_poly_blockless_map_enum` — 4–6 seams, and the
blockless-select arm misses the analyzer's `(__enum_src_N = recv; …select())`
wrap. `test_fallback_block_argument` — needs Proc/lambda VALUES as block
arguments. And the histogram's biggest coherent family: `rescue NoMethodError`
(64 sole obstacles) + `rescue TypeError` (34) + `rescue NameError` (10) is ONE
rung — a `rescue` operand that is not a program class must lower to a run-time
class-name test on the rescued exception, not a Crystal type test — which is a
value-model piece, sized here so nobody picks it as a one-liner.

Do NOT re-pick: `test_ruby_version_value` (deliberate oracle drift, iteration
782), `test_scan_subject_yield_in_block` and `test_scan_subject_coerce_in_block`
(parked), `test_int_step_blockless_enumerator` (needs an `SpIntEnum` value
model), `test_float_range_index_boxed` (parked), `test_array_fill_*` (done),
`test_range_overlap_array_flatten_depth` / `Array#flatten(depth)` (parked),
`test_hash_store_boxed_returns` / `test_hash_one_class_values_param` /
`test_poly_aset_bool_into_typed_int` / `test_regexp_hash_flags` /
`test_issue_3187` (boxed-container / `SpValue::Raw` value model, measured at
iteration 92), `test_string_range_overlap_bsearch` (needs TWO rungs: see (c)
below), and the programs measured to be multi-seam:
`test_struct_class_aref_arity_guard_scope` (Struct `[]`-with-no-`new` + a
zero-argument `String#[]` `ArgumentError` + the `sp_poly_hash_index` String-key
overload), `test_harness_batch_2453_2456` (`Time - (String | Time)` needs a
Float-answering union helper AND a `(Time | Float64)` arm in `sp_to_i_any`),
`test_poly_operator_param_held_classes` (a three-form union-operator program:
`1 + q`, `q + 1`, and a `Money | String` `==`),
`test_combination_each_spread_value` (the union receiver plus nine
block-parameter spread shapes — the parked union-member rung),
`test_yield_receiver_builtin_array_hash_string_more_shared` (one call site per
method: 15 builtin names on a `yield`-bound receiver),
`test_hash_chunk_pair_params` (ten block-parameter spread shapes over a poly
Hash), `test_object_array_walk_param` (a nil-tolerant `[]?` must not be emitted
for a user class that only defines `[]`, and a valued-`break` iterator result is
nilable at its use), and the three neighbours n123 measured around its own rung:
`test_int_step_rational` (`Int64#+ … not SpRational` — `SpRational` has no
arithmetic yet), `test_hash_block_local_scope_and_singleton_loop` (`e1.rewind`
on a stored lazy iterator value — needs the rewind surface, not a
materialization).

**Item B, if A stalls:** the union-receiver builtin-method family — a failing
emitted `.cr` whose error names `for (… | …)` on a builtin method has a known
translation (one `is_a?` test per call, receiver and arguments bound once, the
else arm re-emitting today's spelling). `print`/`puts`/`close`/`sync=` have it
from phases 655, 829 and 903; `write` joined at n113; `split` gained the
nilable-parameter receiver at n116; n125's `to_f` scan reaches the union through
`sp_to_f_any`'s delegating overloads (the pattern: extend the arm's "is the
receiver unionish" predicate with the fact about the EMITTED spelling, which the
analyzer type does not carry). Note (b) from iteration 88: an untyped catch-all
OVERLOAD whose body touches a member the union lacks will not compile.

**Item C: parked** (do not re-measure without its named unblock):
`test_step_boxed_nil_limit_endless` (endless `step` + the `sp_each_slice_enum`
`.to_a` TIMEOUT), `freeze`/`frozen?` on a POLY/union receiver,
`test_srange_step_enum_roots`, `test_cls_fact_hash_new_default`, the
`to be String, not SpStr` pair, iteration 81's two-rung pair,
`test_array_concat_boxed_into_nilable_number` (callee-parameter widening),
`test_tail_iter_receiver_more` — **DIFF at HEAD and inventoried
`nil-extension`/`structural`; its last line is the gap store behind a
method-return alias: `sp_nilable` copies and `@rows : Array(Int64)` cannot hold
the pad** — and the long-standing value-model rungs (class values, the
emitted-union MEMBER LIST, the nil-extension element model, the masgn index-store
lowering, boxed containers, `Hash#update`/`merge!` with a conflict block) — see
`.agent-loop/BLOCKERS.md`.

**Measured — do not re-derive it.**
(a) `SpStr`'s three OTHER `[]=` overloads (integer index, index+count, pattern)
    do not take a Range and are unaffected by the nil-bound crash; only the
    `[]=(r : Range, v)` form had it. Ruby's `9..` store raises
    `RangeError: 9.. out of range` where that helper clamps — no corpus program
    writes an index past the end, so it is recorded, not fixed.
(b) A value-position self-return wrap must ALSO test the receiver's STATIC type:
    `cr_array_literal_length` reads through a mixed-literal element select, so it
    is NOT a type proof — n122's first version accepted the
    `(Array(Int64) | Int64)` receiver of `b = [[3, 1, 2], 1][0]` and only renamed
    the error. Use `ty_is_array(comp_ntype(g->c, recv))`.
(c) `Range#bsearch` on a non-numeric range must raise Ruby's `TypeError: can't
    do binary search for String` (a beginless range names `NilClass`); the
    emitter has the numeric arms only. `test/string_range_overlap_bsearch` needs
    that PLUS the union dispatch, so it is a two-rung program — measured, left.
(d) A block form that must answer its receiver needs the SUBJECT bound once
    (`__spsbN`), and a block that can `break` must be excluded: Ruby answers the
    break value, Crystal's `each` block `break` yields it from the call.
    `cr_node_has_kind(g->nt, block, NK_BreakNode, 0)` is the gate n121 used.
(e) The **manifest delta is the authoritative blast radius**: an arm change that
    moves 92 hashes needs exactly those 92 programs re-measured (the corpus cache
    keys on the emitted `.cr` plus its source). A family subset run is
    confirmation, not evidence.
(f) `sp_nilable` and `sp_arr_gap_store` are NOT identity-preserving: any rung
    that walks a Ruby alias must keep the receiver object, and the slot it reads
    back must be `T?` (the measured `test_tail_iter_receiver_more`).
(g) Crystal's **compile-time float literal** and its run-time `to_f64` can
    disagree: the literal `1e-323` renders `9.99988867182683e-323` while
    `"1e-323".to_f64` answers `1.0e-323` (CRuby's answer). A float-parse probe
    must go through a STRING, or it measures the wrong path.

**Gate launch:** `scripts/crystal_agent_gate.sh` takes ONLY `--fast` — a
`--jobs N` argument makes it print usage and exit 0-ish, so the "gate" you
thought was running never ran. Launch it as `setsid nohup bash
scripts/crystal_agent_gate.sh > /tmp/gate.log 2>&1 &` (top-level `/tmp`, not
`/tmp/opencode`, whose session file can be deleted mid-run and can also hold a
PREVIOUS session's lines) and watch that log's own `ok:` lines and `GATE: green`,
never `pgrep -f crystal_agent_gate` (it matches the driver's own command line).
The full gate takes ~7 minutes and re-checks the manifest, so regenerate the
manifest BEFORE launching it, or the manifest leg fails. The gate does NOT run
`crystal_status.sh --check` — run that yourself after editing `STATE.md`.

**The working tree is restored to HEAD mid-turn at random** (it happened at
iterations 92, 93 and 94 — at 94 after `make`, a subset run and a GREEN GATE had
all finished, leaving `git status` clean and nothing committed). The only
protection that works is the note: write
`.agent-loop/experiments/<date>-<slug>.md` with the EXACT diff text (old and new)
as the FIRST write of the turn, before touching a source file, and run `git diff
--stat` immediately before every `make` and before trusting any verdict.

## History (per-iteration log, newest first)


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

# Loop state

claim: pass=2247 diff=32 exitdiff=2 buildfail=92 refused=6786 measured=20261124-202359

Last updated: 2026-11-24 (**iteration 53 -- phase n84, a parenthesised binding in

a CONTROL PREDICATE, and an anchored regexp literal's dotall turned back off:
+6 PASS, 0 exposures, 0 regressions; gate green agree=132 refuse=17 diverge=0,
manifest ok for 9,159 at 2,379 emitted / 6,780 refused, inventory 32 rows.** The
census that chose the item re-emitted the whole corpus with
`SPINEL_CRYSTAL_WHYS=1` and aggregated each program's DISTINCT reason set: 2,143
programs have exactly ONE obstacle, 10 of them `LocalVariableWriteNode` -- and
iteration 51's table of those ten named programs that DO NOT EXIST (the same
holds for nine of iteration 49's leftover-splat names). Four real ones bind
inside `if (m = line.match(re))`, one in a ternary, and one more in an `if` whose
binding also clears a second `<<` refusal, because the value-position arm
registers the local and the append that follows then sees a mutable String. All
six were refused by the value-position arm's SHAPE GATE alone, not by the parked
nil-extension model, so `IfNode` is admitted there (`if`/`elsif`/ternary; `unless`
is `UnlessNode` and stays refused, unmeasured). Measured with the gate ALONE those
six were 2 PASS / 3 DIFF / 1 EXITDIFF, and the three DIFFs were one line each:
`/^(\w+) (.+)$/m` captured `"Times\n"` where Ruby captures `"Times"`, because
phase n609's appended Crystal `m` -- needed for the LINE anchors PCRE2 leaves off
-- is Ruby's `/m`, i.e. DOTALL as well (probed: `"a\nb".match(/^b/).nil?` is false
in Ruby, true in Crystal). An anchored literal Ruby did not give `/m` now emits
`/(?-s)<pat>/m` -- MULTILINE on, dotall off -- probed against CRuby over the
anchored battery (`$`, `^`, `//`, `/b*/`, `/\b/`, `scan(/^\w/)`,
`scan(/^(\w+) (\d+)$/)`). Manifest delta is 16 rows: 6 new emissions plus 9 hash
changes, every one an emitted program with an anchored literal; all 15 changed
programs ran through the corpus harness and ALL 15 PASS, the 9 baselined PASSes
holding, so HEAD reads **2,253 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 92 /
REFUSED 6,780** with no new DIFF and no exposure. The two sibling shapes were
measured and left named: `(v = @cells[addr]) && v / 2.0` builds but truncates at
the boxed if arm (`test_if_arm_boxes_nullable_number`), and
`while (l = ARGF.gets)` emits `while ((l = ARGF.gets().not_nil!))` and dies on the
assertion (`test_argf_line_with_nul`) -- the nil-use model, not the binding.
Census, probes and the wrong-names finding:
`.agent-loop/experiments/2026-11-24-predicate-binding-and-anchor-dotall.md`.)

Last updated: 2026-11-24 (**iteration 52 -- ADOPTION of corpus run
`20261124-202359`, no emitter change.** The loop-owned delta (prev
`20261124-052001`, 42 programs re-measured, 9,117 reused, Crystal 1.19.1 /
ruby 4.0.9) reads **2,247 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 92 / REFUSED
6,786** -- exactly the HEAD the n73-n83 notes predicted.
`test/crystal_corpus_baseline.txt` is re-baselined IN PLACE from its
`results.txt`: same 9,159 keys in
the same order, **35** status rows changed, all of them starting at `REFUSED`
(21 -> PASS, 9 -> BUILDFAIL, 5 -> DIFF), so `crystal-corpus-gate: PASS (2247 PASS
baselined, 0 regressions)` and the 21 gains attribute exactly to n73 x3, n74 x4,
n76 x2, n77 x1, n78 x2, n79 x4, n81 x1, n82 x1, n83 x3. Five inventory rows were
added AFTER measuring each cause in the run's own `logs/` (never from the test
name): `test_each_params_literal_empty_row` (`nil-extension` -- `each` takes the
nil-answering `sp_masgn_at`, `reverse_each` emits Crystal's `a, b = row` and dies
`IndexError` on an empty row), `test_int_float_exact_compare` (`float-math` --
the Int64 is rounded to a double before comparing with a Float64),
`test_issue_3148` (`boxed-slot` -- `Array(SpValue)` holds `sp_box(obj)`, so the
object and its own boxed read no longer compare equal), `test_srange_step_inspect`
and `test_tap_param_unread_slot` (both `enumerator-value` -- Crystal's
`Range::StepIterator` / `Iterator::MapIterator` values, where Ruby answers an
`Enumerator` and an eager Array). The handoff's sixth candidate
`test_each_params_literal_boxed_row` DOES NOT EXIST (no test file, no key, no
log), so no row was created for it. The inventory closes at **32 rows: 0 fixable,
26 structural, 6 environmental**; gate green (agree=132 refuse=17 diverge=0,
manifest ok for 9,159 at 2,373 emitted / 6,786 refused). HEAD equals the adopted
run; `.agent-loop/ADOPT` is removed. Set arithmetic and the five measured causes:
`.agent-loop/experiments/2026-11-24-adoption-20261124-202359.md`.)

Last updated: 2026-11-24 (**iteration 51 -- phase n83, the analyzer's lowered
`x = (x = E).tap {}` binding is peeled back to `E` (+3 PASS, 1 exposure, 0
regressions, gate green: agree=132 refuse=17 diverge=0, inventory 27 rows,
manifest ok for 9,159 at 2,373 emitted / 6,786 refused, delta exactly four
programs). Four of the 14 programs whose ONLY obstacle was
`LocalVariableWriteNode` were refused for the ANALYZER's sake, not Ruby's:
`desugar_tap_value_write_at` (`src/analyze.c`) rewrites `x = "a".tap { |s| s <<
"b" }` as `x = (x = "a").tap { |s| s << "b" }` so CRuby's answer (the receiver,
mutated) and the block's target are one object, and Crystal refuses that text --
`can't use variable name 'x' inside assignment to variable 'x'` (probed, 1.21).
The emitter-only undo: `cr_tap_lowered_receiver` peels the parentheses when the
node is exactly the `receiver` of a block-bearing, argument-free, non-safe-nav
`tap`; its parent is a `LocalVariableWriteNode` for the SAME local; and
`cr_subtree_names_local` finds that name in neither the block subtree nor the
value subtree (so re-evaluating the value is unobservable -- Crystal needs no
handle sharing, `SpStr` being a Reference). The parentheses stay, so precedence
is untouched for a `begin` chain or `s + "!"`. `test_issue_3140`,
`test_tap_then_expr` and `test_tap_then_tail_value` go REFUSED->PASS
byte-identically; `test_tap_param_unread_slot` goes REFUSED->DIFF because
`{a: 1, b: 2}.each_with_index.map { }` is Crystal's lazy `Iterator::MapIterator`
(size 0) where Ruby's `map` is eager (3) -- the two eager-`map` spellings were
measured and REJECTED (the enum-passthrough `.to_a` re-emits 360 programs and
touches a baselined PASS whose first error is a different seam; the narrow
blockless-`each_with_index` form would not re-run the PASS that reads exactly
that shape), so the parked enumerator-VALUE model stays the durable answer and
that row is OWED at the next adoption. The other ten LVW programs are other
parked gaps: seven bind in an `if`/`while` predicate and need the nil-extension
write model or the `&&`/`||` binding flow, two embed the binding in a Range
endpoint, three bind an op-assign through safe navigation, one writes in an
`until` condition. See
`.agent-loop/experiments/2026-11-24-tap-lowered-binding.md`. HEAD reads **2,247
PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 92 / REFUSED 6,786** for the next run to
confirm.)

Last updated: 2026-11-24 (**iteration 49 -- phase n82, a call-argument SPLAT is
spliced when its elements and the callee's arity are both static (+1 PASS, 0
regressions, gate green: agree=132 refuse=17 diverge=0, inventory 27 rows,
manifest ok for 9,159 at 2,369 emitted / 6,790 refused, delta exactly two
programs). `f(*a)` was refused outright as `SplatNode` in call-argument
position; 16 programs name it as their ONLY obstacle. Crystal's splat is
TUPLE-only -- `arr.push(*values)` fails with "argument to splat must be a tuple,
not Array(String)" -- so `*expr` is never the emitted spelling: the elements are
SPLICED into the argument list, which is what Ruby does. `cr_call_args_spliced`
splices only when both sides are static: the splatted expression is an array
literal, or a local whose SINGLE write is one (`.freeze` looked through, no
mutator name touches it -- `cr_read_container_mutated` -- and the read is not
maybe-missing); every element is a pure read or literal (`cr_splat_elem_pure`,
so a hole-free element list and no reorderable side effect); no keyword or block
argument sits beside it; and the callee is a resolved positional user method
whose arity the list satisfies (`required <= n <= nparams`, ANY default parameter
keeps the refusal -- Crystal defaults are not modelled) or a definite Array/Hash
receiver Crystal spells variadic (`push`/`unshift`/`concat`/`insert`/`values_at`,
`merge`/`merge!`/`update`/`except`/`slice` -- `cr_splat_variadic_call`, and the
new `cr_name_mutates_container` table is the mutator-name set the guard asks,
`<<`/`push`/`append`/`concat`/`insert`/`prepend`/`unshift`/`store`/`[]=` and the
bang/pred forms). `f(*a, b)` stays refused:
the pre-splice count cannot answer Ruby's arity, and only the analyzer's
`expand_static_splat_args` models arity for a builtin, which is why
`zip`/`product`/`max`/`min`/`fill`/`sample`/`splat`/`p`/`print`/`puts` need no
emitter arm. Rungs measured and left refused for want of another model -- the
top-level `def` callee cannot be resolved to a scope (the callees `app`, `show`,
`add3`, `join2` across 5 programs, the largest exposure group; `opt` additionally
has a default parameter), `Klass.new(*list)`
(arity lives in `initialize`), a keyword-hash element in the list, `when *list`,
and `printf`/`File.join`/block-parameter callees. `test_values_at_splat`
REFUSED->PASS byte-identical. `test_splat_into_fixed_arity_builtin`
REFUSED->BUILDFAIL and is PROVEN pre-existing: hand-unspelling its splats
(`/tmp/opencode/n49/unspliced.rb`) emits the identical `sp_str_insert` error --
`String#insert(i, "x")` on a literal is the immutable-String mutation rung, not
this rung.)

Last updated: 2026-11-24 (**iteration 48 -- phase n81, `Range#overlap?(other)`
is claimed as Ruby's later-begin test (+1 PASS, 0 regressions, gate green:
agree=132 refuse=17 diverge=0, inventory 27 rows, manifest ok for 9,159 at 2,367
emitted / 6,792 refused, delta exactly four programs). Four programs named
`overlap?` as their ONLY obstacle; n80's rule (range.c's endpoint AND) is
DISPROVED by probe -- an endpoint inside the other range is neither necessary
(`(0..5).overlap?(-3..10)`) nor the pair CRuby applies once exclusivity enters
(200 mismatches / 3,136 pairs). CRuby takes the LATER BEGIN and asks each range
whether it reaches it; a nil begin is -inf for that max but two BEGINLESS ranges
still compare their ENDS, and an incomparable compare answers `false`, never
raising -- which Ruby 4.0 can rely on because `Range.new(0, "a")` itself raises
`bad value for range`. 0 mismatches over 52,488 constructed pairs
(`/tmp/opencode/n49/formula8.rb` mirrors the emitted helper). Runtime, not a
fold: `sp_range_overlap` with `sp_ov_empty` / `sp_ov_reaches` / `sp_ov_from` in
the `uses_cover_any` gated prelude over `sp_cmp_may`, claimed on Range /
String-range / Float-range / poly / unknown receivers and standing down when the
program defines `overlap?`; a non-Range argument raises Ruby's `TypeError: wrong
argument type Integer (expected Range)` (`class TypeError` joins the block), a
non-Range receiver Ruby's `NoMethodError`. A live bug came out of measurement,
not reading: the first `sp_ov_reaches` folded equality into `c < 0 || !excl` and
so reached a point ABOVE an inclusive end (2 of 19 lines wrong).
`test_range_overlap_empty_boxed` REFUSED->PASS byte-identical;
`test_range_overlap_array_flatten_depth` REFUSED->BUILDFAIL on `Array#flatten(1)`
(Crystal's `flatten` takes no depth); `test_string_range_overlap_bsearch`
REFUSED->BUILDFAIL inside `range/bsearch.cr` (`from + ((to - from) >> 1)` will
not compile for a String range); `test_int_float_exact_compare` REFUSED->**DIFF**
building and diverging from line 1 on the parked exact Int-vs-Float compare
family -- its `float-math`/structural inventory row is OWED at the next adoption
(the inventory script FAILS on a row whose program is not yet DIFF in the newest
ledger, so it cannot be added early). The stale `expect_refuse "Range#overlap?"`
pin is removed from `scripts/crystal_reject_test.sh` and the rule is pinned as
`expect_agree range_overlap`.)

Last updated: 2026-11-24 (**iteration 47 -- phase n79, a proc/lambda literal
called where it stands is claimed from the `.call` written on it (+4 PASS, 0
regressions, gate green: agree=131 refuse=17 diverge=0, inventory 27 rows,
manifest ok for 9,159 at 2,363 emitted / 6,796 refused, delta exactly four
programs). The assigned item was the proc gate's remaining shapes; a temporary
`SPINEL_PROC_TRACE` census inside `cr_scan_proc_literals` (deleted before
commit) named the stage that refuses every literal in the 682 proc-mentioning
programs -- sites: `nobinding` 1497, `params` 485, `lit` 239, `claimed` 222,
`mutates` 38; read-call names `call` 319, `===` 12, `parameters` 11, `curry` 9,
`to_proc` 8, `>>` 7, `arity` 6 -- and that census REJECTED the driver's four
named shapes as one rung: `|*a, b|`, `|a, k: 1|`, `&proc { }`, `pr.class` and
`pr.(4)` all need Ruby's Proc VALUE (saturation, keyword parameters,
`&`-passing, introspection), and the largest single stage -- **326 sites in 181
programs whose block has a PLAIN parameter list** -- fails because a parameter's
type is unmappable, the boxed-argument case, not a gate the emitter can widen.
The rung that paid is the one the gate refused only for want of a binding:
`->(x) { x * 2 }.call(21)`, `proc { }.()`. Ruby builds the Proc and calls it in
one step, so that `.call` is the only site the parameters are ever bound from,
and each question `cr_proc_local_uses_ok` asks of a local's reads is answerable
of that single node: `cr_scan_proc_literals` now claims a literal with no write
node when its parent is a `call` whose receiver is the literal (no block, no
safe-nav, not inside the block), the call passes the literal's own arity, no
argument hands the mutable String handle, and the body mutates nothing it
captures; `cr_proc_param_spell` spells an analyzer-untied parameter for `wid < 0`
from that one site's argument type and `cr_proc_params` no longer demands
`wid >= 0` to ask. Stored, passed, curried, introspected or second-arity Procs,
and a captured mutable String the body appends to, keep their named refusal --
`string_hash_literal_captured` and `string_yield_captured_param` are the
shared-handle rung, and the seven programs whose bound local's `.call` sites
disagree (`rescue_binding_captured_local`, `int_unbox_nil_ops`,
`int_unbox_nil_sentinel`, `poly_receiver_cmethod_arity_unbound`,
`string_handle_nil_local_tap`, `inlined_param_cell_binding`,
`yield_method_printer_beside_appender`) fail the binding path's one-write /
one-arity arms, which are Ruby's real Proc-value shapes.
**4 REFUSED->PASS** (`index_opassign_value_prelude_rhs`, `lambda_nested_emit`,
`proc_float_return`, `rescue_bind_in_lambda_proc_body`), all four byte-identical
to CRuby, and because the manifest names ONLY those four, every other program's
emitted Crystal is byte-identical -- the delta is the whole blast radius. Trap
for the next census: `sole.tsv` keys on the FIRST obstacle, so its 11-program
candidate list yielded 1 program while the manifest delta named 4 -- three of
them filed under other constructs. `test/proc_call_wide_args` (the
70-parameter crash canary) stays a clean refusal, and the whole-corpus signal
sweep is silent.)

Last updated: 2026-11-24 (**iteration 45 -- phase n77, an ENV store ANSWERS its
argument and carries the mutable-String handle through the binding (+1 PASS, 0
regressions, gate green: agree=131 refuse=17 diverge=0, inventory 27 rows, manifest
ok for 9,159 at 2,349 emitted / 6,810 refused). `test/env_store_key_operand` binds
`r = ENV.store(val, val)` over `val = +"k"` and then appends to `r`. The `## NEXT`
note that blamed `sp_hash_store_any(ENV, ...)`'s key kind was STALE: the program
refused on `store` (Crystal's `ENV` has no `store` at all) and `[]=` was already
its own route. Both spellings now emit the gated `sp_env_store(key, value)`, which
converts key and value with `sp_env_str` -- CRuby measured: the store ANSWERS its
argument object (`r.equal?(v) #=> true`) while `ENV[k]` READS a converted copy, so
the handle belongs to the binding and never to the environment -- keeps Ruby's
delete-on-nil arm and Ruby's `no implicit conversion of X into String` (through
`SpNamedError`), and answers the value; `cr_value_is_spstr` gained the
`store`-at-a-hash-receiver arm beside the existing `[]=` one. `sp_hash_store_any(ENV,
...)` stays the spelling when the value cannot hold the handle
(`cr_value_or_scan_is_spstr`), so the two baselined ENV PASSes keep their exact
emission; `store` is claimed unconditionally because the old form could not compile.
The pre-emission SCAN was deliberately NOT widened (it decides every `String#dup`
and mutator route program-wide, a whole-corpus risk for no gain here). ENV reads and
`ENV.delete` keys gained the same `sp_env_str` conversion (`cr_env_key_needs_conv`);
a read is never claimed as the buffer because Ruby hands out a copy (measured).
Manifest delta EXACTLY one row, the target; 4 ENV-store programs + 12 mutable-String
and ENV canaries give PASS 12 / REFUSED 4, the target the only status move and
byte-identical to CRuby. HEAD reads **2,236 PASS / DIFF 27 / EXITDIFF 2 / BUILDFAIL
84 / REFUSED 6,810** (the claim line stays at the measured `20261124-052001` until
the driver's next run). `experiments/2026-11-24-env-store-answer-argument.md` records
the probes and the three sibling seams still refused.)

Last updated: 2026-11-24 (**iteration 42 -- phase n75, `split` on a `String |
SpStr` RECEIVER: the exposure phase n74 recorded, closed as an EMITTER gate, not a
prelude change (+1 PASS, 0 regressions, gate green: agree=131 refuse=17 diverge=0,
inventory 27 rows, manifest ok for 9,159 at 2,346 emitted / 6,813 refused).
`test/byref_string_param_instance_method` appends into `@log` and then calls
`b.log.split("\n")`; `log` is `attr_reader` over a mutable-String ivar so the
receiver's emitted type is `SpStr | String`, and `cr_split_recv_unionish`
answered 0 for a `NK_CallNode` receiver (it walks only `not_nil!`), so the union
went into `sp_ruby_split(s : String, ...)`. WIDENING that helper was rejected on
two counts: the `sp_split_*` block is an UNGATED prelude `buf_puts`, so a
signature change re-emits all 2,346 emitted programs for one PASS, and a `.to_s`
subject would answer `["7"]` where Ruby raises NoMethodError (`to_s` exists on
everything, so the gate could not be made honest). Instead the predicate now also
answers 1 when the receiver may hold the handle -- the same triple the mutator
dispatch uses (`cr_call_may_spstr_value`, `cr_ivar_read_is_spstr`,
`cr_read_may_spstr`) -- and the call takes iteration 757's `case`: receiver,
separator and limit bound once in Ruby's order, `when String` splits directly,
`when SpStr` through `.to_s` (a split never mutates its subject), `else` Ruby's
NoMethodError. A Crystal probe confirmed a `when` arm whose type cannot match the
subject compiles, so the route is legal for every spelling the marking produces.
Manifest delta EXACTLY two rows: the target, and the baselined PASS
`test_invalid_utf8_split_one_and_setbyte` (its `s` is a marked local, and its
`s.split(",", 1)` now carries the limit through the same `case`); all 170 `.split`
users re-run give 52 PASS / 2 BUILDFAIL / 116 REFUSED against 51 / 2 / 117, the
target the only transition. HEAD reads **2,233 PASS / DIFF 27 / EXITDIFF 2 /
BUILDFAIL 84 / REFUSED 6,813** (the claim line stays at the measured
`20261124-052001` at 2,226 until the driver's next run, which must carry n73's +3,
n74's +3 and this +1 plus the one remaining exposure); the FULL backstop is due by
2026-11-28 (last full `20261121-030624`).
`experiments/2026-11-24-split-spstr-union-receiver.md`, which also records the
hazard: `git stash` + `make` to diff an emission while a subset run is in flight
swaps `bin/spinel` under the harness and voids that run.)

Previous entry: 2026-11-24 (**iteration 41 -- phase n74, the `<<` bucket's CHAIN-OVER-AN-
ANNOTATED-SLOT slice: +3 PASS, 0 regressions, gate green (agree=131 refuse=17
diverge=0, inventory 27 rows, manifest ok for 9,159 at 2,346 emitted / 6,813
refused). Two things happened. (1) A CENSUS CORRECTION: the immutable-`String`
`<<` bucket is **40** sole-obstacle programs, not 61/87 -- the earlier counts
matched bare `<<` in the corpus logs and the run's summary line instead of the
`spinel:` diagnostic line, and counted co-occurring reasons instead of first
obstacles (2,850 diagnostics, 2,794 REFUSED programs, 40 where it is alone). It is
a long tail, not a cluster: 5 `dup`/`clone`/`*(n)` receivers, 4 Struct members, 4
container elements, 3 fresh-return cycles, 4 `share_call_past_plan_*`, 2 `ENV`
stores, 2 String-mutator chains. (2) The handoff's named first slice was
DISPROVED before touching the emitter: the memoized/lazy-init reader programs are
NOT append gaps -- `strbuf_writer_lazy_init_reader` and
`str_memo_reader_increases_count` stop at `InstanceVariableOrWriteNode`,
`strbuf_writer_memoized_reader` at `str.clone`, `paren_nil_string_slot` at
`ClassVariableWriteNode`, `scan_anchored_ivar_reader_mutate` at a top-level ivar.
What was landed instead is the shape the probes found: `def emit(buf, label); buf
<< "[" << label << "]"; end` refused at the OUTER `<<`, because the inner link's
answer is the `String | SpStr` union -- neither `TY_STRING` nor `TY_STRBUF` -- and
the chain gate `cr_str_append_chain_recv` accepts only `TY_LOCAL`, while the
GLOBAL root of the same chain already worked (the proof that `sp_str_shovel`'s
union overload answers a chain correctly). `cr_spstr_slot_append_chain` walks to
the chain root and asks `cr_spstr_mutator_recv`, the marking's own slot test
(`spstr_params`/`spstr_globals`/`spstr_ivars`/`spstr_locals`/the yielded block
parameter), instead of an analyzer kind; deliberately NOT
`cr_read_is_spstr_param_slot`, which inside a block would make the inner link
spell a union `<<` on its own result and fail to type check; a program that
defines `<<` keeps the refusal. Manifest delta EXACTLY 4 rows, all previously
REFUSED, so no baselined PASS re-emits: `test_string_append_grows_in_place`,
`test_string_param_lent_beside_symbol` and `test_string_shift_chain` PASS
byte-identical to CRuby (incl. the frozen receiver's `FrozenError`, `<< 0.chr`,
and the serializer's repeated `out << op << " " << arg << "\n"`), and
`test_byref_string_param_instance_method` a REFUSED->BUILDFAIL exposure at a
different seam -- `b.log.split("\n")` over a `SpStr | String` receiver against
`sp_ruby_split(s : String, ...)`. Also measured, not landed: `ENV["k"] = v` EMITS
BROKEN Crystal (`sp_hash_store_any(ENV, ...)` -- an emitter bug, `ENV.store`
refuses honestly), and `X.dup << "y"` (a chain rooted at a `dup` VALUE) is a
separate unsized gap. HEAD expects **PASS 2,232 / DIFF 27 / EXITDIFF 2 / BUILDFAIL
85 / REFUSED 6,813** (claim line stays at the measured 2,226 until the next run).
The FULL corpus backstop is due by 2026-11-28 (last full `20261121-030624`).
`experiments/2026-11-24-append-chain-annotated-slot.md`.)

Previous entry: 2026-11-24 (**iteration 40 -- phase n73, the `<<` bucket's YIELD
slice: +3 PASS, 0 regressions, gate green (agree=131 refuse=17 diverge=0,
inventory 27 rows, manifest ok for 9,159 at 2,342 emitted / 6,817 refused).
Ruby hands the SAME String object to the block a method yields it to, so in
`s = +"a"; def fill(b); b << "-fill"; end; fill(s)` the callee's parameter IS the
caller's mutable `SpStr`. The marking already carried that fact into the yielded
def's slot (`fill(b : String | SpStr, &)`), and `cr_read_is_spstr_param` already
answered for a read of that slot INSIDE the callee; what was missing was the
caller's block parameter over `fill(s)`, which fell through to `s + x` -- Ruby's
answer, not Ruby's handle. Two predicates close it: `cr_yield_val_is_spstr`
requires EVERY one-argument YIELD of the callee (not its method tail, which is
the caller's block value) to be a string literal or a read of a marked slot -- a
second yield of another kind would make a block-parameter union `sp_str_shovel`
has no arm for, and a callee yielding only immutable Strings would answer `s + x`
where Ruby mutates -- and `cr_read_is_yield_spstr_param` reaches that callee from
the block parameter with the same `g->parent` climb `cr_read_is_spstr_elem_param`
uses, stopping at `NK_DefNode` so a nested def's same-named parameter cannot be
claimed. NO signature change was needed (iteration 39's note said one was): a
yielding def is already emitted with the widened slot and Crystal binds the block
parameter to the yielded type. Measured: manifest delta exactly 4 programs, all
previously REFUSED -- `test_yield_string_param_block_append`,
`test_setter_temp_beside_block_alias` and `test_string_lent_global_rebound_block`
PASS byte-identical to CRuby, and `test_scan_subject_yield_in_block` a
REFUSED->BUILDFAIL exposure whose next seam is the parked container-widening
model (a yielded handle pushed into an analyzer-typed `Array(String)`). No
baselined PASS re-emitted, no new DIFF. `experiments/2026-11-24-yield-spstr-
block-param.md`. HEAD expects **PASS 2,229 / DIFF 27 / EXITDIFF 2 / BUILDFAIL 84
/ REFUSED 6,817** (claim line stays at the measured 2,226 until the next run).
The FULL corpus backstop is due by 2026-11-28 (last full `20261121-030624`).)

Previous entry: 2026-11-24 (**ADOPTION TURN: the driver's run `20261124-052001`
(`kind=delta`, head `49dc2f1ca`, dirty=0) is the baseline -- PASS 2,226 / DIFF 27 /
EXITDIFF 2 / BUILDFAIL 83 / REFUSED 6,821, 0 regressions, 12 status rows moved (3
BUILDFAIL->PASS from n60/n61/n62, 9 REFUSED->PASS from n65/n67x2/n69x3/n70/n71/n72),
inventory unchanged at 27 rows (0 fixable, 21 structural, 6 environmental) because
every transition landed on PASS -- no row owed, none stale. `crystal_corpus_gate.sh`
PASS (2226 baselined, 0 regressions), `crystal_diff_inventory.sh <run>/results.txt`
PASS (27 classified). No emitter change. Measured there: the `<<` bucket's yield
slice refuses with the GENERIC immutable-String `<<` reason, not the "block yields
a copy" text this file carried (that string is gone from the emitter and from every
log in the run); the bucket is 96 REFUSED programs whose first obstacle names it,
12 of them with that as their only obstacle -- 4 of those 12 are what iteration 40
closed (3 PASS, 1 exposure at its next seam), and the emission manifest now emits
exactly those 4 more programs than the adoption's did:
`experiments/2026-11-24-adoption-20261124-052001.md`.)

Previous entry: 2026-11-24 (**iteration 39 -- phase n72, the `<<` bucket's CHAIN
slice and the frozen append it exposed: +1 PASS, 0 regressions, gate green
(agree=131 refuse=17 diverge=0, inventory 27 rows, manifest ok for 9,159 at 2,338
emitted / 6,821 refused).  `pick(b).buf << "x" << "!"` appends left-to-right, so
the outer `<<`'s receiver is the inner `<<` CALL, which the value-position arm had
already folded to `cr_value_is_spstr(...) == 2` while the chain predicate only
asked the fold directly.  One fact, one place: the may-SpStr mutator arm's three
call predicates are now `cr_call_may_spstr_value`, and the chain predicate asks
it too.  Claiming the chain made a freezing program append to a FROZEN String the
refusal had been hiding -- Ruby checks the frozen bit on every append -- so the
mutator arms emit gated `sp_mut_shovel_frz` / `sp_mut_concat_frz` /
`sp_concat_n_frz` twins (`SpFrz.check(x) if x.is_a?(String)`) beside
`sp_str_shovel_frz`, chosen by `has_freeze_call` + `cr_recv_is_frozen_string` so
an immediate, a Symbol, a Hash and a user object answer exactly as they do today.
Manifest delta 69 programs (the target + 66 baselined PASSes + 2 BUILDFAILs), all
re-run 67 PASS / 2 BUILDFAIL with the target the only transition; the yield slice
(6 programs) needs the block-parameter spelling and is the next item:
`experiments/2026-11-24-append-chain-reader-receiver.md`.)

Previous entry: 2026-11-24 (**iteration 38 -- phase n71, the `<<` bucket's
second-name slice: +1 PASS, 0 regressions, gate green (agree=131 refuse=17
diverge=0, inventory 27 rows).  `$g = +"a"; t = $g; t << "!"` was the only
program refused for the SECOND NAME of a global's shared buffer: the assignment
already emits `t = SpGlob.g.not_nil!`, so the local's static type is the slot's
own `(String | SpStr)` union, and `cr_local_glob_spstr_bind` (a local read whose
SINGLE write is a global read `cr_glob_spstr_recv` claims -- which already
requires EVERY write of that global to hand it an SpStr) lets the value-position
`<<` arm reuse the same `sp_str_shovel` / `sp_str_shovel_frz` dispatch the
parameter case uses.  Manifest delta exactly that program (9,159 programs, 2,337
emitted / 6,822 refused); the 178 baselined PASSes that mention a global, plus
the target, re-ran 179/179 PASS.  The bucket census (98 mentions, 70 sole
obstacle, ~30 receiver shapes: plain-local 46, call 9, index-read 7, global 4,
ivar 3), the fresh-copy probe that is NOT this rung (`byteslice`/`[]`/`slice`
emit Crystal's nilable read and `SpStr.wrap` has no nilable overload), and the
BROAD version -- `cr_scan_is_spstr_d` recursing into a local's single write --
measured CORPUS-NEUTRAL and reverted: `experiments/2026-11-24-global-alias-shovel.md`.)

Previous entry: 2026-11-24 (**iteration 34 -- the `proc` bucket's `polyparam` gate:
the call-site type union, +2 PASS, 0 regressions, gate green (agree=131
refuse=17 diverge=0, manifest ok for 9,159 at 2,332 emitted / 6,827 refused,
inventory 27 rows).  `cr_proc_param_spell` spells a proc/lambda parameter the
analyzer never types as the UNION of the argument types its `.call` sites hand
it (`->(a : (String | Int64), b : (String | Int64))`), keeping the all-literals
pin when the sites agree; `cr_proc_arg_hands_handle` refuses a `.call` argument
that hands the mutable-String handle.  Manifest delta exactly two rows, both
REFUSED->PASS: `test_proc_poly_value_return`, `test_lambda_param_written_int`.
The gate census that chose it (118 programs: polyparam 53, jump 24, nobinding
23, paramshape 15, use_escape 14, claimed 11, arity 5, mutates 4, rebind 3, lit
2, recurs 1) is in `experiments/2026-11-24-proc-param-call-site-union.md`, with
`experiments/raw-proc-whys.txt` giving every bucket program's full refusal list
from the shipped binary; the ceiling (3 emit with the handle gate off, 2 of them
BUILDFAIL at `s.<<("!")`) and the conclusion that
`polyparam` is a 2-program slice are in
`experiments/2026-11-24-proc-param-call-site-union.md`.  Two nil-gap pieces rode
along corpus-neutral: `cr_callee_param_takes_nil_array` reads the parameter's
DECLARING class scope (`Scope.class_id`) and `cr_register_local_alias` records a
block-local bound to a splat parameter.  HEAD expects **PASS 2,220 / DIFF 27 /
EXITDIFF 2 / BUILDFAIL 83 / REFUSED 6,827**.)

Earlier entry: 2026-11-23 (**iteration 32 -- Ruby's `ZeroDivisionError` for
integer `/`/`%` and Ruby's `NoMethodError` for a nil Array element at an
arithmetic operand, LANDED as phase n65: +1 PASS, 0 regressions, full gate green
(agree=131 refuse=17 diverge=0, manifest ok for 9,159, inventory 27 rows).  The
gated `sp_int_div`/`sp_int_mod` carry Ruby's `divided by 0` text (Crystal's `//`
and `%` already answer Ruby's FLOOR values, and an UNRESTRICTED def is
instantiated per call signature so the result keeps the inline expression's own
type -- an inline ternary would not), claimed for an Integer pair whose divisor
is not a literal known to be non-zero; and `sp_nilint_op(<read>?, <operand>,
"op")` stands at an arithmetic operand whose receiver is a gap-widened `[]` read
(its `/` and `%` arms delegate, so the nil test precedes the zero-divisor check,
and Crystal's argument order is Ruby's "the operand raises first").
`cr_gap_read_ok` admits that consumption form -- which is what the gap widening
was refusing -- and since the read walk runs INSIDE `cr_scan_gap_arrays`, before
the pin exists, the receiver question also goes to a new `cr_recv_gap_candidate`.
Manifest delta 13 rows of 9,159 (the target plus 12 baselined PASSes piece 1
moved); the 13 re-run as 13 PASS and the 18-program gap/String canary set holds.
Two traps: emitting `sp_nilint_op` must emit BOTH integer helpers (its body names
both -- the first subset run regressed `test_nested_while_shared_header` and
`test_nil_free_method_version`) and must declare Ruby's `NoMethodError`/
`TypeError`, and `cr_recv_gap_array` cannot answer inside its own scan.
`test_int_elem_operand_order` REFUSED→PASS, byte-identical on all six lines.
HEAD reads **PASS 2,218 / DIFF 27 / EXITDIFF 2 / BUILDFAIL 83 / REFUSED 6,829
expected**; the claim line stays at the measured run `20261123-135349`.  See
experiments/2026-11-23-int-zero-div-nil-operand.md**).

Previous entry: 2026-11-23 (**iteration 30 -- RE-SURVEY, then the exception-catch
rung measured a SIXTH time and REVERTED: no source change, 0 regressions, full
gate green (agree=131 refuse=17 diverge=0, inventory 27 rows).  The frontier is
2,365 sole-obstacle programs over 6,837 REFUSED, and the largest bucket not
already parked was the 169-program exception-catch bucket: catching the
`SpNamedError` carrier with a run-time `sp_exc_is` name guard gives 10 PASS /
49 DIFF / 105 BUILDFAIL, and widening the caught union to the program's declared
classes plus Crystal's stand-in raises gives **23 PASS / 36 DIFF / 105 BUILDFAIL
/ 5 REFUSED** -- the same numbers as 2026-11-21/22.  Every one of those DIFFs is
a RAISE-side gap, not a catch-side one (the parked emitted-union member list
raises where Ruby answers a value; computed `const_get` and `(nil..nil).each`
answer where Ruby raises), and no static predicate separates them from the 23
gains, so the rung stays refused.  Recorded for the day it lands: a guarded
`rescue` clause works ONLY on a one-clause chain (Crystal 1.19.1 swallows later
clauses) and `sp_exc_name` must render `NilAssertionError`/`TypeCastError` as
Ruby's names.  The rung now waits on the out-of-range / nil-extension ELEMENT
READ (`x[i]` past the end answers nil), which is the next turn's item with the
frozen-container rung as its alternate.  HEAD reads **PASS 2,217 / DIFF 27 /
EXITDIFF 2 / BUILDFAIL 83 / REFUSED 6,830 expected**; the claim line stays at the
measured run `20261123-135349` (3 emitter commits since).  See
experiments/2026-11-23-exception-rescue-catch.md**).

Previous entry: 2026-11-23 (**phase n62 -- a class VALUE's `new` dispatches at run
time.  `cr_emit_class_value_new` lowers `k.new(a0, a1)` to an `if`/`elsif` chain
over the program's classes -- one direct `Klass.new(...)` per class whose
constructor takes the count -- with Ruby's `ArgumentError: wrong number of
arguments (given N, expected L..H)` else arm; the analyzer's `TY_CLASS` fact on the
receiver is what claims the call, and the old `argc == nparams == nrequired` test
matched no class with an optional parameter, which is why the switch came out
empty (#4417).  1 BUILDFAIL->PASS (`test_class_value_new_optional_param`,
byte-identical to CRuby), manifest delta exactly that program, a 6-program subset
3 PASS / 3 REFUSED, gate green.  HEAD read **PASS 2,217 / DIFF 27 / BUILDFAIL 83 /
REFUSED 6,830**.  See docs/internals/crystal-backend-phase-n62.md**).

Previous entry: 2026-11-23 (**phase n61 -- a bare constant read that NOTHING can
define now emits Ruby's `NameError` instead of an undefined Crystal constant:
`cr_const_never_resolved` claims the read only when the program writes no
constant of that name anywhere (`cr_program_writes_const`, because
`f = -> { Late }; Late = 1; f.call` is 1 in Ruby), has no `const_set`/
`const_missing`/`eval`/`*_eval`, and wrote no `require`/`load` -- which leaves no
node, so it is read from the loader registry `g_nrequired_features`/
`g_require_unread` -- and the name is not one Ruby or this backend defines (the
measured `Object.constants` surface, Math's PI/E behind an `include Math`, the
analyzer's builtin-class census, the `Sp*` spellings). MEASURED: 145 corpus
programs claimed the arm before those gates, ONE after -- the target. Two of the
145 were baselined PASSes (`test_const_builtin_mixin_presence` on `PI`,
`test_flock_nonblock_held` on `SystemCallError`) and both fell out. Manifest
delta exactly one program; `test/proc_unknown_tail_raise.rb` BUILDFAIL->PASS
byte-identical to CRuby and the three-program subset re-runs 3 PASS. Full gate
green (agree=131 refuse=17 diverge=0, inventory 27 rows). HEAD reads **PASS
2,216 / DIFF 27 / EXITDIFF 2 / BUILDFAIL 84 / REFUSED 6,830 expected**; the claim
line stays at the measured run `20261123-135349` (2 emitter commits since). See
experiments/2026-11-23-bare-const-name-error.md**).

Previous entry: 2026-11-23 (**phase n60 -- a top-level method whose Ruby name is a
Crystal KEYWORD is emitted under a private spelling: `with` is Crystal's
`with … yield … end` keyword, so a bare `with()` is a SYNTAX error in every scope
(measured: even inside a class that defines its own `with`), `self.with` parses only
where a self exists, and a renamed top-level def is callable bare from anywhere.
`cr_bare_keyword_name` (the def site, top-level scopes only, via `cr_scope_name`) plus
the bare-call arm of `cr_translate_name` give `sp_rb_with`; a method of the name on a
program class keeps its name because `recv.with` already parses. That is 1
BUILDFAIL->PASS (`test_ctor_block_return_spliced_caller`, byte-identical to CRuby) with
the manifest delta EXACTLY that program, and the 15 programs that mention a `with` def
or call re-run 1 PASS / 14 REFUSED -- no exposure. Full gate green (agree=131
refuse=17 diverge=0, inventory 27 rows). HEAD reads **PASS 2,215 / DIFF 27 / EXITDIFF 2
/ BUILDFAIL 85 / REFUSED 6,830 expected**; the claim line stays at the measured run
`20261123-135349` (1 emitter commit since). See
experiments/2026-11-23-with-keyword-rename.md**).

Previous entry: 2026-11-23 (**ADOPTION -- corpus run `20261123-135349` is the new
baseline at PASS 2,214 / DIFF 27 / EXITDIFF 2 / BUILDFAIL 86 / REFUSED 6,830; 11
status rows moved, 0 PASS regressions, no emitter change in this commit**). The
run's `provenance.tsv` says `kind=delta head=15c1217d4 dirty=0`, and it
re-measured EVERY emitted program (2,329), because phase n57's bit-op helpers sit
in the unconditional prelude and moved each emitted `.cr` hash. The adoption was
blocked by the ledger and the block was inverted from the marker again: no DIFF
lacked a row -- THREE rows named programs that are no longer DIFF (n50
`test_array_nil_bit_after_shift_and_backtrack`, n51 `test_hoisted_store_clears_nil_bit`,
n52 `test_nested_while_shared_header`, each recorded DIFF->PASS by its own phase),
so all three were dropped and the inventory closes at **27 rows (0 fixable, 21
structural, 6 environmental)**. The 8 BUILDFAIL->PASS are phases n53-n59
(`array_concat_boxed_numeric_reads`, `issue_2934`, `issue_3154`,
`ivar_array_pushed_through_boxed_param`, `empty_array_param`, `bundle_classd_19`,
`boxed_respond_to_size_values_at`, `string_enum_arg_forms`); n59's own "REFUSED
6,827 / DIFF 30" expectation was wrong by exactly those three already-fixed rows.
Measured with no source change: n59's splat row is NOT `test_splat_gsub_runtime_length`'s
last seam (two bare blockless `gsub!(*args(1))` sit behind it, whose CRuby answer
`#<Enumerator: "abcb":gsub!(/b/)>` is the parked step/enumerator VALUE model), and
`test_ctor_block_return_spliced_caller` fails because **`with` is a Crystal
KEYWORD** -- hand-renaming the emitted method and its call sites makes it
byte-identical to CRuby, so that rename is the next item. See
experiments/2026-11-23-adoption-20261123-135349.md and the NEXT section at the end.

Previous entry: 2026-11-23 (**phase n59 -- blockless `String#gsub(pattern)`
is the Enumerator over the FULL matches that Ruby says it is: 1 BUILDFAIL->PASS,
manifest delta exactly the three programs that emit the shape, full gate green
(agree=131 refuse=17 diverge=0, inventory 30 rows); the driver's assigned SpStr
comparison rung was measured and PARKED -- four comparisons are not enough (Crystal's
Range::Step walks `succ`) and with all five hand-patched the target builds and
diverges only on the three first-class Enumerator `inspect` labels, the parked
step/enumerator VALUE model; see experiments/2026-11-23-spstr-cmp-and-gsub-enum.md**).

Previous entry: 2026-11-23 (**ADOPTION -- corpus run `20261123-031454` is the new
baseline at PASS 2,203 / DIFF 30 / EXITDIFF 2 / BUILDFAIL 94 / REFUSED 6,830; 14
status rows moved, 0 PASS regressions, no emitter change in this commit**). The
delta run's `provenance.tsv` says `kind=delta head=efd97c374 dirty=0`: 424 programs
re-measured (phases n38, n43, n45, n46, n48, n49 moved their cache keys; n46's
receiver-text pass alone touches 391), 8,735 reused against the same toolchain
fingerprint, full backstop still due 2026-11-28. The adoption was blocked by the
ledger, and the block was inverted from the marker: the run had NO DIFF lacking an
inventory row -- four rows named programs that are no longer DIFF, so all four were
dropped and the inventory closes at **30 rows: 0 fixable, 24 structural, 6
environmental** (`crystal_diff_inventory.sh` green;
`crystal_corpus_gate.sh: PASS (2203 PASS baselined, 0 regressions)`). Transitions
credited by the commit that re-emitted each program: n38 x8 (the Rational seam),
n43 x2 (array splice store), n45 x1 (`test_tail_ivar_write_nullable_number` -- a
gain n45's own entry did not claim), n48 x1, n49 x2. Measurement and the set
arithmetic are in `experiments/2026-11-23-adoption-20261123-031454.md`. HEAD equals
the adopted run, so the next gain needs a new rung.

Previous entry: 2026-11-23 (**phase n46 -- every NoMethodError the emitter raises names
its receiver the way Ruby does: 37 more raise sites go through `sp_nmethod_recv_name`,
0 PASS moved, 0 regressions, manifest delta 391 programs**). CRuby renders that
receiver BY VALUE (`for nil`, `for true`, `for an instance of Integer`); the helper
existed and 40 sites used it, 37 more spelled the class inline, and the helper itself
was wrong for a BOXED value (a `SpValue` holding nil is not `.nil?`), so it is now the
`case` its sibling `sp_conv_name` already was, `SpValue` included. `sp_to_f_any`'s
catch-all rendered `for an instance of #{sp_conv_name(x)}` -- a real divergence for a
nil receiver, fixed here; `sp_nomethod_union`'s `if v.nil?` arm became redundant and is
gone; `private method '%s' called for an instance of ...` is left alone ON PURPOSE
(CRuby prints the receiver's INSPECT, or `Foo:Class`, there). The wiring proof is an
AUDIT, not the corpus: every re-emitted `.cr` that USES the helper must DEFINE it -- the
first pass missed `uses_ary_set_ops` and 11 programs would have failed to build.
Measured: manifest check exactly **391 CHANGED, 0 NEW-EMIT, 0 NOW-REFUSED**; all 391
re-ran (355 PASS / 2 DIFF / 34 BUILDFAIL) and the only 8 baseline transitions are
BUILDFAIL->PASS in the Rational `step`/`type.zero` family, which the PRE-change compiler
reproduces -- they CONFIRM part of the post-adoption arithmetic, they are not this
rung's. Gate green (`agree=131 refuse=17 diverge=0`); the text is pinned by the new
`expect_agree` case `nometh_receiver_value_rendering`.
**HEAD stays at the arithmetic PASS 2,200 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 94 /
REFUSED 6,830**; the claim line still names the adopted delta `20261122-142215` at
PASS 2,189 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,830, and the FULL backstop
is due by 2026-11-28 (last full `20261121-030624`). Phase n44 (the `rescue
NoMethodError` / `NameError` claim: 8 PASS for 20 DIFF + 66 exposures) was measured and
REVERTED; its patch is kept at `experiments/2026-11-22-rescue-named-error-claim.patch`
and its nine `Index out of bounds` DIFFs are BOXED/ptr-array element reads -- the parked
nil-extension element model, which n45's fold does not reach.

Previous entry: 2026-11-22 (**phase n41 -- the Rational named divisions and
precisions, all inside the `uses_rational`-gated `SpRational` struct: `quo` and
`div` are split into one overload per operand kind because Crystal rejects `Int`
in a program-level union (`can't use Int in unions yet`), each with a `Float64`
arm -- spelled `Float64`, NOT the `Float` alias -- and `div`'s Float body is
`fdiv(o).floor.to_i64`, because **Crystal's `Float#floor` keeps its Float type**
(`(1.5).floor.class` is `Float64`, unlike Ruby): `floor` alone answers a Float
where Ruby answers an Integer, and `to_i64` alone truncates toward zero, which is
wrong for a negative quotient; `self.round_i` ends `.to_i64` because its Int128
answer is not the declared `Int64`, which was killing every `round`; and
`floor`/`ceil`/`truncate` take Ruby's NEGATIVE precision -- the *place* to round
to, answering the INTEGER there (`Rational(157,2)`: `truncate(-1) == 70`,
`truncate(-2) == 0`, `floor(-1) == 70`, `ceil(-1) == 80`), which makes
`floor(nd)`/`ceil(nd)` genuinely `Int64 | SpRational`, as `round`/`truncate`
already were. Piece (d) of the handoff needed NO change: `#{e.class}` on a
rescued `DivisionByZeroError` already reads `ZeroDivisionError` through
`sp_class_of_exc`): **1 BUILDFAIL→PASS** (`test_rational_div_family`,
byte-identical -- and the emitted file after the C change is byte-identical to
the hand-patched file that was built and RUN byte-identical to CRuby), manifest
delta **exactly 20 programs** -- the whole `uses_rational` set, all 20 re-run:
15 PASS / 5 BUILDFAIL, the 8 baselined PASSes held, **0 PASS regressions**, no
new DIFF, no REFUSED moved. The ledger is NOT re-baselined (no corpus run this
turn), so the claim line still names the adopted delta `20261122-142215` at
**PASS 2,189 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,830**. **HEAD
measures PASS 2,196 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 97 / REFUSED 6,830**
(manifest 2,329 emitted / 6,830 refused): those 20 programs are the union of
every emission change since the adoption (n38-n41) and every other program's
emitted `.cr` is byte-identical to the adopted run's, so the derivation is CLOSED
rather than projected -- 8 of the 20 were PASS at the baseline and 15 are PASS at
HEAD, and the five classes sum to the corpus's 9,159. The inventory stays clean
at 34 rows (28 structural, 6 environmental, 0 fixable, **no row owed**) and
`crystal_status.sh --check` passes. The FULL backstop is due by 2026-11-28 (last
full `20261121-030624`). Gate green at this HEAD: agree=130 refuse=17 diverge=0,
reject/manifest/inventory ok. See
`experiments/2026-11-22-rational-div-round-truncate.md`. The `rational` cluster
is now down to its two step programs, both the parked step/enumerator VALUE
model: `test_rational_step` (item 1) and `test_int_step_rational`, which fails
inside Crystal's own `steppable.cr:76` (`self + (step - step)`). `1 %
Rational(2,3)` remains a recorded GAP (`%`/`**` are not in `cr_rat_binop`) that
no corpus program reaches.

Previous entry: 2026-11-22 (**phase n40 -- Comparable reaches the Rational value:
`clamp`/`between?` on a TY_RATIONAL receiver route through iteration 493's
`sp_clamp_any`/`sp_between?`, and `sp_cmp_any` gains five Rational compare arms
(the pair and Rational-with-Integer/Float decide by the value's own
cross-multiplied `<=>`; the REVERSED numeric pair negates it, because Crystal's
`Int`/`Float` `<=>` have no Rational arm to select; an incomparable pair answers
nil and falls through to `cmp_failed`), with `sp_cmp_user` emitted in a
Rational-aware spelling ONLY for a program that sets `uses_rational` -- the
unconditional `sp_ruby_class_name` cannot name the gated value and an arm there
would re-emit all 2,329 programs). **1 BUILDFAIL→PASS** (`test_issue_3233`,
byte-identical, and its four error shapes verified byte-identical against CRuby:
`min argument must be less than or equal to max argument`, `comparison of Integer
with String failed`, `comparison of Rational with String failed` twice), manifest
delta **exactly two programs** (`test_rational_step` re-emits with the arms and
keeps its `undefined method 'step' for SpRational` BUILDFAIL), 0 PASS
regressions over the 177-program `rational|clamp|between|comparable|numeric`
subset, no new DIFF. HEAD expects **PASS 2,195 / DIFF 34 / EXITDIFF 2 / BUILDFAIL
98 / REFUSED 6,830** (2,329 emitted); the ledger still measures the adoption
below. Gate green (agree=130 refuse=17 diverge=0). The handoff's warning that
Ruby removed `Rational#step` is WRONG -- CRuby 4.0.9 answers `Numeric#step` with
the exact sequence, measured; the test needs the step sequence MATERIALIZED, not
an operator arm. See `experiments/2026-11-22-rational-comparable-clamp.md`.

Previous entry: 2026-11-22 (**phase n39 -- the Rational operator-operand seam:
`sp_div_any` dispatches Ruby's Mixed `/`, 1 BUILDFAIL→PASS, 0 PASS lost**). The
bucket's two named BUILDFAILs were measured first: `test_int_step_rational` fails
inside Crystal's own `steppable.cr:76` (`self + (step - step)`) and so belongs to
the parked step-VALUE model, while `test_poly_rational_arithmetic`'s `a / b` is
exactly the emitter's seam. Crystal's `Int64#/` refuses an SpRational argument at
compile time AND truncates an Integer pair where Ruby floors it, so a gated
`sp_div_any` carries nine overloads (`//` with Ruby's `divided by 0` text, the
Float pair, the four Rational pairs through the value's own Mixed operators) plus
a catch-all that splits Ruby's two error classes by the receiver's kind -- it
cannot reuse `sp_binop_bad`, whose shared `sp_binop_knows` table says a String
and an Array "know" `/`. The arm fires only when `cr_may_rational` proves a
Rational can reach an operand (a `TY_RATIONAL` type, or `cr_scan_rat_params`'
marked parameter, since the analyzer collapses disagreeing parameters to POLY),
so the manifest delta is **exactly one program**; hand-patched and run
byte-identical first, then 73 `*rational*` programs through the corpus harness
with 0 PASS regressions and no new DIFF. HEAD expects **PASS 2,194 / DIFF 34 /
EXITDIFF 2 / BUILDFAIL 99 / REFUSED 6,830**; the ledger still measures the
adoption below. Gate green (agree=130 refuse=17 diverge=0). See
`experiments/2026-11-22-rational-div-operand.md`.

Previous entry: 2026-11-22 (**adoption -- corpus run `20261122-142215` is the
baseline: PASS 2,189 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,830, 0
regressions; no source change**). `test/crystal_corpus_baseline.txt` is
re-baselined IN PLACE from the loop-owned DELTA run `20261122-142215` (head
`d2c78759d`, `dirty=0`, 9,159 programs, Crystal 1.19.1, ruby 4.0.9): the same keys
in the same order, 21 status rows rewritten, and `partition.tsv` records 25 `run`
rows against 9,134 `reuse` -- every reused verdict was measured by the same
compiler, because the toolchain fingerprint is part of the cache key. Against the
adopted 2,181 baseline (`20261121-141553`) **21 rows move with 0 PASS
regressions**: n36's 7 REFUSED→PASS, n37's `test_issue_3308_mixed_fold_seed` (it
reads REFUSED→PASS here because the adopted baseline predates n36, where it became
a DIFF), n36's 12 REFUSED→BUILDFAIL exposures, and n33's
`test_dup_untyped_index_write_shape` BUILDFAIL→REFUSED. No transition lands on a
DIFF, so the inventory stays clean at **34 rows (28 structural, 6 environmental,
0 fixable)** and no manifest row moved: **HEAD equals the adopted run** -- 2,329
emitted = 2,189 + 34 + 2 + 104 exactly. Gate green (agree=130 refuse=17
diverge=0); the FULL backstop is due by 2026-11-28 (last full `20261121-030624`).

Previous entry: 2026-11-22 (**phase n37 -- Ruby's Mixed-number rule reaches the
fold dispatch: 1 DIFF→PASS, 0 PASS lost**). Item 1 of the handoff was "measure
how many of n36's 12 exposures reach a fold before taking the fold arm" -- they
do not: emitted at HEAD and put through `crystal build --no-codegen`, each of the
twelve names its own different first error (that table is the new frontier list
in `.agent-loop/experiments/2026-11-22-rational-fold-dispatch.md`). What the fold
arm does fix is n36's one REFUSED→DIFF: `coeffs.inject(0)` types the accumulator
`Int64`, so the emitted `sp_add_any((sp_mul_any(acc, x)), c)` selects
`sp_mul_any`'s catch-all for the `x = SpRational` instantiation and dies with
Ruby's own message. `sp_add_any`, `sp_sub_any` and `sp_mul_any` gain the
`SpRational` overload set -- `(SpRational, SpRational)`, `(SpRational, Int)`,
`(Int, SpRational)`, `(SpRational, Float)`, `(Float, SpRational)` -- each
delegating to the value's own Mixed-number operators, and the block is asked for
under `uses_rational` BESIDE the program's fold flag, so a program that folds but
never mentions a Rational re-emits byte-identically. Manifest delta exactly 5
programs (the target + four re-emitted exposures that stay BUILDFAIL at their own
seam); a 5-program corpus run is **1 PASS / 4 BUILDFAIL**,
`test_issue_3308_mixed_fold_seed` **DIFF→PASS** byte-identical to CRuby, 0 PASS
lost, 0 new DIFF -- and the inventory row n36 owed is therefore NOT owed, the
inventory stays at 34 rows. Manifest 2,329 emitted / 6,830 refused; HEAD expects
**PASS 2,189 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,830**. Gate green
(agree=130 refuse=17 diverge=0), `crystal_status.sh --check` PASSes at the
`measured=20261121-141553` stamp.

Earlier: 2026-11-22 (**phase n36 -- the Rational value model: 7
REFUSED→PASS, 1 REFUSED→DIFF, 12 exposures, 0 PASS lost**). `TY_RATIONAL` maps to
a CONCRETE `SpRational` value, the struct grew to Ruby's full surface (Int128
`build` with sign normalisation, gcd reduction, `divided by 0` and a RangeError
past the Int64 slot; the exact Float pair; the strict String parse; the
coercions; the readers; the Mixed-number operators with Ruby's coerce/comparison
errors), and both seams land (`Kernel#Rational(...)` through `sp_rat_v2` and
`NK_RationalNode` through `sp_rat_make`) with `cr_rational_operator` letting a
Rational receiver's own surface through the allowlist. Manifest delta 24
programs: 7 REFUSED→PASS, 1 REFUSED→DIFF (now closed at n37), 12
REFUSED→BUILDFAIL exposures, 4 held PASS, 0 PASS lost. See
`experiments/2026-11-22-rational-value-model.md`.

Earlier: 2026-11-21 (**probe n34 -- the exception-catch mapping measured at
HEAD and PARKED; no source change**): the 166 corpus programs whose only emitter
obstacle is `the exception class 'X' has no Crystal equivalent to catch` were
emitted with the refusal switched off and run against CRuby: **16 PASS / 38 DIFF /
112 BUILDFAIL** (`.agent-loop/experiments/2026-11-21-exception-catch-mapping-scan.md`).
No static predicate separates the 16 from the 38: the DIFFs are three RAISE-side
gaps -- 12 uncaught `IndexError`s from the parked nil-extension element model, 7
builtin operations that raise Crystal's own class where Ruby raises its own, and
19 NoMethodError/TypeError/ArgumentError sites whose class or message the emitter
does not build. The handoff's alternative catch spelling (`rescue e` +
`raise e unless sp_ruby_class_name(e) == "C"`) was hand-patched onto three
programs and is behaviourally identical to the class mapping -- a rescue clause
cannot be made narrower than the class it names -- so no catch-side design moves
the 38. The refusal's own reason is now stale too: no `.not_nil!` read feeds a
rescue any more (a nil receiver answers `sp_nil_recv`'s own `NoMethodError` with
Ruby's message) and no corpus DIFF comes from the catch side. Parked in
`BLOCKERS.md` with its unblock order (the nil-extension element model first, then
the missing raise arms). The same probe falsified the other candidate the handoff
named: the `an instance of <Class>` receiver-name rendering is NOT a bounded win
-- of the 229 corpus programs whose CRuby output names a receiver that way, 221
are REFUSED (13 of them solely by the catch mapping), 4 are PASS and none is a
DIFF -- so the 39 `#{v.class}` arms are latent work that pays only inside the
parked rung. Gate green (manifest 2,309 emitted / 6,850 refused, agree=130
refuse=17 diverge=0, inventory 34 rows), `src/codegen_crystal.c` byte-identical
to `5bde68d54`, so HEAD still reads **PASS 2,181 / DIFF 34 / EXITDIFF 2 /
BUILDFAIL 92 / REFUSED 6,850**.

Earlier (2026-11-21, **phase n33 -- the mutable-`dup` arm proves its poly
parameter's sources; 0 PASS, one latent divergence closed**): the `dup`/`clone`
arm bound `SpStr.new((recv).to_s)` for ANY receiver the analyzer leaves POLY,
asking only that it be a parameter. `def store(src); copy = src.dup;
copy[0] = "v"; copy; end` called with `[]` and `["a", "b"]` therefore built with
`unsupported=0` and answered `"v]"` / `"v\"a\", \"b\"]"` where CRuby answers
`["v"]` / `["v", "b"]` -- Ruby's `Array#dup` is an Array, and the arm had rendered
the array's `to_s` into a String buffer. Deleting the disjunct is not the fix
(measured: `test_issue_3172`, a baselined PASS whose poly parameter really does
receive only Strings, goes PASS->BUILDFAIL, because Crystal's `String#dup` is
immutable and cannot take `c[i] = "z"`). `cr_param_nonstring_source` now walks the
call nodes -- the same callee resolution `cr_spstr_param_prune` uses -- and answers
"counter-example" for an omitted argument (the slot takes nil) or a definite
non-String kind, following a forwarded parameter into its own method's call sites
with a depth cap that also answers a cycle. Manifest delta: exactly one row,
`test_dup_untyped_index_write_shape` stops being emitted (BUILDFAIL -> REFUSED with
the pre-existing "a call on a polymorphic parameter" reason); `test_issue_3172`'s
hash is byte-identical, so its PASS is untouched and, because the delta verdict
keys on the emitted `.cr`, no other verdict can move. Two ledger cases added
(`dup_poly_param_all_string_sources` AGREE; the array-source shape REFUSE):
**agree=130 refuse=17 diverge=0, gate green**, inventory clean at 34 rows. HEAD
reads **PASS 2,181 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 92 / REFUSED 6,850**; the
`claim:` line still carries the measured `20261121-141553` ledger, which
`crystal_status.sh --check` validates clean.

Earlier (2026-11-21, **adoption of corpus run 20261121-141553 -- baseline
re-baselined to 2,181 PASS, 0 regressions**): an adoption turn, no emitter change.
`test/crystal_corpus_baseline.txt` is re-baselined IN PLACE from the loop-owned run
`20261121-141553` (`kind=delta`, head `9fcd290a8`, clean tree, 9,159 programs,
Crystal 1.19.1, ruby 4.0.9): **PASS 2,181 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 93 /
REFUSED 6,849**, i.e. **HEAD now equals the adopted baseline**. The delta is a
complete re-measure of the emitted set -- `partition.tsv` reads 2,312
`run`/`emit-changed` rows against 6,847 `reuse`/`unchanged`, every reused row is a
REFUSED program whose emission is unchanged, and all 2,181 PASS / 93 BUILDFAIL /
34 DIFF / 2 EXITDIFF rows come from the re-run side (which is what n26's
whole-prelude re-hash needed; the last FULL run `20261121-030624` is same-day).
Against the adopted 2,168 baseline, 15 rows move and 0 PASS regress: the thirteen
gains phases n23--n31 each credited, program for program as recorded, plus n24's
two named refusals (`test_array_set_ops_poly_operand`, `test_str_array_uniq`
BUILDFAIL->REFUSED), which is why BUILDFAIL is 93 and not 91. `crystal_corpus_gate.sh`
reports `PASS (2181 PASS baselined, 0 regressions)`; the inventory is clean at 34
rows (28 structural, 6 environmental, **0 fixable**) and no transition lands on a
DIFF, so no row was owed. `.agent-loop/ADOPT` is removed. Fresh BUILDFAIL survey
over this run: 93 programs, 89 singletons, two clusters of 2 (`[]` on `Int64`;
`Pointer(…)#copy_from`) -- the BUILDFAIL frontier is a long tail, so the PASS
frontier is the refusal histogram. Gate green: agree=129 refuse=16 diverge=0.

Earlier (2026-11-21, phase n32 -- the union-member store answers nil for `&.`,
0 PASS, superseded by the phase above and written up in
`docs/internals/crystal-backend.md`): `cr_store_box_site` had refused every safe-nav
call (`nt_safe_nav`), so `z = [[1], 2][k]; z&.push(3)` reached the old tap-store arm
and, inside the rung's own `case`, the `else` arm RAISED `NoMethodError` where Ruby
SKIPS the call. The site gate now lets a `&.` call through and reads its receiver
nil-tolerantly, and the emit path wraps the `case` in `(recv).try { |__spsn|
__spsn.tap { |__spsb| ... } }` -- Crystal's `try` IS Ruby's `&.` (`Nil` answers nil,
so it needs no `push`), the inner `tap` keeps "a store answers its receiver", and a
skipped call evaluates neither method nor arguments. The manifest is BYTE-IDENTICAL
over all 9,159 programs (of the 8 corpus programs using `&.` on a store name, 7
refuse earlier and `test_safe_nav_push_nil_array`'s receiver is a user-method answer
the rung cannot trace -- parked, BLOCKERS.md line 82); a 102-program subset reads
85 PASS / 10 BUILDFAIL / 7 REFUSED with 0 regressions.

Earlier (2026-11-21, phase n31 -- a store on a union member dispatches per
member, +1 PASS, superseded by the phase above and written up in
`docs/internals/crystal-backend.md`): `test_push_widens_through_boxed_and_sequence`
went BUILDFAIL->PASS, eleven print lines byte-identical to CRuby 4.0.9.
`cr_scan_store_box_widening` finds a `<<`/`push`/`append`/`unshift`/`prepend`/
`insert` whose receiver is, or reads out of, an array literal (through a
parenthesised sequence and through a local's one write), marks that literal's
ARRAY members into the boxed carrier, and `cr_emit_store_box` emits the store
through a `tap`-bound `case` -- `tap` because Ruby's stores answer the array and
evaluates the receiver once. `cr_store_box_raises` keeps a member the old spelling
served, `cr_store_box_foreign` is the widening question and reuses
`cr_store_elem_token`, and Ruby 4.0's multi-value `insert` is the k-th-index form
the `.expected` proves. Manifest delta 12 rows, all re-ran at 11 PASS / 1
BUILDFAIL: ten baselined PASSes held, 0 regressions, 0 new DIFF. Its two
measurement traps are TRAP #5 in the `## NEXT` block below.

Earlier (2026-11-21, phase n30 -- a foreign store value widens the hash literal; a
yielded `+` is a fresh mutable String, +2 PASS, superseded by the phase above and
written up in `docs/internals/crystal-backend.md`): the yielded-String
pair `test_string_hash_key_block_param_store` and
`test_string_hash_alias_block_param_store` went BUILDFAIL->PASS, byte-identical.
Three pieces, all gated on the shape alone. `cr_scan_hash_store_boxing` is the
VALUE twin of the key-side rung: a `[]=` on a local the store arm already treats as
poly, whose only-write hash literal answers ONE value family and whose stored value
answers another, calls the existing `cr_mark_hash_box` (which marks the literal and
registers `hash_box_locals` + `poly_hashes`, so the boxed-key read, the
`sp_hash_store_any` store and the boxed element read all follow). Its safety gate
is `cr_boxed_hash_reads_modelled`: without it `test_hash_poly_value_local` (an
Integer literal, six foreign stores) boxed and then raised `undefined method
'length' for an instance of SpBox(Array(Int64))` on `value = h[key]` /
`value.is_a?(Array)` -- a REFUSED->DIFF wrong answer, caught and reverted -- so the
boxing is claimed only while every read of the values is a store, an append, or a
value merely rendered (a `[]` read used as a call receiver, directly or through a
local whose one write is that read, keeps the concrete spelling). `<<` on the
carrier's element read now emits the pre-existing `sp_shovel_boxed`, whose SpStr arm
appends IN PLACE -- that is what makes the second key see the append -- and the
prelude is generated after the statements, so no pre-pass is needed (a flag-hoisting
scan was built, measured byte-identical, dropped). `cr_yield_arg_is_fresh_mut`
wraps a one-argument `yield` of `<String> + <String>` in `SpStr.new(...)`: Crystal
folds the literal `+` to one frozen String, so the block's `v << "x"` had nowhere to
go; a `yield "x"` LITERAL is never wrapped. Two measurement traps: the parser nests
a yield's expression under an `ArgumentsNode` and the operator's arguments come from
`call_args` (field `arguments`), not `nt_arr(..., "args")` -- the first version's
wrap silently never fired; and the family test must answer 0 (incomparable) for poly
and user objects or every poly-valued hash boxes
(`experiments/2026-11-21-yielded-mutable-string-store.md`). Manifest delta is exactly
those 2 rows (hash changes, 0 emit<->refuse transitions, totals still 2,310 emitted /
6,849 refused), the 7-program subset including the n881/n918/n487 shared-handle
canaries reads 5 PASS / 2 REFUSED, and `hash_poly_value_local` re-runs REFUSED. HEAD
reads **PASS 2,180 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 94 / REFUSED 6,849 expected**.
Gate green: agree=129 refuse=16 diverge=0, inventory clean at 34 rows.

Earlier (2026-11-21, phase n29 -- a callee's store widens the caller's fresh array,
+1 PASS, superseded by the phase above and written up in
`docs/internals/crystal-backend.md`): `cr_scan_callee_store_widening` pairs a
caller's SLOT (a call argument resolved to a local whose ONE write builds the array)
with a store INSIDE the callee on its own parameter whose stored value holds a token
the slot's elements do not, and emits `c = sp_boxed_arr(<value>)` at the binding --
gated on the callee's parameter being one the emitter leaves un-annotated, because
Crystal monomorphizes such a def per call site. `test_issue_3157` BUILDFAIL->PASS;
manifest delta 1 row. The same turn CLOSED the `sp_store_any` container-store
cluster: its four survivors each store through a UNION operand, and a hand-patch of
`poly_str_hash_keys_boxed` (`ks = sp_boxed_arr(h.keys())`) proved no overload
spelling compiles, because `h.keys` answers `Array(Int64) | Array(SpValue) |
Array(String)` and a `forall T` restriction is not dispatched over a union argument.
All four are parked in BLOCKERS on the emitted-union member list.

Earlier (2026-11-21, phase n28 -- a generated attr writer's slot takes the shared
handle, +2 PASS, superseded by the phase above and written up in
`docs/internals/crystal-backend.md`): `attr_writer :code` creates the slot in the
emitter and leaves no write node for `cr_scan_ivar_written_spstr` to walk, so a slot
fed only through the writer stayed un-widened. `cr_scan_attr_writer_slots` marks
`c<owner>@<name>` from the CALL SITE: a `name=` call with one argument, receiver
statically a program class, its chain GENERATING `attr_accessor`/`attr_writer` for
that name (a program-written `def name=` wins the walk and stays with the parked
virtual-dispatch rung), and the argument a shared handle by the four predicates the
ivar walk already uses or a local bound to one. A generated writer needs NO parameter
annotation -- both targets emit `def a=(v)` bare, so Crystal reads the parameter's
type off the widened slot. `test_attr_assign_value_arg_mutates` and
`test_attr_assign_value_overridden_writer` BUILDFAIL->PASS, manifest delta 2 rows.
That turn also re-triaged all 104 baseline BUILDFAILs
(`/tmp/opencode/exp/n28/triage.tsv`): 99 error / 3 build / 2 emit-fail, 14 naming
`SpStr`, four in the setter/ctor family -- the two landed there plus
`share_stub_raise_target_handle` and `string_handle_initialize_arms`, both parked.

Earlier (2026-11-21, phase n27 -- the `chomp!` separator and `scrub!` replacement
are their TEXT, +1 PASS, superseded by the phase above and written up in
`docs/internals/crystal-backend.md`): `cr_emit_str_text_arg` hands a `chomp!`
separator / `scrub!` replacement over with `to_s` when the value is the shared
buffer (asked THROUGH the binding's value, because the analyzer types the binding
as the String it reads), and `sp_str_scrub_bang` gained `sp_mut_chomp_b`'s
fallback arm for the nilable `@s : String | SpStr?` receiver -- that arm is a
CRASH if reached with an `SpStr` (its untyped overload recurses, `Stack overflow`,
rc=11), so no call site may reach it that way. `scrub!`'s BLOCK form stays refused
-- no corpus program asks for it.

Earlier (2026-11-21, phase n26, superseded by the phase above and in
`docs/internals/crystal-backend.md`): **a `String +` on the shared handle
answers a fresh String; the in-place bang block sees its receiver** (+1 PASS):
the `String, not SpStr` BUILDFAIL family was triaged over ALL 104 baseline
BUILDFAIL programs (emit each, `crystal build --no-codegen`, record the
compiler's first error) in
`experiments/2026-11-21-string-not-spstr-triage.md`; exactly one member closes
without a parked model. `test/inline_block_operands_not_held.rb` had two seams,
each hand-patch-proved necessary: `+` between two possibly-mutable Strings is
emitted through `sp_str_plus` whenever EITHER operand is the shared buffer
(`cr_value_is_spstr`/`cr_read_is_spstr`) — Crystal's `String#+` has no SpStr
overload and `SpStr#+` answers the BUFFER where Ruby's `+` answers a fresh
String, which is also what an inlined block body needs (Crystal restricts
`SpStr#gsub!`'s block to `String -> String`) — and `SpStr#sub!`/`#gsub!` now
build the replacement BEFORE `@io.clear; @io << n`, because Crystal ran the block
against an already-emptied receiver: `u = +"pq"; u.gsub!(/q/) { u.size.to_s + .. }`
printed `p0qXY` where CRuby prints `p2qXY`. Target byte-identical to CRuby; the
bang overloads sit in the unconditional prelude so the manifest re-hashes for all
2,310 emitted programs (0 emit<->refuse transitions; precedent n577/n886) and the
driver's next run must be FULL. The 160-program affected population (`sub!`/
`gsub!` mentions plus the `sp_str_plus(` emitters) re-ran through the corpus harness:
114 PASS / 4 BUILDFAIL / 2 DIFF / 40 REFUSED with **0 baseline-PASS regressions**
and exactly the target as transition. HEAD reads **PASS 2,174 / DIFF 34 /
EXITDIFF 2 / BUILDFAIL 100 / REFUSED 6,849 expected**. Gate green: agree=129
refuse=16 diverge=0, manifest 2,310 emitted / 9,159, inventory clean at 34 rows.
Recorded in `experiments/2026-11-21-string-not-spstr-triage.md`.

Earlier (2026-11-21, phase n23, superseded by the phase above and in
`docs/internals/crystal-backend.md`): **phase n23 — an Array read coerces a `to_int` index; the adoption's recorded
exposure `test_unreferenced_class_beside_used_class` emitted
`[10, 20, 30, 40, 50][ch]?` where `Child#to_int` answers 4, and Crystal rejects
that ARGUMENT at COMPILE time (`expected argument #1 to 'Array(Int64)#[]?' to be
Int or Range, not Child`), so the CALL SITE routes: `cr_index_needs_to_int`
decides statically which index kinds Crystal's `Int or Range` overload list has
no entry for (an Integer and every Range kind compile; POLY/UNKNOWN stay with
`sp_arr_at_1`, whose answer must cover the slice; a user object, Float, String,
Symbol, nil, Bool or container does not), and those read through `sp_arr_at_i` —
the existing `sp_slice_bang_int` `to_int`/TypeError coercion with Ruby's
negative-index rule and nil-for-a-miss, answering the scalar because the kind
proves no Range. The program's second seam, measured INDEPENDENT by hand-patching
the emitted file: a `def (obj).m` synthesizes `<Host>__sg_N` and Crystal's
default `inspect(io)` bakes `{{@type.name}}` into the text, so the class is
reopened with `to_s(io)`/`inspect(io)` that run `super` through `String.build`
and cut the name at `__sg_`, gated off when the host chain defines `to_s` or
`inspect`. Target byte-identical to CRuby; manifest delta exactly 8 programs (the
6 `uses_arr_slice_idx` prelude users plus the 2 `__sg_` programs), and all 8 with
the host-defines-`to_s` canary re-ran: 7 PASS, `test_case_when_matcher_any_subject`
held DIFF, `test_float_range_index_boxed` held BUILDFAIL, **0 regressions**. HEAD
reads **PASS 2,169 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 103 / REFUSED 6,851**. The
assigned item — gating `sp_ruby_class_name` — is DEAD: all 2,308 emitted programs
reference it, so the prize is 0 PASS. Gate green: agree=129 refuse=16 diverge=0,
manifest 2,308 emitted / 9,159, inventory clean at 34 rows. Recorded in
`experiments/2026-11-21-singleton-name-and-to-int-index.md`.

Earlier (the adoption `20261121-030624`, superseded by the phase above and in
`docs/internals/crystal-backend.md`): **corpus run `20261121-030624` is the
baseline** — a FULL loop-owned run (`kind=full`, head `ed774b90e`, clean tree,
9,159 programs, Crystal 1.19.1 / ruby 4.0.9) reading **PASS 2,168 / DIFF 34 /
EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,851**. `test/crystal_corpus_baseline.txt`
is re-baselined IN PLACE from it — same 9,159 keys in the same order, 20 status
rows changed: the EIGHTEEN PASS gains of n7–n19 (n7 `file_open_poly_mode`,
n8 `poly_io_value_names`, n10 `class_method_bare_new_builds_descendant`, n11
`issue_2996`/`issue_3127`/`issue_3128`, n12 `setbyte_nul_bytes`/`bundle_string_c`,
n13 `string_splice_repeated_gc`, n14
`issue_3325_poly_str_shl_store`/`issue_3327_strbuf_push_typed_array`, n15
`reader_alias_takes_handle`, n16 `bundle_classd_43`, n17
`shared_handle_arg_keeps_object`/`string_global_handle_param`, n18
`value_leaves_rescue_modifier`/`typed_array_held_into_boxed_param_store`, n19
`invalid_utf8_split_one_and_setbyte`) and two REFUSED→BUILDFAIL exposures
(`unreferenced_class_beside_used_class`, `user_eq_hash_operand`). **0 PASS
regressions**; `crystal_corpus_gate.sh` PASSes against the new baseline and
`crystal_diff_inventory.sh` is clean at 34 rows (28 structural, 6 environmental,
0 fixable) — both owed rows (`test_comparator_block_arity` sort-order,
`test_array_concat_typed_nil_operand` nil-extension) were already recorded, so
none is added. n20, n21 and n22 moved no status, as measured. HEAD then equalled
the adopted run (phase n23 adds the +1 above), and `crystal_status.sh --check`'s
stale-ledger and missing-full-run warnings are retired by this `measured=` stamp.

Earlier (n22, superseded by the adoption above and in
`docs/internals/crystal-backend.md`): **phase n22 — a conversion failure names its VALUE**,
0 PASS: a latent divergence closed plus one wrong answer fixed): n21's frontier
item, measured before editing. The `TypeError` texts interpolated the operand's
CRYSTAL class, so `s += [1]` said `Array(Int64)` where CRuby says `Array`,
`File.join(["a", 1])` said `Int64` where it says `Integer`, `sleep [1]`
`Array(Int64)`; and `File.join(["a", String.new("b")])` was a wrong ANSWER —
`no implicit conversion of SpStr into String` where Ruby prints `a/b`. CRuby
spells that name one way (`conversion_fail`: `nil`/`true`/`false` their literal,
anything else its class), which is `sp_conv_name`; it was trapped inside the
`uses_int_conv` block, so it now travels with its FIRST user
(`cr_prelude_conv_name_def` + `conv_name_emitted`), the n21 shape, and the fact
"a mutable `SpStr` is a String" moved into `sp_ruby_class_name` — one place per
decision. Seven sites: `sp_exit_status`, `sp_str_plus`, `sp_sleep` (which also
needed the `class TypeError` declaration: a lone `sleep <union>` was
`undefined constant TypeError`), `sp_to_int_arg`, `sp_slice_bang_int`,
`sp_file_join_add` (+ the `SpStr` overload) and the `count` arm, whose local
`sp_count_arg_name` said `an instance of X` in a conversion message and is
deleted. The exception, measured: `Hash#to_h`'s `wrong element type X at i`
names the CLASS (`NilClass`, `TrueClass`), so `sp_to_h_class` keeps its arms and
only its fallback became `sp_ruby_class_name`. `sp_ruby_class_name` is
UNCONDITIONAL, so this is a whole-corpus re-emission: manifest delta 2,308 of
2,308, refused unchanged at 6,851; gating it is the next item (its first user is
inside `CR_RUNTIME`'s `sp_box_send` `<<` arm). 388-program validation subset
(every emitted program whose CRuby answer names an error or a core class, plus
the mutable-String/conversion shapes): 362 PASS / 20 BUILDFAIL / 4 DIFF / 2
EXITDIFF and NO row move — its two BUILDFAIL→PASS rows are n17's and n19's
already-credited gains against the stale adopted row. Seven probes are
byte-identical to CRuby; two stop at unrelated seams (the `[i]` `to_int`
coercion, `"abc".count(<union>)` `Char#in_set?`) and are carried as debt. HEAD
reads **PASS 2,168 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,851** —
unchanged by design (2,150 measured at `20261120-054418`, +18 PASS across n7-n19,
+0 n20, +0 n21, +0 n22). Gate green: agree=129 refuse=16 diverge=0, manifest PASS
(9,159 / 2,308 emitted), inventory clean at 34 rows. The FULL measurement it
called for ran as `20261121-030624` and is adopted above, so those counts are now
the baseline rather than a prediction.
See `docs/internals/crystal-backend.md` phase n22 (and n21) and
`experiments/2026-11-21-typeerror-value-names.md`.

Earlier (n19, superseded by n22 above and in
`docs/internals/crystal-backend.md`): **phase n19 — the split helpers read the
mutable String's buffer**, 1 PASS: `test/invalid_utf8_split_one_and_setbyte.rb` binds
`s = String.new("a\xff,b")` and `t = "é".dup` — both the shared-mutable `SpStr`
since n12/n16 — and only READS them, through `split`. The analyzer types a
mutable String `TY_STRING`, so the call took the `TY_STRING`-gated helper arm and
the emitter, which alone knows the receiver is the buffer, died at
`expected argument #1 to 'sp_regex_split' to be String, not SpStr`.
`cr_emit_str_subject` emits `(<recv>).to_s` for exactly that case at the two
gated arms (`sp_ruby_split`, `sp_regex_split`) — the answer the union arm's
`when SpStr` branch already gives — and read-only `split` is where it is safe:
Ruby's value is a fresh Array of fresh Strings, so no identity question arises
(the parked mutable-String VALUE sites are where the handle must stay live).
Manifest delta exactly ONE row (2,308 emitted, unchanged); the whole 222-program
`split` population re-ran and moves 62 → 63 PASS with exactly one transition,
0 PASS regressions and 0 new DIFF. A fresh emit-and-build of all 104 BUILDFAIL
programs counts five `String, not SpStr` errors, so the family is named; the
other split member (`test_rescue_modifier_empty_container`) is multi-seam. HEAD
reads **PASS 2,168 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 104 / REFUSED 6,851**
(2,150 measured at `20261120-054418`, +1 n7, +1 n8, +1 n10, +3 n11, +2 n12,
+1 n13, +2 n14, +1 n15, +1 n16, +2 n17, +2 n18, +1 n19). Gate green: agree=129
refuse=16 diverge=0. See `docs/internals/crystal-backend.md` phase n19 and
`experiments/2026-11-20-split-spstr-subject.md`.

Earlier (n15, superseded by n16-n19 above and in
`docs/internals/crystal-backend.md`): **phase n15 — the fresh String crosses a
constructor argument**, 1 PASS. rung (1) of n12's list. `Binned.new("\0" * 4)` and
`Owner.new("\0" * 4)` hand the builtin's fresh String straight to `.new`, so the
ivar slot is the object's only name; the parameter was not marked, the
initializer stored a copy, and the mutation through a reader alias
(`w = binned.bytes; w.setbyte(1, 7)`) was lost — both refused. Admitting
`cr_call_is_fresh_str_build` wherever a parameter mark propagates measured
**58 programs moved and nine baselined PASSes regressed** (a forwarding
parameter's `String | SpStr` spelling breaks its concrete instantiation), and
constructor sites alone still regressed `test_poly_recv_default_value_type`
(`P.new(@b + sep)` widens `@b`, and `@b + sep` is untypeable against
`String | SpStr`). The landed gate is the place Ruby's shared mutation is
OBSERVED: the callee is the class's own `initialize`, it stores that parameter
into an ivar, and that ivar is a String mutator's receiver — directly
(`@buf.setbyte(i, v)`) or through a local bound from its read or a zero-argument
reader of the same name (`cr_ctor_param_ivar_is_mutated` +
`cr_ivar_mutated_observed`); `cr_emit_arg1` wraps the argument in `SpStr.wrap`
through `cr_arg_site_is_spstr`, which re-asks the same question from the call
node so annotation and wrap cannot disagree. Manifest delta EXACTLY 2 rows —
2,305 -> 2,307 emitted, both previously refused:
`test_reader_alias_takes_handle` REFUSED -> **PASS** byte-identical to live
CRuby, and `test_shared_handle_arg_keeps_object` REFUSED -> BUILDFAIL at its
pre-existing boxed-container `<<` seam (HEAD's emission carries the identical
`io.<<("<div>")` line and fails identically). 0 PASS regressions, no new DIFF,
inventory clean at 34 rows. HEAD reads **PASS 2,162 / DIFF 34 / EXITDIFF 2 /
BUILDFAIL 109 / REFUSED 6,852** (2,150 measured at `20261120-054418`, +1 n7,
+1 n8, +1 n10, +3 n11, +2 n12, +1 n13, +2 n14, +1 n15). Gate green: agree=129
refuse=16 diverge=0. See `docs/internals/crystal-backend.md` phase n15 and
`experiments/2026-11-20-fresh-string-ctor-arg.md` (the three measurements above,
the part-(d) residual).

Previous: **phase n14 — pushing the mutable String stores its snapshot**
(2 PASS): `@cookies.push(line)` stores Ruby's SAME object where Crystal cannot
hold an `SpStr` in an `Array(String)`; widening the carrier is the family
iteration 707 measured at 1 PASS for 10 exposures and breaks the READ side too,
so the push stores the String the buffer HOLDS (`push(line.to_s)`) under
`cr_spstr_push_snapshot_ok`, the program-wide proof that nothing changes the
buffer afterwards — a read in another lexical `def` names that def's own local,
a String mutator must run BEFORE the push, a new-value operator or a Kernel
printer only renders, and any other role refuses because the handle escapes.
Both aliasing probes fail CLOSED. Manifest delta exactly 2 rows (n12's two
exposures), both BUILDFAIL -> PASS byte-identical, 0 PASS regressions. See
phase n14 and `experiments/2026-11-20-spstr-push-into-typed-array.md`.

Previous: **phase n13 — the mutable String's byte-indexed read is its buffer's
snapshot** (1 PASS): `SpStr` — the shared-mutable buffer
the n1/n5a/n7/n12 rungs produce — carried `bytesize`, `[]`/`[]=` and its
mutators but NO byte-indexed read, so `byteslice` on one was a build error. The
33-program `byteslice`/`byte_slice` census (baseline 6 PASS / 1 BUILDFAIL /
26 REFUSED) showed every REFUSED member stops on another first obstacle, so this
rung's gain is the one BUILDFAIL: the receiver is proven by `cr_spstr_mutator_recv`,
and Ruby's `byteslice` answers a NEW mutable String (probed, and shown live in
the target: `setbyte` on the slice leaves the receiver alone), so the pair and
Range forms emit `(recv).to_s.byte_slice?(...)` and the one-index form
`sp_byteslice1((recv).to_s, i)` — the buffer's CURRENT bytes, copied. `nil_ok` is
cleared around that receiver read because Ruby raises for a nil receiver where
`nil.to_s` would answer `""` (iteration 881's `sp_mut_slice` trade-off), and a
nilable or union receiver keeps its path. Manifest delta is exactly 1 row — one
hash change, 2,305 emitted unchanged: `test_string_splice_repeated_gc`
BUILDFAIL -> PASS,
byte-identical to live CRuby, and a 40-program subset (this family plus n12's)
moves that one row — n12's two PASSes and its two exposures unchanged, 0 PASS
regressions. Inventory clean at 34 rows.
HEAD reads **PASS 2,159 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 6,854**
(2,150 measured at `20261120-054418`, +1 n7, +1 n8, +1 n10, +3 n11, +2 n12,
+1 n13). Gate green: agree=129 refuse=16 diverge=0.
See `docs/internals/crystal-backend.md` phase n13 and
`experiments/2026-11-20-spstr-byte-indexed-read.md` (the CRuby-vs-Crystal
34-label semantics table, the live mutation interplay, and the two residuals).

Previous: **phase n12 — the String a builtin just built is the mutable buffer**
(2 PASS, 3 exposures): `s = +"\0" * 4` / `"ab" + "cd"` / `[1,2].pack("C*")` binds
a String the BUILTIN built, which is typed `TY_STRING` and emitted immutable, so
every in-place mutator on the local was refused. `cr_call_is_fresh_str_build` now
claims such a `+`/`*`/`pack` call and `cr_local_write_is_fresh_str_build` requires
that EVERY write to the mutated local is one, so the arm emits `name =
SpStr.wrap(<expr>)` and registers it in `spstr_locals` (copying at each use was
rejected: a mutator would hit a COPY). Manifest delta exactly 5 rows, all
previously refused: `test_setbyte_nul_bytes` and `test_bundle_string_c`
REFUSED -> PASS, plus three REFUSED -> BUILDFAIL exposures — `Array(String)#push`
handed an SpStr for `test_issue_3325_poly_str_shl_store` and
`test_issue_3327_strbuf_push_typed_array` (iteration 429's twin, now the next
item) and `undefined method 'byte_slice?' for SpStr` for
`test_string_splice_repeated_gc` (closed by n13).

Previous (2026-11-20 -- **phase n10 — an interpolated `.class` renders Ruby's
name**, 1 PASS): the `class` sole-obstacle bucket was censused BY OFFENDING LINE
into four receiver shapes, and the one gap among the landed rungs (548 module,
622 method-tail, 758 fresh-literal cast, 790 `<=>`) is the string INTERPOLATION:
`cr_emit_interp_parts` already reads the interpolated expression as a render
position for nil but never sets `ctx.class_render`, so `"#{x.class}"` fell through
to the allowlist refusal while `p x.class` and `x.class.to_s` rendered through the
`SpClassName` shim. One flag, saved/restored as the print arguments do, and
because `cr_emit_expr_raw` clears the ambient context for children it reaches only
the expression that IS the interpolated value. Manifest delta is exactly 5
programs (2,294 -> 2,297 emitted) — which is the whole blast radius: 1 REFUSED ->
PASS (`test_class_method_bare_new_builds_descendant`), the two interpolation
canaries `test_object_reopen_implicit_self` and `test_super_to_object_method`
re-emit and HOLD, and two REFUSED -> BUILDFAIL exposures each at its own unrelated
seam (`test_unreferenced_class_beside_used_class`: `Array(Int64)#[]?` given a
`Child`; `test_user_eq_hash_operand`: `Expect.new` wants `SpValue`). The other 21
`class` programs are all the parked class-VALUE model. 0 PASS regressions, 0 new
DIFF, inventory clean at 34 rows. HEAD reads **PASS 2,153 / DIFF 34 / EXITDIFF 2 /
BUILDFAIL 108 / REFUSED 6,862** (2,150 measured at `20261120-054418`, +1 n7, +1
n8, +1 n10). Gate green: agree=129 refuse=16 diverge=0. See
`docs/internals/crystal-backend.md` phase n10 and
`experiments/2026-11-20-class-interp-render.md` (the census table and commands).

Previous (2026-11-20 -- **phase n8 — the boxed IO value**, 1 PASS): a `File`
value stored in a boxed container now travels as a `SpBox`-wrapped value instead
of dying at `sp_box` (`SpValue::Raw` is NOT widened — every exhaustive `case`
over it would need an arm). The emitter asks the analyzer
(`comp_ntype(...) == TY_IO`) at the five box/store sites, so the gated runtime
tail lands in exactly the one corpus program that boxes an IO: the manifest delta
is that one hash row. `test_poly_io_value_names` BUILDFAIL -> PASS,
byte-identical, 0 PASS regressions — all 49 baselined-PASS programs among the
433 that mention `File.`/`IO.` re-ran PASS (49/49), and the two programs this
rung and n7 turned from REFUSED are still recorded REFUSED in the stale
committed baseline. HEAD reads **PASS 2,152
/ DIFF 34 / EXITDIFF 2 / BUILDFAIL 106 / REFUSED 6,865** (2,150 measured at
`20261120-054418`, +1 n7, +1 n8). Gate green: agree=129 refuse=16 diverge=0.
See `docs/internals/crystal-backend.md` phase n8 and
`experiments/2026-11-20-boxed-io-value.md` — which also records the CONCURRENT
WRITER hazard hit this turn (a second `agent_loop.sh` + `crystalizer` session
working the same item in this checkout; verify from a rebuild, never a shared
`/tmp` path, and commit explicit paths).

Previous (2026-11-20 -- **the bookkeeping ratchet, phase r1**; no emitter
change, so every count below stood): the ledger had rotted for five days while
the gate stayed green, because every gate leg was a SHAPE check and a stale but
self-consistent baseline passes all of them. Four holes closed, each measured:
`crystal_corpus_delta.sh` now records `provenance.tsv` (`kind=`, `head=`,
`dirty=`, `finished=`) beside `COMPLETE`, outside `env.txt` so the delta cache key
is untouched; `crystal_status.sh --check` adds FRESHNESS assertions (newest run
<= 24h, <= 10 emitter commits ahead of it by ANCESTRY, the newest run's own DIFFs
all classified, newest full run <= 7 days) and fails when STATE.md's claim line
does not parse; the driver escalates an unclassified DIFF like a regression,
records adoption debt in `.agent-loop/ADOPT` (the HANDOFF leads with it), and
triggers the corpus on the measurement's AGE or the emitter work since it
(`LOOP_CORPUS_MAX_AGE_H` 20, `LOOP_CORPUS_MAX_COMMITS` 10, full at
`LOOP_CORPUS_FULL_MAX_AGE_H` 168) instead of `i % N`, which a relaunch reset.
The claim is now a machine line under this header. Adoption policy settled: a
COMPLETE delta run qualifies (its `env.txt` fingerprint is in the cache key) and
a full run is the weekly backstop. See
`docs/internals/crystal-backend.md`, phase r1.

Previous (2026-11-20 -- **the loop is STOPPED**, `.agent-loop/STOP`):
iteration 17's reconciliation turn committed the phase-n7 work that was in
flight as `b4c2f986b` after a green gate, and then the driver -- plus the
iteration-17 turn it had already spawned -- was terminated so no further
iteration started. The tree is clean and everything below is committed. The
bookkeeping the stop found overdue is fixed in this same stop commit:
`test/crystal_corpus_baseline.txt` is re-baselined in place from corpus run
`20261120-054418` (the first run after n5d-n7 -- 1,991 -> **2,150 PASS**, 170
status rows changed, 0 regressions), and the two DIFF rows owed at the next
adoption are added: `test_gc_root_fixed_param_arg` (`boxed-slot`, structural --
`Add`'s POLY ivars emit `@l : SpValue`, so its reader hands the box to
`node.is_a?(Num)` and `visit` answers 0) and
`test_array_concat_typed_nil_operand` (`nil-extension`, structural -- newly
emitted by the n5/n6 rungs, its `rows[2]` past-the-end read now raises Crystal's
`IndexError` at startup where Ruby answers nil, so the `concat` arm never reaches
Ruby's `TypeError: no implicit conversion of nil into Array`). The inventory is
clean at **34 rows (28 structural, 6 environmental, 0 fixable)**. Counts at HEAD:
**PASS 2,151 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 107 / REFUSED 6,865** expected
(n7's one gain is newer than the measured run), manifest 2,294 emitted / 9,159,
gate green. To resume: remove `.agent-loop/STOP` and relaunch
`bash scripts/agent_loop.sh`; `## NEXT` still names n8, the boxed IO value.

Previous (driver iteration 14 of this loop run -- **Ruby's Float
constants, and Integer has none, phase n6**): `cr_const_remap` answers a Ruby
class constant with an exact Crystal spelling, so Ruby's remaining numeric
constants join the `File::LOCK_*` / `Float::INFINITY` precedent:
`Float::MAX`/`MIN`/`EPSILON` emit their literal values (Crystal's own
`Float::MIN` is the MINIMUM, so Ruby's least-positive-normal needs the literal),
and `Integer::MAX`/`MIN` raise Ruby's `NameError: uninitialized constant
Integer::MAX` through the gated `SpNamedError`, because Ruby's Integer is
arbitrary precision and has no constants while Crystal's `Int::MAX` answers a
number -- silently the wrong answer. The raise registers the prelude, so the
remap takes a `CrGen *`, and a program that declares its own `class Integer`
keeps its constants: `test/float_limit_constants` REFUSED -> PASS,
byte-identical, over a manifest delta of exactly ONE program -- 2,286 emitted /
6,873 refused, no new DIFF, no exposure. The three sibling mappings were landed
in full and MEASURED OUT: mapping all of them moves 14 programs and returns
**1 PASS / 4 DIFF / 9 BUILDFAIL**. `Float::NAN` is the whole DIFF set (the four
programs ask what NaN *does*: clamp, `%f`, sort, Range); the `Process::CLOCK_*`
ids carry Ruby's number but `Process.clock_gettime(1_i64)` does not build (Crystal
takes a `Time::Clock`); and `File::RDONLY` fails `expected argument #2 to
'Crystal::System::File.open' to be String`. Those two rungs are the next items.
The frontier was rebuilt correctly this turn (an obstacle is one
`spinel-crystal-why:` line, and a program's count is its DISTINCT reasons):
**1,035 sole-obstacle programs**, 24 of them with an unknown-constant obstacle
that is not Float/Integer -- 5 `Process::CLOCK_*`, 5 `Signal`/`Signame`, 4
`IO::WaitReadable`/`EAGAIN`, 2 `IO::SEEZEND`, plus a long tail of program-declared
constants that are refused by the missing-constant catch-all. Counts at HEAD:
**PASS 2,144 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 106 / REFUSED 6,873** expected,
manifest 2,286 emitted / 9,159. `experiments/2026-11-20-ruby-class-constant-values.md`.

Previous (iteration 13 of this loop run -- **a Range
argument is effect-free, phase n5j**): `cr_frz_operand_pure` stopped at literals,
plain reads and container literals of those, so a `RangeNode` counted as an
argument with an effect and `polys.slice!(2..4)` vetoed the whole frozen program.
Building a Range stores its endpoints and calls nothing, so a Range is pure
exactly when both endpoints are (an absent endpoint is the `id < 0` case, already
pure): `test/poly_slice_bang_recv_root` REFUSED -> PASS, byte-identical, over a
manifest delta of exactly ONE program -- 2,285 emitted / 6,874 refused, no new
DIFF, no exposure, the first frozen-model step of this run with none. The rest of
n5i's rung (bind every effectful argument in a temp before the check) was
implemented in full and MEASURED DEAD: two builds one line apart show the target
PASS rides on the Range arm alone, and the allowance's one extra program
(`test/each_with_index_map_interp_handle`, REFUSED -> BUILDFAIL on
`sp_nil_recv(r, "[]")[0].<<("!")`: `undefined method '<<' for String`) binds no
temp -- across all 9,159 programs the binding arm fires for zero, so ~90 lines of
emitter surface plus one exposure buy no PASS. Its two guards (no block when an
argument binds; no argument holding another mutation wanting a binding) and the
temp spelling are recorded in the note instead. Counts at HEAD: **PASS 2,143 /
DIFF 34 / EXITDIFF 2 / BUILDFAIL 106 / REFUSED 6,874** expected, manifest 2,285
emitted / 9,159. `experiments/2026-11-20-frozen-argument-temps.md`.

Previous (iteration 12 of this loop run -- **the RUNTIME
frozen check on a container mutator, phase n5i**): n5h's census said the
container-freeze bucket is not a proof problem but a WHOLE-PROGRAM veto --
`cr_scan_container_freeze` turns the model off for any mutator whose receiver
nothing can prove frozen, and over the 6,878 refused programs **158** mention
`freeze` and 103 of them are vetoed by such a mutator (`<<` 72x, `shift` 52x,
`concat` 20x, `delete` 16x, `push` 12x, `merge!` 8x, `sort!`, `pop`, `replace`,
a block-form `delete_if`/`select!`/`map!`). The third way is to ask at run time:
`cr_frz_checked_mutator` claims the call and the emitter spells the receiver
`SpFrz.check(<recv>)`, where `check(o : T) : T` consults the identity registry,
raises Ruby's `can't modify frozen Array: [1, 2]` and answers its argument. The
measurement that sets the gate: CRuby evaluates receiver, THEN arguments, then
runs `rb_ary_modify_check` inside the body (`[1,2].freeze.concat(side)` prints
`side ran` first; the check does precede the block, and fires on an empty
receiver), so the emitted check lands one step early and is invisible only for an
effect-free argument -- hence `cr_frz_operand_pure` on every argument and the
refusal of a splat/keyword/block-pass one. The handoff's narrower framing (claim
the ZERO-ARGUMENT names only) was measured and discarded: that build emits 2,281
programs, byte-identical to HEAD's manifest, i.e. it buys NOTHING. The check
wraps the receiver's EMISSION (node-id-keyed `g->frz_check_recv` around
`cr_emit_call_inner`, applied in `cr_emit_expr`), because `a.slice!(0, 1)` emits
`sp_slice_bang2(a, 0_i64, 1_i64)` -- the receiver sits inside the helper's
argument list. `test/array_frozen_slice_bang` REFUSED -> PASS, byte-identical,
over a manifest delta of exactly three programs, all previously refused (2,284
emitted / 9,159): the other two are exposures at unrelated seams
(`map_bang_fresh_receiver` BUILDFAIL on `sp_match_p`'s union argument;
`array_concat_typed_nil_operand` DIFF on the out-of-range `rows[2]` read -- its
inventory row is OWED at the next adoption). The 158-program bucket, all REFUSED
in the baseline, re-ran: 1 PASS / 1 DIFF / 1 BUILDFAIL / 155 refused, 0 PASS
regressions. Gate green: reject-test PASS, manifest PASS, inventory clean at 32
rows, ledger agree=129 refuse=16 diverge=0. The two remaining generalizations
were probed the same turn with env-gated builds: accepting a POLY receiver buys
**0** programs (dead end); claiming IMPURE arguments buys 5 and measures 1 PASS
(`poly_slice_bang_recv_root`) beside 4 BUILDFAILs -- and only if each argument is
bound in a temp BEFORE the check, which is item n5j.
`experiments/2026-11-19-frozen-runtime-receiver-check.md`. Counts at HEAD:
**PASS 2,142 / DIFF 34 / EXITDIFF 2 / BUILDFAIL 106 / REFUSED 6,875**.

Last updated: 2026-11-19 (driver iteration 10 of this loop run -- **the frozen
Array index store, phase n5g**): the assignment named as this turn's item, Ruby's
frozen bit on a container ELEMENT, was DISPROVED by a census before any code --
over the 2,279 emitted programs ZERO refuse `freeze` (both frozen arms answer),
and none of the 16 sole-obstacle container-freeze programs has the element
shape. The census did name the real gap: `cr_frz_hash_store`, the one write site
`cr_scan_container_freeze` lets a frozen container through for, claimed only a
Hash, so `[1,2,3].freeze[0] = 9` was vetoed as "unsupported assignment to a
frozen container" and the program refused. The helper is now
`cr_frz_index_store` (Array/Hash receiver, the Array twin spelling Ruby's
`no implicit conversion of Symbol into Integer` TypeError), and its scan and
emit sites claim an Array store only for a NON-NEGATIVE INTEGER LITERAL index:
CRuby 4.0.9 checks the frozen bit before the index conversion (so `a[1.7]=3`,
`a[true]=3` and a `to_int` object all raise FrozenError and `to_int` never
runs -- `a[-1]` is the one shape that would print the wrong message), and past
the end it grows the array, which the parked nil-extension rung owns, so the
literal gate answers `>= 0` and refuses the program otherwise.
`test/frozen_array_error_inspect` (the 2026-09-24 four-store reproducer) goes
REFUSED -> PASS, byte-identical to CRuby (`can't modify frozen Array:
[true, false, true]`, `[1, 2]`, `[1, "a"]`, `["x", "y"]`, `true`); manifest
delta exactly that one program (2,280 emitted / 9,159). Gate green: agree=129,
refuse=16, diverge=0, inventory clean at 32 rows. WARNING for the next turn:
untracked files vanish from this tree when another writer's commit lands -- the
two untracked `test/frozen_*.rb` files this turn started with are gone, and
this note's experiment file was truncated (re-verify a note after writing it;
see the churn paragraph in the experiment). Counts at HEAD:
**PASS 2,140 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 105 / REFUSED 6,879**.
No difference-ledger case: the corpus program is this rung's guard, as for the
previous slice.

Last updated: 2026-11-19 (driver iteration 7 of this loop run -- **the
`String | SpStr` receiver on the index-write helpers**): the reader over a
mutable-String ivar hands out the object the `String | SpStr` slot stores, so
phase n5b's `c.name[0] = "X"` stopped only on the helper's overload set --
`expected argument #1 to 'sp_mut_aset' to be SpStr, not (SpStr | String)`. All
four index-write shapes now carry iteration 893's `s : String | SpStr` arm (the
`is_a?(SpStr)` dispatch, Ruby's `NoMethodError` for the immutable arm: a plain
Crystal String cannot be written in place, and a silently dropped store is a
hidden divergence). Building the patch named the second,
**latent** half: `class NoMethodError < NameError` is emitted from a gate over a
hand-written `uses_*` list that never included `uses_mut_aset`,
`uses_mut_insert`, `uses_mut_prepend` or `uses_mut_prepend_n`, so 893's and
792's raising union arms already reference a constant many programs never
declare. **1 BUILDFAIL -> PASS** (`test_string_ivar_reader_alias`,
byte-identical) over an exactly 11-program manifest delta: its seven baselined
PASSes all held, three BUILDFAILs held at their own next seam, 0 new DIFF, and
nothing was newly emitted or refused (2,278 / 6,881 unchanged) -- so a delta run
now re-verifies only those 11 programs. New ledger case
`mutable_string_reader_index_write`; gate green: agree=128 refuse=16 diverge=0,
inventory 32 rows clean. Counts at HEAD: **PASS 2,138 / DIFF 33 / EXITDIFF 2 /
BUILDFAIL 105 / REFUSED 6,881** expected. Next item: the String/Range-key `[]=`
in STATEMENT position on that same union receiver (the helper arms are ready;
the emitter sends only VALUE position through them).
`experiments/2026-11-19-mut-aset-union-receiver.md` carries the probe, the
class-gate measurement and the 11-program run.

Last updated: 2026-11-19 (driver iteration 6 of this loop run -- **BASELINE
RESTORE: `Math.lgamma`'s sign at a negative integer pole**): the run
`20261119-094104` failed the corpus gate with two regressions,
`test_issue_3016` and `test_issue_3116` PASS -> DIFF, and both are restored --
**2 DIFF -> PASS**, 0 other status moves across the 5 corpus programs that
mention `lgamma` (2 PASS + 1 PASS held + 1 PASS held + 1 REFUSED held, exactly
the baseline), 0 new DIFF. The cause is iteration 886's premise being measured
wrong: `sp_lgamma_sign` answered **-1 at every negative integer pole**, but the
oracle (`ruby 4.0.9`) answers **+1 at every one of them** (`-1e17`, `-1e300`
included) and `-1` at `-0.0` only -- which is what the two committed
`.expected` files already recorded and what the run's own `ref.out` said. The
pole arm is now `return 1 if f == x` and stays ahead of the interval arm's
`f.to_i`, which would overflow at `-1e300`. A 23-value probe program is
byte-identical to CRuby. `sp_lgamma_sign` is in the **unconditional prelude**,
so the manifest re-hashes all **2,278 emitted** programs (no hash/`-` flips;
emitted/refused still 2,278 / 6,881) and the driver's next delta run can reuse
no verdict. Gate green: agree=127 refuse=16 diverge=0, inventory 32 rows clean,
the run's unclassified DIFFs drop from three to the one owed row. Counts at
HEAD: **PASS 2,137 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 106 / REFUSED 6,881**
expected. Also flagged in `## NEXT`: the committed baseline records only 1,991
PASS while the last two runs report 2,112 and 2,135 -- each adoption rewrites
only the rows its run changed, so the next adoption should rewrite all 9,159
rows from a 0-regression run. `experiments/2026-11-19-lgamma-pole-sign.md`
carries the sign table and the commands.

Last updated: 2026-11-19 (driver iteration 46 of this loop run -- **`String#prepend`'s
arity, and a mutator chain through an ivar**): 2 REFUSED -> **PASS**
(`test/issue_3339_zero_arg_string_mutators`,
`test/string_append_chain_prepend`, both byte-identical to CRuby), manifest delta
exactly those two programs (2,271 emitted / 9,159), 0 PASS lost, 0 new DIFF, and
0 status moves other than the two targets across the 368-program
`prepend`/`<<`/`append`/`concat` subset (92 PASS). Ruby's `concat`/`prepend` take
ANY number of arguments and with none are a no-op that answers the receiver;
Crystal's `SpStr` mutator takes exactly one and `String` has no `prepend`, so
both shapes were refusals with a lone program each. The multi-argument form is
`sp_mut_prepend_n` (one `concat` per argument, so every argument is converted
Ruby's way); the zero-argument form is the RECEIVER EXPRESSION with no call --
gated off any program that calls `freeze` (CRuby 4.0.9: `can't modify frozen
String: "a"` for `+"a".freeze.concat`) and off a program defining either name --
with the POLY/UNKNOWN receiver keeping its `sp_prepend_none` dispatch, so the
arms are disjoint. The chain program needed a second fact: `cr_value_may_spstr`
had no answer for a zero-argument read that is itself a mutator's receiver, so
`@s << "x"` was emitted as a `String` method and `r.prepend` was refused; asking
the "may" predicate and not `cr_value_is_spstr` keeps the `Array(SpStr)` element
choice intact. The subset's one REFUSED->BUILDFAIL row
(`test_array_concat_frozen_misfit_fallback`) re-emits with HEAD's exact hash, so
it predates this rung. Gate green: agree=126 refuse=16 diverge=0, inventory 32
rows clean. Counts at HEAD: **PASS 2,132 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 105
/ REFUSED 6,887** expected. `experiments/2026-11-19-string-prepend-arity.md`
records the CRuby probes and the hand-patch that isolated the ivar scan.

Last updated: 2026-11-18 (driver iteration 44 of this loop run -- **respond_to?
on a plain IO handle**): 1 REFUSED -> **PASS**
(`test/io_respond_to_winsize_no_console`, byte-identical to CRuby, manifest
delta exactly that program), 0 PASS lost, 0 new DIFF, 0 BUILDFAIL exposures.
No census carries Ruby's IO instance surface -- `builtin_arity.inc`'s 14 "IO"
rows are class methods and the instance rows are keyed "File" (missing 18 of
IO's own methods, adding File's) -- so `cr_respond_io_static` answers a literal
name from the MEASURED lists `cr_io_own_method_names`(77) +
`cr_enum_method_names`(61) + Object's public surface (each name checked against
the corpus's CRuby 4.0.9 on a pipe end), a computed name goes through the gated
`sp_io_respond_to`/`SpRespondIO` runtime table, and `cr_recv_is_plain_io`
claims only handles the emitter PROVES are Ruby IO -- stdio with no write to
them, `IO.new`/`open`/`for_fd`/`popen`/`sysopen`, an `IO.pipe` end (the masgn
target through the new `cr_local_masgn_write_value`), or a single-write local
bound to one -- because File/StringIO/ARGF/sockets share the analyzer's one
`TY_IO` kind. A program that requires "io/console" keeps the refusal, and the
stand-down had to move to the loader's registry (`sp_feature_required`): the
require leaves NO node in the table, so the node walk could never fire and the
probe shipped `false` where CRuby answers `true`. Gate green (agree=125
refuse=16 diverge=0, new `respond_to_io_surface` expect_agree row); the
17-program IO/`respond_to?` subset shows exactly the one move. Counts at HEAD:
**PASS 2,129 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 105 / REFUSED 6,890** expected,
manifest **2,268 emitted / 9,159**. The union-member shapes, the
program-override value model, the per-class exception dispatch (the next item)
and the class-value model stay refused on their named seams -- see
`experiments/2026-11-18-respond-to-io-surface.md`.

Last updated: 2026-11-18 (driver iteration 42 of this loop run -- **respond_to?
on a builtin receiver, from CRuby's own census**): 9 REFUSED -> **PASS** over
the 237-program respond_to? family subset (`test_respond_to_primitive`,
`test_respond_to_primitives`, `test_respond_to_nil_slot`,
`test_respond_to_send`, `test_time_respond_to`,
`test_nonnumeric_reflection_sign_predicates`,
`test_respond_to_static_enum_methods`,
`test_respond_to_toplevel_def_include_all` and the un-credited
`test_instance_eval_bare_object_methods`), all byte-identical to CRuby, with
0 PASS lost and 0 new DIFF. The static fold answers `recv.respond_to?
(:literal)` from the generated `builtin_arity.inc` facts rows (INCLUDED AS
DATA, the analyzer's own `.inc` style -- no shared source touched) plus
Object's generated public surface, the program's reopening of that class, a
program method on Object, and to the literal-true second argument Object's
private surface plus every top-level def; the census is complete for the
claimed kinds (measured against the corpus's CRuby), with the json/csv/
require-"time" hooks the rows carry denied per class and 4.0's Enumerable
to_set/chain/zip plus MatchData#values_at patched in. The BOXED arm
(`sp_respond_any`) gains the same census at run time (per-class SpRespond*
arrays plus the shared Object-surface array, the runtime class name
normalised from Crystal's Regex/SpStr/Array(Int64) spellings), and BOTH arms
stand down when the program defines its own respond_to?/respond_to_missing?.
The analyzer's respond_to? probes widen a nil local to TY_POLY, so the fold
narrows through cr_expr_definite_nil and a constant-index element read of an
unmutated literal -- fixing a LATENT BUG: iteration 812's definite-nil call
arm raised Ruby's NoMethodError for respond_to? ITSELF (a method nil HAS),
so `x = nil; x.respond_to?(:to_a)` shipped a raise where CRuby answers true.
Two REFUSED -> BUILDFAIL exposures landed at their real next seams
(`test_boxed_respond_to_size_values_at` stops at a.values_at(1) on the poly
element local; `test_poly_str_search_oint_beside_user_method` at the
now-taken String.include(anonymous module) branch, which Crystal
type-checks even though the folded condition leaves it dead). Manifest
delta 11 rows (9 new emits + the sp_respond_any user
test_singleton_parent_object_poly_dispatch, which re-emits and stays PASS);
the difference ledger's `p "a".respond_to?(:upcase)` row was promoted from
expect_refuse to expect_agree. Gate green (agree=123 refuse=16 diverge=0).
Counts at HEAD: **PASS 2,122 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 105 /
REFUSED 6,897** expected, manifest **2,261 emitted / 9,159**. The
union-member shapes (a disagreeing parameter, a ternary phi, a block
parameter over a mixed literal, a method-returned element read), the
program-override value model, the per-class exception dispatch, the IO
surface and the bare-call fold stay refused on their named seams -- see
`experiments/2026-11-18-respond-to-builtin.md`.


Last updated: 2026-11-18 (driver iteration 39 of this loop run -- **the
multi-argument `concat` on a plain String**): 1 BUILDFAIL -> **PASS**
(`test_string_concat_rebound_receiver`, byte-identical to CRuby). Crystal 1.21
removed `String#concat`, and `sp_concat_n` is instantiated per receiver type, so
a slot declared `String | SpStr?` (the generated initialize seeds nil) did not
build. A gated `String | SpStr` overload (`uses_concat_n_str`) appends by value
on the String arm and mutates in place on the SpStr handle, and it stays more
specific than the unrestricted generic so Array receivers keep their arm; a
nilable receiver (an ivar whose DECLARED slot carries `?`, via the new
`cr_ivar_recv_decl_nilable`) is wrapped in `sp_nil_recv(..., "concat")`, so
Ruby's NoMethodError is raised where the nil seed would otherwise be a Crystal
dispatch failure. Manifest delta is 8 programs (the `sp_concat_n` users whose
receiver may be a String); a targeted subset over the 11 `sp_concat_n` programs
reports 9 PASS / 2 BUILDFAIL, the target the only transition. The same turn
sized `test/srange_step_enum_roots` and deferred it (three pieces, two of them
an Enumerator value model -- see
`experiments/2026-11-18-concat-string-arm-and-srange-sizing.md`). Gate green
(agree=122 refuse=17 diverge=0). Counts at HEAD: **PASS 2,111 / DIFF 33 /
EXITDIFF 2 / BUILDFAIL 105 / REFUSED 6,908**, manifest **2,251 emitted /
9,159**.

Last updated: 2026-11-18 (driver iteration 38 of this loop run — **Class#new's
ignored block, and `size` on a maybe-nil program class**): 1 BUILDFAIL ->
**PASS** (`test_cmethod_bare_new_beside_yielding_instance_new`, byte-identical to
CRuby) with the manifest delta exactly that program. Ruby's `Class#new` hands
its block to `initialize`, and an `initialize` that never yields never looks at
it, while Crystal's `Class#new` REJECTS a block outright ("'P.new' is not
expected to be invoked with a block"). `cr_ctor_ignores_block` drops the block
from a `new` call whose receiver is a program class constant (or the class
`self` of a class-method body) when the nearest program `initialize` along the
emitted chain has no `yield`, no `block_given?` read and no block parameter, and
no program `def self.new` exists; a class whose constructor comes from a builtin
ancestor (Hash's default block, Array's generator) keeps its block. The same
program exposed a second seam: `P.new.new.size` reached `sp_len_any`'s generic
raising arm because `cr_call_may_nil` fires for the instance method `new` and the
union `size`/`length` arm asked `cr_user_method_ok` with `TY_POLY` only -- it now
also asks with the receiver's own `comp_ntype`, so a statically-typed program
class answers through its own method (the normal path asserts a maybe-nil
receiver exactly where Ruby raises). The emitted SET is unchanged (only that one
program's Crystal moved), so the 57-program new/ctor/init subset reports 57 PASS
with no other transition. Gate green (agree=122 refuse=17 diverge=0). Counts at
HEAD: **PASS 2,110 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 106 / REFUSED 6,908**,
manifest **2,251 emitted / 9,159**.

Last updated: 2026-11-18 (driver iteration 37 of this loop run — **the Array
operator's `to_ary` operand: `zip` and the nil TypeError**): 1 BUILDFAIL ->
**PASS** (`test_array_op_to_ary_typed`, byte-identical to CRuby) over a manifest
delta of exactly that program. `desugar_array_op_to_ary` converts the operand of
`+ - | & concat <=>` through a user object's `#to_ary`, but its
single-argument shape never reached `zip`; and an operand that may be NIL was
emitted as `sp_nil_recv(...).to_ary`, raising NoMethodError where CRuby raises
`TypeError: no implicit conversion of nil into Array`. `cr_arg_to_ary_mi` now
applies the desugar's own proof (zero-argument `to_ary` answering an Array) to
each `zip` operand, and an `ary_conv` call with a nilable receiver emits
`sp_nil_arg(operand, "no implicit conversion of nil into Array").to_ary`. No
analyzer change, so the C backend is untouched. 60-program `to_ary`/`zip`
subset: the target the only transition. Gate green (agree=122 refuse=17
diverge=0). Counts at HEAD: **PASS 2,109 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 107
/ REFUSED 6,908**, manifest **2,251 emitted / 9,159**.

Last updated: 2026-11-18 (driver iteration 36 of this loop run — **the rest of
the OpenStruct surface**): 4 REFUSED -> **PASS**
(`test_class_named_like_open_struct`, `test_issue_3270`,
`test_ostruct_nil_union_to_h`, `test_issue_3272`, all byte-identical to CRuby)
over a manifest delta of exactly the ten `uses_openstruct` programs. The turn's
assigned measurement was first: the surface names alone move NO corpus program
(no emit log's FIRST obstacle is the surface) — the family's biggest shared
obstacle was `a keyword-argument hash in a positional position`, i.e. Ruby's
`OpenStruct.new(a: 1)`. Five pieces land: the keyword constructor (a
Symbol-keyed Hash literal handed to `sp_ostruct_new`), `inspect`/`to_s`
(`#<OpenStruct a=1, b="x">`, insertion order, nil rendering as nil does), the
member SETTER `o.x = v` (previously emitted `(o.x=(1) 1)`, a Crystal build
error), `freeze`/`frozen?` through the existing `SpFrz` identity registry with
`sp_ostruct_put` calling `SpFrz.check` (so a write after a freeze raises
`FrozenError`), and `to_h` — a Symbol-keyed Hash in Ruby, and Crystal cannot
intern a Symbol from a run-time String, so `cr_scan_ostruct_keys` collects the
program's literal key sites and emits `sp_ostruct_sym` as a `case` over exactly
those; any non-literal key site keeps `to_h` a named refusal. One measured
correction: with the constructor and setter in, `test_boxed_openstruct_to_s`
compiled and DIVERGED (an OpenStruct read out of a container is not marked, so
`puts`/`p`/`format`/`join`/interpolation print the backing Hash) — an OpenStruct
value inside an ARRAY literal is therefore a NAMED refusal. 0 regressions over
the 39 OpenStruct programs (6 PASS / 33 REFUSED -> 10 PASS / 29 REFUSED, 0 DIFF,
0 BUILDFAIL). Gate green (agree=122 refuse=17 diverge=0). Counts at HEAD: **PASS
2,108 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 108 / REFUSED 6,908**, manifest
**2,251 emitted / 9,159**.

Last updated: 2026-11-18 (driver iteration 35 of this loop run — **Ruby's
`OpenStruct` as a String-keyed table**): 5 BUILDFAIL -> **PASS**
(`test_issue_3193`, `test_issue_3194`, `test_issue_3197`, `test_issue_3201`,
`test_ostruct_poly_user_name_clash`, all byte-identical to CRuby) over an
emission delta of exactly those five programs. The assigned item
(`test_boxed_pair_sym_proc_in_proc`'s union value) was measured and PARKED: the
union is exactly the two branches' Array types,
`Array(Tuple(Array(Int64),Int32)) | Array(Array(Int64))`, and Crystal cannot
call a BLOCK-carrying method on a union of two different Array types (the block
parameter would be the union); behind that build error sit two unrelated seams —
Ruby's `map(&:first)` passes the second yielded value to `first`
(`[1,2].first(0)` is `[]`, and `desugar_enum_pair_lone_param` cannot see the
two-value yield through a user method's return), and `map` over a blockless
Enumerator is lazy. The turn took the largest coherent BUILDFAIL cluster
instead (a survey over the 113 BUILDFAILs at HEAD; everything else is <= 2 and
100 are singletons): Crystal has no `method_missing` and cannot create a Symbol
from a run-time String, so an OpenStruct is a `Hash(String, SpValue)` with its
surface translated at the call site (`sp_ostruct_new`/`_get`/`_put`,
`Hash#transform_keys` for the argument's keys, and a NAMED refusal for a name
that is an OpenStruct/Object/Hash method rather than a member).
`cr_scan_openstruct` marks the scopes that construct one, closes over the calls
(`parse -> result`) and marks the locals bound to such a value; only a program
that constructs an OpenStruct pays, so the manifest delta is exactly the five
targets. 0 regressions over the 39 OpenStruct programs (33 REFUSED and 1 PASS
unchanged). Gate green (agree=122 refuse=17 diverge=0). Counts at HEAD: **PASS
2,104 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 108 / REFUSED 6,912**, manifest
**2,247 emitted / 9,159**.

Last updated: 2026-11-18 (driver iteration 34 of this loop run — **Item H: a
call on a UNION receiver that no member answers, plus the handoff's fallback**):
one BUILDFAIL -> **PASS** (`test_regex_capture_scan_toproc_count`,
byte-identical to CRuby) over an emission delta of exactly three programs. (1)
A call on a union receiver that no member answers now emits Ruby's
`NoMethodError` (`cr_union_of_builtin_kinds` + the gated `sp_nomethod_union`)
instead of a Crystal build error; it is claimed only for an element of a fresh
array literal with 2+ distinct CORE scalar kinds (Integer/Float/String/Symbol/
Bool/Nil) whose name neither the program (`method_missing` included) nor any
Ruby core class defines. Two probes tightened it: `builtin_method_known_any`
reads only the arity rows, so `nil?` was wrongly unknown and 8 baselined
PASSes became DIFFs — the landed probe is `builtin_instance_name_known`; and
the shared table has no stdlib rows, so a `Process::Tms` union
(`test_boxed_tms_times`, a baselined PASS) must stay out of the arm. (2) The
fallback: the no-argument `count` arm always answered the boxed `sp_count0`
(one of its arms is a user class's own `count`), so a map whose block tail was
`a.count` had an `Array(SpValue)` element and Crystal's `Enumerable#sum`
failed on `type.zero`; when the analyzer types THAT call an Integer every arm
that can run answers one, so it is emitted `sp_unbox_i(sp_count0(...))`. An
extra piece was measured and REVERTED: an undefined constant read
(`comp_const_undefined`) emitted as a Ruby `NameError` fixes the union anchor's
SECOND build error (`h = -> { NoSuchConst }`) but is unsafe — `comp_const_undefined`
speaks about the PROGRAM's constants, while `ARGF`, `OpenStruct` and a
class-level `include Math`'s `PI` all resolve in Crystal (10 programs changed
status, 8 baselined PASSes to DIFF). Gate green (agree=122 refuse=17
diverge=0). Counts at HEAD: **PASS 2,099 / DIFF 33 / EXITDIFF 2 / BUILDFAIL
113 / REFUSED 6,912**, manifest **2,247 emitted / 9,159**.

Last updated: 2026-11-18 (driver iteration 33 of this loop run — **Item G
slice 3: a safe-navigated `Integer#step` keeps Ruby's nil**): one BUILDFAIL ->
**PASS** (`test_step_stmt_receiver_before_begin_arg`, byte-identical to CRuby)
over an emission delta of exactly that one program. `n&.step(3) { |i| … }` on
`n : Int64?` emitted `n.step(to: 3_i64)`, which Crystal rejects (`undefined
method 'step' for Nil`). Probed on `ruby 4.0.9`: Ruby's `&.` answers nil, runs
no block AND does not evaluate the arguments for every shape (`step(limit)`,
`step(limit, by)`, `step(nil, by:)`, the blockless forms). The numeric `step`
spellings (the descending blockless `step(limit)`, the non-numeric-`by:`
ArgumentError helper, and the `tap`-wrapped value form) are now one helper,
`cr_emit_numeric_step`, which takes an optional already-bound receiver
spelling; the `step` arm wraps a safe-navigated Int/Float call as
`(<recv>).try { |t| … }` with the receiver emitted nil-tolerantly
(`g->nil_ok = 1`). The POLY `step` arms (`sp_step0`/`sp_step1_i`/`sp_step2_i`)
were measured and left untouched: all six other `&.step` corpus programs
refuse at an unrelated construct first (a numbered block parameter, a `**hv`
keyword splat, a keyword-argument hash in a positional position, a
compiler-synthesized helper call), so that wrap would move nothing. A
112-program `.step`-named subset reports 27 PASS / 1 BUILDFAIL / 84 REFUSED with
0 PASS regressions (the BUILDFAIL, `test_srange_step_enum_roots`, is already
BUILDFAIL in the baseline); gate green (agree=122 refuse=17 diverge=0). Counts
at HEAD: **PASS 2,098 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 114 / REFUSED 6,912**,
manifest **2,247 emitted / 9,159**.

Last updated: 2026-11-18 (driver iteration 32 of this loop run — **Item G
slice 2: a `begin` used as a VALUE emits its body tail in value position**): one
BUILDFAIL -> **PASS** (`test_proc_iterator_ends_value_begin`, byte-identical to
CRuby) over an emission delta of exactly two programs (`test_next_through_rescue_ensure`
holds PASS). `cr_emit_rescue` emitted its body, each rescue clause and its else
clause through `cr_emit_stmts`, so `y = begin; n.times { |i| i }; rescue; 0; end`
left the `times` call a discarded statement; Crystal typed the begin's body arm
Nil and `y + 1` failed. The new `g->begin_value` records that the begin's value
is used (the `cr_emit_expr` BeginNode arm is the value path; the statement arm
uses `id == tail_value || id == fold_tail`) and `cr_emit_begin_value_stmts`
names the section tail as `g->fold_tail` while emitting it, restoring it after.
The target's remaining seam was `p6.call([1,2]).size` over
`begin; a.each {}; rescue; 0; end`: Crystal types the proc return
`Array(Int64) | Int64`. A broad union-size arm (`TY_POLY && !cr_node_is_spvalue`)
was measured over 39 changed programs and REVERTED (6 PASS -> DIFF, 4
REFUSED -> DIFF/BUILDFAIL); the landed `cr_call_returns_begin_union` is narrow
(a `.call` on a `proc`/`lambda`/`->` local whose body tail is a begin with a
rescue or else clause) and routes `size`/`length` through `sp_len_any`. Gate
green (agree=122 refuse=17 diverge=0). Counts at HEAD: **PASS 2,097 / DIFF 33 /
EXITDIFF 2 / BUILDFAIL 115 / REFUSED 6,912**, manifest **2,247 emitted /
9,159**; `test/crystal_corpus_baseline.txt` still equals the 1,991 adoption.

Last updated: 2026-11-18 (driver iteration 31 of this loop run — **Item G
slice 1: the Hash `each_pair` and folded-`if` SELF-RETURN value**): one DIFF ->
**PASS** (`test_iterator_tail_returns_receiver`, byte-identical to CRuby) over
an emission delta of exactly that program. The two divergent lines iteration
30's lambda arm exposed were two separate holes in the self-return wrapping.
(1) The `Hash#each_pair` alias arm in `cr_emit_call_special` returned before
`cr_emit_self_return_wrap`, so in a value position it stayed a plain `recv.each`
(answers nil in Crystal); it now emits `(<recv>).tap { |r| r.each do … }` when
the value is used and the block cannot `break` (a break value is Ruby's answer,
which `tap` cannot express). (2) A statically folded `if` emitted its taken
branch through `cr_emit_stmts`, and `cr_emit_stmt` decides value position from
`id == g->tail_value` -- but the body tail is the IfNode, not the branch, so the
branch's `each` was emitted as a discarded statement. The new `g->fold_tail`
names the branch's single-statement tail as a value position; it is deliberately
NOT `tail_value`, because the body-tail rule is what suppresses the nil-tolerant
`[]?` on a trailing index read and reusing it changed
`test_splat_typed_scalar_into_builtin`'s emission from `__splr87[0]?` to
`__splr87[0]` (right for that in-range index, wrong as a rule). The 20-program
iteration-30 set moves 12 PASS / 6 BUILDFAIL / 2 DIFF -> 13 / 6 / 1 (the
experiment note's "5 BUILDFAIL" was a miscount; the list has six names). Gate
green (agree=122 refuse=17 diverge=0). Counts at HEAD: **PASS 2,096 / DIFF 33 /
EXITDIFF 2 / BUILDFAIL 116 / REFUSED 6,912**, manifest **2,247 emitted /
9,159**; `test/crystal_corpus_baseline.txt` still equals the 1,991 adoption, so
the gain is credit against HEAD until a driver-owned full run re-baselines.

Last updated: 2026-11-18 (driver iteration 30 of this loop run — **Item F
slice 2: a `->(..) { }` / `lambda { }` LITERAL as a first-class value**):
twelve REFUSED -> **PASS** (`case_local_in_lambda`,
`closure_capture_float`, `issue_3309_lambda_param_reassign`,
`lambda_arrow_string_return`, `lambda_float_captures_with_float_param`,
`massign_cell_captured_target`, `multi_arg_lambda`, `proc_call_value_return`,
`proc_cell_opassign_returns_new_value`, `proc_lambda_array_of_param`,
`proc_range_time_return`, `srange_inspect_holds_begin`) over an emission delta
of exactly 20 programs, all REFUSED in run `20261117-220119`, plus 6
REFUSED->BUILDFAIL and 2 REFUSED->DIFF exposures at each program's next,
unrelated seam (inventory rows OWED at the next adoption; see the frontier
block at the end of this file). The iteration-29 gate set is reused for the
`NK_LambdaNode` shape; `cr_emit_expr` emits a claimed LambdaNode,
`cr_proc_lit_block` answers the block-ish node, and `cr_emit_proc_literal` sets
`g->tail_value` to the body tail so `->(h) { h.each { } }` answers the receiver
(it answered nil). A numbered-parameter lambda is refused, a bare `lambda { }`
is claimed only when no `lambda` method is defined, and Ruby lambda STRICT
arity needs no new gate (every `.call` must carry the literal's own count). The
measured trap: the iteration-28 sweep's 26 sole-obstacle `->` programs give
**0 PASS** — only 3 are claimable and each has a second, unrelated defect the
refusal hid (`each_pair` and `if true` self-return, boxed constructor args, the
mutable-String block-parameter `<<` gap), recorded in
`.agent-loop/experiments/2026-11-18-lambda-literal-slice2.md`. The gains came
from scanning the wider `->`/`lambda` surface (744 REFUSED programs mention the
words; 21 claim, 20 change emission). Ledger: `-> { 42 }` refusal promoted to
`expect_agree` plus an arity-typed agree and a strict-arity refusal. Gate green
(agree=122 refuse=17 diverge=0). Counts at HEAD: **PASS 2,095 / DIFF 34 /
EXITDIFF 2 / BUILDFAIL 116 / REFUSED 6,912**, manifest **2,247 emitted /
9,159**.

Last updated: 2026-11-18 (driver iteration 29 of this loop run — **Item F
slice 1: a `proc { }` / `Proc.new { }` LITERAL as a first-class value**): three
REFUSED -> **PASS** (`duplicate_underscore_params`,
`gc_minor_byref_param_same_name_cell`, `proc_body_inline_keeps_caller_renames`),
manifest delta exactly those three programs, 0 PASS regressions; the 26
sole-obstacle `proc` programs move 0 PASS / 26 REFUSED -> 3 / 23 with no
BUILDFAIL and no DIFF. A literal `proc { }`/`Proc.new { }` bound to a local
whose every use is a `.call` with the literal's own arity emits Crystal's
`->(a : T, b : T) { body }`: `cr_scan_proc_literals` claims it, `cr_emit_call`
spells it, and the parameter types come from the analyzer's call-site inference
(read through the block BODY's scope — `comp_ntype` on the parameter node is
UNKNOWN). Crystal needs every Proc parameter typed, rejects `Object` as a Proc
argument type and reads `_` as a discard, so a `_` parameter is renamed
`__spup<i>`. Gates, each measured over the 26: a body with
`return`/`break`/`next`/`yield`/`super` (Ruby's non-local jump), a splat or
optional/keyword parameter, a poly parameter type, a call argument that is a
mutable String, a call whose count differs from the literal's arity (Ruby's
PROC leniency), and any use other than `.call` keep the named
`method 'proc' is not in the Crystal subset` refusal. A body that mutates a
CAPTURED variable is refused unless that cell is never handed to another
method: the ungated arm turned `string_param_mutate_byref` REFUSED -> DIFF (not
through the proc — its SpStr handle mutation is right — but because the
program's `.str`-side `.dup` handed to a mutating parameter is still emitted as
an immutable String at HEAD), which is measured and recorded in
`.agent-loop/experiments/2026-11-17-proc-literal-slice1.md`. The difference
ledger's `proc` refusal is promoted to `expect_agree`, plus an arity-typed agree
and a lenient-arity refusal. Gate green (agree=120 refuse=17 diverge=0). Counts
at HEAD: **PASS 2,083 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 6,932**,
manifest **2,227 emitted / 9,159**.

Last updated: 2026-11-17 (driver iteration 28 of this loop run — **Item E
third slice (f): an `instance_eval`/`instance_exec` block READING a
mutable-String ivar**): one REFUSED -> **PASS** byte-identical to CRuby
(`instance_exec_fresh_receiver_gc`), manifest delta exactly 14 rows (the 13
`sp_sum_any` helper users plus the target, which is NEW-EMIT), 0 PASS
regressions; the 159-program family subset moves 24 PASS / 135 REFUSED ->
25 / 134 with no other transition and no BUILDFAIL/DIFF. Two pieces, both
probe-verified before landing. (1) `cr_ie_ivars_ok` accepts a mutable-String
slot: the class's generated `sp_ivar_get` boxes the slot with `sp_box(@name)`
and `SpValue::Raw` already includes `SpStr`, so the box carries the HANDLE
itself and the read spells `.raw.as(String | SpStr)` (`.as?` when the
declaration carries the nil arm) — exactly the type a plain read of the slot
has, so `@name.upcase`/`@name << "x"` inside the block keep the arms they have
inside the class (probed: `p [1, k.name]` renders `[1, "uu"]` identically to
CRuby; note and probes in
`.agent-loop/experiments/2026-11-17-ie-spstr-ivar-read.md`). The slot's nil arm
now comes from ONE helper, `cr_ivar_decl_nilable`,
shared by the class declaration and this reader (a reader outside a method body
must not disagree with the declaration); the extraction is emission-neutral
(every other program's manifest hash is unchanged). A POLY slot and an
`Array(SpStr)` slot stay refused (the parked boxed-container model). (2) The
target's next seam was `sum` on a RANGE receiver: the poly `sp_sum_any`
dispatch had only Array arms, so `p((1..4).instance_exec(**h) { |k: 1| [k, sum] })`
raised Crystal's `NoMethodError` (Crystal's `Range` has no `sum`). Ruby's
integer `Range#sum` is the closed form — `(a+b)*n//2` inclusive, `(a+b-1)*n//2`
exclusive, 0 when `n <= 0` — now an arm of that gated helper (probed against
CRuby: `(1..4)`=10, `(2..5)`=14, `(1...3)`=6, `(4..1)`=0); a Float range keeps
the catch-all because CRuby itself raises `TypeError: can't iterate from
Float`. Gate green (agree=118 refuse=17 diverge=0). Counts at HEAD: **PASS
2,080 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 6,935**, manifest
**2,224 / 9,159**. The same turn re-ran the obstacle sweep at HEAD for the
NEXT item (2,381 sole-obstacle programs; the largest single-method bucket is
`proc`, 26 sole).

Last updated: 2026-11-17 (driver iteration 27 of this loop run — **Item E
third slice (e): the BUILTIN-RECEIVER rung of an `instance_eval`/`instance_exec`
block**): one REFUSED -> **PASS** byte-identical to CRuby
(`instance_exec_builtin_receiver_method_names`) on an emission delta of exactly
that program (2,222 -> 2,223 emitted), 0 PASS regressions; the 146-program
family subset moves 23 PASS / 123 REFUSED -> 24 / 122 and the three canaries
(`instance_exec_break`, `instance_exec_next`, `method_version_instance_eval`)
stay refused. Two measured pieces. (1) The analyzer rewrites a receiverless
call inside such a block into `self.m` but types that `self` POLY (a debug
print in the `length` arm shows `recv=27 kind=NK_SelfNode rt=TY_POLY` while
`--dump-ast` says the source `receiver -1`), so `cr_recv_ty` reports the
block's RECEIVER kind (`self_subst_ty`, set beside `self_subst`) for a SelfNode
receiver inside the rebinding block. (2) That `length` refusal now asks
`cr_any_instance_method_named` instead of `cr_any_method_named`: a top-level
`def` is Object's PRIVATE method and never wins over a receiver's own method
(probed: `def length = 99; [1,2].length` answers 2), so only a CLASS instance
method can shadow the rename — which also retires the
`[[1,2], "abc"].each { |x| x.length }` site of the same program. Ruby's rule is
reproduced exactly: the bare `length` binds to String#length (3) while `helper`
falls through to the top-level def ("top"). Gate green (agree=118 refuse=17
diverge=0). Counts at HEAD: **PASS 2,079 / DIFF 32 / EXITDIFF 2 / BUILDFAIL
110 / REFUSED 6,936** (the driver's next full run must confirm).

Last updated: 2026-11-17 (driver iteration 26 of this loop run — **Item E
third slice (b): the KEYWORD SPLAT argument `instance_exec(5, **h)`**): a
measured PREREQUISITE with **0 PASS gain and 0 regressions** — no corpus
program is refused on that check alone (an instrumented sweep of the
146-program `instance_eval`/`instance_exec` family shows every one keeps
another obstacle). The arm now claims one `NK_AssocSplatNode` keyword element
whose value is a Symbol-keyed Hash literal (or a local whose only write is one,
with no `[]=`/mutator call on it — `cr_local_container_mutated`, because an
index store is not a `LocalVariableWriteNode` and a later `h[:z] = 4` would
otherwise slip an unknown keyword past the gate), evaluates the hash into a temp
after the positional arguments, and binds each keyword parameter as
`(__h.has_key?(:"k") ? __h[:"k"] : <default>)` — `has_key?`, not `[]?`, because
a stored nil binds nil while a missing key takes the default. Gated: every
literal key must name one of the block's keyword parameters (Ruby raises
`ArgumentError: unknown keyword: :j` otherwise — probed), every keyword
parameter must be OPTIONAL with a static default of the hash's own value kind,
and the key must be a Symbol. Still refused: a required keyword, a mixed
literal+splat keyword hash, a non-Symbol key, an empty hash, a value kind
disagreeing with the default, and a mutated hash local. Manifest unchanged
(2,222 emitted / 6,937 refused); the 146-program family subset holds at 23 PASS
/ 123 REFUSED. The assigned target now refuses ONLY on its builtin-receiver
rung, and `instance_exec_fresh_receiver_gc` drops 4 -> 2 refusals (both ivar
reads). Gate green (agree=118 refuse=17 diverge=0). Counts at HEAD: **PASS
2,078 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 6,937**.

Last updated: 2026-11-17 (driver iteration 25 of this loop run — **Item E
third slice (c): KEYWORD parameters of an `instance_eval`/`instance_exec`
block**): one REFUSED -> **PASS** byte-identical to CRuby
(`instance_exec_kwargs`) on a manifest delta of exactly that program
(2,221 -> 2,222 emitted), 0 PASS regressions and 0 other status moves over the
146-program `instance_eval`/`instance_exec` family subset (20 PASS / 126
REFUSED -> 23 / 123, 0 BUILDFAIL, 0 DIFF). The whole obstacle was the
analyzer's block-parameter SHADOW RENAME: the emitter reads `name = k__bp19`
for the block's keyword parameter, so a literal comparison against the call's
`k` key never matched (found with an env-guarded debug print in the arm; the
raw `--dump-ast` still says `k`). Three pieces. (1) `nt_argv_kwh` splits the
trailing keyword hash off the argument list, so `nvals` counts only POSITIONAL
values and the surplus-argument temps stop evaluating the hash itself. (2) Each
keyword parameter resolves its call-site value node through the analyzer's
existing `ie_kwhash_value` (which compares the WRITTEN name length via
`block_param_written_len`); an OMITTED OPTIONAL parameter takes its own
`value` default node. (3) The lambda grows one typed parameter per keyword
(the renamed name the body already reads, typed by `cr_map_type` on the
resolved node) and `.call(...)` passes each value/default temp after the
positional ones in Ruby's evaluation order. Still refused by name: an omitted
REQUIRED key (Ruby binds nil, which the typed lambda cannot spell), a `**h`
anywhere, a non-symbol/computed key, more than four parameters per side, and a
default expression that mentions `self`, an ivar or a BARE call (the temp is
emitted in the enclosing scope, where those would bind to main instead of the
rebound receiver — `cr_ie_default_static`).
The second handoff target
(`instance_exec_builtin_receiver_method_names`) is untouched and re-measured:
it needs the keyword SPLAT argument, a builtin receiver (`self_subst_class ==
-1`) and `self.length`/`frozen?` on it. Gate green (agree=118 refuse=17
diverge=0). Counts at HEAD: **PASS 2,078 / DIFF 32 / EXITDIFF 2 / BUILDFAIL
110 / REFUSED 6,937**, manifest **2,222 emitted / 9,159**.

Last updated: 2026-11-17 (driver iteration 24 of this loop run — **Item E
third slice (d): ivar WRITES in an `instance_eval`/`instance_exec` block**):
two REFUSED -> **PASS** byte-identical to CRuby
(`instance_eval_nil_write_result`, `instance_exec_dynamic_ivar`) on a manifest
delta of exactly those two programs (2,219 -> 2,221 emitted), 0 PASS
regressions and 0 other status moves over the 213-program
`instance_eval`/`instance_exec`/`instance_variable_set` subset (33 PASS before,
34 after; the rest are the pre-HEAD credit). Four pieces. (1) The arm's blanket
`cr_subtree_has_kind(… NK_InstanceVariableWriteNode)` refusal is replaced by
`cr_ie_ivar_writes_ok`: every write in the block must resolve through the
receiver's superclass chain to a DECLARED slot (Ruby's dynamically created ivar
has no Crystal spelling), the slot must be neither poly nor a mutable-String
handle, and the assigned value's kind must agree with the slot's because the
per-class writer unboxes with the slot's own function (`cr_ie_slot_accepts`;
`TY_STRBUF` slot + `TY_STRING` value is accepted — that is the shape an ivar
assigned a String literal gets, and `sp_unbox_s` is what stores it; the reverse
would copy where Ruby shares and keeps the refusal). (2) `cr_scan_ie_ivar_writes`
registers the name in `ivar_set_names` (the per-class writer's `case` labels)
and, for a NIL write, the declaring class's `nilable_ivars` key — both settle
before any class body is emitted; a nil write is accepted only when
`cr_ivar_reads_accept_nil` holds AND no block that rebinds self to that class
READS the same slot (`cr_ie_read_of_ivar`: such a read goes through the
per-kind unboxing reader, which asserts on nil). (3) The statement and
VALUE-position ivar-write arms now spell
`<receiver temp>.sp_ivar_set(:"@x", sp_box(<value>))` when `g->ie_ivar_recv` is
set — before the top-level `cr_refuse_ivar_context`, since the write is the
RECEIVER's ivar, not main's — and value position binds the value once
(`(begin; __spivwN = <value>; …sp_ivar_set(…, sp_box(__spivwN)); __spivwN; end)`)
so the answer is the assigned value as in Ruby. (4) `cr_scan_ie_ivars` now sets
`uses_ivar_get` for a block that READS beside a write the write gate accepts.
`test/instance_eval_ivar_table_write` still refuses at its first seam (the
analyzer's poly `State#@t`, not the block write), and the second target PASSes
although it writes ivars no method declares — the class lift DOES register them,
so the "new ivar must stay refused" premise of the handoff was wrong and the
gate resolves through the chain instead. Gate green
(agree=118 refuse=17 diverge=0). Counts at HEAD: **PASS 2,077 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 110 / REFUSED 6,938**.

Last updated: 2026-11-17 (driver iteration 23 of this loop run — **Item E
third slice (a): Ruby's block AUTO-SPLAT and the bare-call allowlist for a
rebound receiver**): eleven REFUSED -> **PASS**, byte-identical to CRuby
(`instance_exec_autosplat`, `instance_exec_direct`, `instance_exec_nested`,
`instance_exec_parity`, `instance_exec_return`, `instance_exec_nonlocal_return`,
`instance_exec_toplevel_method`, `instance_exec_const_receiver`,
`instance_eval_builtin_receiver`, `instance_eval_bare_object_methods`,
`bm_instance_eval`). Three pieces. (1) A single value that COULD be an Array
with two or more parameters now binds parameter i to element i when the value
is an array literal of known length covering every parameter (an inline
`NK_ArrayNode` or a local whose single write is one) — the argument temp is
read at `arr[i]`, parameters are typed from the element kinds, and a shorter
literal / non-literal Array / non-Array value keeps the old path (the last
binds whole, as Ruby does). (2) Iteration 22's claim that a bare call to the
receiver's own method already worked was FALSE: `cr_user_method_ok_own`'s
`bare` branch only took a top-level def or a def on `g->cur_class`, and a block
spliced into a top-level statement has `cur_class == -1`, so the gate refused
before the emission-time `<temp>.name` prefix could spell it; the branch now
also accepts a def on the `self_subst` class chain, guarded by
`g->self_subst` because `CrGen.self_subst_class` is ZERO-FILLED and class
index 0 is real (an unguarded test changed `fail` emission in
`test_fail_diverges_like_raise` and `test_poly_to_s_base_user_to_s`). (3)
Relaxing that gate exposed two shapes the lambda cannot answer, now refused by
`cr_ie_bare_calls_ok`: a `break`/`next` in the block, and a bare call naming a
method the receiver's chain defines TWICE in the SAME class (Crystal keeps one
definition per name, so `method_version_instance_eval` printed 2,2,21,41,… where
CRuby answers 1,2,11,31,…); the same name on different classes stays accepted
(a `Scope.versioned` test was wrong — that flag is set for the name in ANY
class and refused `instance_exec_nested`). Manifest delta is exactly those
eleven programs; the 146-program family subset goes 9 PASS / 137 REFUSED -> 20
/ 126 with 0 BUILDFAIL and 0 DIFF, and the 11 gainers re-run under the HEAD
binary read REFUSED, so all eleven are gains. Recorded in
`experiments/2026-11-17-instance-exec-autosplat.md`. Counts at HEAD: **PASS
2,075 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 6,940**, manifest
**2,219 emitted / 9,159**.

Earlier — last updated: 2026-11-17 (driver iteration 22 of this loop run — **Item E
second slice: Ruby's LENIENT block arity, the receiver-yield value and the
receiver's ivars**): `instance_exec_capture`, `instance_exec_lenient_arity` and
`instance_exec_valuetype` REFUSED -> **PASS**, byte-identical to CRuby. Three
pieces. (1) The typed lambda always takes exactly the block's required
parameters and the CALL SITE applies Ruby's leniency (a surplus argument is
evaluated into a temp and dropped, a parameter with no argument is passed `nil`
and typed `Nil`); `instance_eval` yields the RECEIVER as the block's single
value. (2) An ivar READ in such a block is spelled through the receiver's
generated `sp_ivar_get(name : Symbol)` and unboxed, after the arm resolves every
read's declared kind in the receiver's class chain (`cr_ie_ivars_ok`; an ivar
WRITE and a mutable-String slot keep the refusal), and the new
`cr_scan_ie_ivars` pre-scan sets `uses_ivar_get` because class bodies are emitted
before the statements that hold these calls. (3) A receiverless call in such a
block dispatches on the receiver in Ruby, so `cr_class_defines_method` makes the
emitter spell `<temp>.name`; a top-level `def` is not on that chain and stays
bare, which is right because the emitted top-level def is a top-level function.
Two supporting fixes: the per-class `sp_ivar_get` de-duplicates an inherited slot
a subclass redeclares (it emitted `when :"@v"` twice, which Crystal rejects) and
the symbol is spelled `:"@v"` (a bare `:@v` is a parse error). Numbered/`it`
parameters keep a named refusal, so `test_instance_exec_numbered` stays REFUSED
instead of becoming a build error. Manifest delta is exactly SIX programs (three
changed, three newly emitted), all of them the arm's own; the 146-program
`instance_eval`/`instance_exec` subset goes 6 PASS / 140 REFUSED -> 9 / 137 with
0 other status moves (old binary measured for the comparison), and 0 PASS
regressions over the 74-program `instance_variable_get` family (the de-dupe
changes no status there). Recorded in
`experiments/2026-11-17-instance-exec-lenient-arity.md`. Counts at HEAD: **PASS
2,064 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 6,951**, manifest **2,208
emitted / 9,159**.

Earlier — last updated: 2026-11-17 (driver iteration 21 of this loop run — **Item E first
slice: zero-argument `instance_exec`**): `test/route_dispatch_instance_exec` and
`test/instance_exec_cached_candidates` REFUSED -> **PASS**, byte-identical to
CRuby. The 872 `instance_eval`/`instance_exec` arm only claimed `instance_exec`
with `argc >= 1`, so a zero-argument call fell through to a plain Crystal call
(`undefined method 'instance_exec' for BorrowedResult`); Ruby's zero-argument
form is the `instance_eval` shape (SELF rebound, no block parameters) and the
arm already had that branch, so the condition is now
`(instance_eval || instance_exec)` with the `pn != argc` arity check unchanged.
An ivar-reading block keeps its named refusal. Manifest delta is EXACTLY two
programs; 0 PASS regressions over the 108-program `instance_exec` subset.
Recorded in `experiments/2026-11-17-instance-exec-zero-args.md`. Counts at HEAD:
**PASS 2,061 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 6,954**, manifest
2,205 emitted / 9,159.
That leaves the same program's `receivers[1].instance_exec` sibling family
closed; the measured next candidates are listed in `## NEXT`.

Earlier — last updated: 2026-11-17 (driver iteration 18 of this loop run — the
**boxed-element carrier** (Item C, first slice): `test/route_object_ivar`
REFUSED -> **PASS**, byte-identical to CRuby). The program's `labels` literal
is `Array(SpValue | SpStr)` at the Crystal level — `objects[0].label` is a boxed
`sp_ivar_get_dyn` read (the analyzer's BIV_OBJECT lowering of `class Object`'s
`@label`) beside OtherLabel's `SpStr` — while the analyzer types both elements
String, so `labels[0] << "!"` hit the `TY_STRING`/`<<` refusal. Four pieces:
`cr_call_answers_boxed_obj_ivar` (resolves the mixed literal's constant-index
element class via the new `cr_mixed_elem_class`, walks the chain, falls through
to the core Object because an implicit superclass is not linked in the class
table), `cr_shovel_recv_boxed_elem` (the carrier literal gate: every other
element String-ish, so a scalar cannot make `<<` a shift), a NULL return in
`cr_missing_method`, and the gated `sp_boxed_elem_shovel` runtime dispatch (box
-> in-place append through the handle, answering the box; raw SpStr -> itself;
plain String -> this model's frozen String like `sp_ivar_get_shovel`; nil ->
Ruby's NoMethodError). Hand-patched the emitted `.cr` FIRST (one generic
helper; a union receiver does NOT distribute over overloads), per the handoff.
Name collision: `uses_elem_shovel`/`sp_elem_shovel` already exist for the
`Array(SpStr)` element, so the new pair is
`uses_boxed_elem_shovel`/`sp_boxed_elem_shovel`. Manifest delta is EXACTLY that
one program (2,196 -> 2,197 emitted); the one-program corpus run is 1 PASS; gate
green (agree=118 refuse=17 diverge=0). Recorded in
`experiments/2026-11-17-boxed-element-carrier.md`. Counts at HEAD: **PASS 2,056
/ DIFF 32 / EXITDIFF 2 / BUILDFAIL 107 / REFUSED 6,962**.

Earlier — last updated: 2026-11-17 (driver iteration 17 of this loop run — the
**ivar-append family**, landed in four measured pieces). Two REFUSED ->
**PASS**, byte-identical to CRuby: `test/ivar_append_accumulator` and
`test/hash_value_into_appended_ivar`. (1) `cr_str_append_chain_recv` claims
`a << b << c` (`cr_str_append_chain_recv_d` walks `<<`/`concat` chains,
depth-bounded): the outer append's receiver is the inner append's answer, which
the emitter spells `sp_mut_shovel`/`sp_mut_concat` and Crystal types `SpStr?`,
so the arm emits `sp_mut_shovel(sp_nil_recv(<inner>, "<<"), <arg>)` (the nil
arm is Ruby's NoMethodError) — `uses_nil_recv`/`uses_no_method_error`.
(2) `cr_str_transform_value` + `cr_ivar_write_spstr_slot`: a String transform's
answer is a fresh MUTABLE String in Ruby, so storing `v.upcase` into a
`cr_ivar_is_spstr` slot now emits `SpStr.wrap(...)` and the later appends are
no longer silently dropped. (3) the `sp_strx_any` gate also accepts a receiver
whose emitted type may be an SpStr and the helper gained `SpStr` arms
(delegating on `.to_s`), so `d.out.sub("0","X")` on `String | SpStr` compiles.
(4) `cr_scan_hash_value_param` answers the VALUE parameter of a block over a
hash LITERAL whose values are the handle, so the callee's `String | SpStr`
parameter (and the ivar it lands in) agree. Manifest delta is EXACTLY 18
programs; the 18-program corpus run is 18 PASS (2 gains, 16 held). Gate green
(agree=118 refuse=17 diverge=0). Recorded in
`experiments/2026-11-17-ivar-append-and-chain.md`. The same turn MEASURED the
Item-A premise and found it corpus-dead: a Prism walk over all 9,199 programs
finds 14 literal-receiver mutator sites in 9 programs, none of them refused
SOLELY on that mutator, and the literal-argument variant of
`cr_scan_is_spstr` changed the manifest by ZERO programs (both reverted, no
source change). Counts at HEAD: **PASS 2,055 / DIFF 32 / EXITDIFF 2 /
BUILDFAIL 107 / REFUSED 6,963**, manifest 2,196 emitted / 9,159, inventory 32
rows.

Earlier — last updated: 2026-11-17 (driver iteration 16 of this loop run — `"lit".tap {
|x| … }`, a **String-literal receiver**). One REFUSED -> **PASS**, byte-identical
to CRuby: `test/string_handle_iter_elements`. The corpus oracle runs CRuby
without `--enable-frozen-string-literal`, so `"t"` is a FRESH MUTABLE String and
`tap` hands that very String to its block, where `x << "!"` mutates it.
`cr_emit_call_inner` claims `"lit".tap { |p| … }` (a StringNode receiver, no
arguments, a block with exactly one required parameter, no program `tap`) and
emits `SpStr.wrap(<lit>).tap() do |p| … end`, marking `p` in `spstr_locals` so
the existing SpStr arms (`cr_spstr_mutator_recv`, `cr_missing_method`'s SpStr
escape) see the handle; the mark is gated on `cr_local_name_never_written`
because those sets are NAME-keyed. Trap: marking `spstr_maybe` does NOT work —
the `TY_STRING`/`<<` row of the missing-method table runs before any emission
arm and only the definite set has the escape hatch there. Manifest delta is
EXACTLY that one program; the one-program corpus run is 1 PASS. Counts at HEAD:
**PASS 2,053 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 107 / REFUSED 6,965**, manifest
2,194 emitted / 9,159, inventory 32 rows. Gate green (agree=118 refuse=17
diverge=0). Recorded in `experiments/2026-11-17-string-literal-tap.md`.

Earlier — last updated: 2026-11-17 (driver iteration 15 of this loop run — `<<`
on a **bang mutator's answer**). Two REFUSED -> **PASS**, byte-identical to CRuby:
`test/string_bang_result_mutation` and `test/string_bang_result_second_name`.
Ruby's bang String mutator answers its receiver when it changed something and
nil otherwise, so `r = s.strip!` binds the SAME mutable String; the emitted slot
is `SpStr?` while the analyzer kind is String, so the missing-method table
refused `r << "Z"`. `cr_local_binds_bang_answer` recognises a local whose only
write is a `cr_spstr_bang_answer` call, and the `<<` arm emits
`sp_str_shovel(sp_nil_recv(<read>, "<<"), <arg>)` (the handle when non-nil,
Ruby's `NoMethodError: undefined method '<<' for nil` otherwise), gated on
`uses_nil_recv`/`uses_no_method_error`. Manifest delta is EXACTLY those two
programs; the two-program corpus run is 2 PASS; the nil arm was probed
byte-identical. Counts at HEAD: **PASS 2,052 / DIFF 32 / EXITDIFF 2 / BUILDFAIL
107 / REFUSED 6,966**, manifest 2,193 emitted / 9,159, inventory 32 rows. Gate
green (agree=118 refuse=17 diverge=0). Recorded in
`experiments/2026-11-17-bang-result-shovel.md`.

Earlier — last updated: 2026-11-17 (driver iteration 14 of this loop run — an
**array-element `<<` over an `Array(SpStr)`**). Eight REFUSED -> **PASS**,
byte-identical to CRuby:
`test/strh_array_returned_implicit_begin`,
`test/strh_array_returned_parens_body`, `test/strh_array_returned_rescue`,
`test/strh_array_returned_return_parens`,
`test/strh_array_returned_return_sequence`, `test/string_array_reader_value`,
`test/string_callee_reader_store`, `test/string_self_reader_push`.
`cr_recv_is_spstr_elem` recognises an index read of an `Array(SpStr)` and the
`<<` arm emits the gated `sp_elem_shovel`, which raises Ruby's
`NoMethodError: undefined method '<<' for nil` for an out-of-range nil element
(Crystal's `[]` would raise IndexError). Three measured follow-ons: an
`Array(SpStr)` PARAMETER read now answers `cr_recv_is_spstr_array` (so the push
wraps), `cr_scan_spstr_array_params` asks the PRE-PASS predicate and
`cr_scan_is_spstr_d` resolves a bare `attr_reader` call through the enclosing
class's reader list (before this the caller's declaration and the callee's
parameter disagreed), and `cr_scan_pin_flow` marks a local bound to a bare empty
literal handed to an `Array(SpStr)` parameter so its declaration is that carrier
rather than the boxed one. Manifest delta is EXACTLY those eight programs (no
other emitted hash changed); the eight-program corpus run is 8 PASS.
Counts at HEAD: **PASS 2,050 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 107 / REFUSED
6,968**, manifest 2,191 emitted / 9,159, inventory 32 rows. Gate green
(agree=118 refuse=17 diverge=0). Recorded in
`experiments/2026-11-17-elem-string-shovel.md`.

Earlier — last updated: 2026-11-17 (driver iteration 13 of this loop run — `<<` on a
**mutable-String global slot**). Three status changes:
`test/scan_global_subject_mutated_in_block`,
`test/scan_subject_interp_to_s_in_block` and
`test/scan_subject_join_to_s_in_block` REFUSED -> **PASS**, byte-identical to
CRuby, plus one REFUSED -> BUILDFAIL exposure
(`test/scan_subject_coerce_in_block`, whose next seam is `1 + <user object>`
coercing through the object's `coerce`). `cr_emit_glob_str_mutator` claimed
only the eight zero-argument String mutators for a user global whose `SpGlob`
slot `cr_glob_spstr_recv` proves is always the shared `SpStr` handle; `<<` was
missing, so `$s = +"a"; $s << "b"` refused at the missing-method table. The new
arm emits `sp_str_shovel(sp_glob_spstr(<read>, "<<"), <arg>)` (the
`String | SpStr` parameter arm's pair: an Integer argument is Ruby's CODEPOINT,
the answer is the receiver). The assigned item — the READ half of
`test/float_range_index_boxed` — was re-measured first: emission succeeds and
the first build error is the read, but hand-patching the five read spellings
moves the error to the `c[x] = [9]` STORE and then to a THIRD read seam (the
poly-receiver `sp_nil_recv(y, "[]")[r]` with a Float range), so the read half is
a no-gain prerequisite and the program stays PARKED on its 2026-11-11 row. The
handoff's named fallback slice (a `cr_glob_spstr_recv` widening for a global
written `||=`/`op=` or holding a plain String) was measured and is
corpus-dead/unsound: `||=` on a String global has one corpus hit and it refuses
earlier on a LOCAL `||=`; a plain-String slot needs the parked write-back value
model. Manifest delta is EXACTLY the four programs above. Counts at HEAD:
**PASS 2,042 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 107 / REFUSED 6,976**, manifest
2,180 emitted / 9,159, inventory 32 rows. Gate green (agree=118 refuse=17
diverge=0). Recorded in
`experiments/2026-11-17-global-string-shovel.md`.

Earlier — last updated: 2026-11-17 (driver iteration 12 of this loop run — a
**Range count argument** Ruby rejects). One status change:
`test/range_bad_literal_argument` BUILDFAIL -> **PASS**, byte-identical to
CRuby. Ruby's Range count argument (`first(n)`, `last(n)`, `take(n)`,
`each_slice(n)`, `each_cons(n)`) goes through `NUM2LONG`, so a String, Symbol,
Array, Hash, Range, Time, Regexp, true/false or nil raises `TypeError` —
`no implicit conversion of <Class> into Integer`, with nil spelling
`no implicit conversion from nil to integer` — and `step(n)` says
`<C> can't be coerced into Integer`; Crystal has no overload at all, so the
program did not build. `cr_range_count_arg_raise()` at the top of
`cr_emit_call_special` claims the six names on a definite Range receiver with
one side-effect-free argument whose Ruby class is statically known (node kind
first, then the analyzer type) and emits the inline raise through the existing
`uses_class_render_type_error` flag. Non-numeric kinds only: a FLOAT count
TRUNCATES in Ruby (`first(2.9)` is `[1, 2]`) and stays on the call path; so does
`sum(seed)`, whose foreign seed is a Float conversion. The program's two later
seams needed no change and were probed: `(1..5).eql?(1.0..5.0)` is false through
the existing `sp_eql`, and `(1..5) == (1.0..5.0)` is TRUE because Crystal's
`Range#==` compares endpoints by value across Int64/Float64. Manifest delta is
EXACTLY that one program. Counts at HEAD: **PASS 2,039 / DIFF 32 / EXITDIFF 2 /
BUILDFAIL 106 / REFUSED 6,980**, manifest 2,179 emitted / 9,159, inventory 32
rows. Gate green (agree=118 refuse=17 diverge=0). Recorded in
`experiments/2026-11-17-range-count-arg-typeerror.md`.

Earlier — last updated: 2026-11-17 (driver iteration 11 of this loop run — the
**union-ARGUMENT slice** continues: `Range#include?`/`#member?`/`#===`).
Three status changes: `test/range_cover_range_boxed` (iteration 10's
exposure) BUILDFAIL -> **PASS**, and `test/range_case_eq_range` and
`test/range_predicate_typed_argument` REFUSED -> **PASS**, all byte-identical
to CRuby. Ruby's `Range#include?`/`#member?` on a NON-String range is the VALUE
test (`r_cover_p`), and `Range#===` is `cover?` semantics for EVERY range
(probed: `("a".."c") === "bb"` is TRUE while its `include?("bb")` is false --
the latter is the `String#upto` walk), while Crystal's `includes?`/`===` cannot
type a Range or container operand. The new gated `sp_includes_any(r, x, mname)`
is a run-time kind dispatch (Range -> the value test, plus Ruby's false for a
non-String argument against a String range; Array -> `includes?`; Hash -> the
`sp_eql` key scan; String -> the substring test or Ruby's `TypeError`; else
Ruby's `NoMethodError` naming `mname`), and `sp_eqq_any(r, x)` gives a Range
receiver `cover?` semantics while every other kind keeps Crystal's own `===`.
`cr_includes_needs_any` claims the call for a definite numeric Range receiver
with an argument Crystal cannot compare, for `===` with a foreign operand on a
String range, and for a poly/unknown receiver taking a definite Range or a
mixed-literal element whose elements are never String-ish. One REFUSED ->
BUILDFAIL exposure (`test/range_bad_literal_argument`, whose next seam is
`Range#first("x")`: Ruby's TypeError, Crystal's build error); the two baselined
PASSes that re-emit (`test_issue_2868`, `test_issue_3221`) held PASS.
Counts at HEAD: **PASS 2,038 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 107 / REFUSED
6,980**, manifest 2,179 emitted / 9,159, inventory 32 rows. Gate green
(agree=118 refuse=17 diverge=0). Recorded in
`experiments/2026-11-17-range-include-any.md`.

Earlier — last updated: 2026-11-17 (driver iteration 10 of this loop run — the
**union-ARGUMENT slice** of the emitted-union item). Two status changes:
`test/range_cover_boxed_range_arg` and `test/range_cover_boxed_other_class`
BUILDFAIL -> **PASS**, both byte-identical to CRuby. Crystal's `covers?`
(`Range#includes?`) compares the argument with the receiver's own endpoints, so
an argument whose Crystal type is a Range, a container or another scalar kind
cannot be typed at all, while Ruby answers false for an incomparable value and
walks a Range argument's endpoints. The new gated `sp_covers_any` implements
CRuby's `range.c` rule (an incomparable/nil comparison counts as "greater" like
`OPTIMIZED_CMP` in `r_less`; the endpoint walk with the exclusivity table and
the exclusive range's `max` fallback; Ruby's `NoMethodError` for a non-Range
receiver), and `cr_cover_needs_any` claims the call for a poly/unknown
receiver, a definite Range argument, or an argument kind that cannot compare
with a definite receiver kind. One REFUSED -> BUILDFAIL exposure
(`test_range_cover_range_boxed`, whose next seam is `Range#include?` with a
Range argument); 0 PASS regressions, 0 new DIFF over the 52 `cover?` programs;
manifest delta is exactly those three programs. Counts at HEAD: **PASS 2,035 /
DIFF 32 / EXITDIFF 2 / BUILDFAIL 107 / REFUSED 6,983**, manifest 2,176 emitted
/ 9,159, inventory 32 rows. Gate green. Recorded in
`experiments/2026-11-17-range-cover-any.md` (including the rejected broader
gate: `test_issue_3064` would have become a DIFF on two unrelated rungs).

Earlier — last updated: 2026-11-17 (driver iteration 9 of this loop run — the
**union-INDEX slice** of the emitted-union item). One status change:
`test/index_store_stmt_receiver_first` BUILDFAIL -> **PASS**, byte-identical to
CRuby. The store index `[i].map { |k| swap(k) }.first` is the element itself in
Ruby (the map's source literal is non-empty), but the `CR_POLY_CONTAINERS` arm
spelled every Array `first`/`last` as Crystal's nil-answering `first?`/`last?`,
so the index was `Int64 | Nil` and `Array(String)#[]=` rejected it. The new
depth-bounded `cr_expr_nonempty_array` proves a statically non-empty producer
(an array literal with elements, a local whose only write is one, a
count-preserving iterator over such a value: a `map`/`collect` block that cannot
`break`, or `sort`/`sort_by`/`reverse`/`rotate`/`dup`/`clone`/`to_a` with no
block), and the arm emits the element-typed `.first`/`.last` there. Manifest
delta is EXACTLY that one program. Counts at HEAD: **PASS 2,033 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 108 / REFUSED 6,984**, manifest 2,175 emitted / 9,159,
inventory 32 rows. Gate green (build, refusal gate, manifest, inventory, ledger
agree=118 refuse=17 diverge=0). Recorded in
`experiments/2026-11-17-nonempty-first-no-q.md`.

Earlier — last updated: 2026-11-17 (driver iteration 8 of this loop run — the
**emitted-union member dispatch** item, first slice). One status change:
`test/poly_gsub_str_str_hash` BUILDFAIL -> **PASS**, byte-identical to CRuby
(`a&amp;b&lt;c&gt;`). The item's own `map`/`each` slice was measured FIRST and
found **corpus-dead**: zero BUILDFAIL logs mention `map`/`each`, the 11 programs
that read a mixed-literal element and then iterate contain no refused program,
and all six programs BLOCKERS named are already PASS. So the slice landed is the
union/poly `sub`/`gsub` with a HASH replacement: a run-time `case` binding
receiver/pattern/hash once in Ruby's order, `when String` ->
`sp_gsub_hash` (the Ruby-faithful key-miss-is-"" helper the typed arm uses),
`when SpStr` -> the same on `.to_s`, `else` Ruby's `NoMethodError` through
`sp_ruby_class_name`. Gated on a non-definite-String receiver that is
poly/unknown/an emitted union, a Hash replacement, a Regexp/String pattern, and
`!cr_any_method_named`. Manifest delta is exactly **one** program (the target),
so no other emitted text can move; the 1-program corpus harness run is PASS.
Counts at HEAD: **PASS 2,032 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED
6,984**, manifest 2,175 emitted / 9,159, inventory 32 rows as committed. Gate
green (build, refusal gate, manifest, inventory, ledger agree=118 refuse=17
diverge=0). Recorded in
`experiments/2026-11-17-union-member-dispatch.md`.

Earlier — last updated: 2026-11-17 (driver iteration 7 of this loop run — item (n3c), the
**frozen-container store + `FrozenError#receiver`** rung). One status change:
`test/issue_3119` REFUSED -> **PASS**, byte-identical to CRuby (`{a: 1}` /
`true` / `true`). Three pieces landed: `cr_frz_hash_store` (one predicate read by
BOTH `cr_scan_container_freeze` and `cr_emit_call`) wraps a plain `h[k] = v` in
`(SpFrz.check(h); store)` when the receiver is a re-readable local/ivar/global
and the operands are effect-free; every frozen raise goes through the new
`SpFrz.raise_frz(o, msg)`, which records the object on the exception, and
`FrozenError#receiver` answers it (Ruby's `ArgumentError: no receiver is
available` when unrecorded); and a program that READS `.receiver` gets a gated
`sp_ident(a : SpValue, b)` overload that unwraps the SpBox, because the recorded
value must be boxed (Crystal cannot put `Reference` in a union) and the box
otherwise made `e.receiver.equal?(h)` answer false. The scan now builds its own
parent map and ignores unrooted desugar residue (the block lowering's synthetic
`__enum_acc <<` vetoed freezes nothing could reach), but a container `freeze`
inside a `Struct.new`/`Data.define` block is NOT claimed — that constant scoping
is a measured CRuby divergence (`test_struct_block_constant_init` would emit
`Line::FLAGS` where CRuby answers `NameError`). Manifest delta is 46 programs,
exactly one status change; all 46 re-ran through `scripts/crystal_corpus.sh`
(43 PASS / 3 BUILDFAIL, 0 DIFF, 0 PASS regressions). Counts at HEAD: **PASS
2,031 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 6,984**, manifest 2,175
emitted / 9,159, inventory 32 rows as committed. Gate green;
`experiments/2026-11-17-frozen-store-receiver.md` has the hand-patch measurement.

Earlier — last updated: 2026-11-17 (driver iteration 6 of this loop run — item (n3b), the
HASH half of the frozen-container census, was **measured and DISPROVED**: it has
no PASS in it, so no source change was landed). The instrumented scan
(`SPINEL_CRYSTAL_FRZDBG`, reverted) showed each of the four sole-obstacle
programs vetoed for a different reason — a `frozen?` read on a `poly` receiver
(`hash_dup_recursive_poly_param`), a `merge!` WITH A BLOCK on a `poly_poly_hash`
(`merge_boxed_source_block_through_param`), an unrelated `[]=` on
`BOXED_KEYS` (`rbs_hash_return_box`), and a SYNTHESISED `<<` on an internal
`int_array` node (`struct_block_constant_init`) — and each program then lands on
a different parked seam: the boxed `dup` is typed as an `SpStr` (`Str#[]=`
rejects the Symbol key), Crystal's `merge!` block must answer the receiver's
value kind, `rbs_hash_return_box`'s next why is the parked lambda/proc rung, and
`struct_block_constant_init` builds but CRuby's oracle answer is a `NameError`
(no `.expected`), so it is a divergence candidate, not a gain. The wider family
is 36 programs (`grep -l freeze test/*.rb`, 360 programs) each showing `freeze`
plus one parked rung; the `2`-why ones are `.class` (class values), the
TypeError catch, poly ivars, the boxed hash store and `Hash#reject!`. The only
coherent sub-rung the bucket names is the three-piece
**frozen-container store + `FrozenError#receiver`** rung (target
`test/issue_3119`), parked in `BLOCKERS.md` with its measured pieces:
`experiments/2026-11-17-frozen-hash-census.md` has every number. Counts are
UNCHANGED at **PASS 2,030 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED
6,985**, manifest **2,169 emitted / 9,159**, inventory **32 rows as committed**.

Earlier — last updated: 2026-11-17 (driver iteration 5 of this loop run — item (n3): the
frozen-container refusal census, and its one self-contained rung,
**`Regexp#freeze` is a no-op**). The census
(`scripts/crystal_obstacle_survey.sh` over the 534 `*frozen*`/`*freeze*`
programs) reports two clean sole-obstacle buckets: the `TY_REGEX` table row
`Crystal has no freeze` (5 first / 4 sole) and `Crystal has no freeze; a Hash is
not frozen at runtime` (10 first / 4 sole). A Regexp has no mutator in Ruby and
`freeze` answers the receiver itself (probed: `r.freeze.equal?(r)` is true,
`/a/.frozen?` is true, `Regexp.new("a").frozen?` is false), and `frozen?` on a
Regexp receiver is already a hard refusal through `cr_missing_method`'s "gone"
table — so the table row is removed and the immutable-freeze no-op arm accepts a
`TY_REGEX` receiver. Manifest delta is exactly 5 modified rows (2,169 emitted
either way): four REFUSED→**PASS** (`test_gsub_with_hash_replacement`,
`test_regex_const_freeze`, `test_regex_namespaced_const`,
`test_regex_pattern_through_a_name`) and one REFUSED→BUILDFAIL exposure at its
real next seam (`test_poly_gsub_str_str_hash`: `gsub` on an `Int64 | String`
receiver, the parked emitted-union member list), 0 PASS regressions, no new
DIFF. Counts at HEAD: **PASS 2,030 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 /
REFUSED 6,985**, manifest **2,169 emitted / 9,159**, inventory **32 rows as
committed**. Gate green (build, refusal gate, manifest, inventory, ledger
agree=118 refuse=17 diverge=0). The Hash half of the census is the `## NEXT`
item; `experiments/2026-11-17-regexp-freeze-noop.md` has the histogram and the
probe.

Earlier — last updated: 2026-11-17 (driver iteration 4 of this loop run — item (n2): the
`const_get(:LITERAL)` fold on a NAMED program module). `cr_const_get_recv_class`
resolves a one-argument `const_get` receiver that is a constant read/path to a
program class/module (with `Object` as the top-level pseudo-receiver),
`cr_const_own_spelling` answers a constant the body declares (the registered
name at the top level, else `<emitted type>::<leaf>`, a nested type by its own
emitted path), and `cr_const_lookup_spelling` walks the emitted superclass chain
and then Object. A literal name nobody holds raises Ruby's `NameError` with
Ruby's text; a miss stays a refusal when an included/prepended module could
hold the name; a computed name and a receiver with its own `const_get` keep the
old path. Manifest delta is EXACTLY one program (2,168 → 2,169 emitted):
`test/const_get_literal` REFUSED→**PASS**, byte-identical to CRuby through the
corpus harness, 0 regressions, no new DIFF; the 61-program `const_get` subset
re-run reads 7 PASS / 54 REFUSED (was 6 / 55) and no other status moves.
Counts at HEAD: **PASS 2,026 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED
6,990**, manifest **2,169 emitted / 9,159**, inventory **32 rows as committed**.
Gate green (build, refusal gate, manifest, inventory, ledger agree=118
refuse=17 diverge=0). `experiments/2026-11-17-const-get-literal-named-module.md`
has the survey (the rest of the naming space funnels into the parked
class-value / exception-catch models).

Earlier — last updated: 2026-11-17 (driver iteration 4 — reconciliation of the
in-flight rung: the frozen Array APPEND family on a statically proven frozen
local).
`cr_frz_static_array_mutator` claims a `concat`/`push`/`append`/`<<`/`unshift`/
`prepend`/`clear` on a local whose every write in its own scope is
`<container expr>.freeze` (masgn/rescue bindings keep the refusal), and the
emitter spells it as `(arg1; arg2; raise FrozenError.new("can't modify frozen
#{sp_ruby_class_name(recv)}: #{recv.inspect}"))` — Ruby evaluates the arguments
at the call site and then raises, and a measured `to_ary` operand never
converts. Read by BOTH `cr_scan_container_freeze` and the emitter, gated on
`g->uses_container_freeze`; `delete`, every block-taking name, `store` and every
arity error that precedes the body stay out. Manifest delta is EXACTLY one
program (2,167 → 2,168 emitted): `test/array_concat_frozen_misfit_fallback`
REFUSED→**PASS**, byte-identical to CRuby through the corpus harness, 0
regressions, no new DIFF. Counts at HEAD: **PASS 2,025 / DIFF 32 / EXITDIFF 2 /
BUILDFAIL 109 / REFUSED 6,991**, manifest **2,168 emitted / 9,159**, inventory
**32 rows as committed**. Gate green (build, refusal gate, manifest, inventory,
ledger agree=117 refuse=17 diverge=0).
`experiments/2026-11-17-static-frozen-array-append.md` has the measurements.

Earlier — last updated: 2026-11-17 (driver iteration 3 of this loop run — the
ARRAY half of the frozen container mutators). `cr_frz_hash_mutator` (read by BOTH
`cr_scan_container_freeze` and the emitter's `SpFrz.check` wrap) now accepts an
Array receiver — concrete, object array, or the boxed poly carrier — and claims
`clear` with no argument before the Hash key/value rules; the Hash
pinned-carrier rejection is kept, the Array one is allowed since
`Array(SpValue)` has `clear`. No other Array mutator is claimed, so a program
that also pushes/concat/shovels at a frozen Array keeps its whole-program
refusal. Manifest delta is EXACTLY two programs (2,165 → 2,167 emitted):
`test/array_clear_frozen_guard` and `test/poly_array_clear_stmt_frozen`
REFUSED→**PASS**, both byte-identical to CRuby through the corpus harness,
0 regressions, no new DIFF.
Counts at HEAD: **PASS 2,024 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED
6,992**, manifest **2,167 emitted / 9,159**, inventory **32 rows as committed**.
Gate green (build, refusal gate, manifest, inventory, ledger).
`experiments/2026-11-17-frozen-array-clear.md` has the measurement.

CORRECTION to the previous draft of this block — the `Math.lgamma` claim below
was WRONG and no work is owed on it. Re-measured at this HEAD (2026-11-17):
`ruby 4.0.9 (revision 3e93b23afc)` answers sign **-1** at EVERY negative integer
pole (`-1.0/-2.0/-3.0/-4.0 -> [Infinity, -1]`, `-0.0 -> -1`, `0.0 -> +1`) with
the non-integers on the parity rule (`-0.5 -> -1`, `-1.5 -> +1`, `-2.5 -> -1`),
and the emitted `sp_lgamma_sign` reproduces that table exactly (`-0.0` arm, then
`x >= 0`, then `return -1 if f == x`). `test/issue_3016` and `test/issue_3116`
both re-ran **PASS** through `scripts/crystal_corpus.sh` at this HEAD. So the
driver's full run `20261117-054040` verdict on those two (`PASS->DIFF`, gate
rc 1) is **UNREPRODUCED**: do NOT flip iteration 886's polarity a third time
(iterations 826 and 886 already flipped it once each; 886 is the one that
matches the oracle) without a reproducible failing case, and do not treat
`20261117-054040` as adoptable.

Earlier — last updated: 2026-11-17 (driver iteration 5 — item (n1): the frozen
**container MUTATORS**, the other half of iteration 4's rung). The scan used to
keep the whole-program refusal for any container mutator beside a container
`freeze`, so `test/issue_3001` (freeze a hash, then `delete`/`clear`/`merge!`/
`replace` under `rescue FrozenError`) never translated. One predicate,
`cr_frz_hash_mutator`, is now read by BOTH `cr_scan_container_freeze` and the
emitter, so a claimed program can never let a mutation through unchecked: a
concrete `Hash(K, V)` receiver with no user method of that name, no block, a
plain local/ivar receiver (the emitted form reads it twice), an effect-free
argument (`cr_frz_operand_pure`), and an argument of the receiver's own key/hash
kind (`cr_frz_hash_key_kind`). Such a call is spelled
`(SpFrz.check(recv); recv.mutator(...))`, which raises Ruby's FrozenError before
the mutation and leaves the unfrozen case exactly as it was. The arm is gated on
`g->uses_container_freeze`: the first version omitted that gate and re-emitted
14 unrelated hash-mutator programs — the manifest delta caught it before
anything landed. Manifest delta is EXACTLY one program, `test/issue_3001`
(REFUSED→**PASS**, byte-identical to CRuby); five neighbouring hash-mutator /
freeze PASSes re-ran PASS. Counts at HEAD: **PASS 2,020 / DIFF 33 / EXITDIFF 2 /
BUILDFAIL 110 / REFUSED 6,994**, manifest **2,165 emitted / 9,159**, inventory
at **32 rows as committed (26 structural, 6 environmental, 0 fixable)** with
**ONE row still OWED at the next adoption** (`test_hash_poly_key_tag_check`,
family `hash-key-kind`, structural — adding it now fails the inventory check
against the still-1,991 baseline, so it waits for the run that adopts it). Gate
green (build, refusal gate, manifest, inventory, ledger agree=117 refuse=17
diverge=0). `experiments/2026-11-17-frozen-container-mutators.md` has the
measurements.

Earlier — last updated: 2026-11-17 (driver iteration 4 — item (n1): **`freeze` on a
Hash/Array**, plus the store sites that must then raise). The old refusal was
program-wide (Crystal has no `freeze` on a container), so every program that
froze one stopped before anything after the freeze. The new pre-scan
`cr_scan_container_freeze` claims a container freeze only when the whole program
mutates containers through the sites the emitter checks: any `frozen?` read
anywhere, any plain `[]=`/slice store, and any container mutator
(`push`/`<<`/`concat`/`merge!`/`clear`/`delete`/...) keep the refusal;
a read-only freeze is the pure no-op `SpFrz.freeze(recv)`; a single-index
COMPOUND store emits
`recv[k] = (recv[k] op value).tap { SpFrz.check(recv) }`, which raises after the
right operand (Ruby's `Hash#[]=` order, so the target prints `arg:9` then
`hash raised`). Only a plain local/ivar receiver is claimed (the read is spelled
more than once). Manifest delta is EXACTLY ten programs, all previously
REFUSED: **8 PASS** (the target `test/frozen_mutation_arg_eval_order`,
`test/frozen_hash_opassign_guard` and six read-only freezers), 1 BUILDFAIL
exposure (`test/compact_path_builtin_parent_const_reads`, an unrelated nested
class name) and 1 new DIFF (`test/hash_poly_key_tag_check`: a typed Hash read
whose run-time key makes Crystal raise `KeyError` where Ruby answers nil — a
latent divergence the freeze refusal had been masking; its inventory row is
OWED at the next adoption). Counts at HEAD: **PASS 2,019 / DIFF 33 / EXITDIFF 2
/ BUILDFAIL 110 / REFUSED 6,995**, manifest **2,164 emitted / 9,159**; the
baseline still equals the 1,991 adoption. Gate green (build, refusal gate,
manifest, inventory 32 rows as committed, ledger agree=117 refuse=17 diverge=0).
`experiments/2026-11-17-container-freeze.md` has the measurements.

Earlier — last updated: 2026-11-17 (driver iteration 3 — item (n2), after measuring (n1)
as INERT and recording it as disproved). Item (n1) claimed
`test_string_slice_bang_frozen`'s twelve refusals were one text fixable by
adding `cr_read_is_spstr` to `cr_recv_is_spstr_slice`; measured, the `+`-produced
mutable locals of that file already emit (`awk` blocks `t2.rb`/`u2.rb` both give
`unsupported=0`), `cr_read_is_spstr` IS `nameset_has(&g->spstr_locals, n)` (the
same test `cr_value_is_spstr` already makes for a local read), so the arm is a
no-op; the ten remaining sites are `s = "hello"`, and CRuby 4.0.9 without
`--enable-frozen-string-literal` mutates that literal, so they belong to the
parked immutable-String mutator model. Then (n2): a receiver the emitter spells
as a scalar|String UNION (`x = ARGV.size > 0 ? 1 : s` over a mutable `SpStr`)
had no form for `strip`/`squeeze`/`b`/`swapcase`/`delete`/`center`/`tr_s`
(three helpers picked their generic raising arm for a union argument; Crystal's
String has no `b`/`tr_s`, an `SpStr` has no read `squeeze`). Ruby's transforms
answer FRESH Strings and this program appends to each answer, so the new gated
`sp_strxr*` family answers `SpStr` (uniform `Array(SpStr)`). The claim needs the
receiver's two arms to be a String-ish one and a non-String SCALAR, so no
container can hide in the union and the run-time `case` dispatch stays honest;
`delete` takes one one-byte literal selector without `^`, `center` an
(Int, String) pair, `tr_s` two Strings reusing `SpTr.translate_squeeze`, and any
other run-time kind raises Ruby's NoMethodError. Manifest delta is EXACTLY one
program (`test_boxed_transform_poly_answer`, hash-only) which goes
**BUILDFAIL→PASS** byte-identical to CRuby; a 49-program check of every non-PASS
program mentioning `squeeze`/`swapcase`/`tr_s` shows that as the only new
transition (the two other differences are gains the committed 1,991 baseline has
not counted yet). Gate green (build, refusal gate, manifest 2,154 emitted /
9,159, inventory clean at 32 rows, ledger agree=117/refuse=17/diverge=0). Counts
at HEAD: **PASS 2,011 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED 7,005**;
the baseline still equals the 1,991 adoption until the next driver-owned full
run. `make test` not run: only `src/codegen_crystal.c` changed, which the C
backend never reads. `experiments/2026-11-17-poly-union-string-transform.md` has
both measurements.

Earlier — last updated: 2026-11-17 (driver iteration 2 — item (n1): **a Range index READ
on a mutable `SpStr`**, the one exposure the bang-mutator rung left.
`SpStr#[]` existed only as `[](i : Int)`, so `s.replace(s[1..])` emitted
`s[(1_i64..)]` and failed to build. A gated `if (g->uses_str_range)` helper
(`sp_str_range` with String / SpStr / `String | SpStr` overloads over Crystal's
`String#[]?`) now answers Ruby's slice, and the pair form keeps `sp_mut_slice`,
whose negative-length nil is already Ruby's rule (Crystal raises
`ArgumentError`). Measured on CRuby 4.0.9 first: 24 range shapes and 13 pair
shapes, 0 mismatches. The claim lives in `cr_emit_call_special`'s mutable-SpStr
mutator block — a first arm placed in `cr_emit_index_call` never fired, because
that block answers `[]` first (DBG-confirmed: zero index calls for the node) —
plus a second arm in `cr_emit_index_call` for the `slice(1..2)` alias, which
builds an `[]` call directly. Manifest delta is EXACTLY **one program**
(`test_loop_size_hoist_mutators`, hash-only), which goes **BUILDFAIL→PASS**
byte-identical to CRuby; the one-program subset through
`scripts/crystal_corpus.sh` reports PASS, so nothing else can move; 0 new DIFF,
nothing owed. Gate green (build, refusal gate, manifest 2,154 emitted / 9,159,
inventory clean at 32 rows, ledger agree=117/refuse=17/diverge=0). Counts at
HEAD: **PASS 2,010 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 7,005**;
the baseline still equals the 1,991 adoption until the next driver-owned full
run. `make test` not run: only `src/codegen_crystal.c` changed, which the C
backend never reads. `experiments/2026-11-17-spstr-range-index.md` has the
probes and the dead-end arm.

Earlier — last updated: 2026-11-17 (driver iteration 1 of the resumed loop — item (c): **the
remaining mutable-String in-place mutators**. Crystal's `String` has no `chop!`,
`squeeze!`, `lstrip!`, `rstrip!`, `delete!`, `delete_prefix!`, `delete_suffix!`,
`tr!` or `tr_s!`, so all nine were named refusals even on a mutable `SpStr`. A
gated `if (g->uses_spstr_bang_more)` reopen now gives the buffer Ruby's in-place
forms, and `if (g->uses_spstr_tr)` appends the `SpTr` charset translator.
Measured on CRuby 4.0.9 first (42 tr/tr_s cases, 0 mismatches against a Ruby
transcription, then the Crystal implementation against 43 in-place operations):
a leading `^` in a from-set is a COMPLEMENT (a lone `^` is a literal caret), the
from-set maps POSITIONALLY onto the to-set, `tr_s!` squeezes runs of characters
that CAME FROM THE TRANSLATION (`"abca".tr_s("a","b")` is `bbcb`), `delete!`
takes the INTERSECTION of its selectors, `tr!`/`tr_s!` answer nil only when no
character was TRANSLATED (`"aab".tr!("a","a")` is `"aab"`), and the other seven
answer nil when the text did not change (`delete_prefix!("")` included). The
emitter claims the nine names only on `cr_value_is_spstr` receivers with literal
charset arguments, so a definite immutable String keeps its named refusal.
Measured: manifest delta EXACTLY **6 programs** (2,148 → 2,154 emitted) — **5
REFUSED→PASS** (`test_string_squeeze_empty_set`,
`test_string_delete_prefix_suffix_bang`,
`test_range_begin_end_polyarr_include_delete_bang`,
`test_issue_3227_bang_mutators`, `test_string_bang_mutators`) and one honest
REFUSED→BUILDFAIL exposure (`test_loop_size_hoist_mutators`, whose next seam is a
Range index READ on an `SpStr`, `s[1..]`). The 28-program name subset through
`scripts/crystal_corpus.sh` shows exactly those six transitions and 0
regressions; 0 new DIFF, nothing owed. The same turn measured and recorded the
handoff's worry as a dead end: multi-SET and empty-set `squeeze` already agree
with CRuby (the non-bang half of `string_squeeze_empty_set` runs byte-identically
at HEAD with the `squeeze!` lines deleted). Gate green (build, refusal gate,
manifest 2,154 emitted / 9,159, inventory clean at 32 rows, difference ledger
agree=117/refuse=17/diverge=0). Counts at HEAD: **PASS 2,009 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 111 / REFUSED 7,005**; the baseline still equals the 1,991
adoption until the next driver-owned full run. `make test` not run: only
`src/codegen_crystal.c` changed, which the C backend never reads.
`experiments/2026-11-17-spstr-bang-mutator-family.md` has the tables.

Earlier — last updated: 2026-11-17 (driver iteration 3 — a RECONCILIATION turn that validates
and lands the in-flight `## NEXT` item (b2): **the OTHER String mutators on a
proven-frozen receiver answer Ruby's `FrozenError`**, together with the
per-FILE `# frozen_string_literal: true` fact the rung needs to be honest. The
claim table was measured name by name on CRuby 4.0.9, because Ruby's mutability
check is not uniformly first: an argument conversion, an index range, an arity
error or an unknown option can win the race, and a wrong-class raise is a hidden
divergence. `cr_str_mut_frozen_raise` therefore claims the raise only for the
shapes where nothing can raise first — `concat` (any argc), `prepend`,
`replace`, `force_encoding`, `delete_prefix!`/`delete_suffix!`, the zero-argument
bang family, `chomp!` (argc<=1), `<<` (a definite String/SpStr argument or an
in-range literal codepoint), `squeeze!`, `delete!`, `tr!`/`tr_s!` and
`gsub!`/`sub!` (a definite String pattern/replacement) — and the receiver and
arguments are evaluated in Ruby's order before the raise (the old two-name arm
dropped them). `scrub!` stays out (a clean frozen String answers the receiver),
as do `[]=`/`setbyte`/`encode!` (the index/keyword hash is validated first).
The second half is the fact the first half rests on: the `fzl` node flag is
SPINEL's policy of freezing every literal, not the source's pragma, so
`cr_str_frozen_static`/`cr_str_value_is_fresh` answered `"lit".frozen?` with
`true` in a file that carries no pragma (CRuby: `false`). The parser now records
Prism's magic-comment list per file (`sp_src_file_note_frozen_lit`, last key
wins, as CRuby does) into `nt_put_file_frozen_lit`, and both literal arms ask
the node's file — a latent divergence closed for every pragma-less program.
Two measured traps on the way: a node walk over a local's single write was
unbounded, and `str = str` points the pair at ITSELF, so `cr_is_dir_path_call`
(reached once the arm asked this for every mutator receiver) spun the emitter
for minutes (fixed: depth-bounded); and the walk itself was a scan of every node
per read, so `cr_local_single_write_value` now answers from a once-built
`(scope, name)` index (`cr_lsw_build`). Measured: manifest delta is EXACTLY **5
programs** (2,145 -> 2,148 emitted) — the three REFUSED targets
(`test_string_frozen_mutation_raises`, `test_frozen_string_append_guard`,
`test_frozen_literal_hash_key`) plus the two baselined PASSes whose literal
freshness answer changed (`test_straight_line_append_accumulator`,
`test_string_concat_value_snapshot`). The 7-program subset through
`scripts/crystal_corpus.sh` is **6 PASS / 1 REFUSED**: the three are
REFUSED->PASS, both canaries hold, iteration 2's `slice!` PASS holds, and
`test_frozen_mutation_arg_eval_order` keeps its named refusal at its Hash-value
`freeze` seam. 0 new DIFF, so nothing is owed. Gate green (build, refusal gate,
manifest 2,148 emitted / 9,159, inventory clean at 32 rows, difference ledger
agree=117/refuse=17/diverge=0). `make test` runs for the shared-code change: every
suite that ran passed, and its one failure (`rbs-seed` `untyped_recv_string_surface`,
`crypt` returns EINVAL here) is PRE-EXISTING and environmental — proved by
stashing the change, rebuilding at HEAD and reproducing the same exit, with the
C backend's emitted C byte-identical. Counts at HEAD: **PASS 2,004 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 110 / REFUSED 7,011**; the baseline still equals the 1,991
adoption until the next driver-owned full run.
`experiments/2026-11-15-frozen-string-mutator-raises.md` has the probe tables,
the claim set and the traps. This is the reconciliation the driver asked for
after a turn was killed mid-work on a dirty tree.

Earlier — last updated: 2026-11-15 (driver iteration 2 — **(b) a frozen or FRESH String
receiver for `String#slice!`**. `test_string_slice_bang_two_arg_nonvar_recv` was
refused at three sites; probed first (CRuby 4.0.9): the mutability check runs
BEFORE any index validation, so a frozen receiver answers
`FrozenError: can't modify frozen String: "abc"` for EVERY argument kind
(Integer/String/Regexp/Range) and every out-of-range or negative index, while a
`dup`/`+` value mutates normally. `cr_recv_is_frozen_str_value` is
`cr_str_frozen_static == 1` (which already claims the fzl literal, a
single-write local, `freeze`, `-@`, `MatchData#string` and a bare call's proven
tail — a superset of iteration 917's `cr_recv_is_frozen_string`, so its three
existing users keep their gate) plus a NEW conditional arm: every String branch
proven frozen (an `if` with no `else` answers nil → NoMethodError, so a missing
ElseNode keeps its refusal); the arm evaluates the receiver then the arguments,
in Ruby's order, then raises. `cr_str_value_is_fresh` is the second piece: a
String object no other name holds (a mutable literal, `dup`, `clone` of a value
not proven frozen, a conditional over fresh values, `concat` over one — NEVER a
local; every node analyzer-typed `TY_STRING`, so the spelling is one Crystal
String and never a `String | SpStr` union `SpStr.wrap` cannot take), and
`slice!` on it takes the existing `sp_str_slice_bang*` helper through
`SpStr.wrap(<value>)`. The hand-patched probe found the seam the target hides:
**Crystal 1.21 removed `String#concat`**, so the `concat`-on-a-Crystal-String
spelling that reaches the emitter today does NOT build; for a fresh value Ruby's
`concat` is exactly `recv + arg + …`, which is the new all-String-arguments arm.
Manifest delta EXACTLY one program (2,144 → 2,145 emitted) — the target,
**REFUSED→PASS**, byte-identical to CRuby — so no baselined PASS re-emits; 0 new
DIFF, nothing owed. Gate green (build, refusal gate, manifest, inventory 32
rows, ledger agree=117/refuse=17/diverge=0). Counts at HEAD: **PASS 2,001 /
DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 7,014**;
`test/crystal_corpus_baseline.txt` still equals the 1,991 adoption (run
`20261115-042058`) — credit against HEAD, never re-baseline from a subset.
`experiments/2026-11-15-frozen-and-fresh-string-recv.md` has the probes.

Earlier — last updated: 2026-11-15 (iteration 26 of the resumed loop, the driver's
eighteenth — a RECONCILIATION turn that validates and lands the in-flight
`## NEXT` item (a), **the mutable String ELEMENT model**. A `String#split`/
`#lines` answer whose elements the program mutates in place is now
`Array(SpStr)`. `cr_str_elems_shape` is the shape (the (separator, limit) /
separator forms on a `TY_STRING`/`TY_STRBUF` receiver, no block, no
program-defined method of that name); `cr_elems_mutated` asks whether a String
mutator runs on an element (`<<`, `insert` and `clear` are String AND Array
mutators, so they are skipped when the receiver's analyzer kind is Array/Hash);
`cr_elem_container_step` walks one element→container hop by node kind only, so
the pre-pass and the emitter answer the same question; and `cr_str_elems_value`
is the call-site arm, which renders the inner `split`/`lines`/`to_a` spelling
into a temp buffer and wraps it in the gated `sp_str_elems`
(`a.map { |e| SpStr.new(e) }`), leaving the separator, limit, `chomp:` keyword
and `to_a` hop untouched. The scan answers (`cr_scan_is_spstr`,
`cr_value_is_spstr_array_lit`, `cr_value_mut_container`, `cr_pushed_spstr`,
`cr_spstr_mutator_recv`) now see such a call's element handle, so a block
parameter over it IS the buffer and a callee reached through the call site is
`String | SpStr`; `chomp!(separator)` goes through the gated `sp_mut_chomp_b`
(Crystal has no argument form; Ruby's paragraph mode stays refused). Measured:
manifest delta is EXACTLY **10 programs** (2,135 → 2,144 emitted) — the 9
targets plus the baselined PASS `test_mutable_str_into_str_array`, re-emitted
with an `SpStr` local annotation and re-run PASS. The 15-program family subset
through `scripts/crystal_corpus.sh` is **10 PASS / 5 REFUSED**: the nine are
REFUSED→PASS and the five others keep their NAMED next seam (`retry` ×3,
`String#b`, `GC.stat`, re-confirmed with `SPINEL_CRYSTAL_WHYS=1`). No new DIFF,
so nothing is owed; the three adjacent candidates (`test_boxed_transform_poly_answer`
BUILDFAIL, `test_string_slice_bang_empty` and `..._two_arg_nonvar_recv` REFUSED)
were re-measured unchanged. Gate green (build, refusal gate, manifest 2,144
emitted / 9,159, inventory clean at 32 rows, difference ledger
agree=117/refuse=17/diverge=0). Counts at HEAD: **PASS 2,000 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 110 / REFUSED 7,015**; `test/crystal_corpus_baseline.txt`
still equals the 1,991 adoption (run `20261115-042058`), so these nine gains are
credit against HEAD until the next driver-owned run confirms 2,000 — re-baseline
only from a FULL run. `experiments/2026-11-15-mutable-string-elements.md` has the
probes, the refusal census and the traps. The driver had refused to start
iteration 19 on the dirty tree; this commit is the reconciliation it asked for.

Earlier — last updated: 2026-11-15 (iteration 25 of the resumed loop, the driver's
seventeenth: **the ledger's two stale DIVERGE pins are promoted** — a
`scripts/crystal_difference_test.sh`-only change, no emitter or runtime edit, so
no manifest, inventory or baseline move. Both cases the file pinned as
`expect_diverge` had printed the advisory "now AGREES with CRuby — promote to
expect_agree?" NOTE on every gate run. Each pinned source was emitted, built and
run against CRuby 4.0.9 and each is byte-identical: the Hash pair is materialized
as Ruby's `[key, value]` Array at the top of a one-parameter block
(`h.map() do |k, v| pair = [k, v]; pair.inspect() end`, old-loop 557) and
`TrueClass === x` / `FalseClass === x` are emitted as the EXACT tests
(`p((b == true))`, `p((f == false))`, old-loop 553). They are now pinned with the
STRICTER `expect_agree` — which FAILs on any difference, where the diverge pin
only printed a NOTE — under labels that no longer say `diverge`:
`p25_hash_pair_is_array`, `p25_bool_class_identity`, in the style of
`string_index_char_closed` before them. The file held exactly TWO
`expect_diverge` cases (the handoff's "other three" was a stale reading), so its
DIVERGE section pins none today and the gate prints no NOTE; the helper and the
section header stay for the next known divergence. Full gate green: build,
refusal gate, manifest `PASS (9159 programs, 2135 emitted, 7024 refused)`,
inventory `PASS (32 DIFF programs classified)`, difference ledger
`agree=117 refuse=17 diverge=0`. Counts UNCHANGED at HEAD: **PASS 1,991 /
DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 7,024**, baseline equals HEAD,
inventory clean at **32 rows (26 structural, 6 environmental, 0 fixable)**,
nothing owed.
`experiments/2026-11-15-ledger-diverge-promotions.md` records the probe.

Earlier — last updated: 2026-11-15 (iteration 24 of the resumed loop, the driver's
sixteenth: **`## NEXT` item (a) measured and CLOSED with no source change** —
the zero-argument String bang on a `String | SpStr` union is NOT a latent build
error. Crystal instantiates a def whose parameter carries a type RESTRICTION per
call-site argument type (`typeof(id(f))` is `Foo`, `typeof(id("x"))` is
`String`), so `id(s).downcase!()` with an SpStr argument is `SpStr`'s own method
and BUILDS, and `test/inline_block_operands_not_held` fails only on its parked
`m + t` seam. Over the newest run's 20,655 build logs NO BUILDFAIL names any of
the six bangs, and the nineteen-name matrix on the parameter slot, the global
slot and an ivar reader is already honest (the claimed names PASS, the other
thirteen REFUSE by name), so the prescribed refusal fires on nothing and the
six-helper alternative would ADD a divergence — `sp_mut_upcase`'s generic arm
answers `nil` where Ruby answers the mutated String. Counts UNCHANGED at HEAD:
**PASS 1,991 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 7,024**, baseline
equals HEAD, inventory clean at **32 rows (26 structural, 6 environmental, 0
fixable)**, nothing owed.
`experiments/2026-11-15-union-zero-arg-bang-survey.md` records the five probes,
including the two shapes that DO build-error — `b = [s, 1][0]` and `h[:k]`,
whose compile-time type is `(Int64 | SpStr)` with NO String member, the same
shape `test_boxed_transform_poly_answer` is BUILDFAIL on today. That is item
(b)'s family, and its answer is a real `SpStr` element, not a refusal.

Earlier — last updated: 2026-11-15 (iteration 23 of the resumed loop, the driver's
fifteenth: **the adoption — the baseline comes up to HEAD, no source change**.
`test/crystal_corpus_baseline.txt` had been written at `1384d042a` and still said
**1,846 PASS** while the tree measured **1,991**: the corpus gate only stops a
BASELINED PASS from falling, so a 145-PASS lag means it stopped guarding the
tree's real state. The newest driver run, `20261115-042058`, is a DELTA run (it
re-ran 15 programs and inherits the rest of its 9,159 verdicts back to the
2026-11-13 FULL re-run `20261113-032829`), and a delta reuses a verdict only
while BOTH the emitted `.cr` hash and the test source are unchanged — its
`env.txt` and the anchor's agree (`ruby 4.0.9`, `Crystal 1.21.1`), so the
inherited rows are still the oracle's answer. It was taken two commits back, so
the honest rule is: take the run's verdict where the emission is byte-identical
at HEAD, MEASURE the programs where it is not. `diff`ing HEAD's manifest against
the run's `emit.tsv` named **five**: `test_array_new_bare_receiver` re-emits and
holds PASS, `test_shift_slice_values_at_recv_root` BUILDFAIL→**PASS**,
`test_scan_param_subject_hash_keys` and `test_sub_block_value_operands`
REFUSED→**PASS**, `test_inline_block_operands_not_held` REFUSED→BUILDFAIL at its
two parked seams; re-running those five through `scripts/crystal_corpus.sh` gave
**PASS 1,991 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 7,024**, exactly
what the handoff predicted and consistent with the manifest leg's `2135 emitted,
7024 refused`. The baseline was rewritten IN PLACE (its own key order, unchanged
rows verbatim): 9,159 rows, key column byte-identical, 155 status rows changed —
103 REFUSED→PASS, 40 BUILDFAIL→PASS, 2 DIFF→PASS, 9 REFUSED→BUILDFAIL (the
exposures the recent rungs recorded), 1 BUILDFAIL→DIFF — and **zero** `PASS→`
rows; `crystal_corpus_gate.sh` on the merged HEAD statuses reports
`PASS (1991 PASS baselined, 0 regressions)`. The run's inventory check (rc 1)
named three debts, all settled: `test_dir_entries_children` and
`test_ivar_recv_before_boxed_index_user_brackets` are PASS today (rows removed),
and `test_comparator_block_arity` gets a row, `sort-order`/`structural` — the
divergence is `%w[bb a ccc].sort { |x| x.length }`, a one-parameter block whose
Integer answer IS the comparison, so the comparator is inconsistent and the
permutation is algorithm-DEFINED (CRuby `["ccc","a","bb"]`, Crystal
`["bb","a","ccc"]`), while the consistent comparators on the same lines agree;
matching CRuby means porting `ruby_qsort`'s comparison order, NOT changing
`sp_sort_cmp`. Inventory clean at **32 rows (26 structural, 6 environmental, 0
fixable)** against both the new baseline and the run's results. Gate green:
build, refusal gate, manifest (9,159 programs, 2,135 emitted — no bytes moved),
inventory, difference ledger (agree=115 refuse=17 diverge=2, the two advisory
NOTEs unchanged). **HEAD now equals the committed baseline: PASS 1,991 / DIFF 32
/ EXITDIFF 2 / BUILDFAIL 110 / REFUSED 7,024, nothing owed.**
`experiments/2026-11-15-adopt-corpus-20261115-042058.md` has the probes and the
adoption recipe.

Earlier — last updated: 2026-11-15 (iteration 22 of the resumed loop, the driver's
fourteenth: **a Ruby String mutator answers its RECEIVER — the chain** —
`id(u).upcase!.sub!("W") { |m| m + m }` (`test/sub_block_value_operands.rb`) was
refused at `sub!`, and the missing fact was Ruby's, not the emitter's: an
in-place mutator hands out its RECEIVER, or nil when it changed nothing, so the
next call runs on THAT value. The first link already worked (`def id(v) = v` is
an SpStr-returning forwarder, so `id(u).upcase!` emits `sp_mut_upcase(id(u))`,
typed `SpStr?` exactly as Ruby's answer is). `cr_spstr_bang_answer` claims a
zero-argument `upcase!`/`downcase!`/`capitalize!`/`strip!`/`chomp!`/`reverse!`
whose EMITTED answer really is that `SpStr?` — the shared handle, another such
answer (so a longer chain wraps once per level), or for `upcase!` a value that may
hold the handle — and excludes the `String | SpStr` PARAMETER slot (whose
write-back arm answers `String | SpStr | Nil`, where `.sub!` would not compile)
and any program that names the method. `cr_emit_recv` needed no new machinery:
its nilable-receiver chain already raises Ruby's `undefined method 'sub!' for
nil` through the gated `sp_nil_recv`, guarded by `g->nil_ok` so the
NilClass surface (`nil?`/`inspect`/`is_a?`/`equal?`/the print arguments) keeps its
nil-tolerant read; the SpStr mutator arm takes such an answer as its receiver.
Lifting the refusal exposed a second latent gap the program needed:
`r << s.sub("W") { }` on a mutable String, where Crystal defines `sub`/`gsub` only
on `String` — Ruby's non-bang form answers a NEW String and leaves the receiver
and every alias alone, so a `class SpStr` reopen gated on `uses_spstr_sub_block`
answers `to_s.<call>(pat) { |m| block.call(m) }` (Ruby reads a String pattern
LITERALLY here, as Crystal does: `"axb".sub("a.") { }` matches nothing in both).
Measured: manifest delta EXACTLY the two lifted refusals of 9,159
(2,133→2,135 emitted, 7,026→7,024 refused) — the target REFUSED→**PASS**
byte-identical to live CRuby 4.0.9, and its sibling
`test/inline_block_operands_not_held` REFUSED→BUILDFAIL at two PRE-EXISTING seams
(`m + t` with a mutable-String operand; `id(s).downcase!()` on a union, where
Crystal's `String` has no `downcase!`), both recorded in `BLOCKERS.md` with their
unblocks; the measured one-line `String#+` fix did NOT make that arm fire and was
reverted. A 71-program subset — every EMITTED program mentioning `sub`/`gsub`/a
bang mutator — reports 65 PASS / 6 BUILDFAIL with zero PASS regressions. Gate
green: build, refusal gate, manifest (9,159 programs, 2,135 emitted), inventory
(33 classified rows, no new DIFF), difference ledger (agree=115 refuse=17
diverge=2, the two advisory NOTEs unchanged). Counts at HEAD: **PASS 1,991 /
DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 7,024**; the driver's next full
run confirms.

Earlier — last updated: 2026-11-15 (iteration 21 of the resumed loop, the driver's
thirteenth: **a Ruby String mutator on a NILABLE GLOBAL slot** — `$s = +"abc"`
gives the global a `SpGlob` slot spelled `@@s : (String | SpStr)?` (the union
from `spstr_globs`, the `?` because Ruby's unset global is nil) and NOTHING
claimed a mutator call on that read: `cr_read_is_spstr` asks a LOCAL read's name
in `spstr_locals` and `cr_value_is_spstr` has no `NK_GlobalVariableReadNode`
branch at all, so `test/scan_param_subject_hash_keys.rb`'s `$s.upcase!` inside
`def hash` was refused. The one-line fix — a global branch in
`cr_value_is_spstr` — was measured and REJECTED: that set is read from ~40 call
sites (parameter widening, container pins, the `dup` model, `is_a?(String)`) and
`SpStr`'s read surface is CURATED, so every read the class lacks (`$s.scan`,
`$s.chars`) becomes a build error. Instead `cr_glob_spstr_recv` claims the read
at the mutator position only, asking three things: the name is in `spstr_globs`,
the slot really is the union (`!cr_glob_poly` + `cr_glob_slot_type == "String"`,
the declaration's own test), and EVERY write hands it an SpStr — that clause is
what makes the helper's plain-String arm UNREACHABLE rather than a silently
wrong `SpStr.wrap` copy, so a global that can hold a plain String (or is written
by `||=`/`&&=`/`op=`/a mass-assign target, whose landing value this scan cannot
see) keeps today's refusal: the immutable-String mutator model stays parked.
`cr_emit_glob_str_mutator` emits `sp_glob_spstr(<recv>, "<name>").<name>` for
the eight zero-argument mutators `SpStr` defines, guarded by
`!cr_any_method_named` as well as `cr_user_method_ok` (the latter does not see a
reopened builtin), with the receiver NIL-TOLERANT through `cr_emit_recv_nilok` —
an early version carried the call position's `.not_nil!` and the nil arm was
silently dead. The gated helper rides its own `uses_glob_spstr` flag (the shipped
`sp_mut_upcase` generic overload is live for `String | SpStr` PARAMETERS where a
nil can never occur) and raises Ruby's `undefined method 'upcase!' for nil`,
setting `uses_no_method_error` beside it. Measured: manifest delta EXACTLY ONE
row of 9,159 (2,132→2,133 emitted, 7,027→7,026 refused) — the target
REFUSED→**PASS** byte-identical to live CRuby 4.0.9 through
`scripts/crystal_corpus.sh`; a VALUE-position `p $s.upcase!` probe prints
`"ABC"` like CRuby; a global with NO write is the poly `SpValue` slot, is not
claimed, and emits byte-identical to the base commit (checked against a stashed
build), so its pre-existing BUILDFAIL stays and no honesty regressed. The
extraction into the helper was proved neutral by the manifest hash (`a1d59732…`
before and after) — the first extraction had inverted `cr_user_method_ok`'s
polarity (inline `!`-requirement ⇒ positive bail-out) and its delta had gone to
ZERO rows. Gate green: build, refusal gate, manifest (9,159 programs, 2,133
emitted), inventory (33 rows, no new DIFF), difference ledger (agree=115
refuse=17 diverge=2, the two advisory NOTEs unchanged). Counts at HEAD:
**PASS 1,990 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED 7,026**; the
driver's next full run confirms.

Earlier — last updated: 2026-11-15 (iteration 20 of the resumed loop, the driver's
twelfth: **the three seams between `test/shift_slice_values_at_recv_root.rb` and
PASS, landed as ONE rung** — (1) a `dup` method TAIL answers the mutable buffer:
`cr_tail_dup_is_registered_spstr` spells `def title = "abcdefghij".dup` as
`SpStr.new("abcdefghij")` when the node is the tail of a def the SpStr scan
registered in `spstr_returns` (that registration is exactly why every mutator
CALL on the answer already used the SpStr helpers — body and call site
disagreed), gated on `cr_method_answer_mutated` because the buffer's read
surface is curated and a tail nobody mutates must keep Crystal's `dup`; the
mutator-name list moved out of `cr_local_mutated_string` into
`cr_name_is_str_mutator`, the walk both predicates consult; (2) multi-argument
`String#prepend` FOLDED and last iteration's refusal removed — measured
`s = "ab"; s.prepend(s, "c")` is `"abcab"`, so Ruby reads every argument before
mutating (the snapshot `sp_concat_n` needed) and lands them in order, hence
`sp_mut_prepend_n(s, *args)` prepends `args.map { |x| x.to_s }.reverse` and
answers the receiver, three arms mirroring `sp_mut_prepend`, guarded by
`!cr_any_method_named` (cr_user_method_ok does not see the baselined PASS
`test_share_strings_prepend_override`'s `class String; def prepend(a, b)`);
(3) `Array#shift(n)`/`#pop(n)` answer Ruby's `negative array size` through a
gated `sp_arr_shift_n`/`sp_arr_pop_n` (Crystal names its own text; the two agree
on 0, past the end, and on the elements returned), both operands arguments so
the count is evaluated before the check as Ruby does, gated to an array receiver
kind with a TY_INT/TY_BIGINT count and no program method of the name. Measured:
manifest delta EXACTLY TWO rows of 9,159 (2,131→2,132 emitted, 7,028→7,027
refused) — the target REFUSED→**PASS** byte-identical to live CRuby 4.0.9 and
`test_array_new_bare_receiver` (re-emitted by the shift helper) holds PASS; a
2-program `crystal_corpus.sh` run reports `PASS 2`, the target the only status
change, so nothing else can move. The four multi-argument-`prepend` programs are
UNCHANGED manifest rows — they refuse at an earlier obstacle, the fold exposed
nothing. Gate green: build, refusal gate, manifest (9,159 programs, 2,132
emitted), inventory (33 rows, no new DIFF), difference ledger (agree=115
refuse=17 diverge=2, the two advisory NOTEs unchanged). Counts at HEAD:
**PASS 1,989 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED 7,027**; the
driver's next full run confirms.

Earlier — last updated: 2026-11-15 (iteration 19 of the resumed loop, the driver's tenth:
**`Hash#values_at`/`#fetch_values` over the BOXED hash, and multi-argument
`String#prepend` refused by name** — the handoff's premise ("the `values_at`
overload is all that stands between `test_shift_slice_values_at_recv_root` and
PASS") was DISPROVED by hand-patching the emitted `.cr` in dependency order: it
is a FOUR-seam program. Seam 1, the boxed hash met by a typed key array
(`table()` emits `sp_to_h(...) : Hash(SpValue, SpValue)`, the analyzer calls it
`TY_POLY_POLY_HASH`, the key array stays `Array(String)`), is LANDED: the keys
now stay RAW at the call site and a boxed helper takes any key array —
`sp_hash_values_at_boxed` boxes each key and pads a miss with nil,
`sp_hash_fetch_values_boxed` fills `KeyError#key` through the `sp_hash_key_field`
helper `sp_hash_fetch_any` already uses (iteration 18's attempt boxed at the CALL
SITE and only moved the error to `KeyError#sp_key=`, which takes the Raw union;
and the names are DISTINCT, not overloads, because a pinned boxed local boxes its
keys at the call site and the more specific receiver overload would then win and
re-create that error). Both ride their OWN `uses_*_boxed` flags — sharing the
shipped `uses_hash_values_at`/`uses_key_error_key` blocks re-emitted every
typed-helper program. Probed byte-identical to CRuby for `[50, 10]`, `[50, nil]`,
`key not found: "nope"` and `e.key`; the one residual, `e.receiver.class`
answering `SpValue` for Ruby's `Hash`, is IDENTICAL on the typed path (the same
`e.sp_receiver = sp_box(h)`), so it is the parked class-value rendering, not a new
divergence. Seam 2 (`def title = "lit".dup` must answer an `SpStr`: the mutator
CALLS already take the SpStr helpers on that receiver while the body emits a plain
Crystal `String`) is the parked mutable-String model's method-tail hole; seam 3,
multi-argument `String#prepend`, is refused BY NAME this iteration — Ruby prepends
its arguments FORWARD (`s.prepend("a","b")` is `"ab"+s`) so an in-place `SpStr`
chain must run BACKWARDS, and the four other programs mentioning that shape are
honest refusals today, so a fold would only trade each for a next-seam build
error; seam 4 is `Array#shift(-1)`'s Ruby `negative array size` text. The refusal
is guarded by `cr_any_method_named` because the baselined PASS
`test_share_strings_prepend_override` reopens `class String` with its own
`prepend(a, b)` and `cr_user_method_ok` does NOT see a reopened builtin.
Measured: the manifest delta is EXACTLY **1** program of 9,159 (2,132 → 2,131
emitted, 7,027 → 7,028 refused) — `test_shift_slice_values_at_recv_root`
BUILDFAIL→REFUSED, the status the baseline already records, so iteration 10's
honesty debt is closed. A 10-program subset (both typed-helper users, the reopen
program, the multi-argument array `prepend` users, the target) reports 7 PASS /
3 REFUSED with EVERY ROW EQUAL TO THE BASELINE: 0 PASS regressions, 0 new DIFF,
the inventory untouched at 33 rows. Gate green: build, refusal gate, manifest
(9,159 programs, 2,131 emitted), inventory (33 classified rows), difference
ledger (agree=115 refuse=17 diverge=2, the two advisory NOTEs unchanged; the
refusal arm was then extracted into `cr_str_prepend_multi_refuse` so the 9,576-line
`cr_emit_call_special` does not grow, and the manifest `check` re-passed identical
plus the fast gate went green again). Counts
at HEAD: **PASS 1,988 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED 7,028**
(no PASS move — the gated program is a refusal); the driver's next full run
confirms.

Earlier — last updated: 2026-11-15 (iteration 18 of the resumed loop, the driver's ninth:
**`Array#slice!` with a boxed or parenthesised index — Ruby's `to_int` and the
run-time Range split** — the handoff named the AST test
`nt_kind(argv[0]) == NK_RangeNode` as the miss, and it is one, but unwrapping the
parentheses is not the fix: the analyzer's TYPE decides, and it says POLY for both
shapes (`a.slice!(pick(n))` and `a.slice!((churn; 5))`). The single-index arm now
picks its helper by that kind — a literal Range / `TY_RANGE` / `TY_FLOAT_RANGE`
keeps the shipped `sp_slice_bang_r`, `TY_INT`/`TY_BIGINT` take the new scalar
`sp_slice_bang_idx` (Ruby's `T?` element), everything else takes
`sp_slice_bang_1`, which splits at run time on `idx.is_a?(Range)` and answers
Ruby's own union `Array(T) | T | Nil` (a stand-alone Crystal probe confirmed the
union and the narrowed `[]` arm render Ruby-style). The scalar path coerces through
`sp_slice_bang_int`, because Ruby reads the index through `to_int`: an Integer or a
Float (truncated) answers, a `to_int` object whose answer is not an Integer gets
Ruby's SECOND TypeError, nil gets "no implicit conversion from nil to integer", a
Bool names itself `true`/`false` — a helper, not `idx.to_i64` (whose String arm
silently answers 0) and not the shipped `sp_to_int_arg` (sharing it would re-emit
every `dig` program), so it rides its own `uses_arr_slice_idx` flag. The
`.not_nil!` the arm appended is kept only for the pre-existing (start, len) and
literal-Range spellings: for the newly claimed single-index forms Ruby's nil at
`a.slice!(99)` IS the observable answer. Same mechanism, the read half:
`[1, 2, 3, 4][pick(n)]` emits `sp_arr_at_1` (Ruby answers the ONE element for a
scalar and the slice for a Range where Crystal's `[]` takes Int OR Range and a union
holding a Float matches no overload), gated to a FRESH literal receiver and off the
nested store (`cr_index_read_stored_through`) after a broad gate regressed three
baselined PASSes. A `String#[]` named refusal for the same shape was written and
REMOVED: five baselined PASSes turned BUILDFAIL and a debug probe printed identical
kinds (receiver 6 STRING, index 50 POLY, call 6 STRING) at a site that compiles
natively and one that does not — no sound gate without the parked emitted-union
member list. Measured: manifest delta EXACTLY **6** programs (2,128 -> 2,132
emitted, 7,031 -> 7,027 refused), all six re-run:
`test_cycle_slice_delete_at_join_recv_hold` and `test_slice_bang_boxed_index_range`
REFUSED->**PASS** byte-identically, `test_poly_index_range_forms` and
`test_poly_index_range_read_local` hold PASS, `test_float_range_index_boxed` stays
BUILDFAIL (its committed-baseline status) and `test_shift_slice_values_at_recv_root`
REFUSED->BUILDFAIL — the honesty debt of lifting a refusal, now in BLOCKERS with its
unblock (`Hash#values_at` over the boxed `Hash(SpValue, SpValue)` with an
`Array(String)` key array; boxing the keys at the call site only moves the error to
`KeyError#sp_key=`). Gate green: build, refusal gate, manifest (9,159 programs,
2,132 emitted), inventory (33 classified rows), difference ledger (agree=115
refuse=17 diverge=2, the two advisory NOTEs unchanged). Counts at HEAD: **PASS
1,988 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 / REFUSED 7,027**; the driver's next
full run confirms, and the next adoption should read exactly that.

Earlier — last updated: 2026-11-15 (iteration 17 of the resumed loop, the driver's eighth:
**Ruby's `String#slice!` on every holder of the mutable-String handle — and the
nil it answers** — the frontier's framing ("the name is absent from
`cr_spstr_mutator` and from `SpStr`") was wrong twice: `slice!` has its OWN arm
and four gated helpers (`sp_str_slice_bang2/_i/_s/_r`), and what was missing was
the RECEIVER predicate plus Ruby's answer. Two receivers stayed refused because
no predicate reached them — `d = "abc".dup` (emitted `SpStr.new` only when
`cr_local_mutated_string` recognises the mutation, and `slice!` was not in that
name list, so the local never reached `spstr_locals`) and the ivar slot
`@s : String | SpStr` (`cr_ivar_slot_is_spstr_only` answers it, and the helpers
took `s : SpStr` alone). One helper `cr_recv_is_spstr_slice` now spells the
predicate, and the helpers take `String | SpStr` with a `NoMethodError` arm no
gated receiver reaches. THEN the real bug: the arm appended `.not_nil!` unless
`nil_ok`, and Ruby's `slice!` answers **nil for a slice outside the String** —
every out-of-range row raised `NilAssertionError` where CRuby prints nil
(probed; latent only because no corpus program had ever missed). Dropping the
assertion exposed the nil-flow rule underneath, where the shipped "assert a
maybe-nil call at a definite parameter" rule is the WRONG answer —
`show("4, 0", r, s)` must print nil. `cr_scan_nil_default_params`' split decides
it: **a body that only renders the parameter widens to `T?`; a body that uses it
as a real receiver keeps the definite type and the assertion at the call** — so
`cr_scan_nilable_params` now reads a `slice!`-shaped argument (the call, or a
local EVERY write of which is one, via the new `cr_slice_nil_arg` — NOT
`cr_local_single_write_value`, which answers -1 for the multiply-written local a
row-per-shape test program is) and `cr_arg_needs_nn` asserts only for the
receiver-using body. Closing the ring: with the receivers lifted, one leftover
shape (`b.slice!((3..))` on an analyzer-POLY receiver whose emitted value is a
String copied out of an array literal) fell to the generic path and emitted
`b.slice!(…)` — Crystal defines no `slice!` on String **or** Array, so REFUSED
turned into BUILDFAIL; every `slice!` shape no arm translates is now named at its
Ruby line, which also made the parked `test_float_range_index_boxed` an honest
REFUSED. Measured: manifest delta EXACTLY **4** programs of 9,159 (totals
unchanged, 2,128 emitted / 7,031 refused — one gained emission, one lost it to
the named refusal), all four re-run: `test_string_slice_bang_value_rooted`
REFUSED→**PASS** byte-identically, `test_issue_3084` and
`test_string_slice_bang_value` hold PASS, `test_float_range_index_boxed`
BUILDFAIL→REFUSED; the Array users `test_array_slice_bang` and
`test_yield_receiver_builtin_star_plusat_prepend_slice_bang` are untouched in the
manifest and re-ran PASS. 0 regressions, 0 new DIFF, inventory untouched. Gate
green: refusal gate, manifest 2,128 emitted / 9,159, inventory 33 classified
rows, ledger agree=115 refuse=17 diverge=2 with the two advisory NOTEs. Counts at
HEAD: **PASS 1,986 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 108 / REFUSED 7,031**; the
driver's next full run confirms, and the next adoption should read exactly that.

Earlier — last updated: 2026-11-15 (iteration 16 of the resumed loop, the driver's seventh:
**Ruby's zero-argument bang mutators on a user-method PARAMETER the emitter
spells `String | SpStr`** — the frontier's `strip!`/`upcase!`/`sub!` sizing
disaggregated into FIVE different shapes (seven are the block parameter over
`split`/`lines`, one a nilable global slot, one a name `SpStr` does not carry,
two a call receiver with arguments, three a marked parameter —
`experiments/2026-11-15-string-bang-mutators-on-spstr-params.md`). The three
parameters were already marked by `cr_scan_spstr_params`; only the arm was
missing, because `cr_read_is_spstr`/`spstr_maybe` cover locals and ivars and a
parameter has no write node — the new `cr_read_is_spstr_param_slot` adds the
`lv->owner` walk so a read inside the method's block counts. **The discriminating
probe decided the emission**: rewriting the target's `s.downcase!` to
`s = s.downcase` emits, builds and prints byte-identical to CRuby; hand-patching
it to the shipped dispatch shape (`x.is_a?(SpStr) ? x.downcase! : nil`) DIVERGED
(`[false, 0]` for `[true, 0]`) because a plain `String` is a VALUE here, so the
change is only visible through the slot the call ran on. So the arm emits
`(begin __spbN = sp_rb_downcase_bang(s); s = __spbN if __spbN; __spbN ? s : nil)`
— the helper answers Ruby's answer (mutated value, or nil when nothing changed)
so the write-back never invents a change and stays a no-op for the shared handle.
Gated on `!g->has_freeze_call` (iterations 916/918 model the frozen bit only
where `SpFrz.check` runs) and behind its own `uses_rb_bang_mut` flag, so the
unconditional prelude is untouched. Measured: manifest delta EXACTLY **3**
programs (emitted 2,125 -> 2,128), all three `-` -> hash i.e. `REFUSED` ->
emitted, and all three **PASS** through `scripts/crystal_corpus.sh` byte-
identically to live CRuby 4.0.9: `test_each_elem_into_mutated_param`,
`test_scan_param_subject_helper_in_block`,
`test_scan_param_subject_same_length_change`. The other 9,156 programs emit
byte-identically: 0 regressions, 0 new DIFF, inventory untouched. Gate green:
refusal gate, manifest 2,128 emitted / 9,159, inventory 33 classified rows,
ledger agree=115 refuse=17 diverge=2 with the two advisory NOTEs. Counts at HEAD:
**PASS 1,985 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED 7,031**; the
driver's next full run confirms, and the next adoption should read exactly that.

Earlier — last updated: 2026-11-15 (iteration 15 of the resumed loop, the driver's sixth:
**`String#each_byte` on a definite String / mutable-handle receiver** — Ruby
yields each byte as an Integer and ANSWERS the receiver, Crystal defines no such
method on `String`, and both helpers were already in the prelude (iteration 13's
`bytes`-with-a-block arm and the poly dispatch): `sp_each_byte` answers Ruby's
`Array(Int64)` — iteration 12's lesson is that the element must NOT be Crystal's
`UInt8`, because `Array(UInt8)#sum` accumulates in the element type where CRuby
answers an Integer — and `sp_each_byte_iter` yields `to_i64` and answers `x`,
which is exactly Ruby's `each_byte` value, so no `tap` wrap is needed in value
position and a `break` in the block still answers its value (Crystal's `break`
is the value of the yielding call, as Ruby's is). **The whole rung is the emitter
arm**, placed beside the `codepoints`/`each_codepoint` one and gated like it: a
`TY_STRING` receiver or one answering the mutable handle, no program-defined
`each_byte`, and `block >= 0 || cr_cp_chain_value` — a BARE blockless `each_byte`
keeps its refusal (Ruby's `Enumerator` value is the parked model) and a receiver
that is not provably a String stays with the poly-dispatch arm. Measured: the
manifest delta is EXACTLY **3** programs (emitted 2,122 -> 2,125), all three a
`-` line turning into a hash i.e. newly emitted from a `REFUSED` baseline row,
and all three **PASS** through `scripts/crystal_corpus.sh` byte-identically to
live CRuby 4.0.9: `test_int_to_enum_times`, `test_string_iter_yield_inlined` and
`test_container_loop_root`. The third was NOT in the sizing: rebuilding the
pre-change binary shows its why-set is also exactly `unsupported=1` with this one
line, so "exactly two programs" was a survey undercount, not a shallow reading
(`experiments/2026-11-14-each-byte-string-receiver.md`). The other 9,156 programs
emit byte-identically, so nothing else could move: 0 regressions, 0 new DIFF,
inventory untouched. Gate green twice (full, then `--fast` after a rebuild):
refusal gate, manifest 2,125 emitted / 9,159, inventory 33 classified rows,
ledger agree=115 refuse=17 diverge=2 with the two advisory NOTEs. Counts at HEAD:
**PASS 1,982 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED 7,034**; the
driver's next full run confirms, and the next adoption should read exactly that.
The same turn re-ran the refusal frontier at this HEAD
(`crystal_obstacle_survey.sh` plus a stricter per-program why-line tally over all
9,159): the numbers are in the live NEXT block at the end of this file, because
`/tmp` is not durable.

Earlier — last updated: 2026-11-14 (iteration 14 of the resumed loop, the driver's fifth:
**`String#each_line` with a separator argument and its `chomp:` keyword** — the
rung iteration 13 landed for `lines`, applied to its block twin, because
`each_line(sep, chomp:)` yields exactly the pieces `lines(sep, chomp:)` answers
and answers the RECEIVER. One new fact decided the `nil` shape: a CRuby probe
that printed each yielded piece **and whether it is the receiver**
(`piece.equal?(receiver)`) shows the nil separator is the ONLY shape whose piece
is the receiver itself — `test/route_line_nil`'
`u = +"whole"; u.each_line(nil) { |line| line << "+" }` prints `"whole+"`, where
yielding the splitter's `[s]` copy would print `"whole"`. So the nil separator
gets a gated `sp_rb_lines_each_nil(x, &)` that yields the receiver and answers
the receiver; it deliberately is NOT a `sep.nil?` arm inside
`sp_rb_lines_each`, which would force every block reaching that helper to type
its parameter as the union `SpStr | String` (the receiver is an SpStr for the
mutable representation, so a String-only block body would stop compiling). The
String-separator shapes reuse `sp_rb_lines_each` / `sp_rb_lines_each_mut` with
the `lines` arm's argument walk (single `KeywordHashNode` `chomp:` literal, the
nil-tolerant separator read, `cr_block_escapes_param` the mut gate, no tap for
the value position because the helper already answers the receiver) and
`sp_rb_lines` for a blockless call, whose Ruby answer is an Enumerator the
Array spelling already agrees with on `to_a`. The arm keeps the named refusal —
and now also stands down when the program defines `each_line` on `Object` — for
a splat, a second positional argument, a non-String separator (a `String | Nil`
union, a boxed value, or a mutable String, which would reach Crystal's `String?`
parameter), and a non-literal `chomp:` (a computed one needs Ruby's falsiness,
not Crystal's). Measured: the manifest delta is EXACTLY **4** programs (emitted
2,118 -> 2,122), all four newly emitted from a `REFUSED` baseline row; three are
**PASS** through `scripts/crystal_corpus.sh` with each built `.cr` separately
diffed byte-for-byte against live CRuby 4.0.9, and `test_string_enum_arg_forms`
is a recorded **REFUSED→BUILDFAIL** exposure whose real next seam is the
blockless `"aaa".gsub(/a/)` (Ruby's Enumerator over the matches; Crystal's
`String#gsub(Regex)` demands a block or a Hash) — a refusal never reaches the
build stage, so a "sole obstacle" why-set cannot see a build error behind it.
The other 9,156 programs emit byte-identically, so nothing else could move. No
new DIFF, so nothing is owed. Gate green (manifest 2,122 emitted / 9,159,
inventory clean at 33 rows, ledger agree=115/refuse=17/diverge=2). Counts at
HEAD: **PASS 1,979 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED 7,037**; the
driver's next full run confirms, and the next adoption should read exactly that.

Earlier — last updated: 2026-11-14 (iteration 13 of the resumed loop, the driver's third:
**`String#lines` with a separator, the `chomp:` keyword, and a block** — plus the
`chars`/`bytes` block forms the same rung owns. Ruby's `lines` is not Crystal's:
Crystal knows only `lines(chomp:)`, has no separator argument, no paragraph mode
and no block form, so the surface went into a gated `sp_rb_lines` /
`sp_rb_lines_each` / `sp_rb_lines_each_mut` trio whose split model was MEASURED
by a 1,012-row CRuby matrix probe compared against a Crystal port of the emitted
algorithm (`mismatches=0`,
`experiments/2026-11-14-string-lines-separator-block.md`): split AFTER each
non-overlapping separator occurrence and keep it on the piece, a nil separator
that never splits (`"".lines(nil) == [""]`), `[]` for an empty subject under any
other separator, paragraph mode for `sep == ""` (a chunk accumulates lines until
it has content, then swallows the blank line; blanks between chunks are dropped),
and `chomp: true` dropping the plain separator — or `\r\n` as a UNIT when the
separator is `"\n"`, or in paragraph mode the blank line plus the content line's
own terminator. `chars` with a block on a definite String now shares `each_char`'s arms through
one new `cr_emit_str_char_block` (choosing `sp_each_char_iter` or
the shared-handle `sp_each_char_mut`, with `cr_read_is_escaping_str_iter_param`
taught both names so a callee's parameter and the yielded value agree), and a
`bytes` call with a block no longer emits the build error `'String#bytes' is not
expected to be invoked with a block`, going through `sp_each_byte_iter` instead.
A non-String separator, a non-literal `chomp:`, a splat, a second positional
argument and a `break` in a *used* `lines` all keep the named refusal, as does
the blockless `each_line(sep)` that is the next item. Measured: the manifest
delta is EXACTLY **3** programs (emitted 2,115 -> 2,118), all three `REFUSED` in
the committed baseline and all three **PASS** through `scripts/crystal_corpus.sh`
with each built `.cr` separately diffed byte-for-byte against live CRuby 4.0.9;
the other 9,156 programs emit byte-identically, so nothing else could move. No
new DIFF, so nothing is owed. Gate green (manifest 2,118 emitted / 9,159,
inventory clean at 33 rows, ledger agree=115/refuse=17/diverge=2). Counts at
HEAD: **PASS 1,976 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 108 / REFUSED 7,041**; the
driver's next full run confirms, and the next adoption should read exactly that.

Earlier — last updated: 2026-11-14 (iteration 12 of the resumed loop, the driver's second:
**`String#bytes` answers Ruby's Integers on every receiver** — the seam the
codepoints rung named and left open. The analyzer types `String#bytes` an
INTEGER array while the emitter spelled Crystal's `bytes`, whose element is
`UInt8`: emitter and analyzer disagreed about the SAME value. Both halves were
probed over HEAD's own emission (`experiments/2026-11-14-string-bytes-int64.md`).
The typed-slot half is `keep << "ab#{i}".bytes`, where the analyzer's own
`keep : Array(Array(Int64))` pin rejects the emission (`no overload matches
'sp_store_any' with types Array(Array(Int64)), Array(UInt8)`). The arithmetic
half is worse because it is not a build error: Crystal's `Array(UInt8)#sum`
accumulates IN THE ELEMENT TYPE, so `("x" * 3500).bytes.sum` dies with
`Arithmetic overflow (OverflowError)` where CRuby 4.0.9 answers `3500` — that is
`test/gc_str_arg_rooted`'s `total += b.sum` over a 3,500-byte row.
`sp_str_bytes` already existed for the mutable `SpStr` but answered
`Array(Int32)` (rejected by the same pin, and equally not Ruby's Integer); both
arms now answer `Array(Int64)` and the gate takes a definite String receiver
(`srt == TY_STRING`) beside the `cr_value_is_spstr` / `cr_read_is_spstr` pair —
the codepoints arm's shape — with `cr_user_method_ok` still standing. The two
shapes the `UInt8` spelling served were checked, not assumed: `sp_pack` replaces
the whole call with `a.map { |x| sp_box(x) }`, and `sp_box(Int64)` exists where
the byte element needed the dedicated `sp_concat_any(…, Array(UInt8))` overload
(`test_pack_utf8` holds); and iteration 715's `cr_fresh_call_push_lift` arm 2
detects the fresh `bytes` call by NAME and analyzer type, not by `UInt8`, so it
still fires and `to_i64` on an Int64 element is a no-op
(`test_push_onto_fresh_typed_array` holds). Measured: of the 155 corpus programs
mentioning `.bytes` the manifest delta is exactly **27** (emitted total
unchanged at 2,115 / 9,159) and all 27 went through `scripts/crystal_corpus.sh`:
**26 PASS / 1 BUILDFAIL**, the 20 baselined PASSes HELD. Attributed against
HEAD's own emission — the committed baseline lags HEAD — the gain is
`test_gc_str_arg_rooted` BUILDFAIL → **PASS** byte-identical to live CRuby
4.0.9; `test_bundle_file_a`, `test_scrub_bang_in_place`,
`test_straight_line_append_accumulator` and `test_string_concat_value_snapshot`
already passed at HEAD (the last three are iterations 917–918's uncounted
gains), and `test_embedded_nul_promoted_handle` stays a BUILDFAIL on its own
parked seam (`Error: Packed is not a class, it's a annotation`). Adding
`TY_STRBUF` to the gate was implemented, built and measured to change ZERO
programs beyond those 27 — every mutable-String receiver is already caught by
the `spstr` predicates — so it was reverted rather than shipping an unmeasured
arm with a new union-receiver risk. No new DIFF, so nothing is owed. Gate green
(manifest 2,115 emitted / 9,159, inventory clean at 33 rows, ledger
agree=115/refuse=17/diverge=2). Counts at HEAD: **PASS 1,973 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 108 / REFUSED 7,044**; the driver's next full run
confirms, and the next adoption should read exactly that.

Earlier — last updated: 2026-11-14 (iteration 11 of the resumed loop, the driver's tenth:
**`String#codepoints` / `#each_codepoint`**, the codepoint walk. Four programs'
whole `why` set was that name (the handoff named three; `test/each_codepoint_block`
with 7 sites was the fourth). Two probes changed the design before it was written
(`experiments/2026-11-14-codepoints-walk.md`): Crystal's `Array(Int32)` DOES
compare equal to an `Array(Int64)` (so the Int64 walk is needed for a shared slot
and for arithmetic, not for `==`), and Crystal's codepoint walk is NUL-safe on
both receivers (a NUL-then-`a` answers `[0, 97]`, and `SpStr#to_s` is an
`IO::Memory` read BY LENGTH, not a C string), so no manual byte walk is needed. A
`break` inside the block was probed through the helper's own inner block too: it
stops the walk and abandons the call exactly as Ruby's does. The arm claims the
DEFINITE String (`comp_ntype == TY_STRING`) and the mutable handle
(`cr_value_is_spstr` / `cr_read_is_spstr`) for both names, blockless and block,
and adds `codepoints` to the widened-receiver arm so a parameter that is a String
at one call site and a mixed-literal element at another keeps one spelling; the
gated `sp_codepoints` / `sp_codepoints_iter` pair answers `Array(Int64)` and
yields Int64, and the block form ANSWERS THE RECEIVER (Ruby never yields the
block's value). A blockless `each_codepoint` is Ruby's Enumerator, which is not
modelled, so it is claimed only in CHAIN position (`cr_cp_chain_value`) -- and
that gate needs the REAL parent map (`g->parent`, else `an_parent_map`): the
node-table `"parent"` REF is not a general AST back-link, it reads -1 for the
`to_a` hop (measured). Manifest delta exactly 4 programs (2,115 emitted / 9,159),
all four re-run: 2 REFUSED->PASS byte-identical to live CRuby 4.0.9
(`test_each_codepoint_block`, `test_each_codepoint_widened_receiver`),
`test_each_codepoint_with_index_boxed` re-emitted and HOLDS PASS, and
`test_gc_str_arg_rooted` REFUSED->BUILDFAIL at a seam that is NOT this rung's --
`keep << "ab".bytes` ALONE fails with `expected argument #1 to
'Array(Array(Int64))#<<' to be Array(Int64), not Array(UInt8)`, so the emitter's
Crystal `bytes` disagrees with the analyzer's INTEGER typing of the same value
(its own item, now first in `## NEXT`). `test/string_codepoints_block` keeps its
refusal, now on `b` -- the binary-string byte/char model, exactly as the handoff
predicted from a refusal that had been hiding the rest. Gate green (inventory
clean at 33 rows, ledger agree=115/refuse=17/diverge=2). Counts at HEAD: **PASS
1,972 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED 7,044**; the driver's next
full run confirms, and the next adoption should read exactly that.

Earlier — last updated: 2026-11-14 (iteration 10 of the resumed loop, the driver's ninth:
**`String#scrub!`, with Ruby's scan**. The survey's one bounded name in the
in-place String mutator bucket turned out to need MORE than a translation:
Crystal's `String#scrub` is not Ruby's — measured over every single byte, a
byte-class sample of every lead and continuation boundary pairwise and
triple-wise and random sequences (21,508 shapes x four replacements = 86,032
rows), Crystal emits one replacement per invalid BYTE where Ruby GROUPS a
truncated sequence into one (`[0xE2,0x99]` → one U+FFFD, Crystal two). Ruby's
rule is Onigmo's approximate mbclen — consume the LONGEST VALID PREFIX of a
sequence, one replacement when it does not complete the character — and the
gated `sp_utf8_scrub` implements it byte-identically over that whole matrix
(`experiments/2026-11-14-scrub-bang-utf8-scan.md`). Three receivers are claimed
and everything else keeps the named refusal: the DEFINITE mutable `SpStr`
(rewrite the buffer only when the text changed, answer the RECEIVER), a
mutable-String IVAR slot the program only ever fills with the handle
(`cr_ivar_slot_is_spstr_only`: every `@x = …` in the class's own chain is an
SpStr, no Struct/Data constructor, no `instance_variable_set` — that is what
makes the slot's declared `String | SpStr` String arm unreachable, which is the
difference between an exact in-place rewrite and the hidden divergence of a
copy), and a receiver `cr_recv_is_frozen_string` PROVES frozen (the receiver
back when the scrub changes nothing — Ruby does not raise then, frozen or not —
and Ruby's `FrozenError` text otherwise). Manifest delta exactly TWO programs
(both newly emitted), both PASS through the corpus harness and byte-identical to
live CRuby 4.0.9; `test_issue_3338_scrub_bang_frozen_clean` keeps its refusal on
its plain literal local. Gate green (2,112 emitted / 9,159, inventory clean at 33
rows, ledger agree=115/refuse=17/diverge=2). Counts at HEAD: **PASS 1,970 / DIFF
32 / EXITDIFF 2 / BUILDFAIL 108 / REFUSED 7,047**; the driver's next full run
confirms, and the next adoption should read exactly that.
Earlier — last updated: 2026-11-14 (iteration 9 of the resumed loop: a RECONCILIATION
turn, no source change. The in-flight experiment note is committed:
`experiments/2026-11-14-string-scrub-bang-mutator.md` re-derives the
sole-obstacle NAME histogram at HEAD with the per-name recipe (383 programs whose
ENTIRE why set is one method name, headed by the parked models) and DISPROVES the
handoff's literal-receiver-gate hypothesis for four of the five in-place String
mutator names — `strip!` (the mutation must be visible THROUGH an Array element),
`upcase!` (a method parameter called with `+"abc"`, deliberately refused),
`slice!` (three are `Array#slice!`, another seam) and `setbyte` (a fresh String
from `pack` / `*`, the parked mutable-String VALUE model) — leaving `scrub!` as
the one bounded rung: its receivers are already definite `SpStr`s plus two
proven-frozen ones, and the Crystal spelling was probed byte-for-byte against
CRuby 4.0.9 over 48 shapes with every row agreeing. Counts unchanged at
**PASS 1,968 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 108 / REFUSED 7,049**, manifest
2,110 emitted / 9,159, inventory clean at 33 rows, ledger
agree=115/refuse=17/diverge=2; the full gate re-ran green on the clean tree.
`## NEXT` now names that rung and the two gated helpers it needs.
Earlier — last updated: 2026-11-13 (iteration 6 of the resumed loop: **`String#encoding`,
read off how the value is BUILT** — Spinel parses every source as UTF-8
(`src/spinel_parse.c`), so a literal's encoding never depends on its bytes and
the only tag this backend models is the ASCII-8BIT one a binary constructor
gives. `cr_str_enc_name` answers the NAME statically: a String literal / an
all-literal interpolation is UTF-8, a Symbol is US-ASCII while 7-bit and UTF-8
beyond, `b` and a `pack` whose directives are not `U`/`u` and the no-argument
`String.new`/`String.allocate` are ASCII-8BIT, and `dup`/`clone`/`freeze`/
`encode`/`String.new(str)` keep their source's, while a local with exactly one
write is followed as long as nothing mutates that name. The `encoding` arm emits
`SpEncoding.new("<name>")` and claims no further — the runtime carries no tag, so
a parameter or a method's answer keeps its named refusal (these programs PRINT
the value: a wrong encoding is worse than the refusal). Two traps: Prism spells
`t += "e"` as a call whose RECEIVER is the local read, so the walk saw "one
write" and answered the FIRST value (Ruby's `+` takes the non-ASCII-only
operand) — any `foo=`-shaped message on the name is now a rebind; and the answer
REPLACES the call, so the receiver subtree is dropped, which is sound only for
the pure shapes the rules allow (`pack` demands a literal array of literal
elements, `String.new` demands no program `String` class). The same prelude was
latent-wrong in four ways and is fixed: no `==` (so `Encoding::UTF_8 ==
Encoding::UTF_8` was false), ASCII-8BIT rendered as `US-ASCII` (Ruby prints
`#<Encoding:BINARY (ASCII-8BIT)>` for both names), no `ascii_compatible?`/
`dummy?`, and `.class` printed `SpEncoding` where Ruby prints `Encoding`.
Manifest delta exactly SEVEN programs (4 newly emitted, 3 prelude hashes); all
seven run **PASS**, so 4 REFUSED→**PASS**, 3 baselined PASSes held, 0 regressions,
no new DIFF. Gate green (2,110 emitted / 9,159, inventory clean at 33 rows,
ledger agree=115/refuse=17/diverge=2). Counts at HEAD: **PASS 1,968 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 108 / REFUSED 7,049** — the driver's next full run
confirms, and the next adoption should read exactly that. `String#b` is NOT
landed: a `b`→`dup` translation diverges (`test_binary_string_index_byte_offsets`
— Ruby counts BYTES in an ASCII-8BIT `index`, CHARACTERS in a UTF-8 one, Crystal
always bytes). Details in `experiments/2026-11-13-string-encoding-static-read.md`.
Earlier — last updated: 2026-11-13 (iteration 5 of the resumed loop: **a `Data.define`

member slot that holds a shared String** — `cr_ivar_is_spstr`'s
synthesized-constructor walk dropped its `is_data` exclusion, matches a member
by its literal Symbol KEYWORD as well as by positional index, and now also asks
the class's own `Data#with` sites (receiver statically this class, no block),
because Ruby's `with` stores what it is given into the new instance's member.
So `Section = Data.define(:name, :data)` built from `buf = +"abc"` declares
`@data : String | SpStr` and keeps the HANDLE: `buf << "!"` is visible through
`s.data`, `s.data.equal?(buf)` holds, and `with(data: other)` stores `other`'s
String itself, while a value that really is a plain String
(`[65, 66].pack("C*")`) stays a String. The trap that hid the shape: the value
must be asked with the ORDER-INDEPENDENT `cr_value_is_spstr_unordered`, NOT
`cr_value_is_spstr` — the latter answers a local read from `spstr_locals`,
which is filled in EMISSION order, and a class body is emitted BEFORE the
top-level `buf = +"abc"` that binds it (line 3444's comment records the same
ordering fact for the ivar-write scan). Measured through the corpus harness:
the emitted program is byte-identical to CRuby's nine lines,
`crystal_emission_manifest.sh check` names a delta of exactly ONE program (so
no other verdict can move), and a 6-program `data_with` subset reports 4 PASS /
2 REFUSED — `test_data_with_shared_string_member` BUILDFAIL→**PASS**,
iteration 4's three `with` PASSes held, 0 regressions, no new DIFF (no
inventory row owed). Gate green (manifest 2,106 emitted / 9,159, inventory
clean at 33 rows, ledger agree=115/refuse=17/diverge=2 unchanged). Counts at
HEAD: **PASS 1,964 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 108 / REFUSED 7,053**
(the driver's next full run confirms). The other two `with` programs stay
honest refusals at their real next seam, both measured this turn:
`test_data_with_nil_member` needs a member slot holding the UNION of every kind
its sites hand it (`Row.new(1)` gives Int64, `with(a: nil)` nil, `with(a: "s")`
a String — CRuby answers `#<data Row a="s">`), which is the parked
boxed-container / emitted-union-member model, and widening the nil arm alone
moves it REFUSED→BUILDFAIL, so it is not a step forward;
`test_data_with_poly_member_coerce` refuses on the poly/unknown ivar
declaration itself. See
`experiments/2026-11-13-data-member-shared-string-slot.md`.

Previous entry: 2026-11-13 (iteration 4 of the resumed loop: **Ruby's `Data#with`
— the receiver, a copy, or `ArgumentError`** — the `Data.define` class body
emitted a `def with(**changes)` body that assigned each member THROUGH the
receiver and answered a new instance (the receiver kept the new values, which
Ruby never does, and the empty list answered a copy where Ruby answers the
receiver) while the call site refused the name, so the method was both wrong
and unreachable and 7 programs named it as their only obstacle. Crystal 1.21
cannot forward a run-time Hash double-splat into a record's keywords (`no overload matches 'new' with named
tuple`) and no nil reaches a non-nilable member, so the decision is made from
the LITERAL keyword names. Two pieces: the class body emits
`def with : X; self; end` plus `def with(*, name : T = @name, ...) : X`
building `X.new(@name, ...)` — each parameter DEFAULTS to the receiver's own
member, Crystal resolves the zero-argument call to the arity-0 overload, and
the slot spelling is already nilable exactly where the member may hold nil
(skipped when the class chain defines `with`); and the call-site arm
`cr_emit_data_with`, hooked BEFORE the "not in the Crystal subset" allowlist
gate, claims `with` on a `Data.define` class when every argument is a literal
keyword (or a literal-Hash double-splat with literal Symbol keys), answers the
receiver for the empty list, `recv.with(k: v, ...)` for a member list (a value
riding a poly member slot rides `sp_box`), raises Ruby's `ArgumentError` after
evaluating the receiver for a name that is not a member, and declines an
override, a `with(&block)`, a reserved member name and a may-be-nil value at a
slot that cannot hold one. Measured as a HEAD-vs-change PAIR over the change's
exact 27-program manifest delta (21 re-emitted, 6 newly emitted), both through
the corpus harness: **5 REFUSED→PASS** (`test_data_with`,
`test_data_with_no_overrides_is_self`, `test_data_with_unknown_kw`,
`test_data_reopen_reader`, `test_class_maker_through_send`), one
**REFUSED→BUILDFAIL** exposure (`test_data_with_shared_string_member`: its real
next obstacle is a `+"abc"` SpStr stored in a `String` member — the parked
mutable-String VALUE model; naming THAT refusal is the next item), the other 21
unchanged, **0 PASS regressions**. Gate green (manifest 2,106 emitted / 9,159,
inventory clean at 33 rows, ledger agree=115/refuse=17/diverge=2 unchanged).
Counts at HEAD: **PASS 1,963 / DIFF 32 / BUILDFAIL 109 / REFUSED 7,053** (the
driver's next full run confirms; no inventory row is owed — no new DIFF). See
`experiments/2026-11-13-data-with-and-rescue-ceiling.md`.

Previous entry: 2026-11-13 (iteration 3 of the resumed loop: **Ruby's DEFAULT
`<=>` for a program class** — the assigned item,
`test/boxed_comparable_builtin_default`, DIFF->**PASS** byte-identical over all
24 lines. `sp_rel_any` (922) had an arm per class that defines an ordered
operator itself and one per class that `include Comparable` WITH its own `<=>`;
a class that gets Comparable and defines NEITHER hit the `else` (NoMethodError)
where CRuby raises ArgumentError. Ruby's rule, probed: the four ordered
operators come from Comparable whenever it is REACHABLE — own include, a program
ancestor, or the builtin superclass (`Numeric` includes it) — and run the
class's `<=>`, a nil answer being `comparison of X with Y failed`; that `<=>`,
when the program never writes one, is `self == obj ? 0 : nil` when the class
defines its OWN `==` (Kernel#<=> asks it) and nil otherwise — an inherited `==`
is shadowed by Comparable's own, which re-enters to nil, and a builtin
superclass that defines `<=>` shadows Kernel's, which is why `NumericDefault`
answers nil. Three pieces: the `sp_rel_any` arm (`if x == y` decides the
operator, else `sp_rel_fail`; an `==` with a CONCRETE parameter is not claimed —
the arm hands it the union); the `sp_cmp_any` per-class `if x.is_a?(C) … return
0 if x == y` before the `sp_cmp_user` raise — NOT an overload, since the union
site resolves overloads statically and `xs[i] <=> xs[j]` is where the expected 0
lives; and two facts read for the first time — the builtin's
Comparable/`<=>` status from the class's own NAME as well as its written parent
(`class Numeric; def default_marker` makes Numeric an INDEXED class, so the
ancestor walk lands on it and `ClassInfo.parent` never shows a builtin; gated by
`is_builtin_reopen`), and the class's own `include Comparable` read DOWN the
class-node subtree (inside `Struct.new(:a) do … end` the include never completes
a parent chain to the ClassNode the analyzer synthesizes, so
`cr_class_includes_comparable` saw only the plain-class form). Manifest delta
exactly TWO programs (the target and `test_call_plan_poly_operator_override`);
those plus iteration 922's two canaries run PASS through the corpus harness, 0
regressions. Gate green (manifest 2,100 emitted / 9,159, inventory 33 rows
clean, ledger agree=115/refuse=17/diverge=2 unchanged). Counts at HEAD: **PASS
1,958 / DIFF 32 / BUILDFAIL 108 / REFUSED 7,059** (the driver's next full run
confirms; no inventory row is owed — the target PASSes). Residual, recorded not
shipped: `a <= a` for a declining class (Ruby's `rb_equal` identity fast path
answers 0), a concrete-parameter `==`, and the synthesized Comparable `<=>` that
still raises NoMethodError (nil would build Crystal's Comparable, which answers
false instead of raising). See
`experiments/2026-11-13-comparable-default-cmp.md`.

Previous entry: 2026-11-13 (iteration 35 of the resumed loop:
 **a maybe-nil
USER-method answer at a `def self.` parameter asserts** — the assigned item,
`test/issue_3212`. The handoff's premise was WRONG and the four-callee probe
disproved it: `cr_call_may_nil` DOES read a ternary tail (a top-level
`def crash` over the same `flag ? " " : nil` body already emits
`crash((maybe_string(true)).not_nil!)`, because `an_tail_answers_nil` counts the
`IfNode`'s nil arm), so the blocker was the CALLEE. `cr_arg_needs_nn` is reached
only through `cr_emit_arg1`'s `callee`, which the call emitter sets behind
`user_meth = cr_user_method_ok` whose qualified-call arm needs `ty_is_object(rt)`
— a class/module VALUE receiver is not an object, so `callee` was NULL for
`Crash.call(...)` / `Box.call(...)` and the rule never ran.
`cr_callee_scope_of_node` already resolves that shape (a `NK_ConstantReadNode`
receiver naming a program class, its `is_cmethod` scope) and the emitter already
trusts it for the wrong-number-of-arguments raise, so a narrower
`cr_callee_class_scope` (the class walk ONLY, so no builtin receiver can resolve
a same-leaf user method) supplies it when `callee` is NULL; `cr_arg_needs_nn` and
`cr_emit_arg1` gained the call node and every other guard — `cr_param_is_nilable`,
`pl->nullable_int`, the POLY/UNKNOWN parameter, the definite-type test,
`cr_body_tests_local` — is untouched, so iteration 885's other half (a callee that
NIL-TESTS its parameter is widened to `T?`, never asserted) still decides.
Manifest delta exactly ONE program — `test_issue_3212`, BUILDFAIL→**PASS**,
byte-identical to CRuby — and a 48-program subset (the target, iteration 885's
two canaries, and every corpus program defining `def self.m(...)`) reports that
single move against the committed baseline: 7 PASS / 41 REFUSED, 0 regressions.
No new DIFF; ledger unchanged (agree=115, refuse=17, diverge=2). Gate green
(build, refusal, manifest 2,100 emitted / 9,159, inventory 33 rows clean, ledger).
Counts at HEAD: **PASS 1,957 / DIFF 33 / BUILDFAIL 108 / REFUSED 7,059**
(iteration 34's 1,956/33/109/7,059 plus this rung; the driver's next full run
must confirm). Recorded in
`experiments/2026-11-13-maybe-nil-arg-at-class-method-param.md` and
`docs/internals/crystal-backend.md`. The four OpenStruct programs remain.

Previous entry: 2026-11-13 (iteration 34 of the resumed loop: **`raise <computed
String value>` answers Ruby's `RuntimeError`** — the assigned rung, iteration 33's
`raise <mutable String>` exposure). The `raise` arms wrapped only a String
LITERAL in `RuntimeError.new(...)`, so a computed message reached Crystal's
`raise(value)`: for the mutable `SpStr` it does not even compile ("expected
argument #1 to 'raise' to be Exception or String, not SpStr") and for a plain
Crystal String it raises the bare `Exception` where Ruby raises `RuntimeError`
(`rescue RuntimeError` misses it; `$!.class` renders `Exception`). The
two-argument `raise Cls, msg` had the same gap for a class whose Crystal spelling
is its own (`ArgumentError.new(SpStr)` does not typecheck). Ruby's rule is the
literal arm's, and `Exception` renders its message through `to_s` — the identity
on a Crystal String, the buffer's content for the `SpStr`. **A nil argument is
NOT a RuntimeError**: CRuby raises `TypeError: exception class/object expected`,
which is what the first version got wrong — it guarded the arm on
`cr_recv_is_nilable` + `cr_value_may_nil_static` and emitted the short form, but
`x = ENV["K"] ? "a" : nil` is typed TY_STRING by the analyzer and neither
predicate sees the ternary in its write, so `raise x` answered
`["RuntimeError", ""]` against CRuby's `["TypeError", "…"]`. Proving non-nil
means classifying every producer (a call tail, an ivar, a hash read), so the arm
now TESTS nil at run time, the shape `cr_emit_raise_class_value` uses: bind the
message once (Ruby evaluates it once), `raise(TypeError.new("exception class/object
expected"))` for nil, else `raise(RuntimeError.new(<temp>.to_s))` (plus the
top-level backtrace frame). `Object#nil?` keeps the dead branch compiling for a
definitely-String value and `to_s` resolves on every member of a `String | SpStr`
union, so ONE spelling covers definite/mutable/union with no classification; the
TypeError class rides the existing `uses_class_render_type_error` gate. The
two-argument arm converts only a message that may be a mutable String, so
`raise ArgumentError, "literal"` keeps its text. Manifest delta is exactly ONE
program — `test_ensure_keeps_string_raise_message`, BUILDFAIL→**PASS**,
byte-identical to CRuby — so no other program's verdict can move; the
335-program subset of every corpus program naming
`raise`/`error`/`exception`/`rescue`/`ensure` re-ran with that one move and 0
regressions (the 7 other gains in that subset belong to iterations 29–33 against
the 917-era baseline). Two probes are byte-identical: the six raise spellings
(String local, `String.new`, `s + "!"`, a `String | SpStr` method tail, the
two-argument mutable message) and `nilprobe` in BOTH states (nil → Ruby's
TypeError, `"a"` → RuntimeError). No new DIFF; the ledger gained
`raise_computed_string_is_runtime_error` (agree=115, refuse=17, diverge=2);
inventory clean at 33 rows (26 structural, 7 environmental, 0 owed). Gate green
(build, refusal, manifest 2,100 emitted / 9,159, inventory, ledger). Counts at
HEAD: **PASS 1,956 / DIFF 33 / BUILDFAIL 109 / REFUSED 7,059** (iteration 33's
1,955/33/110/7,059 plus this rung; the driver's next full run must confirm).
Recorded in `experiments/2026-11-13-raise-computed-string-message.md` and
`docs/internals/crystal-backend.md`. A literal `raise nil` still takes its own
path; iteration 33's OpenStruct exposure and `test_issue_3212` remain.

Previous entry: 2026-11-13 (iteration 33 of the resumed loop: **a bare `raise`
outside a rescue clause** — the assigned rung). Ruby's bare `raise` with no
`$!` raises `RuntimeError` with the EMPTY message (`["RuntimeError", ""]`;
"unhandled exception" is only the default handler's stderr text, and
`RuntimeError.new` alone answers "RuntimeError"), so the new arm emits
`RuntimeError.new("")` (through `sp_raise` when the cause chain is modelled, plus
the top-level backtrace frame when the program reads one). `$!` is DYNAMIC, so
`cr_bare_raise_static()` admits only a top-level statement (no `def_node`, no
scope name) that is not lexically inside a rescue clause (`g->rescue_var`) and
has no `DefNode`/`BlockNode`/`LambdaNode`/`EnsureNode` ancestor in `g->parent` —
probed: a proc defined at top level and called from a rescue sees `$!` = that
exception, and an `ensure` body runs with `$!` set to the exception in flight (or
nil, a dynamic fact). Measured over the nine corpus programs that mention the
reason in run `20261113-134701`: `test_exception_empty_message` (the only
sole-obstacle one; iteration 32's "7" came from the run's FIRST-obstacle
histogram) is REFUSED→**PASS**, byte-identical to CRuby, and the other six are
REFUSED→BUILDFAIL exposures at their real next seam (OpenStruct ×4, `raise
<mutable String>`, a maybe-nil String argument). `test_bare_raise_in_ensure`
(raise in an ensure) and `test_issue_3155` (raise inside a def) stay REFUSED —
the gate working. Manifest delta is exactly those seven programs (2,093 → 2,100
emitted); no new DIFF; the ledger gained `bare_raise_runtime_error` (agree=114).
Gate green (manifest PASS, inventory PASS at 33 rows, no row owed). Counts at
HEAD: **PASS 1,955 / DIFF 33 / BUILDFAIL 110 / REFUSED 7,059** (run
`20261113-134701`'s 1,952/105/7,067 plus iterations 31–33; the driver's next
full run must confirm). Recorded in
`experiments/2026-11-13-bare-raise-runtime-error.md` and
`docs/internals/crystal-backend.md`.

Previous entry: 2026-11-13 (iteration 32 of the resumed loop: **the Struct ivar
surface for an `instance_variable_set`-created ivar** — the assigned rung) — a
Struct's Ruby-member surface counted IVARS, not members: `S = Struct.new(:a)`
plus an `instance_variable_set(:@z, 1)` anywhere in the program registers `@z`
as a second ivar, so `nivars` was 2 while Ruby's member list stays `[:a]`, and
`S.new(1)` stopped on "a Struct constructor that does not pass every member"
while `to_a`/`self.members`/`to_h`/`==`/`[]`/`inspect` would have listed the
extra ivar (Ruby does none of that). The ctor arity gate (positional and
`keyword_init`) and every member surface inside the struct block now count
`ci->nmembers`, and a Struct ivar that is not a member is declared nilable
(`struct_extra`, since the constructor never assigns it and Crystal rejects the
class otherwise). The extra ivars stay reachable through reflection: the
per-class `sp_ivar_get`/`sp_ivar_set` helpers are now emitted for a Struct too,
restricted by `cr_ivar_surface_ok` to the EXTRA ivars whose names an
`instance_variable_set` spells, with the free `sp_ivar_{get,set}(v : S, ...)`
overloads so a union receiver dispatches per member (Crystal expands a union
argument over the overloads) and the FrozenError check stays at the top of the
writer. Emission for a non-Struct class is byte-identical. The lift exposed a
PRE-EXISTING divergence that is now a NAMED REFUSAL instead of a wrong answer:
`defined?(@ivar)` is a runtime check in CRuby while the emitter folds it
statically (12 of 18 lines wrong), so `cr_struct_extra_ok` refuses a Struct
carrying an extra ivar no `instance_variable_set` names —
`test_defined_ivar_attr_writer` stays REFUSED. Manifest delta is exactly ONE
program, `test_poly_ivar_set_frozen` REFUSED→**PASS** byte-identical to CRuby;
all 513 corpus programs spelling `Struct.new` or `instance_variable_set` re-ran
against run `20261113-134701` with no other status change, and the ledger gained
one `expect_agree` case (`struct_extra_ivar_surface`, agree=113). Gate green
(manifest PASS at 2,093 emitted, inventory PASS at 33 rows, no row owed). Counts
at HEAD: **PASS 1,954 / DIFF 33 / BUILDFAIL 104 / REFUSED 7,066** (run
`20261113-134701`'s 1,952/105/7,067 plus iteration 31's BUILDFAIL→PASS and this
REFUSED→PASS; the driver's next full run must confirm). Recorded in
`experiments/2026-11-13-struct-ivar-surface.md` and
`docs/internals/crystal-backend.md`.

Previous entry: 2026-11-13 (iteration 31 of the resumed loop: **the class value of
a `keyword_init: true` Struct** — the exposure iteration 30 created, and the
measured one-program gain). Ruby asks the Struct metaclass whether it takes
keywords (`true` for a keyword class, `nil` for a plain one; a Data class has no
such method and raises NoMethodError) and puts the same fact in the class
value's INSPECT only: `p K`, `p K.inspect` and `p k.class` render
`K(keyword_init: true)`, while `#name`, `#to_s` and `"#{K}"` stay the bare
`K` — the `.expected` file (CRuby) is the oracle, and the handoff's "to_s carries
the suffix" was wrong. Three pieces, all decided statically: the pre-pass
`cr_mentions_kw_init_pred` makes every emitted pure Struct class answer
`def self.keyword_init?` (`true`/`nil` from `cr_struct_kw_init`, inherited,
suppressed by a program-defined one, and NOT emitted for Data); the class-value
`name`/`to_s`/`inspect` fold appends `(keyword_init: true)` to `inspect` only;
and a suffix-rendering class value uses the gated `SpKwClassName` shim (inspect
suffixed, `to_s`/`name` bare) — for a bare `K` as a DIRECT `p`/`pp` argument
(`cr_const_kw_print_arg`; puts/print call `to_s` and keep the old path) and for
an instance's `.class` whose receiver traces to a `K.new(...)` site
(`cr_recv_new_ci`: a local with one write, or a direct constructor call).
`test/struct_keyword_init_inspect` BUILDFAIL→**PASS**, byte-identical to CRuby
on all 21 lines; the manifest delta is exactly that program (the singleton
method is gated on the program calling the predicate — the other five such
programs are REFUSED and emit nothing — and the shim on a suffix-rendering
site), and all 59 corpus programs spelling `keyword_init:` re-ran with no other
status change. The difference ledger gained one `expect_agree` case
(`struct_kw_class_value`, agree=112). Gate green (manifest PASS, inventory PASS
at 33 rows, no row owed). Counts at HEAD: **PASS 1,954 / DIFF 33 / BUILDFAIL
103 / REFUSED 7,067**, for the driver's next full run to confirm. Recorded in
`experiments/2026-11-13-kw-init-class-render.md` and
`docs/internals/crystal-backend.md`.

Previous entry: 2026-11-13 (iteration 30 of the resumed loop: **a `keyword_init:
true` Struct constructor** — the assigned rung, measured at **3 PASSes**. Ruby's
keyword Struct takes its members BY KEYWORD: a positional list raises
`wrong number of arguments`, every keyword the site omits is nil, and an
`unknown keywords` name raises; a plain Struct treats the same spelling as one
positional Hash. The emitter emitted only the positional ctor, so
`Session.new(pid: 1, name: "t", status: "s")` (ONE `KeywordHashNode` against
three members) stopped on "a Struct constructor that does not pass every
member". The class side now reads the analyzer's `kw_init` through
`cr_struct_kw_init`, which WALKS THE PARENT CHAIN — `keyword_init` is a property
of the class every subclass shares, while the analyzer records it only on the
class whose `Struct.new(...)` spelled it (a probe with `class K2 < K` proved it:
`K2.new(a: 1, b: 2)` still hit the positional refusal) — and emits
`def initialize(*, @a : T, ...)`, the bare `*` being the same keyword spelling
the Data ctor below it uses, plus iteration 29's `T? = nil` defaults when a site
omits a member (`cr_struct_short_ctor` gained the keyword arm; the first version
let the positional counter fire on a keyword list and made `test_struct_kw`'s
all-members site needlessly nilable). The call side emits one literal
symbol-keyed keyword list whose every key is a member as Crystal keywords (a poly
member's argument boxed as in the Data arm) and keeps a NAMED refusal for a `**h`
spread, a computed or non-member key and any positional list — Ruby raises
ArgumentError for each. A zero-argument call requires the defaults, else the
refusal stays (else Crystal would reject the emitted `K.new`). One exposure the
lift revealed is refused rather than shipped: a member argument Ruby answers nil
for but the emitter spells as a raising read (`Timing.new(clock_hz: [7, 8][5])`,
`Array#[]` past the end), through the new `cr_arg_static_index_miss` (every
element a side-effect-free literal) in both the Data and the Struct arm — the
nil-extension element model is the rung that would spell the nil and turn that
program into a PASS. Manifest delta is exactly 4 programs, all previously
REFUSED, and NO already-emitted hash changed: `test_struct_kw`,
`test_struct_inherit` and `test_reader_override_struct_member` REFUSED→**PASS**
(byte-identical to CRuby), `test_struct_keyword_init_inspect` REFUSED→BUILDFAIL
(its next seam is `K.keyword_init?`, and a hand-patch showed
`K.inspect`/`K.to_s` must also render `K(keyword_init: true)`, so the class-value
rendering rung owns it). The 492-program struct/Data family re-ran with no other
status change and no PASS regression, and the ledger is unchanged
(agree=111 refuse=17 diverge=2). Gate green (manifest PASS, inventory PASS at 33
rows; no row is owed — the exposed program is no longer a DIFF). Counts at HEAD:
**PASS 1,953 / DIFF 33 / BUILDFAIL 104 / REFUSED 7,067**, for the driver's next
full run to confirm. Recorded in
`experiments/2026-11-13-struct-keyword-init-ctor.md` and
`docs/internals/crystal-backend.md`.

Previous entry: 2026-11-13 (iteration 29 of the resumed loop: **a Struct
constructor that omits members** — the assigned rung. Ruby fills the omitted
members with nil (`Rec.new` on `Struct.new(:id, :name)` answers a Rec whose
members are nil, `S.new(1)` leaves `y=nil`) while the emitted class had only the
all-members constructor, so the call site stopped on the named refusal. The new
`cr_struct_short_ctor(g, ci)` decides, per class, that its every member holds
Ruby's nil: the synthesized constructor becomes
`def initialize(@id : Int64? = nil, @name : String? = nil)` (Crystal requires a
default on each parameter AFTER the first defaulted one, which is why the whole
class is nilable — the probe in the experiment note), and the refusal is lifted
for a plain short POSITIONAL list. The same predicate is the third arm of
`cr_member_arg_may_nil`, so the nilable slot, the Enumerable element union and
`deconstruct_keys`' value union follow without a second rule. Five measured
class-level gates: a site with fewer plain positional arguments than the class
has members (a zero-argument call has NO `ArgumentsNode`, so `call_args` returns
NULL — the first implementation skipped exactly `Rec.new`, which is what the
probe caught), no splat/keyword-hash/block argument, every member's read
nil-accepting (`cr_member_reads_accept_nil`), no `initialize` in the chain, and
`nmembers == nivars` (a Struct body's `attr_writer` or an
`instance_variable_set` ivar is NOT a Ruby member while the emitted ctor takes
every ivar). Data is excluded: Ruby answers `ArgumentError: missing keyword: :b`
for a short Data list. Measured over the **69** corpus programs that hit the
refusal: **1 REFUSED→PASS** (`test_struct_int_member_unboxed`, byte-identical to
CRuby), 0 other status changes, 0 new DIFF, manifest delta exactly that program
(2,088 emitted). The members-only-constructor variant was measured and REVERTED:
it moves `test_poly_ivar_set_frozen` (a Struct's `instance_variable_set` ivar has
no per-class `sp_ivar_get`/`sp_ivar_set`) and `test_defined_ivar_attr_writer` (a
PRE-EXISTING hidden divergence — `defined?(ivar)` is a RUNTIME check in CRuby and
the emitter answers it statically) into DIFF instead of PASS. Gate green
(manifest PASS, inventory PASS at 33 rows, ledger agree=111 refuse=17 diverge=2).
Counts at HEAD: **PASS 1,950 / DIFF 33 / BUILDFAIL 103 / REFUSED 7,071**, for the
driver's next full run to confirm. Recorded in
`experiments/2026-11-13-struct-short-ctor.md` and
`docs/internals/crystal-backend.md`.

Previous entry: 2026-11-13 (iteration 28 of the resumed loop: **a nil member
ARGUMENT to a `Data`/`Struct` constructor** — the assigned rung, measured at
**3 PASSes** (the two assigned plus one the widening freed). Ruby's members
hold whatever the constructor got, nil included, while the emitted class
declared the analyzer's CONCRETE member type and the synthesized constructor
took it, so `D.new(a: r(0), b: 1)` (`def r(x) = x.zero? ? nil : x`) and
`S.new(t(1), r(0))` were build errors, as was `Key.new(digest: nil)`. The
emitter now decides the fact ITSELF from every `S.new(...)`/`D.new(...)` site
(positional index or keyword name), the way `cr_ivar_is_spstr` decides the
mutable-String handle: `cr_member_arg_may_nil` asks `cr_value_may_nil_arg` of
the argument — a nil literal, a conditional with a nil branch, a nilable
local/ivar, a PARAMETER whose own call site hands nil (substituted per call
site, so `t(5)` and `t(r(0))` differ, as Crystal's monomorphization does), or a
user method whose tail may answer nil. Four spellings then read that one
predicate: the ivar declaration `T?` (hence the reader), the Struct and Data
constructor parameters, the Struct's `Enumerable(T)` element union, and
`deconstruct_keys`' value union (`with`'s `.not_nil!` is dropped too). A poly
member is already the boxed `SpValue` carrier and is left alone. The widening
is GATED on the member's program-wide reads (the rule
`cr_ivar_reads_accept_nil` applies to an ivar): a print argument, a
nil/equality test, a conditional predicate, a `return`, or a store into a slot
that already holds nil — a RECEIVER position is refused deliberately (the
emitted member read is a plain Crystal call, with no `.not_nil!`), so `d.a.size`
keeps the concrete slot as a missed gain rather than a build error, and the two
whole-table scans per member are memoized. **2 REFUSED→PASS**
(`data_ctor_nil_member_call_arg`, `puts_shared_member_reader` — both
byte-identical to CRuby on every line of their Data AND Struct shapes) and 1
**BUILDFAIL→PASS**: `if_ivar_generated_writer`, whose `Point = Struct.new(:x)`
is built `Point.new(nil)` and then written `pt.x = 3`. The manifest delta is
exactly those three programs (2,087 emitted; checked against HEAD's manifest
over the whole corpus, not just the struct subset), a 595-program subset of
every file mentioning `Struct.new`/`Data.define` re-ran with no other status
change, and the ledger gained one `expect_agree` case (agree=111 refuse=17
diverge=2). Gate green (manifest PASS, inventory PASS at 33 rows unchanged).
Counts at HEAD: **PASS 1,949 / DIFF 33 / BUILDFAIL 103 / REFUSED 7,072**, for
the driver's next full run to confirm. Recorded in
`experiments/2026-11-13-nil-member-argument.md` and
`docs/internals/crystal-backend.md`.

Previous entry: 2026-11-13 (iteration 27 of the resumed loop: **`Data.define`** is
emitted as an immutable value type — the assigned item, worth up to ten PASSes
and measured at thirteen). The analyzer already registered a Data class
(`register_struct_members` sets `is_struct` + `is_data`, adds readers and no
writer); the emitter only declined it (`cr_struct_def_ci` returned -1 for
`is_data`), so Pass 2 emitted the `Data.define(...)` write verbatim and the
`Data` constant read was refused. `cr_struct_def_ci` now returns the class for
`is_struct` (Data included) and `cr_emit_class` carries a Data-specific surface:
a POSITIONAL and a KEYWORD constructor (both taking their slot type from
`cr_ivar_slot_type`), `members` (instance and class), `to_h`, `deconstruct`,
`deconstruct_keys` (the Struct emitter, extracted to
`cr_emit_struct_deconstruct_keys`), `with(**changes)`, member-wise
`==`/`eql?`/`hash(hasher)` (so a Data is a real Hash key), `#<data P x=1, y=2>`
inspect/to_s, and NO writer/`[]`/`[]=`. A member the inference left poly is the
boxed `SpValue` carrier and its call-site argument is boxed through `sp_box`
(idempotent for an SpValue). `frozen?` is answered STATICALLY `true` for a Data
receiver (frozen by construction, through `dup`/`clone`/`with`), like the
existing immediate and static-`false` arms: the answer is a literal, so the
receiver expression is not evaluated — which is why
`a.clone(freeze: false).frozen?` needs no Crystal spelling of `clone(freeze:)`
(the allowlist refuses a bare `clone`). The `dig` half is where the two answers differ: a DIRECT
`D#dig` call is NoMethodError while a container's dig into a Data is TypeError
(`Array#dig` tests `respond_to?(:dig)`), so the Data class deliberately emits NO
`dig` method — the direct call joins the generic `sp_dig` arm and
`sp_dig_step`'s else arm raises the TypeError. A Struct DOES answer `#dig`, so it
now emits `dig(k)` (member name/string/position, nil for a miss) and
`dig(k, *rest)`, gated on a program-wide `dig` scan (`has_dig_site`) plus the
same scan's new `uses_struct_deconstruct_vals` for `deconstruct`, with
`sp_dig`/`sp_dig_step`/`sp_dig_keys` reaching them through `responds_to?(:dig)`.
Two shapes are refused by name rather than answered wrongly: a Data member named
after a surface method (`Data.define(:to_s)` — Ruby answers the member) and a
Data.define BLOCK's body is now read (the block-form ConstantWriteNode branch
drops its `!is_data` gate), so a class-level `def self.of` inside a Data block is
emitted. **13 REFUSED→PASS** (`data_define`, `data_dup_clone_frozen`,
`data_hash_key`, `data_inspect_in_container`, `data_instance_frozen`,
`data_not_diggable`, `data_respond_to`, `data_value_eq_container`,
`issue_2940`, `issue_2973`, `issue_3239`, `struct_data_inspect`,
`const_reopened_class_value`), 5 REFUSED→BUILDFAIL exposures at each program's
next seam (`data_ctor_nil_member_call_arg`, `data_ivar_set_value_gc`,
`puts_shared_member_reader`, `string_ivar_sequence_value`,
`struct_member_arg_rooted`) and 1 REFUSED→DIFF (`boxed_comparable_builtin_default`:
the poly relop dispatch has no arm for a class that includes Comparable and
inherits a builtin `<=>`), whose inventory row is OWED at the next adoption; the
ledger's `Data` refusal was promoted to `expect_agree`. The manifest delta is 38
programs (every `dig`/`deconstruct` helper user plus the newly emitted Data
classes; 2,087 emitted), and 769 targeted programs (every file mentioning
`Struct.new`/`deconstruct`/`.dig(`/`Data.define`/`frozen?`) re-ran with 0 PASS
regressions. Gate green (manifest PASS, inventory PASS at 33 rows, ledger
agree=110 refuse=17 diverge=2). Counts at HEAD: **PASS 1,946 / DIFF 33 /
BUILDFAIL 106 / REFUSED 7,072**, for the driver's next full run to confirm.
Recorded in `experiments/2026-11-13-data-define.md` and
`docs/internals/crystal-backend.md`.

Previous entry: 2026-11-13 (iteration 26 of the resumed loop: a maybe-nil ivar
write in ANY method, plus the conditional-branch store chain.
`test/ivar_write_tail_nullable_number` needed both pieces, hand-patched
byte-identical to CRuby first. (1) `Bus#peek`'s tail is `@data = if addr < 0x0800
then @ram.peek(addr) elsif addr < 0x1800 then @data end` — an `if` with no
`else` is `Int64 | Nil` while the class declared `@data : Int64`, and
`Bus#level`'s `on ? 1.5 : nil` is the same shape — because the nilable-ivar rule
at the class DECLARATION site only read `initialize`. A new pre-scan
(`cr_scan_nilable_ivar_writes`, run beside `cr_scan_nilable_params`) runs
`cr_ivar_nilable_write` over every OTHER def body of the class and registers the
ivar in `nilable_ivars`, which is one place the declaration
(`if (nameset_has(&g->nilable_ivars, nk)) nilable = 1;`) and
`cr_store_target_nilable` already agree on. It is GATED on the new
`cr_ivar_reads_accept_nil` (no read at all, a read stored back into a nilable
slot, a nil/equality test, a print argument, or a receiver read the emitter
asserts): ungated, `test/poly_string_at_path_slot` — a baselined PASS whose
`@path` nil write lives in the never-called `forget` — went PASS→BUILDFAIL
because its called `File.open(@path, …)` sites reject `String | Nil`. (2)
`cr_scope_tail_read_nil_ok` (iteration 891) already claimed a method-tail array
read whose every call site stores it nilably, but the read `@ram.peek(addr)` is
a conditional BRANCH, so its parent is a `StatementsNode`: the new
`cr_store_chain_nilable` walks
`StatementsNode`/`IfNode`/`UnlessNode`/`ElseNode`/`ParenthesesNode` up to the
write. The same function now also discards a receiverless call site outside the
tail scope's own class chain — the same-leaf resolver had handed `Bus#describe`'s
bare `peek(addr)` back as `Memory#peek`.
`test/ivar_write_tail_nullable_number` BUILDFAIL→**PASS**, byte-identical to
CRuby's eight lines. The manifest delta is exactly two programs (the target and
its already-DIFF sibling `test/tail_ivar_write_nullable_number`, both ivar
declarations widened; it keeps its pre-existing `[1, 2][5]` nil-extension
crash), and 38 of the 41 baselined PASS programs whose names mention
nilable/nil_flow/ivar re-ran PASS. No new DIFF, inventory untouched (33 rows, 0
fixable). Gate green (manifest PASS at 9,159 programs / 2,068 emitted, inventory
PASS, ledger agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,933 /
DIFF 32 / BUILDFAIL 101 / REFUSED 7,091**.

Previous entry: 2026-11-13 (iteration 25 of the resumed loop: `IO#readbyte` on a
poly/IO receiver, plus the `Bytes` stdlib collision. The program class `class
Bytes` collided with Crystal's `Bytes` alias (`Slice(UInt8)`), so `Bytes` joins
`cr_sp_renamed_leaf` beside `Value`/`Box`/`Channel`/`Flags` and is emitted
`Sp_Bytes` in every type position. With only that rename the build reached
`io.readbyte` on `IO::FileDescriptor | Sp_Bytes`: Crystal's IO spells it
`read_byte` (which answers nil at EOF where Ruby raises `EOFError("end of file
reached")`) and the program class owns `readbyte`, so a zero-argument `readbyte`
on a `TY_IO`/`TY_POLY`/`TY_UNKNOWN` receiver the program does not otherwise
define routes through the gated `sp_readbyte_any(x)` (a run-time `case x; when IO
then x.read_byte || raise IO::EOFError…; else x.readbyte; end`). A definite
user-object receiver and an Object-level `readbyte` keep the plain emission.
Both pieces were hand-patched byte-identical to CRuby first.
`test/poly_readbyte_nilable_int_io_arm` BUILDFAIL→**PASS**; the manifest delta is
exactly that one program, and all 8 corpus programs mentioning
`readbyte`/`read_byte` were re-run (the other 7 are REFUSED for unrelated first
obstacles, no exposure). No new DIFF, inventory untouched (33 rows, 0 fixable).
Gate green (manifest PASS at 9,159 programs / 2,068 emitted, inventory PASS,
ledger agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,932 / DIFF 32 /
BUILDFAIL 102 / REFUSED 7,091**. The adoption notes below still stand: the next
ADOPTION must confirm the driver's run counts and reconcile the three stale
inventory rows (`test_dir_entries_children`,
`test_ivar_recv_before_boxed_index_user_brackets`, `test_dir_full_surface`).

Previous entry: 2026-11-13 (iteration 24 of the resumed loop: the two-argument
`update` on a UNION receiver dispatches by kind. A method answering either a
program object or a Hash (`def pick(i) = i > 0 ? Store.new : { "a" => 1 }`) is
emitted by Crystal as `Store | Hash(String, Int64)`, and a call the members
disagree about cannot resolve — `pick(1).update("k", 2)` failed with `'Hash(String,
Int64)#update' is expected to be invoked with a block, but no block was given`,
because only `Store` answers a two-argument `update`. The poly/union dispatch arm
in `cr_emit_call_special` gains a two-argument `update` case routing to a new gated
`sp_update_any(x, k, v)`: `case x; when Hash` raises Ruby's measured TypeError
(`no implicit conversion of <first non-Hash argument> into Hash`), the else arm
calls the receiver's own `update(k, v)`, and the `case` narrows the union so the
program class reaches its method. The gate is a receiver Crystal really spells as
such a union — a zero-argument BARE call whose callee body constructs a program
class (`cr_call_may_answer_object`/`cr_subtree_news_program_class`) — which keeps
the well-tuned `update`→`merge!` widening path for a Hash receiver intact (a
first version claimed every `TY_POLY` receiver and broke the baselined PASS
`test_update_typed_and_boxed_param_sources` with a `(null)(...)` emission, caught
by the manifest check before the gate). Hand-patched byte-identical to CRuby
first. `test/poly_user_void_arm_nil` BUILDFAIL→**PASS**; the manifest delta is
exactly that one program, and all 67 programs mentioning `.update` were re-run
with no other status change. No new DIFF, inventory untouched (33 rows, 0
fixable). Gate green (manifest PASS at 9,159 programs / 2,068 emitted, inventory
PASS, ledger agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,931 / DIFF
32 / BUILDFAIL 103 / REFUSED 7,091**, for the driver's next full run to confirm.
Recorded in `docs/internals/crystal-backend.md`. The item this iteration was
ASSIGNED (a zero-argument `fetch_values` on a poly receiver) was measured and
PARKED — it is a ten-name compound whose `next` arm needs run-time Symbol
creation — see `experiments/2026-11-13-fetch-values-poly-receiver.md` and
BLOCKERS. The adoption notes below still stand: the next ADOPTION must confirm
the driver's run counts and reconcile the three stale inventory rows
(`test_dir_entries_children`, `test_ivar_recv_before_boxed_index_user_brackets`,
`test_dir_full_surface`).

Previous entry: 2026-11-13 (iteration 23 of the resumed loop: a String/Integer KEY
stored into a Symbol-keyed hash literal WIDENS that literal. Ruby hashes take
any key, so `h[:attrs]["y"] = "2"` turns `{x: "1"}` into a mixed-key hash; the
analyzer had already routed the store through `sp_hash_store_any`, but the
CALLER's nested literal kept `Hash(Symbol, V)` and the helper's generic arm
(`hh[k] = v`) could not type check. The new
`cr_scan_hash_elem_key_boxing` resolves a store receiver to an element of a hash
PARAMETER (`h[:attrs][k] = v`, `r = h[:attrs].dup; r[k] = v`,
`r = h.fetch(:attrs); r[k] = v`) and, for each of that parameter's call sites,
marks the caller's nested literal with the existing boxed carrier
(`cr_mark_hash_box`) when its KEY family disagrees with the stored key's family
— so `{ :attrs => { :x => "1" } }` is emitted
`{ :attrs => { sp_box(:x) => sp_box("1") } }` and the runtime's `Hash#inspect`
SpValue-key arm still renders Ruby's `{x: "1", "y" => "2"}`. The gate is the
disagreement itself (a matching-key literal keeps its spelling) and the value
kind is untouched (measured parked at 714). Hand-patched byte-identical to
CRuby first. `test_nested_hash_param_store_other_key` BUILDFAIL→**PASS**; the
manifest delta is exactly the two programs the item named (both re-run: 1 PASS,
1 unchanged BUILDFAIL), the sibling
`test_hash_store_via_local_from_param_element` stays a BUILDFAIL at its next
seams (the emitted-union member list for `eff`'s `Hash(SpValue,SpValue) | Symbol`,
and the array element widen through a hash literal for `listed`). No new DIFF,
inventory untouched (33 rows, 0 fixable). Gate green (manifest PASS at 9,159
programs / 2,068 emitted, inventory PASS, ledger agree=109 refuse=18 diverge=2).
Counts at HEAD: **PASS 1,930 / DIFF 32 / BUILDFAIL 104 / REFUSED 7,091**, for
the driver's next full run to confirm. Recorded in
`experiments/2026-11-13-hash-key-widen-nested-literal.md`. The adoption notes
below still stand: the next ADOPTION must confirm the driver's run counts and
reconcile the three stale inventory rows (`test_dir_entries_children`,
`test_ivar_recv_before_boxed_index_user_brackets`, `test_dir_full_surface`).

Earlier entry: 2026-11-13 (iteration 22 of the resumed loop: an empty-array
local YIELDED to a block is widened by a FOREIGN push through the block
parameter. `test/inlined_return_under_ensure`'s `with_cleanup` binds
`log = []` and yields it, while the caller's block does
`log << guard(2) { "kept" }` where `guard` answers `String | Symbol | Nil`.
`cr_find_pushed_elem` only counts pushes written in the DECLARATION's own
scope (here `log << :cleaned` in the `ensure`, a Symbol), so the carrier was
`Array(Symbol)` and the block's `sp_store_any` had no overload for the value
union. The new `cr_yield_push_widens` looks, for every call with a block whose
callee yields a local bound to an EMPTY array literal, inside the block for a
`<<`/`push`/`append`/`unshift`/`prepend` on the matching block parameter whose
argument kind disagrees with the local's own pushed kind (and has an `sp_box`
overload), and pins that local into the boxed carrier. The pass runs BEFORE the
callee's `!callee->pnames` guard because `def with_cleanup(&)` has no
positional parameters, so the existing yield-flow block never reaches it.
Measured first: hand-patching ONLY the carrier to
`Array(SpValue) = Array(SpValue).new` builds and matches CRuby byte for byte.
`test_inlined_return_under_ensure` BUILDFAIL→**PASS**; the manifest delta is
exactly that one program (no other emitted text changed), and a 6-program
targeted subset (the target plus the inlined-ensure and empty-array-argument
neighbours) reports 5 PASS / 1 unchanged REFUSED. No new DIFF, inventory
untouched. Gate green (manifest PASS at 9,159 programs / 2,068 emitted,
inventory PASS, ledger agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS
1,929 / DIFF 32 / BUILDFAIL 105 / REFUSED 7,091**, for the driver's next full
run to confirm. Recorded in
`experiments/2026-11-13-yielded-empty-array-widens.md`. The adoption notes
below still stand: the next ADOPTION must confirm the driver's run counts and
reconcile the three stale inventory rows (`test_dir_entries_children`,
`test_ivar_recv_before_boxed_index_user_brackets`, `test_dir_full_surface`).

Earlier entry: 2026-11-13 (iteration 21 of the resumed loop: a SCALAR
multiple-assignment right side with an already-declared target follows Ruby's
`[value, nil, …]` rule. `test/masgn_param_target_widens.rb`'s
`def scal(x); a, x = 4; p [a, x]; end` emitted `a, x = 4_i64`, which Crystal
reads as an index of an Int64 (`undefined method '[]' for Int64`), while Ruby
assigns the value to the first target and nil to the rest. The emitter already
had that rule (the `NK_MultiWriteNode` arm's "statically NON-ARRAY RHS" branch)
but it required every target to be a FRESH local, and this `x` is a parameter
(the file's other shapes already declare it `Int64?`). The arm gains a second
branch for the already-declared shape, gated on no splat/post target, a
DEFINITE non-Array type (`ty_is_array`/`ty_is_obj_array`/`ty_is_ptr_array` and
`TY_POLY`/`TY_UNKNOWN` excluded, since a poly value may be an Array at run
time), a non-literal right side, and at least one already-declared target — so
an emission that builds today cannot change. `test_masgn_param_target_widens`
BUILDFAIL→**PASS**, byte-identical to CRuby; the manifest delta is exactly that
one program and a one-program corpus-harness run reports PASS. No new DIFF,
inventory untouched (33 rows, 0 fixable). Counts at HEAD: **PASS 1,928 / DIFF
32 / BUILDFAIL 106 / REFUSED 7,091**, for the driver's next full run to
confirm. Recorded in
`experiments/2026-11-13-masgn-scalar-rhs-redeclared-target.md`. The adoption
notes below still stand: the next ADOPTION must confirm the driver's run counts
and reconcile the three stale inventory rows (`test_dir_entries_children`,
`test_ivar_recv_before_boxed_index_user_brackets`, `test_dir_full_surface`).

Previous entry: 2026-11-14 (iteration 20 of the resumed loop: the two-argument
MUTABLE-String slice arm now recognizes a PARAMETER receiver. `test_byref_optional_param`'s
`show(label, s)` is called only with mutable Strings, so `s` is declared
`String | SpStr`, but the arm gated on `rt == TY_STRBUF || cr_value_is_spstr(...)` —
and `cr_value_is_spstr` reads `spstr_locals` (emission-order locals) while a
parameter is keyed in `spstr_params`, so the slice fell through to the plain
String arm and emitted `s[0_i64, 3_i64]?` (`undefined method '[]?' for SpStr`).
Both mut-slice arms now also accept `cr_read_is_spstr_param`, and
`sp_mut_slice` is spelled `s : String | SpStr` (its body already went through
`s.to_s`). The item's second seam: `def fill_reads(io, n = io.size)` declares
`n : Int64` while `io.size` answers Int32, so an optional parameter default that
is a zero-argument size/length/bytesize takes the `.to_i64` the statement arm
already gives an Integer ivar store. `test_byref_optional_param`
BUILDFAIL→**PASS**, byte-identical to CRuby; manifest delta exactly 3 programs
(the target plus the two other `sp_mut_slice` users, which held PASS), all
re-run through the corpus harness. No new DIFF, inventory untouched (33 rows, 0
fixable). Gate green (manifest PASS at 9,159 programs / 2,068 emitted, inventory
PASS, ledger agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,927 /
DIFF 32 / BUILDFAIL 107 / REFUSED 7,091**, for the driver's next full run to
confirm. Recorded in `experiments/2026-11-13-mut-slice-param-receiver.md`. The
adoption notes below still stand: the next ADOPTION must confirm the driver's
run counts and reconcile the three stale inventory rows
(`test_dir_entries_children`, `test_ivar_recv_before_boxed_index_user_brackets`,
`test_dir_full_surface`).

Previous entry: 2026-11-13 (iteration 970: an optional parameter whose default is
literally `nil` is emitted NILABLE. Crystal rejects
`def initialize(p : String, h : String = nil)` with "can't restrict Nil to
String" as soon as any instantiation omits the argument, and the analyzer types
the parameter from what the body does with it — a body that only STORES it is a
String when every VISIBLE call site passes one, while an omitting call site
through a class VALUE is invisible to every call-site scan. The new
`cr_scan_nil_default_params` marks every `= nil` optional parameter nilable
unless the body uses it as a non-nil-safe method receiver without nil-testing
it (`cr_body_uses_local_recv`/`cr_body_tests_local`, the pair iteration 885
already uses); the ivar it is stored into follows through
`cr_param_is_nilable`, and the old `opt_nil_omit` refusal is skipped for a
widened parameter. That is **+3 PASS**
(`test_nil_default_param_widens_to_poly`, `test_nil_value_class_union`,
`test_unless_return_path_hash` REFUSED→PASS) with 0 PASS regressions, 3
REFUSED→BUILDFAIL exposures at their real next seam (`SpStr#[]?`, an
`sp_store_any` Symbol argument, `Int64#[]`) and no new DIFF; the manifest delta
is exactly those nine programs, all re-run through the corpus harness. The
item's stated target `test_class_value_new_optional_param` keeps its BUILDFAIL:
measured, its NEXT seam is `k.new(u)` on a Class value whose union includes a
zero-argument constructor (`wrong number of arguments for 'NoArgs.new'`), i.e.
the parked class-object model — hand-patching the parameter and deleting the
`NoArgs` probe makes the rest print CRuby's answers. Parked in BLOCKERS. Gate
green (manifest PASS at 9,159 programs / 2,068 emitted, inventory PASS at 33
rows, ledger agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,926 /
DIFF 32 / BUILDFAIL 108 / REFUSED 7,091** (2,068 emitted), for the driver's
next full run to confirm. Recorded in
`experiments/2026-11-13-nil-default-optional-param.md`. The adoption notes below
still stand: the next ADOPTION must confirm the driver's run counts and
reconcile the three stale inventory rows (`test_dir_entries_children`,
`test_ivar_recv_before_boxed_index_user_brackets`, `test_dir_full_surface`).

Previous entry: 2026-11-13 (iteration 969: `&:sym` over a two-value chain
narrows the packed pair's count instead of casting it. `e.map(&:first)` over an
`each_with_index` chain is desugared to
`x = __spa[0]; __spa.size > 1 ? x.first(__spa[1]) : x.first`, and the
materialized `[element, index]` pair is a heterogeneous Array whose element type
is the union `Array(Int64) | Int64` — so `Array(Int64)#first` got the union as
its count. The analyzer knows only `poly` for the Enumerator parameter, so no
static cast exists; the fix narrows at run time. The existing `sp_arr_head` arm
(which already parenthesises the receiver and whose `else` calls `a.first(n)` —
the spelling that also works for a runtime Enumerator and a Range) now takes an
unrestricted count and converts it with `sp_first_count` (Int as-is, Float
truncated, Ruby's own `no implicit conversion ... into Integer` TypeError
texts), and its `else` narrows a UNION receiver with `a.responds_to?(:first)`.
The arm's gate accepts a TY_POLY/TY_UNKNOWN count for `first`. `sp_first_any`
gains a generic UNION arm for the desugar's no-argument branch, emitted only
when a poly `first` receiver is NOT a boxed SpValue (`uses_first_any_union`).
A first attempt with a dedicated `sp_first_n_any(x, n)` poly arm was measured
and reverted: four baselined PASSes regressed (a runtime Enumerator/Range
receiver) and a block-bearing receiver produced a malformed call; the same
attempt also exposed `test_poly_attr_reader_shadows_builtin` as a DIFF, which
the `uses_first_any_union` gate keeps a build error.
`test_symbol_proc_pair_block_locals` BUILDFAIL→PASS, byte-identical to CRuby.
Manifest delta is exactly 27 programs, all re-run through the corpus harness
with no other status change. Gate green (manifest PASS at 9,159 programs / 2,062
emitted, inventory PASS at 33 rows, ledger agree=109 refuse=18 diverge=2).
Counts at HEAD: **PASS 1,923 / DIFF 32 / BUILDFAIL 105 / REFUSED 7,097** (2,062
emitted). Recorded in
`experiments/2026-11-13-sym-pair-first-count-union.md`. The adoption notes below
still stand: the next ADOPTION must confirm the driver's run counts and
reconcile the three stale inventory rows (`test_dir_entries_children`,
`test_ivar_recv_before_boxed_index_user_brackets`, `test_dir_full_surface`).

Previous entry: 2026-11-13 (iteration 968: `SpStr#[]=` answers the assigned VALUE,
and a `-@` result read through a local is provably frozen. Ruby's `String#[]=`
answers the replacement (`p(s[0, 2] = "AB")` prints "AB"), while the mutable
`SpStr#[]=` overloads answer the underlying `IO::Memory` — nil for the
`(start, length)` form — so the emitted program printed an object. The gated
`sp_mut_aset` gains three overloads (`(s, start, len, v)`, `(s, String, v)`,
`(s, Range, v)`) that perform the store and answer `v`, evaluating receiver, key
and value once in Ruby's order. The `[]=` call on a mutable-String receiver is
claimed by `cr_emit_call_special`'s `cr_spstr_mutator` arm BEFORE
`cr_emit_index_call` is tried (measured with a debug print at both entry
points; the index path only sees Array splice stores and non-read-tracked
`TY_STRBUF` receivers, and it mirrors the same rule). The 3-argument form always
routes through the helper; a 2-argument String/Range key only in VALUE position
(`g->cur_ctx.value`), so a statement store keeps its native spelling. Separately
`cr_str_frozen_static` now follows a local whose single write value is provably
frozen (`f = -s0`); only the TRUE answer is followed, because a guessed `false`
would let a program that freezes the String later print the wrong text.
`test_string_conformance_batch6` REFUSED→PASS, byte-identical to CRuby; the
manifest delta is exactly 8 programs (the target NEW-EMIT plus seven
string-index-assign programs, all re-run: seven PASS and the baselined BUILDFAIL
`test_dup_untyped_index_write_shape` still BUILDFAIL). Gate green (manifest PASS
at 9,159 programs / 2,062 emitted, inventory PASS at 33 rows, ledger agree=109
refuse=18 diverge=2). Counts at HEAD: **PASS 1,922 / DIFF 32 / BUILDFAIL 106 /
REFUSED 7,097** (2,062 emitted). Recorded in
`experiments/2026-11-13-strbuf-aset-value.md`. Measured residual for the next
rung: `symbol_proc_pair_block_locals` reaches an `&:sym` call over an
`each_with_index` pair whose emitted element type is the union
`Array(Int64) | Int64`; casting `pair[0]` to `Array(Int64)` and `pair[1]` to
`Int64` by hand makes the whole program byte-identical to CRuby.)

Previous entry: 2026-11-13 (iteration 967: `Dir#path`/`#to_path` answer a FRESH
unfrozen String. Ruby returns a new String on every call (`d.path.equal?(d.path)`
is false and the copy is unfrozen), while Crystal hands back the stored String
object and its immutable String `dup`/`clone` are identity (probed: `same?` is
true), so the emitted `sp_ident(d.path, d.path)` answered true. A gated
`sp_str_fresh(s) = String.build { |io| io << s }` now rebuilds the value for
`path` and `to_path` on a TY_DIR receiver (including a mixed-literal read that
folds to a Dir), and `cr_str_frozen_static` answers `false` for such a read — a
local whose only write is one included — unless the program also calls `freeze`.
`test_dir_path_copy_identity` REFUSED→PASS, byte-identical to CRuby, and the
manifest delta is exactly 4 programs (the target plus `test_boxed_dir_io_names`,
`test_dir_handle_objects` and `test_issue_3250`, which held their status); the
219-program Dir/frozen? subset shows that one gain and no regression. Gate green
(manifest PASS at 9,159 programs / 2,061 emitted, inventory PASS at 33 rows,
ledger agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,921 / DIFF 32 /
BUILDFAIL 106 / REFUSED 7,098** (2,061 emitted). Recorded in
`experiments/2026-11-13-dir-path-fresh.md`. Measured residual:
`string_conformance_batch6` needs the `SpStr#[]=` VALUE forms AND a `-@` result
read through a local; the stale inventory rows `test_dir_entries_children`
(PASS, error-message-text) and `test_ivar_recv_before_boxed_index_user_brackets`
(PASS since 936's item was void) plus `test_dir_full_surface` (BUILDFAIL→PASS)
must be reconciled at the next adoption, since the frozen baseline still carries
them.)

Previous entry: 2026-11-13 (iteration 966: `frozen?` on Strings answered from the
expression shape. The 17 sole-obstacle `frozen?` programs were classified: a
String literal's `fzl`, a `freeze` result, a String/numeric `-@`, a typed
`MatchData#string` (Ruby 4.0 freezes the copy), a String/Integer Hash key, and a
`TY_STRBUF`-returning callee with no `freeze` in its body are PROVABLE; every
other String keeps the refusal, because a guessed `false` would let a mutating
program print the wrong text. The new gated `cr_str_frozen_static` claims those,
and four seams it exposed were measured and closed in the same step: `-@` on a
POLY/UNKNOWN operand through `sp_neg_any` (Crystal's unary minus resolves only
the numeric members), the ONE-index `byteslice` nil boundary through
`sp_byteslice1`, `Integer/Float#magnitude` as `abs`, and a ZERO-argument
`String.new` recognized as the mutable handle by the SpStr scan (which also
widens a parameter receiving one). **8 REFUSED→PASS**:
`matchdata_frozen_query`, `share_strings_hash_transform_params`,
`straight_line_append_accumulator`, `string_conformance_batch`,
`string_unary_minus_poly`, `subclass_inherited_string_slot`,
`yield_receiver_builtin_follows_receiver`, `yield_receiver_builtin_method`; the
manifest delta is exactly 16 programs (those 8 plus 8 already-PASS programs
re-emitted by `sp_neg_any`/`sp_byteslice1`, all re-run PASS), and the
340-program `frozen?` subset shows only the seven corpus gains. Gate green
(manifest PASS at 9,159 programs / 2,060 emitted, inventory PASS at 33 rows,
ledger agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,920 / DIFF 32 /
BUILDFAIL 106 / REFUSED 7,099** (2,060 emitted). Measured residuals:
`dir_path_copy_identity` needs a fresh `Dir#path` String (Crystal's `dup`
returns the same object), `string_conformance_batch6` needs the `SpStr#[]=`
VALUE forms (Crystal returns an IO), and `boxed_matchdata_string` needs the
boxed-container model; all three keep their refusals.)

Previous entry: 2026-11-13 (iteration 965: `Integer#[]` bit reads. The refuse
survey over the newest full run (`20261113-000517`, 9,159 programs; 2,180
sole-obstacle) puts the leading buckets at poly/unknown ivars 153, the immutable
String `<<` 95, `rescue NoMethodError` 87 (parked at 964), the lambda/proc kind
84, pattern matching 72, class-body statements 60 and 64-bit overflow 58; the
named buckets are `proc` 40, `method` 39, `Rational` 31, `class` 22,
`respond_to?` 21, `freeze` 18, `frozen?` 15. `Hash#key? on a boxed value` (11)
was measured and REVERTED: the arm works and one program passes, but 8 of the 11
then hit `Index out of bounds` on an array read past its end (the parked
nil-extension element read), so it would trade 8 named refusals for 8 wrong
answers; recorded in BLOCKERS. The rung taken is `Integer#[]`: the arm now
claims a 64-bit receiver with integer index arguments, and the gated prelude
ports the C helpers (`sp_int_bit`, `sp_int_bit_range`, and `sp_range_bit_width`'s
rule as `sp_int_bit_slice`) — `n[i]` is `(n>>i)&1` in the infinite
two's-complement view, `n[start,len]` shifts left for a negative start and
masks `len` bits, `n[range]` is that field `last-start+1` bits wide (an exclusive
empty range is 0, a beginless one raises Ruby's ArgumentError text), a computed
range bound and a Bignum receiver keep the refusal, and `(2**70)[70]` now
refuses by name instead of building an overflowing `2_i64 ** 70`. Five
REFUSED→PASS (`int_bit_beginless_raises`, `int_bracket_skip_sym_idx`,
`integer_bit_index_clamped`, `int_word_end_ranges`, `numeric_tower_remainder`)
and one REFUSED→BUILDFAIL exposure (`symbol_proc_pair_block_locals`, an unrelated
`first(n)` Tuple desugar); the manifest delta is exactly those six programs and
the 11-program subset reads 5 PASS / 5 REFUSED / 1 BUILDFAIL. Gate green
(manifest PASS at 9,159 / 2,052 emitted, inventory PASS at 33 rows, ledger
agree=109 refuse=18 diverge=2). Counts at HEAD: **PASS 1,912 / DIFF 32 /
BUILDFAIL 106 / REFUSED 7,107**.)

Previous entry: 2026-11-13 (iteration 964: the emitter's own exception classes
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

Status (iteration 1, 2026-11-17; driver iteration 1): a qualified read
`Regexp::Syntax::Token::All` names a CONSTANT the analyzer rewrote to its
flattened registered name (`Syntax__Token__All`); `cr_emit_const_path` walked
the written parent path and then wrote the flattened leaf under it, so the read
named `Regexp::Syntax::Token::Syntax__Token__All` (nothing) while the
declaration lives at `Syntax::Token::Syntax__Token__All`. The const-path emitter
now spells a flattened non-class leaf through `cr_const_owner_of` — the owner's
emitted name, the same `owner::name` spelling a bare read of a flattened constant
already used. One program, `test/compact_path_builtin_parent_const_reads`,
BUILDFAIL→PASS byte-identical to CRuby; manifest delta exactly that program;
gate green (build, refusal gate, manifest 2,165 emitted / 9,159, inventory 32
rows, ledger agree=117 refuse=17 diverge=0). Counts at HEAD: **PASS 2,021 /
DIFF 33 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED 6,994**. Recorded in
`experiments/2026-11-17-flattened-const-owner-path.md`.

Status (iteration 20, 2026-11-17; driver iteration 20): the BORROWED HANDLE
family — a local bound from a mutable-String ivar. Four programs refused at one
`<<` line (`b = @buf; b << "e"`): `cr_value_is_spstr` cannot answer for an
`InstanceVariableReadNode` at emission order and the PRE-PASS `cr_scan_is_spstr`
had no arm for one, so `b` never joined `spstr_locals`. Pieces: the
`cr_scan_is_spstr_d` ivar arm (through `cr_scan_ivar_written_spstr`) for the
parameter pre-pass, the local-write marking asking
`cr_value_or_scan_is_spstr` (the emission predicate plus `cr_ivar_read_is_spstr`
for that ONE shape — a general pre-pass fallback there reclassified unrelated
literals and exposed a `String#dup` share divergence), a method tail that is an
ivar read NOT claiming the handle alone (it answers the emitted slot type
`String | SpStr`; claiming more turned `test_string_array_reader_value`
PASS->BUILDFAIL), and Ruby's `String#=~` index answer on the borrowed union
(gated `sp_str_match_index`; Crystal's `Object#=~` answers nil). Three
REFUSED->**PASS** (`str_param_borrow_beside`, `str_param_borrow_forward`,
`share_strings_borrow`), byte-identical to CRuby; 3 REFUSED->BUILDFAIL exposures
(`route_dispatch_instance_exec`, `string_chomp_scrub_rebind`,
`string_concat_rebound_receiver`); 0 PASS regressions, 0 new DIFF over the
7-program manifest delta; 0 new inventory rows. Gate green (build, refusal gate,
manifest 2,204 emitted / 9,159, inventory 32 rows, ledger agree=118 refuse=17
diverge=0). Counts at HEAD: **PASS 2,060 / DIFF 32 / EXITDIFF 2 / BUILDFAIL
110 / REFUSED 6,955**. Item C's third slice (the GLOBAL-slot element carrier)
was measured and REVERTED: experiments/2026-11-17-global-element-carrier.md.

## NEXT (archived 2026-11-25 -- superseded by the canonical block at the top of this file)

HEAD expects **2,282 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 104 / REFUSED
6,739** (manifest 2,421 emitted / 9,159). The committed baseline and the `claim:`
line still read the adopted run `20261125-054408` (**2,277 / DIFF 33 / EXITDIFF 2
/ BUILDFAIL 96 / REFUSED 6,751**), nine emitter commits behind the tree. Owed at
the next adoption (and only then, because `crystal_diff_inventory.sh` reads the
committed baseline): REMOVE `test_poly_compare_recv_before_operand` (n94 made it
PASS; it is today's single `fixable` row) and ADD
`test_struct_block_anonymous_name` (BUILDFAIL->DIFF, family `class-value`,
structural) -- 33 rows -> 33, **0 fixable**. The n102 and n103
REFUSED->BUILDFAIL exposures (eight programs, each at its own next seam) need no
row.

**Item A: the shared-body index read.** A method body that index-reads its own
parameter (`def lookup(recv, key) = recv[key]`) is emitted ONCE and instantiated
per call site, so the emitter cannot answer Ruby's default for the call site that
passes a `Hash.new(d)` hash and nil for the one that passes a plain hash: the
default-preserving `[]` raises Crystal's `Missing hash key` where CRuby answers
nil (measured on `test_poly_aref_hash_default`, which is why n103 added the
`cr_index_reads_param` veto rather than ship a raise). The unblock is one
nil/default-safe read the shared body can use -- `has_key?` then `[]`, else the
reopen's `default` -- which is n102's `sp_gsub_hash` miss arm lifted into a
helper. It should recover `test_poly_aref_hash_default` and
`test_sym_hash_default_through_poly_receiver` (both refused today only because of
the veto). Watch the nilable answer leaking into an arithmetic operand: a
BUILDFAIL exposure is acceptable, a DIFF is not.

**Item B, if A stalls: Ruby's `h.default(v)` SETTER** (sets the default, answers
the OLD one; the reopen defines the zero-argument reader only, so a build error
says `wrong number of arguments for 'Hash(SpValue, SpValue)#default'`). Three
programs stop there -- `test_hash_default_proc_key`,
`test_hash_merge_boxed_argument` and `test_class_var_builtin_new` (the last two
also
carry the class-value rendering seam). Hand-patch `test_hash_default_proc_key`
first.

**Item C:** `freeze`/`frozen?` on a POLY/union receiver -- PARKED, see the top
`## NEXT` block and `experiments/2026-11-25-freeze-on-union-receiver.md`.
