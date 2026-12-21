"""
Bazel rules for invoking the Valdi compiler and generating .valdimodule and source files.

Each valdi module should have a BUILD.bazel file that invokes the valdi_module() macro
instead of invoking this rule directly. The macro invokes this rule and takes care of properly
wrapping generated artifacts.
"""

load("@bazel_skylib//lib:paths.bzl", "paths")
load("@bazel_skylib//rules:common_settings.bzl", "BuildSettingInfo")
load(
    "common.bzl",
    "ANDROID_RESOURCE_VARIANT_DIRECTORIES",
    "BUILD_DIR",
    "COMPILATION_METADATA_FILENAME",
    "IOS_API_NAME_SUFFIX",
    "IOS_DEFAULT_MODULE_NAME_PREFIX",
    "IOS_OUTPUT_BASE",
    "NODE_MODULES_BASE",
    "TYPESCRIPT_DUMPED_SYMBOLS_DIR",
    "TYPESCRIPT_GENERATED_TS_DIR",
    "base_relative_dir",
)
load(":localizable_strings.bzl", "supported_langs_mapping")
load(":valdi_paths.bzl", "get_ids_yaml_dts_path", "get_legacy_vue_srcs_dts_paths", "get_resources_dts_paths", "get_sql_dts_paths", "get_sql_js_paths", "get_strings_dts_path", "infer_base_output_dir", "output_declaration_compiled_file_path_for_source_file", "output_declaration_file_path_for_source_file", "replace_prefix", "resolve_module_dir_and_name", "resolve_relative_project_path")
load(":valdi_run_compiler.bzl", "generate_config", "resolve_compiler_executable", "run_valdi_compiler")
load(":valdi_toolchain_type.bzl", "VALDI_TOOLCHAIN_TYPE")
load(":valdi_web_workers.bzl", "validate_web_workers")

# These paths let us find/declare the expected output locations

_ANDROID_ASSETS_DIR = "assets"
_ANDROID_RESOURCES_DIR = "res"
_ANDROID_SOURCE_MAPS_DIR = "source-maps"
_ANDROID_GENERATED_SRC_DIR = "src"
_ANDROID_GENERATED_NATIVE_SRC_DIR = "native"

_IOS_ASSETS_DIR = "assets"
_IOS_SOURCE_MAPS_DIR = "source-maps"
_IOS_GENERATED_SRC_DIR = "src"
_IOS_GENERATED_NATIVE_SRC_DIR = "native"

_WEB_RESOURCES_DIR = "res"

# Kill the compiler after 15 minutes
COMPILER_TIMEOUT_SECONDS = 15 * 60
# We don't include the temporary directory here - that should only be used for hot reloading

_VALDI_BASE_MODULE_NAME = "__valdi_base__"

ValdiModuleInfo = provider(
    doc = "Outputs of valdi module compilation",
    fields = {
        "name": "The name of this valdi module. Usually it's snake_cased (e.g. your_module)",
        "deps": "The deps of the modules",
        "generated_typescript_srcs": "Generated TypeScript sources consumed by hot reload",
        "disable_annotation_processing": "When set to true, will not expect any Valdi annotation processing to occur for this module. In practice, that means that the .dumped-symbols.json output will not be created",
        "async_strict_mode": "When set to true, raise exceptions for sync calls made by native code in this module",
        "android_debug_resource_files": "Android debug resources",
        "android_release_resource_files": "Android release resources",
        "android_debug_valdimodule": "generated .valdimodule file for this Valdi module",
        "android_release_valdimodule": "generated .valdimodule file for this Valdi module",
        "android_debug_srcjar": "generated .srcjar file for this Valdi module",
        "android_release_srcjar": "generated .srcjar file for this Valdi module",
        "android_debug_nativesrc": "generated .c file containing all the generated C code",
        "android_release_nativesrc": "generated .c file containing all the generated C code",
        "android_debug_sourcemaps": "generated .map.json files for this Valdi module",
        "android_debug_sourcemap_archive": "A tree artifact containing archive of source and source maps",
        "android_release_sourcemap_archive": "A tree artifact containing archive of source and source maps",
        "prepared_upload_artifact": "Generated prepared artifact meant for uploading the assets",
        "exported_deps": "Dependencies that this module's API depends on and, as such, are exported as dependencies together with the module.",
        "ios_module_name": "The name of the iOS module based on module.yaml content",
        "ios_debug_resource_files": "iOS debug resources",
        "ios_debug_bundle_resources": "iOS debug resources bundle",
        "ios_release_resource_files": "iOS release resources",
        "ios_release_bundle_resources": "iOS release resources bundle",
        "ios_debug_valdimodule": "generated .valdimodule file for this Valdi module",
        "ios_release_valdimodule": "generated .valdimodule file for this Valdi module",
        "ios_debug_sourcemaps": "generated .map.json files for this Valdi module",
        "ios_debug_generated_hdrs": "Will contain the generated Objective-C header file, only if single_file_codegen is enabled",
        "ios_debug_generated_srcs": "A tree artifact containing all the generated objective-c/swift code",
        "ios_debug_api_generated_hdrs": "Will contain the generated Objective-C API header file, only if single_file_codegen is enabled",
        "ios_debug_api_generated_srcs": "A tree artifact containing all the generated objective-c/swift code (for the API-only module)",
        "ios_release_generated_hdrs": "Will contain the generated Objective-C header file, only if single_file_codegen is enabled",
        "ios_release_generated_srcs": "A tree artifact containing all the generated objective-c/swift code",
        "ios_release_api_generated_hdrs": "Will contain the generated Objective-C API header file, only if single_file_codegen is enabled",
        "ios_release_api_generated_srcs": "A tree artifact containing all the generated objective-c/swift code (for the API-only module)",
        "ios_debug_generated_swift_srcs": "The generated Swift source file for single_file_codegen modules with Swift output",
        "ios_release_generated_swift_srcs": "The generated Swift source file for single_file_codegen modules with Swift output",
        "ios_debug_api_generated_swift_srcs": "The generated Swift API source file for single_file_codegen modules with Swift output",
        "ios_release_api_generated_swift_srcs": "The generated Swift API source file for single_file_codegen modules with Swift output",
        "ios_debug_nativesrc": "generated .c file containing all the generated C code",
        "ios_release_nativesrc": "generated .c file containing all the generated C code",
        "cpp_srcs": "generated .cpp files containing all the generated C++ code",
        "cpp_hdrs": "generated .hpp files containing all the generated C++ header files",
        "rust_srcs": "generated Rust crate root",
        "rust_ffi_hdrs": "generated C FFI header for Rust bindings",
        "rust_link_apple_params": "Apple linker response file for Rust native modules",
        "rust_link_elf_params": "ELF linker response file for Rust native modules",
        "native_language": "language used for native code generation",
        "ios_debug_sourcemap_archive": "A tree artifact containing archive of source and source maps",
        "ios_release_sourcemap_archive": "A tree artifact containing archive of source and source maps",
        "ios_sql_assets": "generated files for .sql files for this Valdi module",
        "ios_dependency_data": "generated dependency data for this Valdi module",
        "protodecl_srcs": ".protodecl",
        "intermediates": "The intermediates files that should be used to compile another module that depends on this module",
        "base_path": "The base path to the module",
        "module_definition": "The generated content of the module definition.",
        "web_sources": "A tree artifact containing all the generated web sources",
        "web_resource_files": "Web resource files",
        "web_no_inline_images": "Whether web bundlers should emit this module's images as separate assets.",
        "web_module_file_entries": "Module file entries from source files copied to web module entry paths",
        "web_strings": "Web strings",
        "web_deps": "Web ts/js dependencies",
        "web_input_dts_files": "Input TypeScript declaration files (.d.ts) for web",
        "web_output_dts_files": "Compiler-generated TypeScript declaration files (.d.ts) for web",
        "web_register_native_module_id_overrides": "Optional dict: native implementation output path -> comma-separated module IDs. Declared by the module that owns the web implementation.",
        "web_workers": "Browser worker entry module paths.",
        "strings_dir": "The strings directory for this module (e.g. 'strings', 'src/strings', 'lib/strings'). Empty string if no strings.",
    },
)

def _valdi_compiled_impl(ctx):
    """ Invokes the Valdi compiler for a module and generates all outputs.

    Args:
        ctx: The context of the current rule invocation

    Returns:
        A list of providers consisting of:
            DefaultInfo provider with all outputs
            ValdiModuleInfo provider
    """
    validate_web_workers(ctx.attr.web_workers, str(ctx.label))

    module_name = ctx.attr.module

    directory_name = paths.basename(ctx.label.package)
    if directory_name != ctx.label.name:
        fail("Valdi module name must match the name of the directory where the valdi_module() target is defined (expected directory name '{}', found '{}')".format(ctx.label.name, directory_name))

    if not ctx.attr.single_file_codegen:
        fail("single_file_codegen=False is no longer supported. All modules must use single_file_codegen=True (COMPOSER-3173).")

    (module_yaml, module_definition) = _resolve_module_yaml(ctx, module_name)

    # NPM scoped module names are postfixed with its scope during compilation
    # to avoid namespace conflicts.
    module_scope = _get_module_scope(ctx.label.package)
    if module_scope:
        module_name += module_scope

    # Check if code coverage is enabled via `bazel coverage` command or explicit flag
    code_coverage = ctx.configuration.coverage_enabled or ctx.attr.code_coverage[BuildSettingInfo].value

    # Determine which mobile platforms the compiler should generate output for.
    # C++ is always generated (shared infrastructure); its output is separately
    # suppressed when code coverage is enabled (debug-only mode).
    target_platforms = ctx.attr.target_platforms[BuildSettingInfo].value
    enable_android = target_platforms in ("all", "android")
    enable_ios = target_platforms in ("all", "ios")

    # Global build-flavor filter. Debug-only modules (output_target != "release") always
    # emit debug as a floor regardless of these flags — that fallback lives inside
    # _append_debug_and_maybe_release so a flavor=release build applied globally still
    # produces artifacts for a module whose platform happens to be debug-only.
    output_flavor = ctx.attr.output_flavor[BuildSettingInfo].value
    if code_coverage or output_flavor == "debug":
        emit_debug = True
        emit_release = False
    elif output_flavor == "release":
        emit_debug = False
        emit_release = True
    else:
        emit_debug = True
        emit_release = True

    outputs = _invoke_valdi_compiler(ctx, module_name, module_yaml, enable_android, enable_ios, emit_debug, emit_release)

    return [
        DefaultInfo(files = depset([o for o in outputs if o.path.endswith(".valdimodule")])),
        _create_valdi_module_info(ctx, module_name, module_yaml, module_definition, outputs, code_coverage, enable_android, enable_ios, emit_debug, emit_release),
    ]

