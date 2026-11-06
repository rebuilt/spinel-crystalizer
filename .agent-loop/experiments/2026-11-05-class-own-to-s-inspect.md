# A class's own self.to_s / self.inspect in every display form
(iteration 731, 2026-11-05)

## Item

The DIFF row `test_class_own_to_s_inspect_display` (display family), which the
frontier listed after the hash rungs.

## Measurement

```
ref:
Store as text
in Store as text
Store
#<Base family>
...
got:
Store
in Store
Store
Base
...
```

A Crystal probe isolated the mechanism:

```crystal
module Store
  def self.to_s; "Store as text"; end
end
puts Store          # Store
puts "in #{Store}"  # in Store          (IO build)
puts "#{Store}"     # Store as text     (constant-folded)
p Store             # Store
```

`puts` and a prefixed interpolation render through the metaclass's
`to_s(io : IO)`, which the program's no-arg `self.to_s` does not override;
`p` uses `inspect(io : IO)`, which Crystal's default class inspect derives
from `to_s` once a `to_s(io)` override exists. Defining BOTH IO forms made all
forms match CRuby, including arrays and hashes of class values.

## Change

`cr_emit_method` already emitted a delegating `to_s(io)`/`inspect(io)` sibling
for an instance method. It now does the same for a CLASS method
(`def self.to_s(io) : Nil; io << to_s; end`), and when a class overrides only
`self.to_s` and has no `self.inspect` anywhere in its class-method chain, it
also emits `def self.inspect : String; name; end` plus the IO form — Ruby's
Module#inspect is NOT to_s, so `p Store` must render "Store" even though
`puts Store` renders the override. A class inheriting `self.inspect` keeps the
inherited one (Child renders Base's `#<Child family>`).

## Result

`test_class_own_to_s_inspect_display` **DIFF→PASS**, byte-identical to CRuby.
Manifest delta exactly 2 programs; the other
(`test_issue_3285_singleton_name_override`) still PASSes. No PASS regressions,
no new DIFF, no newly emitted or refused program. Gate green (manifest PASS,
inventory PASS at 32 rows — the now-stale `display` row cannot be removed until
the driver's full run re-baselines, and removing it early fails the gate —
ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,630 /
DIFF 31 (0 fixable) / EXITDIFF 2 / BUILDFAIL 266 / REFUSED 7,230**.
