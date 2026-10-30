# A nested read on a poly container element takes the `?` form (iteration 270)

## Question

`test_boxed_container_read_at` (crash:hash-key) diverges on
`q["a"][9]` where `q = { "a" => { 1 => "x", 2 => "y" } }`: the inner `q["a"]`
is typed poly by the analyzer but EMITS a concrete `Hash(Int64, String)`, so the
outer read compiles as Crystal's raising `[]` where CRuby answers nil.

## Probe 1 (disproved): a block auto-splat helper

`test_block_autosplat` fails on `arr.each { |a, b, c| }` over 2-element pairs
(IndexError). A conditional `sp_autosplat(x, i)` (Array/Tuple splat, scalar binds
the first, rest nil) was implemented and emitted for any 2+-param single-yield
row whose element kind is poly. `test_block_autosplat` PASSed, but the row also
fired for nine baselined PASSes whose bodies need a non-nil parameter
(`undefined method 'sum' for (Array(Int64) | Int64 | Nil)` etc.), so it was
reverted. Recorded so the next attempt narrows on the body's nil tolerance, not
just the element kind.

## Probe 2 (landed)

A nil-tolerant read (`p`, `puts`, `inspect`, ...) on an index-read receiver the
inference left poly now takes `[]?`: the value is a concrete Hash/Array/String at
run time and Ruby answers nil for a miss. The gate excludes a BOXED receiver
(`cr_node_is_spvalue`), whose `[]?` does not exist (a first cut regressed
`test_poly_slot_typed_array_read` with `undefined method '[]?' for SpValue`).

## Measurement

Manifest delta is 6 programs. A targeted run over exactly those reports
`test_boxed_container_read_at` DIFF→PASS, four baselined PASSes intact, and
`test_nil_hash_param_boxed_as_nil` still BUILDFAIL.

Expected at HEAD: **PASS 1,142**, DIFF 59, BUILDFAIL 313, REFUSED 6,423.
