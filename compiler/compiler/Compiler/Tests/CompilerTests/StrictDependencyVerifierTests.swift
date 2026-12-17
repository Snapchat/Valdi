import XCTest
import Foundation
import Yams
@testable import Compiler

final class StrictDependencyVerifierTests: XCTestCase {

    private func config(_ mode: StrictDependenciesMode,
                        allowlist: Set<String> = [],
                        labels: [String: String] = [:]) -> StrictDependenciesConfig {
        return StrictDependenciesConfig(mode: mode,
                                        allowlist: allowlist,
                                        bazelLabel: "//app/lib:mod",
                                        labelsByModuleName: labels)
    }

    private func violations(imported: Set<String>,
                            direct: Set<String>,
                            isTestFile: Bool = false,
                            config: StrictDependenciesConfig) -> [StrictDependencyViolation] {
        return StrictDependencyVerifier.findViolations(moduleName: "mod",
                                                       sourcePath: isTestFile ? "mod/test/A.spec.ts" : "mod/src/A.ts",
                                                       isTestFile: isTestFile,
                                                       importedModuleNames: imported,
                                                       directDependencyNames: direct,
                                                       config: config)
    }

    func testOffModeNeverReportsAnything() {
        XCTAssertEqual(violations(imported: ["transitive_only"], direct: [], config: .off), [])
        XCTAssertEqual(violations(imported: ["transitive_only"], direct: [], config: config(.off)), [])
    }

    func testDirectDependencyIsAllowed() {
        XCTAssertEqual(violations(imported: ["direct"], direct: ["direct"], config: config(.error)), [])
    }

    func testImportingTheModuleItselfIsAllowed() {
        XCTAssertEqual(violations(imported: ["mod"], direct: [], config: config(.error)), [])
    }

    func testTransitiveOnlyDependencyIsRejectedWithBuildozerCommand() {
        let found = violations(imported: ["direct", "transitive_only"],
                               direct: ["direct"],
                               config: config(.error, labels: ["transitive_only": "//app/lib/transitive_only:transitive_only"]))
        XCTAssertEqual(found.map { $0.missingModuleName }, ["transitive_only"])
        let message = found[0].message
        XCTAssertTrue(message.contains("Module 'mod' imports module 'transitive_only' in mod/src/A.ts"), message)
        XCTAssertTrue(message.contains("buildozer 'add deps //app/lib/transitive_only:transitive_only' //app/lib:mod"), message)
    }

    func testMissingLabelFallsBackToPlaceholder() {
        let found = violations(imported: ["x"], direct: [], config: config(.warn))
        XCTAssertTrue(found[0].message.contains("<label of 'x'>"), found[0].message)
    }

    func testBaselineEntryIsAllowed() {
        XCTAssertEqual(violations(imported: ["legacy"], direct: [], config: config(.error, allowlist: ["legacy"])), [])
        XCTAssertEqual(violations(imported: ["legacy", "new"], direct: [], config: config(.error, allowlist: ["legacy"])).map { $0.missingModuleName }, ["new"])
    }

    func testTestFrameworksAreImplicitlyAllowedInTestFilesOnly() {
        let cfg = config(.error)
        XCTAssertEqual(violations(imported: ["jasmine", "valdi_test"], direct: [], isTestFile: true, config: cfg), [])
        XCTAssertEqual(violations(imported: ["jasmine", "valdi_test"], direct: [], isTestFile: false, config: cfg).map { $0.missingModuleName },
                       ["jasmine", "valdi_test"])
    }

    func testTestFileViolationSuggestsTestDeps() {
        let found = violations(imported: ["x"], direct: [], isTestFile: true, config: config(.error))
        XCTAssertTrue(found[0].message.contains("buildozer 'add test_deps "), found[0].message)
    }

    func testParseMissingKeyIsOff() throws {
        let node = try XCTUnwrap(try Yams.compose(yaml: "name: mod\n"))
        let parsed = try StrictDependenciesConfig.parse(from: node)
        XCTAssertEqual(parsed.mode, .off)
        XCTAssertTrue(parsed.allowlist.isEmpty)
    }

    func testParseAllKeys() throws {
        let yaml = """
        name: mod
        strict_dependencies: error
        bazel_label: //app/lib:mod
        strict_dependencies_allowlist:
          - legacy
        strict_dependencies_labels:
          - other_module=//app/lib/other_module:other_module
          - valdi_tsx=@valdi//src/valdi_modules/src/valdi/valdi_tsx:valdi_tsx
        """
        let parsed = try StrictDependenciesConfig.parse(from: try XCTUnwrap(try Yams.compose(yaml: yaml)))
        XCTAssertEqual(parsed.mode, .error)
        XCTAssertEqual(parsed.allowlist, ["legacy"])
        XCTAssertEqual(parsed.bazelLabel, "//app/lib:mod")
        XCTAssertEqual(parsed.labelsByModuleName["valdi_tsx"], "@valdi//src/valdi_modules/src/valdi/valdi_tsx:valdi_tsx")
    }

    func testParseRejectsUnknownMode() throws {
        let node = try XCTUnwrap(try Yams.compose(yaml: "strict_dependencies: loud\n"))
        XCTAssertThrowsError(try StrictDependenciesConfig.parse(from: node))
    }
}
