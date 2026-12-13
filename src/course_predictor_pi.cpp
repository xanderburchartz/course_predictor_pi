/***************************************************************************
 *   course_predictor_pi: aids for looking ahead on the chart, for OpenCPN
 *   SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   Only listens: it sends nothing to the boat's network.
 ***************************************************************************/

#include "course_predictor_pi.h"

#include <chrono>
#include <cmath>

#include <wx/fileconf.h>
#include <wx/filename.h>

#include "pidc.h"
#include "wx/json_defs.h"
#include "wx/jsonreader.h"
#include "wx/jsonval.h"

#include "turn_curve.h"
#include "version.h"

namespace {
constexpr int kPgnRateOfTurn = 127251;
constexpr int kPgnHeading = 127250;
constexpr int kPgnCourse = 129026;
constexpr double kFixAge = 10;  // seconds
constexpr const char* kConfigPath = "/PlugIns/CoursePredictor";
}  // namespace

wxDEFINE_EVENT(EVT_COURSE_PREDICTOR_127251, ObservedEvt);
wxDEFINE_EVENT(EVT_COURSE_PREDICTOR_127250, ObservedEvt);
wxDEFINE_EVENT(EVT_COURSE_PREDICTOR_129026, ObservedEvt);

#ifdef __OCPN__IOS__
// The plugin's page in the Settings of the iOS app says what is missing (app/ios/plugin_rows_ios.cpp).
void ocpnios_RegisterPluginWait(const char* plugin, int (*missing)());
static CoursePredictorPi* s_plugin = nullptr;
#endif

extern "C" DECL_EXP opencpn_plugin* create_pi(void* ppimgr) { return new CoursePredictorPi(ppimgr); }
extern "C" DECL_EXP void destroy_pi(opencpn_plugin* p) { delete p; }

CoursePredictorPi::CoursePredictorPi(void* ppimgr) : opencpn_plugin_118(ppimgr), m_timer(this) {
  m_features.push_back(std::make_unique<TurnCurve>());
}

int CoursePredictorPi::Init() {
  AddLocaleCatalog("opencpn-course_predictor_pi");
  wxFileName icon(GetPluginDataDir("course_predictor_pi"), "course_predictor_pi.svg");
  icon.AppendDir("data");
  m_bitmap = GetBitmapFromSVGFile(icon.GetFullPath(), 32, 32);
  Config(false);
  m_listener = GetListener(NMEA2000Id(kPgnRateOfTurn), EVT_COURSE_PREDICTOR_127251, this);
  Bind(EVT_COURSE_PREDICTOR_127251, [this](ObservedEvt& ev) {
    // OpenCPN's payload is an Actisense frame: the data from byte 13, its length before it.
    const std::vector<uint8_t> p = GetN2000Payload(NMEA2000Id(kPgnRateOfTurn), ev);
    if (p.size() < 14) return;
    if (auto v = RateOfTurn::From127251({p.begin() + 13, p.end()})) m_turn.Add(*v, Now());
  });
  m_headingListener = GetListener(NMEA2000Id(kPgnHeading), EVT_COURSE_PREDICTOR_127250, this);
  Bind(EVT_COURSE_PREDICTOR_127250, [this](ObservedEvt& ev) {
    const std::vector<uint8_t> p = GetN2000Payload(NMEA2000Id(kPgnHeading), ev);
    if (p.size() < 14) return;
    // Byte 7 of the frame: the address of the compass.
    if (auto v = HeadingFrom127250({p.begin() + 13, p.end()})) OnHeading("n2k" + std::to_string(p[7]), *v);
  });
  m_courseListener = GetListener(NMEA2000Id(kPgnCourse), EVT_COURSE_PREDICTOR_129026, this);
  Bind(EVT_COURSE_PREDICTOR_129026, [this](ObservedEvt&) { m_courseTime = Now(); });
#ifdef __OCPN__IOS__
  s_plugin = this;
  ocpnios_RegisterPluginWait("Course Predictor", [] { return s_plugin ? int(s_plugin->Waiting()) : 0; });
#endif
  Bind(wxEVT_TIMER, &CoursePredictorPi::OnTimer, this, m_timer.GetId());
  m_timer.Start(1000);
  return WANTS_OVERLAY_CALLBACK | WANTS_OPENGL_OVERLAY_CALLBACK | WANTS_NMEA_SENTENCES | WANTS_NMEA_EVENTS |
         WANTS_PLUGIN_MESSAGING | WANTS_PREFERENCES | WANTS_CONFIG;
}

