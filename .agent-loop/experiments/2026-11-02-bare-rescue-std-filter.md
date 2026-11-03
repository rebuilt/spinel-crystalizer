# 2026-11-02 — a bare `rescue` catches StandardError only (probe-verified, no corpus move)

Iteration 522. Frontier item (2) from STATE: the BLOCK form of `rescue` has the same
semantics as the modifier form fixed at iteration 521 — Ruby's bare `rescue`
catches StandardError and descendants only, while the emitted Crystal clause is a
catch-all.

## Change

The catch-all clause now re-raises a non-StandardError exception at the top of its
handler — `raise <vn> unless sp_std_error?(<vn>)` — using the same gated
`sp_std_error?` helper (and the same `uses_std_filter` fact: the program defines a
user class whose RUBY ancestry is not under StandardError). The flag no longer
requires a modifier rescue, so a block-form catch-all is filtered too. An EXPLICIT
`rescue SomeClass => e` is untouched.

## Verification

    class NotStd < Exception; end
    begin
      raise NotStd, "x"
    rescue => e
      p [:caught, e.message]
    end

Ruby propagates `x (NotStd)`; the emitted program now does the same (probe), and a
`raise ArgumentError` is still caught. `test_modifier_rescue_standard_error`
(iteration 521's gain) still PASSes.

The emission manifest is UNCHANGED: no corpus program both defines a
non-StandardError exception class and carries a bare catch-all clause, so this
closes a latent divergence rather than moving a status.

Gate green (`JOBS=12`: build, refusal gate, emission manifest unchanged, DIFF
inventory, ledger agree=107 refuse=19 diverge=2).

Counts unchanged: **PASS 1,467**, DIFF **87** (1 row owed), BUILDFAIL **317**,
REFUSED **7,286**.
