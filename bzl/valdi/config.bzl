# Open-source variant of config.bzl (see the internal file for details). Copybara
# moves this over config.bzl when mirroring to public github.com/Snapchat/Valdi.

INTERNAL_BUILD = False

use_local_compiler_default = True

# Per-module baseline for strict_deps: {"//pkg:module": ["module_name", ...]}. Modules listed here may keep importing
# the named modules without declaring them (see strict_deps in valdi_module.bzl). Only consulted when strict_deps is
# "warn" or "error". Empty in the open-source build.
STRICT_DEPS_BASELINE = {}
