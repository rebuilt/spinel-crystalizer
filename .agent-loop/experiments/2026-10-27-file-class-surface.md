# 2026-10-27 — the File class surface: +1 PASS, 0 regressions

Item: `test_file_path_predicates` (BUILDFAIL, `undefined method 'zero?' for
File.class`), taken after the `expecting token ')'` cluster was re-measured as a
trap (see "Rejected" below).

## Hypothesis

The program's remaining failures are not one seam but the File class surface
the Crystal backend passes through to Crystal's `File`, whose semantics differ
from CRuby's in four measured places. Each is a small helper with the C
backend's behaviour as the reference.

## Measurements (before)

```sh
bin/spinel --target crystal test/file_path_predicates.rb -S > f.pp.cr
crystal build --release -o f.pp f.pp.cr    # first error: zero? for File.class
```

Then, one seam at a time (each build exposed the next):

| seam | Ruby | Crystal | fix |
|------|------|---------|-----|
| `File.join` | exactly one separator; flattens Arrays | keeps empty/duplicate separators; no flattening (`File.join("", "a")`→"a", `("a//","b")`→"a///b") | `sp_file_join` (lib/sp_cold.c rule, #2785) |
| `File.zero?`/`empty?` | false for a missing path | `File.size` raises | `sp_file_zero` (rescues to false) |
| `File.basename(p, ".*")` | drops the last extension ("c.tar.gz"→"c.tar") | strips only a literal suffix | `sp_file_basename2` (lib/sp_cold.c rule) |
| `File.exists?`/`Dir.exists?` | removed in Ruby 4.0 → NoMethodError | still answers true | raise a `NoMethodError` class in expression position |
| `File::ALT_SEPARATOR` | nil off Windows | undefined constant | emit `nil` (C backend emits NULL, #2781) |

## Result

- `test_file_path_predicates`: BUILDFAIL → PASS (byte-identical, including the
  `rescue $!.class` lines that print `NoMethodError`).
- Manifest changed for 3 programs: `test_file_path_predicates`,
  `test_file_join_poly_component`, `test_call_operand_lifetime`.
- First attempt regressed `test_file_join_poly_component` (PASS → BUILDFAIL): its
  component is `Int64 | String` (an element of a mixed literal), which matched
  no helper overload. Fixed with a generic arm that takes a String and raises
  Ruby's TypeError otherwise; the program is PASS again and all 3 changed
  programs re-run PASS under `crystal_corpus.sh`.
- Boxed (`SpValue`) components deliberately keep Crystal's `File.join` and its
  BUILDFAIL rather than guess a component's class.

## Rejected this turn: the `expecting token ')'` cluster (3 programs)

Re-read of the emitter's own note (`cr_node_is_blockcall`) plus the emitted
shapes confirms parenthesizing a block-call index receiver would newly BUILD
`test_issue_3235` (Float#round sign-of-zero DIFF) and `test_string_range_walk_upto`
(HANG on `"a".."zzz"`). It is not the cheap rung the previous state guessed; it
needs the Ruby-compatible decimal round and the long String-range walk first.
The deliberate BUILDFAIL stands.
