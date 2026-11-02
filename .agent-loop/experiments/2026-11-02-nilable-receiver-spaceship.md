# 2026-11-02 — a `<=>` on a nilable receiver with a user-class operand named (1 BUILDFAIL→REFUSED)

Iteration 498. Frontier: the `<=>` exposures left by iteration 496. This turn
measured the `share_strings_boxed_puts` rendering rung and the fixed-arity splat
rung, and landed the one honest refusal each probe supported.

## Landed: the nilable-receiver `<=>` with a user-class operand

`test_boxed_reopened_spaceship` (`p int_or_nil <=> Co.new`) has a NILABLE
receiver (`Int64 | Nil`) and a user-class operand. Ruby answers nil for the nil
arm and, for the non-nil arm, the receiver class's own `<=>` if it has one and
otherwise the OPERAND's (`rb_invcmp`, negated; nil when that answers nil). The
emitted value is a Crystal `T?` union, so the native call does not compile, and
the reversal protocol is not modelled. The shape is now refused by name
(BUILDFAIL→REFUSED). Measured alternative, reverted: emitting
`(x.nil? ? nil : x <=> y)` builds but DIFFs — Crystal's `Int64#<=>(Co)` resolves
to the stdlib overload returning nil, not the program's reopened
`Integer#<=>` (`7`), so the value must dispatch the user method explicitly.

## Measured and NOT taken: `test_share_strings_boxed_puts`

Three probes, each a separate piece (none landed, no status change):

1. `puts <call returning an SpStr>`: the puts arm consults `spstr_returns`, which
   does catch a method whose local is `+"a\n"`, but NOT `str = (v || TEXT).dup`
   followed by `str.gsub!`: the dup-to-SpStr binding arm requires the receiver's
   TYPE to be TY_STRING, and the analyzer leaves `(v || TEXT)` poly. So the
   mutable handle is never created and `SpStr.new(...)` is not emitted.
2. `puts [x, 8]` with an SpStr element: the `sp_puts` Array flattener routes the
   element through `puts e`, so `+"b\n"` prints an extra blank line (CRuby's
   `puts` suppresses the newline for a string that already ends with one). A
   gated SpStr arm in the flattener fixes it — a latent divergence no baselined
   PASS exercises, worth its own rung with a subset run of every program that
   prints an array.
3. The marked `(SpStr | String | Nil)` parameter must take a definite Integer for
   the program to build; today iteration 491's prune refuses that call site
   honestly.

## Measured and NOT taken: fixed-arity splat into a USER method

`test_splat_into_fixed_arity_builtin`'s only obstacle is `two(*k013)` — a splat
into a user method of known arity. Builtin calls already lower through the
analyzer's arity dispatch, and my probe shows `h.fetch(*k)`,
`a.slice(*[0, 2])` and `a.insert(*[1, :x])` all emit and run correctly. The user
method case is gated inside `analyze.c` (`splat_builtin_arity(cnm) < 0` for a
non-builtin name), so it is an ANALYZER change and needs `make test`.

## Result

Manifest delta is exactly one program (NOW-REFUSED
`test_boxed_reopened_spaceship`). No PASS lost, no new DIFF.

Gate green (`JOBS=12`, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,446**, DIFF **90**, BUILDFAIL **318**, REFUSED
**7,303**.
