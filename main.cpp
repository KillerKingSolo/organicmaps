// Lane viewer: the real Organic Maps engine in a phone-sized window that drives prepared routes.
// See README.md for the arguments.
#include "drawing.hpp"

#include "map/framework.hpp"

#include "qt/qt_common/helpers.hpp"
#include "qt/qt_common/map_widget.hpp"

#include "routing/route.hpp"

#include "geometry/angles.hpp"
#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include "platform/distance.hpp"
#include "platform/measurement_utils.hpp"
#include "platform/platform.hpp"
#include "platform/settings.hpp"

#include <QtCore/QCommandLineParser>
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QTextStream>
#include <QtCore/QTimer>
#include <QtGui/QClipboard>
#include <QtGui/QDesktopServices>
#include <QtGui/QMouseEvent>
#include <QtGui/QShortcut>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSlider>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QVBoxLayout>

#include <clocale>
#include <functional>
#include <limits>
#include <optional>
#include <memory>
#include <utility>
#include <vector>

namespace lane_viewer
{
struct RouteDesc
{
  QString m_map;
  QString m_road;
  ms::LatLon m_start;
  ms::LatLon m_finish;
};

struct TurnDesc
{
  CarDirection m_direction;
  double m_distanceM;
  m2::PointD m_point;
  QString m_street;
  LanesInfo m_lanes;
};

class Window : public QWidget
{
public:
  Window(Framework & framework, std::vector<RouteDesc> routes, bool dark)
    : m_framework(framework)
    , m_allRoutes(std::move(routes))
    , m_dark(dark)
  {
    setWindowTitle("Lane viewer");
    auto * phone = new QFrame;
    phone->setObjectName("phone");
    phone->setFixedSize(393 + 20, 760 + 20);
    m_map = new qt::common::MapWidget(m_framework, false /* isScreenshotMode */, phone);
    m_map->setGeometry(10, 10, 393, 760);
    m_panels = new PhonePanels(phone);
    m_panels->setGeometry(10, 10, 393, 760);

    auto * prev = new QPushButton("Previous route");
    auto * next = new QPushButton("Next route");
    next->setObjectName("primary");
    auto * nextLanes = new QPushButton("Next lane turn");
    m_drive = new QPushButton("Drive");
    m_place = new QComboBox;
    m_road = new QComboBox;
    m_onlyBest = new QCheckBox("Stop only where a best lane is shown");
    auto * light = new QCheckBox("Light mode on the phone");
    light->setChecked(!m_dark);
    m_position = new QSlider(Qt::Horizontal);
    m_position->setRange(0, 1000);
    m_speed = new QSlider(Qt::Horizontal);
    m_speed->setRange(5, 60);
    m_speed->setValue(18);
    m_speed->setFixedWidth(120);
    m_speedText = new QLabel;
    m_playback = new QSlider(Qt::Horizontal);
    m_playback->setRange(1, 30);
    m_playback->setFixedWidth(160);
    m_playbackText = new QLabel;
    for (auto * l : {m_speedText, m_playbackText})
      l->setMinimumWidth(64);
    m_autoZoom = new QCheckBox("Auto zoom");
    m_autoZoom->setChecked(true);
    m_title = new QLabel;
    m_title->setObjectName("title");
    m_subtitle = new QLabel;
    m_turnCoords = new QLabel;
    m_myCoords = new QLabel;
    for (auto * l : {m_turnCoords, m_myCoords})
    {
      l->setObjectName("coords");
      l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    }
    m_car = new CarPlayCard;
    m_table = new QTableWidget(0, 4);
    m_table->setHorizontalHeaderLabels({"At", "Turn", "Onto", "Lanes"});
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setDefaultSectionSize(34);
    m_table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->setColumnWidth(0, 72);
    m_table->setColumnWidth(1, 140);
    m_table->setColumnWidth(3, 210);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setShowGrid(false);

    auto const row = [](std::initializer_list<QWidget *> widgets)
    {
      auto * layout = new QHBoxLayout;
      for (auto * w : widgets)
        layout->addWidget(w);
      layout->addStretch();
      return layout;
    };
    auto const copy = [this](QLabel * label)
    {
      auto * b = new QPushButton("Copy");
      connect(b, &QPushButton::clicked, this, [label] { QGuiApplication::clipboard()->setText(label->text()); });
      return b;
    };
    auto * osm = new QPushButton("Open in OpenStreetMap");
    auto * right = new QVBoxLayout;
    right->setSpacing(7);
    right->addWidget(m_title);
    right->addWidget(m_subtitle);
    right->addLayout(row({prev, next, nextLanes, m_drive}));
    right->addLayout(row({new QLabel("Place"), m_place, new QLabel("Road"), m_road}));
    right->addLayout(row({light, m_autoZoom, m_onlyBest}));
    right->addWidget(m_position);
    right->addLayout(
        row({new QLabel("Car speed"), m_speed, m_speedText, new QLabel("Fast forward"), m_playback, m_playbackText}));
    right->addLayout(row({new QLabel("Turn"), m_turnCoords, copy(m_turnCoords), osm}));
    right->addLayout(row({new QLabel("You"), m_myCoords, copy(m_myCoords)}));
    right->addWidget(new QLabel("CarPlay (drawn preview)"));
    right->addWidget(m_car);
    right->addWidget(m_table, 1);
    right->addWidget(
        new QLabel("Solid arrow: you can use this lane. Yellow tile: best lane for the turn after this one.\n"
                   "Click the route on the map to jump there. Scroll on the map to zoom.\n"
                   "Keys: N next, P previous, T next lane turn, Space drive."));
    auto * layout = new QHBoxLayout(this);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(24);
    layout->addWidget(phone, 0, Qt::AlignTop);
    layout->addLayout(right, 1);

    m_place->addItem("All places");
    m_road->addItem("All roads");
    for (auto const & r : m_allRoutes)
    {
      if (m_place->findData(r.m_map) < 0)
        m_place->addItem(QString(r.m_map).replace('_', ' '), r.m_map);
      if (m_road->findData(r.m_road) < 0)
        m_road->addItem(r.m_road, r.m_road);
    }
    // Keys are for driving, not for the focused control.
    for (auto * w : findChildren<QWidget *>())
      if (w != m_place && w != m_road)
        w->setFocusPolicy(Qt::NoFocus);

    connect(prev, &QPushButton::clicked, this, [this] { OpenRoute(m_index - 1); });
    connect(next, &QPushButton::clicked, this, [this] { OpenRoute(m_index + 1); });
    connect(nextLanes, &QPushButton::clicked, this, [this] { NextLanes(); });
    connect(m_drive, &QPushButton::clicked, this, [this] { SetDriving(!m_timer.isActive()); });
    connect(m_place, &QComboBox::currentIndexChanged, this, [this] { Filter(0); });
    connect(m_road, &QComboBox::currentIndexChanged, this, [this] { Filter(0); });
    connect(light, &QCheckBox::toggled, this, [this](bool on) { SetDark(!on); });
    connect(m_autoZoom, &QCheckBox::toggled, this, [this](bool on) { SetAutoZoom(on); });
    connect(m_speed, &QSlider::valueChanged, this, [this] { UpdateSpeedTexts(); });
    connect(m_playback, &QSlider::valueChanged, this, [this] { UpdateSpeedTexts(); });
    m_map->installEventFilter(this);
    connect(m_position, &QSlider::sliderReleased, this, [this]
    {
      SetDriving(false);
      MoveTo(m_position->value() / 1000.0 * m_length);
    });
    connect(m_table, &QTableWidget::cellClicked, this, [this](int i, int) { GoToTurn(i); });
    connect(osm, &QPushButton::clicked, this, [this]
    {
      auto const c = m_turnCoords->text().split(", ");
      if (c.size() == 2)
        QDesktopServices::openUrl(
            QUrl(QString("https://www.openstreetmap.org/?mlat=%1&mlon=%2#map=19/%1/%2").arg(c[0], c[1])));
    });
    auto const key = [this](Qt::Key k, std::function<void()> fn)
    { connect(new QShortcut(QKeySequence(k), this), &QShortcut::activated, this, std::move(fn)); };
    key(Qt::Key_N, [this] { OpenRoute(m_index + 1); });
    key(Qt::Key_P, [this] { OpenRoute(m_index - 1); });
    key(Qt::Key_T, [this] { NextLanes(); });
    key(Qt::Key_Space, [this] { SetDriving(!m_timer.isActive()); });
    connect(&m_timer, &QTimer::timeout, this, [this] { Drive(); });
    m_timer.setInterval(200);

    m_framework.SetMyPositionModeListener([](location::EMyPositionMode, bool) {});
    m_framework.SetPlacePageListeners([] {}, {} /* onClose */, {} /* onUpdate */, {} /* onSwitchFullScreen */);
    auto & rm = m_framework.GetRoutingManager();
    rm.SetRouter(routing::RouterType::Vehicle);
    rm.SetRouteBuildingListener([this](routing::RouterResultCode code, storage::CountriesSet const &)
    { OnRoute(code); });
  }

