# Union-receiver `sub`/`gsub`/`slice`: extending the refusal to call results

Date: 2026-10-29 (iteration 244)
Frontier item: STATE "Next item" — the union-receiver refusal family that
`cr_value_emitted_union` does not recognise (4 `sub` programs, 2 `slice`
programs build-failing).

## Hypothesis

`cr_value_emitted_union` answers for a local pinned to a union, a paren and a
mixed array literal, but NOT for a call result the analyzer types poly — and the
build-failing `sub`/`slice` receivers are exactly call results
(`options.fetch(:protocol, "http").sub(...)`, `e.message().sub(...)`,
`newest(subs).attributes().slice(...)`). A refusal keyed on the same
"strings-only method" family should convert them without touching the passing
programs, because a real Crystal union has no single method.

## Experiment 1 — what the receivers are

Debug output at the `sub` arm:

```
name=sub recvkind=17(CallNode) recvname=fetch   srt=50(TY_POLY) rrt=28(SYM_POLY_HASH)
name=sub recvkind=17(CallNode) recvname=message srt=6(TY_STRING) rrt=18(EXCEPTION)
```

So the receiver is a CALL whose analyzer type is poly (the hash read) or a
`String`-typed call whose Crystal result is `String?` (`Exception#message`).

## Experiment 2 — the predicate, three cuts

1. `cr_value_emitted_union || (CallNode && poly)` — converted only
   `test_poly_slice_three_keys_compare`; the `sub` calls still build-failed.
2. adding "a hash read (`fetch`/`[]`/`dig`) of a poly hash" and
   "`message` on an exception" — converted three programs; the two `sub`
   programs were still emitted because the program defines `def self.sub`, and
   the guard `!cr_any_method_named` skipped the whole program.
3. dropping that guard for these arms (the receiver-class question is already
   `cr_user_method_ok(g, name, TY_STRING, 0)`) — the two `sub` programs convert
   and nothing else moves.

The `cr_any_method_named` guard stays where it was for `split`; for `sub`/`gsub`/
`slice` the name can belong to a class method while an unrelated String receiver
still needs the refusal.

## Result

Manifest delta is exactly seven programs, all baselined BUILDFAIL:

```
test_dir_entries_children
test_poly_hash_slice_recv_from_dispatch
test_poly_recv_string_shortcut_beside_class_method
test_poly_slice_three_keys_compare
test_poly_sub_regexp_user_method_name
test_safe_nav_hash_face_boxed
test_sort_block_nil_answer
```

Corpus run over the seven: **BUILDFAIL → REFUSED**, 0 PASS lost, no new DIFF.

Expected at HEAD: **PASS 1,114**, DIFF 70, BUILDFAIL 328, REFUSED 6,425.