# valdi_compiled rule:
#
# Compiles a valdi module, generating:
# - a .valdimodule file asset bundle which can be included in an Android/iOS app
# - any native classes/interfaces for Android or iOS
# - a resource with images for any modules with non-downloadable images
# - compiled TypeScript declaration (.d.ts) files that can be used to compile other Valdi modules
valdi_compiled = rule(
    implementation = _valdi_compiled_impl,
    toolchains = [VALDI_TOOLCHAIN_TYPE],
    fragments = ["coverage"],
    attrs = {
        "module": attr.string(
            doc = "The module name",
            mandatory = True,
        ),
        "ids_yaml": attr.label(
            doc = "Optional ids.yaml file for this module",
            allow_single_file = ["ids.yaml"],
        ),
        "strings_dir": attr.string(
            doc = "The directory where the strings are located",
        ),
        "strings_json_srcs": attr.label_list(
            doc = "String source files for this module",
            allow_files = True,
        ),
        "android_output_target": attr.string(
            doc = "The Android build type to build for",
            mandatory = True,
            values = ["debug", "release"],
        ),
        "android_export_strings": attr.bool(
            doc = "Export Android string resources",
            default = True,
        ),
        "ios_module_name": attr.string(
            mandatory = True,
        ),
        "ios_class_prefix": attr.string(
            doc = "The class prefix for generated iOS classes",
            default = "__valdi_unset_ios_class_prefix__",
        ),
        "ios_output_target": attr.string(
            doc = "The iOS build type to build for",
            mandatory = True,
            values = ["debug", "release"],
        ),
        "compilation_mode": attr.string(
            doc = "The compilation mode to use for the module",
            mandatory = True,
            values = ["js", "js_bytecode", "native"],
        ),
        "android_class_path": attr.string(
            doc = "The class path to use on Android for generated classes",
        ),
        "srcs": attr.label_list(
            doc = "List of sources for this module",
            mandatory = True,
            allow_files = [".js", ".ts", ".tsx", ".json", ".bin"],
        ),
        "legacy_vue_srcs": attr.label_list(
            doc = "List of legacy .vue sources for this module",
            allow_files = [".vue"],
        ),
        "legacy_style_srcs": attr.label_list(
            doc = "List of legacy .css sources for this module",
            allow_files = [".css", ".scss"],
        ),
        "protodecl_srcs": attr.label_list(
            doc = "List of Protobuf files for this module",
            allow_files = [".protodecl"],
        ),
        "res": attr.label_list(
            doc = "List of resources for this module",
            allow_files = True,
        ),
        "deps": attr.label_list(
            doc = "List of other Valdi modules this module depends on",
            providers = [[ValdiModuleInfo]],
        ),
        "web_deps": attr.label_list(
            doc = "List of web dependencies for web",
        ),
        "web_register_native_module_id_overrides": attr.string_dict(
            default = {},
            doc = "Map of native implementation output path to comma-separated module IDs. Declared by the module that owns the web implementation.",
        ),
        "web_workers": attr.string_list(
            default = [],
            doc = "Browser worker entry module paths.",
        ),
        "disable_annotation_processing": attr.bool(
            doc = "When set to true, will not expect any Valdi annotation processing to occur for this module.",
            default = False,
        ),
        "async_strict_mode": attr.bool(
            doc = "When set to true, raise exceptions for sync calls made by native code in this module.",
            default = False,
        ),
        "sql_srcs": attr.label_list(
            doc = "List of SQL files for this module",
            allow_files = [".sql", ".sq", ".sqm", "sql_types.yaml", "sql_manifest.yaml"],
        ),
        "sql_db_names": attr.string_list(),
        "has_dependency_data": attr.bool(
            doc = "True if the module has associated dependency data",
            default = False,
        ),
        "downloadable_assets": attr.bool(
            doc = "Controls how module's assets are acquired: downloaded from remote asset storage or bundled with the module. NOTE: Using this feature requires configuring a remote asset storage backend (module_upload_base_url in the project config). There is currently no documentation on how to set this up, and it is not recommended for use in open source projects.",
            default = True,
        ),
        "downloadable_sources": attr.bool(
            doc = "Controls whether module sources are downloaded from remote asset storage or bundled with the module. NOTE: Using this feature requires configuring a remote asset storage backend (module_upload_base_url in the project config). There is currently no documentation on how to set this up, and it is not recommended for use in open source projects.",
            default = False,
        ),
        "strip_assets": attr.bool(
            doc = "Whether assets should be stripped from the output",
            default = False,
        ),
        "inline_assets": attr.bool(
            doc = "Sets whether assets should be bundled inline within the .valdimodule",
            default = False,
        ),
        "web_no_inline_images": attr.bool(
            doc = "Whether web bundlers should emit module images as separate assets instead of inlining them",
            default = False,
        ),
        "log_level": attr.label(
            doc = "The log level for the Valdi compiler",
            default = "@valdi//bzl/valdi:compilation_log_level",
        ),
        "localization_mode": attr.label(
            doc = "Defines how the localized strings should be processed",
            default = "@valdi//bzl/valdi:localization_mode",
        ),
        "js_bytecode_format": attr.label(
            doc = "The JavaScript Bytecode format to use for the module",
            default = "@valdi//bzl/valdi:js_bytecode_format",
        ),
        "code_coverage": attr.label(
            doc = "Enable code coverage instrumentation",
            default = "@valdi//bzl/valdi:code_coverage_enabled",
        ),
        "prepared_upload_artifact_name": attr.string(
            doc = "The name for a prepared artifact meant for uploading the assets",
        ),
        "valdi_copts": attr.string_list(
            doc = "Additional options to provide to the Valdi compiler",
        ),
        "single_file_codegen": attr.bool(
            doc = "Whether codegen should occur in a single file or one file per type",
            default = True,
        ),
        "native_language": attr.string(
            doc = "Language used for native module bindings",
            default = "cpp",
            values = ["cpp", "rust"],
        ),
        "ios_language": attr.string_list(
            doc = "The languages for iOS output (e.g., ['objc'] or ['objc', 'swift'])",
            default = ["objc"],
        ),
        "disable_code_coverage": attr.bool(
            doc = "Disable code-coverage reporting for this module",
            default = False,
        ),
        "disable_dependency_verification": attr.bool(
            doc = "Disable dependency verifications for this module",
            default = False,
        ),
        "strict_deps": attr.string(
            doc = "How strictly TS imports are checked against the module's DIRECT deps: 'off', 'warn' or 'error'. Empty means use the @valdi//bzl/valdi:strict_deps flag (default 'off').",
            default = "",
            values = ["", "off", "warn", "error"],
        ),
        "strict_deps_allowlist": attr.string_list(
            doc = "Names of modules that may be imported without being a direct dep (per-module baseline). Only used when strict deps is 'warn' or 'error'.",
            default = [],
        ),
        "_strict_deps_flag": attr.label(
            doc = "Repo-wide default for strict_deps",
            default = "@valdi//bzl/valdi:strict_deps",
        ),
        "disable_hotreload": attr.bool(
            doc = "Disable hotreload from rebuilding this module",
            default = False,
        ),
        "has_ios_exports": attr.bool(
            doc = "Whether the module has iOS native exports",
            default = True,
        ),
        "has_android_exports": attr.bool(
            doc = "Whether the module has Android native exports",
            default = True,
        ),
        "exclude_patterns": attr.string_list(
            doc = "Exclude files that match the listed patterns",
        ),
        "exclude_globs": attr.string_list(
            doc = "Exclude files that match the listed globs",
        ),
        "target_platforms": attr.label(
            doc = "Which mobile platforms to generate compiler output for. Accepts the flag at @valdi//bzl/valdi:target_platforms (values: all, android, ios). C++ output is always generated regardless of this setting. Default 'all' preserves existing behaviour.",
            default = "@valdi//bzl/valdi:target_platforms",
        ),
        "output_flavor": attr.label(
            doc = "Which build flavor(s) to emit. Accepts @valdi//bzl/valdi:output_flavor (values: all, debug, release). 'all' preserves existing behaviour — emits both debug and release variants when the module's output_target allows it. 'debug' or 'release' restricts to that single variant for release-ready modules, skipping the other to save compile time. Debug-only modules always emit debug regardless of this setting.",
            default = "@valdi//bzl/valdi:output_flavor",
        ),
        "use_explicit_image_manifest": attr.label(
            doc = "Whether to pass an explicit image asset manifest to the Valdi compiler. Accepts @valdi//bzl/valdi:use_explicit_image_manifest. Default false preserves existing compiler image discovery.",
            default = "@valdi//bzl/valdi:use_explicit_image_manifest",
        ),
        "use_external_image_processing": attr.label(
            doc = "Whether to split image variant generation into a separate ValdiProcessImages action. Accepts @valdi//bzl/valdi:use_external_image_processing. Requires use_explicit_image_manifest=true.",
            default = "@valdi//bzl/valdi:use_external_image_processing",
        ),
        # NOTE: Valdi base should probably be moved to its own directory
        "_valdi_base": attr.label(
            doc = "The base module that all Valdi modules depend on",
            default = "@valdi//modules:valdi_base",
        ),
        "_template": attr.label(
            doc = "The template config.yaml file",
            allow_single_file = True,
            default = "valdi_config.yaml.tpl",
        ),
        "_native_api_min_version": attr.label(
            default = "@valdi//bzl/valdi:native_api_min_version",
        ),
    },
)

def _invoke_valdi_compiler(ctx, module_name, module_yaml, enable_android = True, enable_ios = True, emit_debug = True, emit_release = True):
    """ Invoke valdi Compiler for the requested module.

        This function takes care of reproducing the required directory structure which Valdi expects
        (source files should live in subdirectories relative to where the config.yaml files lives, for example).

    Args:
        ctx: The context of the current rule invocation
        module_name: The name of the module to compile
        module_yaml: The module.yaml file for this module
        enable_android: Whether to generate Android outputs
        enable_ios: Whether to generate iOS outputs
        emit_debug: Whether the current build flavor wants debug artifacts
        emit_release: Whether the current build flavor wants release artifacts

    Returns:
        A list of files that are produced by the Valdi compiler
    """

    # Get command line flags
    # Set on command line as:
    # --define flag_name="flag_value"
    # Set in .bazelrc as:
    # common --define flag_name=flag_value
    module_upload_base_url = ctx.var.get("module_upload_base_url")
    enable_web = ctx.var.get("enable_web")
    disable_minify_web = ctx.var.get("disable_minify_web", False)
    worker_protocol = ctx.var.get("valdi_worker_protocol", "json")

    #############
    # 1. Generate the project config file that is currently required by the Valdi compiler.
    #    The Valdi compiler uses the project config file location as the initial base directory
    #    (the base_dir read from the config is then resolved relative to the project config file's location)
    config_yaml_file = generate_config(ctx)

    #############
    # 2. Prepare the explicit input list file for the compiler.
    (explicit_input_list_file, all_inputs, module_directory) = _prepare_explicit_input_list_file(ctx, module_yaml)
    explicit_image_asset_manifest_file = None
    declared_processed_image_files = []
    use_external_image_processing = ctx.attr.use_external_image_processing[BuildSettingInfo].value
    if ctx.attr.use_explicit_image_manifest[BuildSettingInfo].value:
        if use_external_image_processing:
            (explicit_image_asset_manifest_file, declared_processed_image_files) = _prepare_explicit_image_asset_manifest_file(ctx, module_name, module_directory, enable_android, enable_ios, bool(enable_web), ctx.attr.inline_assets, external_image_processing = True)
        else:
            (explicit_image_asset_manifest_file, _) = _prepare_explicit_image_asset_manifest_file(ctx, module_name, module_directory, enable_android, enable_ios, bool(enable_web), ctx.attr.inline_assets, external_image_processing = False)
    elif use_external_image_processing:
        fail("use_external_image_processing requires use_explicit_image_manifest")

    localization_mode = ctx.attr.localization_mode[BuildSettingInfo].value
    js_bytecode_format = ctx.attr.js_bytecode_format[BuildSettingInfo].value

    # Check if code coverage is enabled via `bazel coverage` command or explicit flag
    code_coverage = ctx.configuration.coverage_enabled or ctx.attr.code_coverage[BuildSettingInfo].value

    #############
    # 3. Gather all outputs produced by the Valdi compiler
    (base_output_dir, outputs) = _declare_compiler_outputs(ctx, module_name, module_directory, localization_mode, enable_web, code_coverage, enable_android, enable_ios, emit_debug, emit_release)

    prepared_upload_artifact_file = None
    if ctx.attr.prepared_upload_artifact_name:
        prepared_upload_artifact_file = ctx.actions.declare_file(ctx.attr.prepared_upload_artifact_name)
        outputs.append(prepared_upload_artifact_file)

    #############
    # 4. Prepare the Valdi compiler arguments
    disable_downloadable_assets = not ctx.attr.downloadable_assets

    valdi_copts = ctx.attr.valdi_copts

    if module_upload_base_url:
        # Make a mutable copy
        valdi_copts = valdi_copts[:]
        valdi_copts.append("--config-value")
        valdi_copts.append("module_upload_base_url={}".format(module_upload_base_url))

    # Compute the --output-target to pass to the compiler. This only restricts compiler
    # output when the flavor flag explicitly asks for it; "all" (the default) preserves
    # existing behaviour and still produces C++ (always release-path) for every module.
    #
    # Under flavor=release we degrade to "all" if any enabled platform on this module is
    # debug-only — otherwise the compiler would emit nothing for that platform (see
    # CompilationItem.getOutputDirectories), but _append_debug_and_maybe_release still
    # declared debug for it as a module-level floor.
    output_flavor_val = ctx.attr.output_flavor[BuildSettingInfo].value
    if code_coverage or output_flavor_val == "debug":
        compiler_output_target = "debug"
    elif output_flavor_val == "release":
        android_ready = not enable_android or ctx.attr.android_output_target == "release"
        ios_ready = not enable_ios or ctx.attr.ios_output_target == "release"
        compiler_output_target = "release" if (android_ready and ios_ready) else "all"
    else:
        compiler_output_target = "all"

    #############
    # 5a. Optionally split image generation into a separate ValdiProcessImages action.
    #     Registered before arg preparation so the manifest with embedded image sizes
    #     can be passed to the compile action instead of the original manifest.
    if declared_processed_image_files:
        manifest_with_sizes_file = _register_image_processing_action(
            ctx = ctx,
            config_yaml_file = config_yaml_file,
            explicit_image_asset_manifest_file = explicit_image_asset_manifest_file,
            declared_output_files = declared_processed_image_files,
        )
        explicit_image_asset_manifest_file = manifest_with_sizes_file

    args = _prepare_arguments(ctx.actions.args(), _compiler_log_level(ctx), localization_mode, js_bytecode_format, config_yaml_file, explicit_input_list_file, explicit_image_asset_manifest_file, module_name, base_output_dir, disable_downloadable_assets, ctx.configuration.default_shell_env, prepared_upload_artifact_file, ctx.attr.inline_assets, valdi_copts, enable_web, ctx.attr.web_register_native_module_id_overrides, disable_minify_web, code_coverage, enable_android, enable_ios, emit_debug, emit_release, compiler_output_target)

    compile_inputs = all_inputs + [config_yaml_file, explicit_input_list_file] + ([explicit_image_asset_manifest_file] if explicit_image_asset_manifest_file else [])
    if declared_processed_image_files:
        compile_inputs = compile_inputs + declared_processed_image_files

    #############
    # 5b. Set up the action that executes the Valdi compiler

    run_valdi_compiler(
        ctx = ctx,
        args = args,
        outputs = outputs,
        inputs = compile_inputs,
        mnemonic = "ValdiCompile",
        progress_message = "Compiling Valdi module: " + str(ctx.label),
        use_worker = True,
        include_client_sql_tools = False,
        worker_protocol = worker_protocol,
    )

    return outputs

def _get_direct_dependencies(file, files, module_yaml):
    """ Return a list of files that are direct dependencies of the current module.

    Args:
        file: The file struct from the ctx.attr object
        files: The files struct from the ctx.attr object
    """
    output_files = [module_yaml]

    output_files += files.srcs
    output_files += files.legacy_vue_srcs
    output_files += files.legacy_style_srcs
    output_files += files.protodecl_srcs
    output_files += files.sql_srcs
    output_files += files.strings_json_srcs
    output_files += files.res

    if file.ids_yaml:
        output_files.append(file.ids_yaml)

    return output_files

def _get_transitive_intermediates(deps):
    return [dep[ValdiModuleInfo].intermediates for dep in deps]

def build_dependency_entries(deps):
    """Build explicit_input_list entries for dependency modules.

    Args:
        deps: An iterable of targets, each providing ValdiModuleInfo.

    Returns:
        A list of dicts with module_name, module_path, module_content, and files keys.
    """
    entries = []
    for dep in deps:
        info = dep[ValdiModuleInfo]
        entries.append({
            "module_name": info.name,
            "module_path": info.base_path,
            "module_content": info.module_definition,
            "files": [],
        })
    return entries

def _resolve_valdi_base_entry(valdi_base_files, for_hotreloading):
    all_files = []
    tsconfig_file_entry = None
    for e in valdi_base_files:
        all_files.append(e)

        if e.path.endswith("/tsconfig.json"):
            if tsconfig_file_entry:
                fail("Found multiple tsconfig.json file in valdi_base target")
            tsconfig_file_entry = e

    if not tsconfig_file_entry:
        fail("Could not resolve tsconfig.json in valdi_base target")
    valdi_base_dir, _ = resolve_module_dir_and_name(tsconfig_file_entry.owner)

    resolved_files = []
    for e in all_files:
        dep_path = e.path
        relative_project_path = replace_prefix(dep_path, valdi_base_dir + "/", "")
        if for_hotreloading:
            dep_path = _resolve_hotreload_path(dep_path)[0]
        resolved_files.append({"file": dep_path, "relative_project_path": relative_project_path})

    module_definition = """
name: {}

ios:
  output_target: release

android:
  output_target: release

web:
  output_target: release

path_prefix: ''
""".format(_VALDI_BASE_MODULE_NAME)

    if for_hotreloading:
        valdi_base_dir = _resolve_hotreload_path(valdi_base_dir)[0]

    return {"module_name": _VALDI_BASE_MODULE_NAME, "module_path": valdi_base_dir, "files": resolved_files, "module_content": module_definition}

