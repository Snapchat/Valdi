import XCTest
import Foundation
@testable import Compiler

/// With `async_strict_mode` on, the schema of a generated function carries the `b` (bansync) modifier
/// unless the function is `@AllowSyncCall`. Covers the ObjC, Swift and Kotlin outputs for an exported
/// function and for a function inside an exported class and an exported interface.
final class AsyncStrictModeSchemaTests: XCTestCase {

    private struct Schemas: Equatable {
        let function: [String]
        let classModel: [String]
        let interface: [String]
    }

    private func makeBundle(asyncStrictMode: Bool) throws -> CompilationItem.BundleInfo {
        let baseDir = URL(fileURLWithPath: "/tmp/async-strict-mode/project/mod")
        let configDir = baseDir.deletingLastPathComponent()
        let projectConfig = ValdiProjectConfig(
            configDirectoryUrl: configDir,
            projectName: "test",
            baseDir: configDir,
            webEnabled: false,
            iosOutput: nil,
            androidOutput: nil,
            webOutput: nil,
            cppOutput: nil,
            iosBuildFileConfig: nil,
            androidBuildFileConfig: nil,
            webBuildFileConfig: nil,
            codeCoverageResultConfig: ValdiCodeCoverageConfig(reportFolder: configDir,
                                                              reportResultFile: configDir,
                                                              instrumentedFilesResult: configDir),
            iosDefaultModuleNamePrefix: nil,
            iosDefaultLanguage: .objc,
            ignoredFiles: [],
            directoriesToKeepRegexes: [],
            moduleUploadBaseURL: nil,
            diagnosticsDir: configDir,
            compilerCompanionBinaryURL: nil,
            shouldDebugCompilerCompanion: false,
            shouldEmitDiagnostics: false,
            shouldSkipRemoveOrphanFiles: false,
            compilerToolboxURL: configDir,
            minifyConfigURL: nil,
            clientSqlURL: nil,
            sqlExportPathTemplate: nil,
            androidDefaultClassPath: nil,
            cppDefaultClassPrefix: nil,
            cppImportPathPrefix: nil,
            preparedUploadArtifactOutput: nil,
            buildDirectoryURL: configDir,
            generatedTsDirectoryURL: configDir,
            androidJsBytecodeFormat: nil,
            nodeModulesDir: nil,
            openSourceDir: nil,
            nodeModulesTarget: nil,
            nodeModulesWorkspace: nil,
            externalModulesTarget: nil,
            externalModulesWorkspace: nil,
            nativeApiMinVersion: nil
        )

        return try CompilationItem.BundleInfo(
            name: "mod",
            baseDir: baseDir,
            relativeProjectPathPrefix: "mod/",
            disableHotReload: true,
            disableAnnotationProcessing: true,
            disableDependencyVerification: true,
            disableBazelBuildFileGeneration: true,
            asyncStrictMode: asyncStrictMode,
            webNpmScope: "",
            webVersion: "",
            webPublishConfig: "",
            webMain: "",
            iosModuleName: "SCCMod",
            iosLanguage: .both,
            iosClassPrefix: nil,
            androidClassPath: nil,
            androidExportStrings: false,
            cppClassPrefix: nil,
            iosCodegenEnabled: true,
            androidCodegenEnabled: true,
            cppCodegenEnabled: false,
            nativeLanguage: .cpp,
            disableCodeCoverage: true,
            singleFileCodegen: false,
            compilationModeConfig: .forJs(),
            compilationModeExplicit: false,
            iosOutputTarget: nil,
            iosGeneratedContextFactories: [],
            androidOutputTarget: nil,
            webOutputTarget: nil,
            cppOutputTarget: nil,
            downloadableAssets: false,
            downloadableSources: false,
            inclusionConfig: .alwaysIncluded,
            excludeGlobs: [],
            dependencies: [],
            allowedDebugDependencies: [],
            stringsConfig: nil,
            projectConfig: projectConfig,
            outputTarget: .all
        )
    }

    private func makeSourceFileName(bundle: CompilationItem.BundleInfo) -> GeneratedSourceFilename {
        return GeneratedSourceFilename(filename: "mod/src/Test.ts",
                                       symbolName: "compute",
                                       src: TypeScriptItemSrc(compilationPath: "mod/src/Test.ts",
                                                              sourceURL: bundle.baseDir.appendingPathComponent("src/Test.ts")))
    }

    private func makeClassMapping(bundle: CompilationItem.BundleInfo) -> ResolvedClassMapping {
        return ResolvedClassMapping(localClassMapping: nil,
                                    projectClassMapping: ProjectClassMapping(allowMappingOverride: false),
                                    currentBundle: bundle)
    }

    /// `compute(): number`
    private func makeExportedFunction(allowSyncCall: Bool) -> ExportedFunction {
        return ExportedFunction(containingIosType: nil,
                                containingAndroidTypeName: nil,
                                containingCppType: nil,
                                functionName: "compute",
                                parameters: [],
                                returnType: .double,
                                allowSyncCall: allowSyncCall,
                                comments: nil,
                                declaredVersion: nil)
    }

