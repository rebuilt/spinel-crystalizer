# 2026-11-20 — Ruby class constants with an exact value (and the frontier rebuilt)

## Frontier, measured correctly

A program's obstacles are the `spinel-crystal-why:` lines in its own
`SPINEL_CRYSTAL_WHYS=1` log. The histogram the previous turns used keyed on the
stats line, so its "sole obstacle" list was really the *non-refused* programs.
Rebuilt over all 9,159 programs (6,881 refused): **1,035 programs have exactly
one obstacle** (`/tmp/exp/sole3.tsv`, per-program logs in `/tmp/exp/logs/`).

Largest sole buckets, and what happened to each:

| bucket | sole | verdict |
|---|---|---|
| keyword/rest parameters | 32 | measured in iteration 26, still parked |
| class-body statements | 32 | needs include/prepend/extend + method VERSIONS; many are runtime `Cat.include` = structural |
| poly/unknown ivars | 100 | representation work |
| immutable-String `<<` | 43 | parked mutability model |
| 64-bit overflow | 57 | parked promote family |
| exception catch classes (`NoMethodError`/`TypeError`/`NameError` "no Crystal equivalent to catch") | 64+31+10 | naive claim measured **17 PASS / 42 DIFF**: raise-site fidelity must land first (`.not_nil!` → NilAssertionError, TypeCastError on stores, past-end typed reads) |
| `Hash#key?` on a boxed value | 11 | **1 PASS / 2 BUILDFAIL / 8 DIFF**; the DIFFs crash `Index out of bounds` from `ints[i]` — the parked nil-extension cluster |
| frozen `Hash` trio | 3 | each hides a second seam (clone's frozen bit + poly `frozen?`; boxed merge-with-block; a lambda) |
| `retry` | 8 | Crystal has **no `retry` keyword**; the loop restructure's `ensure`-runs-once and `$!`/cause semantics are unproven |
| synthesized Ruby `Comparable` (nil-answering `<=>`) | 6 | gate at `cr_include_decl`; needs `<`/`<=`/`>`/`>=`/`==`/`between?`/`clamp` × 2 + Ruby's comparison-error text — too large for one rung |
| `Queue` | 6 | a boxed-element class the analyzer has no type for |
| `method(:x)` | – | iteration 682 measured 0 PASS / 5 downgrades |

## The item: Ruby class constants with an exact Crystal or literal value

Precedent already in `cr_const_remap`: `File::LOCK_*` (integers) and
`Float::INFINITY` (`(1.0 / 0.0)`). Candidates and CRuby 4.0.9's probed values:

```
Float::NAN                         NaN
Float::MAX  1.7976931348623157e+308        Float::MIN 2.2250738585072014e-308
Float::EPSILON 2.220446049250313e-16       Integer::MAX/MIN  NameError
Process::CLOCK_REALTIME 0  MONOTONIC 1  PROCESS_CPUTIME_ID 2  THREAD_CPUTIME_ID 3
File::RDONLY 0 WRONLY 1 RDWR 2 CREAT 64 EXCL 128 APPEND 1024 TRUNC 512 NONBLOCK 2048
```

**Hypothesis**: mapping all of them turns every program whose only obstacle is
one of these constants into a PASS.

**Test 1 — the maximal mapping** (all of the above, refusal rows dropped):
manifest delta = **14 programs** moved from refused to emitted. Run through the
corpus harness:

```
PASS  1   test_issue_3010
DIFF  4   test_float_clamp_range_nan  (NaN.clamp(1..2) must raise ArgumentError,
                                       answers NaN)
      test_format_s_and_nonfinite     (%f prints inf/-inf, Ruby prints Inf/-Inf)
      test_poly_equal_float_bits, test_range_nan_bad_value   (NaN semantics)
BUILDFAIL 9  test_clock_symbol_name test_process_clock_constants
             test_process_clock_gettime_unit test_process_clock_unit_validation
             test_process_cputime_clocks          -- Crystal's clock_gettime
             takes a Time::Clock, not Ruby's Integer id
      test_file_open_poly_mode test_poly_io_value_names -- Crystal's
             Crystal::System::File.open takes a String mode, not the Int flags
      test_issue_3045 (Integer::MAX family, one step further)
```

Four REFUSED→DIFF is not shippable, so each mapping was pruned by measurement:

* **`Float::NAN` dropped** — 1 PASS against 4 REFUSED→DIFF. Crystal's spelling is
  `Float::nan`, and the four programs ask what NaN *does* (clamp, `%f`, sort,
  Range), which is semantics the backend has not modelled. Kept as a named
  refusal; the row's reason is now "Crystal spells it Float::nan".
* **`Process::CLOCK_*` dropped** — the value alone is right but useless:
  `Process.clock_gettime(1_i64)` does not build, so the rung needs a clock-id
  dispatch (Integer/Symbol/String → `Time::Clock`, unit symbol set, and
  `clock_getres`'s return type). All four ids are now refused **by name**, which
  also retires the two stale rows that claimed the constants themselves were the
  problem.
* **`File::*` open flags dropped** — `File.open(path, 0_i64, 0o644)` fails
  `expected argument #2 to 'Crystal::System::File.open' to be String`. Ruby's
  flag combinations are not all spellable as a Crystal mode string
  (`RDONLY|CREAT`), so this needs a flags→mode helper plus a named refusal for
  the combinations it cannot express. `File::RDONLY` stays refused; the others
  keep emitting the Ruby name and building no further, exactly as before.

**Test 2 — the pruned mapping** (`Float::MAX`/`MIN`/`EPSILON` as literals, plus
Ruby's NameError for `Integer::MAX`/`MIN`, since Crystal's `Int::MAX` answers a
number where Ruby has no constant at all — issue #1252's second half):

```
manifest delta: exactly 1 program   test_float_limit_constants
corpus harness:  REFUSED -> PASS (byte-identical)
```

`cr_const_remap` gained a `CrGen *` parameter for that arm because the raise
registers the gated `SpNamedError` prelude; a program that declares its own
`class Integer` keeps its constants (the `comp_class_index` check).

## Conclusion

Landing `Float::MAX`/`MIN`/`EPSILON` + the `Integer::MAX`/`MIN` NameError:
**+1 PASS, one manifest row, zero regressions, zero new DIFF**. The three pruned
halves are recorded above with their measured blockers; the largest single
reachable prize they share is the clock-id dispatch (5 sole programs) and the
flags→mode helper (2).
