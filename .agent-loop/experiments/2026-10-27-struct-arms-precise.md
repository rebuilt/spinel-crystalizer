# 2026-10-27 — Struct dispatch arms: only emitted methods, plus readers

- Date: 2026-10-27 (driver iteration 29 / loop 70)
- Item: the Struct `sp_box_send` arms (`undefined method 'each' for RowB`,
  `test_implicit_alloc_site_escape_layout` / `..._store_specialization`).
- Hypothesis: emit an arm only for methods the class actually emits, instead of
  the iteration-63 all-Struct-arms skip (which built and then DIFFed).

## Change

In `cr_emit_sp_box_send_overload`:

1. Skip `__`-prefixed method names (compiler helpers; no Ruby spelling) — the
   previous filter only skipped `__prep_`.
2. For a Struct, skip `each`/`each_pair`/`each_with_index`: the analyzer's Struct
   model synthesizes them, the emitter writes only the documented Struct surface
   (to_a/values/members/to_h/[]/dig/values_at/==), so an arm calling them fails to
   compile even though nothing dispatches through it.
3. Add arms for `attr_*`/Struct READERS (from `ClassInfo.readers`, walked up the
   parent chain): they are emitted as zero-argument methods but are not DefNode
   scopes, so the scope loop missed them. Without this,
   `first_record(left).sp_send("name")` fell to the generic "undefined method"
   fallback at run time. Writers take an argument and stay out.

## Result

```
test_implicit_alloc_site_escape_layout     BUILDFAIL -> PASS
test_implicit_alloc_site_store_specialization  BUILDFAIL -> PASS
```

The reader arms were the missing half: the iteration-63 measurement (skip all
Struct arms) built but crashed at the dispatch. Manifest changed for 140
programs (every class with readers gains arms); all were re-run — 83 baselined
PASSes stay PASS, the 5 DIFFs stay DIFF, and only the 2 targets transition.
Expected corpus: **PASS 909, DIFF 72, BUILDFAIL 353, REFUSED 6,603**.