    /// `{ compute(): number }`
    private func makeProperties(allowSyncCall: Bool) -> [ValdiModelProperty] {
        return [ValdiModelProperty(name: "compute",
                                   type: .function(parameters: [],
                                                   returnType: .double,
                                                   isSingleCall: false,
                                                   shouldCallOnWorkerThread: false,
                                                   allowSyncCall: allowSyncCall),
                                   comments: nil,
                                   omitConstructor: nil,
                                   injectableParams: .empty,
                                   declaredVersion: nil)]
    }

    private func extractSchemas(from sources: [NativeSource], pattern: String) throws -> [String] {
        let regex = try NSRegularExpression(pattern: pattern)
        return try sources.flatMap { source -> [String] in
            let content = String(decoding: try source.file.readData(), as: UTF8.self)
            return regex.matches(in: content, range: NSRange(content.startIndex..., in: content)).compactMap { match in
                Range(match.range(at: 1), in: content).map { String(content[$0]) }
            }
        }
    }

    private func generateObjCSchemas(asyncStrictMode: Bool, allowSyncCall: Bool) throws -> Schemas {
        let bundle = try makeBundle(asyncStrictMode: asyncStrictMode)
        let classMapping = makeClassMapping(bundle: bundle)
        let sourceFileName = makeSourceFileName(bundle: bundle)
        let properties = makeProperties(allowSyncCall: allowSyncCall)
        let pattern = #"\.type = "([^"]*)""#

        let function = try ObjCFunctionGenerator(iosType: IOSType(name: "SCCModCompute", bundleInfo: bundle, kind: .class, iosLanguage: .objc),
                                                 exportedFunction: makeExportedFunction(allowSyncCall: allowSyncCall),
                                                 classMapping: classMapping,
                                                 sourceFileName: sourceFileName,
                                                 bundleName: bundle.name,
                                                 modulePath: "src/Test",
                                                 bundleInfo: bundle).write()
        let classModel = try ObjCModelGenerator(iosType: IOSType(name: "SCCModModel", bundleInfo: bundle, kind: .class, iosLanguage: .objc),
                                                bundleInfo: bundle,
                                                typeParameters: nil,
                                                properties: properties,
                                                classMapping: classMapping,
                                                sourceFileName: sourceFileName,
                                                isInterface: false,
                                                emitLegacyConstructors: false,
                                                comments: nil).write()
        let interface = try ObjCModelGenerator(iosType: IOSType(name: "SCCModInterface", bundleInfo: bundle, kind: .interface, iosLanguage: .objc),
                                               bundleInfo: bundle,
                                               typeParameters: nil,
                                               properties: properties,
                                               classMapping: classMapping,
                                               sourceFileName: sourceFileName,
                                               isInterface: true,
                                               emitLegacyConstructors: false,
                                               comments: nil).write()

        return Schemas(function: try extractSchemas(from: function, pattern: pattern),
                       classModel: try extractSchemas(from: classModel, pattern: pattern),
                       interface: try extractSchemas(from: interface, pattern: pattern))
    }

    private func generateSwiftSchemas(asyncStrictMode: Bool, allowSyncCall: Bool) throws -> Schemas {
        let bundle = try makeBundle(asyncStrictMode: asyncStrictMode)
        let classMapping = makeClassMapping(bundle: bundle)
        let sourceFileName = makeSourceFileName(bundle: bundle)
        let properties = makeProperties(allowSyncCall: allowSyncCall)
        let pattern = #"ValdiMarshallableObjectFieldDescriptor\(name: "[^"]*", type: "([^"]*)"\)"#

        let function = try SwiftFunctionGenerator(iosType: IOSType(name: "SCCModCompute", bundleInfo: bundle, kind: .class, iosLanguage: .swift),
                                                  exportedFunction: makeExportedFunction(allowSyncCall: allowSyncCall),
                                                  classMapping: classMapping,
                                                  sourceFileName: sourceFileName,
                                                  bundleName: bundle.name,
                                                  modulePath: "src/Test",
                                                  bundleInfo: bundle).write()
        let classModel = try SwiftModelGenerator(iosType: IOSType(name: "SCCModModel", bundleInfo: bundle, kind: .class, iosLanguage: .swift),
                                                 bundleInfo: bundle,
                                                 typeParameters: nil,
                                                 properties: properties,
                                                 classMapping: classMapping,
                                                 sourceFileName: sourceFileName,
                                                 isInterface: false,
                                                 comments: nil).write()
        let interface = try SwiftModelGenerator(iosType: IOSType(name: "SCCModInterface", bundleInfo: bundle, kind: .interface, iosLanguage: .swift),
                                                bundleInfo: bundle,
                                                typeParameters: nil,
                                                properties: properties,
                                                classMapping: classMapping,
                                                sourceFileName: sourceFileName,
                                                isInterface: true,
                                                comments: nil).write()

        return Schemas(function: try extractSchemas(from: function, pattern: pattern),
                       classModel: try extractSchemas(from: classModel, pattern: pattern),
                       interface: try extractSchemas(from: interface, pattern: pattern))
    }

