# 2026-12-01 — `send`/`public_send`: literal name vs the dyn-send model

## Hypothesis (from STATE's NEXT item)

The `Crystal's Object has no such method` bucket's `send` (7 sole) and
`public_send` (2 sole) programs are a *literal-name* spelling gap: an emitter
arm that rewrites `obj.send(:name, a)` to `obj.name(a)` would close them.

## Measurement 1 — what the analyzer already rewrites

A literal Symbol/String send is lowered by the analyzer before codegen:

```
$ cat /tmp/exp/sendlit/b.rb     # shop.send(:arrive), shop.public_send("customers")
$ bin/spinel --target crystal /tmp/exp/sendlit/b.rb -S | grep 'p(shop'
p(shop.arrive())
p(shop.arrive())
...
p(shop.customers())
```

So a surviving `send` at the emitter is either (a) deliberately left
(socket datagram `send`, blank-slate receiver, user-defined `send`) or
(b) a COMPUTED name, which `desugar_dynamic_send` lowers to a
`recv.m(args)` arm per candidate name stashed on the node under
`dyn_send_arms` (the C backend's `emit_dynamic_send` in `src/codegen_call.c`
turns that into a `switch` on the interned name plus `sp_raise_nomethod`).

## Measurement 2 — the nine candidate programs, by name shape

| program | send form |
|---|---|
| attr_op_write_method_value | `shop.send(m)` — block param name |
| computed_send_builtin_inherited | `s.public_send("#{q}?")` — builtin receiver |
| method_runtime_name_call | `method(name).call(..)` (lowered to a computed send) |
| poly_frozen_user_defined | `vals[..].public_send(n)` |
| range_index_anything_receiver | `send(@name)` — ivar |
| send_dead_code | `send(action, button)` — parameter, dead method |
| send_name_past_1024_receiver_names | `regs.send(name)` |
| socket_send_boxed_initialize | `pier.send("initialize", 3)` — literal |
| str_param_borrow | `[1, 2].send(ARGV.empty? ? :size : :first)` — IfNode |

Every one of the nine carries a COMPUTED name except
`socket_send_boxed_initialize` (literal), and that program's send receiver is a
mixed-literal read beside a `UDPSocket` (the `socket_send_boxed` guard leaves the
call on purpose).

So a literal-only arm buys 0 PASS over this bucket: the premise of the NEXT item
is disproved. The model that does cover seven of the nine is the analyzer's own
`dyn_send_arms` dispatch, which the Crystal emitter does not read at all
(`grep dyn_send src/codegen_crystal.c` → nothing).

## Measurement 3 — instrument the Crystal emitter (temporary `fprintf` in `cr_missing_method`)

| program | narm | name arg kind/type | receiver |
|---|---|---|---|
| attr_op_write_method_value | 7 | LocalRead TY_SYMBOL | LocalRead (class 0) |
| computed_send_builtin_inherited | 1/5/13/16/19/22/154 | CallNode/IfNode | builtin String/Array/Integer |
| method_runtime_name_call | 10, 23 | LocalRead/StringLoad TY_SYMBOL/STRING | Self/LocalRead |
| poly_frozen_user_defined | 5 | LocalRead | mixed-literal read (poly) |
| range_index_anything_receiver | 2 | InstanceVarRead TY_SYMBOL | Self |
| send_dead_code | 1 | LocalRead TY_UNKNOWN | Self |
| send_name_past_1024_receiver_names | 1030 | LocalRead | LocalRead |
| socket_send_boxed_initialize | 1 each | StringLoad | LocalRead (sock_send set) |
| str_param_borrow | 10 | IfNode TY_POLY | ArrayNode literal |

Every send with a runtime name carries `dyn_send_arms` and
`dyn_send_complete=1`; the C backend's `emit_dynamic_send` already renders it as
a switch over the interned name. The Crystal emitter read none of it.

## Landed — `cr_emit_dyn_send` (phase n158)

A `case` over the name normalized to a String, one `when "<dyn_name>"` per arm
the analyzer RESOLVED (an unresolved arm is dropped, exactly as the C backend's
`emit_dynamic_send` drops it), and Ruby's NoMethodError in the else.
Gates: no block, no `sock_send` (a datagram write, not Object#send), the
receiver and every argument after the name side-effect-free (the selected arm
re-emits them), `public_send` only on a program-object receiver whose candidate
names are all public in its chain (emitted Crystal methods carry no visibility).
A name that is neither Symbol/String/SpStr raises Ruby's TypeError from the
dispatch expression.

Measured over the nine candidates (emitted, built, diffed against CRuby):

```
attr_op_write_method_value            REFUSED -> PASS
range_index_anything_receiver         REFUSED -> PASS
send_dead_code                        REFUSED -> PASS
send_name_past_1024_receiver_names    REFUSED -> PASS   (1030 arms, 12 s build)
str_param_borrow                      REFUSED -> BUILDFAIL (union + arithmetic)
method_runtime_name_call              REFUSED (an arm needs frozen?/freeze/hash/class)
socket_send_boxed_initialize          REFUSED (sock_send)
poly_frozen_user_defined              REFUSED (public_send on a poly receiver)
computed_send_builtin_inherited       REFUSED (public_send on a builtin receiver)
```

Manifest delta is exactly those five programs (2503 emitted / 6656 refused).
The 487-program `send`-named subset re-ran: 39 PASS, 4 BUILDFAIL, 444 REFUSED —
the four gains and the one exposure, no PASS lost.

