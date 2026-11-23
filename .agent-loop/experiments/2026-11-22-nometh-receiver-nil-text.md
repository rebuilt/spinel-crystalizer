# 2026-11-22 — the `for nil` receiver text in the NoMethodError the emitter raises (item 1)

## Question (from STATE `## NEXT`, phase n46)

Where the emitter guards a call site and raises Ruby's `NoMethodError` itself, does
the message render CRuby's receiver text? CRuby 4.0.9 prints the receiver of a
`NoMethodError` BY VALUE for `nil`/`true`/`false` and `an instance of <Class>` for
everything else:

```
undefined method 'tr' for nil
undefined method 'tr' for true
undefined method 'tr' for false
undefined method 'tr' for an instance of Integer
undefined method 'tr' for an instance of Float
undefined method 'tr' for an instance of String
undefined method 'tr' for class Integer          # a class value
undefined method 'tr' for module Comparable      # a module value
```
(`/tmp/opencode/rb_txt.rb`, `/tmp/opencode/rb_txt2.rb`; the same table the
2026-11-20 note `2026-11-20-nometh-receiver-name.md` measured.)

The helper that spells that, `sp_nmethod_recv_name`, already exists (gated prelude
block `CR_RECV_NAME_DEF`, requested by `uses_nmethod_recv_name` /
`cr_prelude_puts_recv_name`), and ~35 raise sites already use it. This note measures
(a) whether the text is reachable at all, and (b) which raise sites still spell the
class unconditionally.

## Experiment 1 — is the text observable on stdout? (hypothesis: no)

