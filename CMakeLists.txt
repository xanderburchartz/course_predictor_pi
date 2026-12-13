# course_predictor_pi: aids for looking ahead on the chart, for OpenCPN.
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Built into OpenCPN for iOS by app/cmake/ios-plugins.cmake, which reads the version and the
# names below. The sources use only wxWidgets, the plugin API (1.18) and opencpn-libs
# (plugin_dc, wxJSON), so that the same files can go into the usual plugin template.
set(VERSION_MAJOR 0)
set(VERSION_MINOR 1)
set(VERSION_PATCH 0)
set(COMMON_NAME "Course Predictor")
set(SHORT_DESCRIPTION "Curved course predictor")
set(LONG_DESCRIPTION "Draws where your own ship and AIS targets go when they keep turning as they do now.")
