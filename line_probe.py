import sys
p,h=sys.argv[1:3]
s=open(p,encoding='utf8',newline='').read(); assert '\r' not in s
s=s.replace('#include <array>\n','#include <array>\n#include <atomic>\n#include <chrono>\n#include <cstdio>\n#include <cstdlib>\n#include <mutex>\n',1)
s=s.replace('LineShape::LineShape(m2::SharedSpline const & spline','''static std::atomic<long long> g_ns{0}, g_lines{0}, g_seg{0};
static std::mutex g_m; static std::map<int, std::array<long long, 3>> g_z;
struct ProbeT { std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now(); bool on; explicit ProbeT(bool o) : on(o) {} ~ProbeT() { if (on) g_ns += (std::chrono::steady_clock::now() - t).count(); } };
struct ReportT { ~ReportT() {} static void Go() { fprintf(stderr, "PT lines %lld seg %lld ms %.2f\\n", g_lines.load(), g_seg.load(), g_ns / 1e6); std::lock_guard g(g_m); for (auto & [z, v] : g_z) fprintf(stderr, "PZ %d %lld %lld %lld\\n", z, v[0], v[1], v[2]); } };
static bool const g_overlap = std::getenv("OM_OVERLAP") != nullptr;
static bool IsProbed(LineViewParams const & p) { return p.m_color.GetAlpha() < 255 && !p.m_blendInPaintOrder; }

LineShape::LineShape(m2::SharedSpline const & spline''',1)
a='  ASSERT_GREATER(m_spline->GetPath().size(), 1, ());\n'; assert s.count(a)==1
s=s.replace(a,a+'  ProbeT probe(IsProbed(m_params) && drawnLines != nullptr);\n  if (probe.on) { ++g_lines; g_seg += m_spline->GetPath().size() - 1; if (g_lines % 500 == 0) ReportT::Go(); }\n',1)
i=s.index('  m_segmentLevels = drawnLines->Add('); j=s.index('\n',i)+1
s=s[:j]+'''  if (g_overlap)
  {
    auto & v = drawnLines->m_probe[{m_params.m_depth, m_params.m_color.GetRGBA(), m_params.m_pattern.empty()}];
    size_t const n = v.size(); double const r = m_params.m_width / 2 * GetScreenScale(m_params.m_zoomLevel);
    long long touch = 0, bad = 0;
    for (size_t k = 0; k < segments.size(); ++k)
    {
      bool t = false, b = false; auto const & A = segments[k];
      for (size_t q = 0; q < n; ++q)
      {
        auto const & B = v[q]; double const d = r + B.r;
        if (std::max(A.first.x, A.second.x) + d < std::min(B.p.first.x, B.p.second.x) || std::max(B.p.first.x, B.p.second.x) + d < std::min(A.first.x, A.second.x) || std::max(A.first.y, A.second.y) + d < std::min(B.p.first.y, B.p.second.y) || std::max(B.p.first.y, B.p.second.y) + d < std::min(A.first.y, A.second.y)) continue;
        if (SquaredDistance(A, B.p%s) < d * d * 0.98) { t = true; b |= B.level >= m_segmentLevels[k]; }
      }
      touch += t; bad += b;
    }
    for (size_t k = 0; k < segments.size(); ++k) v.push_back({segments[k], r, (int)m_segmentLevels[k]});
    std::lock_guard g(g_m); auto & z = g_z[m_params.m_zoomLevel]; z[0] += segments.size(); z[1] += touch; z[2] += bad;
  }
'''%(', false' if 'Part const & b, bool isJoins)' in s else '')+s[j:]
# vertex building
a='  auto commonParamsBuilder = [this, textures](BaseBuilderParams & p)\n'; assert s.count(a)==1
s=s.replace(a,'  ProbeT probe(IsProbed(m_params) && !m_segmentLevels.empty());\n'+a)
if '#include "drape_frontend/visual_params.hpp"' not in s: s=s.replace('#include "drape_frontend/line_shape.hpp"\n','#include "drape_frontend/line_shape.hpp"\n\n#include "drape_frontend/visual_params.hpp"\n',1)
open(p,'w',encoding='utf8',newline='').write(s)
s=open(h,encoding='utf8',newline='').read()
s=s.replace('''  using Levels = std::vector<uint8_t>;
''','''  using Levels = std::vector<uint8_t>;
  struct ProbeKey { float d; uint32_t c; bool s; auto operator<=>(ProbeKey const &) const = default; };
  struct ProbePart { Part p; double r; int level; };
  std::map<ProbeKey, std::vector<ProbePart>> m_probe;
''',1)
open(h,'w',encoding='utf8',newline='').write(s)
