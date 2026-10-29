# `m[:k]` on a poly value: the MatchData heuristic and the index-dispatch gap

Date: 2026-10-29 (iteration 257)
Frontier item: the next-smallest inventoried DIFF (`test_poly_recv_hash_dup`,
one missing line — a crash).

## What the DIFF does

```ruby
module Router
  def self.match(present)
    return { controller: :a, path_params: { "id" => "7" } } if present
    nil
  end
end
m = Router.match(true)
return m[:path_params].dup if m
```

The emitter lowered `m[:path_params]` to `sp_matchdata_get(m, :path_params)`,
whose arm expects a MatchData, so the program raised `ArgumentError: undefined
method '[]'` at run time.

## Why the wrong helper is chosen

`cr_expr_may_matchdata` answers "yes" for any call named `match`/`match?` — it
cannot tell Regexp#match from a user method. `Router.match` is the program's own
class method, so the poly hash was read through the MatchData helper.

## Probe: classifying the user method

`cr_expr_may_matchdata`'s call arm was taught to ask
`cr_callee_scope_of_node(g, name, id)` and answer "no" when the call resolves to
a program-defined method (that helper also covers class-method calls through a
constant receiver, which `cr_user_method_ok` alone does not). The manifest delta
was exactly one program, and it moved the wrong way:

```
test_poly_recv_hash_dup   DIFF -> BUILDFAIL
```

With the MatchData helper gone, the read falls to the ordinary poly index path,
whose emitted type is `(Hash(String, String) | Symbol)` — the analyzer's type for
`m[:path_params]` — and `Symbol#[]` does not exist. A correct answer needs a
boxed index READ dispatcher (hash key vs array index vs MatchData group), the
mirror of the store-side `sp_send_any` work; today the three narrow heuristics
(`sp_poly_slice` for Range, `sp_matchdata_get` for a MatchData, `sp_poly_hash_index`
for a conditional hash-literal) are the only poly index forms.

Reverted: a DIFF→BUILDFAIL with no PASS is not progress, and the honest fix is
the dispatcher, not a reclassification.

No source change; the tree stays at `3a2aced18` and the gate (--fast) is green.
