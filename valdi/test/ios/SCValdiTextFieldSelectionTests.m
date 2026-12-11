#import <UIKit/UIKit.h>
#import <XCTest/XCTest.h>

#import "valdi/ios/Views/SCValdiTextField.h"

@interface SCValdiTextField (SCValdiTextFieldSelectionTests)
- (void)notifySelectionChange;
- (BOOL)valdi_setSelection:(NSArray *)selection;
@end

// Records each selection the field reports to the runtime as the `selection` attribute value.
@interface SCValdiSelectionRecordingTextField : SCValdiTextField
@property (nonatomic, readonly) NSMutableArray<NSArray<NSNumber *> *> *reportedSelections;
@end

@implementation SCValdiSelectionRecordingTextField

- (instancetype)initWithFrame:(CGRect)frame
{
    self = [super initWithFrame:frame];
    if (self) {
        _reportedSelections = [NSMutableArray array];
    }
    return self;
}

- (void)notifySelectionChange
{
    NSInteger start = [self offsetFromPosition:self.beginningOfDocument toPosition:self.selectedTextRange.start];
    NSInteger end = [self offsetFromPosition:self.beginningOfDocument toPosition:self.selectedTextRange.end];
    [_reportedSelections addObject:@[ @(start), @(end) ]];
}

@end

// The runtime re-applies the last reported selection once JS clears its own value, so a range
// that is not reported as the user types comes back over the typed text.
@interface SCValdiTextFieldSelectionTests : XCTestCase
@end

@implementation SCValdiTextFieldSelectionTests {
    UIWindow *_window;
}

- (void)setUp
{
    [super setUp];
    _window = [[UIWindow alloc] initWithFrame:CGRectMake(0, 0, 320, 480)];
    [_window makeKeyAndVisible];
}

- (void)tearDown
{
    _window.hidden = YES;
    _window = nil;
    [super tearDown];
}

- (void)testTypingOverASelectionReportsTheCaret
{
    SCValdiSelectionRecordingTextField *field =
        [[SCValdiSelectionRecordingTextField alloc] initWithFrame:CGRectMake(0, 0, 200, 40)];
    [_window addSubview:field];
    field.text = @"bob";
    [field becomeFirstResponder];
    [field valdi_setSelection:@[ @0, @3 ]];

    [field insertText:@"y"];
    [field insertText:@"z"];

    XCTAssertEqualObjects(field.text, @"yz");
    XCTAssertEqualObjects(field.reportedSelections.lastObject, (@[ @2, @2 ]));
}

@end
