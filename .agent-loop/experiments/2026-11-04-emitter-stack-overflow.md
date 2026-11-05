# The emitter's unbounded SpStr scan (a stack-overflow crash)

Iteration 654 (2026-11-04), M3 correctness item: 15 corpus programs crashed the
emitter with SIGSEGV instead of refusing (the driver's run logs them as REFUSED
with an EMPTY reason, because the process died before printing one).

## Hypothesis and probe

`SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal <prog> -S` on each of the 15
programs produced an empty stderr and exit 139. Under `gdb -batch -ex run -ex
"bt 12"` every one shows the same alternating stack:

```
cr_scan_is_spstr
cr_scan_ivar_written_spstr
cr_scan_is_spstr
cr_scan_ivar_written_spstr
...
```

so the pre-emission "is this expression a mutable String?" scan has unbounded
mutual recursion: `cr_scan_is_spstr` on a call to a reader
(`cr_scan_call_returns_spstr_ivar`) asks the ivar's own writes, which asks
`cr_scan_is_spstr` on the written value, which may be another reader of the same
class. A class whose readers are written from each other (`@buf = nb` and
`@nb = buf`) closes the cycle and the process runs out of stack.

The 15 programs are a heterogeneous set — `test/time_parse*`, `test/time_strptime`,
`test/uri_*`, `test/*dup_clone*`, `test/date_plus_inherited_by_datetime`,
`test/alias_date_compare_without_coercion`,
`test/enumerable_includer_attr_reader_named_like_enum`,
`test/implicitly_private_methods_visibility`, `test/isa_scalar_arm_dead` — but all
reach the scan through a required stdlib package (`time`, `uri`, `date`) or their
own reader pairs.

## Change

`cr_scan_is_spstr` becomes a thin wrapper over `cr_scan_is_spstr_d(g, id,
locals, depth)`; the depth is threaded through `cr_scan_call_returns_spstr_ivar`
and `cr_scan_ivar_written_spstr`, and a depth past `CR_SCAN_DEPTH` (16) answers
"not a mutable String" — the answer every unrelated String gets, and the only
answer a cyclic definition can support. The guard cannot change a non-cyclic
answer: a chain of 17+ distinct readers would now stop early, and no such
program changes emission (the manifest says so).

## Result

The emission manifest is **unchanged over all 9,159 programs** (no program's
answer moved), and each of the 15 programs now exits 1 with zero stdout and a
first-obstacle reason, e.g. `test/isa_scalar_arm_dead.rb:9: an instance variable
with a poly/unknown type …`. A 45-program targeted corpus run (the 15 plus 30
baselined PASSes with mutable-string/scan names) reports **30 PASS / 15 REFUSED,
0 regressions**. Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).
No PASS count change: expected at HEAD stays **PASS 1,561 / DIFF 37 /
BUILDFAIL 285 / REFUSED 7,274**.
