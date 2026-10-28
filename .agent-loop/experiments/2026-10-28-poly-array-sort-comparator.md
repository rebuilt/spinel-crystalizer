# 2026-10-28 — sorting a poly array: Ruby's comparator, and two measured reversals

## Item

M3's tail after iteration 175: the largest first-error cluster at HEAD was
`expected argument #1 to 'IntN#>' to be IntN or Number, not (IntN | String)`
(4 occurrences over 2 programs) — sorting/comparing a heterogeneous array.

## Hypothesis

Sorting a heterogeneous `Array(Int64 | String)` cannot compile in Crystal
(`<=>` has no single definition for the union), while Ruby compares the values
and raises `ArgumentError` ("comparison of Integer with String failed") when two
are incomparable. One comparator answers both:

```crystal
def sp_cmp_any(x, y) : Int32
  if x.is_a?(String) && y.is_a?(String)
    return x <=> y
  elsif x.is_a?(Symbol) && y.is_a?(Symbol)
    return x <=> y
  elsif (x.is_a?(Int) || x.is_a?(Float)) && (y.is_a?(Int) || y.is_a?(Float))
    xi = x.is_a?(Int) ? x.to_i64 : x.to_f64
    yi = y.is_a?(Int) ? y.to_i64 : y.to_f64
    return xi <=> yi if xi.is_a?(Int64) && yi.is_a?(Int64)
    r = xi.to_f64 <=> yi.to_f64
    return r unless r.nil?
  end
  raise ArgumentError.new("comparison of #{sp_ruby_class_name(x)} with #{sp_ruby_class_name(y)} failed")
end
```

A probe confirmed the semantics (mixed Int/Float sorts, Int-vs-String raises,
Symbol/String arms). The trigger was measured with a debug print: the analyzer
reports these receivers as `poly_array` (a homogeneous `int_array` sort keeps
its plain emission).

## What was measured and reverted

1. **min/max routed unconditionally** (`.sort { … }.first?/.last?`) broke two
   baselined-PASS programs (`array_sample_min_max_mutates_element`,
   `bundle_misc_c_23`): Ruby's nil-for-empty answer makes the result nilable and
   their use sites are concrete (`undefined method '<<' for Nil`). Reverted.
2. **min/max with a non-nilable `.first`/`.last`** turned four PASS programs
   into DIFF (`array_sample_min_max_mutates_element`, `bundle_misc_c_23`,
   `empty_array_pop_shift_minmax_nil`, `typed_array_empty_returns_nil`): the
   empty answer raises instead of answering nil. Reverted.

The sound compromise, which is what landed: **a DISCARDED min/max**
(`g->cur_ctx.value == 0`, i.e. a statement whose value nobody uses) routes
through the comparator with the nilable end, because the only observable effect
there is Ruby's `ArgumentError`; a **used** min/max keeps its old emission.
`sort`/`sort!` always route (their result keeps the array type, so no use site
changes).

## Result

`test_sort_mixed_type_raises` (sort, sort!, min, max over `[1, "x", 2]`, with
the rescued `ArgumentError` lines) **PASSes** — it was BUILDFAIL.

Measured over the 320-program BUILDFAIL list: **2 PASS / 0 DIFF / 6 REFUSED /
312 BUILDFAIL** (the other PASS is `test_hash_update_multi_arg`). The affected
PASS set was checked program by program: the four programs whose emission the
earlier variants had touched all still PASS, and `test_dir_handle_objects`
stays DIFF as the baseline records it. No baselined-PASS program is refused or
newly DIFF.

Manifest diff: exactly **5** programs — `test_sort_mixed_type_raises` (now
PASS), `test_dir_handle_objects` (DIFF, text only), and three BUILDFAILs whose
poly sort now emits the comparator (`test_issue_3081`,
`test_issue_3227_container`, `test_poly_dispatch_hash_param_variant`).

Expected adopted-relative counts: **PASS 1,014**, DIFF 71, BUILDFAIL 317,
REFUSED 6,536.

The other program in the cluster, `test_array_sort_by_schwartzian`, is NOT this
seam: it fails inside its own `def <=>(other)` where `other` is a widened
`(Int64 | String)` parameter (`self > other`) — a nounion-parameter rung, not
the sort call.
