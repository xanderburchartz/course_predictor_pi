/***************************************************************************
 *   course_predictor_pi: aids for looking ahead on the chart, for OpenCPN
 *   SPDX-License-Identifier: GPL-2.0-or-later
 ***************************************************************************/

#ifndef COURSE_PREDICTOR_TURN_CURVE_H
#define COURSE_PREDICTOR_TURN_CURVE_H

#include <map>
#include <vector>

#include "feature.h"

/**
 * The curved course predictor: the way of the own ship and of AIS targets over the minutes
 * of OpenCPN's own course line, when speed and rate of turn stay as they are. It assumes
 * that the course over ground turns as fast as the heading. Without a rate of turn, or with
 * one that bends the line by less than it is wide, OpenCPN's straight line is all there is.
 */
class TurnCurve : public Feature {
public:
  void Load(wxFileConfig& conf) override;
  void Save(wxFileConfig& conf) override;
  bool Tick(const OwnShip& own) override;
  void Draw(piDC& dc, PlugIn_ViewPort& vp, const OwnShip& own) override;
  void AddSettings(wxWindow* parent, wxSizer* sizer) override;
  void TakeSettings() override;
  bool NeedsTurn() const override { return m_own; }
  void OnMessage(const wxString& id, const wxString& body) override;

  struct Point {
    double lat, lon;
  };
  /** The way from a place: course in degrees, speed in knots, turn in degrees per minute. */
  static std::vector<Point> Way(double lat, double lon, double cog, double sog, double turn, double minutes);

private:
  struct Ship {
    double lat, lon, cog, sog, turn;
    bool alarm, named;
  };
  void ReadCore();
  void DrawWay(piDC& dc, PlugIn_ViewPort& vp, const std::vector<Point>& way, const wxColour& colour, int width);

  bool m_own = true, m_ais = true;
  // OpenCPN's own lines.
  double m_ownMinutes = 5, m_aisMinutes = 6, m_aisMinSog = 0.2;
  bool m_aisLines = true;
  wxColour m_ownColour;
  int m_ownWidth = 3;
  std::vector<Ship> m_ships;
  std::map<int, bool> m_active;  // MMSI: heard of lately, from OpenCPN's "AIS" message
  bool m_drawn = false;
  wxCheckBox *m_cbOwn = nullptr, *m_cbAis = nullptr;
};

#endif  // COURSE_PREDICTOR_TURN_CURVE_H
