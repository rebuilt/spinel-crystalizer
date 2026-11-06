# A value-position ivar write converts a size read to Int64 (iteration 742,
2026-11-05)

## Item

STATE frontier #1 is `share_stub_raise_target_handle` plus the value-identity
half. Measured first: `share_stub` needs (a) `Widget#make_code` recognised as
an SpStr return through the base's bare call, (b) the base setter and its
override both widened, and (c) `@code` keeping the handle. Pieces (a)+(b) were
prototyped: the manifest delta was one program and the emitted program still
raised the base stub at run time — Crystal resolved the setter's overload to
the un-widened override and, once widened by brute force, the base call still
needed a per-override spelling. That is the class-value/virtual-dispatch
family, not a one-turn piece, so the prototype was reverted (a BUILDFAIL→CRASH
transition is worse than the BUILDFAIL).

The latent bug that program also needs is bounded and is landed here.

## Measurement

`string_handle_initialize_arms` has `class K0; def initialize(s) = (@n =
s.size); end` — an ivar write in VALUE position (the endless def's tail). The
statement arm already appends `.to_i64` when an Int64 ivar is fed a
zero-argument `size`/`length`/`bytesize` (Crystal answers Int32); the
value-position arm did not, so the widened constructor (String | SpStr) failed
at `@n = s.size` on a `String | SpStr` union typing Int32.

## Change

The value-position `NK_InstanceVariableWriteNode` arm now applies the same
`.to_i64` conversion as the statement arm (same predicate: an Int64/BigInt ivar
and a zero-argument size/length/bytesize call). No new helper.

## Result

Manifest delta 3 programs; all re-ran with no status change:
`test_primitive_eq_user_class` held PASS, `test_share_stub_raise_target_handle`
and `test_string_handle_initialize_arms` kept BUILDFAIL (each moves one seam
further; the latter still needs a runtime `.new` over a class-value array,
class-value `raise`, and the setter dispatch above). No PASS regression, no new
DIFF. Gate green (manifest PASS, inventory PASS at 32 rows with the stale
`display` row, ledger agree=108 refuse=19 diverge=2). Counts unchanged:
**PASS 1,647 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 260 / REFUSED 7,219**.
