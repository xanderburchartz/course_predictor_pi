/***************************************************************************
 *   course_predictor_pi: aids for looking ahead on the chart, for OpenCPN
 *   SPDX-License-Identifier: GPL-2.0-or-later
 ***************************************************************************/

#include "rate_of_turn.h"

#include <cmath>
#include <cstdlib>

namespace {
constexpr double kDeg = 57.29577951308232;

bool ChecksumOk(const std::string& s) {
  const size_t star = s.find('*');
  if (star == std::string::npos) return true;
  if (star + 2 >= s.size()) return false;
  unsigned char sum = 0;
  for (size_t i = 1; i < star; i++) sum ^= static_cast<unsigned char>(s[i]);
  return std::strtol(s.substr(star + 1, 2).c_str(), nullptr, 16) == sum;
}
}  // namespace

void RateOfTurn::Add(double v, double now) {
  if (!std::isfinite(v)) return;
  const double dt = now - m_time;
  if (dt > kStale || dt < 0)
    m_value = v;
  else
    m_value += (v - m_value) * (1 - std::exp(-dt / kAverage));
  m_time = now;
}

double RateOfTurn::Get(double now) const { return now - m_time > kStale ? NAN : m_value; }

std::optional<double> RateOfTurn::From0183(const std::string& s) {
  if (s.size() < 9 || s[0] != '$' || s.compare(3, 4, "ROT,") != 0 || !ChecksumOk(s)) return {};
  const size_t comma = s.find(',', 7);
  // The status: "A" valid, "V" not.
  if (comma == std::string::npos || comma == 7 || comma + 1 >= s.size() || s[comma + 1] != 'A') return {};
  const std::string number = s.substr(7, comma - 7);
  char* end = nullptr;
  const double v = std::strtod(number.c_str(), &end);
  if (end == number.c_str() || *end) return {};
  return v;
}

std::optional<double> RateOfTurn::From127251(const std::vector<uint8_t>& d) {
  if (d.size() < 5) return {};
  const int32_t raw = static_cast<int32_t>(uint32_t(d[1]) | uint32_t(d[2]) << 8 | uint32_t(d[3]) << 16 |
                                           uint32_t(d[4]) << 24);
  if (raw >= 0x7ffffffd) return {};  // not available, error, reserved
  return FromRadPerSec(raw * 3.125e-8);
}

double RateOfTurn::FromRadPerSec(double v) { return v * kDeg * 60; }

std::optional<double> HeadingFrom0183(const std::string& s) {
  if (s.size() < 9 || s[0] != '$' || !ChecksumOk(s)) return {};
  const std::string id = s.substr(3, 4);
  if (id != "HDT," && id != "HDG," && id != "HDM,") return {};
  const std::string number = s.substr(7, s.find_first_of(",*\r\n", 7) - 7);
  char* end = nullptr;
  const double v = std::strtod(number.c_str(), &end);
  if (end == number.c_str() || *end || v < 0 || v > 360) return {};
  return v;
}

std::optional<double> HeadingFrom127250(const std::vector<uint8_t>& d) {
  if (d.size() < 3) return {};
  const unsigned raw = d[1] | d[2] << 8;
  if (raw > 62832) return {};  // more than a circle: not available, error, reserved
  return raw * 1e-4 * kDeg;
}

void TurnFromAngle::Clear() {
  m_samples.clear();
  m_rate = RateOfTurn();
  m_turning = false;
}

void TurnFromAngle::Add(double degrees, double now) {
  if (!std::isfinite(degrees)) return;
  if (!m_samples.empty()) {
    const Sample& last = m_samples.back();
    const double dt = now - last.time;
    if (dt == 0) return;
    // The short way round, also over north.
    const double step = std::remainder(degrees - last.angle, 360);
    degrees = last.angle + step;
    // Another compass, or one that starts: no ship turns that fast.
    if (dt < 0 || dt > kGap || std::fabs(step) > 25 * std::fmax(dt, 0.5)) Clear();
  }
  m_samples.push_back({now, degrees});
  while (now - m_samples.front().time > m_window) m_samples.pop_front();
  const double n = m_samples.size(), span = now - m_samples.front().time;
  if (n < 5 || span < m_window / 2) return;
  double t = 0, a = 0, tt = 0, ta = 0;
  for (const Sample& s : m_samples) t += (s.time - now) / n, a += (s.angle - degrees) / n;
  for (const Sample& s : m_samples) {
    const double dt = s.time - now - t;
    tt += dt * dt;
    ta += dt * (s.angle - degrees - a);
  }
  m_rate.Add(ta / tt * 60, now);
  const double v = std::fabs(m_rate.Get(now));
  m_turning = v >= (m_turning ? m_least / 2 : m_least);
}

double TurnFromAngle::Get(double now) const {
  const double v = m_samples.empty() || now - m_samples.back().time > kGap ? NAN : m_rate.Get(now);
  return std::isnan(v) ? NAN : m_turning ? v : 0;
}

double AisRateOfTurn(int r) {
  if (r < -126 || r > 126) return NAN;
  const double v = r / 4.733;
  return r < 0 ? -v * v : v * v;
}
