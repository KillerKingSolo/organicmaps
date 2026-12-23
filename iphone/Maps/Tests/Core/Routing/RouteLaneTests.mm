#import <XCTest/XCTest.h>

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

- (void)addScreenshot:(NSString *)name info:(routing::FollowingInfo const &)info isDark:(BOOL)isDark
{
  UIWindowScene * scene = (UIWindowScene *)UIApplication.sharedApplication.connectedScenes.anyObject;
  XCTAssertTrue([scene isKindOfClass:UIWindowScene.class]);
  UIWindow * window = [[UIWindow alloc] initWithWindowScene:scene];
  window.frame = CGRectMake(0, 0, 402, 300);
  window.overrideUserInterfaceStyle = isDark ? UIUserInterfaceStyleDark : UIUserInterfaceStyleLight;
  window.rootViewController = [[UIViewController alloc] init];
  UIView * root = window.rootViewController.view;
  root.backgroundColor = isDark ? [UIColor colorWithWhite:0.2 alpha:1] : [UIColor colorWithWhite:0.93 alpha:1];
  window.hidden = NO;
  MWMNavigationInfoView * panel =
      [NSBundle.mainBundle loadNibNamed:@"MWMNavigationInfoView" owner:nil options:nil].firstObject;
  XCTAssertNotNil(panel);
  panel.ownerView = root;
  panel.state = 1;
  panel.availableArea = root.bounds;
  [panel onNavigationInfoUpdated:[[MWMNavigationDashboardEntity alloc] initWithFollowingInfo:info
                                                                                 routePoints:@[]
                                                                                        type:MWMRouterTypeVehicle]];
  [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:1]];
  UIImage * image = [[[UIGraphicsImageRenderer alloc] initWithSize:root.bounds.size]
      imageWithActions:^(UIGraphicsImageRendererContext * context) {
        [root drawViewHierarchyInRect:root.bounds afterScreenUpdates:YES];
      }];
  XCTAttachment * attachment = [XCTAttachment attachmentWithImage:image];
  attachment.name = name;
  attachment.lifetime = XCTAttachmentLifetimeKeepAlways;
  [self addAttachment:attachment];
  window.hidden = YES;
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