  ~Window() override { m_framework.GetRoutingManager().CloseRouting(true /* removeRoutePoints */); }

  void Start(int route, int turn)
  {
    m_pendingTurn = turn;
    SetDark(m_dark);
    Filter(route);
  }

  /// Prints the route and places where it leaves a road by a link and returns to the same road.
  void PrintRoute(int index) const
  {
    auto const * route = m_framework.GetRoutingManager().RoutingSession().GetRoute();
    auto const & segments = route->GetRouteSegments();
    std::printf("route %d meters %.0f seconds %.0f\n", index, m_length, m_length > 0 ? route->GetTotalTimeSec() : 0);
    if (m_length <= 0)
      return;
    for (size_t i = 1; i < segments.size(); ++i)
    {
      auto const & road = segments[i - 1].GetRoadNameInfo();
      if (road.m_isLink || road.m_name.empty() || !segments[i].GetRoadNameInfo().m_isLink)
        continue;
      size_t j = i;
      while (j < segments.size() && segments[j].GetRoadNameInfo().m_isLink)
        ++j;
      double const length = m_dist[j] - m_dist[i];
      if (j < segments.size() && segments[j].GetRoadNameInfo().m_name == road.m_name && length < 1000)
      {
        auto const ll = mercator::ToLatLon(m_path[i]);
        std::printf("rejoin %.6f,%.6f %.0f m %s\n", ll.m_lat, ll.m_lon, length, road.m_name.c_str());
      }
    }
  }

