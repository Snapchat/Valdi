import Foundation
import XCTest

@testable import Compiler

final class RustCodeGeneratorTests: XCTestCase {
    func testNativeLanguageValues() {
        XCTAssertEqual(NativeLanguage(rawValue: "cpp"), .cpp)
        XCTAssertEqual(NativeLanguage(rawValue: "rust"), .rust)
        XCTAssertNil(NativeLanguage(rawValue: "swift"))
    }

    func testRustIdentifierSanitizationAndKeywords() {
        XCTAssertEqual("value".rustIdentifier, "value")
        XCTAssertEqual("type".rustIdentifier, "r#type")
        // rustc rejects r#self, r#super, r#crate and r#Self, so these keywords get a trailing underscore.
        for keyword in ["self", "super", "crate", "Self"] {
            XCTAssertEqual(keyword.rustIdentifier, "\(keyword)_")
            XCTAssertEqual(keyword.rustTypeIdentifier, "\(keyword)_")
        }
        XCTAssertEqual("1st-value".rustIdentifier, "_1st_value")
        XCTAssertEqual("".rustIdentifier, "_")
        XCTAssertEqual("type".rustTypeIdentifier, "type_")
        XCTAssertEqual("someValue".snakeCased.rustIdentifier, "some_value")
    }

    func testRustIdentifierScopeRejectsSanitizationCollisions() throws {
        let scope = RustIdentifierScope()
        XCTAssertEqual(
            try scope.allocate("first-value", resolved: "first-value".rustIdentifier), "first_value")
        XCTAssertEqual(
            try scope.allocate("first-value", resolved: "first-value".rustIdentifier), "first_value")

        XCTAssertThrowsError(try scope.allocate("first_value", resolved: "first_value".rustIdentifier)) { error in
            XCTAssertEqual(
                (error as? CompilerError)?.name,
                "Rust code generation name collision: 'first-value' and 'first_value' both resolve to 'first_value'"
            )
        }
    }

    func testRustNativeSignaturesRejectForeignDeclarations() throws {
        XCTAssertNoThrow(
            try RustValidation.validateDeclarationIsLocal(
                tsType: "LocalModel",
                declarationIncludeDir: "valdi_modules/local_module",
                moduleIncludeDir: "valdi_modules/local_module",
                bundleName: "local_module"))

        for declaration in ["ForeignModel", "ForeignEnum", "ForeignProxy"] {
            XCTAssertThrowsError(
                try RustValidation.validateDeclarationIsLocal(
                    tsType: declaration,
                    declarationIncludeDir: "valdi_modules/foreign_module",
                    moduleIncludeDir: "valdi_modules/local_module",
                    bundleName: "local_module")
            ) { error in
                XCTAssertEqual(
                    (error as? CompilerError)?.name,
                    "Rust native signature references foreign declaration '\(declaration)' from Valdi module 'foreign_module'. Rust native signatures may only reference declarations from 'local_module'."
                )
            }
        }
    }

    func testNullableStringsUseStringRefOnlyWhenNested() {
        let optionalString = RustType.nullable(.string)
        XCTAssertEqual(optionalString.rustBorrowedType, "Option<&str>")
        XCTAssertEqual(optionalString.rustOwnedType, "Option<String>")
        XCTAssertEqual(optionalString.rustNestedBorrowedType, "Option<valdi_core_rust::StringRef<'_>>")
        XCTAssertEqual(
            RustType.valueArray(optionalString).rustBorrowedType,
            "valdi_core_rust::ArrayRef<'_, Option<valdi_core_rust::StringRef<'_>>>")
    }

