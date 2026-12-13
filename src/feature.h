/***************************************************************************
 *   course_predictor_pi: aids for looking ahead on the chart, for OpenCPN
 *   SPDX-License-Identifier: GPL-2.0-or-later
 ***************************************************************************/

#ifndef COURSE_PREDICTOR_FEATURE_H
#define COURSE_PREDICTOR_FEATURE_H

#include <wx/wx.h>
#include <wx/fileconf.h>

#include "ocpn_plugin.h"

class piDC;

/** The own ship as OpenCPN last had it; NAN where not known. */
struct OwnShip {
  double lat = NAN, lon = NAN, cog = NAN, sog = NAN;
  double turn = NAN;  ///< degrees per minute, positive to starboard
};

/**
 * One function of the plugin. The plugin holds a list of them, so that another one is a
 * class of its own and a line in CoursePredictorPi::CoursePredictorPi().
 */
class Feature {
public:
  virtual ~Feature() = default;
  /** The plugin's own settings; the path is already set. */
  virtual void Load(wxFileConfig& conf) = 0;
  virtual void Save(wxFileConfig& conf) = 0;
  /** Once a second. True when the chart must be drawn again. */
  virtual bool Tick(const OwnShip& own) = 0;
  virtual void Draw(piDC& dc, PlugIn_ViewPort& vp, const OwnShip& own) = 0;
  /** Its part of the settings, and taking it over on OK. */
  virtual void AddSettings(wxWindow* parent, wxSizer* sizer) = 0;
  virtual void TakeSettings() = 0;
  /** Shows nothing of the own ship without its rate of turn. */
  virtual bool NeedsTurn() const { return false; }
  virtual void OnMessage(const wxString& id, const wxString& body) {}
  /** Dusk or night: a colour of its own must be dimmed, GetGlobalColor's are. */
  bool dark = false;
};

#endif  // COURSE_PREDICTOR_FEATURE_H
