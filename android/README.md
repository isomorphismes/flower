# Paired Android test builds

Run the [Flexible Pipes workflow](../.github/workflows/paired-native.yml)
against the intended Flower revision. The host prepares the pinned checkouts,
qualifies ICK and Grease, and requests the registered Android operation.
The workflow keeps the two signed APKs and the candidate evidence together.

| Phone | APK | Native library | Minimum / target API |
| --- | --- | --- | --- |
| MIRO A1 | `flower-armeabi-v7a.apk` | ELF32, ARMv7 A32 | 24 / 34 |
| MIRO C67 | `flower-arm64-v8a.apk` | ELF64, AArch64 | 24 / 34 |

Both APKs identify as `org.isomorphisms.flower`, version code 1,
version name `0.1-topology-test`, with launcher label **Flower**.
The package declares minimum SDK 24 and target SDK 34. C67 enables
the existing hold traces so its input and material checks can use this build.
The manifest comes from the same NativeActivity source as the Gradle checks.
The direct linker needs its package attribute supplied explicitly.

## Build inputs and evidence

Cat Food reads [the application contract](../ci/android-application.tsv)
and resolves a device-specific phone plan. Both target rows must be
required. Flexible Pipes passes the plan and a fresh output path to
[the application recipe](build-paired.grease), then constructs the map
and runs the independent checks. A single APK cannot satisfy this plan.

The [workflow](../.github/workflows/paired-native.yml) shows the host inputs.
Use clean checkouts outside the application tree for Lua, raylib and
rough.framebuffer. Their revisions match the application's CMake pins and
the subpixel tests. The recipe runs CMake offline in separate directories
with Ninja and Android NDK r26d (`26.3.11579264`). It strips debug and local
symbol tables, checks the exported functions and the A1 instruction state,
and calls the pinned android-NDK direct packager. Each APK must contain
only its own ABI and the exact stripped library. No DEX is needed.

The host ICK qualification at `c61e448251744a2f40ad743ebef1a027bdcd2f9d`
covers the Linux programs listed in [the compiler manifest](../ci/build-toolchain.tsv).
Android compilation against these raylib and Lua dependencies and the
NativeActivity link against Bionic and GLES still lack ICK qualification
on both ARM targets. The compiler manifest records the NDK choice for each.

The per-ABI packager receipts bind the signer, source, native library and
signed APK digests. `flower-build.tsv` binds the source and dependencies to
the Cat Food plan digest. Flexible Pipes retains the independent result.
A test build gives no evidence of device installation, update compatibility,
frame rate or physical acceptance.

## Development signer

`dev-test.jks` is Flower's deliberately public development fixture.
Both passwords are `android` and the alias is `flower-test`.
The expected certificate SHA-256 is
`0cdc0345351b88296870f277a7a7ae1709f7fbc41603a97a8ad71d5931215543`.
The pair uses this existing identity exclusively. Never use it for production.
