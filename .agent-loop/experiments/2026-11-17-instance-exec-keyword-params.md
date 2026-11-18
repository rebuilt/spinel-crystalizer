# instance_eval/instance_exec keyword block parameters (Item E, slice 3c)

## Hypothesis
Ruby passes a call's literal `key:` arguments to the block as a trailing Hash and
the block's keyword parameters bind by name from it. The arm refused at
`kwn > 0`, so lifting that gate and binding each keyword from the call site
should make `test/instance_exec_kwargs.rb` byte-identical with no other program
moving.

## Probe: what the analyzer leaves in the block
`bin/spinel --dump-ast` (raw parse) shows `RequiredKeywordParameterNode name k`,
but the emitter's gate refused anyway. An env-guarded `CR_IE_DEBUG` print in
`cr_emit_bare_calls_ok`/the arm showed the emitter reads
`name = k__bp19` for the block's keyword parameters: the analyzer's block-param
shadow rename invents `<written>__bp<block>` names, so a literal comparison
against the call's `k` key never matches. `src/analyze.c` already records that
mapping and exposes `ie_kwhash_value(c, kwhash, name)` (it compares the WRITTEN
length through `block_param_written_len`), plus `ie_call_kwhash`.

## Result
Using `ie_kwhash_value` for the by-name lookup, `nt_argv_kwh` to split the
keyword hash off the positional values, and `nt_ref(kw, "value")` for an omitted
optional keyword's default, `test/instance_exec_kwargs.rb` emits
`->(k__bp19 : Int64, j__bp19 : Int64) { ... }.call(__spie0k0, __spie0k1)` and its
stdout is identical to `ruby test/instance_exec_kwargs.rb`.

Manifest delta is exactly one program (`test_instance_exec_kwargs`, REFUSED ->
PASS). The 146-program `instance_eval`/`instance_exec` family subset reads
23 PASS / 123 REFUSED (20/126 before), 0 BUILDFAIL, 0 DIFF.

## Conclusion
The rename, not the keyword binding itself, was the whole obstacle. An omitted
optional keyword's DEFAULT is evaluated in the enclosing scope (the temps are
emitted before the lambda), so a default mentioning `self`, an ivar or a bare
call is refused by `cr_ie_default_static` — probed with
`|k:, j: base|` (refused) against `|k:, j: 5|` (binds 5). The second
target (`instance_exec_builtin_receiver_method_names`) is untouched: it needs
`**h` at the call, a builtin receiver and `self.length`/`frozen?` on it.
