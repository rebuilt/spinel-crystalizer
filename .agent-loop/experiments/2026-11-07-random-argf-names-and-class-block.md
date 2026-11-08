# Random/ARGF Ruby names, the ARGF inspect, and the `&:class` block (1 BUILDFAIL->PASS)

`test_box_random_argf` boxes a Random and an ARGF in mixed containers and reads
`.class`, prints the ARGF, maps `&:class`, and calls `x[0].equal?(r)`.

## Pieces (all measured first)

1. `.class` on a poly value rendered `Random::PCG32` / `IO::ARGF` where Ruby
   answers `Random` / `ARGF.class`.
2. `p argf` printed Crystal's default `#<IO::ARGF:0x… @encoding=…>`; Ruby's
   `ARGF#inspect`/`#to_s` is the string `ARGF`.
3. `p w.map(&:class)` emitted `{ |_spx| _spx.class }` (the parser's `&:sym`
   desugar), whose `.class` did not carry the `class_render` context, so it
   stayed a raw Crystal metaclass.
4. `x[0].equal?(r)` needed the iteration-810 mixed-literal `equal?` receiver
   that had been excluded because of exactly these names.

## Change

- `cr_scan_argf` (like `cr_scan_random`) marks a program that names `ARGF`.
- The `.class` render arm picks a gated `sp_class_of_more` when either flag is
  set: `Random::PCG32 -> "Random"`, `IO::ARGF -> "ARGF.class"`, else the normal
  name shim.
- A gated `class IO::ARGF` reopen answers `inspect`/`to_s` with `"ARGF"`.
- The `.class` arm recognises the parser's `{ |_spx| _spx.class }` desugar
  (parameter `_spx`, one call on it) and renders it.
- The iteration-810 mixed-literal exclusion is removed from the `equal?` arm
  (its reason was these names, now correct).

## Measurement

Manifest delta is 5 programs, all re-run through the corpus harness:
`test_box_random_argf` BUILDFAIL->**PASS**; `test_argf_reads_whole_lines` and
`test_loop_yield_root` hold PASS; `test_each_with_object_seed_widens` holds
BUILDFAIL; `test_boxed_tms_times` moves REFUSED->BUILDFAIL (a recorded exposure
at its next seam). No PASS regression, no new DIFF.
`bash scripts/crystal_agent_gate.sh`: green (inventory 32 rows; ledger
agree=108 refuse=19 diverge=2).

## Conclusion

One BUILDFAIL->PASS. HEAD: PASS **1,725** / DIFF 32 / BUILDFAIL **207** /
REFUSED **7,193**.