  /// Follows a route, zooms in to about 200 ft on the scale bar, drags the map in small circles and counts pixels
  /// which change for one frame only.
  void MeasureFlashes(QString const & imagePath, bool isIdle)
  {
    m_autoZoom->setChecked(false);
    QTimer::singleShot(2500, this, [this] { m_framework.Scale(MetersPerPixel() / 0.6, false); });
    auto * timer = new QTimer(this);
    struct State
    {
      int m_tick = 0;
      int m_frames = 0;
      size_t m_flashes = 0;
      QImage m_first, m_second, m_marks;
    };
    auto state = std::make_shared<State>();
    connect(timer, &QTimer::timeout, this, [this, timer, state, imagePath, isIdle]
    {
      int const n = state->m_tick++;
      QPointF const center(m_map->width() / 2.0, m_map->height() / 2.0);
      auto const send = [this](QEvent::Type type, QPointF const & p)
      {
        QMouseEvent e(type, p, m_map->mapToGlobal(p), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(m_map, &e);
      };
      if (n == 500)
        send(QEvent::MouseButtonPress, center);
      if (n <= 500)
        return;
      if (n < 650)
      {
        double const angle = n * 0.05;
        return send(QEvent::MouseMove, center + QPointF(14 * std::sin(angle), 14 - 14 * std::cos(angle)));
      }
      // The smallest movements are enough for flashes, while patterns and labels stay at the same pixels.
      if (!isIdle)
        m_framework.Scale(n % 40 < 20 ? 1.00004 : 1 / 1.00004, false);
      if (n < 900)
        return;  // Wait until the map is loaded.

      auto const image = m_map->grabFramebuffer().convertToFormat(QImage::Format_Grayscale8);
      if (image == state->m_second)
      {
        if (n <= 2500)
          return;
      }
      if (!state->m_first.isNull())
      {
        if (state->m_marks.isNull())
          state->m_marks = m_map->grabFramebuffer().convertToFormat(QImage::Format_RGB32);
        for (int y = 0; y < image.height(); ++y)
        {
          auto const * l0 = state->m_first.constScanLine(y);
          auto const * l1 = state->m_second.constScanLine(y);
          auto const * l2 = image.constScanLine(y);
          for (int x = 0; x < image.width(); ++x)
          {
            if (std::abs(l0[x] - l2[x]) > 1 || std::abs(l1[x] - l0[x]) < 5)
              continue;
            ++state->m_flashes;
            state->m_marks.setPixel(x, y, qRgb(255, 0, 255));
          }
        }
        ++state->m_frames;
      }
      state->m_first = std::exchange(state->m_second, image);
      if (state->m_frames == 400 || n > 2500)
      {
        timer->stop();
        std::printf("frames %d flashing pixels per frame %.1f, meters per pixel %.2f\n", state->m_frames,
                    static_cast<double>(state->m_flashes) / std::max(1, state->m_frames), MetersPerPixel());
        std::fflush(stdout);
        state->m_marks.save(imagePath);
        QApplication::exit(0);
      }
    });
    timer->start(16);
  }

  int GetRoutesCount() const { return static_cast<int>(m_allRoutes.size()); }
  std::vector<TurnDesc> const & GetTurns() const { return m_turns; }
  void Open(int route) { OpenRoute(route); }

  /// Starts the route with the car the given distance before the route point nearest to p.
  void StartAt(int route, m2::PointD const & p, double beforeM)
  {
    m_pendingPoint = p;
    m_pendingBefore = beforeM;
    Start(route, -1);
  }

  std::function<void()> m_onReady;

protected:
  bool eventFilter(QObject * object, QEvent * event) override
  {
    if (object == m_map && event->type() == QEvent::MouseButtonPress)
      m_pressed = static_cast<QMouseEvent *>(event)->position();
    else if (object == m_map && event->type() == QEvent::MouseButtonRelease)
    {
      auto const * e = static_cast<QMouseEvent *>(event);
      // Not a drag.
      if (e->button() == Qt::LeftButton && (e->position() - m_pressed).manhattanLength() < 6)
        JumpTo(e->position());
    }
    return QWidget::eventFilter(object, event);
  }

private:
  /// Moves to the clicked place of the route.
  void JumpTo(QPointF const & pos)
  {
    if (m_length <= 0)
      return;
    double const ratio = m_map->devicePixelRatioF();
    auto const toPoint = [&](double x) { return m_framework.P3dtoG(m2::PointD(x * ratio, pos.y() * ratio)); };
    auto const click = toPoint(pos.x());
    double const toleranceM = std::max(15.0, mercator::DistanceOnEarth(click, toPoint(pos.x() + 22)));
    double best = toleranceM;
    double at = -1;
    for (size_t i = 1; i < m_path.size(); ++i)
    {
      m2::ParametrizedSegment<m2::PointD> const segment(m_path[i - 1], m_path[i]);
      auto const p = segment.ClosestPointTo(click);
      if (double const d = mercator::DistanceOnEarth(p, click); d < best)
      {
        best = d;
        at = m_dist[i - 1] + mercator::DistanceOnEarth(m_path[i - 1], p);
      }
    }
    if (at >= 0)
      MoveTo(at);
  }

  void SetAutoZoom(bool on)
  {
    m_framework.SaveAutoZoom(on);
    m_framework.AllowAutoZoom(on);
  }

  void UpdateSpeedTexts()
  {
    auto const units = measurement_utils::GetMeasurementUnits();
    m_speedText->setText(QString::fromStdString(measurement_utils::FormatSpeedNumeric(m_speed->value(), units)) +
                         (units == measurement_utils::Units::Imperial ? " mph" : " km/h"));
    m_playbackText->setText(QString("%1x").arg(m_playback->value()));
  }

  void SetDark(bool dark)
  {
    m_dark = dark;
    m_framework.SetMapStyle(dark ? MapStyleVehicleDark : MapStyleVehicleLight);
    Refresh();
  }

  void Filter(int index)
  {
    m_routes.clear();
    for (auto const & r : m_allRoutes)
      if ((m_place->currentIndex() <= 0 || m_place->currentData() == r.m_map) &&
          (m_road->currentIndex() <= 0 || m_road->currentData() == r.m_road))
        m_routes.push_back(r);
    OpenRoute(index);
  }

  void OpenRoute(int index)
  {
    SetDriving(false);
    if (m_routes.empty())
    {
      m_title->setText("No routes match these filters");
      return;
    }
    int const n = static_cast<int>(m_routes.size());
    m_index = (index % n + n) % n;
    m_pendingPosition = -1;
    BuildRoute();
  }

  void BuildRoute()
  {
    auto const & r = m_routes[m_index];
    m_title->setText(QString(r.m_map).replace('_', ' '));
    m_subtitle->setText("Building the route...");
    if (m_length > 0 && !m_restoringZoom)
      m_zoom = MetersPerPixel();
    m_restoringZoom = true;
    auto const units =
        r.m_map.startsWith("US_") ? measurement_utils::Units::Imperial : measurement_utils::Units::Metric;
    settings::Set(settings::kMeasurementUnits, units);
    m_framework.SetupMeasurementSystem();
    UpdateSpeedTexts();
    auto & rm = m_framework.GetRoutingManager();
    rm.CloseRouting(true /* removeRoutePoints */);
    m_length = 0;
    m_turns.clear();
    auto const start = mercator::FromLatLon(r.m_start);
    m_framework.OnLocationUpdate(MakeInfo(start, 0, 0));
    for (bool const isStart : {true, false})
    {
      RouteMarkData point;
      point.m_pointType = isStart ? RouteMarkType::Start : RouteMarkType::Finish;
      point.m_isMyPosition = false;  // The engine learns about the new position later.
      point.m_position = isStart ? start : mercator::FromLatLon(r.m_finish);
      rm.AddRoutePoint(std::move(point), false /* optimize */);
    }
    rm.BuildRoute();
  }

  void OnRoute(routing::RouterResultCode code)
  {
    auto & rm = m_framework.GetRoutingManager();
    if (!rm.IsRouteValid())
    {
      m_subtitle->setText("No route: " + QString::fromStdString(DebugPrint(code)));
      if (m_onReady)
        std::exchange(m_onReady, nullptr)();
      return;
    }
    auto const * route = rm.RoutingSession().GetRoute();
    auto const & segments = route->GetRouteSegments();
    m_path = {route->GetPoly().Front()};
    m_dist = {0};
    m_turns.clear();
    for (size_t i = 0; i < segments.size(); ++i)
    {
      auto const p = segments[i].GetJunction().GetPoint();
      m_dist.push_back(m_dist.back() + mercator::DistanceOnEarth(m_path.back(), p));
      m_path.push_back(p);
      auto const & turn = segments[i].GetTurn();
      if (turn.m_turn == CarDirection::None)
        continue;
      std::string street;
      if (i + 1 < segments.size())
      {
        auto const & name = segments[i + 1].GetRoadNameInfo();
        street = !name.m_name.empty() ? name.m_name : !name.m_destination.empty() ? name.m_destination : name.m_ref;
      }
      m_turns.push_back({turn.m_turn, m_dist.back(), p, QString::fromStdString(street), turn.m_lanes});
    }
    m_length = m_dist.back();
    m_subtitle->setText(QString("%1, route %2 of %3, %4 km")
                            .arg(m_routes[m_index].m_road)
                            .arg(m_index + 1)
                            .arg(m_routes.size())
                            .arg(m_length / 1000, 0, 'f', 1));
    FillTable();

    bool const keepZoom = !m_autoZoom->isChecked() && m_zoom > 0;
    rm.FollowRoute();
    if (keepZoom)
    {
      // Starting the navigation sets its own zoom, return the one chosen by the user.
      QTimer::singleShot(1500, this, [this, zoom = m_zoom]
      {
        double const current = MetersPerPixel();
        if (current > 0 && zoom > 0)
          m_framework.Scale(current / zoom, false);
        m_restoringZoom = false;
      });
    }
    m_at = 0;
    if (m_pendingPosition >= 0)
      return MoveTo(std::exchange(m_pendingPosition, -1));
    // Kept for later rebuilds of the same route, used only from the command line.
    if (m_pendingPoint)
      return MoveTo(NearestDistance(*m_pendingPoint) - m_pendingBefore);
    int turn = std::exchange(m_pendingTurn, -1);
    if (turn < 0)
      turn = FindLanes(-1);
    GoToTurn(std::max(turn, 0));
  }

  double MetersPerPixel() const
  {
    // At the arrow, where the perspective doesn't depend on the turn ahead.
    double const x = m_map->width() / 2.0, y = m_map->height() * 0.8;
    return mercator::DistanceOnEarth(m_framework.P3dtoG({x - 20, y}), m_framework.P3dtoG({x + 20, y})) / 40;
  }

  void FillTable()
  {
    m_table->setRowCount(static_cast<int>(m_turns.size()));
    for (int i = 0; i < m_table->rowCount(); ++i)
    {
      auto const & t = m_turns[i];
      auto const distance = platform::Distance::CreateFormatted(t.m_distanceM).ToString();
      m_table->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(distance)));
      m_table->setItem(i, 1, new QTableWidgetItem(TurnName(t.m_direction)));
      m_table->setItem(i, 2, new QTableWidgetItem(t.m_street));
      auto * label = new QLabel;
      if (!t.m_lanes.empty())
      {
        double const ratio = devicePixelRatioF();
        int const w = std::min<int>(200, 26 * static_cast<int>(t.m_lanes.size()));
        QPixmap pix(QSize(w, 26) * ratio);
        pix.setDevicePixelRatio(ratio);
        pix.fill(Qt::transparent);
        QPainter p(&pix);
        DrawLanes(p, t.m_lanes, QRectF(0, 0, w, 26), Qt::white);
        p.end();
        label->setPixmap(pix);
      }
      m_table->setCellWidget(i, 3, label);
    }
  }