def _prepare_explicit_input_list_file(ctx, module_yaml):
    """ Write a JSON file with the list of all files that should be passed to the Valdi compiler. """

    direct_dependencies = _get_direct_dependencies(ctx.file, ctx.files, module_yaml)
    transitive_dependencies = _get_transitive_intermediates(ctx.attr.deps)

    dependencies = depset(direct = direct_dependencies, transitive = transitive_dependencies)
    dependencies_list = dependencies.to_list()

    json_entries = []
    current_files = []
    direct_module_directory = None
    current_module_directory = None
    current_module_name = None

    json_entries.append(_resolve_valdi_base_entry(ctx.files._valdi_base, False))

    for dep in dependencies_list:
        dep_path = dep.path
        file_name = paths.basename(dep_path)

        if file_name == "module.yaml":
            current_files = []

            current_module_directory, current_module_name = resolve_module_dir_and_name(dep.owner)

            if dep == module_yaml:
                direct_module_directory = current_module_directory

            scope_name = _get_module_scope(current_module_directory)
            if scope_name:
                current_module_name = current_module_name + scope_name

            json_entries.append({
                "module_name": current_module_name,
                "module_path": current_module_directory,
                "files": current_files,  # Subsequent files will append to that array reference
            })

        if not current_module_directory:
            fail("First entry in the list should be a module.yaml. Got {}".format(dep.path))
        relative_project_path = resolve_relative_project_path(dep, current_module_name, current_module_directory)

        current_files.append({"file": dep_path, "relative_project_path": relative_project_path})

    if not direct_module_directory:
        fail("Could not resolve module directory")

    explicit_input_list_file = ctx.actions.declare_file("explicit_input_list.json")

    content = json.encode_indent({"entries": json_entries}, indent = "  ")
    ctx.actions.write(output = explicit_input_list_file, content = content)

    return (explicit_input_list_file, ctx.files._valdi_base + dependencies_list, direct_module_directory)

_IOS_OUTPUT_VARIANTS = [
    {"filename_pattern": "$file@2x.png", "platform": "ios", "scale": 2.0},
    {"filename_pattern": "$file@3x.png", "platform": "ios", "scale": 3.0},
]

_ANDROID_OUTPUT_VARIANTS = [
    {"filename_pattern": "drawable-mdpi/$file.webp", "platform": "android", "scale": 1.0},
    {"filename_pattern": "drawable-hdpi/$file.webp", "platform": "android", "scale": 1.5},
    {"filename_pattern": "drawable-xhdpi/$file.webp", "platform": "android", "scale": 2.0},
    {"filename_pattern": "drawable-xxhdpi/$file.webp", "platform": "android", "scale": 3.0},
    {"filename_pattern": "drawable-xxxhdpi/$file.webp", "platform": "android", "scale": 4.0},
]

_WEB_OUTPUT_VARIANTS = [
    {"filename_pattern": "$file.png", "platform": "web", "scale": 3.0},
]

# Mirrors the inline-assets gating done by ImageVariantsFilter when
# `--image-variants-filter android=4.0;ios=3.0` is passed: keep only the
# highest scale per platform for android/ios, leave web (and any other
# platform without an explicit filter entry) untouched.
def _filter_inline_assets_output_variants(variants):
    return [
        v
        for v in variants
        if (v["platform"] == "android" and v["scale"] == 4.0) or (v["platform"] == "ios" and v["scale"] == 3.0) or v["platform"] == "web"
    ]

def _compute_image_asset_output_variants(enable_android, enable_ios, enable_web, inline_assets):
    variants = []
    if enable_ios:
        variants += _IOS_OUTPUT_VARIANTS
    if enable_android:
        variants += _ANDROID_OUTPUT_VARIANTS
    if enable_web:
        variants += _WEB_OUTPUT_VARIANTS

    if inline_assets:
        variants = _filter_inline_assets_output_variants(variants)

    return variants

def _android_image_variant_spec(directory):
    android_scales = {
        "drawable-mdpi": 1.0,
        "drawable-hdpi": 1.5,
        "drawable-xhdpi": 2.0,
        "drawable-xxhdpi": 3.0,
        "drawable-xxxhdpi": 4.0,
    }
    if directory not in android_scales:
        return None

    return {
        "filename_pattern": paths.join(directory, "$file.webp"),
        "platform": "android",
        "scale": android_scales[directory],
    }

def _image_manifest_input(resource, module_name, module_directory):
    root, ext = paths.split_extension(resource.path)
    if ext not in [".png", ".webp", ".svg", ".jpeg", ".jpg"]:
        return None

    relative_project_path = resolve_relative_project_path(resource, module_name, module_directory)
    basename = paths.basename(root)
    filename_pattern = None
    platform = None
    scale = None
    relative_project_asset_directory_path = paths.dirname(relative_project_path)

    if ext == ".svg":
        filename_pattern = "$file.svg"
        scale = 1.0
    elif ext in [".png", ".jpg", ".jpeg"]:
        if basename.endswith("@2x"):
            filename_pattern = "$file@2x" + ext
            platform = "ios"
            scale = 2.0
        elif basename.endswith("@3x"):
            filename_pattern = "$file@3x" + ext
            platform = "ios"
            scale = 3.0
        else:
            filename_pattern = "$file" + ext
            platform = "web"
            scale = 3.0
    elif ext == ".webp":
        variant_directory = paths.basename(paths.dirname(resource.path))
        variant_spec = _android_image_variant_spec(variant_directory)
        if not variant_spec:
            return None

        filename_pattern = variant_spec["filename_pattern"]
        platform = variant_spec["platform"]
        scale = variant_spec["scale"]
        relative_project_asset_directory_path = paths.dirname(paths.dirname(relative_project_path))

    asset_name = _clean_image_file_name(root)

    return {
        "asset_name": asset_name,
        "file": resource.path,
        "filename_pattern": filename_pattern,
        "platform": platform,
        "relative_project_asset_directory_path": relative_project_asset_directory_path,
        "relative_project_path": relative_project_path,
        "scale": scale,
    }

def _prepare_explicit_image_asset_manifest_file(ctx, module_name, module_directory, enable_android, enable_ios, enable_web, inline_assets, external_image_processing = False):
    """Write a JSON file with the list of image assets that should be identified by the Valdi compiler.

    When `external_image_processing` is true the manifest's per-output `file`
    entries are populated with paths declared via `ctx.actions.declare_file`,
    and those declared files are returned so the caller can register a
    `ValdiProcessImages` action that produces them.
    """

    output_variants = _compute_image_asset_output_variants(enable_android, enable_ios, enable_web, inline_assets)

    declared_output_files = []
    assets_by_key = {}
    for resource in ctx.files.res:
        input = _image_manifest_input(resource, module_name, module_directory)
        if not input:
            continue

        key = "{}\n{}\n{}".format(module_name, input["relative_project_asset_directory_path"], input["asset_name"])
        if key not in assets_by_key:
            asset_outputs = []
            for variant in output_variants:
                output_entry = dict(variant)
                if external_image_processing:
                    resolved_filename = variant["filename_pattern"].replace("$file", input["asset_name"])
                    declared_path = "{}_processed_images/{}/{}".format(ctx.label.name, input["relative_project_asset_directory_path"], resolved_filename)
                    declared_file = ctx.actions.declare_file(declared_path)
                    declared_output_files.append(declared_file)
                    output_entry["file"] = declared_file.path
                asset_outputs.append(output_entry)

            assets_by_key[key] = {
                "asset_name": input["asset_name"],
                "inputs": [],
                "module_name": module_name,
                "outputs": asset_outputs,
                "relative_project_asset_directory_path": input["relative_project_asset_directory_path"],
            }

        assets_by_key[key]["inputs"].append({
            "file": input["file"],
            "filename_pattern": input["filename_pattern"],
            "platform": input["platform"],
            "relative_project_path": input["relative_project_path"],
            "scale": input["scale"],
        })

    assets = [assets_by_key[key] for key in sorted(assets_by_key.keys())]
    explicit_image_asset_manifest_file = ctx.actions.declare_file("{}_explicit_image_asset_manifest.json".format(ctx.label.name))
    content = json.encode_indent({"assets": assets}, indent = "  ")
    ctx.actions.write(output = explicit_image_asset_manifest_file, content = content)

    return (explicit_image_asset_manifest_file, declared_output_files)

def _register_image_processing_action(ctx, config_yaml_file, explicit_image_asset_manifest_file, declared_output_files):
    """Register a ValdiProcessImages action that runs the compiler in
    `--image-processing-only` mode to generate the per-variant image files
    declared in the manifest.

    The action's inputs are intentionally restricted to the project config,
    the manifest and the image source files (`ctx.files.res`). It does NOT
    receive the explicit input list, dependency intermediates, or any TS/Vue
    sources — those would needlessly invalidate this action's cache when
    non-image files change. The `--image-processing-only` mode in the
    compiler iterates the manifest directly without going through the
    pipeline, so it doesn't need them.

    Returns the manifest-with-sizes file (a JSON copy of the manifest with pixel
    dimensions embedded per input) so that ValdiCompile can skip the toolbox
    subprocess during image identification.
    """
    args = ctx.actions.args()
    args.use_param_file("@%s", use_always = True)
    args.set_param_file_format("multiline")

    manifest_with_sizes_file = ctx.actions.declare_file("{}_explicit_image_asset_manifest_with_sizes.json".format(ctx.label.name))

    args.add("--image-processing-only")
    args.add("--config", config_yaml_file)
    args.add("--explicit-image-asset-manifest", explicit_image_asset_manifest_file)
    args.add("--image-asset-manifest-output", manifest_with_sizes_file)
    args.add("--log-level", ctx.attr.log_level[BuildSettingInfo].value)

    inputs = ctx.files.res + [config_yaml_file, explicit_image_asset_manifest_file]

    run_valdi_compiler(
        ctx = ctx,
        args = args,
        outputs = declared_output_files + [manifest_with_sizes_file],
        inputs = inputs,
        mnemonic = "ValdiProcessImages",
        progress_message = "Processing image assets for: " + str(ctx.label),
        # Image processing currently uses the same compiler binary; running with a
        # worker would be possible but the protocol assumes a worker that loops on
        # full compilations. Keep it as a one-shot action for now; revisit if action
        # startup becomes a bottleneck.
        use_worker = False,
        include_client_sql_tools = False,
    )

    return manifest_with_sizes_file

def _declare_compiler_outputs(ctx, module_name, module_directory, localization_mode, enable_web, code_coverage, enable_android = True, enable_ios = True, emit_debug = True, emit_release = True):
    files_output_paths = _get_files_output_paths(ctx, module_name, module_directory, localization_mode, enable_web, code_coverage, enable_android, enable_ios, emit_debug, emit_release)
    directories_output_paths = _get_directories_output_paths(ctx, code_coverage, enable_android, enable_ios, emit_debug, emit_release)
    outputs = []
    outputs += _declare_files(ctx, files_output_paths)
    outputs += _declare_directories(ctx, directories_output_paths)

    return (infer_base_output_dir(files_output_paths + directories_output_paths, outputs), outputs)

def _get_web_output_target(attr, force_debug):
    if force_debug or attr.android_output_target != "release" or attr.ios_output_target != "release":
        return "debug"
    return "release"

def _supports_web_release(ctx, code_coverage):
    return _get_web_output_target(ctx.attr, code_coverage or ctx.attr.output_flavor[BuildSettingInfo].value == "debug") == "release"

def _web_output_flavor(ctx, code_coverage):
    # Must equal the compiler's web_output_target (see _get_web_output_target, passed to
    # the compiler as output_target): a module emits/consumes web/release only when both
    # android and ios output_target are release and the build isn't forced to debug;
    # otherwise web/debug. Keying off output_flavor alone mis-declares web/release for
    # debug-output_target modules (e.g. jasmine), whose compiler only writes web/debug.
    return _get_web_output_target(ctx.attr, code_coverage or ctx.attr.output_flavor[BuildSettingInfo].value == "debug")

