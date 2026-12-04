//
//  ViewManagerContext.hpp
//  valdi-desktop-apple
//
//  Created by Simon Corsin on 10/19/20.
//

#pragma once

#include "valdi/runtime/Attributes/AttributesManager.hpp"
#include "valdi_core/cpp/Utils/FlatMap.hpp"
#include "valdi_core/cpp/Utils/Shared.hpp"

#include "valdi_core/Platform.hpp"

#include <atomic>

namespace Valdi {

class IViewManager;
class GlobalViewFactories;
class DispatchQueue;
class ViewPreloader;
class MainThreadManager;
class ColorPaletteManager;

using ViewPoolsStats = FlatMap<StringBox, size_t>;

class ViewManagerContext : public SimpleRefCountable {
public:
    ViewManagerContext(IViewManager& viewManager,
                       AttributeIds& attributeIds,
                       const Ref<ColorPaletteManager>& colorPaletteManager,
                       const Shared<YGConfig>& yogaConfig,
                       bool enablePreloading,
                       const Ref<MainThreadManager>& mainThreadManager,
                       ILogger& logger);
    ~ViewManagerContext() override;

    constexpr IViewManager& getViewManager() const {
        return _viewManager;
    }

    constexpr const AttributesManager& getAttributesManager() const {
        return _attributesManager;
    }

    constexpr AttributesManager& getAttributesManager() {
        return _attributesManager;
    }

    constexpr const Ref<GlobalViewFactories>& getGlobalViewFactories() const {
        return _globalViewFactories;
    }

    constexpr const Ref<MainThreadManager>& getMainThreadManager() const {
        return _mainThreadManager;
    }

    void clearViewPools();

    /**
     Register a replacement for a view class.
     */
    void registerViewClassReplacement(const StringBox& className, const StringBox& replacementClassName);

    void preloadViews(const StringBox& className, size_t count);
    void setPreloadingPaused(bool preloadingPaused);

    void setPreloadingWorkQueue(const Ref<DispatchQueue>& preloadingWorkQueue);

    void setAccessibilityEnabled(const bool accessibilityEnabled);
    bool getAccessibilityEnabled() const;

    // Gates adding a managesChildFrames node's own padding to its measured size (see
    // ViewNode::onMeasure). On by default; a host can disable it per renderer via a runtime tweak as a
    // kill switch if the size change regresses a surface.
    void setApplyManagedChildFramePadding(const bool applyManagedChildFramePadding);
    bool getApplyManagedChildFramePadding() const;

    // Snapshot of the disableViewPoolingOnLayoutCallbacks killswitch (true unless it is on). Seeded by
    // RuntimeManager off the main thread, so ViewNodeTree construction in setRootView never reads the
    // tweak provider on the UI thread (on Android that read is a StrictMode violation).
    void setKeepsViewPoolingOnLayoutCallbacks(const bool keepsViewPoolingOnLayoutCallbacks);
    bool getKeepsViewPoolingOnLayoutCallbacks() const;

    ViewPoolsStats getViewPoolsStats() const;

private:
    IViewManager& _viewManager;
    AttributesManager _attributesManager;
    Ref<GlobalViewFactories> _globalViewFactories;
    Ref<ViewPreloader> _viewPreloader;
    Ref<MainThreadManager> _mainThreadManager;
    bool _accessibilityEnabled = false;
    bool _applyManagedChildFramePadding = true;
    std::atomic<bool> _keepsViewPoolingOnLayoutCallbacks{true};
};

} // namespace Valdi
