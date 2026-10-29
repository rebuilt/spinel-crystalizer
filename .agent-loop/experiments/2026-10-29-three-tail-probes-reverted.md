# Three probes on the BUILDFAIL tail, all reverted (no source change)

Date: 2026-10-29 (iteration 250)
Frontier item: the `too many block parameters` pair, then the neighbouring
`String` index-write, `sp_send_any`-given-an-Array and boxed-store clusters.

## Probe 1 — block auto-splat for `reject { |a, b| }` (not attempted)

`[[1, 2], [3, 0]].map { |row| row.reject { |a, b| b == 0 } }` relies on Ruby's
block auto-splat: `reject` yields the ELEMENT (an Array pair) and a two-parameter
block destructures it. The emitter emits the block's two parameters verbatim, and
Crystal's `Array#reject` yields one value, so the program is a BUILDFAIL
("too many block parameters"). Iteration 183 measured the general auto-splat and
regressed six baselined PASSes (the array-family proxy row does not describe what
those calls yield), and here the receiver is a poly block parameter, so the
element type is not statically a pair either. No narrow predicate is available;
not attempted.

## Probe 2 — `rows[r][c] = v` on a String element (too broad, reverted)

`rows = ["abc"].map(&:dup); rows[r][c] = "*"` lowers to
`sp_hash_store_any(rows[r], c, "*")`, whose generic fallback ends `hh[k] = v` —
Crystal's String has no `[]=`, so the whole program fails to compile. A refusal
keyed on "index store into an element of a `TY_STR_ARRAY` / `TY_STRBUF` outer
container" converted the two cluster programs but refused FOUR baselined PASSes
(`test_argv_gc`, `test_array_get_oob_negative`, `test_issue_3151`,
`test_split_whitespace_with_nul`), which store into string arrays in shapes that
work. Reverted.

## Probe 3 — `sp_send_any` given an Array (too broad, reverted)

`p(sp_send_any(a, "transpose"))` is emitted when `cr_node_is_spvalue` says the
receiver is boxed while the analyzer types it as an Array; the seam takes only
an `SpValue`. A refusal keyed on `cr_node_is_spvalue(recv) && ty_is_array(srt)`
refused TEN baselined PASSes (boxed array locals whose dispatch works through
the array overloads). Reverted. The three `transpose` programs also need the
dispatch to answer with Ruby's error classes (NoMethodError has no Crystal
equivalent), so they are blocked on the exception model as well.

## Conclusion

No source change: the tree stays at iteration 249's green commit. The three
shapes need either Ruby's block argument auto-splat (measured unsafe at 183), the
mutable-string model (a value-model rung), or an array arm in the boxed dispatch
plus the exception classes — all larger than one iteration's rung.