def _get_files_output_paths(ctx, module_name, module_directory, localization_mode, enable_web, code_coverage, enable_android = True, enable_ios = True, emit_debug = True, emit_release = True):
    filtered_srcs = _get_compiled_srcs(ctx)
    outputs = _get_srcs_dts_paths(filtered_srcs, module_name, module_directory)

    web_flavor = _web_output_flavor(ctx, code_coverage)
    web_res_index = 0 if web_flavor == "debug" else 1
    if enable_web:
        outputs += _get_srcs_js_paths(filtered_srcs + ctx.files.protodecl_srcs, module_name, module_directory, bool(ctx.files.res), bool(ctx.file.ids_yaml), bool(ctx.attr.strings_dir), web_flavor)
        outputs += _get_web_native_module_package_file_paths(ctx.attr.web_register_native_module_id_overrides, web_flavor)
        outputs += _get_srcs_vue_paths(ctx.files.legacy_vue_srcs, module_name, module_directory, web_flavor)
        outputs += get_sql_js_paths(ctx.attr.sql_db_names, ctx.files.sql_srcs, module_name, module_directory, web_flavor)

    outputs += get_legacy_vue_srcs_dts_paths(ctx.files.legacy_vue_srcs, module_name, module_directory)

    # When code coverage is enabled, the compiler only outputs debug builds
    android_output_target = "debug" if code_coverage else ctx.attr.android_output_target
    ios_output_target = "debug" if code_coverage else ctx.attr.ios_output_target

    if _will_generate_valdimodule(ctx):
        # Gather .valdimodule which are only generated if there are source files
        if enable_android:
            outputs = _append_debug_and_maybe_release(outputs, android_output_target, _get_android_valdi_module_paths(module_name), emit_debug, emit_release)
        if enable_ios:
            outputs = _append_debug_and_maybe_release(outputs, ios_output_target, _get_ios_valdi_module_paths(module_name), emit_debug, emit_release)

        # Gather .map.json, which are only generated if there are source files
        # Note: sourcemaps are not generated when code coverage is enabled
        if not code_coverage:
            if enable_android:
                outputs = _append_debug_and_maybe_release(outputs, android_output_target, _get_android_valdi_module_map_paths(module_name), emit_debug, emit_release)
            if enable_ios:
                outputs = _append_debug_and_maybe_release(outputs, ios_output_target, _get_ios_valdi_module_map_paths(module_name), emit_debug, emit_release)

    # Gather .c files (only if module has native exports)
    if enable_android and ctx.attr.has_android_exports:
        outputs = _append_debug_and_maybe_release(outputs, android_output_target, _get_android_generated_native_src_paths(module_name), emit_debug, emit_release)
    if enable_ios and ctx.attr.has_ios_exports:
        outputs = _append_debug_and_maybe_release(outputs, ios_output_target, _get_ios_generated_native_src_paths(ctx.attr.ios_module_name, module_name), emit_debug, emit_release)

    # tablename.d.ts files
    outputs += get_sql_dts_paths(ctx.attr.sql_db_names, ctx.files.sql_srcs, module_name, module_directory)

    # ids.d.ts
    outputs += get_ids_yaml_dts_path(TYPESCRIPT_GENERATED_TS_DIR, module_name, ctx.file.ids_yaml)

    # ids.xml
    if enable_android:
        outputs = _append_debug_and_maybe_release(outputs, android_output_target, _get_android_ids_xml_paths(module_name, ctx.file.ids_yaml), emit_debug, emit_release)

    # Strings.d.ts
    strings_json_srcs = ctx.files.strings_json_srcs
    outputs += get_strings_dts_path(TYPESCRIPT_GENERATED_TS_DIR, module_name, strings_json_srcs)

    if enable_web:
        outputs += _get_web_string_resource_paths(module_name, strings_json_srcs, ctx.attr.strings_dir)[web_res_index]

    if localization_mode == "external":
        # Android strings-xx.xml
        if enable_android:
            outputs = _append_debug_and_maybe_release(outputs, android_output_target, _get_android_string_resource_paths(module_name, strings_json_srcs), emit_debug, emit_release)

        # iOS Localizable.strings
        if enable_ios:
            outputs = _append_debug_and_maybe_release(outputs, ios_output_target, _get_ios_string_resource_paths(module_name, strings_json_srcs), emit_debug, emit_release)

    # res.d.ts
    outputs += get_resources_dts_paths(module_name, ctx.files.res)

    if ctx.files.res and not ctx.attr.downloadable_assets and not ctx.attr.strip_assets and not ctx.attr.inline_assets:
        basenames = _extract_image_resources_basenames(ctx.files.res)

        if enable_android:
            outputs = _append_debug_and_maybe_release(outputs, android_output_target, _get_android_image_resources_paths(module_name, basenames), emit_debug, emit_release)
        if enable_ios:
            outputs = _append_debug_and_maybe_release(outputs, ios_output_target, _get_ios_image_resources_paths(module_name, basenames), emit_debug, emit_release)
        if enable_web:
            renamed_resources = _extract_renamed_resources(ctx.files.res)
            outputs += _get_web_resource_paths(module_name, renamed_resources)[web_res_index]
            outputs += _get_web_generated_resource_paths(module_name, outputs)

    outputs.append(_get_dumped_compilation_metadata(module_name))

    if enable_ios and ctx.attr.has_dependency_data:
        outputs.append(_get_dependency_data_path(module_name))

    if enable_android and ctx.attr.has_android_exports:
        outputs = _append_debug_and_maybe_release(outputs, android_output_target, _get_android_generated_src(module_name), emit_debug, emit_release)
    if enable_ios and ctx.attr.has_ios_exports:
        outputs = _append_debug_and_maybe_release(outputs, ios_output_target, _get_ios_generated_src(ctx.attr.ios_module_name, ctx.attr.ios_language), emit_debug, emit_release)
        outputs = _append_debug_and_maybe_release(outputs, ios_output_target, _get_ios_generated_api_src(ctx.attr.ios_module_name, ctx.attr.ios_language), emit_debug, emit_release)

    # C++ is always generated (shared cross-platform infrastructure) because it outputs
    # to the release path regardless of --output-target. Suppressed when the compiler
    # is invoked with --output-target debug (code coverage, or output_flavor=debug),
    # since that tells the compiler to skip the release output path entirely.
    if emit_release:
        if ctx.attr.native_language == "rust":
            outputs += [_get_rust_generated_file(module_name, suffix) for suffix in [
                ".rs",
                "_ffi.h",
                "_rust_link_apple.params",
                "_rust_link_elf.params",
            ]]
        else:
            outputs += _get_cpp_generated_src(module_name)

    # Add code coverage output file
    if code_coverage:
        outputs.append("coverage/files.json")

    return outputs

def _get_directories_output_paths(ctx, code_coverage, enable_android = True, enable_ios = True, emit_debug = True, emit_release = True):
    outputs = []

    # When code coverage is enabled, the compiler only outputs debug builds
    android_output_target = "debug" if code_coverage else ctx.attr.android_output_target
    ios_output_target = "debug" if code_coverage else ctx.attr.ios_output_target

    # Android source maps.
    # Note: sourcemap directories are not created when code coverage is enabled
    if enable_android and not code_coverage:
        outputs = _append_debug_and_maybe_release(outputs, android_output_target, _get_android_source_map_dir(), emit_debug, emit_release)

    # iOS generated sources. Debug is always generated
    ios_module_name = ctx.attr.ios_module_name

    # iOS source maps.
    # Note: sourcemap directories are not created when code coverage is enabled
    if enable_ios and not code_coverage:
        outputs = _append_debug_and_maybe_release(outputs, ios_output_target, _get_ios_source_map_dir(), emit_debug, emit_release)

    # iOS SQL assets used by Buck
    if enable_ios and ctx.attr.sql_db_names:
        outputs.append(paths.join(IOS_OUTPUT_BASE, ios_module_name, "sql"))

    return outputs

def _will_generate_valdimodule(ctx):
    """ Returns true if the module is expected to generate a .valdimodule file

    Will be true if source code files are found, a source file is defined as any of .ts,
    .tsx, .js, .vue, .sql, .sq, .sqm files.

    Will be true if assets are found as well, as the module will end up having a res.js file
    generated.

    Args:
        ctx: The context of the current rule invocation
    """
    if len(ctx.files.res) > 0:
        return True
    valid_extensions = ["tsx", "ts", "js", "vue", "sql", "sq", "sqm"]
    potential_sources = ctx.files.srcs + ctx.files.legacy_vue_srcs + ctx.files.sql_srcs
    matching_files = [f for f in potential_sources if f.extension in valid_extensions and not f.basename.endswith(".d.ts")]
    module_file_entries = [
        f
        for f in ctx.files.srcs
        if (
            f.extension == "bin" or
            (f.extension == "json" and not _is_compiler_special_json_file(f))
        )
    ] + ctx.files.protodecl_srcs

    return len(matching_files) != 0 or len(module_file_entries) != 0

def _get_compiled_srcs(ctx):
    return [src for src in ctx.files.srcs if src.basename != "tsconfig.json"]

def _is_compiler_special_json_file(src):
    return (
        src.basename == "tsconfig.json" or
        src.basename == "compilation-metadata.json" or
        (src.basename.startswith("strings-") and src.basename.endswith(".json"))
    )

def _module_relative_path(ctx, src):
    rel = src.short_path
    package_prefix = ctx.label.package + "/" if ctx.label.package else ""
    if package_prefix and rel.startswith(package_prefix):
        return rel[len(package_prefix):]
    elif package_prefix:
        marker = "/" + package_prefix
        marker_index = rel.find(marker)
        if marker_index >= 0:
            return rel[marker_index + len(marker):]
        else:
            return src.basename
    else:
        return src.basename

def _collect_web_module_file_entries(ctx, module_name):
    entries = []
    inputs = []

    for src in ctx.files.srcs:
        if src.extension == "json" and not _is_compiler_special_json_file(src):
            entries.append((src, _module_relative_path(ctx, src)))
            inputs.append(src)
        elif src.extension == "bin":
            entries.append((src, _module_relative_path(ctx, src)))
            inputs.append(src)

    for src in ctx.files.protodecl_srcs:
        entries.append((src, _module_relative_path(ctx, src)))
        inputs.append(src)

    if not entries:
        return None

    outdir = ctx.actions.declare_directory("{}_web_module_file_entries".format(ctx.label.name))
    manifest = ctx.actions.declare_file("{}_web_module_file_entries.manifest".format(ctx.label.name))
    lines = []

    for src, rel in entries:
        lines.append("{}\tsrc/{}/{}".format(src.path, module_name, rel))

    ctx.actions.write(manifest, "\n".join(lines) + "\n")

    sh = ctx.actions.declare_file("{}_web_module_file_entries.sh".format(ctx.label.name))
    ctx.actions.write(
        output = sh,
        is_executable = True,
        content = """#!/usr/bin/env bash
        set -euo pipefail
        OUT="$1"; MAN="$2"
        rm -rf "$OUT"; mkdir -p "$OUT"

        while IFS=$'\\t' read -r SRC DEST; do
        [ -z "$SRC" ] && continue

        D="$OUT/$(dirname "$DEST")"
        mkdir -p "$D"
        cp -f "$SRC" "$OUT/$DEST"
        done < "$MAN"
        """,
    )

    ctx.actions.run(
        inputs = [manifest] + inputs,
        outputs = [outdir],
        tools = [sh],
        executable = sh,
        arguments = [outdir.path, manifest.path],
        progress_message = "Collecting web module file entries into {}".format(outdir.path),
    )

    return outdir

def _get_srcs_dts_paths(srcs, module_name, module_directory):
    return [
        output_declaration_file_path_for_source_file(f, module_name, module_directory)
        for f in srcs
        if f.extension in ["tsx", "ts"] and not f.basename.endswith(".d.ts")
    ]

def _get_srcs_js_paths(srcs, module_name, module_directory, has_resources, has_ids, has_strings, output_target):
    out = []

    for f in srcs:
        if _is_compiler_test_item(f, output_target):
            continue
        if f.extension in ["tsx", "ts", "js"] and not f.basename.endswith(".d.ts") and not ".spec." in f.basename:
            out.append(output_declaration_compiled_file_path_for_source_file(f, module_name, module_directory, output_target = output_target))

    # Generated by the compiler but only if there are resources
    if has_resources:
        out.append(paths.join(base_relative_dir("web", output_target, "assets"), module_name, "res.js"))

    if has_ids:
        out.append(paths.join(base_relative_dir("web", output_target, "assets"), module_name, "ids.js"))

    return out

def _is_compiler_test_item(f, output_target):
    """True if the compiler won't emit this source's web JS into output_target.

    Mirrors the compiler (CompilationItem.isTestItem, ResolveOutputPathsProcessor):
    files under the module's own test/ directory never get release outputs.
    """
    if output_target != "release":
        return False
    rel = f.short_path
    if rel.startswith("../"):
        rel = rel.split("/", 2)[2]
    package_prefix = f.owner.package + "/" if f.owner.package else ""
    if not rel.startswith(package_prefix):
        return False
    return rel[len(package_prefix):].startswith("test/")

def _get_web_native_module_package_file_paths(web_register_native_module_id_overrides, output_target):
    output_dir = base_relative_dir("web", output_target, "assets")
    out = []

    for implementation_path in web_register_native_module_id_overrides:
        for raw_module_id in web_register_native_module_id_overrides[implementation_path].split(","):
            module_id = raw_module_id.strip()
            if not module_id:
                fail("Invalid web_register_native_module_id_overrides entry for {}: module id list contains an empty value".format(implementation_path))
            out.append(paths.join(output_dir, module_id + ".js"))

    return out

def _get_srcs_vue_paths(srcs, module_name, module_directory, output_target):
    out = []

    for f in srcs:
        if _is_compiler_test_item(f, output_target):
            continue
        if f.extension in ["vue"] and not f.basename.endswith(".d.ts"):
            out.append(output_declaration_compiled_file_path_for_source_file(f, module_name, module_directory, replacement_suffix = ".vue.js", output_target = output_target))

            # The template's render code lives in the generated file, not in .vue.js.
            out.append(output_declaration_compiled_file_path_for_source_file(f, module_name, module_directory, replacement_suffix = ".vue.generated.js", output_target = output_target))

    return out

def _get_web_resource_paths(module_name, resources_basenames):
    debug_res_dir, release_res_dir = _get_web_res_dir("debug"), _get_web_res_dir("release")
    debug_images, release_images = [], []

    for basename in resources_basenames:
        debug_images.append(paths.join(debug_res_dir, module_name, "res", basename))
        release_images.append(paths.join(release_res_dir, module_name, "res", basename))

    return [debug_images, release_images]

def _get_web_generated_resource_paths(module_name, srcs):
    out = []

    for f in srcs:
        if "header." in f:
            out.append(f)

    return out

def _append_debug_and_maybe_release(lst, output_target, items_lst, emit_debug = True, emit_release = True):
    """ Append the debug and possibly release items to the list, filtered by the current build flavor.

    Args:
        lst: The list to append to
        output_target: The module's per-platform output_target attr ("debug" or "release").
            This is a module-capability value (see _generate_module_definition and
            BundleManager.parseOutputTarget in the compiler), not a build-flavor value.
            A "debug" module can never produce release artifacts, so release is never appended.
        items_lst: Array[2]: lst[0] is the debug item and lst[1] is the release item
        emit_debug: Whether the current build flavor wants debug artifacts. Overridden to True
            for debug-only modules (output_target != "release") so the build still produces
            artifacts when a flavor=release filter is applied globally to a mix of modules.
        emit_release: Whether the current build flavor wants release artifacts. Has no effect
            on debug-only modules — they cannot emit release regardless.

    Returns:
        The new list with appended item(s)
    """
    if output_target not in ["debug", "release"]:
        fail("output_target should be either 'debug' or 'release'")

    if len(items_lst) != 2:
        fail("items_lst should have exactly 2 items")

    def concat(lst, item):
        if type(item) == "list":
            return lst + item
        else:
            return lst + [item]

    debug_item, release_item = items_lst

    # Debug-only modules must always emit debug — there's no release variant to fall back to.
    if emit_debug or output_target != "release":
        lst = concat(lst, debug_item)
    if emit_release and output_target == "release":
        lst = concat(lst, release_item)
    return lst

def _get_valdimodule_file_name(module_name):
    return module_name + ".valdimodule"

def _get_valdimodule_map_file_name(module_name):
    return module_name + ".map.json"

def _get_path_to_android_asset(output_target, asset_name):
    return base_relative_dir("android", output_target, paths.join(_ANDROID_ASSETS_DIR, asset_name))

def _get_android_valdi_module_paths(module_name):
    return [
        _get_path_to_android_asset("debug", _get_valdimodule_file_name(module_name)),
        _get_path_to_android_asset("release", _get_valdimodule_file_name(module_name)),
    ]

def _get_android_valdi_module_map_paths(module_name):
    return [
        _get_path_to_android_asset("debug", _get_valdimodule_map_file_name(module_name)),
        _get_path_to_android_asset("release", _get_valdimodule_map_file_name(module_name)),
    ]

def _get_android_generated_src_dir():
    return [
        base_relative_dir("android", "debug", _ANDROID_GENERATED_SRC_DIR),
        base_relative_dir("android", "release", _ANDROID_GENERATED_SRC_DIR),
    ]

def _get_android_generated_src(module_name):
    file_path = paths.join(_ANDROID_GENERATED_SRC_DIR, "{}.kt".format(module_name))

    return [
        base_relative_dir("android", "debug", file_path),
        base_relative_dir("android", "release", file_path),
    ]

