"""Toolchains for the static musl build of the Linux valdi_compiler_toolbox.

Uses the same clang (toolchains_llvm, LLVM 19.1.7) as the default Linux toolchain, pointed at a
musl sysroot assembled from pinned Alpine 3.21 packages. zig cc was tried first, but it disables
the evex512 target feature (https://github.com/ziglang/zig/issues/22046), which breaks Skia's and
xxhash's AVX-512 code paths.

Only meant for //bzl/toolbox:linux_x86_64_musl: every toolchain created here requires the
//bzl/toolbox:musl constraint, so no other build can select them.
"""

load("@toolchains_llvm//toolchain:rules.bzl", "llvm_toolchain")

_ALPINE_MIRROR = "https://dl-cdn.alpinelinux.org/alpine/v3.21/main/x86_64/"

# Pinned Alpine packages, by file name (without .apk) and sha256 of the .apk.
_ALPINE_PACKAGES = {
    "compiler-rt-19.1.4-r1": "c099604eb4395ad225ed500e7c21ef5f0c724e0b7d74b1107f826c8137407a43",
    "libc++-dev-19.1.4-r1": "abeba1b33ac193fa2e6c8843c40b92117b138d27753a68093312cf69340c3cdb",
    "libc++-static-19.1.4-r1": "cb6ff29a8c1d1b9aa91cc7b915d83861786a3d8fb3f3c9d563dde3af2baacbf1",
    "linux-headers-6.6-r1": "775cfa57ca5475d6dd87527a9889f6934e1dda11331060b7aee761d54a7c9949",
    "llvm-libunwind-dev-19.1.4-r1": "6c0a9fb759bb3b7911903e976a8ad3cea775f9269370ee290022a7c8cf3cb67a",
    "llvm-libunwind-static-19.1.4-r1": "3a08a01665ed1dca97b8d4101f7d8a99fc360b397be89db1c9bb70e1ce04398c",
    "musl-1.2.5-r12": "abfcfe822d37bb6fa621d7d682e26eba95152c642dc5619b768b4e4a9789133e",
    "musl-dev-1.2.5-r12": "0b0357736d51253ddf82a4338378848cfbbe6d695aba60cf7790423670d61b2a",
}

_COMPILER_RT_DIR = "usr/lib/llvm19/lib/clang/19/lib/x86_64-alpine-linux-musl/"

# Without a GCC installation in the sysroot, clang's Linux driver links the GCC runtime names
# (crtbeginT.o, crtend.o, -lgcc, -lgcc_eh) from the library search path. Provide them from
# compiler-rt and LLVM libunwind under those names, so plain `--sysroot` + `-static` links.
_GCC_COMPAT_FILES = {
    "usr/lib/crtbeginT.o": _COMPILER_RT_DIR + "clang_rt.crtbegin-x86_64.o",
    "usr/lib/crtend.o": _COMPILER_RT_DIR + "clang_rt.crtend-x86_64.o",
    "usr/lib/libgcc.a": _COMPILER_RT_DIR + "libclang_rt.builtins-x86_64.a",
    "usr/lib/libgcc_eh.a": "usr/lib/libunwind.a",
}

def _alpine_musl_sysroot_impl(rctx):
    for package, sha256 in rctx.attr.packages.items():
        # .apk files are concatenated gzip'd tarballs (signature, metadata, data).
        rctx.download_and_extract(
            url = rctx.attr.mirror + package + ".apk",
            sha256 = sha256,
            type = "tar.gz",
        )
    for dest, src in _GCC_COMPAT_FILES.items():
        # Copies rather than symlinks: repository symlinks are absolute paths into the output base.
        rctx.file(dest, rctx.read(src), legacy_utf8 = False)
    rctx.file("BUILD.bazel", """\
filegroup(
    name = "sysroot",
    srcs = glob(["lib/**", "usr/include/**", "usr/lib/**"], exclude = ["**/*.so", "**/*.so.*"]),
    visibility = ["//visibility:public"],
)
""")

alpine_musl_sysroot = repository_rule(
    implementation = _alpine_musl_sysroot_impl,
    attrs = {
        "mirror": attr.string(default = _ALPINE_MIRROR),
        "packages": attr.string_dict(default = _ALPINE_PACKAGES),
    },
)

# Canonical name of the sysroot repository below: toolchains_llvm resolves `sysroot` with Label()
# from its own repository, and the libc++ include path has to name it explicitly too.
_SYSROOT_REPO = "+toolbox_musl+alpine_musl_sysroot"
_MUSL_TARGET = "--target=x86_64-unknown-linux-musl"

def _toolbox_musl_impl(_module_ctx):
    alpine_musl_sysroot(name = "alpine_musl_sysroot")
    llvm_toolchain(
        name = "llvm_toolchain_musl",
        llvm_version = "19.1.7",
        sysroot = {"linux-x86_64": "@@{}//:sysroot".format(_SYSROOT_REPO)},
        # The sysroot's libc++/libc++abi, built for musl (-l:libc++.a -l:libc++abi.a).
        stdlib = {"linux-x86_64": "libc++"},
        # toolchains_llvm always targets *-linux-gnu; later flags win.
        extra_compile_flags = {"": [_MUSL_TARGET]},
        # The LLVM release's own libc++ headers come first on clang's search path and need a
        # gnu-only __config_site; use the sysroot's musl-configured headers instead.
        extra_cxx_flags = {"": [
            "-nostdinc++",
            "-isystem",
            "external/{}/usr/include/c++/v1".format(_SYSROOT_REPO),
        ]},
        extra_link_flags = {"": [_MUSL_TARGET, "-static"]},
        # Every toolchain in this repository (whatever the target pair) requires musl.
        extra_target_compatible_with = {"": ["@@//bzl/toolbox:musl"]},
    )

toolbox_musl = module_extension(implementation = _toolbox_musl_impl)
