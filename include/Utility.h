/***************************************************************************
 *   Copyright (C) 2026 by Jan Rheinländer                              *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 3 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the                         *
 *   Free Software Foundation, Inc.,                                       *
 *   51 Franklin Street, Fifth Floor, Boston, MA 02110-1301,  USA.         *
 ***************************************************************************/

#ifndef _UTILITY_H_
#define _UTILITY_H_

#include <cmath>

// Note: C++20 has std::numbers::pi, but there is no unified way of checking for C++20
#if !defined(M_PI)
static constexpr double kPi = 2 * std::acos(0.0);
#else
static constexpr double kPi = M_PI;
#endif

// One nautical mile in meters
static constexpr double kNm = 1852.0;

/**
 * Convert degrees to radians
 * @param value Angle in degrees
 * @return Equivalent angle in radians
 */
double radians(const double value);

/**
 * Convert radians to degrees
 * @param value Angle in radians
 * @return Equivalent angle in degrees
 */
double degrees(const double value);

/**
 * Convert meters per second to nautical miles per hour
 * @param value Speed in meters per second
 * @return Equivalent speed in knots
 */
double knots(const double value);

/**
 * Convert nautical miles per hour to meters per second
 * @param value Speed in nautical miles per hour
 * @return Equivalent speed in meters per second
 */
double mps(const double value);

/**
* Linear 2D interpolation
* The values are assumed to be located in the following square:
* 3 -- 4
* |    |
* 1 -- 2
* The fraction 0 <= k_12 <= 1 is between 1 and 2 resp. 3 and 4, where 0 corresponds to value_1 resp. value_3
* The fraction 0 <= k_13 <= 1 is between 1 and 3 resp. 2 and 4, where 0 corresponds to value_1 resp. value_2
*/
double lerp2d(const double value_1, const double value_2, const double value_3,
              const double value_4, const double k_12, const double k_13);

#endif
