# Frontier re-survey at HEAD `eec2ba6d8` (2026-12-06, n306 turn)

Fresh data for the next turn, so it does not have to re-run the 10-minute survey.
Built from `SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal <prog> -S` over all
9,159 corpus programs with HEAD's binary; the 9,159 per-program logs are in
`/tmp/exp/n306/whys_all/` (rebuild with the same command if `/tmp` is gone).

## Correction to `crystal_obstacle_survey.sh`'s "sole" column

`scripts/crystal_obstacle_survey.sh` masks the name inside a reason (`method 'X'
is not in the Crystal subset`, `the exception class 'X' …`) and then counts a
program as "sole" when all its distinct reasons normalise to one family. That
merges unrelated methods into one bucket, so the survey's `only` numbers for the
two name-carrying buckets are **upper bounds that overstate a single fix**:

| bucket | survey `only` | honest, per exact name |
| --- | --- | --- |
| exception class has no Crystal equivalent **to catch** | 220 | **133** (77 `NoMethodError`, 38 `TypeError`, 11 `NameError`, 7 `RangeError`) — and that family is PARKED, measured six times, `.agent-loop/BLOCKERS.md` row `2026-11-23` |
| `method 'X' is not in the Crystal subset` + `… not available on this receiver` | 454 + 38 | the per-name table below |

## Sole-obstacle, per exact method name (the honest frontier)

Programs whose ONLY obstacle is that one reason, at HEAD:

| count | reason | status |
| --- | --- | --- |
| 56 | `<<` on an immutable String (mutable-String model) | parked (n287 note, iteration 484's three dead ends) |
| 34 | `proc` | open — phase 30 claimed `-> {}`/`lambda {}`, `proc {}` was left refused |
| 28 | `Complex` | open but a value model (no `Complex` emitted type) |
| 25 | `class` | parked with the class-value model (iteration 743: 23 moved, 7 regressions) |
| 19 | `method` | parked with the Method value model (iteration 682) |
| 18 | `ffi_func` | `packages/ffi` internals — out of the subset by design |
| **13** | **`frozen?` not available on this receiver** | **open — the item named below** |
| 10 | `define_method` | partly open (iteration 747 did the Struct-block form) |
| 9 | `Thread#join` with an argument | Thread/Fiber are outside the subset |
| 8 | `localtime` (Ruby mutates the receiver; Crystal's Time is immutable) | open, needs a mutable Time or a rewrite |
| 8 | `freeze` not available on this receiver | the frozen model's remaining receivers |
| 7 | `to_sym` from a run-time String | open, needs a dynamic Symbol |
| 7 | `Array#insert` past the end | parked (nil-extension write) |
| 7 | `hash` | open, small |
| 6 | `strftime` directive set differs | open, table work |
| 6 | `respond_to?` on this receiver | the respond_to? census of iterations 41–44 has a whitelist; these receivers are outside it |
| 5 | `Signal.trap`, `GC.stat`, `const_get` on a class, `encoding` | each its own small rung |

## The next item this turn recommends: `frozen?`'s remaining static receivers

Fifteen programs have a `frozen?` as their ONLY obstacle, and the exact refusal
splits three ways — so do not treat them as one arm:

| refusal (exact text) | programs |
| --- | --- |
| `method 'frozen?' is not available on this receiver (Crystal's Object has no such method)` | **13** |
| `a call on a class value ('C001.frozen?'): Crystal has no class objects` | 1 (`test_issue_2953`) — that is the PARKED class-value rung (iteration 743: 7 regressions), not a frozen? arm |
| `frozen? on a boxed value (Crystal has no frozen state to ask about)` | 1 (`test_boxed_encoding_symbol_name`) — the boxed/union model |

The 13, grouped by the receiver the emitter actually has (each line is the
program's own `frozen?` question):

| shape | Ruby's answer | programs |
| --- | --- | --- |
| a builtin String constant: `File::SEPARATOR`, `File::PATH_SEPARATOR`, `File::NULL`, and a local/ternary bound from one | `true` | `test_file_string_consts_frozen` (also `w = ARGV.empty? ? File::SEPARATOR : +"x"; w << "!" unless w.frozen?` — so the union must keep both answers) |
| a String copied out of `ENV`: `ENV[key]`, `ENV.fetch(key)`, `ENV.fetch(key, d)`, `ENV.to_h[key]`, and an `ENV.to_a` pair element | `true` — Ruby duplicates and freezes what it copies out | `test_env_frozen_reads`, `test_env_pair_frozen_reads` |
| a String a method returned or a parameter holds, traced back to a literal or `+"x"` | depends on the provenance: the literal's `fzl` flag (`# frozen_string_literal: true` ⇒ true, `+"x"` ⇒ false) | `test_share_literal_answer_through_calls`, `test_share_literal_return_chain`, `test_share_poly_passthrough_literal`, `test_share_engine_const_arm`, `test_share_strings_fetch_block_key`, `test_class_value_own_name_dispatch`, `test_dispatch_raise_arms_fallback_param` |
| a value with its own rule: `m.string` (the MatchData's subject), `"abc".b` (a fresh ASCII-8BIT copy) | subject's own state / `false` | `test_boxed_matchdata_string`, `test_string_arg_conformance` |
| a `case`-spliced call's published value | follows the branch taken | `test_spliced_tail_case_published_call` |

Land them smallest first — the ENV arm and the File-constant arm are static
answers for a known receiver, the same kind of step as n305 (builtin exception's
frozen bit) and iteration 685 (a literal's `frozen?` from its `fzl` flag), and
together they name three programs outright. The seven-method/parameter row is the
frozen-ness-along-the-shared-handle question: the same family the n306 note's
frozen-container work belongs to, and it needs the `String | SpStr` model to carry
"this value is a literal copy" as well as "this value is the mutable buffer". The
refusal to remove is the `gone[]` entry for those receivers; `SpFrz`
(916/917/n305) is only needed for the RUNTIME cases, not these static ones.

## Also still open, with their exact blockers

* The frozen-container family: 33 programs, 3 sole, each named with its veto in
  `2026-12-06-frozen-container-ruby-order-temps.md`.
* `proc {}` (34 programs): phase 30's `->`/`lambda` claim is the template; Ruby's
  `proc` is the NON-lambda so the lenient-arity rules of iterations 204/207 apply,
  and `Proc#parameters`/`lambda?` must answer accordingly (phase 205's static
  introspection). Expect a real gain but check `lambda?` and `arity` before
  believing a PASS.
