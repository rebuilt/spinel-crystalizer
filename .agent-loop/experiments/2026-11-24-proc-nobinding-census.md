# 2026-11-24 (iteration 35): the proc-literal `nobinding` rung, counted — dead; what `casecmp` really needs

## Hypothesis under test (from iteration 34's `## NEXT`)

> 23 of the 118 `proc` bucket programs are refused because their block carries a
> NUMBERED parameter (`-> { _1 + 1 }`) or a DESTRUCTURED one (`->((a, b)) { }`,
> `proc { |(a, b)| }`).

Both halves are wrong, and one real bug sat underneath them.

## Method

A temporary instrumented build (`cr_pg()` `fprintf(stderr, ...)` at every gate
of `cr_proc_lit_block`, `cr_proc_params`, `cr_proc_param_spell` and
`cr_scan_proc_literals`, enabled by `SPINEL_PROC_GATE=1`) run over the 118
programs of the proc bucket (`/tmp/opencode/bucket.txt`, the refusers whose
first obstacle is a lambda/proc reason). The instrumented binary and the raw
per-node lines are `/tmp/opencode/it35/bin` and `/tmp/opencode/census.txt`;
the source was reverted before anything was committed. The discriminating lines
are committed alongside this note as `raw-proc-gate-census-n68.txt`: the gate
histogram, every `gate=PARAMS` row, and the one row whose gate names a Prism
parameters node (`proc_method_wave10  gate=NumberedParametersNode n=182`) — the
numbered-parameter program, refused for `method 'method'` independently of this.

## Result — the gate that actually fires

| gate | hits | what it means |
| --- | --- | --- |
| `LITBLOCK` | 1134 | noise: fires for every non-proc local write, not a proc gate |
| `PARAMS` | 70 | no `parameters` node at all → `pn = 0`, translatable |
| `USES` | 68 | the proc's own local scope escapes (parked use-tracking) |
| `JUMP` | 60 | a `break`/`return`/`next` in the body (parked jump model) |
| `POLYTYPE` | 54 | a parameter the analyzer never types and no call site types |
| `USES`-escape | 49 | the body's `self`/ivar read leaves the Proc's scope |
| `PINNED` | 30 | accepted by the scanner |
| `SHAPE` | 16 | optional / rest / keyword parameters (parked) |
| `MUTATES` | 9 | the body writes an outer local |
| `USES`-arity, `-rebind`, `-handle`, `-recurs` | 8 / 6 / 3 / 2 | per-use refusals |
| **`NumberedParametersNode`** | **1** | `test/proc_method_wave10.rb` |
| **destructured parameters** | **0** | the analyzer lowers them before the emitter sees them |

So `nobinding` is a **one-program** bucket, not a 23-program one:

* `test/proc_method_wave10.rb` is the only proc bucket program whose block
  carries a synthesized numbered-parameter node (`np = proc { _2 }`), and it is
  refused anyway for `method 'method'` — the parked Method-value model. Claiming
  numbered parameters buys **0 PASS**.
* The destructured form never reaches a proc gate: the analyzer already lowers
  `proc { |(a, b)| }` and `->((a, b)) { }` into ordinary required parameters
  (`->(__destr_131_0 : Array(Int64)) { … }`), probed in
  `/tmp/exp/nb/prog3.rb` and `prog4.rb`. Nothing left to do.

## The real bug the census exposed (fixed this iteration)

`cr_proc_params` answered **0** — "zero parameters" — for any parameters node
that is not a `ParametersNode`. A zero-argument answer is a *claim*, so
`cr_emit_proc_literal` emitted a zero-parameter Crystal Proc whose body still
read `_1`:

```ruby
p = proc { _1 }        # →  np = ->() { _1 }     (emitted .cr line 1866)
p np.call              # CRuby: nil     crystal build: "use of undefined _1"
```

That is a placeholder that fails later in `crystal build`, exactly what the goal
forbids. `cr_proc_params` now answers `-1` for any other parameters node, and
`cr_emit_proc_literal`'s (pin-unreachable) fallback names the construct instead
of emitting `nil`. Corpus effect: **0 programs** — the manifest is unchanged for
all 9,159, because the single numbered-parameter program is refused earlier.

## Second measurement: what the `casecmp` family needs

All 7 corpus programs whose name mentions `casecmp` are `REFUSED` in the
baseline, and every one of them also calls **`casecmp?`**:

```
test_boxed_symbol_casecmp        + a rescue NoMethodError clause (parked catch rung)
test_casecmp_boxed_recv_block    + a block with optional/rest parameters
test_casecmp_p_binary_bytes      casecmp? x6
test_casecmp_p_fold              casecmp? x11
test_string_casecmp              casecmp? x2
test_string_slice_casecmp_succ   casecmp, casecmp?, Symbol#succ
test_symbol_casecmp              casecmp? x6
```

So `casecmp` alone (which this iteration lands, because it is a plain name-map
gap and its answer is probe-verified) buys **0 PASS**: it shortens each program's
obstacle list to `casecmp?` and nothing more.

