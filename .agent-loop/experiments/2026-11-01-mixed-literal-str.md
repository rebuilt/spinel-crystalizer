# 2026-11-01 — a mixed String/SpStr literal: element size, sort and class (1 PASS)

## Item

`test_issue_3227_container` (shared-mutable strings, phase 3). The program
stores an `+"abc"` handle in `box = [a, "z", 1]` and then reads elements,
sorts a `["b", seed, "a"]` literal, repeats the handle (`seed * 2`) and asks
`box[0].class`. Four seams, all on the same element union:

1. `box[0].length` — the element's emitted type is `SpStr | String | Int64`
   and Crystal's `.length` exists only on some arms.
2. `["b", seed, "a"].sort` — the element type is `SpStr | String`, whose
   `<=>` has no single Crystal overload (the failure lands inside
   `slice/sort.cr`).
3. `seed * 2` — `SpStr` has no `*`.
4. `p box[0].class` — Crystal's class name for the wrapper is `SpStr`; Ruby
   answers `String`.

## Change

- `cr_mixed_literal_elem` (via `cr_array_literal_of`) recognises an element
  read of a heterogeneous array literal, or of a local whose single write is
  one; the `size`/`length` union arm (`sp_len_any`) now fires for it.
- `cr_literal_mixes_str` recognises an array literal that mixes a plain
  `String` element with an `SpStr`-emitted one (`cr_value_is_spstr`); the poly
  array `sort`/`sort!`/discarded `min`/`max` arm now also fires for it and uses
  `sp_cmp_any`. `sp_cmp_any` gained a `String|SpStr` arm comparing `to_s`.
- `String#*` on a definite `SpStr` receiver goes through a gated `sp_str_mul`
  helper (fresh mutable copy; Ruby's `negative argument` message).
- `.class` in render position on a value that may be an `SpStr`
  (`cr_value_may_spstr`) goes through a gated `sp_class_of_mut` shim that
  answers `String` for the wrapper and delegates to `sp_class_of_exc`
  otherwise.
- All helpers are gated behind new `CrGen` flags, so `crystal_runtime.h` is
  untouched.

## Result

Manifest delta is 19 programs. `test_issue_3227_container` BUILDFAIL→**PASS**,
byte-identical to CRuby. The other eighteen are unchanged statuses (13 PASS,
1 baselined DIFF, 5 BUILDFAIL). No PASS regression; no new DIFF. Agent gate
green; ledger agree=107 refuse=19 diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,382**, BUILDFAIL 323, REFUSED 7,347.