  int FindLanes(int after) const
  {
    auto const isPreferred = [](auto const & lane) { return lane.isPreferred; };
    for (int i = after + 1; i < static_cast<int>(m_turns.size()); ++i)
    {
      auto const & lanes = m_turns[i].m_lanes;
      if (m_onlyBest->isChecked() ? std::ranges::any_of(lanes, isPreferred) : !lanes.empty())
        return i;
    }
    return -1;
  }

  int CurrentTurn() const
  {
    for (int i = 0; i < static_cast<int>(m_turns.size()); ++i)
      if (m_turns[i].m_distanceM > m_at + 1)
        return i;
    return static_cast<int>(m_turns.size()) - 1;
  }

  void NextLanes()
  {
    int const i = FindLanes(CurrentTurn());
    if (i < 0)
      OpenRoute(m_index + 1);
    else
      GoToTurn(i);
  }

  void GoToTurn(int i)
  {
    if (i >= static_cast<int>(m_turns.size()))
      return;
    SetDriving(false);
    double const prev = i > 0 ? m_turns[i - 1].m_distanceM + 3 : 0;
    MoveTo(std::max(prev, m_turns[i].m_distanceM - 180));
  }

  m2::PointD PointAt(double at, double & bearing) const
  {
    auto const it = std::upper_bound(m_dist.begin() + 1, m_dist.end() - 1, at);
    size_t const i = std::distance(m_dist.begin(), it);
    double const len = m_dist[i] - m_dist[i - 1];
    double const k = len > 0 ? std::clamp((at - m_dist[i - 1]) / len, 0.0, 1.0) : 0.0;
    size_t next = i;
    while (next + 1 < m_path.size() && m_dist[next] - m_dist[i - 1] < 0.5)
      ++next;
    bearing = math::RadToDeg(ang::Azimuth(m_path[i - 1], m_path[next]));
    return m_path[i - 1] + (m_path[i] - m_path[i - 1]) * k;
  }

