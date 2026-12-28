import Foundation

@objc(SCValdiTestSwiftDictionaryFactory)
final class SwiftDictionaryFactory: NSObject {
    @objc(dictionaryWithKeyCount:)
    static func dictionary(keyCount: Int) -> [String: Any] {
        var dictionary: [String: Any] = [:]
        for i in 0..<keyCount {
            dictionary["feature_\(i)"] = i * 2
        }
        return dictionary
    }
}
