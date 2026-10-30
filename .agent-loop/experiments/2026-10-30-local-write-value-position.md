# Local assignment in value position (iteration 274)

## Hypothesis

The `LocalVariableWriteNode` refusal (19 sole-obstacle programs, 148 programs
whose why-set contains it) is the expression fallback: `cr_emit_stmt` owns local
assignments, but `cr_emit_expr` has no case for one. Ruby's answer is the
assigned value, so `(name = value)` should translate the construct.

## Experiments

### Broad arm (measured, narrowed)

Every `LocalVariableWriteNode` in expression position emitted as
`(name = value)`. Targeted run over the 29 programs whose FIRST obstacle is this
kind:

```
REFUSED -> PASS       array_new_block_discarded_if
REFUSED -> PASS       implicit_reader_push_user_shift
REFUSED -> PASS       lvar_reassigned_in_operand
REFUSED -> PASS       match_poly_user_class
REFUSED -> DIFF       cached_element_literal_eq
REFUSED -> DIFF       if_arm_boxes_nullable_number
REFUSED -> DIFF       regexp_capture_ivar_hash
REFUSED -> DIFF       regexp_gsub_zero_width
REFUSED -> DIFF       regexp_line_anchors
REFUSED -> EXITDIFF   argf_line_with_nul
REFUSED -> BUILDFAIL  (9 programs)
```

The arm itself is correct; the five DIFFs and the EXITDIFF are unrelated gaps
(array-gap nil extension, poly-ivar boxing, Regexp matching, ARGF) that the
refusal had hidden. Landing them would need five inventory rows before the full
run that could adopt them, and the ratio (4 PASS / 6 new visible divergences)
was poor.

### Narrow arm (landed)

The parent shape was measured (parent map + Prism type strings):

| program | parent chain | outcome |
|---|---|---|
| `implicit_reader_push_user_shift` | ArgumentsNode | PASS |
| `lvar_reassigned_in_operand` | StatementsNode -> ParenthesesNode -> (none) | PASS |
| `array_new_block_discarded_if` | StatementsNode -> ParenthesesNode -> StatementsNode | PASS |
| `match_poly_user_class`, the three `regexp_*` | ... -> IfNode predicate | excluded |
| `if_arm_boxes_nullable_number` | ... -> AndNode | excluded |
| `argf_line_with_nul` | ... -> WhileNode | excluded |
| `cached_element_literal_eq` | LocalVariableWriteNode (chain) | excluded |
| `tap_then_*`, `safe_nav_*` | ... -> CallNode | excluded |
| `string_global_*` | ... -> GlobalVariableWriteNode | excluded |

Claim only a call ARGUMENT, or a parenthesised assignment whose enclosing
container is a statement sequence (or absent). Measured over all 148 programs
whose why-set names the kind:

```
REFUSED -> PASS       array_new_block_discarded_if
REFUSED -> PASS       implicit_reader_push_user_shift
REFUSED -> PASS       lvar_reassigned_in_operand
REFUSED -> BUILDFAIL  bundle_classd_51
REFUSED -> BUILDFAIL  issue_3303_paren_write_poly_shift
REFUSED -> BUILDFAIL  string_concat_chain_long
```

No new DIFF or EXITDIFF; no baselined PASS can be affected (every program that
contains this node was already REFUSED, since an unsupported node refuses the
whole program). The three BUILDFAILs stop on unrelated next errors
(`SpStr#concat` with two arguments, a `Nil` receiver, a classd arithmetic).

## Conclusion

Landed the narrow arm. Expected at HEAD: **PASS 1,147**, DIFF 57, BUILDFAIL 316,
REFUSED 6,417. The manifest delta is exactly the six measured programs; the gate
is green.
