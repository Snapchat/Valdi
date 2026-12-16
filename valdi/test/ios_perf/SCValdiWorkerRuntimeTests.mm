#import <XCTest/XCTest.h>

#import "valdi/ios/SCValdiRuntimeManager.h"
#import "valdi_core/SCValdiConfiguration.h"

@interface SCValdiWorkerRuntimeTests : XCTestCase
@end

@implementation SCValdiWorkerRuntimeTests

- (void)testEmptyWorkerSnapshotDoesNotInitializeMainRuntime
{
    SCValdiRuntimeManager *manager = [SCValdiRuntimeManager new];
    __block BOOL mainRuntimeCreated = NO;
    [manager registerMainRuntimeCreatedCallback:^(id<SCValdiRuntimeProtocol> runtime) {
        mainRuntimeCreated = YES;
    }];

    XCTAssertEqual(manager.existingWorkerRuntimes.count, 0U);
    XCTAssertFalse(mainRuntimeCreated);
}

- (void)testWorkerSnapshotContainsReusedWorkerOnlyOnce
{
    SCValdiRuntimeManager *manager = [SCValdiRuntimeManager new];
    XCTestExpectation *created = [self expectationWithDescription:@"worker created"];
    __block id<SCValdiJSRuntime> firstWorker;
    [manager getWorkerOnExecutor:@"SHARED_BACKGROUND" block:^(id<SCValdiJSRuntime> worker) {
        firstWorker = worker;
        [created fulfill];
    }];
    [self waitForExpectations:@[created] timeout:5.0];

    XCTestExpectation *reused = [self expectationWithDescription:@"worker reused"];
    [manager getWorkerOnExecutor:@"SHARED_BACKGROUND" block:^(id<SCValdiJSRuntime> worker) {
        XCTAssertEqual(worker, firstWorker);
        [reused fulfill];
    }];
    [self waitForExpectations:@[reused] timeout:5.0];

    XCTAssertEqualObjects(manager.existingWorkerRuntimes, (@[firstWorker]));
}

- (void)testWorkerSnapshotIncludesEveryExecutorAndDoesNotChangeAfterCreation
{
    SCValdiRuntimeManager *manager = [SCValdiRuntimeManager new];
    XCTestExpectation *firstCreated = [self expectationWithDescription:@"first worker created"];
    [manager getWorkerOnExecutor:@"SHARED_BACKGROUND" block:^(id<SCValdiJSRuntime> worker) {
        [firstCreated fulfill];
    }];
    [self waitForExpectations:@[firstCreated] timeout:5.0];
    NSArray<id<SCValdiJSRuntime>> *snapshot = manager.existingWorkerRuntimes;

    XCTestExpectation *secondCreated = [self expectationWithDescription:@"second worker created"];
    __block id<SCValdiJSRuntime> secondWorker;
    [manager getWorkerOnExecutor:@"BACKGROUND" block:^(id<SCValdiJSRuntime> worker) {
        secondWorker = worker;
        [secondCreated fulfill];
    }];
    [self waitForExpectations:@[secondCreated] timeout:5.0];

    XCTAssertEqual(snapshot.count, 1U);
    XCTAssertEqual(manager.existingWorkerRuntimes.count, 2U);
    XCTAssertTrue([manager.existingWorkerRuntimes containsObject:snapshot.firstObject]);
    XCTAssertTrue([manager.existingWorkerRuntimes containsObject:secondWorker]);
}

- (SCValdiRuntimeManager *)managerWithIdleEviction:(BOOL)idleEviction
{
    SCValdiRuntimeManager *manager = [SCValdiRuntimeManager new];
    [manager updateConfiguration:^(SCValdiConfiguration *configuration) {
        configuration.tweakOverrides = @{@"VALDI_ENABLE_TEARDOWN_IDLE_WORKER_EVICTION_IOS" : @(idleEviction)};
    }];
    return manager;
}

