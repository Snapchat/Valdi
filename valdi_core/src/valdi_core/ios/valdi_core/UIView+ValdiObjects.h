//
//  UIView+ValdiObjects.h
//  ValdiIOS
//
//  Created by Simon Corsin on 5/25/18.
//  Copyright © 2018 Snap Inc. All rights reserved.
//

#import "valdi_core/SCValdiContextProtocol.h"
#import "valdi_core/SCValdiViewNodeProtocol.h"

#import <UIKit/UIKit.h>

NS_ASSUME_NONNULL_BEGIN

@interface UIView (ValdiObjects)

@property (strong, nonatomic, nullable) id<SCValdiContextProtocol> valdiContext;

@property (strong, nonatomic, nullable) id<SCValdiViewNodeProtocol> valdiViewNode;

/// The layout direction this view lays out in: the direction of the nearest Valdi view node at or above
/// the view. It differs from `effectiveUserInterfaceLayoutDirection` when a container sets `direction`,
/// because UIKit only knows the system direction. Outside a Valdi hierarchy it returns the UIKit direction.
@property (nonatomic, readonly) UIUserInterfaceLayoutDirection valdi_layoutDirection;

@property (nonatomic, readonly) BOOL valdi_isRightToLeft;

@end

NS_ASSUME_NONNULL_END
