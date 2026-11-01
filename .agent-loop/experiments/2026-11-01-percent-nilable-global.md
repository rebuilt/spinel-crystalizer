# `String#%` with a nilable global argument and a `%p` format

Date: 2026-11-01 (iteration 452). Frontier: the fixable DIFF row
`test_optional_format_operand_hold`, whose seam iteration 451 measured.

## Question

```ruby
def counted = ($n += 1 if $n; "%p|")
p counted % $n     # "nil|"
$n = 0
p counted % $n     # "1|"
```

The emitted program raised `NilAssertionError` before printing anything:
`p(counted() % SpGlob.n.not_nil!)`.

## Measurement

- `$n` is only assigned conditionally, so the analyzer keeps the global's kind
  `Int` while the emitted slot is `Int64?`; every non-nil-tolerant read appends
  `.not_nil!`. Ruby's format takes nil: `"%p|" % nil` is `"nil|"` and
  `"%s" % nil` is `"|"`.
- The receiver is a METHOD (`counted()`), not a literal, so iteration 451's
  literal-format rewrite cannot see the format. Crystal's sprintf also has no
  `%p`, so the raw `%` would fail even without the assert (measured in 451).
- A one-file probe: Crystal's `"%s" % nil` is `"|"` (matches Ruby) and
  `"%d" % nil` raises `ArgumentError` where Ruby raises `TypeError` (an error
  class divergence in a path this program does not take).

## Implementation

- A gated runtime helper:

  ```crystal
  def sp_percent_any(fmt : String, v) : String
    return fmt.gsub("%p", "%s") % v.inspect if fmt.includes?("%p")
    fmt % v
  end
  ```

- `cr_emit_call_special`'s `%` region: a one-argument `%` on a String receiver
  whose argument is a GLOBAL read with a concrete (therefore nilable) slot is
  emitted as `sp_percent_any((recv), (arg))`, with the argument read
  nil-tolerantly. The global lookup reuses the emitted `globs` table and skips
  a boxed (`cr_glob_poly`) slot, which already reads as an SpValue.
- Note: `cr_emit_recv` resets `g->nil_ok`, so the flag is re-set immediately
  before the argument emission (the first cut asserted anyway, which is how
  this was found).

## Result

Manifest delta is exactly 1 program. The targeted run gives
`test_optional_format_operand_hold` DIFF→**PASS**, byte-identical to CRuby
(`"nil|"`, `"1|"`). No PASS regression, no new DIFF. Gate green (inventory
unchanged -- the row stays until the next full run -- ledger agree=107
refuse=19 diverge=2).

Expected at HEAD: **PASS 1,394**, DIFF **96** (6 fixable), BUILDFAIL 320,
REFUSED 7,347.

Not covered by this arm (measured, unchanged): a nilable LOCAL or ivar argument
(`cr_local_write_may_nil` exists but is not consulted here) and a dynamic format
whose argument is a nilable local; those keep their current emission.
