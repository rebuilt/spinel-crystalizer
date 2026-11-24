# 2026-11-24 — an ENV store answers its argument (phase n77)

Item: `STATE.md ## NEXT` — make a call whose answer IS its argument carry that
argument's mutable-String (`SpStr`) handle to the binding. Assigned program:
`test/env_store_key_operand.rb`.

## The program's seam

```ruby
val = +"k"
r = ENV.store(val, val)          # refused: undefined method `store' for ENV
p r.equal?(val)
r << "!"                        # the mutation is visible in ENV, not in val
p ENV["k"], val
```

`## NEXT` blamed `sp_hash_store_any(ENV, …)`'s key kind. Measured: **that note is
stale** — the program refuses on `store`, not on the store route, and `[]=` with
a marked value is translated on its own line (`cr_emit_index_call`,
`sp_hash_store_any(ENV, …)`).

## Oracle and Crystal facts (probes `/tmp/opencode/env/{p1,m1,m2,m3,m4,m5}.rb`)

* CRuby: `ENV.store(k, v)` writes, **answers `v` itself** (`r.equal?(v) #=>
  true`), and mutating `r` is visible in `ENV[k]` while `val` keeps its own
  value — i.e. the environment holds a converted *copy*, so the handle must be
  kept through the binding only, not through the environment.
* `ENV[k] = nil` and `ENV.store(k, nil)` both delete the key; `ENV[k] = 5` and
  `ENV.store(k, :sym)` raise `TypeError: no implicit conversion of Integer
  (resp. Symbol) into String`.
* Crystal: `ENV.[]=(key : String, value : String | Nil)` — no `store`, and no
  `SpStr` overload of anything, so a mutable-String key or value does not build.
* A whole-helper hand patch (`/tmp/opencode/env/f3.cr`) was byte-identical to
  both CRuby and `test/env_store_key_operand.expected` before the emitter was
  touched: `true / k! / k / true`.

## Emitter change

* `cr_recv_is_env_const()` — a bare `ENV` constant read, the same name test the
  fetch arm uses.
* `sp_hash_store_any(ENV, k, v)` **stays the spelling** when the value cannot
  hold the handle, so the two baselined ENV PASSes (`test_env_delete_nil_operand`,
  `test_splat_poly_in_array_literal`) keep their old emission; when the value
  may hold it, the store routes through the gated `sp_env_store`, which converts
  key and value with `sp_env_str` and **answers the value**.
* `ENV.store(k, v)` is claimed unconditionally (the old spelling could not
  compile — Crystal has no `ENV#store`), through the same helper.
* The helper keeps Ruby's delete arm and Ruby's `TypeError` text; a name it
  cannot convert raises through `SpNamedError`, so it sets `uses_named_error`.
* Marking: `cr_value_is_spstr` answers through a `store` argument whose receiver
  is `ENV` or a hash (Ruby's `Hash#store` also answers its value), reusing the
  arm that already answers `[]=`'s value. The *scan* was deliberately **not**
  widened: `cr_scan_is_spstr` is the pre-emission pass that decides every
  `String#dup`/mutator route in a program, so widening it is a whole-corpus
  emission risk for no further gain here — the value in the target program is
  already a marked local. `cr_value_or_scan_is_spstr` gates the `[]=` route.
* ENV **reads** and `ENV.delete` keys are converted with `sp_env_str` too
  (`cr_env_key_needs_conv`): Ruby converts a key, while Crystal's `ENV` accepts
  only a `String`. Reads are never claimed as the buffer — Ruby answers a fresh
  copy — so no read arm marks anything.

## Measurement

* Manifest delta **exactly one row**: `test_env_store_key_operand` (newly
  emitted). Corpus now 2,349 emitted / 6,810 refused of 9,159.
* Targeted subset (the 4 ENV-store programs + 12 mutable-String / ENV canaries):
  PASS 12 / REFUSED 4, **no regression**; the target's stdout is byte-identical
  to CRuby's (`ko.ref`).
* `scripts/crystal_agent_gate.sh` → **GATE: green** (refusal gate 100 reject
  cases, manifest ok for 9,159, inventory ok — 27 rows for the 27 DIFFs, no row
  owed — difference ledger agree=131 refuse=17 **diverge=0**).
* HEAD after the step: **PASS 2,236 / DIFF 27 / EXITDIFF 2 / BUILDFAIL 84 /
  REFUSED 6,810** (2,235 + 1; the ENV-store siblings stay refused, so BUILDFAIL
  does not move).

## What the sibling programs still need (measured, NOT landed)

* `test/env_store_boxed_result.rb` — `objects[0].value` is a zero-argument
  READER call on a mixed array-literal element, so
  `cr_call_owned_str`'s `prog_recv` (an `NK_ConstantReadNode` or a local bound
  to a program class) never fires and the parameter stays
  `String | Int64 | Nil`. That is the parked emitted-union-member family.
* `test/env_store_masgn_result.rb` — `text = pick(ARGV.size + 1, "c" * 2)` is
  unmarked because a method whose **conditional** tail answers the handle is not
  recognised by `cr_value_is_spstr` (only a statement tail is). That is the
  next item (`## NEXT` alternative 1), a separate rung.
* `test/env_store_or_write_result.rb` — two obstacles: the same callee shape
  plus `LocalVariableOrWriteNode` (`r ||= ENV.store(k, v)`), twice in the
  program. Not this rung's scope; it keeps its named refusal.
