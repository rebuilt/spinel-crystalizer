# 2026-10-27 — `e.message` assert is correct but exposes three DIFFs

Item: `undefined method 'sub' for Nil` (3 programs: `cmp_two_elem_reads`,
`dir_entries_children`, `sort_block_nil_answer`).

## Measurement

All three do `e.message.sub(...)`. Crystal's `Exception#message` is `String?`
(Ruby's is always a String), so the call does not compile. Asserting
`.not_nil!` for a zero-argument `message` call on an exception receiver (the
same treatment the nilable attr_reader got) makes all three BUILD — and each
then diverges for its own reason:

| program | after the assert |
|---|---|
| `test_cmp_two_elem_reads` | crash inside Crystal's `crystal/system/unix/time.cr:42` (a separate stdlib-facing case, already noted in BLOCKERS) |
| `test_dir_entries_children` | Dir entry ORDER differs (`Dir.children` is unsorted in Crystal) |
| `test_sort_block_nil_answer` | Crystal's comparison message capitalisation, AND `min` answers 0 where Ruby answers 1 (a real semantic difference) |

## Why it was reverted

The loop's bookkeeping requires a row per DIFF, and M2's completion criterion is
zero `fixable` rows. Landing the assert would turn three BUILDFAILs into three
DIFFs, one of which (`sort_block_nil_answer`, `min 1` vs `min 0`) is a genuine
divergence — i.e. it re-opens M2 with a fixable row. That is a milestone
decision, not an emitter tweak, so the change was not landed. The assert itself
is correct and should land once the three DIFFs (or their inventory rows) are
decided.

Tree clean; fast gate green; counts unchanged (950 / 304 / 6,612 expected).