  static location::GpsInfo MakeInfo(m2::PointD const & point, double bearing, double speed)
  {
    static double time = 0;
    time = std::max(time + 0.001, QDateTime::currentMSecsSinceEpoch() / 1000.0);
    auto const ll = mercator::ToLatLon(point);
    location::GpsInfo info;
    info.m_source = location::EUser;
    info.m_timestamp = time;
    info.m_latitude = ll.m_lat;
    info.m_longitude = ll.m_lon;
    info.m_horizontalAccuracy = 4;
    info.m_bearing = bearing;
    info.m_speed = speed;
    return info;
  }

  double NearestDistance(m2::PointD const & p) const
  {
    double best = std::numeric_limits<double>::max();
    double at = 0;
    for (size_t i = 1; i < m_path.size(); ++i)
    {
      auto const q = m2::ParametrizedSegment<m2::PointD>(m_path[i - 1], m_path[i]).ClosestPointTo(p);
      if (double const d = mercator::DistanceOnEarth(q, p); d < best)
      {
        best = d;
        at = m_dist[i - 1] + mercator::DistanceOnEarth(m_path[i - 1], q);
      }
    }
    return at;
  }

  void MoveTo(double at)
  {
    if (m_length <= 0)
      return;
    at = std::clamp(at, 0.0, std::max(0.0, m_length - 25));  // Don't finish the route.
    if (at < m_at)
    {
      // The session only goes forward.
      m_pendingPosition = at;
      return BuildRoute();
    }
    auto & session = m_framework.GetRoutingManager().RoutingSession();
    double const speed = m_speed->value();
    double bearing = 0;
    for (double d = m_at; d < at; d += 10)
    {
      auto const p = PointAt(d, bearing);
      session.OnLocationPositionChanged(MakeInfo(p, bearing, speed));
    }
    m_at = at;
    auto const p = PointAt(at, bearing);
    auto const info = MakeInfo(p, bearing, speed);
    session.OnLocationPositionChanged(info);
    m_framework.OnLocationUpdate(info);
    // Phones do it on every location update, it also selects the turn after the next one.
    std::vector<std::string> notifications;
    m_framework.GetRoutingManager().GenerateNotifications(notifications, false /* announceStreets */);
    Refresh();
    if (m_onReady)
      std::exchange(m_onReady, nullptr)();
  }

