# 2026-11-02 — `<=>` with a nil/boxed operand: Ruby's Integer-or-nil (+4 PASS, 4 exposures)

Iteration 496. Frontier: the survey's biggest cheap-looking sole-obstacle bucket
after the parked representation rungs — "Crystal's Nil has no <=>, and a boxed
operand has no Int-returning <=" (15 programs, sole obstacle).

## Measured

The emitter refused EVERY `<=>` with a nil or boxed (poly) operand, because
Crystal's `Nil` has no `<=>` and a boxed value has no Int-returning one. Ruby's
rules: `nil <=> nil` is **0**, `nil <=> x` and `x <=> nil` are **nil**, and any
incomparable pair is **nil** (`<=>` never raises). A gated
`sp_cmp_nil_any(x, y) : Int32?` now answers exactly that: 0 for two nils, nil
when either is nil, otherwise `sp_cmp_any`'s answer or nil where that would
raise. Its operands are emitted nil-tolerantly (a nilable local otherwise
asserts, and `nil <=> nil` is the very case that must answer 0).

## The trap: the comparator position

A first cut emitted the helper everywhere. Two programs then DIFFed:

- `test_nil_spaceship_variable` — fixed by the nil-tolerant operand emission.
- `test_string_sort_block_param_handle` — `[s, q].sort { |a, b| a << "!"; a <=> b }`
  produced `"abc"` / `["abc", "q!"]` where CRuby gives `"abc!"` / `["abc!", "q"]`:
  a comparator that MUTATES an element observes CRuby's own comparison ORDER,
  which Crystal's sort algorithm does not reproduce. That is a sort-order
  divergence (not a `<=>` bug), and a new DIFF is not landable, so a `<=>`
  inside a `sort`/`sort!`/`sort_by`/`min`/`max`/`min_by`/`max_by`/`minmax` block
  keeps its named refusal (the block is found through the parent map).

## Result

Manifest delta is 8 programs: **4 REFUSED→PASS**
(`test_issue_3311_time_poly_compare`, `test_nil_spaceship_variable`,
`test_spaceship_incomparable_nil`,
`test_yield_receiver_spaceship_site_kinds`) and 4 REFUSED→BUILDFAIL exposures,
each an independent later seam recorded as debt:
`test_array_spaceship` (a user `<=>` whose parameter is an Int beside a String),
`test_boxed_reopened_spaceship` (`undefined constant Integer` in a user class),
`test_string_cmp_object_operand` (`String#<=>` with a user object) and
`test_time_cmp_nilable_operand` (`sp_box` has no Time overload). The 13-program
subset reports 4 PASS, 4 BUILDFAIL, 5 still REFUSED, no DIFF.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
exactly those 8 rows, DIFF inventory unchanged, ledger agree=107 refuse=19
diverge=2).

Expected at HEAD: **PASS 1,446**, DIFF **90**, BUILDFAIL **319**, REFUSED
**7,302**.
