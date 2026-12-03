#import <XCTest/XCTest.h>
#import "../MotoLink/AppDelegate.h"

@interface MotoLinkTests : XCTestCase
@end

@implementation MotoLinkTests

- (void)testRegisteredRootModule
{
  AppDelegate *delegate = (AppDelegate *)UIApplication.sharedApplication.delegate;
  XCTAssertEqualObjects(delegate.moduleName, @"MotoLink");
}

@end
