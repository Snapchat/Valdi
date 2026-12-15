//
//  KotlinDescriptorHolderGenerator.swift
//  Compiler
//

import Foundation

/// One generated Kotlin type's slot in its bundle's descriptor holder. The descriptor is nil for a type
/// that is left out of the holder; its entry still makes sure the holder that the type's
/// @ValdiDescriptorHolder annotation points at gets generated.
struct KotlinDescriptorEntry {
    let package: String?
    let descriptor: KotlinDescriptorTableEntry?
}

/// One type's marshaller descriptor, emitted into the holder as a single
/// `t.add("cls", type, "schema", "repl", proxyIdx, "3,7")` call. The proxy and type references become
/// indexes into the holder chunk's own name table.
struct KotlinDescriptorTableEntry {
    let className: String
    let typeCode: Int
    let schemaLiteral: String
    let replacementsLiteral: String
    let proxyClassName: String?
    let typeReferenceNames: [String]
}

/// Generates the per-bundle descriptor holder: a class implementing
/// `com.snap.valdi.schema.ValdiDescriptorProvider` that lists the marshaller descriptor of every type the
/// bundle generates, so the Android runtime can resolve their schemas without loading the classes.
/// Every generated type points at its bundle's holder through `@ValdiDescriptorHolder`.
///
/// Class names are plain string literals rather than `X::class.java.name`, which would compile to
/// const-class and load X. R8 rewrites them to the obfuscated names through the `-adaptclassstrings`
/// rule scoped to the holder classes, so they have to stay in the holder's own code.
enum KotlinDescriptorHolderGenerator {

    // Keeps each generated method well below the JVM's 64KB method size limit and each class below
    // the constant pool limit.
    static let entriesPerMethod = 100
    static let methodsPerClass = 8

    static func holderClassName(bundleInfo: CompilationItem.BundleInfo) -> String {
        let sanitized = String(bundleInfo.name.map { $0.isLetter || $0.isNumber ? $0 : "_" })
        return "ValdiDescriptors_\(sanitized)"
    }

    static func holderAnnotation(bundleInfo: CompilationItem.BundleInfo) -> String {
        return "@com.snap.valdi.schema.ValdiDescriptorHolder(\(holderClassName(bundleInfo: bundleInfo))::class)\n"
    }

    /// Kotlin string literal of the runtime (Class.getName()) name of [className], or nil when that name
    /// can't be derived reliably. Generated and mapped types are written with dots, so a nested class
    /// (`a.b.Outer.Inner`, runtime name `a.b.Outer$Inner`) can't be told apart from a package with a
    /// capitalized segment. A wrong name would make the registry fail to find the class, so such types
    /// are left out of the holder and resolve through their annotation instead.
    static func jvmNameLiteral(_ className: String) -> String? {
        let segments = className.split(separator: ".", omittingEmptySubsequences: false)
        if segments.dropLast().contains(where: { $0.first?.isUppercase == true }) {
            return nil
        }
        return "\"\(className.replacingOccurrences(of: "$", with: "\\$"))\""
    }

    private static func validatedNameLiteral(_ className: String) -> String {
        guard let literal = jvmNameLiteral(className) else {
            preconditionFailure("Descriptor entry carries a JVM name that wasn't validated: \(className)")
        }
        return literal
    }

    static func generate(bundleInfo: CompilationItem.BundleInfo,
                         package: String?,
                         entries: [KotlinDescriptorEntry]) -> NativeSource {
        let holderName = holderClassName(bundleInfo: bundleInfo)
        let generator = KotlinCodeGenerator(package: package)
        let entryList = "MutableList<com.snap.valdi.schema.ValdiDescriptorData>"

        let tableEntries = entries.compactMap { $0.descriptor }
        let methodChunks = stride(from: 0, to: tableEntries.count, by: entriesPerMethod).map {
            Array(tableEntries[$0..<min($0 + entriesPerMethod, tableEntries.count)])
        }
        let classChunks = stride(from: 0, to: methodChunks.count, by: methodsPerClass).map {
            Array(methodChunks[$0..<min($0 + methodsPerClass, methodChunks.count)])
        }
        let table = "com.snap.valdi.schema.ValdiDescriptorTable"

        var body = "// Marshaller descriptors of the types generated for the '\(bundleInfo.name)' bundle.\n"
        body += "class \(holderName) : com.snap.valdi.schema.ValdiDescriptorProvider {\n"
        body += "override fun collect(out: \(entryList)) {\n"
        for classIndex in classChunks.indices {
            body += "\(holderName)_\(classIndex).collect(out)\n"
        }
        body += "}\n}\n"

        for (classIndex, methods) in classChunks.enumerated() {
            // Names the chunk's entries reference as proxy or type reference, in first-use order.
            var names = [String]()
            var nameIndex = [String: Int]()
            func index(of name: String) -> Int {
                if let existing = nameIndex[name] {
                    return existing
                }
                nameIndex[name] = names.count
                names.append(name)
                return names.count - 1
            }
            var methodBodies = [String]()
            for methodEntries in methods {
                var methodBody = ""
                for entry in methodEntries {
                    let proxyIndex = entry.proxyClassName.map { index(of: $0) } ?? -1
                    let refs = entry.typeReferenceNames.map { String(index(of: $0)) }.joined(separator: ",")
                    methodBody += "t.add(\(validatedNameLiteral(entry.className)), \(entry.typeCode), \(entry.schemaLiteral), \(entry.replacementsLiteral), \(proxyIndex), \"\(refs)\")\n"
                }
                methodBodies.append(methodBody)
            }
            let nameLiterals = names.map { validatedNameLiteral($0) }.joined(separator: ", ")

            body += "\nprivate object \(holderName)_\(classIndex) {\n"
            body += "fun collect(out: \(entryList)) {\n"
            body += "val t = \(table)(arrayOf<String>(\(nameLiterals)), out)\n"
            for methodIndex in methods.indices {
                body += "collect\(methodIndex)(t)\n"
            }
            body += "}\n"
            for (methodIndex, methodBody) in methodBodies.enumerated() {
                body += "\nprivate fun collect\(methodIndex)(t: \(table)) {\n"
                body += methodBody
                body += "}\n"
            }
            body += "}\n"
        }

        generator.appendBody(body)

        let jvmClass = JVMClass(fullClassName: package.map { "\($0).\(holderName)" } ?? holderName)
        return KotlinCodeGenerator.makeNativeSource(bundleInfo: bundleInfo,
                                                    jvmClass: jvmClass,
                                                    file: .string(generator.content.indented(indentPattern: "    ")))
    }
}
