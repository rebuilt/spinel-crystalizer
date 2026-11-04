# 2026-11-03 (38) — the `__enum_` call carries the receiver as argument 0, which is the element-iterator link (1 DIFF→PASS)

## The link, found

Iterations 600–611 tried to reach the block that binds an array-literal element
by walking the node table (literal → its `[]` caller → a `recv` local → the
block-bearing `each`) and finally found that `recv` belongs to the
`builtins/enumerator.rb` TEMPLATE. The missing link is the REWRITTEN call:

```
[DBG enum 2133 name=__enum_each_with_index__0 a0=2134 k=6]
```

`desugar_builtin_enum_calls` rewrites `[…].each_with_index { |x, i| … }` into a
call to its `__enum_<name>__<id>` helper with the RECEIVER MOVED TO ARGUMENT 0
(kind 6 = `ArrayNode`) and the block left ON the call. So the link is a node
reference the emitter can read after all — no analyzer change is needed.

## Change

`cr_mark_iterator_element_reads()` (a post-pass over the nil-use tally) looks for
CallNodes whose name starts with `__enum_` and that carry a block; argument 0 is
the source (directly, or through the `[]` element read the lowering adds). When
that source is an array literal and the block's first parameter is all-nil-safe
(599's widened-hash-key rule makes `seen[x] = i` safe), each element READ of the
literal is marked nil-safe — so `b` in `[3, b]` may be nil and the literal becomes
`Array(Int64?)`.

## Result

`test_hash_nil_key_local_copy` is byte-identical to CRuby
(`b : Int64? = [5_i64, 6_i64][ARGV.size() + 7_i64]?`, the block parameter
`Int64?`, and the store boxes the nil key). The manifest delta is exactly that one
program; the one-program subset PASSes.

Counts at HEAD: PASS **1,528** expected, DIFF 46, BUILDFAIL 307. Owed at the next
adoption: REMOVE `test_hash_nil_key_local_copy` and `test_regexp_split_compat`
(610).

Note the same link should serve `value_leaves_logic` / `nested_while_shared_header`
next, but those need the per-call-site `Array(SpValue)`/`Array(T?)` conversion for
a PARAMETER, which this post-pass does not do.
