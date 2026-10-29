# Nil-argument parameter widening (`T?` for a parameter a call site passes nil)

Date: 2026-10-29 (iteration 234)
Frontier item: STATE "Next item" #0 — the eight `strftime` programs iteration 233
turned REFUSED→BUILDFAIL on `expected argument #1 to 'up' to be String, not Nil`.

## Hypothesis

A Ruby method parameter accepts nil. The Crystal emitter annotates it with the
analyzer's inferred parameter type, and the analyzer marks nilability only for
the Int/Float nil bit (a C-backend representation), so a `String`/user-class
parameter that a visible call site passes a literal `nil` to emitted Crystal
that cannot compile. Marking that parameter nullable (`T?`) should make the call
compile; the Ruby body still decides what nil means (a guard narrows it, an
unguarded use raises at run time as Ruby does).

## Experiment 1 — the canary

`test/nil_guard_param_narrow.rb` (`def up(s); return "nil" if s.nil?; s.upcase;
end; up(nil)`) emitted `def up(s : String)` and failed to build. Comparing the
same program's `inc(x)` showed `def inc(x : Int64?)`: the machinery exists, but
only for the integer nil bit.

The scan reuses the SpStr parameter scanner's resolution (`cr_callee_scope`,
`cr_constructor_scope`, `Scope->pnames`): for every CallNode with a literal
`NK_NilNode` argument, mark the callee scope's parameter by its
`scope@name` key. A class/module-method call does not resolve through the
receiver's inferred type (a constant has no object class), so the scanner also
matches a `ConstantReadNode` receiver to the class the constant names — without
that, the seven `M.maybe(nil)` programs were not marked.

`cr_emit_param_ann` then emits `T?` (and `(A | B)?` for a union, since `X?`
binds to the last member only; probed in `/tmp/exp/nilparam/syn.cr`). The SpStr
parameter spelling becomes `(String | SpStr)?`.

After the change the canary builds and its stdout matches CRuby byte for byte.

## Experiment 2 — the affected set

The emission manifest is the exact affected set: 23 programs changed hash, none
new, none removed (`test_nil_guard_param_narrow`, the six
`test_nil_time_return_*`, and 16 programs that pass nil to a user method or a
constructor). Corpus run over those 23 at HEAD vs the adopted baseline:

```
case_when_nullable_string_class   BUILDFAIL -> PASS
hash_eq_nullable_value            BUILDFAIL -> PASS
tools_diff_classify               BUILDFAIL -> PASS
nil_guard_param_narrow            REFUSED   -> PASS
nil_time_return_guard_narrow      REFUSED   -> PASS
nil_time_return_narrow_arms       REFUSED   -> PASS
nil_time_return_narrow_begin      REFUSED   -> PASS
nil_time_return_narrow_case       REFUSED   -> PASS
nil_time_return_narrow_rescue_mod REFUSED   -> PASS
nil_time_return_narrow_logic      REFUSED   -> BUILDFAIL
ewi_map_next_boxed_value          BUILDFAIL -> DIFF
string_to_s_store_boxed_local     BUILDFAIL -> DIFF
toplevel_def_private_on_object    BUILDFAIL -> DIFF
user_eq_on_nil_slot               BUILDFAIL -> DIFF
```

**+9 PASS, 0 PASS lost.** The four DIFFs are not widening bugs: each program now
compiles and then hits an unrelated *runtime* gap that the build error had
hidden —

- `ewi_map_next_boxed_value`: `NilAssertionError` in a boxed `map { next ... }`;
- `string_to_s_store_boxed_local`: `sp_send_any` has no `frozen?` for a String;
- `toplevel_def_private_on_object`: `sp_case_op0` given a `Shout` instance;
- `user_eq_on_nil_slot`: `Index out of bounds` inside Crystal's own
  `time.cr` at startup.

They are structural and must be inventoried when the next full run makes them
DIFF. `nil_time_return_narrow_logic` keeps a build error (its `label` slot is
read before assignment) — a different, unrelated shape.

## Conclusion

Landed. Expected at HEAD: **PASS 1,108**, DIFF 73, BUILDFAIL 336, REFUSED
6,420. The four DIFF conversions and the one REFUSED→BUILDFAIL are the honest
next-obstacle cost of unblocking the call.
