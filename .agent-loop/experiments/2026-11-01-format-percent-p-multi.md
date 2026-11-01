# `format("%p|%p", ...)` and printing a nilable array element

Date: 2026-11-01 (iteration 451). Frontier: the fixable DIFF row
`test_optional_float_operand_hold`.

## Question

```ruby
class FS
  def initialize(set) = (@f = 1.5 if set)
  def side = (puts "fside"; 2)
  def fmt = format("%p|%p", @f, side)
  ...
end
$gf = 2.5 if ARGV.size > 3
...
p [$gf, gside]
p format("%p", $gf)
```

The emitted program printed two lines and died with
`Malformed format string - %'p'`. CRuby prints 19 lines; `%p` is
"inspect the argument" (so `nil` renders as `nil`), and `p [$gf, gside]` prints
`[nil, 1]` when the global was never assigned.

## Measurement

Hand-patching the emitted `.cr` isolated three independent seams; patching all
three made the program byte-identical:

1. `sprintf("%p|%p", @f, side())` -- Crystal's sprintf has no `%p` at all. The
   format arm handled only the exact single-directive `format("%p", x)`.
2. The single-`%p` arm emitted from-the-slot reads asserted:
   `p((SpGlob.gf.not_nil!).inspect)` raised for the nil global, although
   `.inspect` answers Ruby's `"nil"` for nil.
3. `p([SpGlob.gf.not_nil!, gside()])` -- a nilable value inside an ARRAY
   literal asserted even though the literal is only being printed. (The nil-use
   tally already treats an array element under `p` as a safe read; the emission
   did not.)

## Implementation

1. `cr_fmt_p_inspect`: rewrites a literal format whose conversions are all BARE
   (no flags/width/precision/`*`/positional) into its `%s` form and records
   which 1-based argument takes `.inspect`. It answers 0 for formats with no
   `%p`, so every other format keeps its emission; a `%p` carrying padding
   keeps the old path (Ruby's padding around inspect is not modeled).
2. Both the single- and multi-`%p` emissions read their argument nil-tolerantly
   (`g->nil_ok = 1`) because `.inspect` accepts nil.
3. The non-empty array-literal arm sets `g->nil_ok` for its elements when the
   literal is a direct argument of `p`/`puts`/`print`/`pp` -- a printed array is
   only rendered, and Ruby prints a nil element.

## Result

Manifest delta is 4 programs. A targeted run of all four:

```
test_optional_float_operand_hold  DIFF     -> PASS   (the target, byte-identical)
test_loop_header_cache_return     PASS     -> PASS
test_poly_writer_builtin_default  BUILDFAIL -> BUILDFAIL
test_string_global_handle_param   BUILDFAIL -> BUILDFAIL
```

No PASS regression, no new DIFF. Gate green (inventory unchanged -- the row
stays until the next full run -- ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,393**, DIFF **97** (7 fixable), BUILDFAIL 320,
REFUSED 7,347.

Follow-up measured, not done: the sibling row
`test_optional_format_operand_hold` (`counted % $n`, `String#%` with a nilable
global and a `%p` format) still emits the raw `%` and fails the same way. It
needs the `%` arm to route such an argument through `sp_percent` (whose generic
`(fmt, v)` overload would also need the `%p`→`%s`+inspect rewrite) and to read
the argument nil-tolerantly.
