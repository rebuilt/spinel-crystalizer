# 2026-11-08 — Struct#deconstruct_keys answers Ruby's member Hash

Corpus run `20261107-191646` lists `test_boxed_struct_deconstruct_keys_shared_key`
as a BUILDFAIL whose first error is `undefined method 'deconstruct_keys' for S`.

## Hypothesis

```ruby
S = Struct.new(:a, :b)
s = [S.new(1, 2), 5][0]
k = +"a"
k2 = k
k2 << ""
p s.deconstruct_keys([k])
p s.deconstruct_keys([k, :b])
```

Crystal's Struct has no `deconstruct_keys`; Ruby's `Struct#deconstruct_keys`
answers a Hash of the members the keys name (all of them for `nil`), and the
output KEY is the object given: a String key stays a String (`{"a" => 1}`), a
Symbol key a Symbol (`{b: 2}`). Measured against CRuby 4.0.6:

```
$ ruby -e 'S=Struct.new(:a,:b); s=S.new(1,2); p s.deconstruct_keys(["a"]);
           p s.deconstruct_keys([:a]); p s.deconstruct_keys(nil); p s.deconstruct_keys([1])'
{"a" => 1}
{a: 1}
{a: 1, b: 2}
{1 => 2}
```

The Integer-key form (`{1 => 2}`) is Ruby showing the key it was given for the
member it matched; the corpus shape only passes String and Symbol keys, so the
emitted helper answers TypeError for any other element (a deliberate, named
divergence for a shape the corpus does not exercise, rather than a silent
wrong answer).

## Change

- `cr_scan_struct_deconstruct` (a pre-scan like `cr_scan_random`) sets
  `uses_struct_deconstruct` when the program calls `deconstruct_keys`; a program
  that never asks pays nothing (and its structs do not change).
- Every emitted Struct with members then gets `deconstruct_keys(keys)`:
  - `nil` keys → `h[:a] = @a` … (Symbol labels);
  - an Array → per element, a Symbol arm (`case k; when :a …`) or a String /
    mutable-String arm comparing `k.to_s` and storing `h[k] = …` (the GIVEN key
    keeps its identity, so an SpStr renders as `"a" => 1`);
  - any other element or a non-Array argument raises Ruby's TypeError.
  The value type is the union of the members' declared types (the `String |
  SpStr` annotation is mirrored), and the key type is
  `(String | SpStr | Symbol)`. A member named `deconstruct_keys` shadows the
  method, as in Ruby.
- `class TypeError < Exception` is appended only when a struct body actually
  emitted the method (Crystal has no TypeError), and only if the program does
  not define one.

## Measured dead end: MatchData#deconstruct_keys

`test_matchdata_deconstruct_keys_type` is the sibling row (same method name,
`Regex::MatchData` receiver). A helper reading `m.named_captures` cannot build
Symbol keys: Crystal has no `String#to_sym` (`undefined method 'to_sym' for
String` — symbols are compile-time only). The honest form needs the pattern's
named-group list statically (from a literal regex) so the helper can emit one
`when "a" then :a` arm per group; that is a per-pattern codegen, parked for the
next turn. The helper was built, measured to fail to build, and removed.

## Result

`test_boxed_struct_deconstruct_keys_shared_key` BUILDFAIL→PASS, byte-identical
to CRuby. Manifest delta is exactly that one program (a targeted 5-program
struct subset reported it as the only transition; `test_matchdata_deconstruct_keys_type`
re-emits unchanged after the TypeError gate was narrowed to the emitted body).
No PASS regression, no new DIFF.
