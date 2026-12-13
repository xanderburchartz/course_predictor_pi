/***************************************************************************
 *   course_predictor_pi: aids for looking ahead on the chart, for OpenCPN
 *   SPDX-License-Identifier: GPL-2.0-or-later
 ***************************************************************************/

#ifndef COURSE_PREDICTOR_RATE_OF_TURN_H
#define COURSE_PREDICTOR_RATE_OF_TURN_H

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

/**
 * The own ship's rate of turn from NMEA 0183 (ROT), NMEA 2000 (127251) or SignalK
 * (navigation.rateOfTurn), averaged, as a yacht yaws a few degrees in every wave.
 */
class RateOfTurn {
public:
  static constexpr double kAverage = 6;  ///< seconds
  static constexpr double kStale = 5;    ///< seconds without a value: unknown

  void Add(double degPerMin, double now);
  /** Degrees per minute, positive to starboard, or NAN. */
  double Get(double now) const;

  /** "$--ROT,x.x,A": degrees per minute, "-" turns to port. */
  static std::optional<double> From0183(const std::string& sentence);
  /** PGN 127251: SID, then a signed 32-bit rate in 3.125e-8 rad/s. */
  static std::optional<double> From127251(const std::vector<uint8_t>& data);
  /** SignalK has radians per second. */
  static double FromRadPerSec(double v);

private:
  double m_value = 0, m_time = -1e9;
};

/**
 * The rate of turn of a ship without a sensor for it, from how its heading or its course over
 * ground changes: the slope of the best straight line through the last seconds, which the
 * yaw in waves hardly moves, then averaged as a received rate is. A slow turn that could as
 * well be noise counts as none.
 */
class TurnFromAngle {
public:
  static constexpr double kGap = 3;  ///< seconds without a value: begin again

  /** `window`: seconds of values the slope is of; `least`: degrees per minute, less is none. */
  TurnFromAngle(double window, double least) : m_window(window), m_least(least) {}
  void Add(double degrees, double now);
  void Clear();
  /** Degrees per minute, positive to starboard, or NAN: no values lately, or too few yet. */
  double Get(double now) const;

private:
  struct Sample {
    double time, angle;  // the angle runs on past 360
  };
  double m_window, m_least;
  std::deque<Sample> m_samples;
  RateOfTurn m_rate;
  bool m_turning = false;
};

/** "$--HDT,x.x,T", "$--HDG,x.x,..." or "$--HDM,x.x,M": degrees. */
std::optional<double> HeadingFrom0183(const std::string& sentence);
/** PGN 127250: SID, then the heading in 1e-4 rad. */
std::optional<double> HeadingFrom127250(const std::vector<uint8_t>& data);

/** The rate in an AIS message (-126..126) in degrees per minute; NAN for "none" (-128) and
 *  for a ship without a sensor, which only tells that it turns by more than 5 degrees in
 *  30 seconds (-127, 127). */
double AisRateOfTurn(int rotais);

#endif  // COURSE_PREDICTOR_RATE_OF_TURN_H