- (nullable id<SCValdiJSRuntime>)borrowWorkerFromManager:(SCValdiRuntimeManager *)manager
                                     keepScopedRuntime:(BOOL)keepScopedRuntime
{
    XCTestExpectation *borrowed = [self expectationWithDescription:@"worker borrowed"];
    __block id<SCValdiJSRuntime> scoped;
    [manager getWorkerOnExecutor:@"SHARED_BACKGROUND" block:^(id<SCValdiJSRuntime> worker) {
        if (keepScopedRuntime) {
            scoped = [worker createScopedJSRuntimeWithScopeName:@"SCValdiWorkerRuntimeTests"];
        }
        [borrowed fulfill];
    }];
    [self waitForExpectations:@[ borrowed ] timeout:10];
    return scoped;
}

- (void)waitForWorkerCount:(NSUInteger)count inManager:(SCValdiRuntimeManager *)manager timeout:(NSTimeInterval)timeout
{
    NSPredicate *predicate = [NSPredicate predicateWithBlock:^BOOL(id object, NSDictionary *bindings) {
        return manager.existingWorkerRuntimes.count == count;
    }];
    XCTestExpectation *reached = [[XCTNSPredicateExpectation alloc] initWithPredicate:predicate object:nil];
    [self waitForExpectations:@[ reached ] timeout:timeout];
}

- (void)assertWorkerCount:(NSUInteger)count inManager:(SCValdiRuntimeManager *)manager after:(NSTimeInterval)delay
{
    XCTestExpectation *elapsed = [self expectationWithDescription:@"delay elapsed"];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(delay * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        [elapsed fulfill];
    });
    [self waitForExpectations:@[ elapsed ] timeout:delay + 5];
    XCTAssertEqual(manager.existingWorkerRuntimes.count, count);
}

- (void)testIdleWorkerStaysCachedWhenEvictionIsOff
{
    SCValdiRuntimeManager *manager = [self managerWithIdleEviction:NO];
    @autoreleasepool {
        [self borrowWorkerFromManager:manager keepScopedRuntime:NO];
    }

    [self assertWorkerCount:1 inManager:manager after:12];
}

- (void)testIdleWorkerIsEvictedWhenEvictionIsOn
{
    SCValdiRuntimeManager *manager = [self managerWithIdleEviction:YES];
    @autoreleasepool {
        [self borrowWorkerFromManager:manager keepScopedRuntime:NO];
    }
    XCTAssertEqual(manager.existingWorkerRuntimes.count, 1U);

    [self waitForWorkerCount:0 inManager:manager timeout:15];
}

- (void)testLiveScopedRuntimeKeepsWorkerCached
{
    SCValdiRuntimeManager *manager = [self managerWithIdleEviction:YES];
    id<SCValdiJSRuntime> scopedRuntime;
    @autoreleasepool {
        scopedRuntime = [self borrowWorkerFromManager:manager keepScopedRuntime:YES];
    }
    XCTAssertNotNil(scopedRuntime);

    [self assertWorkerCount:1 inManager:manager after:12];

    scopedRuntime = nil;
    [self waitForWorkerCount:0 inManager:manager timeout:15];
}

- (void)testBorrowDuringIdleDelayCancelsPendingEviction
{
    SCValdiRuntimeManager *manager = [self managerWithIdleEviction:YES];
    __weak id<SCValdiJSRuntime> firstWorker;
    @autoreleasepool {
        [self borrowWorkerFromManager:manager keepScopedRuntime:NO];
        firstWorker = manager.existingWorkerRuntimes.firstObject;
    }

    [self assertWorkerCount:1 inManager:manager after:5];
    @autoreleasepool {
        [self borrowWorkerFromManager:manager keepScopedRuntime:NO];
        XCTAssertEqual(manager.existingWorkerRuntimes.firstObject, firstWorker);
    }

    [self assertWorkerCount:1 inManager:manager after:7];
    [self waitForWorkerCount:0 inManager:manager timeout:10];
}

@end