def _get_android_source_map_dir():
    return [
        base_relative_dir("android", "debug", _ANDROID_SOURCE_MAPS_DIR),
        base_relative_dir("android", "release", _ANDROID_SOURCE_MAPS_DIR),
    ]

def _get_native_module_filename(module_name):
    return "{}_native.c".format(module_name)

def _get_android_generated_native_src_paths(module_name):
    filename = _get_native_module_filename(module_name)

    return [
        base_relative_dir("android", "debug", paths.join(_ANDROID_GENERATED_NATIVE_SRC_DIR, filename)),
        base_relative_dir("android", "release", paths.join(_ANDROID_GENERATED_NATIVE_SRC_DIR, filename)),
    ]

def _get_web_generated_js_paths(module_name):
    return [
        base_relative_dir("web", "debug", "assets", module_name, "src"),
        base_relative_dir("web", "release", "assets", module_name, "src"),
    ]

def _get_ios_generated_native_src_paths(ios_module_name, module_name):
    filename = _get_native_module_filename(module_name)

    return [
        base_relative_dir("ios", "debug", paths.join(_IOS_GENERATED_NATIVE_SRC_DIR, ios_module_name, filename)),
        base_relative_dir("ios", "release", paths.join(_IOS_GENERATED_NATIVE_SRC_DIR, ios_module_name, filename)),
    ]

def _get_android_res_dir(output_target):
    return base_relative_dir("android", output_target, _ANDROID_RESOURCES_DIR)

def _get_web_res_dir(output_target):
    return base_relative_dir("web", output_target, _WEB_RESOURCES_DIR)

def _get_ios_generated_src_dir(ios_module_name):
    return [
        base_relative_dir("ios", "debug", paths.join(_IOS_GENERATED_SRC_DIR, ios_module_name)),
        base_relative_dir("ios", "release", paths.join(_IOS_GENERATED_SRC_DIR, ios_module_name)),
    ]

def _get_ios_generated_api_src_dir(ios_module_name):
    return [
        base_relative_dir("ios", "debug", paths.join(_IOS_GENERATED_SRC_DIR, ios_module_name + IOS_API_NAME_SUFFIX)),
        base_relative_dir("ios", "release", paths.join(_IOS_GENERATED_SRC_DIR, ios_module_name + IOS_API_NAME_SUFFIX)),
    ]

def _get_ios_generated_src_helper(output_target, ios_module_name, suffix, ext):
    return base_relative_dir("ios", output_target, paths.join(_IOS_GENERATED_SRC_DIR, ios_module_name + suffix, "{}.{}".format(ios_module_name + suffix, ext)))

def _get_ios_generated_src(ios_module_name, ios_language = ["objc"]):
    """Paths for single-file iOS codegen outputs.

    ObjC modules emit .h + .m; Swift modules emit .swift; hybrid (objc + swift) emit all three.
    """
    debug_srcs = []
    release_srcs = []

    if "objc" in ios_language:
        debug_srcs.extend([
            _get_ios_generated_src_helper("debug", ios_module_name, "", "h"),
            _get_ios_generated_src_helper("debug", ios_module_name, "", "m"),
        ])
        release_srcs.extend([
            _get_ios_generated_src_helper("release", ios_module_name, "", "h"),
            _get_ios_generated_src_helper("release", ios_module_name, "", "m"),
        ])

    if "swift" in ios_language:
        debug_srcs.append(_get_ios_generated_src_helper("debug", ios_module_name, "", "swift"))
        release_srcs.append(_get_ios_generated_src_helper("release", ios_module_name, "", "swift"))

    return [debug_srcs, release_srcs]

def _get_ios_generated_api_src(ios_module_name, ios_language = ["objc"]):
    """Paths for single-file iOS API (Types) codegen outputs — same ObjC vs Swift rules as _get_ios_generated_src."""
    debug_srcs = []
    release_srcs = []

    if "objc" in ios_language:
        debug_srcs.extend([
            _get_ios_generated_src_helper("debug", ios_module_name, IOS_API_NAME_SUFFIX, "h"),
            _get_ios_generated_src_helper("debug", ios_module_name, IOS_API_NAME_SUFFIX, "m"),
        ])
        release_srcs.extend([
            _get_ios_generated_src_helper("release", ios_module_name, IOS_API_NAME_SUFFIX, "h"),
            _get_ios_generated_src_helper("release", ios_module_name, IOS_API_NAME_SUFFIX, "m"),
        ])

    if "swift" in ios_language:
        debug_srcs.append(_get_ios_generated_src_helper("debug", ios_module_name, IOS_API_NAME_SUFFIX, "swift"))
        release_srcs.append(_get_ios_generated_src_helper("release", ios_module_name, IOS_API_NAME_SUFFIX, "swift"))

    return [debug_srcs, release_srcs]

def _get_cpp_generated_src_dir():
    """Get C++ generated source directory for multi-file codegen mode.

    C++ codegen always outputs to release configuration.
    """
    return base_relative_dir("cpp", "release", "src")

def _get_rust_generated_file(module_name, suffix):
    return base_relative_dir("cpp", "release", "src/valdi_modules/{}/{}{}".format(module_name, module_name, suffix))

def _get_cpp_generated_src(module_name):
    """Get C++ generated source file paths for single_file_codegen mode.

    C++ codegen always outputs to release configuration.
    """
    return [
        base_relative_dir("cpp", "release", "src/valdi_modules/{}/{}.hpp".format(module_name, module_name)),
        base_relative_dir("cpp", "release", "src/valdi_modules/{}/{}.cpp".format(module_name, module_name)),
    ]

def _get_ios_source_map_dir():
    return [
        base_relative_dir("ios", "debug", _IOS_SOURCE_MAPS_DIR),
        base_relative_dir("ios", "release", _IOS_SOURCE_MAPS_DIR),
    ]

def _get_path_to_ios_asset(output_target, asset_name):
    return base_relative_dir("ios", output_target, paths.join(_IOS_ASSETS_DIR, asset_name))

def _get_ios_valdi_module_paths(module_name):
    return [
        _get_path_to_ios_asset("debug", _get_valdimodule_file_name(module_name)),
        _get_path_to_ios_asset("release", _get_valdimodule_file_name(module_name)),
    ]

def _get_ios_valdi_module_map_paths(module_name):
    return [
        _get_path_to_ios_asset("debug", _get_valdimodule_map_file_name(module_name)),
        _get_path_to_ios_asset("release", _get_valdimodule_map_file_name(module_name)),
    ]

def _get_ios_strings_dir(output_target):
    return base_relative_dir("ios", output_target, "strings")

def _get_web_strings_dir(output_target):
    return base_relative_dir("web", output_target, "strings")

def _get_ios_bundle_dir(module_name, output_target):
    return base_relative_dir("ios", output_target, paths.join(_IOS_ASSETS_DIR, module_name + ".bundle"))

def _get_ios_debug_sourcemap_path(ios_module_name):
    return base_relative_dir("ios", "debug", paths.join(_IOS_ASSETS_DIR, _get_valdimodule_map_file_name(ios_module_name)))

def _get_android_debug_sourcemap_path(android_module_name):
    return base_relative_dir("android", "debug", paths.join(_ANDROID_ASSETS_DIR, _get_valdimodule_map_file_name(android_module_name)))

def _get_android_ids_xml_paths(module_name, ids_yaml):
    if not ids_yaml:
        return ([], [])

    ids_xml_name = "{}_ids.xml".format(module_name)

    return [
        paths.join(_get_android_res_dir("debug"), "values", ids_xml_name),
        paths.join(_get_android_res_dir("release"), "values", ids_xml_name),
    ]

def _get_android_string_resource_paths(module_name, strings_srcs):
    debug_dir, release_dir = _get_android_res_dir("debug"), _get_android_res_dir("release")

    # This has to match exportStringsFiles.ts#androidStringsXMLName in the companion
    strings_xml_name = "valdi-strings-{}.xml".format(module_name)

    debug_strings_xmls, release_strings_xml = [], []
    strings_jsons_names = [paths.basename(s.path) for s in strings_srcs]
    for strings_json in strings_jsons_names:
        (_, android_values_dir) = supported_langs_mapping[strings_json]

        debug_strings_xmls.append(paths.join(debug_dir, android_values_dir, strings_xml_name))
        release_strings_xml.append(paths.join(release_dir, android_values_dir, strings_xml_name))

    return [debug_strings_xmls, release_strings_xml]

def _get_ios_string_resource_paths(module_name, strings_srcs):
    debug_strings_dir, release_strings_dir = _get_ios_strings_dir("debug"), _get_ios_strings_dir("release")

    # This has to match exportStringsFiles.ts#iosLocalizableStringName in the companion
    string_resource_name = "valdi_modules_{}.strings".format(module_name)

    debug_strings, release_strings = [], []
    strings_jsons_names = [paths.basename(s.path) for s in strings_srcs]
    for strings_json in strings_jsons_names:
        (ios_values_dir, _) = supported_langs_mapping[strings_json]

        debug_strings.append(paths.join(debug_strings_dir, ios_values_dir, string_resource_name))
        release_strings.append(paths.join(release_strings_dir, ios_values_dir, string_resource_name))

    return [debug_strings, release_strings]

def _get_web_string_resource_paths(module_name, strings_srcs, strings_dir):
    debug_strings_dir, release_strings_dir = _get_web_strings_dir("debug"), _get_web_strings_dir("release")

    # This has to match exportStringsFiles.ts#iosLocalizableStringName in the companion
    string_resource_name = "valdi_modules_{}.strings".format(module_name)

    debug_strings, release_strings = [], []
    strings_jsons_names = [paths.basename(s.path) for s in strings_srcs]
    for strings_json in strings_jsons_names:
        debug_strings.append(paths.join("web", "debug", "assets", module_name, strings_dir, strings_json))
        release_strings.append(paths.join("web", "release", "assets", module_name, strings_dir, strings_json))

    # Grab the generated files if they exist
    if strings_dir:
        debug_strings.append(paths.join("web", "debug", "assets", module_name, "src", "Strings.js"))
        release_strings.append(paths.join("web", "release", "assets", module_name, "src", "Strings.js"))
    return [debug_strings, release_strings]

def _is_image_ext(ext):
    return ext in [".png", ".webp", ".svg", ".jpg", ".jpeg"]

def _clean_image_file_name(root):
    basename = paths.basename(root).replace("-", "_")
    if "@2x" in basename:
        basename = basename.replace("@2x", "")
    if "@3x" in basename:
        basename = basename.replace("@3x", "")

    return basename

def _extract_image_resources_basenames(resources):
    result = []
    for resource in resources:
        root, ext = paths.split_extension(resource.path)
        if not _is_image_ext(ext):
            continue

        basename = _clean_image_file_name(root)

        result.append(basename)

    return result

def _extract_renamed_resources(resources):
    result = {}
    for resource in resources:
        root, ext = paths.split_extension(resource.path)
        if not _is_image_ext(ext):
            continue

        # Android density WebP assets are not emitted as web resources by the
        # compiler, so declaring them here makes Bazel expect missing outputs.
        if ext == ".webp":
            continue

        basename = _clean_image_file_name(root)

        # The web compiler emits image resources as PNG files, including
        # source SVG/WebP/JPEG assets.
        web_name = "{}.png".format(basename)

        # This will break if there's a res/res/ folder
        subfolder = resource.path.split("res/", 1)[1] if "/res/" in resource.path else ""
        output_subfolder = paths.dirname(subfolder)
        web_path = paths.join(output_subfolder, web_name)

        result[web_path] = True
    return sorted(result.keys())

def _get_android_image_resources_paths(module_name, resources_basenames):
    debug_res_dir, release_res_dir = _get_android_res_dir("debug"), _get_android_res_dir("release")
    debug_images, release_images = [], []
    for basename in resources_basenames:
        # All files end up being converted into webp
        resource_name = "{}_{}.webp".format(module_name, basename)

        for variant in ANDROID_RESOURCE_VARIANT_DIRECTORIES:
            debug_images.append(paths.join(debug_res_dir, variant, resource_name))
            release_images.append(paths.join(release_res_dir, variant, resource_name))

    if len(resources_basenames):
        keep_filename = "valdi_{}_keep.xml".format(module_name)
        debug_images.append(paths.join(debug_res_dir, "raw", keep_filename))
        release_images.append(paths.join(release_res_dir, "raw", keep_filename))

    return [debug_images, release_images]

def _get_ios_image_resources_paths(module_name, resources_basenames):
    debug_bundle_dir, release_bundle_dir = _get_ios_bundle_dir(module_name, "debug"), _get_ios_bundle_dir(module_name, "release")

    debug_images, release_images = [], []
    for basename in resources_basenames:
        # All files end up being converted into png
        resources = [
            "{}@2x.png".format(basename),
            "{}@3x.png".format(basename),
        ]

        for resource_name in resources:
            debug_images.append(paths.join(debug_bundle_dir, resource_name))
            release_images.append(paths.join(release_bundle_dir, resource_name))

    return [debug_images, release_images]

def _get_dumped_compilation_metadata(module_name):
    return paths.join(TYPESCRIPT_DUMPED_SYMBOLS_DIR, module_name, COMPILATION_METADATA_FILENAME)

def _get_dependency_data_path(module_name):
    return base_relative_dir("ios", "metadata", "dependencyData.json")

def _declare_files(ctx, paths):
    return [ctx.actions.declare_file(path) for path in paths]

def _declare_directories(ctx, paths):
    return [ctx.actions.declare_directory(path) for path in paths]