    private func generateKotlinSchemas(asyncStrictMode: Bool, allowSyncCall: Bool) throws -> Schemas {
        let bundle = try makeBundle(asyncStrictMode: asyncStrictMode)
        let classMapping = makeClassMapping(bundle: bundle)
        let sourceFileName = makeSourceFileName(bundle: bundle)
        let properties = makeProperties(allowSyncCall: allowSyncCall)
        let pattern = #"schema = "([^"]*)""#

        let function = try KotlinFunctionGenerator(bundleInfo: bundle,
                                                   fullTypeName: "com.example.mod.Compute",
                                                   exportedFunction: makeExportedFunction(allowSyncCall: allowSyncCall),
                                                   classMapping: classMapping,
                                                   sourceFileName: sourceFileName,
                                                   modulePath: "src/Test").write()
        let classModel = try KotlinModelGenerator(bundleInfo: bundle,
                                                  className: "com.example.mod.Model",
                                                  typeParameters: nil,
                                                  properties: properties,
                                                  classMapping: classMapping,
                                                  sourceFileName: sourceFileName,
                                                  isInterface: false,
                                                  emitLegacyConstructors: false,
                                                  comments: nil).write()
        let interface = try KotlinModelGenerator(bundleInfo: bundle,
                                                 className: "com.example.mod.Interface",
                                                 typeParameters: nil,
                                                 properties: properties,
                                                 classMapping: classMapping,
                                                 sourceFileName: sourceFileName,
                                                 isInterface: true,
                                                 emitLegacyConstructors: false,
                                                 comments: nil).write()

        return Schemas(function: try extractSchemas(from: function, pattern: pattern),
                       classModel: try extractSchemas(from: classModel, pattern: pattern),
                       interface: try extractSchemas(from: interface, pattern: pattern))
    }

    private let objcBanned = Schemas(function: ["f|b|(): d"], classModel: ["f|b|(): d"], interface: ["f|m, b|(): d"])
    private let objcAllowed = Schemas(function: ["f(): d"], classModel: ["f(): d"], interface: ["f|m|(): d"])

    private let swiftBanned = Schemas(function: ["f|b|(): d"], classModel: ["f|b|(): d"], interface: ["f|b|(): d"])
    private let swiftAllowed = Schemas(function: ["f(): d"], classModel: ["f(): d"], interface: ["f(): d"])

    private let kotlinBanned = Schemas(function: ["'compute':f|b|(): d@"], classModel: ["'compute':f|b|(): d@"], interface: ["'compute':f|m, b|(): d"])
    private let kotlinAllowed = Schemas(function: ["'compute':f(): d@"], classModel: ["'compute':f(): d@"], interface: ["'compute':f|m|(): d"])

    func testObjCBansSyncCallInAsyncStrictMode() throws {
        XCTAssertEqual(try generateObjCSchemas(asyncStrictMode: true, allowSyncCall: false), objcBanned)
    }

    func testObjCKeepsSyncCallWithAllowSyncCall() throws {
        XCTAssertEqual(try generateObjCSchemas(asyncStrictMode: true, allowSyncCall: true), objcAllowed)
    }

    func testObjCKeepsSyncCallWithoutAsyncStrictMode() throws {
        XCTAssertEqual(try generateObjCSchemas(asyncStrictMode: false, allowSyncCall: false), objcAllowed)
    }

    func testSwiftBansSyncCallInAsyncStrictMode() throws {
        XCTAssertEqual(try generateSwiftSchemas(asyncStrictMode: true, allowSyncCall: false), swiftBanned)
    }

    func testSwiftKeepsSyncCallWithAllowSyncCall() throws {
        XCTAssertEqual(try generateSwiftSchemas(asyncStrictMode: true, allowSyncCall: true), swiftAllowed)
    }

    func testSwiftKeepsSyncCallWithoutAsyncStrictMode() throws {
        XCTAssertEqual(try generateSwiftSchemas(asyncStrictMode: false, allowSyncCall: false), swiftAllowed)
    }

    func testKotlinBansSyncCallInAsyncStrictMode() throws {
        XCTAssertEqual(try generateKotlinSchemas(asyncStrictMode: true, allowSyncCall: false), kotlinBanned)
    }

    func testKotlinKeepsSyncCallWithAllowSyncCall() throws {
        XCTAssertEqual(try generateKotlinSchemas(asyncStrictMode: true, allowSyncCall: true), kotlinAllowed)
    }

    func testKotlinKeepsSyncCallWithoutAsyncStrictMode() throws {
        XCTAssertEqual(try generateKotlinSchemas(asyncStrictMode: false, allowSyncCall: false), kotlinAllowed)
    }
}
