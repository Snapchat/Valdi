import Foundation
import Yams

/// How strictly a module's TypeScript imports are checked against its DIRECT dependencies.
/// Set per module through `strict_dependencies` in the generated module.yaml (BUILD attribute `strict_deps`).
enum StrictDependenciesMode: String {
    /// Imports are checked against the transitive closure only (the historical behavior).
    case off
    /// Violations of the direct-dependency rule are reported as warnings.
    case warn
    /// Violations of the direct-dependency rule fail the compilation.
    case error
}

struct StrictDependenciesConfig {
    let mode: StrictDependenciesMode

    /// Module names that stay importable although they are not direct dependencies (the per-module baseline).
    let allowlist: Set<String>

    /// Bazel label of the module itself, used to print the fix command.
    let bazelLabel: String?

    /// Bazel labels of the modules in the transitive closure by module name, used to print the fix command.
    let labelsByModuleName: [String: String]

    static let off = StrictDependenciesConfig(mode: .off, allowlist: [], bazelLabel: nil, labelsByModuleName: [:])

    static func parse(from config: Yams.Node) throws -> StrictDependenciesConfig {
        guard let modeString = config["strict_dependencies"]?.string else {
            return .off
        }
        guard let mode = StrictDependenciesMode(rawValue: modeString) else {
            throw CompilerError("strict_dependencies must be one of 'off', 'warn' or 'error', found '\(modeString)'")
        }

        let allowlist = Set(config["strict_dependencies_allowlist"]?.array().compactMap { $0.string } ?? [])

        var labels = [String: String]()
        for entry in config["strict_dependencies_labels"]?.array().compactMap({ $0.string }) ?? [] {
            // "<module name>=<label>"
            guard let separator = entry.firstIndex(of: "=") else {
                continue
            }
            labels[String(entry[..<separator])] = String(entry[entry.index(after: separator)...])
        }

        return StrictDependenciesConfig(mode: mode,
                                        allowlist: allowlist,
                                        bazelLabel: config["bazel_label"]?.string,
                                        labelsByModuleName: labels)
    }
}

struct StrictDependencyViolation: Equatable {
    let missingModuleName: String
    let message: String
}

enum StrictDependencyVerifier {

    /// Modules that test files (under `test/`) may import without declaring them: the test frameworks every spec needs.
    static let implicitTestDependencies: Set<String> = ["jasmine", "valdi_test"]

    /// Returns one violation per imported module that is neither a direct dependency, nor the module itself,
    /// nor in the module's baseline allowlist, nor an implicit allowance.
    /// - Parameters:
    ///   - directDependencyNames: Names of the modules declared in the module's own `deps` / `test_deps`.
    static func findViolations(moduleName: String,
                               sourcePath: String,
                               isTestFile: Bool,
                               importedModuleNames: Set<String>,
                               directDependencyNames: Set<String>,
                               config: StrictDependenciesConfig) -> [StrictDependencyViolation] {
        guard config.mode != .off else {
            return []
        }

        var allowed = directDependencyNames.union(config.allowlist)
        allowed.insert(moduleName)
        if isTestFile {
            allowed.formUnion(implicitTestDependencies)
        }

        return importedModuleNames.subtracting(allowed).sorted().map { missing in
            let attribute = isTestFile ? "test_deps" : "deps"
            let dependencyLabel = config.labelsByModuleName[missing] ?? "<label of '\(missing)'>"
            let targetLabel = config.bazelLabel ?? "<label of '\(moduleName)'>"
            let message = "Module '\(moduleName)' imports module '\(missing)' in \(sourcePath) but does not declare it as a direct dependency "
                + "(strict_deps = \(config.mode.rawValue)). Fix: buildozer 'add \(attribute) \(dependencyLabel)' \(targetLabel)"
            return StrictDependencyViolation(missingModuleName: missing, message: message)
        }
    }
}
