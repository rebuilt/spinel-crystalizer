# 2026-24-11 (iteration 49): a SPLAT in call-argument position

`## NEXT` (iteration 48) chose the 16 corpus programs whose ONLY obstacle is the
bare word `SplatNode`. This note holds the probes, the design that landed, and
the rungs that stay refused.

## Probe: Crystal splats a Tuple, never an Array

    $ cat c1.cr
    values = ["a", "b"]
    words = [] of String
    words.push(*values)          # Error: argument to splat must be a tuple, not Array(String)
    $ crystal build c1.cr
    Error: argument to splat must be a tuple, not Array(String)

`f(*expr)` therefore cannot be spelled `f(*expr)` for ANY Array-valued `expr`:
Crystal's splat syntax accepts only a Tuple literal, and every Ruby array here is
emitted as an `Array(T)`. The translation must SPLICE the elements into the
argument list, which is exactly what Ruby does to the arguments.

    $ cat c3.cr
    def three(a, b, c); [a, b, c]; end
    p three(*{1, 2, 3})          # tuple splat: compiles
    p three(1, 2, 3)             # the same call after splicing

## Who is already expanded, and who is not

`csrc/analyze_desugar.c: expand_static_splat_args` rewrites `f(*literal)` into a
static-argument call ONLY when the callee is arity-modelled
(`splat_builtin_arity` / `splat_method_arity`: `puts`, `p`, `printf`,
`String#start_with?`, …); `test/case_when_splat_literal.rb` passes through that
path and prints `match`, so its emission does not even reach the Crystal
emitter's `SplatNode` arm. A splat into a USER method (`pick(*[1, 2])`) is not
expanded — `splat_method_arity` sees the user `initialize` and declines — and
neither is a literal splat into an array-literal position
(`[a, *b]`, which n720's `sp_splat_list` covers).

## The 16 sole-`SplatNode` programs and what their obstacle is

    obstacle line  callee         what it needs
    test_boxed_file_printf:16      f.printf(...)        IO#printf (variadic)  -- NOT taken: see below
    test_boxed_kernel_p_fmt:3      printf(...)          Kernel#printf (variadic) -- ditto
    test_hash_merge_except_splat:5 hs001.merge(*[{b: 2}])  Hash#merge / #except -- element is a keyword-hash
    test_issue_2869:7              printf(...)          Kernel#printf
    test_issue_2922:7              File.join(*p)        class-method on a constant path
    test_issue_3208:4              words.push(*map)     Array#push, computed map (not static)
    test_iter_cond_block_splat:8   blk(*[4, 5])         call on a BLOCK PARAMETER
    test_local_assign_in_while_cond:19  add3(*[1, 2, 3])  user method, top-level def
    test_multi_assign_splat_cond:19     join2(*[1, 2, 3]) user method, top-level def
    test_optarg_before_splat:5     opt(*[1])            user method WITH a default
    test_poly_local_hash_splat_expand:9 h.merge(*hs)    hs is a local bound from a mixed literal
    test_show_splat_in_ary_literal:5  show(*[1, 2])     user method, top-level def
    test_splat_global_toplevel_def:12  app(*[1, 2])     user method, top-level def
    test_splat_in_pattern_capture:36  when *list        `case`/`when` splat (separate rung)
    test_string_splat_global_toplevel:5 app(*[$g])      user method, top-level def
    test_track_splat_keyword:6     Track.new(*[1])      constructor arity comes from `initialize`

## What landed (phase n82)

A SPLICE, gated to the shapes whose element list and callee signature are both
statically known:

* the splatted expression is an array LITERAL, or a local whose SINGLE write is
  one (a `.freeze` on the literal is looked through, because iteration 916's
  freeze registry answers the same object);
* every element is a PURE READ when read back from that local (literal, local
  read, ivar read, constant read — the values are re-emitted at the call, so
  anything with an observable side effect would change Ruby's order);
* the read of the splatted local is not maybe-nil (Ruby's `f(*nil)` is `f()`);
* nothing MUTATES the local anywhere in the program (`a.push(4); f(*a)` must not
  splice the stale literal);
* the call has no keyword or block argument beside the splat; and the callee is
  * `cr_callee_scope_of_node`-resolved to a user method whose parameters are all
  plain positional with no default, and `required <= #spliced <= nparams`
  (Ruby's own arity rule; a splat beside other arguments keeps a named refusal
  because the pre-splice argument count cannot be checked against `nparams`), or
  * a definite Array/Hash receiver whose method Crystal also spells variadic:
  `push`/`unshift`/`concat`/`insert`/`values_at` on an Array and
  `merge`/`merge!`/`update`/`except`/`slice` on a Hash.

Measured: `test_values_at_splat` REFUSED→PASS, byte-identical to CRuby. Manifest
delta is exactly two programs; the other one is
`test_splat_into_fixed_arity_builtin`, which moves REFUSED→BUILDFAIL: its splice
(`u2.insert(1, "z")` on a `String | SpStr | Array(SpValue)` receiver) is CORRECT
— the same program with the splats replaced BY HAND by their expanded arguments
fails with the identical `sp_str_insert` overload error at
`pos = i < 0 ? n + 1 + i.to_i64 : i.to_i64` — so that build error is the parked
`insert`-on-a-union-receiver seam, not the splice.

## Rungs deliberately left refused, with the reason

1. **`Klass.new(*literal)`** — `cr_callee_scope_of_node("Track", …)` resolves to
   `Track#initialize`, whose arity is the constructor's; asking the *call name*
   whether it is positional is the wrong question. Fixing it means a
   `new`-specific arity lookup. `test_track_splat_keyword` also wants a keyword
   parameter, so it stays refused either way.
2. **A keyword-hash element** (`hs001.merge(*[{ b: 2 }])`): the element is a
   Pair/KeywordHash node whose emission inside a `[] of …` literal was not
   verified, so `cr_splat_elem_pure` refuses it.
3. **A top-level `def`** (`app(*[1, 2])`, `show(*[1, 2])`, `add3(*[…])`,
   `join2(*[…])`, `opt(*[…])`): `cr_callee_scope_of_node` does not resolve a
   bare top-level method here, so the user-method route never fires and the
   container route does not apply. That resolution, not the splat, is the rung —
   it is worth sizing on its own, because those five programs sit behind it.
4. **`when *list`** (`test_splat_in_pattern_capture`): Ruby reads an EMPTY
   splat list as a `when` that never matches; Crystal's `when` needs a value, so
   the `case` lowering needs its own empty-list rule.
5. **`printf` / `File.join` / a `Proc`-typed callee** — a call on a *constant
   path* or on a block parameter; the emitter has no static callee for them.
6. **`f(*a, b)` / `f(a, *b)`** — refused before the splice is attempted: the
   pre-splice count cannot answer Ruby's arity question, and only the analyzer
   expands a literal splat (`expand_static_splat_args`), which covers the
   arity-modelled builtins and nothing else.

Gate green: agree=132 refuse=17 diverge=0, inventory 27 rows, manifest ok for
9,159 at 2,369 emitted / 6,790 refused.
