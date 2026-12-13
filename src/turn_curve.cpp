/***************************************************************************
 *   course_predictor_pi: aids for looking ahead on the chart, for OpenCPN
 *   SPDX-License-Identifier: GPL-2.0-or-later
 ***************************************************************************/

#include "turn_curve.h"

#include <algorithm>
#include <cmath>

#include "pidc.h"
#include "wx/json_defs.h"
#include "wx/jsonreader.h"
#include "wx/jsonval.h"

#include "rate_of_turn.h"

namespace {
constexpr double kMinTurn = 3;    // degrees over the whole line: less looks straight
constexpr double kMinPixels = 24;  // OpenCPN leaves out a shorter line too

bool Ok(double v) { return std::isfinite(v); }
// AIS fills an empty name with "@" or spaces; OpenCPN has "Unknown" until it knows.
bool Named(const char* s) {
  const wxString n = wxString::FromAscii(s).BeforeFirst('@').Strip(wxString::both);
  return !n.empty() && n != "Unknown";
}
}  // namespace

void TurnCurve::Load(wxFileConfig& c) {
  c.Read("CurveOwnShip", &m_own, true);
  c.Read("CurveAis", &m_ais, true);
}

void TurnCurve::Save(wxFileConfig& c) {
  c.Write("CurveOwnShip", m_own);
  c.Write("CurveAis", m_ais);
}

// The minutes and the look of OpenCPN's own course lines.
void TurnCurve::ReadCore() {
  wxFileConfig* c = GetOCPNConfigObject();
  if (!c) return;
  const wxString old = c->GetPath();
  long l;
  wxString s;
  c->SetPath("/Settings");
  if (c->Read("OwnshipCOGPredictorMinutes", &l)) m_ownMinutes = l;
  if (c->Read("OwnshipCOGPredictorWidth", &l)) m_ownWidth = std::clamp<long>(l, 1, 12);
  // OpenCPN's width is in pixels: on a screen with small ones a curve of it is hard to see.
  if (wxWindow* w = GetOCPNCanvasWindow()) m_ownWidth = std::lround(m_ownWidth * std::max(1.0, w->GetContentScaleFactor() * 0.75));
  if (c->Read("OwnshipCOGPredictorColor", &s)) m_ownColour.Set(s);
  c->SetPath("/Settings/AIS");
  c->Read("bShowCOGArrows", &m_aisLines, true);
  double d;
  if (c->Read("CogArrowMinutes", &s) && s.ToDouble(&d)) m_aisMinutes = d;
  if (c->Read("SOGMinimumForCOGDisplay", &s) && s.ToDouble(&d)) m_aisMinSog = d;
  c->SetPath(old);
}

void TurnCurve::OnMessage(const wxString& id, const wxString& body) {
  if (id != "AIS" || !m_ais) return;
  wxJSONValue v;
  wxJSONReader reader;
  if (reader.Parse(body, &v) > 0 || !v.HasMember("mmsi")) return;
  const int mmsi = v["mmsi"].AsInt();
  if (v["removed"].AsBool())
    m_active.erase(mmsi);
  else
    m_active[mmsi] = v["active"].AsBool() && !v["lost"].AsBool() && !v["ownship"].AsBool();
}

bool TurnCurve::Tick(const OwnShip& own) {
  ReadCore();
  m_ships.clear();
  if (m_ais && m_aisLines) {
    ArrayOfPlugIn_AIS_Targets* all = GetAISTargetArray();
    for (size_t i = 0; all && i < all->GetCount(); i++) {
      const PlugIn_AIS_Target* t = all->Item(i);
      const double turn = AisRateOfTurn(t->ROTAIS);
      const auto active = m_active.find(t->MMSI);
      if (active == m_active.end() || !active->second || !Ok(turn)) continue;
      // Not available in an AIS message: course 360, speed 102.3.
      if (t->COG < 0 || t->COG >= 360 || t->SOG <= m_aisMinSog || t->SOG > 102.2) continue;
      m_ships.push_back({t->Lat, t->Lon, t->COG, t->SOG, turn, t->alarm_state == PI_AIS_ALARM_SET, Named(t->ShipName)});
    }
    if (all) {
      WX_CLEAR_ARRAY(*all);
      delete all;
    }
  }
  const bool now = !m_ships.empty() || (m_own && Ok(own.turn));
  const bool draw = now || m_drawn;  // once more, to take the last one away
  m_drawn = now;
  return draw;
}

