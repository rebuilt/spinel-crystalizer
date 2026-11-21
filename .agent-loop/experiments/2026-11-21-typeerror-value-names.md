# 2026-11-21 — the TypeError family names its value the way Ruby does (phase n22)

Item: STATE `## NEXT` frontier (1) — "the same repair for the TypeError family".
The `NoMethodError` family was closed at n20/n21 through `sp_nmethod_recv_name`;
the conversion failures (`no implicit conversion of X into Y`, `can't convert X
into time interval`, `wrong element type X at i`) still interpolate Crystal's
`#{v.class}` / `#{v.class.to_s}` / `#{v.class.name}` for the ARGUMENT, so a
boxed or generic value answers Crystal's spelling where CRuby 4.0.9 answers
Ruby's (`Int64` for `Integer`, `Array(Int64)` for `Array`, `SpStr` for `String`).

## Hypothesis

Every conversion-failure message goes wrong for a value whose Crystal name is
not Ruby's, and one shared value-name helper (nil/true/false answer their
literal, a boxed value names what it carries, every other kind its Ruby class —
the rule the already-shared `sp_conv_name` encodes) fixes them all. A mutable
`SpStr` must answer `String`, which `sp_ruby_class_name` does NOT do today.

## Discriminating programs (before state; `bin/spinel` at HEAD 9cd1441b8)

Probes in `/tmp/opencode/exp-typeerror`, each built `--release` and run against
CRuby 4.0.9 (the corpus oracle). A bare `rescue => e` is used, because
`rescue TypeError => e` is REFUSED (the parked exception-catch-mapping bucket).

| prog | shape (the site) | CRuby 4.0.9 | Spinel at HEAD |
|---|---|---|---|
| p1.b | `s += x`, x a `String \| Array(Int64)` (`sp_str_plus` catch-all) | `no implicit conversion of Array into String` | `no implicit conversion of Array(Int64) into String` |
| p4.b | `File.join(["a", 1])` (`sp_file_join_add` catch-all) | `no implicit conversion of Integer into String` | `no implicit conversion of Int64 into String` |
| p6 | `File.join(["a", String.new("b")])` (`sp_file_join_add`, SpStr part) | `a/b` | **raises** `no implicit conversion of SpStr into String` |
| p7 | `exit [1,2]` (`sp_exit_status` else arm) | `no implicit conversion of Array into Integer` | `no implicit conversion of Array(Int64) into Integer` |
| p8 | `[[1, 2], {"a" => 1}].to_h` (`sp_to_h_class` else arm) | `wrong element type Hash at 1 (expected array)` | `wrong element type Hash(String, Int64) at 1 (expected array)` |
| p9 | `sleep [1]` and `[1,2,3][[1]]` (`sp_sleep`, `sp_to_int_arg`) | `can't convert Array into time interval` / `no implicit conversion of Array into Integer` | both answer `Array(Int64)` |
| p2 | `sleep <union>` and NOTHING else that declares TypeError | runs | **BUILDFAIL** `undefined constant TypeError` at `sp_sleep`'s catch-all |

So: six message sites render Crystal's class, one builtin (`File.join`) refuses
a value Ruby accepts, and one gated block (`sp_sleep`) raises a class it never
declares. p2 is a build error, not just a message.

Unrelated finding, recorded as debt and NOT fixed here: `"abc".count(<union>)`
BUILDFAILs with `no overload matches 'Char#in_set?' with type (Array(Int64) |
String | Nil)` — `sp_count_x_any`'s String arm hands any value to Crystal's
`String#count`, which reads a character set. That is its own family.

## Why the repair is not gated like n21's