`rescue NoMethodError` is a named refusal (n44's claim), and the corpus oracle compares
stdout + exit status only (`scripts/crystal_corpus.sh`: `stderr` only with
`CHECK_STDERR=1`), so an uncaught raise's text is invisible.

`rescue Exception => e` is NOT refused, and it catches the emitter's
`class NoMethodError < NameError < Exception`:

```ruby
slots = { "n" => nil, "b" => true }
begin; puts slots["n"].ljust(4); rescue Exception => e; puts "#{e.class}: #{e.message}"; end
begin; puts slots["b"].tr("a", "b"); rescue Exception => e; puts "#{e.class}: #{e.message}"; end
```

| | output |
|---|---|
| CRuby 4.0.9 | `NoMethodError: undefined method 'ljust' for nil` / `NoMethodError: undefined method 'tr' for true` |
| emitted binary (HEAD) | `NoMethodError: undefined method 'ljust' for an instance of NilClass` / `NoMethodError: undefined method 'tr' for true` |

**H1 is REFUTED: the divergence IS observable** (through `rescue Exception`, and
through `rescue NoMethodError` the moment n44's claim lands). No corpus program does it
today: the 20 `test/*.rb` that use `rescue Exception` do not print such a message, and
grepping every `.diff` of the adopted run for `for nil|an instance of|for true|for :`
hits exactly one program (`test_hoisted_arg_keeps_nil`, whose real divergence is the
`Index out of bounds` read n45 folded). So the expected PASS gain of this rung is ZERO:
it is a latent-divergence closure, not a DIFF fix — the handoff's "cheapest DIFF on the
board" is stale.

## Experiment 2 — which raise sites still spell the class unconditionally?

`grep -n "for an instance of" src/codegen_crystal.c` gives 84 sites. Most are inside a
Crystal arm whose type already fixes the class (`when String`-only overloads,
`for an instance of String`, `... Integer`), which is CRuby's answer there. **25 sites
render a receiver variable's class** and are wrong for a `nil`, `true` or `false`
member of the union reaching that arm; one of them
(`sp_ljust_s`/`sp_rjust_s`/`sp_center_s`, the pad catch-all) is witness 1 above, and
one (`sp_dig`'s `default` arm, `__spdg.class.to_s`) additionally renders CRYSTAL's
class name (`Int64`, `SpStr`) where Ruby names the Ruby class.

Corpus reachability, measured over the adopted run's 2,329 emitted programs: 159 emit a
`for an instance of` text built from `sp_ruby_class_name`, i.e. the manifest delta of
converting them is at most those 159 (plus the helper def in the ones that lack it).

## Experiment 3 — the boxed member

`sp_nmethod_recv_name` tests `x.nil?` and `x.is_a?(Bool)`, so a BOXED nil (`SpValue`
carrying `nil`, which is what a poly slot holds — witness 1's `slots["n"]` reaches the
pad helper through its `s : SpValue` overload, which recurses on `.raw`) is fine at
THAT site, but a site that passes the box itself renders `an instance of SpValue`.
`sp_conv_name`, the sibling helper for conversion failures, already recurses through
`when SpValue then sp_conv_name(v.raw)`; the receiver-name helper takes the same arm.

## Conclusion / design

1. `sp_nmethod_recv_name` becomes a `case` mirroring `sp_conv_name`: `Nil` → `nil`,
   `Bool` → `true`/`false`, `SpValue` → recurse on `.raw`, else `an instance of
   #{sp_ruby_class_name(x)}`.
2. Every raise site that renders a RECEIVER VARIABLE's name goes through the helper,
   each requesting the definition through the existing gated mechanism
   (`cr_prelude_puts_recv_name` for a gated prelude block, `uses_nmethod_recv_name`
   for an inline site — the prelude is assembled after the classes and the top-level
   statements, so an inline site's flag is seen).
3. Pinned in the difference ledger with a new `expect_agree` case (a `rescue Exception`
   print of nil / true / false / boxed Integer / String), because no corpus program
   reaches the text and the ledger is where a latent closure gets its regression net.
4. No arm is added to the unconditional prelude. The delta estimate above (159 programs,
   counted from raise texts that spelled the class inline) is a LOWER bound: the helper
   travels with every gated block that uses it, so the real delta is measured below.

## Result (measured after the change)

* **Helper.** `CR_RECV_NAME_DEF` is now the `case` mirroring `sp_conv_name`: `Nil` ->
  `nil`, `Bool` -> `true`/`false`, `SpValue` -> recurse on `.raw`, else `an instance of
  #{sp_ruby_class_name(x)}`. Probes: `[1,"a",nil,true][2].ljust(2)` and `w = [...][3];
  w.tr` answer `undefined method 'ljust' for nil` / `... 'tr' for true` byte-identical to
  CRuby; `"x".ljust(n)` (a definite String receiver, a nil width) answers `for nil`.
* **Sites.** The emitter now spells `for #{sp_nmethod_recv_name(...)}` at 72 raise sites
  (40 before this change): 32 by one text sweep, and individually the three
  `" + sp_ruby_class_name(v)` concatenation forms (the exception-own zero-argument
  dispatch, `Hash#default` on a non-Hash, `Range#exclude_end?`), the
  `sp_nomethod_union` def (its explicit `if v.nil?` arm became redundant and is gone),
  and `sp_to_f_any`'s catch-all, which rendered `for an instance of #{sp_conv_name(x)}`
  -- CRuby's text for a nil receiver is `for nil`, so that was a real (latent)
  divergence, not a style one. ONE site is left as it was on purpose:
  `private method '%s' called for an instance of ...`, because CRuby renders the
  receiver's INSPECT (`#<Foo:0x...>`) for an object and `Foo:Class` for a class there --
  a different phrasing that needs its own measurement.
* **Wiring.** 16 gated prelude blocks that emit the text were switched from
  `if (g.uses_X) buf_puts(&b, TEXT)` to the existing
  `cr_prelude_puts_recv_name(&g, &b, g.uses_X, TEXT)` idiom, 5 brace-bodied blocks got a
  direct `cr_prelude_recv_name_def(&g, &b)` (openstruct, mut-prepend, the two
  `sp_aref_any` blocks, flock), the conversion block one too (it already emitted
  `sp_conv_name`), and 3 inline raise sites set `uses_nmethod_recv_name`.
* **Audit that mattered.** All 9,159 programs were re-emitted and every one that USES the
  helper was checked to DEFINE it: the first wiring pass missed the `uses_ary_set_ops`
  block and 11 programs would have failed to build (`undefined method
  'sp_nmethod_recv_name'`) -- caught here, not by the corpus. After the fix: **391
  users, 391 definitions, 0 missing**.
* **Manifest.** `crystal_emission_manifest.sh check` named **exactly 391 CHANGED
  programs, 0 NEW-EMIT, 0 NOW-REFUSED, 0 MISSING**; totals unchanged at 2,329 emitted /
  6,830 refused. The manifest was regenerated and the diff reviewed: 391 rows, all hash
  changes.
* **Behaviour.** All 391 delta programs ran through `crystal_corpus.sh` (12 jobs): **355
  PASS / 2 DIFF / 34 BUILDFAIL**. Against `test/crystal_corpus_baseline.txt` there are
  exactly 8 transitions and all are BUILDFAIL->PASS (`test_issue_3159`,
  `test_issue_3233`, `test_kernel_rational_string_zerodenom`,
  `test_poly_rational_arithmetic`, `test_rational_div_family`, `test_rational_step`,
  `test_rational_to_i_from_sum`, `test_typed_array_include_reopened_eq`) -- rebuilding the
  PRE-change compiler and re-running those 8 gives PASS for all 8, so they are
  **uncredited earlier work, not this change**, and this rung's own gain is 0 PASS with
  **0 PASS regressions and 0 new DIFFs**, exactly the latent-closure profile predicted.
  Those 8 are the driver's next delta run's confirmation that HEAD is above the adopted
  2,189.
* **Ledger.** New `expect_agree "nometh_receiver_value_rendering"` case pins the nil and
  true answers through `rescue Exception` plus the two needles (the def, and the pad
  arm's use). Gate green: `agree=131 refuse=17 diverge=0`.
* **Still open in this family.** A CLASS or MODULE receiver -- CRuby writes `for class
  Integer` / `for module Comparable`, the helper answers `an instance of Integer` (the
  table above); and the `private method` phrasing. Both are measured, neither is
  reachable by a corpus program today.
