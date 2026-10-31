# A global written a mutable SpStr needs a `String | SpStr` slot (iteration 333)

## Hypothesis

Two BUILDFAILs:

```
1707 | SpGlob.g = SpStr.wrap("g")
Error: expected argument #1 to 'SpGlob.g=' to be (String | Nil), not SpStr
```

`$g = +"g"` is a Ruby mutable String, which the backend represents as `SpStr`,
but the global's SpGlob slot is spelled from the analyzer's kind (`String?`), so
the emitted setter rejects the value. The ivar path already has this union
(`@x : String | SpStr`); a global has no equivalent.

## Change

`cr_scan_globals` records a global whose WRITE value is (or may be) an SpStr in
`spstr_globs`, and the SpGlob emission spells that slot `(String | SpStr)?`
(declaration, getter and setter) instead of `String?`. The scan is needed
because the module is emitted before the body.

## Result

Manifest delta is exactly 3 programs, all BUILDFAIL. A targeted run over those:

| program | before | after |
|---|---|---|
| `test_string_append_through_new_global` | BUILDFAIL | **PASS** |
| `test_string_lent_global_rebound` | BUILDFAIL | **PASS** |
| `test_string_yield_poly_param_global` | BUILDFAIL | BUILDFAIL |

The third stops on its own next gap (a `yield` through a poly parameter). No
baselined PASS is affected (an SpStr into a `String?` slot never built), no new
DIFF. Expected at HEAD: **PASS 1,238**, DIFF 66, BUILDFAIL 326, REFUSED 6,307.