    func testRustTypesUseBorrowedModelsAndCollectionsForParameters() {
        let model = RustType.model(rust: "User", borrowed: "UserRef<'_>")
        XCTAssertEqual(model.rustOwnedType, "User")
        XCTAssertEqual(model.rustBorrowedType, "UserRef<'_>")
        XCTAssertEqual(RustType.bytes.rustOwnedType, "valdi_core_rust::BytesView")
        XCTAssertEqual(RustType.bytes.rustBorrowedType, "valdi_core_rust::BytesRef<'_>")
        XCTAssertEqual(
            RustType.valueArray(.string).rustOwnedType,
            "valdi_core_rust::Array<String>")
        XCTAssertEqual(
            RustType.valueArray(.string).rustBorrowedType,
            "valdi_core_rust::ArrayRef<'_, valdi_core_rust::StringRef<'_>>")
        XCTAssertEqual(RustType.nullable(model).rustOwnedType, "Option<User>")
        XCTAssertEqual(RustType.nullable(model).rustBorrowedType, "Option<UserRef<'_>>")

        let callback = RustCallbackType(rustName: "Completion", parameters: [], returnType: .void)
        XCTAssertEqual(RustType.callback(callback).rustBorrowedType, "CompletionRef<'_>")
        let future = RustFutureType(rustName: "ResultFuture", value: .double)
        XCTAssertEqual(RustType.future(future).rustBorrowedType, "ResultFutureRef<'_>")

        let proxy = RustType.handle(rust: "UserProxy", borrowed: "UserProxyRef<'_>")
        XCTAssertEqual(proxy.rustOwnedType, "UserProxy")
        XCTAssertEqual(proxy.rustBorrowedType, "UserProxyRef<'_>")
    }

    func testReferencedTypeDiscoveryTraversesNestedTypesOnce() {
        let callback = RustCallbackType(
            rustName: "CompletionCallback",
            parameters: [RustCallbackParameter(name: "value", type: .string)],
            returnType: .void)
        let future = RustFutureType(rustName: "ResultFuture", value: .callback(callback))
        let types: [RustType] = [
            .nullable(.valueArray(.future(future))),
            .callback(callback),
        ]

        XCTAssertEqual(
            RustReferencedTypeGenerator.referencedCallbacks(in: types).map(\.rustName),
            ["CompletionCallback"])
        XCTAssertEqual(
            RustReferencedTypeGenerator.referencedFutures(in: types).map(\.rustName), ["ResultFuture"])
    }

    func testOwnedByteResultsUseMarshallerTransferPath() {
        XCTAssertEqual(
            RustType.bytes.pushStatement(
                value: "result",
                to: "marshaller",
                asReturnValue: true,
                coreModule: "valdi_core_rust"),
            "result.push_owned_to(marshaller)?;")
        XCTAssertEqual(
            RustType.nullable(.bytes).pushStatement(
                value: "result",
                to: "marshaller",
                asReturnValue: true,
                coreModule: "valdi_core_rust"),
            "match result { Some(inner) => { inner.push_owned_to(marshaller)?; }, None => marshaller.push_undefined() };")

    }

    func testOnlyAbsentOptionalFutureReturnsUseExplicitNull() {
        let optionalFuture = RustType.nullable(.future(RustFutureType(rustName: "NumberFuture", value: .double)))
        let result = optionalFuture.pushStatement(
            value: "value", to: "marshaller", asReturnValue: true, coreModule: "valdi_core_rust")
        let argument = optionalFuture.pushStatement(
            value: "value", to: "marshaller", asReturnValue: false, coreModule: "valdi_core_rust")
        XCTAssertTrue(result.contains("None => marshaller.push_null()"))
        XCTAssertTrue(argument.contains("None => marshaller.push_undefined()"))
    }

    func testFutureCompletionUsesMarshallerWithoutTemporaryValues() {
        let voidFuture = RustFutureGenerator.generateDefinition(
            for: RustFutureType(rustName: "VoidFuture", value: .void))
        XCTAssertTrue(voidFuture.contains("self.0.resolve_with(|marshaller|"))
        XCTAssertTrue(voidFuture.contains("marshaller.push_undefined();"))
        XCTAssertFalse(voidFuture.contains("Value::undefined()"))

        let numberFuture = RustFutureGenerator.generateDefinition(
            for: RustFutureType(rustName: "NumberFuture", value: .double))
        XCTAssertTrue(numberFuture.contains("self.0.then_with(move |result|"))
        XCTAssertTrue(numberFuture.contains("self.0.resolve_with(|marshaller|"))
        XCTAssertFalse(numberFuture.contains("self.0.resolve(value.as_borrowed())"))
    }