def _prepare_arguments(args, log_level, localization_mode, js_bytecode_format, config_yaml_file, explicit_input_list_file, explicit_image_asset_manifest_file, module_name, base_output_dir, disable_downloadable_assets, shell_env, prepared_upload_artifact_file, inline_assets, additional_copts, enable_web, web_register_native_module_id_overrides, disable_minify_web, code_coverage, enable_android = True, enable_ios = True, emit_debug = True, emit_release = True, compiler_output_target = "all"):
    """ Prepare arguments for the Valdi compiler invocation. """

    args.use_param_file("@%s", use_always = True)
    args.set_param_file_format("multiline")

    args.add("--config", config_yaml_file)
    args.add("--explicit-input-list-file", explicit_input_list_file)
    if explicit_image_asset_manifest_file:
        args.add("--explicit-image-asset-manifest", explicit_image_asset_manifest_file)

    args.add("--build-dir", paths.join("$PWD", base_output_dir, BUILD_DIR))

    args.add("--module", module_name)
    args.add("--module", _VALDI_BASE_MODULE_NAME)
    args.add("--output-dumped-symbols-dir", paths.join(explicit_input_list_file.dirname, TYPESCRIPT_DUMPED_SYMBOLS_DIR))

    args.add("--only-compile-ts-for-module", module_name)
    args.add("--only-process-resources-for-module", module_name)
    args.add("--only-generate-native-code-for-module", module_name)
    args.add("--only-focus-processing-for-module", module_name)
    args.add("--ts-emit-declaration-files")
    args.add("--ts-keep-comments")

    if localization_mode == "inline":
        args.add("--inline-translations")

    if code_coverage:
        args.add("--code-coverage")

        # Force compiler to only generate debug outputs when code coverage is enabled
        args.add("--output-target", "debug")
    elif compiler_output_target != "all":
        args.add("--output-target", compiler_output_target)

    # args.add("--ts-skip-verifying-imports")
    args.add("--disable-disk-cache")
    args.add("--skip-remove-orphan-files")

    args.add("--log-level", log_level)
    args.add("--compile")
    if enable_android:
        args.add("--android")
    if enable_ios:
        args.add("--ios")

    if enable_web:
        args.add("--web")
        for implementation_path in web_register_native_module_id_overrides:
            override_raw = web_register_native_module_id_overrides[implementation_path]
            args.add("--web-register-native-module-id-override", "{}={}".format(implementation_path, override_raw))

        # Always disable minification for web — webpack handles its own minification.
        # This preserves @valdi-require comment annotations for the Python transform.
        args.add("--disable-minify-web")

    # Allow to pass the timeout via --action_env parameter
    args.add("--timeout", shell_env.get("VALDI_COMPILER_TIMEOUT_SECONDS", COMPILER_TIMEOUT_SECONDS))

    # Disable concurrency, to free CPU cores to do the actual build.
    # Valdi compiler is fast enough to keep up with Bazel parallelization.
    args.add("--disable-concurrency")

    if prepared_upload_artifact_file:
        args.add("--prepared-upload-artifact-output", prepared_upload_artifact_file.path)

    # Configure compilation
    # TODO: should we create a Bazel rule for this configuration?
    args.add("--config-value", "build_dir=" + explicit_input_list_file.dirname)
    args.add("--config-value", "project_name=" + module_name)
    args.add("--config-value", "build_file_generation_enabled=false")

    # Android
    if enable_android:
        args.add("--config-value", "android.codegen_enabled=true")
        args.add("--config-value", "android.output.base={}".format(paths.join("$PWD", base_output_dir, "android")))
        args.add("--config-value", "android.output.debug_path=debug")
        args.add("--config-value", "android.output.release_path=release")
        args.add("--config-value", "android.output.metadata_path=.")
        args.add("--config-value", "android.output.build_file_enabled=false")
        if js_bytecode_format != "none":
            args.add("--config-value", "android.js_bytecode_format={}".format(js_bytecode_format))
    else:
        args.add("--config-value", "android.codegen_enabled=false")

    # iOS
    if enable_ios:
        args.add("--config-value", "ios.codegen_enabled=true")
        args.add("--config-value", "ios.default_module_name_prefix=" + IOS_DEFAULT_MODULE_NAME_PREFIX)
        args.add("--config-value", "ios.output.base={}".format(paths.join("$PWD", base_output_dir, "ios")))
        args.add("--config-value", "ios.output.debug_path=debug")
        args.add("--config-value", "ios.output.release_path=release")
        args.add("--config-value", "ios.output.metadata_path=metadata")
        args.add("--config-value", "ios.output.build_file_enabled=false")
    else:
        args.add("--config-value", "ios.codegen_enabled=false")

    # C++
    args.add("--config-value", "cpp.codegen_enabled=true")
    args.add("--config-value", "cpp.output.base={}".format(paths.join("$PWD", base_output_dir, "cpp")))
    args.add("--config-value", "cpp.output.debug_path=debug")
    args.add("--config-value", "cpp.output.release_path=release")
    args.add("--config-value", "cpp.output.metadata_path=.")

    # Web
    if enable_web:
        args.add("--config-value", "web.output.base={}".format(paths.join("$PWD", base_output_dir, "web")))
        args.add("--config-value", "web.output.debug_path=debug")
        args.add("--config-value", "web.output.release_path=release")
        args.add("--config-value", "web.output.metadata_path=metadata")

    # Code Coverage
    if code_coverage:
        args.add("--config-value", "instrumented_files_result={}".format(
            paths.join("$PWD", base_output_dir, "coverage/files.json"),
        ))

    if disable_downloadable_assets:
        args.add("--disable-downloadable-modules")

    if inline_assets:
        args.add("--inline-assets")

        # Limit to only the highest variant, mostly to limit valdimodule size, we don't need
        # more at the moment.
        args.add("--image-variants-filter", "android=4.0;ios=3.0")

    for additional_copt in additional_copts:
        args.add(additional_copt)

    return args

def _compress_generated_android_srcs(ctx, module_name, outputs, effective_android_output_target):
    """ Compress the generated Android sources into .srcjar files.

    Args:
        ctx: The context of the current rule invocation
        module_name: The name of the module to compile
        outputs(List[File]): The list of outputs produce by the Valdi compiler
        effective_android_output_target: The set of variants declared for Android — a subset
            of {"debug", "release"}. Must match what _append_debug_and_maybe_release declared
            for Android on this module so the srcjar zips find their source directories.
    """
    result = []

    debug_path, release_path = _get_android_generated_src_dir()
    directories = [f for f in outputs if f.is_directory]

    if "debug" in effective_android_output_target:
        debug_dir = [d for d in directories if d.path.endswith(debug_path)][0]

        # TODO: perhaps we should let compiler generate srcjars for us?
        debug_srcjar = ctx.actions.declare_file("{}.debug.srcjar".format(module_name))
        _zip_dir(ctx, debug_dir, debug_srcjar)
        result.append(debug_srcjar)

    if "release" in effective_android_output_target:
        release_dir = [d for d in directories if d.path.endswith(release_path)][0]
        release_srcjar = ctx.actions.declare_file("{}.release.srcjar".format(module_name))
        _zip_dir(ctx, release_dir, release_srcjar)
        result.append(release_srcjar)

    return result

def _zip_dir(ctx, in_dir, out_file):
    """ Create a zip archive of a directory and store the result in the provided file.

    Note:
        @bazel_tools//tools/zip:zipper can't be used here because it doesn't support recursive zipping
    """
    ctx.actions.run_shell(
        outputs = [out_file],
        inputs = [in_dir],
        # Set all file and directory timestamps to a fixed value before zipping for reproducibility.
        # 199609240000 = 1996-09-24 00:00 (arbitrary, but fixed)
        command = """
find {in_dir} -exec touch -t 199609240000 {{}} +
zip -qr {out_file} {in_dir}
""".format(in_dir = in_dir.path, out_file = out_file.path),
        progress_message = "Zipping {in_dir} into {out_file}".format(in_dir = in_dir.path, out_file = out_file.path),
        mnemonic = "ValdiCompileZipDir",
    )

def _generate_module_definition(ctx, name):
    attr = ctx.attr

    dependencies_str = "\n".join(["  - {}".format(dep[ValdiModuleInfo].name) for dep in attr.deps])

    # When global code coverage is enabled, force ALL modules (even those with disable_code_coverage=true)
    # to build in debug mode to maintain dependency consistency.
    # output_flavor="debug" follows the same rule: forcing the module.yaml to declare debug
    # turns every module into ModuleOutputTarget.debugOnly for the compiler's dependency-
    # verification pass, avoiding cross-module release-ready checks when the whole build is
    # debug-flavored.
    # Check if code coverage is enabled via `bazel coverage` command or explicit flag
    code_coverage = ctx.configuration.coverage_enabled or ctx.attr.code_coverage[BuildSettingInfo].value
    force_debug_yaml = code_coverage or ctx.attr.output_flavor[BuildSettingInfo].value == "debug"
    android_output_target = "debug" if force_debug_yaml else attr.android_output_target
    ios_output_target = "debug" if force_debug_yaml else attr.ios_output_target
    web_output_target = _get_web_output_target(attr, force_debug_yaml)

    ios_language_str = ",".join(attr.ios_language)

    module_def = """
name: {name}

ios:
  output_target: {ios_output_target}
  module_name: {ios_module_name}
  language: {ios_language}
  {ios_class_prefix}

android:
  output_target: {android_output_target}
  {android_class_path}
  export_strings: {android_export_strings}

web:
  output_target: {web_output_target}

single_file_codegen: {single_file_codegen}

allowed_debug_dependencies:
{dependencies_str}

disable_code_coverage: {disable_code_coverage}
disable_hotreload: {disable_hotreload}
disable_annotation_processing: {disable_annotation_processing}
disable_dependency_verification: {disable_dependency_verification}
async_strict_mode: {async_strict_mode}

{exclude_patterns}
{exclude_globs}

compilation_mode: {compilation_mode}
  """.format(
        name = name,
        ios_output_target = ios_output_target,
        ios_module_name = attr.ios_module_name,
        ios_language = ios_language_str,
        android_output_target = android_output_target,
        web_output_target = web_output_target,
        android_export_strings = "true" if attr.android_export_strings else "false",
        compilation_mode = attr.compilation_mode,
        single_file_codegen = "true" if attr.single_file_codegen else "false",
        disable_code_coverage = "true" if attr.disable_code_coverage else "false",
        disable_hotreload = "true" if attr.disable_hotreload else "false",
        disable_annotation_processing = "true" if attr.disable_annotation_processing else "false",
        disable_dependency_verification = "true" if attr.disable_dependency_verification else "false",
        async_strict_mode = "true" if attr.async_strict_mode else "false",
        dependencies_str = dependencies_str,
        ios_class_prefix = "class_prefix: {}".format(attr.ios_class_prefix) if attr.ios_class_prefix != "__valdi_unset_ios_class_prefix__" else "",
        android_class_path = "class_path: {}".format(attr.android_class_path) if attr.android_class_path else "",
        exclude_patterns = _yaml_named_list("exclude_patterns", attr.exclude_patterns),
        exclude_globs = _yaml_named_list("exclude_globs", attr.exclude_globs),
    )

    module_def += _strict_deps_module_definition(ctx)

    if attr.native_language == "rust":
        module_def += "\nnative_language: rust"

    if attr.strings_dir:
        module_def += "\nstrings_dir: {}".format(attr.strings_dir)

    # Emit the downloadable config only when assets are remote (downloadable_assets=True, not
    # inlined) and the output target is non-debug. Debug targets cannot have downloadable sources
    # (the compiler enforces this) and don't need remote assets.
    #
    # We always emit the structured form `downloadable:\n  assets: true` rather than the boolean
    # shorthand `downloadable: true`, because the boolean form also enables downloadableSources in
    # the compiler (BundleManager.swift), which triggers source uploads to remote asset storage.
    # Only modules that explicitly opt in via downloadable_sources = True should have that
    # behaviour.
    #
    # Note: omitting the `downloadable` key entirely is also valid — the compiler defaults to
    # downloadableAssets=true, downloadableSources=false — but we emit it explicitly so the
    # generated yaml matches what checked-in module.yamls specify and the intent is clear.
    #
    # The combination downloadable_assets=False + downloadable_sources=True is not supported:
    # downloadable_assets=False passes --disable-downloadable-modules to the compiler, which
    # overrides both flags regardless of the yaml.
    if attr.downloadable_assets and not attr.inline_assets and ios_output_target != "debug" and android_output_target != "debug":
        if attr.downloadable_sources:
            module_def += "\ndownloadable: true"
        else:
            module_def += "\ndownloadable:\n  assets: true"

    return module_def

def _resolve_strict_deps_mode(ctx):
    """Returns 'off', 'warn' or 'error': the module's strict_deps attribute, or the repo-wide flag when unset."""
    mode = ctx.attr.strict_deps
    if not mode:
        mode = ctx.attr._strict_deps_flag[BuildSettingInfo].value
    return mode

def _bazel_label_string(label):
    """Label as a user would type it in BUILD files / buildozer ('@valdi//pkg:name' for the valdi repo)."""
    if not label.workspace_name:
        return "//{}:{}".format(label.package, label.name)

    # Canonical repo names look like '+ext+valdi' or 'valdi+' (bzlmod, bazel_dep) or 'valdi' (WORKSPACE). Use the apparent name.
    apparent = label.workspace_name.replace("~", "+").rstrip("+").split("+")[-1]
    return "@{}//{}:{}".format(apparent, label.package, label.name)

def _strict_deps_module_definition(ctx):
    """module.yaml lines for strict deps. Empty when the mode is 'off', so module.yaml (and thus every cache key) is unchanged."""
    mode = _resolve_strict_deps_mode(ctx)
    if mode == "off":
        return ""

    labels = []
    for dep in ctx.attr.deps:
        for transitive_dep in [dep] + dep[ValdiModuleInfo].deps.to_list():
            labels.append("{}={}".format(transitive_dep[ValdiModuleInfo].name, _bazel_label_string(transitive_dep.label)))

    return "\n" + "\n".join([
        "strict_dependencies: {}".format(mode),
        "bazel_label: \"{}\"".format(_bazel_label_string(ctx.label)),
        _yaml_named_list("strict_dependencies_allowlist", sorted(ctx.attr.strict_deps_allowlist)),
        _yaml_named_list("strict_dependencies_labels", ["\"{}\"".format(l) for l in sorted(depset(labels).to_list())]),
    ]) + "\n"

def _compiler_log_level(ctx):
    """The compiler runs at --log-level error, which hides warnings. Raise it to 'warn' for modules in strict_deps 'warn' mode
    so their findings show up in the action output."""
    log_level = ctx.attr.log_level[BuildSettingInfo].value
    if log_level == "error" and _resolve_strict_deps_mode(ctx) == "warn":
        return "warn"
    return log_level

def _yaml_named_list(name, items):
    if not items:
        return ""

    list = "\n".join(["  - {item}".format(item = item) for item in items])

    return "{name}:\n{list}".format(name = name, list = list)

def _resolve_module_yaml(ctx, module_name):
    module_definition = _generate_module_definition(ctx, module_name)
    module_yaml = ctx.actions.declare_file("module.yaml")
    ctx.actions.write(output = module_yaml, content = module_definition)
    return (module_yaml, module_definition)

