# `o.class.const_defined?` folds from the object's static class (iteration
754, 2026-11-05)

## Item

`test_class_const_defined` (the remaining `const_defined?` shape).

## Measurement

```ruby
class Foo; CONST = 1; end
o = Foo.new
p o.class.const_defined?(:CONST)  # true
p o.class.const_defined?(:NOPE)   # false
p Foo.const_defined?(:CONST)      # true
p Foo.const_defined?("CONST")     # true (String name)
p Foo.const_defined?(:Foo)        # true (Object's constant, inherit=true)
```

The program was REFUSED at the `.class` call: the class shim only runs in a
render context, and as an argument to `const_defined?` the generic `.class`
spelling hits the allowlist. The receiver's object class is static, though, so
the query can be folded exactly like `Foo.const_defined?`.

## Change

In the literal `const_defined?` arm, when the receiver is
`<obj>.class` (a zero-argument `class` call) and `<obj>`'s type is a user
object, the query class becomes `ty_object_class(<obj>)` and the fold uses the
same `cr_const_visible` table (class chain + Object, String or Symbol name).
Nothing else changes.

## Result

Manifest delta exactly ONE program: `test_class_const_defined`
REFUSED→**PASS**, byte-identical to CRuby (`true,false,true,true,true`). No PASS
regression, no new DIFF. Gate green (manifest PASS, inventory PASS at 32 rows,
ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,662 /
DIFF 32 / EXITDIFF 2 / BUILDFAIL 260 / REFUSED 7,204** (the DIFF count includes
iteration 750's `test_case_when_matcher_any_subject`, row owed at adoption).
