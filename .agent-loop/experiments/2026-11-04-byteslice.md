# `String#byteslice` through Crystal's `byte_slice?` (3 REFUSED→PASS)

Date: 2026-11-04 (iteration 667)
Item: `STATE.md` frontier (9), the BUILDFAIL/REFUSED frontier — the survey's
per-name refusal count `byteslice` (12 programs).

## First measurement

The name was refused by the allowlist (`method 'byteslice' is not in the Crystal
subset`), so the programs emitted nothing. A hand-patch of the refused emission
was useless (refused programs emit `nil` placeholders); the discriminating
experiment had to be the real arm.

Ruby's forms, probed on the live oracle (Ruby 4.0.6):

```ruby
"hello".byteslice(0, 3)   # "hel"
"hello".byteslice(-2, 1)  # "l"
"hello".byteslice(1)      # "e"     <- Ruby 4.0: the SINGLE byte at the index
"hello".byteslice(99)     # nil
"hello".byteslice(6..-1)  # "world"
```

Crystal's `byte_slice?` takes the (start, count) pair or a Range, answers the
same nil past the end, and agrees with every probed Range form.

## Change

`cr_emit_call_special`: a definite-String receiver's `byteslice` with one or two
arguments emits `recv.byte_slice?(a [, b])`; with ONE argument the count is
spelled `, 1` unless the argument is a Range (Ruby 4.0's single-byte form, nil
past the end exactly as `byte_slice?(i, 1)` answers).

## Validation

* Manifest delta: 4 NEW-EMIT programs. All four were run:
  `test_string_byteslice`, `test_poly_byteslice_range` and
  `test_source_encoding_binary_literal` **REFUSED→PASS**;
  `test_slice_length_overflow` REFUSED→DIFF (see below).
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,578 expected / DIFF 33 expected (1 row owed) /
BUILDFAIL 278 / REFUSED 7,268**.

## Owed inventory row

`test_slice_length_overflow` is REFUSED in the committed baseline, so its
inventory row cannot be added until the driver's next full run re-baselines
(adding it now makes `crystal_diff_inventory.sh` report a stale row). Cause of
the DIFF: the program begins with `ARGV[0].to_i`, and with no argument Crystal's
`ARGV[0]` raises IndexError where Ruby answers nil (the emitted
`sp_to_i_arg(ARGV[0], 10)` has no Nil overload). The row is `nil-extension` /
`structural`, owed to the adoption iteration together with the two-step fix
measured here: a nil-tolerant `ARGV[i]` read plus `sp_to_i_arg(s : Nil, base)`.
