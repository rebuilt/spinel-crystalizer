# 2026-10-28 — `String#slice` maps to the index read (+1 PASS); the Array form stays refused

## The item (BLOCKERS #25)

`slice` was refused by name ("Crystal has no slice"). Ruby's `Array#slice` and
`String#slice` *are* the index read (`a.slice(i)`, `(i, len)`, `(range)` answer
exactly what `[]` answers), so the plan was to reuse `cr_emit_index_call`
verbatim. Hash#slice is different (`h.slice(:a, :b)` is a sub-hash) and is left
out.

## Measured: the Array half is a REFUSED→DIFF

Mapping every array/string receiver gave, over the 9 sole-obstacle programs:

```
1 PASS  2 DIFF  5 BUILDFAIL  1 REFUSED
```

The two DIFFs (`array_slice_start_oob_nil`, `array_literal_range_past_end`) are
not value-level nil mismatches — the binaries **crash** (the output stops after
the first line):

```
$ diff ref got        # array_slice_start_oob_nil
2,13d1
< nil
< nil
< []
...
```

`a[start, len]` and `a[range]` with a start outside `[-len, len]` raise
`IndexError` in Crystal, while Ruby answers nil. That is the **index path's**
semantics, not `slice`'s: those programs were refused only because the `slice`
call was the first obstacle, and the plain `a[4, 1]` lines beside them have the
same problem. Fixing it means giving array Range reads and the `(start, len)`
form Ruby's nil (a `[]?`/`sc_slice2`-style path gated on `g->nil_ok`, with
`.not_nil!` elsewhere), which is a broader rung than this turn allows.

## Landed: the String half

`String#slice` is exactly `String#[]` in every form (Integer, `(start, len)`,
Range, Regexp), and the string index path already carries Ruby's nil answers, so
the mapping is landed for `TY_STRING`/`TY_STRBUF` receivers only:

```
if (... recv >= 0 && block < 0 && argc >= 1 && name == "slice" &&
    (srt == TY_STRING || srt == TY_STRBUF) && !user method) {
  CrCall ic = { id, "[]", recv, argc, argv, block };
  if (cr_emit_index_call(g, &ic, b)) return 1;
}
```

`slice!` stays refused (Crystal has no in-place form), and the array/hash forms
keep their refusal.

## Result

- 9 sole-obstacle programs: **1 PASS / 4 BUILDFAIL / 4 REFUSED, 0 DIFF**
  (`string_slice_range` PASSes);
- the whole 64-program "mentions slice" list: **1 PASS / 4 BUILDFAIL / 59
  REFUSED, 0 DIFF** (the 4 BUILDFAILs are honest REFUSED→BUILDFAIL conversions
  where the string slice was fixed and the next seam appeared);
- no baselined-PASS program calls `.slice(` at all, so no PASS can regress.

Manifest diff: 5 programs, all baselined REFUSED.

Expected adopted-relative counts: **PASS 1,034**, DIFF 71, BUILDFAIL 320,
REFUSED 6,520.

## Next step for the Array half

The index path needs Ruby's out-of-range nil for `a[range]` (Crystal's `[]?` is
already exact there) and a `(start, len)` helper that truncates instead of
raising (Ruby truncates the length; Crystal's `[i, n]?` answers nil when
`i + n > size`). Gate it on `g->nil_ok` with `.not_nil!` for the intolerant
uses, exactly as the Hash read does.