    func testProxyGeneratorReadsNonFunctionPropertiesDirectly() throws {
        let bundle = try makeRustBundle()
        let cppType = CPPType(
            declaration: CPPTypeDeclaration(
                namespace: CPPNamespace(components: ["snap", "valdi_modules", "mod"]),
                name: "Counter",
                symbolType: .class),
            module: bundle,
            includePrefix: "mod")
        let addMethod = ValdiModelProperty(
            name: "add",
            type: .function(
                parameters: [
                    ValdiModelProperty(
                        name: "value",
                        type: .double,
                        comments: nil,
                        omitConstructor: nil,
                        injectableParams: .empty,
                        declaredVersion: nil)
                ],
                returnType: .double,
                isSingleCall: false,
                shouldCallOnWorkerThread: false,
                allowSyncCall: false),
            comments: nil,
            omitConstructor: nil,
            injectableParams: .empty,
            declaredVersion: nil)
        let labelProperty = ValdiModelProperty(
            name: "label",
            type: .string,
            comments: nil,
            omitConstructor: nil,
            injectableParams: .empty,
            declaredVersion: nil)
        let countProperty = ValdiModelProperty(
            name: "count",
            type: .double,
            comments: nil,
            omitConstructor: nil,
            injectableParams: .empty,
            declaredVersion: nil)
        let enabledProperty = ValdiModelProperty(
            name: "enabled",
            type: .bool,
            comments: nil,
            omitConstructor: nil,
            injectableParams: .empty,
            declaredVersion: nil)
        let scoresProperty = ValdiModelProperty(
            name: "scores",
            type: .array(elementType: .double),
            comments: nil,
            omitConstructor: nil,
            injectableParams: .empty,
            declaredVersion: nil)
        let optionalTagProperty = ValdiModelProperty(
            name: "tag",
            type: .nullable(.string),
            comments: nil,
            omitConstructor: nil,
            injectableParams: .empty,
            declaredVersion: nil)
        let optionalCallbackProperty = ValdiModelProperty(
            name: "onChange",
            type: .nullable(
                .function(
                    parameters: [
                        ValdiModelProperty(
                            name: "value",
                            type: .double,
                            comments: nil,
                            omitConstructor: nil,
                            injectableParams: .empty,
                            declaredVersion: nil)
                    ],
                    returnType: .void,
                    isSingleCall: false,
                    shouldCallOnWorkerThread: false,
                    allowSyncCall: false)),
            comments: nil,
            omitConstructor: nil,
            injectableParams: .empty,
            declaredVersion: nil)
        let readyProperty = ValdiModelProperty(
            name: "ready",
            type: .promise(typeArgument: .double),
            comments: nil,
            omitConstructor: nil,
            injectableParams: .empty,
            declaredVersion: nil)
        let markerProperty = ValdiModelProperty(
            name: "marker",
            type: .void,
            comments: nil,
            omitConstructor: nil,
            injectableParams: .empty,
            declaredVersion: nil)

        var model = ValdiModel()
        model.tsType = "Counter"
        model.cppType = cppType
        model.exportAsInterface = true
        model.properties = [
            addMethod,
            labelProperty,
            countProperty,
            enabledProperty,
            scoresProperty,
            optionalTagProperty,
            optionalCallbackProperty,
            readyProperty,
            markerProperty,
        ]

        let sources = try RustProxyGenerator(
            model: model,
            cppType: cppType,
            bundleInfo: bundle,
            sourceFileName: makeSourceFileName(bundle: bundle)
        ).write()
        let rustSource = try XCTUnwrap(sources.first(where: { $0.filename.hasSuffix(".rs") }))
        let generated = try rustSource.file.readString()

        // Method dispatch still uses FunctionRef + call_with.
        let addBlock = try extractBlock(
            in: generated,
            startingWith: "impl CounterRef<'_> {",
            methodPrefix: "    pub fn add(&self, value: f64) -> Result<f64, String> {")
        XCTAssertTrue(addBlock.contains("valdi_core_rust::FunctionRef<'_>"))
        XCTAssertTrue(addBlock.contains("function.call_with("))

        // Non-function properties deserialize directly without FunctionRef dispatch.
        let labelBlock = try extractBlock(in: generated, startingWith: "impl CounterRef<'_> {", methodPrefix: "    pub fn label(&self) -> Result<String, String> {")
        XCTAssertTrue(labelBlock.contains("let property_value = self.0.property(\"label\")?;"))
        XCTAssertTrue(labelBlock.contains("property_value.as_string()"))
        XCTAssertFalse(labelBlock.contains("FunctionRef"))
        XCTAssertFalse(labelBlock.contains("call_with"))

        let countBlock = try extractBlock(in: generated, startingWith: "impl CounterRef<'_> {", methodPrefix: "    pub fn count(&self) -> Result<f64, String> {")
        XCTAssertTrue(countBlock.contains("let property_value = self.0.property(\"count\")?;"))
        XCTAssertTrue(countBlock.contains("<f64 as valdi_core_rust::ValdiDeserialize>::from_valdi(property_value)"))
        XCTAssertFalse(countBlock.contains("FunctionRef"))
        XCTAssertFalse(countBlock.contains("call_with"))

        let enabledBlock = try extractBlock(in: generated, startingWith: "impl CounterRef<'_> {", methodPrefix: "    pub fn enabled(&self) -> Result<bool, String> {")
        XCTAssertTrue(enabledBlock.contains("let property_value = self.0.property(\"enabled\")?;"))
        XCTAssertTrue(enabledBlock.contains("<bool as valdi_core_rust::ValdiDeserialize>::from_valdi(property_value)"))
        XCTAssertFalse(enabledBlock.contains("FunctionRef"))
        XCTAssertFalse(enabledBlock.contains("call_with"))

        let scoresBlock = try extractBlock(in: generated, startingWith: "impl CounterRef<'_> {", methodPrefix: "    pub fn scores(&self) -> Result<valdi_core_rust::Array<f64>, String> {")
        XCTAssertTrue(scoresBlock.contains("let property_value = self.0.property(\"scores\")?;"))
        XCTAssertTrue(scoresBlock.contains("<valdi_core_rust::Array<f64> as valdi_core_rust::ValdiDeserialize>::from_valdi(property_value)"))
        XCTAssertFalse(scoresBlock.contains("FunctionRef"))
        XCTAssertFalse(scoresBlock.contains("call_with"))

        let tagBlock = try extractBlock(in: generated, startingWith: "impl CounterRef<'_> {", methodPrefix: "    pub fn tag(&self) -> Result<Option<String>, String> {")
        XCTAssertTrue(tagBlock.contains("let property_value = self.0.property(\"tag\")?;"))
        XCTAssertTrue(tagBlock.contains("valdi_core_rust::deserialize_optional(property_value, |inner| inner.as_string())"))
        XCTAssertFalse(tagBlock.contains("FunctionRef"))
        XCTAssertFalse(tagBlock.contains("call_with"))

        let onChangeBlock = try extractBlock(in: generated, startingWith: "impl CounterRef<'_> {", methodPrefix: "    pub fn on_change(&self) -> Result<Option<CounterOnChangeCallback>, String> {")
        XCTAssertTrue(onChangeBlock.contains("let property_value = self.0.property(\"onChange\")?;"))
        XCTAssertTrue(onChangeBlock.contains("valdi_core_rust::deserialize_optional(property_value, |inner|"))
        XCTAssertFalse(onChangeBlock.contains("FunctionRef"))
        XCTAssertFalse(onChangeBlock.contains("call_with"))
        XCTAssertFalse(generated.contains("CounterOnChangeReturnCallback"))

        let readyBlock = try extractBlock(in: generated, startingWith: "impl CounterRef<'_> {", methodPrefix: "    pub fn ready(&self) -> Result<CounterReadyFuture, String> {")
        XCTAssertTrue(readyBlock.contains("let property_value = self.0.property(\"ready\")?;"))
        XCTAssertTrue(readyBlock.contains("<CounterReadyFuture as valdi_core_rust::ValdiDeserialize>::from_valdi(property_value)"))
        XCTAssertFalse(readyBlock.contains("FunctionRef"))
        XCTAssertFalse(readyBlock.contains("call_with"))
        XCTAssertFalse(generated.contains("CounterReadyReturnFuture"))

        // Void non-function properties discard the fetched property value without unused bindings.
        let markerBlock = try extractBlock(in: generated, startingWith: "impl CounterRef<'_> {", methodPrefix: "    pub fn marker(&self) -> Result<(), String> {")
        XCTAssertTrue(markerBlock.contains("let _ = self.0.property(\"marker\")?;"))
        XCTAssertTrue(markerBlock.contains("Ok(())"))
        XCTAssertFalse(markerBlock.contains("let property_value ="))
        XCTAssertFalse(markerBlock.contains("FunctionRef"))
        XCTAssertFalse(markerBlock.contains("call_with"))

        // Schema preserves function vs non-function property types.
        XCTAssertTrue(generated.contains("\\'add\\':f|m|(d): d"))
        XCTAssertTrue(generated.contains("\\'label\\':s"))
        XCTAssertTrue(generated.contains("\\'count\\':d"))
        XCTAssertTrue(generated.contains("\\'enabled\\':b"))
        XCTAssertTrue(generated.contains("\\'scores\\':a<d@>"))
        XCTAssertTrue(generated.contains("\\'tag\\':s?"))
        XCTAssertTrue(generated.contains("\\'onChange\\':f?|m|(d)"))
        XCTAssertTrue(generated.contains("\\'ready\\':p<d@>"))
        XCTAssertTrue(generated.contains("\\'marker\\':v"))
    }

