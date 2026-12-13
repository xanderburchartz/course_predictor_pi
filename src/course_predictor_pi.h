/***************************************************************************
 *   course_predictor_pi: aids for looking ahead on the chart, for OpenCPN
 *   SPDX-License-Identifier: GPL-2.0-or-later
 ***************************************************************************/

#ifndef COURSE_PREDICTOR_PI_H
#define COURSE_PREDICTOR_PI_H

#include <memory>
#include <string>
#include <vector>

#include <wx/wx.h>
#include <wx/timer.h>

#include "ocpn_plugin.h"

#include "feature.h"
#include "rate_of_turn.h"

class CoursePredictorPi : public wxEvtHandler, public opencpn_plugin_118 {
public:
  explicit CoursePredictorPi(void* ppimgr);

  int Init() override;
  bool DeInit() override;
  int GetAPIVersionMajor() override { return 1; }
  int GetAPIVersionMinor() override { return 18; }
  int GetPlugInVersionMajor() override;
  int GetPlugInVersionMinor() override;
  int GetPlugInVersionPatch() override;
  wxBitmap* GetPlugInBitmap() override { return &m_bitmap; }
  wxString GetCommonName() override { return "Course Predictor"; }
  wxString GetShortDescription() override;
  wxString GetLongDescription() override;

  void ShowPreferencesDialog(wxWindow* parent) override;
  void SetPositionFixEx(PlugIn_Position_Fix_Ex& fix) override;
  void SetNMEASentence(wxString& sentence) override;
  void SetColorScheme(PI_ColorScheme cs) override;
  void SetPluginMessage(wxString& id, wxString& body) override;
  // Called once per canvas, also in API 1.18.
  bool RenderOverlay(wxDC& dc, PlugIn_ViewPort* vp) override;
  bool RenderGLOverlay(wxGLContext* context, PlugIn_ViewPort* vp) override;

  enum Missing { kNothing, kPosition, kTurn };
  /** What the own ship's line waits for. */
  Missing Waiting() const;

private:
  static double Now();
  double Turn(double sog) const;
  void OnHeading(const std::string& compass, double degrees);
  OwnShip Own() const;
  void Render(piDC& dc, PlugIn_ViewPort& vp);
  void OnTimer(wxTimerEvent&);
  void OnSignalK(const wxString& body);
  void Config(bool save);

  std::vector<std::unique_ptr<Feature>> m_features;
  // The own ship's rate of turn: received; else from its compass; else from its course over
  // ground, which follows a turn later and jumps about at low speed.
  static constexpr double kMinSog = 2;  // knots
  RateOfTurn m_turn;
  TurnFromAngle m_byHeading{15, 5}, m_byCourse{20, 6};
  // The compass in m_byHeading: one of them as long as it goes on, as two never agree. True or
  // magnetic is the same for a rate.
  double m_courseTime = -1e9;  // a course over ground came in; OpenCPN repeats the last one for a while
  std::string m_compass;
  double m_compassTime = -1e9;
  OwnShip m_fix;
  double m_fixTime = -1e9;
  wxString m_self;  // SignalK's name of the own ship
  std::shared_ptr<ObservableListener> m_listener, m_headingListener, m_courseListener;
  wxTimer m_timer;
  wxBitmap m_bitmap;
};

#endif  // COURSE_PREDICTOR_PI_H
