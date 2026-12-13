# Course Predictor

A plugin for OpenCPN with aids for looking ahead on the chart. Its first one is the curved course line.

## Curved course line
Where the own ship and AIS targets go when speed and rate of turn stay as they are, over the same minutes and in
the same colours as OpenCPN's straight course lines. OpenCPN's own lines stay; without a rate of turn they are all there is.

- **Own ship**, from the first of these that is there:
  1. the rate of turn from NMEA 0183 (`ROT`), NMEA 2000 (PGN 127251) or Signal K
     (`navigation.rateOfTurn`), averaged over 6 seconds. Unknown after 5 seconds without a value;
  2. the compass: how the heading changed over 15 seconds (NMEA 0183 `HDT`, `HDG`, `HDM`, PGN 127250 or
     Signal K). With more than one compass, the first that came in, as long as it goes on. Less than 5 degrees per
     minute counts as none. Unknown after 3 seconds without a heading;
  3. the course over ground over 20 seconds, from 2 knots. Less than 6 degrees per minute counts as none.

  Computed from the compass, half of a turn that begins shows after about 12 seconds; the course over
  ground follows later. A yaw of 5 degrees to both sides in waves gives no line.
- **AIS**: the rate of turn in the ship's position report. Class B has none. A ship without a turn sensor only
  reports "more than 5 degrees in 30 seconds": no line, as there is no number.
- It assumes that the course over ground turns as fast as the heading.
- No line below 3 degrees of turn over its whole length; at most one full circle.

The plugin only listens. It needs plugin API 1.18.

## Building
It is made for [OpenCPN for iOS](https://github.com/xanderburchartz/opencpn-ios) and compiled into the app; there is
no package for other systems. The sources use only wxWidgets, the plugin API and `opencpn-libs` (plugin_dc, wxJSON); the parts for iOS
are behind `__OCPN__IOS__`.

The calculation of the rate of turn has a test of its own:

    clang++ -std=c++17 -Isrc test/rate_of_turn_test.cpp src/rate_of_turn.cpp && ./a.out

## Another function
A class after `Feature` (src/feature.h) and a line in the constructor of `CoursePredictorPi`.

## License
GPL-2.0-or-later, see [COPYING](COPYING).