    func testModuleGeneratorEmitsMethodsAndNonFunctionProperties() throws {
        let bundle = try makeRustBundle()
        let cppType = CPPType(
            declaration: CPPTypeDeclaration(
                namespace: CPPNamespace(components: ["snap", "valdi_modules", "mod"]),
                name: "ConfigModule",
                symbolType: .class),
            module: bundle,
            includePrefix: "mod")
        let addMethod = ValdiModelProperty(
            name: "add",
            type: .function(
                parameters: [
                    ValdiModelProperty(
                        name: "left",
                        type: .double,
                        comments: nil,
                        omitConstructor: nil,
                        injectableParams: .empty,
                        declaredVersion: nil),
                    ValdiModelProperty(
                        name: "right",
                        type: .double,
                        comments: nil,
                        omitConstructor: nil,
                        injectableParams: .empty,
                        declaredVersion: nil),
                ],
                returnType: .double,
                isSingleCall: false,
                shouldCallOnWorkerThread: false,
                allowSyncCall: false),
            comments: nil,
            omitConstructor: nil,
            injectableParams: .empty,
            declaredVersion: nil)
        let versionProperty = ValdiModelProperty(
            name: "version",
            type: .string,
            comments: nil,
            omitConstructor: nil,
            injectableParams: .empty,
            declaredVersion: nil)
        let optionalTagProperty = ValdiModelProperty(
            name: "tag",
            type: .nullable(.string),
            comments: nil,
            omitConstructor: nil,
            injectableParams: .empty,
            declaredVersion: nil)
        let optionalCallbackProperty = ValdiModelProperty(
            name: "onChange",
            type: .nullable(
                .function(
                    parameters: [
                        ValdiModelProperty(
                            name: "value",
                            type: .double,
                            comments: nil,
                            omitConstructor: nil,
                            injectableParams: .empty,
                            declaredVersion: nil)
                    ],
                    returnType: .void,
                    isSingleCall: false,
                    shouldCallOnWorkerThread: false,
                    allowSyncCall: false)),
            comments: nil,
            omitConstructor: nil,
            injectableParams: .empty,
            declaredVersion: nil)

        var model = ValdiModel()
        model.tsType = "ConfigModule"
        model.cppType = cppType
        model.exportAsInterface = true
        model.properties = [addMethod, versionProperty, optionalTagProperty, optionalCallbackProperty]

        let exportedModule = ExportedModule(model: model, modulePath: "mod/src/Config")
        let sources = try RustModuleGenerator(
            exportedModule: exportedModule,
            cppType: cppType,
            bundleInfo: bundle,
            classMapping: ResolvedClassMapping(
                localClassMapping: nil,
                projectClassMapping: ProjectClassMapping(allowMappingOverride: false),
                currentBundle: bundle),
            sourceFileName: makeSourceFileName(bundle: bundle)
        ).write()
        let rustSource = try XCTUnwrap(sources.first(where: { $0.filename.hasSuffix(".rs") }))
        let generated = try rustSource.file.readString()

        XCTAssertTrue(generated.contains("fn add(&self, left: f64, right: f64) -> Result<f64, String>;"))
        XCTAssertTrue(generated.contains("fn version(&self) -> Result<String, String>;"))
        XCTAssertTrue(generated.contains("fn tag(&self) -> Result<Option<String>, String>;"))
        XCTAssertTrue(generated.contains("fn on_change(&self) -> Result<Option<ConfigModuleOnChangeCallback>, String>;"))
        XCTAssertFalse(generated.contains("ConfigModuleOnChangeReturnCallback"))
        XCTAssertTrue(generated.contains("module.version()?"))
        XCTAssertTrue(generated.contains("module.tag()?"))
        XCTAssertTrue(generated.contains("module.on_change()?"))
        XCTAssertTrue(generated.contains("\\'add\\':f|m|(d, d): d"))
        XCTAssertTrue(generated.contains("\\'version\\':s"))
        XCTAssertTrue(generated.contains("\\'tag\\':s?"))
        XCTAssertTrue(generated.contains("\\'onChange\\':f?|m|(d)"))
    }

