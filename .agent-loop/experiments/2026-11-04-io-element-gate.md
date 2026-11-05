# An IO element of an array literal gets the IO method surface

Iteration 650 (2026-11-04), M3 item: the narrow `is-an-io-element` gate for
`test_poly_io_handle_methods` (the 646/649 follow-up).

## Hypothesis

`box = [$stdout, $stderr]; box[0].putc 51` and `pair = [r, w]; pair[0].read`
read an IO out of an array literal. The analyzer's TyKind for the element is
not `TY_IO`, so the IO-only arms did not fire, while the broad `TY_POLY` gate
(measured in 646) misroutes other poly receivers and regressed two PASSes.
A precise predicate — an index read of an array literal whose elements are the
known IO streams or `TY_IO` — gates the IO arms without the broad type test.

## Commands and probes

```
bin/spinel --target crystal test/poly_io_handle_methods.rb -S > p.cr
crystal build --release -o p.bin p.cr; ./p.bin > got.out
ruby test/poly_io_handle_methods.rb > ref.out; diff -u ref.out got.out
```

`cr_recv_is_io_elem()` is that predicate: an `x[i]` whose receiver resolves to
an array literal (`cr_array_literal_of`) whose elements are all
`cr_recv_is_io_const` OR statically `TY_IO` (`$stdout`/`$stderr` and the
`IO.pipe` pair elements). Added to the `putc`, `read` (both arities) and
`write` (one and many arguments) arms; `sp_io_putc` is the gated helper (an
Integer codepoint or a String's first character, answering the argument).

## Result

The target is byte-identical to CRuby. Manifest delta is 2 programs: the target
**BUILDFAIL→PASS** and `test_io_pipe_sync_write` keeps its PASS (its emission
gains the same gate but stays identical at run time), **0 regressions**. Gate
green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2). Expected at HEAD
**PASS 1,557 / DIFF 37 / BUILDFAIL 288**.
