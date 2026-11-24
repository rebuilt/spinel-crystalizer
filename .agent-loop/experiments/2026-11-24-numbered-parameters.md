# 2026-11-24 — `{ _1 }` / `{ _1, _2 }` blocks, and a frontier re-census (phase n78)

Item assigned in `STATE.md ## NEXT`: *a method whose CONDITIONAL tail reads a
mutable-String slot answers the HANDLE* (`env_store_masgn_result`,
`env_store_boxed_result`, `env_store_or_write_result`, the
`fresh_return_cycle_*` trio). It was **disproved as one rung** and replaced by
the numbered-parameter rung, measured from a fresh full-corpus WHYS census.

## 1. The assigned item is not a single rung (probes, no source change)

`/tmp/exp/n78/{t1,t2,t3,t4,a1}.rb`:

* an *unconditional* tail is already translated — `def f(s); s; end` (a param)
  and `def a; @a; end` (an ivar reader) both emit and match CRuby, so the
  handle-tracing the item describes exists;
* `def f(s); i > 0 ? s : "other"; end` and `def f; @f ? @a : "no"; end` are the
  refused shapes, and `cr_value_is_spstr` marks a callee **definitely**: taking
  the conditional tail would emit `sp_mut_shovel` on a value Ruby does *not*
  mutate in place when the other arm is taken — a silent divergence, not a
  refusal;
* the safe spelling is the owned-value wrap (`cr_local_write_is_owned_str`),
  which needs `cr_tail_owned_str` to own **every** arm; with `@a = +"a"` beside
  `@nx : Int64` the wrap emits `SpStr.new(@a || @nx)` and Crystal refuses
  `SpStr.new(String | Int64)`.

Per program the blocker is also elsewhere: `env_store_masgn_result` binds a
union that includes an Integer, `env_store_boxed_result` is the parked
mixed-literal cast (`objects[0].value`), `env_store_or_write_result` needs
`LocalVariableOrWriteNode`, and removing the conditional from
`fresh_return_cycle_ivar_exit` still refuses at `r.each { |e| e << "." }` (the
`map`/container-element chain). **Not one rung.**

## 2. Census: 6,810 refused; 2,142 name one distinct obstacle (9,159 WHYS logs)

Two counters, both reported here because they answer different questions: a
program whose log carries one distinct `spinel-crystal-why:` message (2,142 of the
6,810 refused -- the definition the histogram below uses, and the one earlier
censuses used), and one the compiler itself prints, `unsupported=1` (913 refused,
1,052 over the whole corpus including programs that still emit). The second is
stricter: it counts constructs, so a program that hits the same refusal at two
sites is two obstacles. An earlier draft of this note wrote 1,052 as the
histogram's total; the histogram rows sum to 2,142.

`SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal <file> -S` over the whole
corpus into `/tmp/exp/n78/logs` (32 s at `-P 24`); aggregated per program with
the `deferred refusals` line dropped. Sole obstacle (largest first):

poly/unknown ivar 170 · `NoMethodError` catch 93 · lambda/proc literal 82 ·
pattern matching 79 · class-body statement 63 · 64-bit overflow 62 · immutable
`String#<<` 54 · keyword-arg hash 51 · `TypeError` catch 46 · `method` 39 ·
`proc` 38 · keyword/rest params 37 · yield + poly receiver 36 · masgn non-local
29 · `Hash.new(default)` 25 · `Complex` 25 · `class` 23 · SplatNode 16 ·
assignment in expression position 13 · **numbered parameters 10** · `for` 9 ·
`alias` 9.

Cheap-looking buckets, each disproved by a probe (no source change):

* **`NoMethodError`/`TypeError` catch (93 + 46)** — already measured: the
  comment at `cr_exc_declared_class` records "42 of the 201 sole-obstacle
  programs into wrong answers for 17 gains". Nothing new to measure.
* **`for ... in` (9)** — Crystal has no `for`... `in` in that position
  (`expecting token 'EOF', not 'in'`), and Ruby's loop variable escapes the
  body while a `.each` block parameter does not, so the desugar needs a typed
  outer local (the nil-extension/type model), not a one-line arm.
* **`Kernel#proc` (38)** — `proc { |x| … }` **is** translated already; the 25
  sole-obstacle programs are each refused inside the proc-literal gate for a
  *different* parameter shape (`proc do |*a, b|`, `proc { |a, k: 1| … }`,
  `&proc { }`, `pr.class`, `pr.(4)`, `proc { _1 }`), i.e. a grab-bag of gate
  gaps rather than one arm.
* **`retry`** — `undefined local variable or method 'retry' for top-level`.
* **`Enumerator.new { |y| … }`** — `undefined constant Enumerator` at the
  raise/expansion site; **`(1..10).lazy`** — `undefined method 'lazy' for
  Range(Int32, Int32)`.
* **`alias hello hi`** — Crystal's `alias` binds *types* only
  (`expecting token 'CONST', not 'ident'`).
