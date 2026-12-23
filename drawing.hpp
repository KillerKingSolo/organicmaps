#pragma once

#include "routing/following_info.hpp"
#include "routing/lanes/lane_info.hpp"
#include "routing/turns.hpp"

#include <QtCore/QTime>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtWidgets/QWidget>

#include <algorithm>
#include <cmath>
#include <map>

namespace lane_viewer
{
using routing::FollowingInfo;
using routing::turns::CarDirection;
using routing::turns::lanes::LanesInfo;
using routing::turns::lanes::LaneWay;

inline double Angle(LaneWay way)
{
  switch (way)
  {
  case LaneWay::SlightRight:
  case LaneWay::MergeToRight: return 45;
  case LaneWay::Right: return 90;
  case LaneWay::SharpRight: return 135;
  case LaneWay::ReverseRight: return 180;
  case LaneWay::SlightLeft:
  case LaneWay::MergeToLeft: return -45;
  case LaneWay::Left: return -90;
  case LaneWay::SharpLeft: return -135;
  case LaneWay::ReverseLeft: return -180;
  default: return 0;
  }
}

// The same drawing as in LanesRenderer.swift.
inline void DrawArrow(QPainter & p, double angle, QColor const & color)
{
  p.save();
  if (angle < 0)
  {
    p.translate(24, 0);
    p.scale(-1, 1);
  }
  QPainterPath path(QPointF(12, 22));
  QPointF end;
  switch (static_cast<int>(std::abs(angle)))
  {
  case 0: path.lineTo(end = {12, 8}); break;
  case 45:
    path.lineTo(12, 16);
    path.quadTo({12, 13.5}, end = {16, 9.5});
    break;
  case 90:
    path.lineTo(12, 14);
    path.quadTo({12, 10}, end = {16.5, 10});
    break;
  case 135:
    path.lineTo(12, 10);
    path.quadTo({12, 7}, end = {17, 12});
    break;
  default:
    path.lineTo(12, 8.25);
    path.arcTo(QRectF(12, 5, 6.5, 6.5), 180, -180);
    path.lineTo(end = {18.5, 13});
  }
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(color, 3, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
  p.drawPath(path);
  p.translate(end);
  p.rotate(std::abs(angle));
  p.setPen(Qt::NoPen);
  p.setBrush(color);
  p.drawPolygon(QPolygonF({{-4.5, 0.5}, {0, -5.5}, {4.5, 0.5}}));
  p.restore();
}

inline void DrawLanes(QPainter & p, LanesInfo const & lanes, QRectF const & rect, QColor const & color)
{
  if (lanes.empty())
    return;
  double const side = std::min(rect.height(), rect.width() / lanes.size());
  double x = rect.center().x() - side * lanes.size() / 2;
  for (auto const & lane : lanes)
  {
    // The same rules as in RouteLane.swift.
    auto ways = lane.laneWays.GetActiveLaneWays();
    std::erase(ways, LaneWay::None);
    auto const recommended = lane.recommendedWay;
    if (std::ranges::count(ways, LaneWay::ReverseLeft) && std::ranges::count(ways, LaneWay::ReverseRight))
      std::erase(ways, recommended == LaneWay::ReverseRight ? LaneWay::ReverseLeft : LaneWay::ReverseRight);
    if (ways.empty() && recommended == LaneWay::None)
      ways.push_back(LaneWay::Through);

    auto const arrowColor = lane.isPreferred ? QColor(26, 26, 26) : color;
    QImage others(QSize(96, 96), QImage::Format_ARGB32_Premultiplied);
    others.fill(Qt::transparent);
    {
      QPainter o(&others);
      o.setRenderHint(QPainter::Antialiasing);
      o.scale(4, 4);
      for (auto const way : ways)
        if (way != recommended)
          DrawArrow(o, Angle(way), arrowColor);
    }
    p.save();
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.translate(x, rect.center().y() - side / 2);
    p.scale(side / 24, side / 24);
    if (lane.isPreferred)
    {
      p.setPen(Qt::NoPen);
      p.setBrush(QColor(255, 214, 10));
      p.drawRoundedRect(QRectF(0.5, 0.5, 23, 23), 5, 5);
    }
    p.setOpacity(0.38);
    p.drawImage(QRectF(0, 0, 24, 24), others);
    p.setOpacity(1);
    if (recommended != LaneWay::None)
      DrawArrow(p, Angle(recommended), arrowColor);
    p.restore();
    x += side;
  }
}

inline QString TurnName(CarDirection d)
{
  switch (d)
  {
  case CarDirection::GoStraight: return "Straight";
  case CarDirection::TurnRight: return "Right";
  case CarDirection::TurnSharpRight: return "Sharp right";
  case CarDirection::TurnSlightRight: return "Slight right";
  case CarDirection::TurnLeft: return "Left";
  case CarDirection::TurnSharpLeft: return "Sharp left";
  case CarDirection::TurnSlightLeft: return "Slight left";
  case CarDirection::UTurnLeft: return "U-turn left";
  case CarDirection::UTurnRight: return "U-turn right";
  case CarDirection::EnterRoundAbout: return "Roundabout";
  case CarDirection::LeaveRoundAbout: return "Leave roundabout";
  case CarDirection::StayOnRoundAbout: return "Stay on roundabout";
  case CarDirection::ExitHighwayToLeft: return "Exit left";
  case CarDirection::ExitHighwayToRight: return "Exit right";
  case CarDirection::ReachedYourDestination: return "Destination";
  default: return "";
  }
}

// Names from MWMNavigationDashboardManager+Entity.mm.
inline QString TurnImageName(CarDirection d)
{
  switch (d)
  {
  case CarDirection::ExitHighwayToRight: return "ic_exit_highway_to_right";
  case CarDirection::TurnSlightRight: return "slight_right";
  case CarDirection::TurnRight: return "simple_right";
  case CarDirection::TurnSharpRight: return "sharp_right";
  case CarDirection::ExitHighwayToLeft: return "ic_exit_highway_to_left";
  case CarDirection::TurnSlightLeft: return "slight_left";
  case CarDirection::TurnLeft: return "simple_left";
  case CarDirection::TurnSharpLeft: return "sharp_left";
  case CarDirection::UTurnLeft: return "uturn_left";
  case CarDirection::UTurnRight: return "uturn_right";
  case CarDirection::ReachedYourDestination: return "finish_point";
  case CarDirection::LeaveRoundAbout:
  case CarDirection::EnterRoundAbout: return "round";
  default: return "straight";
  }
}

inline double TurnAngle(CarDirection d)
{
  switch (d)
  {
  case CarDirection::ExitHighwayToRight:
  case CarDirection::TurnSlightRight: return 45;
  case CarDirection::TurnRight: return 90;
  case CarDirection::TurnSharpRight: return 135;
  case CarDirection::UTurnRight: return 180;
  case CarDirection::ExitHighwayToLeft:
  case CarDirection::TurnSlightLeft: return -45;
  case CarDirection::TurnLeft: return -90;
  case CarDirection::TurnSharpLeft: return -135;
  case CarDirection::UTurnLeft: return -180;
  default: return 0;
  }
}

inline QString g_imagesDir;

inline QImage TurnImage(CarDirection d, QColor const & tint)
{
  static std::map<QString, QImage> cache;
  auto const name = TurnImageName(d);
  auto & image = cache[name];
  if (image.isNull())
  {
    for (auto const * scale : {"@3x", "@2x", ""})
      if (image.isNull())
        image.load(g_imagesDir + "/NavigationDashboard/Turn/" + name + ".imageset/" + name + scale + ".png");
    if (image.isNull())
    {
      // Exit icons are not raster images, and other ones may be missing.
      image = QImage(216, 216, QImage::Format_ARGB32_Premultiplied);
      image.fill(Qt::transparent);
      QPainter p(&image);
      p.setRenderHint(QPainter::Antialiasing);
      p.scale(9, 9);
      DrawArrow(p, TurnAngle(d), Qt::white);
    }
  }
  auto res = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
  QPainter p(&res);
  p.setCompositionMode(QPainter::CompositionMode_SourceIn);
  p.fillRect(res.rect(), tint);
  return res;
}

/// The iOS navigation panels above the map.
class PhonePanels : public QWidget
{
public:
  explicit PhonePanels(QWidget * parent) : QWidget(parent) { setAttribute(Qt::WA_TransparentForMouseEvents); }
  void Set(FollowingInfo const & info, QString const & speed, bool dark)
  {
    m_info = info;
    m_speed = speed;
    m_dark = dark;
    update();
  }

protected:
  void paintEvent(QPaintEvent *) override
  {
    if (!m_info.IsValid())
      return;
    // Colors.xcassets
    QColor const blue = m_dark ? QColor(80, 195, 240) : QColor(30, 150, 240);
    QColor const white = m_dark ? QColor(60, 64, 68) : QColor(255, 255, 255);
    QColor const black = m_dark ? QColor(255, 255, 255, 230) : QColor(0, 0, 0, 222);
    QColor const gray = m_dark ? QColor(255, 255, 255, 178) : QColor(0, 0, 0, 138);

    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
    auto const font = [&p](int px, QFont::Weight weight)
    {
      QFont f("Segoe UI");
      f.setPixelSize(px);
      f.setWeight(weight);
      p.setFont(f);
    };

    double streetBottom = 0;
    auto const street = QString::fromStdString(m_info.m_nextStreetName);
    if (!street.isEmpty())
    {
      font(24, QFont::Bold);
      QRectF const area(124, 4, width() - 136, 200);
      auto const r = p.boundingRect(area, Qt::TextWordWrap, street);
      streetBottom = std::min(r.bottom(), 70.0) + 10;
      p.fillRect(QRectF(0, 0, width(), streetBottom), white);
      p.setPen(black);
      p.drawText(QRectF(area.topLeft(), QSizeF(area.width(), streetBottom - 8)), Qt::TextWordWrap, street);
    }

    QRectF const turn(12, 8, 96, 117);
    p.setPen(Qt::NoPen);
    p.setBrush(blue);
    p.drawRoundedRect(turn, 8, 8);
    p.drawImage(QRectF(24, 16, 72, 72), TurnImage(m_info.m_turn, white));
    p.setPen(white);
    if (m_info.m_exitNum > 0)
    {
      font(24, QFont::Bold);
      p.drawText(QRectF(24, 16, 72, 72), Qt::AlignCenter, QString::number(m_info.m_exitNum));
    }
    auto const num = QString::fromStdString(m_info.m_distToTurn.GetDistanceString());
    auto const unit = " " + QString::fromStdString(m_info.m_distToTurn.GetUnitsString());
    font(16, QFont::Bold);
    auto const unitWidth = p.fontMetrics().horizontalAdvance(unit);
    font(28, QFont::Bold);
    auto const numWidth = p.fontMetrics().horizontalAdvance(num);
    double const x = turn.center().x() - (numWidth + unitWidth) / 2.0;
    p.drawText(QPointF(x, 116), num);
    font(16, QFont::Bold);
    p.drawText(QPointF(x + numWidth, 116), unit);

    if (m_info.m_nextTurn != CarDirection::None)
    {
      p.setPen(Qt::NoPen);
      p.setBrush(white);
      p.drawRoundedRect(QRectF(12, 129, 96, 32), 8, 8);
      p.drawImage(QRectF(48, 133, 24, 24), TurnImage(m_info.m_nextTurn, black));
    }

    // See LanesView.swift.
    if (!m_info.m_lanes.empty())
    {
      double const w = std::min(32.0 * m_info.m_lanes.size() + 16, width() - 116.0 - 20);
      QRectF const strip(116, std::max(8.0, streetBottom + 8), w, 40);
      p.setPen(Qt::NoPen);
      p.setBrush(blue);
      p.drawRoundedRect(strip, 8, 8);
      DrawLanes(p, m_info.m_lanes, strip.adjusted(8, 4, -8, -4), white);
    }

    QRectF const bottom(0, height() - 72, width(), 72);
    p.fillRect(bottom, white);
    auto const column = [&](int i, QString const & value, QString const & legend)
    {
      QRectF const r(i * bottom.width() / 3, bottom.top() + 10, bottom.width() / 3, 30);
      font(24, QFont::Medium);
      p.setPen(black);
      p.drawText(r, Qt::AlignCenter, value);
      font(12, QFont::Normal);
      p.setPen(gray);
      p.drawText(r.translated(0, 28), Qt::AlignHCenter | Qt::AlignTop, legend);
    };
    column(0, QTime(0, 0).addSecs(m_info.m_time).toString(m_info.m_time < 3600 ? "m:ss" : "h:mm"), "left");
    column(1, m_speed, "speed");
    column(2, QString::fromStdString(m_info.m_distToTarget.GetDistanceString()),
           QString::fromStdString(m_info.m_distToTarget.GetUnitsString()));
  }

private:
  FollowingInfo m_info;
  QString m_speed;
  bool m_dark = true;
};

/// A drawn preview of the CarPlay card.
class CarPlayCard : public QWidget
{
public:
  CarPlayCard() { setFixedSize(270, 96); }
  void Set(FollowingInfo const & info)
  {
    m_info = info;
    update();
  }

protected:
  void paintEvent(QPaintEvent *) override
  {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(29, 122, 58));
    p.drawRoundedRect(rect(), 12, 12);
    if (!m_info.IsValid())
      return;
    p.drawImage(QRectF(12, 8, 40, 40), TurnImage(m_info.m_turn, Qt::white));
    p.setPen(Qt::white);
    QFont f("Segoe UI");
    f.setPixelSize(15);
    f.setBold(true);
    p.setFont(f);
    p.drawText(QRectF(64, 8, 196, 20), QString::fromStdString(m_info.m_distToTurn.ToString()));
    f.setBold(false);
    p.setFont(f);
    p.drawText(QRectF(64, 28, 196, 20),
               p.fontMetrics().elidedText(QString::fromStdString(m_info.m_nextStreetName), Qt::ElideRight, 196));
    DrawLanes(p, m_info.m_lanes, QRectF(45, 58, 180, 27), Qt::white);
  }

private:
  FollowingInfo m_info;
};
}  // namespace lane_viewer
