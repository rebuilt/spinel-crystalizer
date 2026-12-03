# Bound-method family: per-program use census (2026-12-02, iteration 12)

Target: the 27 corpus programs (plus 2 `test/reject/` programs that are not in
the Crystal corpus) whose ONLY refusal reason at HEAD is
`method 'method' is not in the Crystal subset`.

## Method

1. `grep -rlE '\.method[ (]' test --include=*.rb` gives 165 candidates.
2. `SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal <f> -S` over all of
   them, keeping the programs whose reason SET is exactly the single literal
   `method 'method' is not in the Crystal subset` (a normalized `'X'` test also
   matched `method 'gen'`/`method 'native_obj'`, so the check is on the quoted
   name).
3. Per program, classify every `.method`/`method(` occurrence by USE.

## Result: 27 corpus programs, and their use shapes

Claimable at the bind/call seam (every use is a call or an index call):

| program | shape |
| --- | --- |
| `bound_method_single_eval` | immediate `make_worker.method(:shout).call(7)` / `[42]` |
| `bound_builtin_method_forwards_args` | immediate chains + single-write locals `m`, `sp`, `pm`, `q`, every read a `.call`/`[]` |
| `builtin_array_method_capture` | single-write locals `mget`/`mset`/`mpush`, every read is an index call |
| `call_plan_method_source` | local `m` written TWICE, every read a `.call` |
| `setter_nullable_result` | immediate `writer.method(:value=).call(x)` |

Parked (the use census rules them out; a Method VALUE is needed):

* `.arity`/`.name`/`.owner`/`.unbind`/`.receiver`/`.to_proc`/`.curry`/`.clone`/
  `.dup`/`.source_location`: `float_method_obj`, `method_obj_comparable`,
  `method_object_accessor`, `method_owner_receiver`,
  `method_receiver_equal_self`, `method_receiver_expr`,
  `method_query_leaves_target_unreached`, `numeric_method_obj`,
  `issue_3252`, `issue_3290_method_curry`, `method_name_symbol`,
  `builtin_method_block_pass`.
* stored in a container / returned: `bound_method_obj_recv`,
  `bound_method_oint_boxed_call`, `method_in_container`,
  `method_out_of_container`, `method_capture_keeps_poly_return`,
  `typed_array_adapter_method_ret` (`[sa.method(:push)][0]`).
* computed name / rescue of an undefined name: `share/dyn_name_method_obj`,
  `method_undefined_name_error`.
* a three-argument String `m.call(0, 2, 3)` whose Ruby answer is an
  ArgumentError (a direct `s[0,2,3]` does not compile): `method_call_shared_string_index_arity`.
* `&method(:m)` block pass (bare and `self.` forms): `method_obj_bare_resolves_like_call`.

`test/reject/string_method_object_mutator*` are not in the corpus list
(`crystal_corpus_list.sh` globs `test/*.rb`).

## Semantic probes (Crystal 1.21, /tmp/exp/bm/probe.cr)

```
class W; def value=(v); :ret; end; end
w = W.new
p w.value=(9)      # :ret  -- explicit setter call answers the BODY value
p w.value = 8      # :ret  -- and so does the assignment spelling
a.[]=(1, 200)      # 200
a.[](2)            # 30
5.+(2)             # 7
5.**(2)            # 25
```

So an explicit `.name=(v)` / `.[]=(i, v)` answers exactly what Ruby's
`Method#call` answers (the body's value), not the RHS -- which matters for
`setter_nullable_result`'s `writer.method(:value=).call(...)`.

## Conclusion

Rewrite at the OUTER call: when the call is `call` or `[]` and its receiver is
(a) a `<recv>.method(:lit)` node (immediate) or (b) a local whose single write
is that node and whose every read is such a call, replace the callee name and
receiver with the bound ones and let the existing call pipeline emit it. That
keeps every receiver gate, arity rule and special arm the direct call already
has, and evaluates the immediate receiver exactly once.
