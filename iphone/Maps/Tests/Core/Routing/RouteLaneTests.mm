#import <XCTest/XCTest.h>
#import <objc/runtime.h>

#import "MWMLocationManager.h"
#import "MWMNavigationDashboardEntity.h"
#import "MWMRouteLane+Core.h"
#import "MWMRouterType.h"

#include "routing/following_info.hpp"

@class MWMRoutePoint;

@interface MWMNavigationDashboardEntity (LanesTesting)
- (instancetype)initWithFollowingInfo:(routing::FollowingInfo const &)info
                          routePoints:(NSArray<MWMRoutePoint *> *)points
                                 type:(MWMRouterType)type;
@end

@interface MWMNavigationInfoView : UIView
@property(nonatomic) NSUInteger state;
@property(weak, nonatomic) UIView * ownerView;
@property(nonatomic) CGRect availableArea;
- (void)onNavigationInfoUpdated:(MWMNavigationDashboardEntity *)info;
@end

using routing::turns::lanes::LanesInfo;
using routing::turns::lanes::LaneWay;

namespace
{
LanesInfo const kLanes = {{{LaneWay::Left, LaneWay::Through}, LaneWay::Through}, {{LaneWay::Right}}};
}  // namespace

@interface RouteLaneTests : XCTestCase
@end

@implementation RouteLaneTests

- (void)testMakeRouteLanes
{
  XCTAssertEqual(MakeRouteLanes({}).count, 0u);
  XCTAssertEqual(MakeRouteLanes(kLanes).count, 2u);
  XCTAssertEqualObjects(MakeRouteLanes(kLanes), MakeRouteLanes(kLanes));
  LanesInfo other = kLanes;
  other[0].recommendedWay = LaneWay::Left;
  XCTAssertNotEqualObjects(MakeRouteLanes(kLanes), MakeRouteLanes(other));
  LanesInfo preferred = kLanes;
  preferred[0].isPreferred = true;
  XCTAssertNotEqualObjects(MakeRouteLanes(kLanes), MakeRouteLanes(preferred));
}

- (void)testDashboardEntityLanes
{
  routing::FollowingInfo info;
  info.m_distToTurn = platform::Distance(100.0);
  info.m_lanes = kLanes;
  auto vehicle = [[MWMNavigationDashboardEntity alloc] initWithFollowingInfo:info
                                                                 routePoints:@[]
                                                                        type:MWMRouterTypeVehicle];
  XCTAssertEqualObjects(vehicle.lanes, MakeRouteLanes(kLanes));
  auto pedestrian = [[MWMNavigationDashboardEntity alloc] initWithFollowingInfo:info
                                                                    routePoints:@[]
                                                                           type:MWMRouterTypePedestrian];
  XCTAssertEqual(pedestrian.lanes.count, 0u);
}

// Turn images are empty without a location.
- (MWMNavigationDashboardEntity *)entityWithInfo:(routing::FollowingInfo const &)info
{
  CLLocation * location = [[CLLocation alloc] initWithLatitude:39.1901 longitude:-119.7536];
  Method const method = class_getClassMethod(MWMLocationManager.class, @selector(lastLocation));
  IMP const stub = imp_implementationWithBlock(^CLLocation *(id) { return location; });
  IMP const original = method_setImplementation(method, stub);
  MWMNavigationDashboardEntity * entity =
      [[MWMNavigationDashboardEntity alloc] initWithFollowingInfo:info routePoints:@[] type:MWMRouterTypeVehicle];
  method_setImplementation(method, original);
  imp_removeBlock(stub);
  return entity;
}

- (void)addScreenshot:(NSString *)name info:(routing::FollowingInfo const &)info isDark:(BOOL)isDark
{
  // Styles are applied only to views in the window of the app.
  UIWindow * window = UIApplication.sharedApplication.delegate.window;
  XCTAssertNotNil(window);
  UIView * root = [[UIView alloc] initWithFrame:CGRectMake(0, 100, 402, 300)];
  root.overrideUserInterfaceStyle = isDark ? UIUserInterfaceStyleDark : UIUserInterfaceStyleLight;
  root.backgroundColor = isDark ? [UIColor colorWithWhite:0.2 alpha:1] : [UIColor colorWithWhite:0.93 alpha:1];
  root.clipsToBounds = YES;
  [window addSubview:root];
  MWMNavigationInfoView * panel =
      [NSBundle.mainBundle loadNibNamed:@"MWMNavigationInfoView" owner:nil options:nil].firstObject;
  XCTAssertNotNil(panel);
  panel.ownerView = root;
  panel.state = 1;
  panel.availableArea = root.bounds;
  MWMNavigationDashboardEntity * entity = [self entityWithInfo:info];
  XCTAssertNotNil(entity.turnImage);
  [panel onNavigationInfoUpdated:entity];
  [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:1]];
  UIView * lanesView = [panel valueForKey:@"lanesView"];
  XCTAssertFalse(lanesView.hidden);
  XCTAssertEqual(entity.lanes.count, info.m_lanes.size());
  XCTAssertGreaterThan(lanesView.bounds.size.width, 0);
  XCTAssertTrue(CGRectContainsRect(root.bounds, [lanesView convertRect:lanesView.bounds toView:root]));
  UIImage * image = [[[UIGraphicsImageRenderer alloc] initWithSize:root.bounds.size]
      imageWithActions:^(UIGraphicsImageRendererContext * context) {
        [root drawViewHierarchyInRect:root.bounds afterScreenUpdates:YES];
      }];
  XCTAttachment * attachment = [XCTAttachment attachmentWithImage:image];
  attachment.name = name;
  attachment.lifetime = XCTAttachmentLifetimeKeepAlways;
  [self addAttachment:attachment];
  [root removeFromSuperview];
}

- (void)testScreenshots
{
  using routing::turns::CarDirection;
  routing::FollowingInfo info;
  info.m_distToTurn = platform::Distance(300.0);
  info.m_turn = CarDirection::TurnLeft;
  info.m_nextTurn = CarDirection::TurnSlightRight;
  info.m_nextStreetName = "East College Parkway";
  info.m_lanes = {{{LaneWay::Left}, LaneWay::Left},
                  {{LaneWay::Left}, LaneWay::Left, true},
                  {{LaneWay::Through}},
                  {{LaneWay::Through, LaneWay::Right}}};
  [self addScreenshot:@"preferred-light" info:info isDark:NO];
  [self addScreenshot:@"preferred-dark" info:info isDark:YES];
  info.m_nextStreetName.clear();
  [self addScreenshot:@"no-street-name" info:info isDark:NO];
  info.m_nextStreetName = "A street with a very long name which takes two lines in the panel";
  info.m_nextTurn = CarDirection::None;
  info.m_turn = CarDirection::ExitHighwayToRight;
  info.m_lanes = {{{LaneWay::Through}},
                  {{LaneWay::Through}},
                  {{LaneWay::Through}},
                  {{LaneWay::Through}},
                  {{LaneWay::Through, LaneWay::SlightRight}, LaneWay::SlightRight},
                  {{LaneWay::SlightRight}, LaneWay::SlightRight}};
  [self addScreenshot:@"six-lanes-long-name" info:info isDark:NO];
}

@end