  void Drive()
  {
    double const at = m_at + m_speed->value() * m_playback->value() * m_timer.interval() / 1000.0;
    if (at >= m_length - 25)
      return SetDriving(false);
    MoveTo(at);
  }

  void SetDriving(bool on)
  {
    if (on)
      m_timer.start();
    else
      m_timer.stop();
    m_drive->setText(on ? "Pause" : "Drive");
  }

  void Refresh()
  {
    if (m_length <= 0)
      return;
    FollowingInfo info;
    m_framework.GetRoutingManager().GetRouteFollowingInfo(info);
    auto const speed =
        measurement_utils::FormatSpeedNumeric(m_speed->value(), measurement_utils::GetMeasurementUnits());
    m_panels->Set(info, QString::fromStdString(speed), m_dark);
    m_car->Set(info);
    auto const format = [](m2::PointD const & p)
    {
      auto const ll = mercator::ToLatLon(p);
      return QString("%1, %2").arg(ll.m_lat, 0, 'f', 6).arg(ll.m_lon, 0, 'f', 6);
    };
    double bearing;
    m_myCoords->setText(format(PointAt(m_at, bearing)));
    int const turn = CurrentTurn();
    if (turn >= 0)
    {
      m_turnCoords->setText(format(m_turns[turn].m_point));
      m_table->selectRow(turn);
    }
    if (!m_position->isSliderDown())
      m_position->setValue(static_cast<int>(m_at / m_length * 1000));
  }

