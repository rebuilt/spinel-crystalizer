# respond_to?(:literal) on a builtin receiver (iteration 42)

## Hypothesis

The 21 sole-obstacle programs (of the 232 carrying the
`method 'respond_to?' is not available on this receiver` refusal) can be
answered without any new runtime model: a DEFINITE builtin-kind receiver folds
from CRuby's own census (the shared `builtin_arity.inc` facts, whose rows for
a class already fold in the mixins Ruby answers through — Enumerable for
Array/Hash/Range/Dir, Comparable for String, Numeric for Integer/Float), plus
Object's generated public surface for the universal names; a BOXED/poly
receiver answers the same census at run time through per-class arrays in
`sp_respond_any`. The second argument's literal `true` adds Object's private
surface (`object_instance_method_name`: Kernel's puts/format/raise, the
initialize family) and every top-level def (a private method of Object).

## Commands and results (probe, before any source change)

1. Census completeness vs the corpus's CRuby 4.0.9 (`ruby`), per class the
   fold would claim: String 142, Integer 95, Float 71, Symbol 35, Array 143,
   Hash 123, Range 76, Time 70, NilClass 16, TrueClass 7, Regexp 18,
   MatchData 27 (minus `values_at`), Proc 21, Exception 12, Dir 73 —
   complete (every public instance method incl. inherited is either a row or
   in `object_public_method_names.inc`), EXCEPT:
   - **stdlib hooks the facts carry that plain CRuby does not answer**:
     String{parse_csv,to_json}, Integer/Float/NilClass/TrueClass/Object/
     Hash{to_json}, Array{to_csv,to_json}, Time{httpdate,rfc2822,rfc822,
     to_date,to_datetime,to_time} (the json/csv/`require "time"` extensions).
     These must be DENIED or `"x".respond_to?(:to_json)` answers true where
     CRuby (and `string_handle_assign_raise_gate`'s oracle) answers false.
   - **4.0.9 Enumerable additions the 4.0.7-generated rows lack**: `to_set`,
     `chain`, `zip` — live CRuby answers true on Array/Hash/Range/Dir
     (owner: Enumerable). The corpus asks `to_set` on Array/Hash
     (`respond_to_generated_tables` expects `[Array, "to_set", true]`), so
     these three names are PATCHED in for the four classes.
   - `MatchData#values_at` is missing from the rows (live true) — patched.
2. Bool: TrueClass and FalseClass own exactly `["&","===","^","inspect",
   "to_s","|"]` (identical, live-probed); FalseClass has no facts rows at all,
   so TY_BOOL answers from that intersection plus Object's surface.
3. The oracle answers verified against each program's `.expected`:
   `Time#succ` false (absent from rows), `Range#empty?` false (absent),
   `Integer#positive?` true (Numeric row present — an early grep missed it
   because `?` is a regex quantifier; re-checked with -F), `format` false
   without include_all and true with it, `5.respond_to?(:initialize_copy,
   true)` true / plain false, `to_json` false.
4. `respond_to_generated_tables`' boxed samples (`uniq!`, `transpose`,
   `digits`, `ceildiv`, `next_float`, `unicode_normalize`, ...) are all rows
   of their class; `:format`/`:__bivar_get` must stay false (not instance
   rows — Kernel/`__`-internal names).
5. Boxed runtime class names: `sp_ruby_class_name` answers Crystal's names —
   `Regex` for a Regexp, `SpStr` for a mutable String, `Array(Int64)`-style
   generics for containers — so the runtime arms normalise those onto the
   Ruby census names.
6. The existing `sp_respond_any` table only answers for PROGRAM classes; a
   boxed builtin value falls to `else false`, which is wrong for every
   builtin method (`respond_to_poly`'s `has_to_s("s")`, `[5,"s"][0]`'s
   `:abs`).
7. Overriding classes: a program class defining its own `respond_to?` makes
   the name table unsound for its OWN values (Ruby calls the override; the
   table lists the class's methods instead — `Shy#respond_to?` answers
   false for `:hi`, which the table lists as true). The C backend asks the
   object at run time; the Crystal backend cannot spell that dispatch
   without the value-typed model, so BOTH the boxed arm and (for the same
   reason) the fold stand down when any scope defines `respond_to?` —
   `respond_to_user_definition`'s boxed `w.respond_to?(:abs)` therefore stays
   refused, as do `boxed_respond_to_override_answers`,
   `boxed_respond_to_with_override` and (it also needs bare calls)
   `object_reopen_predicate_any_value`. `respond_to_missing?` gets the same
   stand-down (Ruby consults it for every missing name, so a table `false`
   could be wrong).
