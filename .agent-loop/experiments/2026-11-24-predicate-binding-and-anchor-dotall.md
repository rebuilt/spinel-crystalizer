# 2026-11-24 — a parenthesised binding in a control predicate (iteration 53, phase n84)

## Census first (the item was a table of names, and the names were wrong)

Iteration 51's note listed the ten leftover `LocalVariableWriteNode` programs
under names that do not exist in the corpus (`test_if_branch_binding_and_chain`,
`test_safe_nav_ivar_op_assign_binding`, …). The real census is the emitter's own
obstacle sets, so the whole corpus was re-emitted with `SPINEL_CRYSTAL_WHYS=1`
(9,159 logs, one per program) and aggregated by the DISTINCT reason set per
program: 2,143 programs have exactly one obstacle, 10 of them `LocalVariableWriteNode`:

| program | the binding's position | taken? |
|---|---|---|
| `match_poly_user_class` | `if (m = t.match(/\A(\d+)/))` | yes — PASS |
| `regexp_capture_ivar_hash` | `if (m = line.match(/^(\w+) (.+)$/))` | yes — PASS |
| `regexp_gsub_zero_width` | same shape | yes — PASS |
| `regexp_line_anchors` | same shape | yes — PASS |
| `exception_cause_safe_nav_message` | `(c = self.cause) ? c.message : nil` | yes — PASS |
| `array_new_block_strbuf_local` | `if (l = ...)` (also clears a second `<<` why) | yes — PASS |
| `argf_line_with_nul` | `while (l = ARGF.gets)` | no — emitted `while ((l = ARGF.gets().not_nil!))`, NilAssertionError |
| `if_arm_boxes_nullable_number` | `(v = @cells[addr]) && v / 2.0` | no — builds, output truncates at the boxed if arm |
| `cached_element_literal_eq` | `n1 = n2 = n3 = n4 = 0` (no parentheses) | no — nil-extension/gap model |
| `float_range_index_order` | `(say(0.5)..(k = 3.5))` | no — Range endpoint |

So iteration 51's "seven predicate bindings parked on the nil-extension WRITE
model" was wrong for four of them: the `if (m = ...)` group's blocker is the
shape gate alone, and it is emitter-side.

## Experiment 1 — is the shape legal Crystal?

The value-position arm already emits `(name = value)`; its gate allowed only a
call argument and a parenthesised wrapper standing as a statement/wider-assign
value. Crystal reads `if ((m = s.match(re)))` exactly as Ruby does — the
assignment is an expression, and the local it declares is in scope in the body
and after. Probe: `(c = nil) ? 1 : 2` compiles and answers 2.

Widening the gate to `IfNode` (which covers `if`, `elsif` and the ternary —
`unless` is `UnlessNode` and stays refused, unmeasured) emits all six of the
first table. Measured with the corpus harness, gate alone: **2 PASS, 3 DIFF,
1 EXITDIFF** — the three DIFFs one line each:

    -"Times"        +"Times\n"

## Experiment 2 — where the newline came from (a latent divergence)

The emitted pattern was `/^(\w+) (.+)$/m`. Iteration 609 appends Crystal's `m`
because PCRE2's `^`/`$` are STRING anchors, and its comment claims "its `m`
touches only those two". That is true of PCRE2 and false of Crystal, whose flag
letters are Ruby's — `/m` is DOTALL (and sets MULTILINE with it). Probe:

    "FontName Times\n".match(/^(\w+) (.+)$/)[2]      # ruby:  "Times"
    ... .match(/^(\w+) (.+)$/).not_nil![2]           # crystal: "Times\n"
    "a\nb".match(/^b/).nil?                          # ruby: false  crystal: true

so Ruby's answer needs MULTILINE **on** and DOTALL **off**. PCRE2 lets an
embedded setting turn dotall back off; probed over the anchored battery
(`^`/`$` anchors, `gsub(/$/)`, `gsub(/^/)`, `//`, `/b*/`, `/\b/`, `scan(/^\w/)`,
`scan(/^(\w+) (\d+)$/)`): `/(?-s)<pat>/m` answers CRuby's text on every case,
and `(?-s)` must sit at the start of the pattern, where Crystal's `/m` has
already set both bits.

Landing that with the gate (an anchored literal without Ruby's own `/m` gets the
prefix) turned all three DIFFs into PASS.

## Blast radius and result

Manifest delta is exactly 16 rows: 6 new emissions (the six programs above, all
REFUSED in the baseline) and 9 hash changes, every one an emitted program with an
anchored literal (`case_when_regex`, `crystal_regex_literal`, `issue_2896`,
`regex_const_freeze`, `regexp_alternation_priority`,
`regexp_non_ascii_first_byte`, `regexp_pike_capture_and_bol`, `regexp_threeq`,
`string_bang_sub_nil_contract`). All 15 programs were run through the corpus
harness: **15 PASS**, the 9 baselined PASSes hold, the 6 refusals become PASS.
Expected HEAD: **2,253 PASS / DIFF 32 / EXITDIFF 2 / BUILDFAIL 92 / REFUSED
6,780** (manifest: 9,159 programs, 2,379 emitted, 6,780 refused).

Two shapes were measured and left refused, with their own next seam named in the
code comment: `&&`/`||` operands (`if_arm_boxes_nullable_number` — the boxed if
arm the program is about) and `while`/`until` conditions
(`argf_line_with_nul` — the nil-use analysis asserts `.not_nil!` on the
predicate's read). `cached_element_literal_eq`'s blocker is the unparenthesised
multi-target `n1 = n2 = n3 = n4 = 0` beside the gap model, and
`float_range_index_order`'s is the Range-endpoint position: both stay refused.

## Note on the census method

`cat logs/*.log | awk -f agg.awk` does NOT key per program — cat is one stream,
so `FNR==1` fires once. Pass the log files to awk directly. `scripts/crystal_obstacle_survey.sh`
already does that; my throwaway wrapper did not.
