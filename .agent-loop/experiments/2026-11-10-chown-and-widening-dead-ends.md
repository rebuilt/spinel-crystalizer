# `File#chown(nil, nil)`, plus two measured dead ends

Date 2026-11-10 (iteration 873). Frontier: the nil-extension element model
(STATE iteration 872's item 1). That rung was re-measured and is still larger
than one iteration; two bounded slices of it were built and reverted, and a
small single-seam program was landed instead.

## Landed: `File#chown(nil, nil)`

`test/issue_3104` (4 lines) failed with

    Error: expected argument #1 to 'File#chown' to be Int, not Nil

Measured: Ruby's `File#chown(nil, nil)` passes `-1` for each nil (rb_file_chown),
the kernel changes nothing, and Ruby answers `0`; Crystal's `File#chown` takes
Ints and answers `Nil`. A call arm now spells the two-literal-nil form as
`(begin; (<recv>).chown(-1, -1); 0 end)`. Any other argument keeps its path, and
a user-defined `chown` keeps its own (the `cr_user_method_ok` guard).
`test_issue_3104` BUILDFAIL→**PASS**, byte-identical to CRuby; manifest delta is
exactly that program.

## Dead end 1: boxing `concat` onto a FRESH array literal

`["q"].concat([1, 2])` used to emit `(["q"] of String?).concat([1, 2])` (the
`of T?` nil-widening arm fires on any differing array type) and failed with
`copy_from Pointer(Int64) ... not Pointer(String | Nil)`. A new arm ahead of it
boxed a fresh literal whose literal ARGUMENT holds a foreign element:
`sp_concat_any(([sp_box("q")] of SpValue), [1, 2])` — correct for the five
literal shapes in `test/concat_value_unheld_receiver`, with a manifest delta of
exactly that program. **No gain, reverted**, because that program also needs:
a builtin-call receiver (`"a b".split.concat([1])`, `[3,1].sort.concat([...])`),
a user-method value as receiver (`strs.concat([1])`, `held.concat(["u"])`),
`insert` on a fresh literal (`[1].insert(0, "s")` → `sp_store_insert_any` with a
String), and `push` of a foreign element onto a `map` result. The arm is correct
but corpus-neutral alone; it is the first piece of the fresh-array widening
family recorded for that program.

## Dead end 2: reopening `String`/`SpStr` with the grapheme surface

`test/poly_string_iter_user_owns_name` failed with `undefined method
'each_grapheme_cluster' for String` (Crystal's `each_grapheme` yields a Char,
Ruby's `each_grapheme_cluster` a String). A gated prelude block reopened
`class String` (block and blockless forms plus `grapheme_clusters`) and
`class SpStr`, so a POLY parameter's per-instantiation body resolves for a
String, an SpStr and a user class of its own — the program BUILT and the
grapheme lines were byte-identical. **Reverted**: the program then raises at
`sp_each_char(Chars)`, because the block form of `each_char`/`each_byte`/
`each_line` on a poly receiver is emitted as the String-only helper with a
NoMethodError fallback, so a user class defining the same name never runs. That
is the next rung (`sp_each_char` needs the receiver's own method as its else
arm), and the grapheme prelude belongs with it.
