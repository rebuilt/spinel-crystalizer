# 2026-11-02 — an SpStr arm in the `sp_puts` Array flattener (latent divergence closed)

Iteration 499. Frontier item (1) from STATE: the `sp_puts` Array flattener routed
an SpStr ELEMENT through Crystal's generic `puts`, which always appends a newline.

## Measurement

    def f(v) = (x = +"a\n"; x)
    puts f(1)
    puts [+"b\n", 8]
    puts +"c\n"

CRuby prints `a`, `b`, `8`, `c`; the emitted program printed an extra blank line
after `b` — `sp_puts` (the flattening helper `Kernel#puts` uses for an Array
argument) called `puts e` on the SpStr element, while Ruby's `puts` adds a
newline only when the string does not already end with one. The direct
`puts <SpStr>` arm already routes through `(x).to_s` for the same reason; the
flattener was missed.

## Change

`sp_puts` gained an `e.is_a?(SpStr)` arm before the generic one, spelling
`puts(e.to_s)` (Crystal's String overload keeps Ruby's trailing-newline rule).

## Result

The probe above now matches CRuby byte-for-byte. Manifest delta is 6 programs,
all of which use the flattener: 5 baselined PASSes hold and 1 pre-existing DIFF
(`test_class_own_to_s_inspect_display`, whose divergence is `to_s`/`inspect`/
`display` on user classes, not this helper) is unchanged. No status move — this
closes a latent divergence no baselined PASS exercised.

`test_share_strings_boxed_puts`, the program that first exposed it, is still
REFUSED: it additionally needs the dup-to-SpStr binding arm to accept a POLY
receiver (`str = (value || TEXT).dup`) and the marked-parameter widening for
`print_value(7)`.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
those 6 rows, DIFF inventory unchanged, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: unchanged — **PASS 1,446**, DIFF **90**, BUILDFAIL **318**,
REFUSED **7,303**.
