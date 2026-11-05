# Hash arity table + splat-expanded `split` limit (landed, +1 PASS)

Date: 2026-11-05 (iteration 696).

## Hypothesis

Iterations 693–694 measured that the splat desugar in `analyze.c` widens a
builtin name's arity across every class that spells it (`delete` is
`String#delete`'s "1+" as well as `Hash#delete`'s "exactly 1"), so a Hash
receiver gets one arm per count and Crystal rejects the call at compile time
where Ruby raises `ArgumentError`. The per-name Hash arity table alone moved
`test_splat_builtin_predicate_family` to its NEXT seam, the splat-expanded
`String#split` limit (a `Splat` element typed String reaching
`sp_ruby_split`'s `Int64?` slot). The pair should turn the program into a PASS.

## Implemented

1. `cr_emit_call` (before `cr_emit_call_special`): a Hash receiver whose call
   count is outside Ruby's arity for the name emits Ruby's
   `ArgumentError: wrong number of arguments (given N, expected X)`.
   Table: `[]`, `key?`, `has_key?`, `include?`, `member?`, `delete`, `key`,
   `value?`, `has_value?` = exactly 1; `fetch` = 1..2. Gated on `block < 0`,
   a Hash analyzer type and no user method of the name.
2. The `String#split` arm: when the second (limit) argument's analyzer type is
   String / mutable String / Symbol / nil, emit Ruby's `TypeError`
   (`no implicit conversion of String into Integer`, the class named;
   `no implicit conversion from nil to integer` for nil). A Float limit goes
   through `.to_i64` (Ruby's `to_int` truncates). Every other limit type keeps
   the old emission, so a currently-PASSing dynamic limit cannot regress.

CRuby probe (the oracle): `"a-b".split("-", "x")` → TypeError with that text;
`("-", nil)` → "from nil to integer"; `("-", 1.5)` → `["a-b"]`;
`("-", 2)` → `["a", "b"]`.

## Result

Manifest delta: exactly ONE program (`test_splat_builtin_predicate_family`).
The emitted program builds and its stdout is byte-identical to CRuby
(`diff -u ref.out got.out` → identical, both exit 0). `sp_ruby_split` arms and
the Python-style `when Nil` raises are untouched.

Gate: see STATE.md (the full `crystal_agent_gate.sh` run at `JOBS=12`).
