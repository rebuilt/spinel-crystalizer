# 2026-11-03 — `**=` on a Float element carrier (1 REFUSED→PASS), plus two measured dead ends

Iteration 540 left three `setbyte` build exposures on the frontier. Two were
measured this turn and do not yield a PASS; the third led to a different rung.

## Dead end 1 — `Packed` rename + `bytes` on a `String | SpStr` union

`test_embedded_nul_promoted_handle` fails first on `class Packed` ("Packed is not
a class, it's a annotation") and then on `bytes` for a `String | SpStr` receiver.
Both pieces are one-line: `"Packed"` in `cr_sp_renamed_leaf`, and
`cr_read_may_spstr`/`cr_call_returns_spstr_ivar`/`cr_local_write_is_spstr_reader`
in the `bytes` arm (`sp_str_bytes` already has String and SpStr overloads, so a
union receiver dispatches).

MEASURED: the program then BUILDS and DIFFs. `Box.new("\0" * 8)` — the `*`
result is a plain immutable String, so `Box#initialize(s : String)` is never
marked and `b.s.setbyte(0, 65)` reaches the generic SpStr arm, which no-ops on a
String (`[0,0,0,0,0,0,0,0]` instead of `[65,0,…]`). A BUILDFAIL→DIFF is the wrong
direction, so both pieces were REVERTED. The blocker is the parked
immutable-String mutability model (`*`/`+`/`pack` results), not `Packed`.

## Dead end 2 — compound INDEX assignment receivers typed poly

`test_issue_3168` (`m[-2][1] += 100`) and the rest of the 15-program
`index_op_write` bucket were instrumented (temporary print in the refusal arm):
`comp_ntype(m[-2])` is **TY_POLY** (50), so the receiver is the boxed hash/array
rung, not the concrete single-index form. No local edit can claim it.

## Landed — `**=` on a FLOAT element carrier

`test_index_op_write_int_operand_float_elem` was refused at `@v[2] **= d`
(`Array(Float64)` receiver, concrete, single index). Adding the bitwise/shift
family wholesale was measured first: it moved exactly ONE program to emit, and
that program (`test_index_opassign_fused`) still refuses on `NoMethodError`, so
the extra operators bought nothing — and `<<`/`**` on an INTEGER carrier have a
real divergence window (`1 << 63`, `2 ** 64` are Bignums in Ruby, wrap/raise in
Crystal's Int64).

The landed form claims ONLY `**=` and ONLY when the receiver's element carrier is
the Float array (`TY_FLOAT_ARRAY`): Ruby's `Float#**` and Crystal's are the same
double-precision power for the values a Float carrier holds. Measured through the
corpus harness: `test_index_op_write_int_operand_float_elem` **REFUSED→PASS**
(byte-identical stdout and exit status), the two co-checked shape siblings keep
their statuses (`index_opassign_fused` REFUSED, `issue_3168` REFUSED), and the
manifest delta is exactly that one program.

Residual, measured: an INTEGER carrier `**=`/`<<=` stays refused until the
64-bit-overflow (Bignum) model exists.