bool CoursePredictorPi::DeInit() {
  m_timer.Stop();
  m_listener.reset();
  m_headingListener.reset();
  m_courseListener.reset();
#ifdef __OCPN__IOS__
  s_plugin = nullptr;
  ocpnios_RegisterPluginWait("Course Predictor", nullptr);
#endif
  Config(true);
  return true;
}

int CoursePredictorPi::GetPlugInVersionMajor() { return PLUGIN_VERSION_MAJOR; }
int CoursePredictorPi::GetPlugInVersionMinor() { return PLUGIN_VERSION_MINOR; }
int CoursePredictorPi::GetPlugInVersionPatch() { return PLUGIN_VERSION_PATCH; }
wxString CoursePredictorPi::GetShortDescription() { return _("Curved course line"); }
wxString CoursePredictorPi::GetLongDescription() {
  return _("Shows where your ship and AIS targets go when they keep turning as they do now. "
           "Uses the rate of turn, else the compass or the GPS course.");
}

void CoursePredictorPi::Config(bool save) {
  wxFileConfig* c = GetOCPNConfigObject();
  if (!c) return;
  const wxString old = c->GetPath();
  c->SetPath(kConfigPath);
  for (auto& f : m_features) save ? f->Save(*c) : f->Load(*c);
  c->SetPath(old);
  if (save) c->Flush();
}

void CoursePredictorPi::ShowPreferencesDialog(wxWindow* parent) {
  wxDialog d(parent, wxID_ANY, _("Course Predictor"), wxDefaultPosition, wxDefaultSize,
             wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
  auto* top = new wxBoxSizer(wxVERTICAL);
  for (auto& f : m_features) f->AddSettings(&d, top);
  top->Add(d.CreateButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 5);
  d.SetSizerAndFit(top);
  if (d.ShowModal() != wxID_OK) return;
  for (auto& f : m_features) f->TakeSettings();
  Config(true);  // at once: on a phone or a tablet DeInit may never come
  RequestRefresh(GetOCPNCanvasWindow());
}

double CoursePredictorPi::Now() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}

OwnShip CoursePredictorPi::Own() const {
  if (Now() - m_fixTime > kFixAge) return OwnShip();
  OwnShip o = m_fix;
  o.turn = Turn(o.sog);
  return o;
}

double CoursePredictorPi::Turn(double sog) const {
  const double now = Now();
  double v = m_turn.Get(now);
  if (std::isnan(v)) v = m_byHeading.Get(now);
  if (std::isnan(v) && sog >= kMinSog) v = m_byCourse.Get(now);
  return v;
}

CoursePredictorPi::Missing CoursePredictorPi::Waiting() const {
  bool needs = false;
  for (const auto& f : m_features) needs = needs || f->NeedsTurn();
  if (!needs) return kNothing;
  const OwnShip own = Own();
  if (std::isnan(own.lat) || std::isnan(own.cog) || std::isnan(own.sog)) return kPosition;
  return std::isnan(own.turn) ? kTurn : kNothing;
}

void CoursePredictorPi::SetPositionFixEx(PlugIn_Position_Fix_Ex& fix) {
  m_fix.lat = fix.Lat;
  m_fix.lon = fix.Lon;
  m_fix.cog = fix.Cog;
  m_fix.sog = fix.Sog;
  m_fixTime = Now();
  if (!(fix.Sog >= kMinSog))
    m_byCourse.Clear();
  else if (m_fixTime - m_courseTime < TurnFromAngle::kGap)
    m_byCourse.Add(fix.Cog, m_fixTime);
}

