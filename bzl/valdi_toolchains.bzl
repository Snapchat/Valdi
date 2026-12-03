# Module extension that configures the LLVM C/C++ toolchain for Valdi consumers.
#
# The Apple CC toolchain comes from apple_support's own
# apple_cc_configure_extension (see MODULE.bazel).

load(
    "@toolchains_llvm//toolchain:rules.bzl",
    "llvm_toolchain",
)

def _empty_repo_impl(repository_ctx):
    repository_ctx.file("WORKSPACE.bazel", "")
    repository_ctx.file(
        "BUILD.bazel",
        "# Placeholder kept for modules that still import this repo from valdi_toolchains.\n" +
        "# The real Apple CC toolchain comes from apple_support's apple_cc_configure_extension.\n",
    )

_empty_repo = repository_rule(implementation = _empty_repo_impl)

def _valdi_toolchains_impl(_module_ctx):
    llvm_toolchain(name = "llvm_toolchain", llvm_version = "19.1.7")

    # Published modules (e.g. Valdi_Widgets 1.0.0) still do
    #   use_repo(valdi_toolchains, "local_config_apple_cc_toolchains", "local_config_apple_cc", ...)
    #   register_toolchains("@local_config_apple_cc_toolchains//:all")
    # Keep these names resolvable as empty repos so those modules load against this Valdi;
    # a wildcard pattern over a package with no toolchain targets registers nothing.
    _empty_repo(name = "local_config_apple_cc_toolchains")
    _empty_repo(name = "local_config_apple_cc")

valdi_toolchains = module_extension(implementation = _valdi_toolchains_impl)
