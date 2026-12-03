"""valdi_module for modules with Rust native bindings.

Kept apart from valdi_module.bzl so that only workspaces that build Rust modules need rules_rust.
"""

load("@rules_rust//rust:defs.bzl", "rust_library", "rust_static_library")
load(":valdi_module.bzl", "valdi_module")

def valdi_rust_module(**kwargs):
    """valdi_module with native_language = "rust".

    Args:
        **kwargs: Passed through to valdi_module.
    """
    valdi_module(
        native_language = "rust",
        rust_rules = struct(library = rust_library, static_library = rust_static_library),
        **kwargs
    )
