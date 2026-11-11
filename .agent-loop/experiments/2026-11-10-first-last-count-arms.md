# `first(n)` / `last(n)`: the Hash and Nil arms of the gated helpers

Date: 2026-11-10 (iteration 889)
Frontier item: the BUILDFAIL survey singleton `test_poly_first_last_n`
(`undefined method 'first' for Nil (compile-time type is (Hash(String, Int64) |
Nil))`).

## Why it fails

`pickh(true).first(1)` passes a `Hash(String, Int64) | Nil` value as an
ARGUMENT to the gated helper (iteration 793's `sp_arr_head`), so the nil-assert
path that guards a maybe-nil RECEIVER never applies. Crystal then instantiates
`sp_arr_head(a, n)`'s untyped parameter with the union, and `a.first(...)` has no
member for `Nil`.

## CRuby probe (ruby 4.0.9)

```
{ "a" => 1, "b" => 2 }.first(1) -> [["a", 1]]     (Enumerable#first: the pairs)
{ "a" => 1 }.first               -> ["a", 1]
{ "a" => 1 }.last(1)             -> NoMethodError "undefined method 'last' for
                                    an instance of Hash"   (Enumerable has no last)
nil.first(1)                     -> NoMethodError "undefined method 'first' for nil"
nil.last(1)                      -> NoMethodError "undefined method 'last' for nil"
```

An early version gave `sp_arr_tail` a Hash arm answering the pairs; the probe
disproved it (`Hash#last` does not exist), so the tail's Hash arm raises
Ruby's NoMethodError instead.

## Landed

The gated (only `uses_arr_head_tail`) helper text becomes a `case a`:

- `sp_arr_head`: `when Hash` → `a.first(n).map { |kv| [kv[0], kv[1]] }`,
  `when Nil` → raise `NoMethodError` with Ruby's text, else the Array form;
- `sp_arr_tail`: `when Hash`/`when Nil` raise Ruby's texts, else the Array form;

and the emit site now also sets `g->uses_no_method_error = 1` so the
`NoMethodError` class is defined in the emitted program.

## Measurement

Manifest delta is exactly the 21 programs that emit the helper; all 21 re-run
(18 PASS / 3 BUILDFAIL), the only transition `test_poly_first_last_n`
BUILDFAIL→PASS (byte-identical to CRuby). Emitter probes over `Hash#first(n)`,
`Hash#last`, `nil#first` and `nil#last` agree with CRuby on stdout and on the
raised message text.