Why the fold cannot be borrowed from Crystal:

```
crystal: "ß".downcase       → "ß"      (no folding: Ruby's casecmp? says "ß" ~ "ss")
crystal: "ﬀ".downcase       → "ﬀ"
crystal: Char::CaseMap      → undefined constant; there is no :fold option
ruby:    "ß".casecmp?("ss")  → true
ruby:    "ﬀ".casecmp?("ff")  → true
```

Crystal's `downcase` applies full *case mapping*, never *case folding*, so it
answers the opposite way in both directions for the folds that matter:
`"É"` vs `"é"` is `-1` for Ruby's `casecmp` (its UTF-8 bytes C3 89 vs C3 A9,
`casecmp` folds ASCII only) but `0` after Crystal's `downcase`. The landed
`sp_casecmp_fold` therefore folds `A-Z` by hand — that is Ruby's `casecmp`.

`casecmp?` needs Ruby's full fold (CaseFolding.txt full foldings). Cheapest
unblock: generate the table once with the oracle itself — Ruby has
`String#downcase(:fold)` — for the code points whose fold differs from their
ASCII downcase (~1.4k entries), commit it as a static table, and emit it into a
`uses_casecmp?`-gated prelude block that maps a code point to its folded
sequence before comparing. Expected gain: the 4 programs whose only remaining
reason is `casecmp?` (`test_casecmp_p_binary_bytes`, `test_casecmp_p_fold`,
`test_string_casecmp`, `test_symbol_casecmp`); `string_slice_casecmp_succ` additionally needs `Symbol#succ`
(a named refusal: Crystal cannot create symbols at run time),
`boxed_symbol_casecmp` the parked exception-catch rung and
`casecmp_boxed_recv_block` the parked optional/rest block parameters.

Also measured, and deliberately NOT modelled: Ruby's `String#casecmp` with an
INTEGER argument reads the integer's bits as a string — `"abc".casecmp(1)` is
`1` while `"1".casecmp(1)` is `-1` (CRuby 4.0.9, both probes). There is no
function to reproduce that, so a numeric receiver or a numeric argument keeps
its named refusal; `Comparable`'s `casecmp` for those receivers coerces with
`Integer()` (`1.casecmp("1")` → `0`, `1.casecmp("a")` → `nil`), which the emitter
does not claim either.

## Third measurement: the frontier after this rung is counted, not guessed

Re-ran the obstacle survey over all 9,159 programs (`/tmp/opencode/obstacles.txt`,
per-program reason dumps in `/tmp/opencode/logs/`): 6,834 refused, 2,364 with
exactly one obstacle. The two biggest sole-obstacle buckets are both already
measured and parked:

* **189 programs — "the exception class 'X' has no Crystal equivalent to catch"**.
  Not new work: `cr_exc_declared_class`'s comment records iteration 964's
  measurement (claiming those clauses turned 42 of 201 into wrong answers for 17
  gains). The unblock is the "every builtin raise site raises Ruby's class"
  rung: `.not_nil!` → NoMethodError, a bad store → TypeError, and so on.
* **489 programs — `method 'X' is not in the Crystal subset`**, whose per-name
  split (489 rows, counted from the dumps) is `proc` 57, `method` 44, `Complex`
  35, the `ffi_*`/`native_*` family ~70, `class` 23, `lambda` 23, `b` 23,
  `encoding` 17, `define_method` 12, `include` 11, `alias_method` 8,
  `append_as_bytes` 8, `Integer` 7, `rationalize` 7, `bytesplice` 6, `Array` 6,
  `casecmp?` 6, `casecmp` 5 — each of those names is parked with its own value
  model (Method value, Complex, FFI, class value, Encoding, `define_method`
  scope, the mutable-String handle, the 64-bit promote family).

One lead worth the next look: **91 programs mention the `Enumerator` constant
and 15 are refused for it alone** (`cr_missing_const` still lists
`{"Enumerator", NULL, "Crystal has no Enumerator"}` while iterations 800/882/920
emit `Enumerator.new` and reopen `class Enumerator(T)`). Reading the five whose
reason count is one shows why it is not a name-map fix either: they build a
generator (`Enumerator.new { |y| y << 10; … }`) and then drive it with
`#next`/`#with_index`/`#include?`/`#first(n)`, which needs the fiber-backed
generator model, not a constant rename.

## Conclusion

* The assigned item is dead at 1 program / 0 PASS, recorded above.
* Landed: the numbered-parameter **named refusal** (a build-error placeholder is
  gone) and Ruby's ASCII-fold `casecmp` for a String/Symbol/poly receiver
  with a string argument.
* The emission manifest is unchanged for every one of the 9,159 programs (gate
  green: `2,332 emitted / 6,827 refused`), so no PASS, DIFF or BUILDFAIL moves:
  HEAD stays at **2,220 PASS / DIFF 27 / EXITDIFF 2 / BUILDFAIL 83 / REFUSED
  6,827**.
* Next: the `casecmp?` fold table (4 programs measured), or the `Enumerator`
  constant with the generator model.
