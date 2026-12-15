//
//  GenerateKotlinDescriptorHoldersProcessor.swift
//  Compiler
//

import Foundation

/// Emits one marshaller descriptor holder per bundle, listing the descriptor of every Kotlin type the
/// bundle generates. Must run after GenerateModelsProcessor and before CombineNativeSourcesProcessor so
/// the holder is merged into the bundle's single Kotlin file.
final class GenerateKotlinDescriptorHoldersProcessor: CompilationProcessor {

    // One holder per package: generated types reference their holder unqualified, and a bundle built
    // without single_file_codegen can emit types into more than one package.
    private struct GroupingKey: Hashable {
        let bundleInfo: CompilationItem.BundleInfo
        let outputTarget: OutputTarget
        let package: String?
    }

    var description: String {
        return "Generating Kotlin descriptor holders"
    }

    func process(items: CompilationItems) throws -> CompilationItems {
        return items
            .select { item -> KotlinDescriptorEntry? in
                guard item.platform == .android, case .nativeSource(let nativeSource) = item.kind else {
                    return nil
                }
                return nativeSource.kotlinDescriptorEntry
            }
            .groupBy { selectedItem in
                return GroupingKey(bundleInfo: selectedItem.item.bundleInfo,
                                   outputTarget: selectedItem.item.outputTarget,
                                   package: selectedItem.data.package)
            }
            .transformEachConcurrently { groupedItems -> [CompilationItem] in
                var output = groupedItems.items.map { $0.item }
                // Holder entries are emitted in a stable order so the generated file is deterministic.
                let sorted = groupedItems.items.sorted { ($0.data.descriptor?.className ?? "") < ($1.data.descriptor?.className ?? "") }
                let entries = sorted.map { $0.data }
                let holder = KotlinDescriptorHolderGenerator.generate(bundleInfo: groupedItems.key.bundleInfo,
                                                                      package: groupedItems.key.package,
                                                                      entries: entries)
                // A bundle-level item rather than a copy of one of the entries' items, so the holder never
                // inherits a test item's path and gets dropped from release output.
                output.append(CompilationItem(generatedFromBundleInfo: groupedItems.key.bundleInfo,
                                              kind: .nativeSource(holder),
                                              platform: .android,
                                              outputTarget: groupedItems.key.outputTarget))
                return output
            }
    }
}
