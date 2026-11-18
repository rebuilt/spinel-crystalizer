# Item H: a call on a UNION receiver that no member answers

Date: 2026-11-18 (driver iteration 34)

## Hypothesis

`test/proc_unknown_tail_raise.rb` is the anchor:

```ruby
x = [1, "a"].sample
g = -> { x.no_such_method_here }
h = -> { NoSuchConst }
```

Ruby raises `NoMethodError` for `x.no_such_method_here` (both union members
lack the name) and `NameError` for the unresolvable constant. The emitter
writes both as plain Crystal, so each is a build error.

## Measurements

Emit the anchor and build it:

```sh
bin/spinel --target crystal test/proc_unknown_tail_raise.rb -S > prog.cr
crystal build --release -o prog.bin prog.cr
```

Result: `x.no_such_method_here()` is emitted verbatim; Crystal rejects it with
`undefined method 'no_such_method_here' for Int64 (compile-time type is
(Int64 | String))`. Hand-patching that call to
`raise NoMethodError.new("undefined method 'no_such_method_here'")` moves the
build error to the next seam, `NoSuchConst`: `undefined constant NoSuchConst`.
Hand-patching that read to `raise NameError.new("uninitialized constant
NoSuchConst")` (with `class NameError < Exception` /
`class NoMethodError < NameError` declared) makes the program print exactly
CRuby's answer:

```
NoMethodError
NameError
done
```

`comp_ntype` of `x` is TY_POLY: the analyzer has no union member list. The
emitter already carries `cr_is_poly_local`/`cr_is_union_param` for "receiver is
a union", and `cr_local_single_write_value` resolves `x` to the
`[1, "a"].sample` call, whose receiver is a fresh array literal. Those
elements' kinds are the union's members.

Which method tables are consulted:
- the Crystal backend has its own name allowlist (`cr_builtin_ok`) and a
  receiver table (`cr_missing_method`), but no per-kind "does Ruby define
  this?" probe;
- the shared analyzer/codegen table does: `builtin_method_known_any(m)`
  (codegen_call.c, declared in analyze_internal.h) answers "does ANY builtin
  class define `m`". If it says no, no builtin union member defines it;
- `cr_any_method_named` answers "does any user scope/accessor define `m`",
  which covers a user class inside the union and a user `method_missing`;
- `comp_const_undefined(c, id)` is the analyzer's own proof that a constant
  read resolves to nothing (used by `defined?` folding).

The gated `uses_no_method_error` prelude already declares `NameError` /
`NoMethodError` with Ruby's ancestry, and `sp_ruby_class_name` is in the
unconditional prelude, so a raise can name the runtime class exactly.

## Conclusion and what was measured

1. **Landed**: in the "not in the Crystal subset / poly receiver" fall-through,
   when the receiver is statically an element of a fresh array literal whose
   elements are 2+ DISTINCT core scalar kinds (Integer, Float, String, Symbol,
   Bool, Nil; no user class, no stdlib kind), and neither the program
   (`cr_any_method_named`, `method_missing` included) nor any Ruby core class
   (`builtin_instance_name_known`) defines the name, emit Ruby's
   `NoMethodError` raise for the runtime kind (`sp_nomethod_union`, gated).
   Two probes tightened it before landing:
   - `builtin_method_known_any` only reads the arity rows (BAI/BAM), so
     `nil?` (a BAS row) was wrongly "unknown": that turned 8 baselined PASSes
     into DIFFs (`arr = [nil, 1]; arr[0].nil?`). The instance-name probe
     (`builtin_instance_name_known`) covers every row.
   - The table has no rows for stdlib kinds: `Process::Tms#stime` is a real
     method, so a union containing a Tms must not be claimed; the scalar
     whitelist above keeps it out.

2. **Measured and REVERTED**: an undefined constant read
   (`comp_const_undefined`) emitted as a Ruby `NameError` raise. It fixes the
   anchor's other first build error (`h = -> { NoSuchConst }`) but is UNSAFE:
   `comp_const_undefined` is about the PROGRAM's constants, not about Crystal
   or Ruby's built-in ones. Ten programs changed status, among them
   baselined PASSes turned DIFF:
   - `ARGF` is a real Crystal constant (`ARGF` is `IO::ARGF`), and the C
     backend has its own ARGF arm;
   - `PI` resolves through the emitted class's `include Math` (Crystal looks a
     constant up through an included module);
   - `OpenStruct` is a Crystal stdlib constant.
   The broad arm therefore prints a NameError where Ruby would answer. The
   anchor keeps its second seam (a proper fix needs a builtin/stdlib constant
   whitelist the Crystal emitter does not have). The union piece alone moves
   the anchor's FIRST build error, so the program is still BUILDFAIL.

3. **Fallback landed (the PASS gain)**: the anchor path was not cheaply
   finishable, so the handoff's fallback `test_regex_capture_scan_toproc_count`
   was measured next. Its first build error was Crystal's stdlib
   `Enumerable#sum` needing `type.zero` for an `Array(SpValue)` element, because
   the no-argument `count` arm always answers the boxed `sp_count0` (one of its
   arms is a user class's own `count`). When the analyzer types THAT call an
   Integer, every arm that can run answers one, so the call is now emitted
   `sp_unbox_i(sp_count0(...))`. The program builds and prints byte-identical
   to CRuby; `test_boxed_tms_times` (a baselined PASS) and
   `test_range_poly_elem_ends` (already BUILDFAIL) are the only other programs
   whose emission changed, and both were re-run (the first holds PASS).