* **`Hash.new(0)` (25)** — needs key-kind back-propagation from the reads
  (iteration 718's parked item), not a default-value arm.
* **immutable `String#<<` (54)** — these are the shared-mutable-String model's
  own probes; many programs' comments say "refused" in their own text.

## 3. The landed rung: numbered parameters

`cr_emit_block` refused `NumberedParametersNode` by name. `{ _1 }` binds as many
positional parameters as the highest number used; the analyzer already names
each one (`numbered_param_name`: `_1` by default, `_1__b7` when a scope holds
several such blocks) and rewrites the body's reads, so the Crystal block spells
the same names. The arm now sets `pn = maximum` and the block-emission body
reads its parameter names from a `pnm` table (filled from `requireds` **or**
from `numbered_param_name`) instead of `nt_arr(…,"requireds")` nodes, so every
existing row — the auto-splat destructure, the pair-Enumerator cast, the
`with_index` Int32 conversion, the hash-pair row, the SpStr-parameter marking —
applies to a numbered block unchanged.

Probes (`/tmp/exp/n78/npr*.cr`, each built `--release` and diffed against live
CRuby 4.0.9): `[[1,2].map { _1 * 10 }, [3,4].map { _1 + 100 },
[[1,2],[3,4]].map { _1 + _2 }, [5,6].map { _1 * 2 },
[1,2].each_with_index.map { [_1, _2] }]` — **byte-identical**, with the two
blocks in one scope spelled `_1__b7` / `_1__b19`; and `[1,2].map { _2 }`,
`[[1,2],[3,4]].map { [_1,_2] }`, `[1,2].map { |x| [x].map { _1 * 3 } }`,
`[1,2].map { |x| x.times.map { _1 } }` — **byte-identical** (`_1` is per block).
`proc { _1 * 2 }` keeps its named refusal (the proc-literal gate still rejects a
numbered parameter), so nothing is emitted for a shape the gate does not claim.

**Measured over the 49 programs that mention a numbered-parameter block** (32
have another obstacle and stay refused). Of the 10 whose sole obstacle it was:

| program | before | now | whose seam |
|---|---|---|---|
| `test_issue_3196` | REFUSED | **PASS** | — |
| `test_nilable_poly_array` | REFUSED | **PASS** | — |
| `test_srange_step_inspect` | REFUSED | DIFF | the blockless `Range#step` Enumerator VALUE (its numbered line prints `ace`, correct) |
| `test_each_params_literal_empty_row` | REFUSED | DIFF | the short-row `a, b = elem` destructure raises instead of nil-filling (reproduced with `|a, b|` and the numbered line DELETED) |
| `test_issue_3148` | REFUSED | DIFF | `Array(SpValue)#[]` vs the element object in `==` (reproduced with a `|x|` block: `/tmp/exp/n78/i3148b.rb` raises identically) |
| `test_array_fresh_frozen_push` | REFUSED | BUILDFAIL | a frozen array `concat` — `Pointer(String)#copy_from` (the parked container widening) |
| `test_block_autosplat_collectors` | REFUSED | BUILDFAIL | `s(Array(SpValue).new).map { |a, b| … }` — destructuring a boxed element (`can't infer block return type`) |
| `test_issue_3200` | REFUSED | BUILDFAIL | `result << values.map { _1 }.join(", ")` — a String into `Array(SpValue)#<<` |
| `test_safe_nav_iter_stmt` | REFUSED | BUILDFAIL | a safe-nav Integer-iterator chain over a union that includes a Hash (`each_pair`) |
| `test_step_boxed_nil_limit_endless` | REFUSED | BUILDFAIL | `1.step(u, 2)` with a nilable limit (`Int64#>` on `Int64 | Nil`) |

Every one of the eight non-gains is at its own pre-existing seam — three were
proved independent of the block by rebuilding the same program with a NAMED
block parameter or with the numbered line removed. They are recorded as
exposures; the three DIFFs owe an inventory row to the next adoption.

## 4. Trap found and fixed while measuring: a 70-parameter block

The first draft read the names into `const char *pnm[9]` (nine is Ruby's
numbered-parameter cap). `test/proc_call_wide_args.rb` declares a **70-required-
parameter block**, so the fill loop ran off the stack and the compiler
**segfaulted** — turning a clean refusal into `Segmentation fault (core dumped)`
(the same class of defect as iteration 654's). The table is now heap-allocated
at the block's own arity, and all 9,159 programs were re-emitted: zero signal
exits, and the manifest is byte-identical to the draft's.

`scripts/crystal_emission_manifest.sh` prints the segfault line but NOT the file
name; finding it needs the same `xargs -P N -I{} bash -c` sweep with `rc > 128`
captured per file.

## 5. Gate and ledger

`bash scripts/crystal_agent_gate.sh` — **green**: manifest PASS (9,159 programs,
2,359 emitted, 6,800 refused; manifest delta exactly the 10 programs above),
inventory PASS (27 rows, 0 fixable), difference ledger PASS
(agree=131 refuse=17 diverge=0). HEAD therefore expects
**PASS 2,238 / DIFF 30 / EXITDIFF 2 / BUILDFAIL 89 / REFUSED 6,800**, with the
three owed rows added at the next adoption.