8. Builtin-kind receivers the census CANNOT claim: TY_IO (the facts rows
   live under "File" without IO's own surface — IO#read/write/close would
   fold false), TY_CLASS (the sibling class-object bucket), a rescued
   TY_EXCEPTION only when no program exception class defines the name
   (otherwise the answer is per-runtime-class: `respond_to_exception_own_class`
   stays refused), TY_ENUMERATOR/TY_RANDOM/TY_COMPLEX/etc (no complete rows).

## Conclusion

Implement, in `src/codegen_crystal.c` only (the two generated tables are
INCLUDED as data, in the analyzer's own style — no shared source change):
- a static fold for definite builtin-kind receivers (Symbol or literal-String
  name, argc 1 or 2 with a literal-bool second argument, no program
  `respond_to?`/`respond_to_missing?`, the call typed Bool);
- the same census at run time: per-class `SpRespond*` name arrays + Object's
  public surface array appended to `sp_respond_any`, with the normalised
  runtime class names;
- include_all on both folds and on the existing CONCRETE-USER arm (top-level
  defs + Object's private surface + Object's public surface, which the user
  arm also lacked: `S.new(1).respond_to?(:send)` must be true).

Expected gains (each byte-compared against its `.expected`):
respond_to_primitive, respond_to_primitives, respond_to_poly, respond_to_nil_slot,
range_respond_to_empty, time_respond_to, respond_to_send,
respond_to_toplevel_def_include_all, respond_to_static_enum_methods,
respond_to_boxed_regexp, boxed_respond_to_size_values_at,
respond_to_generated_tables, nonnumeric_reflection_sign_predicates —
with respond_to_exception_own_class, respond_to_user_definition,
boxed_respond_to_override_answers, boxed_respond_to_with_override,
io_respond_to_winsize_no_console, object_reopen_predicate_any_value,
string_handle_assign_raise_gate staying refused on their named seams (the
value-typed override model, the IO surface, bare calls, the per-class
exception dispatch).

## Measured outcome (landed)

9 REFUSED -> PASS over the 237-program `respond_to?` family subset
(`test_respond_to_primitive`, `test_respond_to_primitives`,
`test_respond_to_nil_slot`, `test_respond_to_send`, `test_time_respond_to`,
`test_nonnumeric_reflection_sign_predicates`,
`test_respond_to_static_enum_methods`,
`test_respond_to_toplevel_def_include_all`, and the un-credited
`test_instance_eval_bare_object_methods`), 0 PASS lost, 0 new DIFF, with:

- a LATENT BUG fixed on the way: iteration 812's definite-nil call arm raised
  Ruby's NoMethodError for `respond_to?` itself — a method nil HAS — so
  `x = nil; x.respond_to?(:to_a)` shipped a raise where CRuby answers true.
  The arm now hands respond_to? to the census fold.
- the analyzer's respond_to? probes WIDEN a nil local to TY_POLY, so the fold
  narrows through `cr_expr_definite_nil` (as the nil-call arm already does)
  and through a constant-index element read of an unmutated literal
  (`cr_local_literal_array` already refuses every mutator).
- 2 REFUSED -> BUILDFAIL exposures, the programs' real next seams:
  `test_boxed_respond_to_size_values_at` builds until
  `a.values_at(1)` on the poly element local (a poly `values_at` dispatch),
  and `test_poly_str_search_oint_beside_user_method` builds until the
  now-taken `String.include(SpinelAnonClass1)` branch (a dead-branch
  emission issue; Crystal type-checks the body the folded `false` leaves).
- The previously-boxed `sp_respond_any` user
  (`test_singleton_parent_object_poly_dispatch`) re-emits and stays PASS
  byte-identical.

Still refused on their named seams (measured, not retried): the union-member
shapes — `respond_to_poly` (an unannotated parameter whose call sites
disagree; the emitted Crystal param is the call-site union),
`respond_to_boxed_regexp` (a `Regexp | String` ternary phi plus a MatchData
phi), `range_respond_to_empty` (a block parameter over a mixed literal whose
members ARE enumerable), `respond_to_generated_tables` (a method-returned
element read) — are the parked union-member model; `respond_to_user_definition`
needs the boxed arm to CALL a program's own `respond_to?` (the value-typed
override model); `respond_to_exception_own_class` needs the per-class runtime
exception dispatch; `io_respond_to_winsize_no_console` needs an IO surface the
facts rows (keyed "File") do not carry; `string_handle_assign_raise_gate`
needs the bare-call fold inside a reopened Object method;
`object_reopen_predicate_any_value` needs both that and the override model.

Gate green (agree=123 refuse=16 diverge=0; the ledger's
`p "a".respond_to?(:upcase)` row promoted from expect_refuse to expect_agree).
Expected at the next adoption: PASS 2,122 / DIFF 33 / EXITDIFF 2 /
BUILDFAIL 105 / REFUSED 6,897 over 9,159 (manifest 2,261 emitted).