    private func extractBlock(
        in source: String,
        startingWith anchor: String,
        methodPrefix: String? = nil,
        file: StaticString = #filePath,
        line: UInt = #line
    ) throws -> String {
        guard let anchorRange = source.range(of: anchor) else {
            XCTFail("Could not find anchor '\(anchor)'", file: file, line: line)
            return ""
        }
        let searchStart: String.Index
        if let methodPrefix {
            guard let methodRange = source.range(of: methodPrefix, range: anchorRange.upperBound..<source.endIndex) else {
                XCTFail("Could not find method '\(methodPrefix)' after '\(anchor)'", file: file, line: line)
                return ""
            }
            searchStart = methodRange.lowerBound
        } else {
            searchStart = anchorRange.lowerBound
        }
        var depth = 0
        var started = false
        var endIndex = searchStart
        while endIndex < source.endIndex {
            let ch = source[endIndex]
            if ch == "{" {
                depth += 1
                started = true
            } else if ch == "}" {
                depth -= 1
                if started && depth == 0 {
                    return String(source[searchStart...endIndex])
                }
            }
            endIndex = source.index(after: endIndex)
        }
        XCTFail("Unterminated block starting at '\(methodPrefix ?? anchor)'", file: file, line: line)
        return ""
    }

    private func makeRustBundle() throws -> CompilationItem.BundleInfo {
        let baseDir = URL(fileURLWithPath: "/tmp/rust-codegen-tests/project/mod")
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
            codeCoverageResultConfig: ValdiCodeCoverageConfig(
                reportFolder: configDir,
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
            asyncStrictMode: false,
            webNpmScope: "",
            webVersion: "",
            webPublishConfig: "",
            webMain: "",
            iosModuleName: "",
            iosLanguage: .objc,
            iosClassPrefix: nil,
            androidClassPath: nil,
            androidExportStrings: false,
            cppClassPrefix: nil,
            iosCodegenEnabled: false,
            androidCodegenEnabled: false,
            cppCodegenEnabled: true,
            nativeLanguage: .rust,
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
        return GeneratedSourceFilename(
            filename: "mod/src/Test.d.ts",
            symbolName: "Counter",
            src: TypeScriptItemSrc(
                compilationPath: "mod/src/Test.d.ts",
                sourceURL: bundle.baseDir.appendingPathComponent("src/Test.d.ts")))
    }
}