  Framework & m_framework;
  std::vector<RouteDesc> const m_allRoutes;
  std::vector<RouteDesc> m_routes;
  int m_index = 0;
  bool m_dark;
  double m_pendingPosition = -1;
  std::optional<m2::PointD> m_pendingPoint;
  double m_pendingBefore = 0;
  int m_pendingTurn = -1;

  std::vector<m2::PointD> m_path;
  std::vector<double> m_dist;
  std::vector<TurnDesc> m_turns;
  double m_length = 0;
  double m_at = 0;

  qt::common::MapWidget * m_map;
  PhonePanels * m_panels;
  CarPlayCard * m_car;
  QPushButton * m_drive;
  QComboBox * m_place;
  QComboBox * m_road;
  QCheckBox * m_onlyBest;
  QCheckBox * m_autoZoom;
  QSlider * m_playback;
  QLabel * m_speedText;
  QLabel * m_playbackText;
  QPointF m_pressed;
  double m_zoom = 0;
  bool m_restoringZoom = false;
  QSlider * m_position;
  QSlider * m_speed;
  QLabel * m_title;
  QLabel * m_subtitle;
  QLabel * m_turnCoords;
  QLabel * m_myCoords;
  QTableWidget * m_table;
  QTimer m_timer;
};

std::vector<RouteDesc> ReadRoutes(QString const & path)
{
  QFile file(path);
  CHECK(file.open(QIODevice::ReadOnly | QIODevice::Text), (path.toStdString()));
  QTextStream in(&file);
  in.readLine();
  std::vector<RouteDesc> res;
  while (!in.atEnd())
  {
    auto const c = in.readLine().split(',');
    if (c.size() == 6)
      res.push_back({c[0], c[1], {c[2].toDouble(), c[3].toDouble()}, {c[4].toDouble(), c[5].toDouble()}});
  }
  return res;
}
}  // namespace lane_viewer

