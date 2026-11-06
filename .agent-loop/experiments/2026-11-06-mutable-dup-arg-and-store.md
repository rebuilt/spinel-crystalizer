# Mutable-String `dup` as a call argument and a String|SpStr index store

(iteration 783, 2026-11-06)

## Item

`test_issue_3172` (`undefined method '[]=' for String`): `f("hot".dup)` where
`f` mutates its parameter with `word[0] = "z"`, and `c = word.dup; c[i] = "z"`.

## Measurement

Three seams, each measured in the emitted program:

1. `"hot".dup` is a MUTABLE String in Ruby, so the callee's parameter is the
   mutable model; the scan only recognised `dup` of an already-SpStr receiver.
2. The parameter was then marked `String | SpStr` correctly, but the call
   argument was still emitted `"hot".dup()` (an immutable Crystal String), so
   the mutation hit the immutable arm.
3. The index store on `String | SpStr` fell into the generic
   `sp_hash_store_any`, whose `else` arm (`hh[k] = v`) does not compile for
   String. The local `c = word.dup` inside a block was also not converted,
   because its receiver is a POLY parameter.

## Change

- `cr_scan_is_spstr_d`: `dup`/`clone` of a String/StrBuf (or any SpStr-ish
  value) is mutable → SpStr.
- `cr_emit_arg1`: a `dup`/`clone` argument passed to a marked String|SpStr
  parameter is emitted `SpStr.new(<recv>)`.
- An index store (`[]=`) on a receiver that may be a mutable String goes
  through `sp_spstr_store_or` before the poly-hash-param arm: the SpStr
  overload stores in place, an immutable String raises the frozen message, and
  Hash/Array keep `sp_hash_store_any`; nil raises Ruby's NoMethodError.
- The local `dup`-to-SpStr binding accepts a POLY parameter receiver (emitted
  `SpStr.new((recv).to_s)`) when the local is later mutated.

## Result

Manifest delta 5 programs, all re-run: `test_issue_3172` BUILDFAIL->**PASS**
and `test_string_index_write_boxed` REFUSED->**PASS**, byte-identical to CRuby;
one recorded REFUSED→BUILDFAIL exposure (`test_dup_untyped_index_write_shape`);
`test_poly_set_backtrace` held BUILDFAIL and `test_strbuf_object_return_boxed`
held PASS. No PASS regression, no new DIFF. Gate green (`JOBS=12`; manifest
PASS, inventory PASS at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts
at HEAD expected: **PASS 1,696 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 224 /
REFUSED 7,205**.