std::vector<TurnCurve::Point> TurnCurve::Way(double lat, double lon, double cog, double sog, double turn,
                                             double minutes) {
  std::vector<Point> way;
  if (!Ok(lat) || !Ok(lon) || !Ok(cog) || !Ok(sog) || !Ok(turn) || minutes <= 0) return way;
  if (std::fabs(turn * minutes) < kMinTurn) return way;
  // After a full circle it would only go round again.
  minutes = std::min(minutes, 360 / std::fabs(turn));
  // Steps of at most 3 degrees; each goes along the chord, the course halfway.
  const int n = std::clamp(int(std::ceil(std::fabs(turn * minutes) / 3)), 12, 120);
  const double dt = minutes / n, half = turn * dt / 2 * M_PI / 180;
  const double step = sog * dt / 60 * (std::fabs(half) > 1e-9 ? std::sin(half) / half : 1);
  way.push_back({lat, lon});
  for (int i = 0; i < n; i++) {
    double la, lo;
    PositionBearingDistanceMercator_Plugin(lat, lon, cog + turn * (i + 0.5) * dt, step, &la, &lo);
    way.push_back({lat = la, lon = lo});
  }
  return way;
}

void TurnCurve::DrawWay(piDC& dc, PlugIn_ViewPort& vp, const std::vector<Point>& way, const wxColour& colour,
                        int width) {
  if (way.size() < 2) return;
  std::vector<wxPoint> p(way.size());
  double length = 0;
  bool seen = false;
  for (size_t i = 0; i < way.size(); i++) {
    GetCanvasPixLL(&vp, &p[i], way[i].lat, way[i].lon);
    seen = seen || (p[i].x >= 0 && p[i].y >= 0 && p[i].x <= vp.pix_width && p[i].y <= vp.pix_height);
    if (i) length += std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
  }
  if (!seen || length < kMinPixels) return;
  wxColour ink;
  GetGlobalColor("UBLCK", &ink);
  // As OpenCPN's AIS course line: a coloured line with a thin dark one in it, and a dot.
  for (const wxPen& pen : {wxPen(colour, width), wxPen(ink, std::max(1, width / 3))}) {
    dc.SetPen(pen);
    for (size_t i = 1; i < p.size(); i++) dc.StrokeLine(p[i - 1].x, p[i - 1].y, p[i].x, p[i].y);
  }
  dc.SetPen(wxPen(ink, 1));
  dc.SetBrush(wxBrush(colour));
  // A polygon: piDC's circle takes the window's size for the canvas's, which are not the same
  // on a screen with small pixels.
  wxPoint dot[16];
  for (int i = 0; i < 16; i++)
    dot[i] = p.back() + wxPoint(std::lround(1.5 * width * std::cos(i * M_PI / 8)), std::lround(1.5 * width * std::sin(i * M_PI / 8)));
  dc.DrawPolygon(16, dot);
}

void TurnCurve::Draw(piDC& dc, PlugIn_ViewPort& vp, const OwnShip& own) {
  // The colours of the ships themselves (ais.cpp): without a name, with one, alarm.
  wxColour target, noName, alarm;
  GetGlobalColor("UINFG", &target);
  GetGlobalColor("CHYLW", &noName);
  GetGlobalColor("URED", &alarm);
  for (const Ship& s : m_ships)
    DrawWay(dc, vp, Way(s.lat, s.lon, s.cog, s.sog, s.turn, m_aisMinutes), s.alarm ? alarm : s.named ? target : noName,
            m_ownWidth);
  if (!m_own || !Ok(own.turn) || !Ok(own.sog) || own.sog < 0.3) return;
  wxColour c = m_ownColour.IsOk() ? m_ownColour : alarm;
  if (dark) c.Set(c.Red() * 3 / 5, c.Green() * 3 / 5, c.Blue() * 3 / 5);
  DrawWay(dc, vp, Way(own.lat, own.lon, own.cog, own.sog, own.turn, m_ownMinutes), c, m_ownWidth);
}

void TurnCurve::AddSettings(wxWindow* parent, wxSizer* sizer) {
  auto* box = new wxStaticBoxSizer(wxVERTICAL, parent, _("Curved Course Line"));
  m_cbOwn = new wxCheckBox(box->GetStaticBox(), wxID_ANY, _("Own Ship"));
  m_cbAis = new wxCheckBox(box->GetStaticBox(), wxID_ANY, _("AIS Targets"));
  m_cbOwn->SetValue(m_own);
  m_cbAis->SetValue(m_ais);
  box->Add(m_cbOwn, 0, wxALL, 5);
  box->Add(m_cbAis, 0, wxALL, 5);
  sizer->Add(box, 0, wxEXPAND | wxALL, 5);
}

void TurnCurve::TakeSettings() {
  m_own = m_cbOwn->GetValue();
  m_ais = m_cbAis->GetValue();
}
