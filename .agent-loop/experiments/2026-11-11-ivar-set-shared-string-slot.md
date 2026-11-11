# `test/ivar_set_shared_string_slot`: a mutable String stored through `instance_variable_set`

2026-11-11, iteration 909. Status: LANDED (1 BUILDFAIL→PASS).

## Hypothesis

The program

```ruby
class Plain
  def text = @text
end
o = Plain.new
s = +"abc"
o.instance_variable_set(:@text, s)
s << "!"
o.text << "?"
p o.text, s
```

prints `"abc!?"` twice in Ruby: the reader and `s` are the same mutable String.
The emitted program declared `@text : String?`, so `sp_ivar_set`'s stored value
went through `sp_unbox_s` (a COPY) and the getter's `<<` was a raw String method
Crystal does not have.

Three pieces, in emission order:

1. `cr_ivar_is_spstr` must answer for the COMPUTED write — the value argument of
   the only `instance_variable_set` call naming that ivar — so the slot is spelled
   `String | SpStr`;
2. `sp_ivar_set`'s assignment must keep the HANDLE (a copy breaks the identity
   the program prints);
3. the getter's `<<` must reach the mutable shovel (`cr_call_returns_spstr_ivar`
   reads `cr_ivar_is_spstr`, so (1) turns the existing `sp_mut_shovel` arm on).

## Measurement

Hand-patched emitted program first (`/tmp/exp/ivarset/hp.cr`): the declaration
widened, the setter arm
`@text = (__v = val.raw; __v.is_a?(SpStr) ? __v : (__v.nil? ? nil : sp_unbox_s(val)))`
and `o.text().not_nil!.<<("?")` rewritten to `sp_str_shovel(...)` —
`crystal build` clean and the output byte-identical to CRuby.

A first spelling `@text = (val.raw.is_a?(SpStr) ? val.raw : …)` did NOT compile:
the ternary's type was the whole `Raw` union, not narrowed to
`SpStr | String | Nil` — the temp bound inside a begin-like parenthesis is what
makes Crystal narrow it. The landed form therefore binds `__spiv<N>` per ivar
index.

## Implementation

* `cr_value_is_spstr_unordered(g, id, depth)` — the mutable-handle fact for a
  value whose caller runs BEFORE emission reached the binding write (a class
  declaration precedes the top-level statements), by following a local to its
  single write and asking the write's VALUE.
* `cr_ivar_set_writes_spstr(g, cid, iv)` — scans for
  `instance_variable_set(:@x, value)` with a literal Symbol name, a receiver of
  the class (or an implicit/`self` receiver) and a value
  `cr_value_is_spstr_unordered` answers for.
* called from `cr_ivar_is_spstr` (before its Struct early return) and from
  `cr_scan_ivar_written_spstr`;
* the emitted `sp_ivar_set` arm keeps the handle when the ivar is an SpStr slot
  of a String/Strbuf type.

## Validation

Manifest delta exactly two programs (the target and
`test_issue_3227_reflection_reads`, which re-emits the shared class header);
the 2-program subset re-ran: 2 PASS, 0 regressions. Full gate green
(refusal / manifest / inventory 32 rows / difference ledger).

Counts at HEAD: PASS **1,828**, DIFF 31, EXITDIFF 2, BUILDFAIL **149**,
REFUSED 7,150.
