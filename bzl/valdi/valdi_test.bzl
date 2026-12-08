load("@bazel_skylib//rules:common_settings.bzl", "BuildSettingInfo")
load(":suffixed_deps.bzl", "get_suffixed_deps")
load(":valdi_compiled.bzl", "ValdiModuleInfo")

def _collect_target_runfiles(target):
    module = target[ValdiModuleInfo]
    module_infos = [module] + [d[ValdiModuleInfo] for d in module.deps.to_list()]

    # Extract valdi modules and source maps
    valdi_modules = [m.android_debug_valdimodule for m in module_infos if m.android_debug_valdimodule]
    source_maps = [m.android_debug_sourcemaps for m in module_infos if m.android_debug_sourcemaps]
    return valdi_modules + source_maps

def _is_test_file(f, path_to_module):
    """Check if a file is in a 'test' directory relative to the module."""

    # Simple check: file path contains /test/ segment or dirname ends with /test
    path = f.path
    return "/test/" in path or path.endswith("/test")

def _valdi_test_impl(ctx):
    standalone_binary = ctx.executable.test_binary

    path_to_module = ctx.label.package
    test_paths = [f for f in ctx.files.srcs if _is_test_file(f, path_to_module)]

    has_tests = len(test_paths) > 0

    # Check if code coverage is enabled via `bazel coverage` command or explicit flag
    code_coverage_enabled = ctx.configuration.coverage_enabled or ctx.attr.code_coverage[BuildSettingInfo].value

    # Always include standalone module runfiles
    valdimodules = _collect_target_runfiles(ctx.attr.target)
    valdimodules += _collect_target_runfiles(ctx.attr._valdi_standalone)
    runtime_files = valdimodules + ctx.files._api_version_file
    module_paths = ["--module_path {}".format(f.short_path) for f in runtime_files]

    test_script = ctx.actions.declare_file("test_wrapper.sh")
    if has_tests:
        js_engine = ctx.attr.js_engine[BuildSettingInfo].value
        cmd = "{} --js_engine {} --script_path {}".format(standalone_binary.short_path, js_engine, ctx.attr.test_runner)
        if ctx.attr.hot_reload:
            cmd += " --debugger_service --hot_reload"

        if module_paths:
            cmd += " " + " ".join(module_paths)

        cmd += " -- --allow_incomplete_test_run --include_module {}".format(ctx.attr.target[ValdiModuleInfo].name)
        cmd += " --junit_report_filename `basename $XML_OUTPUT_FILE` --junit_report_output_dir `dirname $XML_OUTPUT_FILE`"

        # Add code coverage flags when enabled
        if code_coverage_enabled:
            cmd += " --code_coverage"

            # Use COVERAGE_OUTPUT_FILE if set by Bazel (when using `bazel coverage`),
            # otherwise fallback to a file in TEST_UNDECLARED_OUTPUTS_DIR
            cmd += " --code_coverage_result \"${COVERAGE_OUTPUT_FILE:-$TEST_UNDECLARED_OUTPUTS_DIR/coverage.dat}\""
    else:
        cmd = "echo 'No tests to run'"

    ctx.actions.write(
        output = test_script,
        content = cmd,
        is_executable = True,
    )

    runfiles = ctx.runfiles(
        files = [standalone_binary] + runtime_files,
    )
    binary_info = ctx.attr.test_binary[DefaultInfo]
    runfiles = runfiles.merge(binary_info.default_runfiles).merge(binary_info.data_runfiles)

    return [DefaultInfo(executable = test_script, files = depset([standalone_binary] + runtime_files), runfiles = runfiles)]

_valdi_test = rule(
    implementation = _valdi_test_impl,
    test = True,
    fragments = ["coverage"],
    attrs = {
        "target": attr.label(
            mandatory = True,
            doc = "The target to test",
        ),
        "test_runner": attr.string(
            default = "valdi_standalone/src/TestsRunner",
            doc = "The test runner script to evaluate",
        ),
        "hot_reload": attr.bool(
            default = False,
            doc = "Whether to enable hot reload and debugger service",
        ),
        "srcs": attr.label_list(
            doc = "List of sources for this module",
            mandatory = True,
            allow_files = [".js", ".ts", ".tsx", ".json", ".bin"],
        ),
        "js_engine": attr.label(
            default = Label("@valdi//bzl/valdi:js_engine"),
            doc = "The JS engine to use to run the tests",
        ),
        "code_coverage": attr.label(
            default = Label("@valdi//bzl/valdi:code_coverage_enabled"),
            doc = "Enable code coverage collection during tests",
        ),
        "_api_version_file": attr.label(
            default = Label("//bzl/valdi:api_version_file"),
            allow_files = True,
            doc = "Optional repository API-version resource exposed to the standalone test runtime",
        ),
        "_valdi_standalone": attr.label(
            default = Label("@valdi//src/valdi_modules/src/valdi/valdi_standalone"),
            doc = "The Valdi Standalone target to be added to all Valdi targets",
        ),
        "test_binary": attr.label(
            executable = True,
            cfg = "exec",
            mandatory = True,
            doc = "A standalone executable linked with the module's native dependencies",
        ),
    },
)

def valdi_test(name, target, srcs, standalone_binary = None, **kwargs):
    """Runs a module's TypeScript tests with its native dependencies linked in.

    Args:
        name: The test target name.
        target: The compiled module under test.
        srcs: The module sources, including its test files.
        standalone_binary: A runner to use in place of the default, for a module whose specs need native
            code that the default runner does not link.
        **kwargs: Passed through to the valdi_test rule.

    By default the runner is built from the module's own native dependencies. A workspace whose specs
    require native modules that the modules do not declare can set --@valdi//bzl/valdi:shared_standalone_runner
    to run every module's tests on @valdi_toolchain//:valdi_standalone instead.
    """
    if not standalone_binary:
        native.cc_binary(
            name = name + "_standalone",
            testonly = True,
            tags = ["manual"],
            visibility = ["//visibility:private"],
            deps = get_suffixed_deps([target], "_native") + ["@valdi//valdi:valdi_standalone_main"],
        )
        standalone_binary = select({
            "@valdi//bzl/valdi:shared_standalone_runner_enabled": "@valdi_toolchain//:valdi_standalone",
            "//conditions:default": ":" + name + "_standalone",
        })
    _valdi_test(
        name = name,
        target = target,
        srcs = srcs,
        test_binary = standalone_binary,
        **kwargs
    )