int main(int argc, char * argv[])
{
  std::setlocale(LC_NUMERIC, "C");
  QApplication app(argc, argv);
  QCommandLineParser args;
  for (auto const * name : {"resources", "user-data", "routes", "images", "shot", "route", "turn", "at", "before"})
    args.addOption({QString(name), QString(name), QString(name)});
  args.addOption({QString("light"), QString("Light mode on the phone")});
  args.addOption({QString("idle"), QString("With --flash: do not move the map")});
  args.addOption({QString("flash"), QString("Drag the map in circles, count flashing pixels and exit")});
  args.addOption({QString("check"), QString("Build all routes, print their lanes and exit")});
  args.process(app);

  // Keeps the data and settings of the viewer apart from an installed Organic Maps.
  auto & platform = GetPlatform();
  platform.SetResourceDir(args.value("resources").toStdString());
  platform.SetWritableDirForTests(args.value("user-data").toStdString());
  platform.SetSettingsDir(args.value("user-data").toStdString());
  lane_viewer::g_imagesDir = args.value("images");

  Q_INIT_RESOURCE(resources_common);
  app.setStyle("Fusion");
  app.setStyleSheet(R"(
    * { font-family: "Segoe UI"; font-size: 14px; color: #e8eaed; }
    QWidget { background: #15181c; }
    #phone { background: #000; border-radius: 26px; }
    #phone * { background: transparent; }
    #title { font-size: 20px; font-weight: 600; }
    #coords { font-family: Consolas; background: #23272e; padding: 4px 7px; border-radius: 6px; }
    QPushButton, QComboBox { background: #2b3038; border: 1px solid #454c57; border-radius: 8px; padding: 7px 12px; }
    QPushButton:hover { background: #39404a; }
    #primary { background: #1a73c4; border-color: #1a73c4; font-weight: 600; }
    QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid #7b8592; border-radius: 4px; background: #23272e; }
    QCheckBox::indicator:checked { background: #6cb4ff; border-color: #6cb4ff; }
    QSlider::groove:horizontal { height: 4px; border-radius: 2px; background: #454c57; }
    QSlider::sub-page:horizontal { height: 4px; border-radius: 2px; background: #1a73c4; }
    QSlider::handle:horizontal { width: 16px; margin: -6px 0; border-radius: 8px; background: #e8eaed; }
    QTableWidget { border: none; }
    QTableWidget::item:selected { background: #24303d; color: #e8eaed; }
    QHeaderView::section { background: #15181c; color: #aeb6c0; border: none; padding: 6px 3px; }
  )");
  qt::common::SetDefaultSurfaceFormat(QApplication::platformName());

  FrameworkParams params;
  params.m_enableDiffs = false;
  Framework framework(params);
  framework.SetupMeasurementSystem();
  framework.Save3dMode(true, true);
  framework.SaveAutoZoom(true);

  lane_viewer::Window window(framework, lane_viewer::ReadRoutes(args.value("routes")), !args.isSet("light"));
  window.resize(1180, 830);
  window.show();

  int checked = 0;
  std::function<void()> const check = [&]
  {
    window.PrintRoute(checked);
    auto const & turns = window.GetTurns();
    for (size_t i = 0; i < turns.size(); ++i)
      if (auto const & t = turns[i]; !t.m_lanes.empty())
        std::printf("turn %zu %.6f,%.6f %s %s\n", i, mercator::YToLat(t.m_point.y), mercator::XToLon(t.m_point.x),
                    DebugPrint(t.m_direction).c_str(), DebugPrint(t.m_lanes).c_str());
    std::fflush(stdout);
    if (++checked == window.GetRoutesCount())
      return QApplication::exit(0);
    window.m_onReady = check;
    QTimer::singleShot(0, &window, [&] { window.Open(checked); });
  };
  QTimer::singleShot(300, &window, [&]
  {
    auto const shot = args.value("shot");
    if (args.isSet("flash"))
    {
      window.m_onReady = [&window, shot, idle = args.isSet("idle")] { window.MeasureFlashes(shot, idle); };
      return window.Start(0, 0);
    }
    if (args.isSet("check"))
      window.m_onReady = check;
    else if (!shot.isEmpty())
      window.m_onReady = [&window, shot]
      { QTimer::singleShot(6000, &window, [&window, shot] { QApplication::exit(window.grab().save(shot) ? 0 : 1); }); };
    if (auto const at = args.value("at").split(','); at.size() == 2)
      return window.StartAt(args.value("route").toInt(), mercator::FromLatLon(at[0].toDouble(), at[1].toDouble()),
                            args.value("before").toDouble());
    window.Start(args.value("route").toInt(), args.isSet("turn") ? args.value("turn").toInt() : -1);
  });
  return QApplication::exec();
}