def _create_valdi_module_info(ctx, module_name, module_yaml, module_definition, outputs, code_coverage, enable_android = True, enable_ios = True, emit_debug = True, emit_release = True):
    in_declarations = _extract_dts_files(_get_compiled_srcs(ctx))
    out_declarations = _extract_dts_files(outputs)
    dumped_compilation_metadata = _extract_dumped_compilation_metadata(outputs)
    ios_module_name = ctx.attr.ios_module_name
    has_valdimodule = _will_generate_valdimodule(ctx)

    # A field is populated iff _append_debug_and_maybe_release declared its output above.
    # Debug-only modules always populate debug (module-level floor); release is populated
    # only for release-ready modules when the current flavor wants release.
    emit_android_debug = emit_debug or ctx.attr.android_output_target != "release"
    emit_android_release = emit_release and ctx.attr.android_output_target == "release" and not code_coverage
    emit_ios_debug = emit_debug or ctx.attr.ios_output_target != "release"
    emit_ios_release = emit_release and ctx.attr.ios_output_target == "release" and not code_coverage

    # Kept for the fields below that only gate on "release is available at all".
    is_android_release = emit_android_release
    is_ios_release = emit_ios_release

    # The order matter here. It should always starts with module_yaml
    direct_intermediates = [module_yaml] + in_declarations + out_declarations + ctx.files.legacy_style_srcs + dumped_compilation_metadata

    base_path = paths.join(ctx.label.workspace_root, ctx.label.package)
    single_file_codegen = ctx.attr.single_file_codegen
    emit_rust = emit_release and ctx.attr.native_language == "rust"
    emit_cpp = emit_release and ctx.attr.native_language == "cpp"

    enable_web = ctx.var.get("enable_web")
    web_flavor = _web_output_flavor(ctx, code_coverage)
    web_input_dts_files = _extract_web_dts_files(in_declarations) if enable_web else []
    web_output_dts_files = _extract_web_dts_files(out_declarations) if enable_web else []
    web_resource_files = _extract_web_resources(web_flavor, outputs) if enable_web else []
    if enable_web and ctx.attr.inline_assets:
        web_resource_files += ctx.files.res

    return ValdiModuleInfo(
        # Depsets to enable other modules compilation
        name = module_name,
        intermediates = depset(direct = direct_intermediates, transitive = _get_transitive_intermediates(ctx.attr.deps)),
        module_definition = module_definition,
        base_path = base_path,
        generated_typescript_srcs = [src for src in ctx.files.srcs if not src.is_source and src.extension in ("ts", "tsx")],
        deps = depset(direct = ctx.attr.deps, transitive = [d[ValdiModuleInfo].deps for d in ctx.attr.deps]),
        disable_annotation_processing = ctx.attr.disable_annotation_processing,
        async_strict_mode = ctx.attr.async_strict_mode,

        # Prepared upload artifact
        prepared_upload_artifact = _extract_prepared_upload_artifact(ctx.attr.prepared_upload_artifact_name, outputs) if ctx.attr.prepared_upload_artifact_name else None,

        # Android outputs
        android_debug_resource_files = depset(_extract_android_resources("debug", outputs)),
        android_release_resource_files = depset(_extract_android_resources("release", outputs)),
        android_debug_valdimodule = _extract_valdi_module_android("debug", module_name, outputs) if has_valdimodule and enable_android and emit_android_debug else None,
        android_release_valdimodule = _extract_valdi_module_android("release", module_name, outputs) if has_valdimodule and is_android_release and enable_android else None,
        android_debug_srcjar = _extract_android_srcjar("debug", module_name, single_file_codegen, outputs) if ctx.attr.has_android_exports and enable_android and emit_android_debug else None,
        android_release_srcjar = _extract_android_srcjar("release", module_name, single_file_codegen, outputs) if is_android_release and ctx.attr.has_android_exports and enable_android else None,
        android_debug_nativesrc = _extract_android_native_srcs("debug", module_name, outputs) if ctx.attr.has_android_exports and enable_android and emit_android_debug else None,
        android_release_nativesrc = _extract_android_native_srcs("release", module_name, outputs) if is_android_release and ctx.attr.has_android_exports and enable_android else None,
        android_debug_sourcemaps = _extract_android_debug_sourcemaps(module_name, outputs) if has_valdimodule and not code_coverage and enable_android and emit_android_debug else None,
        android_debug_sourcemap_archive = _extract_android_sourcemap_archive("debug", outputs) if has_valdimodule and not code_coverage and enable_android and emit_android_debug else None,
        android_release_sourcemap_archive = _extract_android_sourcemap_archive("release", outputs) if has_valdimodule and not code_coverage and enable_android and emit_android_release else None,

        # iOS outputs
        ios_module_name = ios_module_name,
        ios_debug_valdimodule = _extract_valdi_module_ios("debug", module_name, outputs) if has_valdimodule and enable_ios and emit_ios_debug else None,
        ios_release_valdimodule = _extract_valdi_module_ios("release", module_name, outputs) if has_valdimodule and is_ios_release and enable_ios else None,
        ios_debug_resource_files = depset(_extract_ios_unstructured_resources("debug", outputs)),
        ios_release_resource_files = depset(_extract_ios_unstructured_resources("release", outputs)),
        ios_debug_bundle_resources = depset(_extract_ios_resource_bundles(module_name, "debug", outputs)),
        ios_release_bundle_resources = depset(_extract_ios_resource_bundles(module_name, "release", outputs)),
        ios_debug_generated_hdrs = _extract_ios_generated_hdrs("debug", outputs, ios_module_name, ctx.attr.ios_language) if ctx.attr.has_ios_exports and enable_ios and emit_ios_debug else None,
        ios_debug_generated_srcs = _extract_ios_generated_srcs("debug", outputs, ios_module_name, single_file_codegen, ctx.attr.ios_language) if ctx.attr.has_ios_exports and enable_ios and emit_ios_debug else None,
        ios_release_generated_hdrs = _extract_ios_generated_hdrs("release", outputs, ios_module_name, ctx.attr.ios_language) if ctx.attr.has_ios_exports and enable_ios and emit_ios_release else None,
        ios_release_generated_srcs = _extract_ios_generated_srcs("release", outputs, ios_module_name, single_file_codegen, ctx.attr.ios_language) if ctx.attr.has_ios_exports and enable_ios and emit_ios_release else None,
        ios_debug_api_generated_hdrs = _extract_ios_api_generated_hdrs("debug", outputs, ios_module_name, ctx.attr.ios_language) if ctx.attr.has_ios_exports and enable_ios and emit_ios_debug else None,
        ios_debug_api_generated_srcs = _extract_ios_api_generated_srcs("debug", outputs, ios_module_name, single_file_codegen, ctx.attr.ios_language) if ctx.attr.has_ios_exports and enable_ios and emit_ios_debug else None,
        ios_release_api_generated_hdrs = _extract_ios_api_generated_hdrs("release", outputs, ios_module_name, ctx.attr.ios_language) if ctx.attr.has_ios_exports and enable_ios and emit_ios_release else None,
        ios_release_api_generated_srcs = _extract_ios_api_generated_srcs("release", outputs, ios_module_name, single_file_codegen, ctx.attr.ios_language) if ctx.attr.has_ios_exports and enable_ios and emit_ios_release else None,
        ios_debug_generated_swift_srcs = _extract_ios_generated_swift_srcs("debug", outputs, ios_module_name, ctx.attr.ios_language) if ctx.attr.has_ios_exports and enable_ios and emit_ios_debug else None,
        ios_release_generated_swift_srcs = _extract_ios_generated_swift_srcs("release", outputs, ios_module_name, ctx.attr.ios_language) if ctx.attr.has_ios_exports and enable_ios and emit_ios_release else None,
        ios_debug_api_generated_swift_srcs = _extract_ios_api_generated_swift_srcs("debug", outputs, ios_module_name, ctx.attr.ios_language) if ctx.attr.has_ios_exports and enable_ios and emit_ios_debug else None,
        ios_release_api_generated_swift_srcs = _extract_ios_api_generated_swift_srcs("release", outputs, ios_module_name, ctx.attr.ios_language) if ctx.attr.has_ios_exports and enable_ios and emit_ios_release else None,
        ios_debug_nativesrc = _extract_ios_native_srcs("debug", ios_module_name, module_name, outputs) if ctx.attr.has_ios_exports and enable_ios and emit_ios_debug else None,
        ios_release_nativesrc = _extract_ios_native_srcs("release", ios_module_name, module_name, outputs) if is_ios_release and ctx.attr.has_ios_exports and enable_ios else None,
        ios_debug_sourcemaps = _extract_ios_debug_sourcemaps(module_name, outputs) if has_valdimodule and not code_coverage and enable_ios and emit_ios_debug else None,
        ios_debug_sourcemap_archive = _extract_ios_sourcemap_archive("debug", outputs) if has_valdimodule and not code_coverage and enable_ios and emit_ios_debug else None,
        ios_release_sourcemap_archive = _extract_ios_sourcemap_archive("release", outputs) if has_valdimodule and not code_coverage and enable_ios and emit_ios_release else None,
        ios_sql_assets = _extract_ios_sql_assets(ios_module_name, outputs),
        ios_dependency_data = _extract_ios_dependency_data(outputs),

        # C++ outputs (always in release configuration). Not generated when the compiler is
        # invoked with --output-target debug (code coverage, or output_flavor=debug).
        cpp_srcs = _extract_cpp_generated_srcs(outputs, module_name, single_file_codegen) if emit_cpp else None,
        cpp_hdrs = _extract_cpp_generated_hdrs(outputs, module_name, single_file_codegen) if emit_cpp else None,
        native_language = ctx.attr.native_language,
        rust_srcs = _extract_rust_generated_file(outputs, module_name, ".rs") if emit_rust else None,
        rust_ffi_hdrs = _extract_rust_generated_file(outputs, module_name, "_ffi.h") if emit_rust else None,
        rust_link_apple_params = _extract_rust_generated_file(outputs, module_name, "_rust_link_apple.params") if emit_rust else None,
        rust_link_elf_params = _extract_rust_generated_file(outputs, module_name, "_rust_link_elf.params") if emit_rust else None,

        # web outputs
        protodecl_srcs = ctx.files.protodecl_srcs,
        web_sources = _extract_js_files(module_name, web_flavor, outputs) if enable_web else [],
        web_resource_files = web_resource_files,
        web_no_inline_images = ctx.attr.web_no_inline_images,
        web_module_file_entries = _collect_web_module_file_entries(ctx, module_name),
        web_strings = _extract_web_strings(web_flavor, outputs) if enable_web else [],
        web_deps = _extract_npm_package_files(ctx.attr.web_deps),
        web_input_dts_files = web_input_dts_files,
        web_output_dts_files = web_output_dts_files,
        web_register_native_module_id_overrides = ctx.attr.web_register_native_module_id_overrides,
        web_workers = ctx.attr.web_workers,
        strings_dir = ctx.attr.strings_dir or "",
    )

def _extract_npm_package_files(pkgs):
    # Normalize pkgs to a Python list of targets
    if type(pkgs) == "depset":
        pkgs = pkgs.to_list()

    out = []
    for p in pkgs:
        # DefaultInfo.files is a depset[File]; flatten to list
        out.extend(p[DefaultInfo].files.to_list())

        # ts_project with declaration=True puts .d.ts in OutputGroupInfo["types"],
        # not in DefaultInfo. Include them so native modules ship with type declarations.
        if OutputGroupInfo in p:
            groups = p[OutputGroupInfo]
            if hasattr(groups, "types"):
                out.extend(groups.types.to_list())
    return out

def _extract_web_dts_files(files):
    return [f for f in files if not _is_test_file(f)]

def _is_test_file(file_obj):
    """Check if a file is a test file that should be excluded from npm packages.

    Test files are identified by:
    - Filename containing '.spec.' or '.test.'
    - Path containing '/test/' directory
    """
    basename = file_obj.basename
    path = file_obj.path

    if ".spec." in basename or ".test." in basename:
        return True

    if "/test/" in path:
        return True

    return False

def _extract_js_files(module_name, output_target, outputs):
    """Extract JavaScript files from compiler outputs for the requested web output target."""
    assets_dir = base_relative_dir("web", output_target, "assets")
    return [
        f
        for f in outputs
        if f.basename.endswith(".js") and assets_dir in f.path and not _is_test_file(f)
    ]

def _extract_web_strings(output_target, outputs):
    assets_dir = base_relative_dir("web", output_target, "assets")
    return [
        f
        for f in outputs
        if assets_dir in f.path and (("strings/" in f.path and f.basename.endswith(".json")) or f.basename.endswith("Strings.js"))
    ]

def _extract_dts_files(srcs):
    """ Extract declaration(d.ts) files from the list of source files. """
    return [f for f in srcs if f.basename.endswith(".d.ts")]

def _extract_dumped_compilation_metadata(files):
    return [f for f in files if f.basename == COMPILATION_METADATA_FILENAME]

def _extract_valdi_module_android(output_target, module_name, outputs):
    debug_path, release_path = _get_android_valdi_module_paths(module_name)
    if output_target == "debug":
        return _extract_valdi_module(debug_path, outputs)
    else:
        return _extract_valdi_module(release_path, outputs)

def _extract_valdi_module_ios(output_target, module_name, outputs):
    debug_path, release_path = _get_ios_valdi_module_paths(module_name)
    if output_target == "debug":
        return _extract_valdi_module(debug_path, outputs)
    else:
        return _extract_valdi_module(release_path, outputs)

def _extract_valdi_module(file_path, outputs):
    found = [f for f in outputs if f.path.endswith(file_path)]

    if not found:
        fail("Expected to find {} in outputs".format(file_path))

    return found[0]

def _extract_android_srcjar(output_target, module_name, single_file_codegen, outputs):
    file_path = "{}.kt".format(module_name)
    found = [f for f in outputs if f.path.endswith(file_path)]

    if not found:
        fail("Expected to find {} in outputs".format(file_path))

    return found[0]

def _extract_android_resources(output_target, outputs):
    res_dir_path = _get_android_res_dir(output_target)

    return [
        f
        for f in outputs
        if res_dir_path in f.path and not f.is_directory
    ]

def _extract_web_resources(output_target, outputs):
    res_dir_path = _get_web_res_dir(output_target)

    out = [
        f
        for f in outputs
        if res_dir_path in f.path and not f.is_directory
    ]

    return out

def _extract_prepared_upload_artifact(name, outputs):
    found = [f for f in outputs if f.path.endswith(name)]

    if not found:
        fail("Expected to find {} in outputs".format(name))

    return found[0]

def _extract_android_native_srcs(output_target, module_name, outputs):
    debug_path, release_path = _get_android_generated_native_src_paths(module_name)
    if output_target == "debug":
        found = [f for f in outputs if f.path.endswith(debug_path)]
    else:
        found = [f for f in outputs if f.path.endswith(release_path)]

    if not found:
        fail("Expected to find generated native c file in outputs")

    return found[0]

def _extract_ios_native_srcs(output_target, ios_module_name, module_name, outputs):
    debug_path, release_path = _get_ios_generated_native_src_paths(ios_module_name, module_name)
    if output_target == "debug":
        found = [f for f in outputs if f.path.endswith(debug_path)]
    else:
        found = [f for f in outputs if f.path.endswith(release_path)]

    if not found:
        fail("Expected to find generated native c file in outputs")

    return found[0]

