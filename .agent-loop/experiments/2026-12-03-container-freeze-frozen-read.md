# Container freeze: the `frozen?` read and the remaining one-obstacle programs

Iteration 66 (phase n250), 2026-12-03.

## Hypothesis

The container-freeze model already registers a Hash/Array in the SpFrz identity
registry, checks every mutation the scan can reach, and answers `frozen?` for
object/poly/unknown receivers through the same registry. It refused every program
that both froze a container and asked `frozen?`, even when the read's receiver
was a container the registry could answer. Narrowing that veto to the receivers
the model answers should let such a program keep its freeze, and the container
read itself can be emitted as `SpFrz.frozen?`.

## Instrumentation

A local `SPFRZDBG` build printed the exact scan veto for each of the ten
one-obstacle programs named by the handoff. Results:

| program | scan blocker |
| --- | --- |
| array_concat_shared_operands | 4 `concat` mutators with impure arguments (`CallNode`), one a global read |
| cached_store_nilable_value | 2 `[]=` stores with a DYNAMIC index |
| each_with_index_map_interp_handle | only `acc << yield(x)` in the builtin enumerator template |
| obj_array_self_ref_walk | the same builtin template node |
| hash_dup_recursive_poly_param | a container `frozen?` read |
| merge_boxed_source_block_through_param | `merge!` with a block and an impure argument |
| struct_block_constant_init | `cr_inside_struct_new_block` (constant frozen in a Struct block) |
| exception_explicit_cause_replaces / modifier_rescue_keeps_cause | `freeze` on an Exception receiver, not a container |

## Named gaps (measured, not guessed)

* **Builtin-template veto.** Skipping nodes whose `node_file != 0` and whose def
  carries `node_bi` (the enumerator/enumerable templates) made both template
  programs emit. They then stopped on unrelated seams: `r[0].<<("!")` on a
  String element (the mutable-String element handle model; Crystal 1.21 has no
  `String#<<`) and `x.name` on an `SpValue` (a boxed poly receiver). That is
  two REFUSED->BUILDFAIL exposures for zero PASS, so the skip was NOT landed.
* **Impure mutator arguments.** Ruby evaluates the arguments before the
  method's frozen check; the checked spelling `SpFrz.check(recv).m(args)` runs
  the check first, so the scan still requires effect-free operands. An
  order-preserving spelling (bind receiver and arguments to temps, then check,
  then call) is the next rung.
* **Dynamic index stores.** `a[i] = v` with a dynamic `i` needs Ruby's order:
  an Integer `i < -size` is IndexError, everything else on a frozen receiver is
  FrozenError (probed on CRuby 4.0.9). A `SpFrz.check_index(o, i)` helper plus
  the same temp-binding spelling is the unblock.
* **Struct-block constant.** CRuby 4.0.9 answers
  `test/struct_block_constant_init.rb` with
  `NameError: uninitialized constant Line::FLAGS` (exit 1, empty stdout), so
  emitting the constant cannot agree; the veto stays.
* **Frozen exception + `cause:`.** CRuby raises a COPY of a frozen exception
  (`r.equal?(e)` is false) and leaves the original's cause; the errant program
  also expects `e.cause` unchanged. This needs a frozen-exception raise model,
  not a container one.
* **Container `frozen?` on a BOXED local** (`frozen_hash_keeps_freeze_when_widened`
  line 43, `d.frozen?` with `d = w.dup` typed as an SpValue) still refuses by
  name. It is the parked boxed-container model.

## Landed

1. The scan's blanket `frozen?` veto is narrowed to receivers the emitter can
   answer: a container kind, an object class, POLY or UNKNOWN. A `.freeze` CALL
   receiver is resolved with `cr_recv_ty` (the analyzer saw it as a call, so
   `comp_ntype` missed it).
2. A definite-container `clone` keeps the veto: Crystal's copy carries no frozen
   bit, so a `frozen?` read on the copy would answer false where Ruby answers the
   original's state. (`sp_clone_ic` already preserves the bit for the
   object/poly receivers it is emitted for.)
3. `frozen?` on a container receiver in a claimed program is emitted as
   `SpFrz.frozen?`, the registry the `freeze` call already fills.

## Result

Manifest delta is exactly three programs:

* `test_hash_dup_recursive_poly_param` REFUSED -> **PASS** (byte-identical to
  CRuby: `true`, `false`),
* `test_i918` REFUSED -> **PASS** (frozen Array/Hash `frozen?`, and FrozenError
  from `<<`, `push` and `[]=`),
* `test_class_new_default_frozen_empty_hash_const` REFUSED -> BUILDFAIL, a
  recorded exposure: it now stops on an unrelated class-value union `.a`
  dispatch.

A three-program targeted run is 2 PASS / 1 BUILDFAIL; 0 PASS regressions, 0 new
DIFF. Gate green (agree=177).