`sp_ruby_class_name` is emitted inside the UNCONDITIONAL prelude (the
`SpClassName` block), so any edit to its text re-emits all 2,308 emitted
programs. n21's census method (count the sites inside `if (g.uses_*)` blocks
before editing) says the same thing here: the message SITES are all gated, but
the helper they would call is not, and gating it is not a one-step edit — its
first user is inside `CR_RUNTIME` (`sp_box_send`'s `<<` arm), so the def cannot
simply move, and a `uses_*` pre-pass cannot know which gated helper a program
will emit because that is decided during emission. Gating is therefore its own
item (recorded in `## NEXT`); this step lands the correctness. The driver's
next corpus leg is a FULL run anyway (the measurement is overdue), so the
whole-corpus delta costs no extra run.

`sp_conv_name` IS moved out of the int/float-conversion block into a
travels-with-its-first-user def (`cr_prelude_conv_name_def`, guarded by
`conv_name_emitted`), the shape `cr_prelude_recv_name_def` uses, because the
conversion-failure sites sit in six different gated blocks. Its `when SpStr`
arm goes with the move: after this step the fact "a mutable String is a String"
lives in `sp_ruby_class_name`, the one place that renders a value's Ruby class.

## Result after the change

Seven sites repaired, plus the move and the `SpStr` arm:

| site | before | after |
| --- | --- | --- |
| `sp_exit_status` | hand-written per-kind `case`, `v.class` | `sp_conv_name(v)` |
| `sp_str_plus` fallback | `#{v.class}` | `sp_conv_name(v)` |
| `sp_sleep` fallback | `#{secs.class}`, and NO `class TypeError` (a lone `sleep <union>` was `undefined constant TypeError`) | `sp_conv_name(secs)` + the declaration |
| `sp_to_int_arg`, `sp_slice_bang_int` | `#{k.class}`/`#{k.class}#to_int gives #{v.class}` + a `Bool` ternary | `sp_ruby_class_name` for the two class slots of the `to_int` message (CRuby names the CLASS there), `sp_conv_name` for the value |
| `sp_to_h_class` fallback | `e.class.name` | `sp_ruby_class_name(e)` — and its `NilClass`/`TrueClass` arms STAY: `[[1,2],nil].to_h` is `wrong element type NilClass at 1`, so `to_h` is not the value rule |
| `sp_file_join_add` | `#{p.class}`, no `SpStr` overload | `sp_conv_name(p)` + `p : SpStr` overload → `a/b` |
| `String#count` arm | local `sp_count_arg_name` → `an instance of X` | deleted, `sp_conv_name(v)` |

Probes (each `bin/spinel --target crystal` → `crystal build --release` → diff
against CRuby 4.0.9): `p1.b` `no implicit conversion of Array into String`,
`p2.b` `can't convert Array into time interval`, `p4.b` `... Integer into
String`, `p6` `a/b` (the wrong-answer fix), `p7` `no implicit conversion of
Array into Integer`, `p8` `wrong element type Hash at 1 (expected array)`,
`p9` the `sleep`+`slice!` pair — SEVEN byte-identical. Two probes still stop
after the message they were testing, at unrelated seams recorded as debt:

* `[1,2,3][C.new()]?` where `C#to_int` exists — Crystal's `Array#[]?` rejects
  the argument at compile time (`expected argument #1 to 'Array(Int64)#[]?' to
  be Int or Range`), so no message runs: the `[]` index-coercion arm is its own
  item.
* `"abc".count(<union>)` — `no overload matches 'Char#in_set?' with type
  (Array(Int64) | String | Nil)` inside Crystal's own `String#count`; the poly
  `count` dispatch needs a SpStr/String arm of its own (carried since n21).

Bookkeeping: `sp_ruby_class_name` is unconditional, so the manifest delta is
every emitted program — 2,308 rows of 2,308, `refused` unchanged at 6,851 (no
program changed its emit/refuse status). The duplicate-def hazard the move
creates was checked directly: across the 388 emitted programs of the validation
subset, `def sp_conv_name` appears 0 or 1 times (never twice) and
`def sp_ruby_class_name` exactly once.

Validation subset (388 programs: every emitted program whose CRuby answer names
an error phrase or a core class, plus every program mentioning a mutable-String
shape or a conversion method — `File.join`/`sleep`/`to_h`/`count`/`slice!`/
`Integer()`/`Array(`/`to_int`): **362 PASS / 20 BUILDFAIL / 4 DIFF / 2
EXITDIFF**, and status-for-status identical to HEAD — NO regression, NO new
DIFF. Its two `BUILDFAIL -> PASS` rows are `test_string_global_handle_param`
(n17) and `test_invalid_utf8_split_one_and_setbyte` (n19), whose baseline rows
predate those gains, so they are the already-credited steps, not this change.

Gate green: build ok, refusal gate PASS, manifest PASS (9,159 / 2,308 emitted /
6,851 refused), inventory clean at 34 rows, difference ledger
`PASS (agree=129 refuse=16 diverge=0)`. PASS count unchanged at **2,168**, as
predicted: every corpus program that PRINTS one of these messages is inside a
program that stops on a residual refusal (224 `.expected` files carry a
conversion message; 215 of them are refused, 8 PASS and all re-run in the
subset).
