# Dedicated interface dispatch checks

`bf2_interface_dispatch_check` links the dedicated production objects unchanged.
GNU ld redirects the entry call to a fixture, so `BF2::init` and the game loop never
run. Each case runs in a separate child, with core dumps disabled. The check covers:

- AI screen and world text, including coordinates, colour, layout and borrowed lines.
- Particle scale queries, cached faces, axis modifiers, opacity ordering and the skip flag.
- Projectile activation and tracer scaling through a separately queried scale observer.
- Culler insertion with identity scale and each nonidentity axis.
- Portal intersection inputs, output addresses, hit/miss handling and query order.

The text and scale observers implement the shared interfaces. The geometry fixture
models only the existing explicit table entries used by these calls. The synthetic
portal provider models only the caller-proven prefix; it establishes neither the
identity nor the complete interface of the original provider. Unused collaborators
abort. Fixtures retain their engine allocations until child exit and do not test
engine shutdown, rendered output, production geometry availability or gameplay.

Configure the `linux-x64` preset and build `bf2 bf2_interface_dispatch_check`. Run
`Code/Tests/interface_dispatch/bf2_interface_dispatch_check` under the build directory.
An optional argument selects `text`, `particle`, `projectile`, `culler` or `portal`.
Each case is also registered with CTest when `BUILD_TESTING` is enabled.

Inspect the compiler's actual calls, including cold partitions and aliases:

```sh
python3 Code/Tests/interface_dispatch/codegen.py out/build/linux-x64
```

For saved pre-change objects named `DebugRenderer.cpp.o`, `Particle.cpp.o`,
`GenericProjectile.cpp.o`, `ObjectManager.cpp.o` and `PortalManager.cpp.o`, pass their
directory and `--expect-pure`. `--output DIRECTORY` retains the bounded disassembly.
The checker requires the expected pure-virtual presence separately for all seven
methods. A successful runtime check proves synthetic dispatch only.

The original call evidence is:

| Boundary | Linux ia-32 server | BF2.exe x86 | Contract |
| --- | --- | --- | --- |
| Screen/world text | `0842E88A` +`38`, `0842E8E7` +`40` | `00818117` +`2C`, `0081814E` +`24` | Native shared writer follows RendDX9 table `1020CD10`; the original Linux writer table is unavailable. |
| Particle scale | `082090A4` | `0064A1B1` | Setter at +`10`. |
| Projectile activation/tracer scale | `082811FE`, `08281851` | `006132AA`, `006127EB` | Setter at +`10`. |
| Culler scale | `08312BB9`, `08312CD0` | `0072181D`, `007218B7` | Getter at +`14`, returning a Vec3 address. |
| Portal intersection | `08326973` | `0072E185` | +`10`, explicit receiver, four output pointers, transform/from/to pointers, Boolean, AL result. |

RendDX9's scale table `10221B74` has setter/getter targets `101AFD40`/`101AFD70`
after the four IBase methods. The original Windows dedicated portal caller at
`006EC135` also calls +`10`. Preserve `scene-portal-collider-interface` until the
provider and complete shared declaration are recovered and crossings validated.
