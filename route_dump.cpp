// Builds random routes past roads with turn:lanes using the real Organic Maps router and writes them as JSON.
// Reads maps from LANE_MAPS, writes LANE_OUT. LANE_SEED picks another random set.
#include "testing/testing.hpp"

#include "routing/lanes/lanes_recommendation.hpp"
#include "routing/route.hpp"
#include "routing/routing_integration_tests/routing_test_tools.hpp"

#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_data.hpp"
#include "indexer/feature_meta.hpp"
#include "indexer/feature_processor.hpp"
#include "indexer/ftypes_matcher.hpp"
#include "indexer/scales.hpp"

#include "geometry/distance_on_sphere.hpp"
#include "geometry/mercator.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <sstream>

namespace route_dump
{
using namespace routing;
using namespace routing::turns;
using namespace routing::turns::lanes;

size_t constexpr kRoutesPerClass = 3;
size_t constexpr kAttemptsPerClass = 400;

std::string Env(char const * name, std::string const & def)
{
  auto const * value = std::getenv(name);
  return value ? value : def;
}

std::string Quote(std::string const & s)
{
  std::string res = "\"";
  for (unsigned char const c : s)
  {
    if (c == '"' || c == '\\')
      res += '\\';
    res += c < 32 ? ' ' : static_cast<char>(c);
  }
  return res + '"';
}

std::string RoadClass(feature::TypesHolder const & types)
{
  std::string res;
  for (auto const t : types)
  {
    auto const name = classif().GetReadableObjectName(t);
    if (name.starts_with("highway-"))
    {
      res = name.substr(8);
      res = res.substr(0, res.find('-'));
      break;
    }
  }
  return res;
}

std::string Group(std::string const & cls)
{
  if (cls == "motorway" || cls == "motorway_link")
    return cls == "motorway" ? "Freeway" : "Ramp";
  if (cls == "trunk" || cls == "trunk_link")
    return "Highway";
  if (cls == "primary" || cls == "primary_link" || cls == "secondary" || cls == "secondary_link")
    return "Main road";
  if (cls == "tertiary" || cls == "tertiary_link" || cls == "residential" || cls == "unclassified")
    return "City street";
  return {};
}

void WriteLanes(std::ostream & out, LanesInfo const & lanes)
{
  out << '[';
  for (size_t i = 0; i < lanes.size(); ++i)
  {
    out << (i ? "," : "") << "{\"d\":[";
    auto const ways = lanes[i].laneWays.GetActiveLaneWays();
    for (size_t j = 0; j < ways.size(); ++j)
      out << (j ? "," : "") << Quote(DebugPrint(ways[j]));
    out << "],\"r\":" << Quote(DebugPrint(lanes[i].recommendedWay)) << '}';
  }
  out << ']';
}

/// The selection as it was before the fix.
LanesInfo SelectOld(CarDirection direction, LanesInfo lanes)
{
  for (auto & lane : lanes)
    lane.recommendedWay = LaneWay::None;
  // U-turns from left and right lanes are also a part of the fix.
  bool const isUTurn = direction == CarDirection::UTurnLeft || direction == CarDirection::UTurnRight;
  bool const hasSharp = std::ranges::any_of(lanes, [](auto const & lane)
  { return lane.laneWays.Contains(LaneWay::SharpLeft) || lane.laneWays.Contains(LaneWay::SharpRight); });
  if (lanes::impl::SetRecommendedLaneWays(direction, lanes) ||
      ((!isUTurn || hasSharp) && lanes::impl::SetRecommendedLaneWaysApproximately(direction, lanes)) ||
      lanes::impl::SetUnrestrictedLaneAsRecommended(direction, lanes))
    return lanes;
  return {};
}

void WritePoint(std::ostream & out, m2::PointD const & p)
{
  auto const ll = mercator::ToLatLon(p);
  out << '[' << ll.m_lat << ',' << ll.m_lon << ']';
}

UNIT_TEST(DumpLaneRoutes)
{
  std::mt19937 rng(static_cast<unsigned>(std::stoul(Env("LANE_SEED", "1"))));
  std::ofstream out(Env("LANE_OUT", "routes.json"));
  out.precision(8);
  out << "[";
  bool first = true;

  std::vector<std::filesystem::path> maps;
  for (auto const & e : std::filesystem::directory_iterator(Env("LANE_MAPS", "maps")))
    if (e.path().extension() == ".mwm")
      maps.push_back(e.path());
  std::sort(maps.begin(), maps.end());

  for (auto const & path : maps)
  {
    std::vector<platform::LocalCountryFile> const files = {
        platform::LocalCountryFile::MakeTemporary(path.generic_string())};
    integration::VehicleRouterComponents components(files, VehicleType::Car);
    auto const & dataSource = components.GetFeaturesFetcher().GetDataSource();

    std::map<std::string, std::vector<m2::PointD>> tagged;
    feature::ForEachFeature(path.generic_string(), [&](FeatureType & f, uint32_t)
    {
      if (f.GetGeomType() != feature::GeomType::Line)
        return;
      bool hasLanes = false;
      for (auto const t : {feature::Metadata::FMD_TURN_LANES, feature::Metadata::FMD_TURN_LANES_FORWARD,
                           feature::Metadata::FMD_TURN_LANES_BACKWARD})
        hasLanes = hasLanes || !f.GetMetadata(t).empty();
      if (!hasLanes)
        return;
      auto const group = Group(RoadClass(feature::TypesHolder(f)));
      if (group.empty())
        return;
      f.ParseGeometry(FeatureType::BEST_GEOMETRY);
      tagged[group].push_back(f.GetPoint(f.GetPointsCount() / 2));
    });

    std::set<std::pair<int, int>> usedTurns;
    for (auto & [group, points] : tagged)
    {
      std::shuffle(points.begin(), points.end(), rng);
      size_t made = 0;
      for (size_t attempt = 0; attempt < std::min(points.size(), kAttemptsPerClass) && made < kRoutesPerClass;
           ++attempt)
      {
        auto const center = points[attempt];
        std::uniform_real_distribution<double> angle(0, 2 * math::pi);
        std::uniform_real_distribution<double> dist(700, 2500);
        double const a = angle(rng);
        double const b = a + math::pi + std::uniform_real_distribution<double>(-1.2, 1.2)(rng);
        auto const start = mercator::GetSmPoint(center, dist(rng) * std::cos(a), dist(rng) * std::sin(a));
        auto const finish = mercator::GetSmPoint(center, dist(rng) * std::cos(b), dist(rng) * std::sin(b));
        // Only one map is loaded, so the route must not need its neighbors.
        auto const & info = components.GetCountryInfoGetter();
        auto const country = path.stem().string();
        if (info.GetRegionCountryId(start) != country || info.GetRegionCountryId(finish) != country)
          continue;
        auto const [route, code] = integration::CalculateRoute(components, start, {0, 0}, finish);
        if (code != RouterResultCode::NoError || !route || route->GetTotalDistanceMeters() > 8000)
          continue;

        auto const & segments = route->GetRouteSegments();
        std::ostringstream turns;
        turns.precision(8);
        size_t count = 0;
        bool hasNew = false;
        for (size_t i = 0; i < segments.size(); ++i)
        {
          auto const & turn = segments[i].GetTurn();
          if (turn.m_turn == CarDirection::None)
            continue;
          auto const p = segments[i].GetJunction().GetPoint();
          auto const ll = mercator::ToLatLon(p);
          if (!turn.m_lanes.empty())
            hasNew |= usedTurns.emplace(static_cast<int>(ll.m_lat * 2000), static_cast<int>(ll.m_lon * 2000)).second;
          std::string name;
          if (i + 1 < segments.size())
          {
            auto const & info = segments[i + 1].GetRoadNameInfo();
            name = !info.m_destination.empty() ? info.m_destination : !info.m_name.empty() ? info.m_name : info.m_ref;
          }
          turns << (count++ ? "," : "") << "{\"i\":" << i + 1 << ",\"t\":" << Quote(DebugPrint(turn.m_turn))
                << ",\"m\":" << segments[i].GetDistFromBeginningMeters()
                << ",\"s\":" << segments[i].GetTimeFromBeginningSec() << ",\"n\":" << Quote(name)
                << ",\"e\":" << turn.m_exitNum << ",\"l\":";
          WriteLanes(turns, turn.m_lanes);
          turns << ",\"o\":";
          WriteLanes(turns, turn.m_lanes.empty() ? LanesInfo() : SelectOld(turn.m_turn, turn.m_lanes));
          turns << '}';
        }
        if (!hasNew)
          continue;

        out << (first ? "" : ",\n") << "{\"map\":" << Quote(path.stem().string()) << ",\"g\":" << Quote(group)
            << ",\"p\":[";
        first = false;
        ++made;
        std::vector<m2::PointD> poly = {route->GetPoly().Front()};
        for (auto const & s : segments)
          poly.push_back(s.GetJunction().GetPoint());
        for (size_t i = 0; i < poly.size(); ++i)
        {
          out << (i ? "," : "");
          WritePoint(out, poly[i]);
        }
        out << "],\"turns\":[" << turns.str() << "],\"roads\":[";

        // Roads around the route to draw the map.
        std::set<uint32_t> seen;
        bool firstRoad = true;
        m2::PointD last(0, 0);
        for (auto const & p : poly)
        {
          if (last.x != 0 && mercator::DistanceOnEarth(last, p) < 100)
            continue;
          last = p;
          dataSource.ForEachInRect([&](FeatureType & f)
          {
            if (f.GetGeomType() != feature::GeomType::Line || !seen.insert(f.GetID().m_index).second)
              return;
            auto const cls = RoadClass(feature::TypesHolder(f));
            if (Group(cls).empty() && cls != "living_street")
              return;
            f.ParseGeometry(FeatureType::BEST_GEOMETRY);
            out << (firstRoad ? "" : ",") << "[" << Quote(cls);
            firstRoad = false;
            for (size_t i = 0; i < f.GetPointsCount(); ++i)
            {
              out << ',';
              WritePoint(out, f.GetPoint(i));
            }
            out << ']';
          }, mercator::RectByCenterXYAndSizeInMeters(p, 250), scales::GetUpperScale());
        }
        out << "]}";
      }
      LOG(LINFO, (path.stem().string(), group, "tagged roads", points.size(), "routes", made));
    }
  }
  out << "]\n";
}
}  // namespace route_dump