void CoursePredictorPi::OnHeading(const std::string& compass, double degrees) {
  const double now = Now();
  if (compass != m_compass) {
    if (now - m_compassTime < TurnFromAngle::kGap) return;
    m_compass = compass;
    m_byHeading.Clear();
  }
  m_compassTime = now;
  m_byHeading.Add(degrees, now);
}

void CoursePredictorPi::SetNMEASentence(wxString& sentence) {
  if (auto v = RateOfTurn::From0183(sentence.ToStdString())) m_turn.Add(*v, Now());
  const wxString id = sentence.Mid(3, 4);
  if (id == "RMC," || id == "VTG,") m_courseTime = Now();
  if (auto v = HeadingFrom0183(sentence.ToStdString())) OnHeading(sentence.Left(6).ToStdString(), *v);
}

void CoursePredictorPi::SetColorScheme(PI_ColorScheme cs) {
  for (auto& f : m_features) f->dark = cs == PI_GLOBAL_COLOR_SCHEME_DUSK || cs == PI_GLOBAL_COLOR_SCHEME_NIGHT;
}

void CoursePredictorPi::SetPluginMessage(wxString& id, wxString& body) {
  if (id == "OCPN_CORE_SIGNALK") OnSignalK(body);
  for (auto& f : m_features) f->OnMessage(id, body);
}

void CoursePredictorPi::OnSignalK(const wxString& body) {
  // Most deltas are something else: not parsed.
  const bool turn = body.Contains("navigation.rateOfTurn");
  const bool heading = body.Contains("navigation.heading");
  if (body.Contains("navigation.courseOverGround")) m_courseTime = Now();
  if (!turn && !heading && !body.Contains("\"self\"")) return;
  wxJSONValue root;
  wxJSONReader reader;
  if (reader.Parse(body, &root) > 0) return;
  if (root.HasMember("self")) {
    m_self = root["self"].AsString();
    if (!m_self.empty() && !m_self.StartsWith("vessels.")) m_self = "vessels." + m_self;
  }
  if ((!turn && !heading) || (root.HasMember("context") && root["context"].AsString() != m_self)) return;
  wxJSONValue& updates = root["updates"];
  for (int i = 0; i < updates.Size(); i++) {
    wxJSONValue& values = updates[i]["values"];
    for (int k = 0; k < values.Size(); k++) {
      const wxString path = values[k]["path"].AsString();
      wxJSONValue& v = values[k]["value"];
      if (!v.IsDouble() && !v.IsInt()) continue;
      const double number = v.IsInt() ? v.AsInt() : v.AsDouble();
      if (path == "navigation.rateOfTurn") m_turn.Add(RateOfTurn::FromRadPerSec(number), Now());
      if (path == "navigation.headingTrue" || path == "navigation.headingMagnetic")
        OnHeading((path + updates[i]["$source"].AsString()).ToStdString(), number * 180 / M_PI);
    }
  }
}

void CoursePredictorPi::OnTimer(wxTimerEvent&) {
  bool draw = false;
  const OwnShip own = Own();
  for (auto& f : m_features) draw = f->Tick(own) || draw;
  if (draw) RequestRefresh(GetOCPNCanvasWindow());
}

void CoursePredictorPi::Render(piDC& dc, PlugIn_ViewPort& vp) {
  const OwnShip own = Own();
  for (auto& f : m_features) f->Draw(dc, vp, own);
}

bool CoursePredictorPi::RenderOverlay(wxDC& wdc, PlugIn_ViewPort* vp) {
  piDC dc(wdc);
  Render(dc, *vp);
  return true;
}

bool CoursePredictorPi::RenderGLOverlay(wxGLContext*, PlugIn_ViewPort* vp) {
#ifdef __OCPN__IOS__
  // OpenGL ES: the projection of the overlay, and OpenCPN's vertex buffers unbound.
  ocpnios_glcompat_begin_overlay();
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
#endif
  piDC dc;
  dc.SetVP(vp);
  glEnable(GL_BLEND);
  Render(dc, *vp);
  glDisable(GL_BLEND);
  return true;
}
