# 2026-11-15 — the zero-argument bang on a `String | SpStr` union (item (a), disproved)

Resumed-loop iteration 24 (driver iteration 16). No source change: the item's
premise does not hold, so there is nothing to refuse and nothing to emit.

## The claim being tested

`BLOCKERS.md` (row for `test/inline_block_operands_not_held`, seam 2) and
`STATE.md`'s `## NEXT` item (a) both say: *"`id(s).downcase!()` on a
`String | SpStr` value emits NATIVELY and Crystal's `String` has NO `downcase!`
… so every other zero-argument bang on a union receiver is a latent build error
today."* The prescription was a named refusal on
`!cr_read_is_spstr && !cr_value_is_spstr && !cr_read_is_spstr_param_slot &&
(cr_read_may_spstr || cr_value_may_spstr)` plus `downcase!`, `capitalize!`,
`strip!`, `chomp!`, `reverse!`, or else a six-name `sp_mut_upcase` overload
family.

## Probe 1 — Crystal monomorphizes a RESTRICTED def per call-site type

```crystal
class Foo; def downcase! : Foo?; nil; end; end
def id(v : String | Foo); v; end
f = Foo.new
pp typeof(id(f))   # => Foo
pp typeof(id("x")) # => String
```

`id(f).downcase!()` COMPILES and runs: the restriction `String | Foo` is a
check, and the call's type is the body's type for THAT instantiation. So the
forwarder shape the claim is built on — `def id(v) = v` called with an SpStr —
gives an SpStr receiver, not a union, and its native bang is SpStr's own
method. The union only appears when the *argument's* compile-time type is the
union.

## Probe 2 — the named program's real error

`bin/spinel --target crystal test/inline_block_operands_not_held.rb -S` then
`crystal build --release` fails at ONE line:

```
In t.cr:1769:13
 1769 | m__bp19 + t
Error: expected argument #1 to 'String#+' to be Char or String, not SpStr
```

Line 1773, `sp_nil_recv(id(s).downcase!(), "gsub!").gsub!("b") do … end`,
builds. Seam (2) does not exist; only seam (1) (`m + t`, the parked `String#+`
BLOCKERS entry) does.

## Probe 3 — the corpus's own build logs name no bang at all

The driver keeps its runs in `.agent-loop/corpus/<stamp>/logs/*.build` (newest
`20261115-074532`, 20,655 log files). Over every build log:

```
grep -hoE "undefined method '[^']+' for [^ ]+" logs/*.build | sort | uniq -c | sort -rn
```

— no hit for `upcase!`, `downcase!`, `capitalize!`, `strip!`, `chomp!` or
`reverse!`. Separately, of the 9,159 corpus programs, 87 mention one of the
five names and 14 of those are emitted; 10 of the 14 contain a NATIVE bang
call, and 9 of those 10 are baselined PASS (`test_bang_mutator_return_value`,
`test_bang_result_through_shared_handle`, `test_bundle_array_b`,
`test_hash_value_array_element_bang`, `test_issue_3227_container_read_mutation`,
`test_local_rebind_after_self_returning_mutator`, `test_string_chomp_bang_mutates`,
`test_string_mutation_plus`, `test_yield_receiver_builtin_reverse_bang`); the
tenth is `test_inline_block_operands_not_held`, BUILDFAIL on seam (1). Every
native bang there sits on a definite `SpStr`.

## Probe 4 — the name matrix is already honest on every slot

Three receiver shapes × nineteen bang names, emit + build + byte-compare with
CRuby (`/tmp/nix-shell.arlqqm/opencode/exp/unionbang/`):

| receiver shape | claimed names | every other name |
| --- | --- | --- |
| user-method `String \| SpStr` PARAMETER (`def show(v); v.<bang>; end`) | `strip!` `upcase!` `downcase!` `capitalize!` `chomp!` `reverse!` `clear` → PASS | `chop!` `swapcase!` `succ!` `squeeze!` `lstrip!` `rstrip!` `delete!` `tr!` `tr_s!` `delete_prefix!` `delete_suffix!` `slice!` → REFUSED |
| global slot (`$g = +"aB c"`) | `strip!` `upcase!` → emitted through `sp_glob_spstr` | `chop!` `swapcase!` `lstrip!` `delete!` `squeeze!` → REFUSED |
| reader over an ivar (`c.x.<bang>`) | `upcase!` → `sp_mut_upcase` | `strip!` `chop!` `swapcase!` `lstrip!` `delete!` `squeeze!` → REFUSED |

Plus ternary-bound locals, mixed-literal element reads, hash-value reads and
`[s, "CD"].each { |v| … }` — all REFUSED. No shape emitted a bang that failed
to build.

## Probe 5 — what DOES build-error, and where it belongs

Two shapes do build-error, and neither is a `String | SpStr` union:

```ruby
s = +"AB"
b = [s, 1][0]        # h = { :k => s, :j => 1 }; b = h[:k]
b.strip!             # b.strip!
```

Both fail with `undefined method 'strip!' for Int64 (compile-time type is
(Int64 | SpStr))` — the compile-time type is the mixed literal's element union,
which contains NO plain String. The same shape is a live corpus BUILDFAIL on a
NON-bang name: `test_boxed_transform_poly_answer` fails at
`x.strip()` with exactly that type. That is item (b)'s family (the
mutable-ELEMENT model), whose answer is a real `SpStr` element, not a refusal —
naming these today would burn the PASSes item (b) is going to collect.

## Why the six-helper alternative was not written either

`sp_mut_upcase`'s generic arm is `x.is_a?(SpStr) ? x.upcase! : nil`. For a
plain String that is already NOT Ruby's answer (Ruby answers the mutated String
and mutates every alias); cloning that shape onto five more names would spread
the same silent divergence to every receiver the new gate claims, and the
manifest shows no corpus program that needs it. Honest refusal is progress; a
hidden divergence is not.

## Conclusion

Item (a) is closed with no source change: the latent build error does not exist
(0 of 110 BUILDFAILs names a bang), the refusal would fire on nothing, and the
helper family would add a divergence for no PASS. The live union-shape build
error in this family is the mixed-literal element read
(`test_boxed_transform_poly_answer`), which belongs to item (b).
