"""Builds a binary for publishing: for a fixed target platform, whatever the command line says.

The published valdi_compiler_toolbox runs on other people's machines, so what it needs to run must
not depend on the build host: a static musl binary on Linux (//bzl/toolbox:linux_x86_64_musl), and
an explicit deployment target on macOS (otherwise it defaults to the host SDK, e.g. macOS 27 with
Xcode 27).
"""

def _dist_transition_impl(settings, attr):
    return {
        "//command_line_option:platforms": [str(attr.platform)],
        "//command_line_option:macos_minimum_os": (
            attr.macos_minimum_os or settings["//command_line_option:macos_minimum_os"]
        ),
    }

_dist_transition = transition(
    implementation = _dist_transition_impl,
    inputs = ["//command_line_option:macos_minimum_os"],
    outputs = [
        "//command_line_option:platforms",
        "//command_line_option:macos_minimum_os",
    ],
)

def _dist_binary_impl(ctx):
    # The transition is on the attribute, so `binary` is a single-element list.
    src = ctx.attr.binary[0][DefaultInfo].files_to_run.executable
    out = ctx.actions.declare_file(ctx.label.name)
    ctx.actions.symlink(output = out, target_file = src, is_executable = True)
    return [DefaultInfo(executable = out, files = depset([out]))]

dist_binary = rule(
    implementation = _dist_binary_impl,
    executable = True,
    attrs = {
        "binary": attr.label(
            cfg = _dist_transition,
            executable = True,
            mandatory = True,
        ),
        "macos_minimum_os": attr.string(
            doc = "Deployment target recorded in a macOS binary (its LC_BUILD_VERSION minos).",
        ),
        "platform": attr.label(
            mandatory = True,
            doc = "Target platform the binary is built for.",
        ),
    },
    doc = "Builds `binary` for `platform` (and `macos_minimum_os`), for publishing.",
)