def _extract_ios_unstructured_resources(output_target, outputs):
    strings_dir = _get_ios_strings_dir(output_target)
    return [
        f
        for f in outputs
        if strings_dir in f.path and not f.is_directory
    ]

def _extract_ios_resource_bundles(module_name, output_target, outputs):
    bundle_dir = _get_ios_bundle_dir(module_name, output_target)
    bundled_resources = [
        f
        for f in outputs
        if bundle_dir in f.path and not f.is_directory
    ]
    return bundled_resources

def _filter_ios_src(outputs, output_target, debug_srcs, release_srcs, ext):
    srcs = debug_srcs if output_target == "debug" else release_srcs

    src_to_check = [f for f in srcs if f.endswith(ext)]
    if len(src_to_check) != 1:
        fail("Expecting to find exactly 1 entry with extension {}. Found {}".format(ext, srcs))

    found = [output for output in outputs if output.path.endswith(src_to_check[0])]
    return found[0] if found else None

def _extract_ios_generated_hdrs(output_target, outputs, ios_module_name, ios_language = ["objc"]):
    if "objc" not in ios_language:
        return None
    debug_src, release_src = _get_ios_generated_src(ios_module_name, ios_language)

    return _filter_ios_src(outputs, output_target, debug_src, release_src, ".h")

def _extract_ios_api_generated_hdrs(output_target, outputs, ios_module_name, ios_language = ["objc"]):
    if "objc" not in ios_language:
        return None
    debug_src, release_src = _get_ios_generated_api_src(ios_module_name, ios_language)

    return _filter_ios_src(outputs, output_target, debug_src, release_src, ".h")

def _extract_ios_generated_srcs(output_target, outputs, ios_module_name, single_file_codegen, ios_language = ["objc"]):
    if "objc" not in ios_language:
        return None
    debug_src, release_src = _get_ios_generated_src(ios_module_name, ios_language)

    return _filter_ios_src(outputs, output_target, debug_src, release_src, ".m")

def _extract_ios_generated_swift_srcs(output_target, outputs, ios_module_name, ios_language = ["objc"]):
    if "swift" not in ios_language:
        return None
    debug_src, release_src = _get_ios_generated_src(ios_module_name, ios_language)
    return _filter_ios_src(outputs, output_target, debug_src, release_src, ".swift")

def _extract_ios_api_generated_srcs(output_target, outputs, ios_module_name, single_file_codegen, ios_language = ["objc"]):
    if "objc" not in ios_language:
        return None
    debug_api_src, release_api_src = _get_ios_generated_api_src(ios_module_name, ios_language)

    return _filter_ios_src(outputs, output_target, debug_api_src, release_api_src, ".m")

def _extract_ios_api_generated_swift_srcs(output_target, outputs, ios_module_name, ios_language = ["objc"]):
    if "swift" not in ios_language:
        return None
    debug_api_src, release_api_src = _get_ios_generated_api_src(ios_module_name, ios_language)
    return _filter_ios_src(outputs, output_target, debug_api_src, release_api_src, ".swift")

def _extract_rust_generated_file(outputs, module_name, suffix):
    path = _get_rust_generated_file(module_name, suffix)
    found = [output for output in outputs if output.path.endswith(path)]
    return found[0] if found else None

def _extract_cpp_generated_srcs(outputs, module_name, single_file_codegen):
    """Extract C++ generated source files (.cpp) from outputs.

    C++ codegen always outputs to release configuration.
    """
    srcs = _get_cpp_generated_src(module_name)
    src_to_check = [f for f in srcs if f.endswith(".cpp")]
    if len(src_to_check) != 1:
        fail("Expecting to find exactly 1 .cpp file. Found {}".format(srcs))
    found = [output for output in outputs if output.path.endswith(src_to_check[0])]
    return found[0] if found else None

def _extract_cpp_generated_hdrs(outputs, module_name, single_file_codegen):
    """Extract C++ generated header files (.hpp) from outputs.

    C++ codegen always outputs to release configuration.
    """
    srcs = _get_cpp_generated_src(module_name)
    src_to_check = [f for f in srcs if f.endswith(".hpp")]
    if len(src_to_check) != 1:
        fail("Expecting to find exactly 1 .hpp file. Found {}".format(srcs))
    found = [output for output in outputs if output.path.endswith(src_to_check[0])]
    return found[0] if found else None

def _extract_android_debug_sourcemaps(module_name, outputs):
    """ Extract android debug sourcemap(map.json) files from the list of source files. """
    android_debug_sourcemap_path = _get_android_debug_sourcemap_path(module_name)
    found = [f for f in outputs if f.path.endswith(android_debug_sourcemap_path)]

    if not found:
        fail("Expected to find {}.map.json in debug outputs".format(module_name))

    return found[0]

def _extract_android_sourcemap_archive(output_target, outputs):
    debug_sourcemap_archive_dir, release_sourcemap_archive_dir = _get_android_source_map_dir()
    if output_target == "debug":
        found = [f for f in outputs if f.is_directory and f.path.endswith(debug_sourcemap_archive_dir)]
    else:
        found = [f for f in outputs if f.is_directory and f.path.endswith(release_sourcemap_archive_dir)]
    return found[0] if found else None

def _extract_ios_sourcemap_archive(output_target, outputs):
    debug_sourcemap_archive_dir, release_sourcemap_archive_dir = _get_ios_source_map_dir()
    if output_target == "debug":
        found = [f for f in outputs if f.is_directory and f.path.endswith(debug_sourcemap_archive_dir)]
    else:
        found = [f for f in outputs if f.is_directory and f.path.endswith(release_sourcemap_archive_dir)]
    return found[0] if found else None

def _extract_ios_debug_sourcemaps(module_name, outputs):
    """ Extract ios debug sourcemap(map.json) files from the list of source files. """
    ios_debug_sourcemap_path = _get_ios_debug_sourcemap_path(module_name)
    found = [f for f in outputs if f.path.endswith(ios_debug_sourcemap_path)]

    if not found:
        fail("Expected to find {}.map.json in debug outputs".format(module_name))

    return found[0]

def _extract_ios_sql_assets(ios_module_name, outputs):
    """ Extract iOS SQL assets used by Bazel. """
    found = [f for f in outputs if f.is_directory and f.path.endswith(paths.join(ios_module_name, "sql"))]
    if found:
        return found[0]
    return None

def _extract_ios_dependency_data(outputs):
    """ Extract iOS dependency data used by Bazel. """
    for f in outputs:
        if f.path.endswith("dependencyData.json"):
            return f
    return None

#############
##
## Private helpers for transforming path strings
##
#############

def _get_module_scope(path_str):
    # Returns @<scope>
    scope_start_idx = path_str.find("@")
    if scope_start_idx < 0:
        # Scope not found
        return ""
    elif scope_start_idx > 0 and path_str[scope_start_idx - 1] != "/":
        # Invalid format, scope should start with '@'
        return ""

    scope_end_idx = path_str.find("/", scope_start_idx)
    if scope_end_idx < 0:
        # Scope should never be the last component of path
        return ""

    return path_str[scope_start_idx:scope_end_idx]

def _resolve_hotreload_path(path):
    if path.startswith("external/"):
        # For external references, we reference the base_path to the
        # exec_root, as Bazel will copy the files there.
        return (paths.join("$BAZEL_EXECROOT", path), True)
    else:
        return (path, False)

def _append_hotreload_explicit_input_list_entry(target, json_entries):
    info = target[ValdiModuleInfo]
    (base_path, is_external_ref) = _resolve_hotreload_path(info.base_path)
    (module_directory, _) = resolve_module_dir_and_name(target.label)

    json_entries.append({
        "module_name": info.name,
        "module_path": base_path,
        "module_content": info.module_definition,
        "monitor": is_external_ref == False,
        # Single-pass compiles (--compile) never start the monitor, so in-repo modules need discovery too.
        "auto_discover": True,
        "files": [
            {
                "file": paths.join("$BAZEL_EXECROOT", src.path),
                "relative_project_path": resolve_relative_project_path(src, info.name, module_directory),
            }
            for src in info.generated_typescript_srcs
        ],
    })

def _prepare_hotreload_explicit_input_list_file(ctx, all_targets):
    json_entries = []

    json_entries.append(_resolve_valdi_base_entry(ctx.files._valdi_base, True))
    for target in all_targets:
        _append_hotreload_explicit_input_list_entry(target, json_entries)

    content = json.encode_indent({"entries": json_entries}, indent = "  ")

    file_list = ctx.actions.declare_file("input_file_list.json")
    ctx.actions.write(output = file_list, content = content)

    return file_list

def _prepare_hotreload_arguments(module_names, config_yaml_file, explicit_input_list_file, toolchain, base_project_path, module_upload_base_url):
    """ Prepare arguments for the Valdi compiler invocation. """

    companion_bin_wrapper = toolchain.companion.files.to_list()[0]
    compiler_toolbox = toolchain.compiler_toolbox.files.to_list()[0]
    minify_config = toolchain.minify_config.files.to_list()[0]
    client_sql = toolchain.sqldelight_compiler.files.to_list()

    args = []

    for module_name in module_names:
        args.append("--module")
        args.append(module_name)
    args.append("--config")
    args.append(config_yaml_file.path)
    args.append("--explicit-input-list-file")
    args.append(explicit_input_list_file.path)
    args.append("--direct-companion-path")
    args.append(companion_bin_wrapper.path)
    args.append("--direct-compiler-toolbox-path")
    args.append(compiler_toolbox.path)
    args.append("--direct-minify-config-path")
    args.append(minify_config.path)

    if client_sql:
        args.append("--direct-client-sql-path")
        args.append(client_sql[0].path)

    args.append("--module")
    args.append(_VALDI_BASE_MODULE_NAME)
    args.append("--inline-translations")

    # Probably need to cd to the base_project_path as part of the script
    args.append("--config-value")
    args.append("base_dir=$PWD/{}".format(base_project_path))

    args.append("--config-value")
    args.append("node_modules_dir=$PWD/{}".format(NODE_MODULES_BASE))

    args.append("--config-value")
    args.append("android.codegen_enabled=false")
    args.append("--config-value")
    args.append("ios.codegen_enabled=false")

    # Every module shares one compile pass, so the flat template metadata path collides on dependencyData.json.
    # The backslash keeps the generated script's shell from expanding $MODULE_NAME.
    args.append("--config-value")
    args.append("ios.output.metadata_path=metadata/\\$MODULE_NAME")

    # Downloadable modules fail to compile without it; the regular compile rule forwards it the same way.
    if module_upload_base_url:
        args.append("--config-value")
        args.append("module_upload_base_url={}".format(module_upload_base_url))

    return " ".join(args)

def __common_path(left, right):
    left_components = left.split("/")
    right_components = right.split("/")
    common_components = []

    index = 0
    for l in left_components:
        if index >= len(right_components) or right_components[index] != l:
            break
        index += 1
        common_components.append(l)

    return "/".join(common_components)

def __infer_base_project_path(targets):
    common_path = None
    for t in targets:
        base_path = t[ValdiModuleInfo].base_path
        if common_path == None:
            common_path = base_path
        else:
            common_path = __common_path(common_path, base_path)
    return common_path

def _invoke_valdi_hotreloader(ctx):
    toolchain = ctx.toolchains[VALDI_TOOLCHAIN_TYPE].info

    config_yaml_file = generate_config(ctx)
    (executable, tool_inputs, tools) = resolve_compiler_executable(
        ctx,
        toolchain,
        include_tools = True,
        include_client_sql_tools = False,
    )

    all_targets = depset(direct = ctx.attr.targets, transitive = [target[ValdiModuleInfo].deps for target in ctx.attr.targets]).to_list()

    generated_typescript_srcs = depset([
        src
        for target in all_targets
        for src in target[ValdiModuleInfo].generated_typescript_srcs
    ])

    base_project_path = __infer_base_project_path(all_targets)
    explicit_input_list_file = _prepare_hotreload_explicit_input_list_file(ctx, all_targets)

    run_hotreloader = ctx.actions.declare_file("run_hotreloader.sh")

    args = _prepare_hotreload_arguments([target[ValdiModuleInfo].name for target in ctx.attr.targets], config_yaml_file, explicit_input_list_file, toolchain, base_project_path, ctx.var.get("module_upload_base_url"))

    # Here we run a command that outputs commands into run_hotreloader.sh.
    # We do this so that Bazel can resolve the tools and input_manifests of the
    # compiler and its dependencies.
    # Mode args are read at script time so callers can swap them via VALDI_HOTRELOAD_MODE_ARGS.
    cmd = """
echo 'export BAZEL_BINDIR={bin_dir}' > {script_path}
echo "export BAZEL_EXECROOT=$PWD" >> {script_path}
echo 'MODE_ARGS=${{VALDI_HOTRELOAD_MODE_ARGS:---monitor --usb --log-level info}}' >> {script_path}
echo 'exec {executable} {args} $MODE_ARGS "$@"' >> {script_path}
    """.format(bin_dir = ctx.bin_dir.path, executable = executable.path, args = args, script_path = run_hotreloader.path)

    ctx.actions.run_shell(
        outputs = [run_hotreloader],
        inputs = depset(
            direct = [executable, config_yaml_file, explicit_input_list_file],
            transitive = [tool_inputs, generated_typescript_srcs],
        ),
        tools = tools,
        command = cmd,
        arguments = [],
        env = {},
        toolchain = VALDI_TOOLCHAIN_TYPE,
        mnemonic = "ValdiHotreload",
        progress_message = "Generating hotreloader.sh",
    )

    return (run_hotreloader, generated_typescript_srcs)

def _valdi_hotreload_impl(ctx):
    """Generates a shell script that can start the Compiler in hotreload mode
    """
    (output, generated_typescript_srcs) = _invoke_valdi_hotreloader(ctx)

    return [
        DefaultInfo(
            executable = output,
            files = depset([output], transitive = [generated_typescript_srcs]),
        ),
    ]

valdi_hotreload = rule(
    implementation = _valdi_hotreload_impl,
    toolchains = [VALDI_TOOLCHAIN_TYPE],
    executable = True,
    attrs = {
        "targets": attr.label_list(
            mandatory = True,
            doc = "The targets to hotreload",
        ),
        "_valdi_base": attr.label(
            doc = "The base module that all Valdi modules depend on",
            default = "@valdi//modules:valdi_base",
        ),
        "_template": attr.label(
            doc = "The template config.yaml file",
            allow_single_file = True,
            default = "valdi_config.yaml.tpl",
        ),
        "_native_api_min_version": attr.label(
            default = "@valdi//bzl/valdi:native_api_min_version",
        ),
    },
)
