# 2026-10-31 — an SpStr-array parameter pins both its annotation and call site (2 PASS)

## Hypothesis

The two remaining `scan_param_subject_*` exposures both pass an accumulator
parameter a `[]` and push the scan's mutable match entry into it:

```ruby
def f(t, x, acc)
  t.scan(/./) { |m| m << "!"; acc << m; t << x }
  acc
end
p f(+"abc", "", [])
```

At HEAD the parameter was wrongly marked `String | SpStr` by the "String
parameter whose own body mutates it" heuristic (it saw `acc << m` and only
checked that the argument was a String), so the call site's `[]`
(`Array(String)`/`Array(SpValue)`) did not typecheck. A correct lower has to
declare `acc : Array(SpStr)` and spell the call site's empty literal
`Array(SpStr).new`.

## Experiment / implementation

- A new pre-emission scan, `cr_scan_spstr_array_params` (runs after
  `cr_scan_scan_blocks`, which marks the scan block parameter as an SpStr
  local), finds `<<`/`push` calls whose RECEIVER is a user-method parameter
  (resolved through the block scope to its owner scope via `LocalVar.owner`) and
  whose argument is an SpStr. It records `"scope@name"` in
  `spstr_array_params`.
- `cr_emit_param_ann` spells such a parameter `Array(SpStr)`.
- The empty `ArrayNode` arm asks the parent chain whether the literal is a
  direct argument of a callee parameter in that set (`cr_arg_is_spstr_array_param`)
  and emits `Array(SpStr).new`.
- The "String parameter whose own body mutates it" heuristic now requires the
  parameter's own type to be `TY_STRING`/`TY_STRBUF`, so an array parameter is
  no longer marked `String | SpStr`.
- The push arm must NOT box for such a parameter: the empty-array pin flow had
  also registered it in `poly_arrays`, which made `sp_box(m)` land in
  `Array(SpStr)`. `cr_read_is_spstr_array_param` (owner-scope aware) suppresses
  the boxed-push and `sp_store_any` paths; the generic `<<` stores the SpStr
  directly. This was caught as a regression of two iteration-400 PASSes
  (`scan_pattern_rebinds_subject`, `_stmt`) and fixed before landing.

## Result

Manifest delta is 12 programs: both targets BUILDFAIL→**PASS** (byte-identical
to CRuby, including the `"string modified"` raise in
`scan_param_subject_grow_and_clear` where the block grows then clears the
subject). The changed set holds the two iteration-400 scan PASSes and the
baselined `string_handle_through_mutating_callee` /
`string_narrowed_element_append` PASSes; the BUILDFAIL rows stay BUILDFAIL and
`test_byref_param_name_group` stays the DIFF it already was. No baselined PASS
changed status; no new DIFF. Agent gate green; ledger agree=107 refuse=19
diverge=2.

## Conclusion

Land it. Expected at HEAD: **PASS 1,337**, BUILDFAIL 352, REFUSED 7,363. Next:
`scan_subject_exception_to_s` and the remaining exposures; the boxed class test
still needs a multi-argument boxed dispatch surface.
