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

#include <iostream>

/**
 * Convert degrees to radians
 * @param degrees Angle in degrees
 * @return Equivalent angle in radians
 */
double radians(const double degrees);

/**
 * Convert radians to degrees
 * @param radians Angle in radians
 * @return Equivalent angle in degrees
 */
double degrees(const double radians);

/// Convert meters to nautical miles
double nautical_mile(const double meters);

/**
 * Convert meters per second to nautical miles per hour
 * @param mps Speed in meters per second
 * @return Equivalent speed in knots
 */
double knots(const double mps);

/**
 * Convert nautical miles per hour to meters per second
 * @param value Speed in nautical miles per hour
 * @return Equivalent speed in meters per second
 */
double mps(const double knots);

/**
 * Convert meters per second to kilometers per hour
 * @param value Speed in meters per second
 * @return Equivalent speed in kilometers per hour
 */
double kph(const double mps);

// Magnitude of u-v vector
double magnitude(const double u, const double v);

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

/**
 * A true wind angle in the range [-pi, +pi]
 *
 * Hide the internal representation of true wind angles
 * Handles conversion
 * Handles arithmetic ensuring that the result is inside the limits
 */
class Direction;

class Twa
{
public:
    // Constructor and conversion
    Twa()
        : val(0.0) {};
    Twa(const double value)
        : val(value) {};
    /**
     * Find True wind angle from wind direction and course
     * The true wind angle is positive for the starboard tack
     *    e.g. wind 30 deg (radians 1.05) course 345 deg (radians  1.83) twa +45  deg (radians +0.78)
     *    e.g. wind 30 deg (radians 1.05) course 170 deg (radians -1.40) twa -140 deg (radians -2.45)
     */
    Twa(const Direction wind, const Direction course);

    // Normalize into range [-pi, +pi]
    void normalize();

    // Comparison
    bool operator==(const Twa other) const;
    bool operator!=(const Twa other) const;
    bool operator>=(const Twa other) const;

    // Output
    /// Return raw value in radians
    double value() const { return val; }

    /// Return raw value in degrees
    double degrees() const;

    /// Absolute value
    Twa abs() const;

    /// -1 if Twa is smaller than zero, otherwise +1
    int sign() const;

    bool upwind() const;

    /// Returns true if the course change from this Twa to the other Twa is a tack or a jibe
    bool is_tack_or_jibe(const Twa other) const;

    bool is_jibe(const Twa other) const;

    // Arithmetic
    // Add value such that the result is in range [-pi, +pi[
    Twa add(const double value) const;

    /**
     * Calculate the twa change from this Twa to other Twa.
     * The result is in range [-pi, +pi[ which means that the smaller of the two possible changes is selected
     * The sign of the result is such that this + twa_change = other
     * Thus a course change to port is positive and to starboard is negative
     *    e.g. this TWA +30 deg (radians 0.52) other TWA -15  deg (radians -0.26) change -45  deg (radians -0.79)
     *    e.g. this TWA +30 deg (radians 0.52) other TWA +170 deg (radians  2.97) change +140 deg (radians  2.44)
     *    e.g. this TWA +30 deg (radians 0.52) other TWA -170 deg (radians -2.97) change +160 deg (radians  2.80)
     */
    double twa_change(const Twa other) const;

    /**
     * Calculate the Twa between this and other Twa
     * The nearer value is selected, for example, the average of -170 and +176 is -177, not +3
     */
    Twa average(const Twa other) const;

private:
    double val;

    /// Normalize value in-place to range [-pi, +pi]
    static void normalize(double& value);
};

/**
 * A direction in the range of [-pi, +pi[
 *
 * Hides the internal representation
 * Handles conversion
 * Handles arithmetic ensuring that the result is inside the limits
 */
class Direction
{
public:
    // Constructors and conversion
    Direction()
        : val(0.0)
    {
    }
    /// Set the raw value of the direction. Might require calling from_compass() afterwards
    Direction(const double value)
        : val(value)
    {
    }

    /**
    * Convert from u-v vector
    * u = x-direction, positive to the right (east)
    * v = y-direction, positive upwards (north)
    */
    Direction(const double u, const double v);

    /// Convert from compass direction [0 degrees, 360 degrees[
    Direction& from_compass();

    /**
    * Convert metereological wind direction in range [-pi, +pi[ to nautical wind direction in range [-pi, +pi[ where
    * -pi/2 => +pi/2 (south wind)
    * +-pi  => 0     (east wind)
    * pi/2  => -pi/2 (north wind)
    * 0     => -pi   (west wind)
    *
    * @return Nautical wind direction in radians
    */
    Direction& from_metereological();

    // Output
    double value() const { return val; }

    /**
    * Convert to compass direction where
    * pi/2  => 0   degrees: north
    * 0     => 90  degrees: east
    * -pi/2 => 180 degrees: south
    * -pi   => 270 degrees: west
    */
    double compass() const;

    // Comparison
    bool operator==(const Direction other) const;

    // Arithmetic
    /**
     * Add and subtract true wind angles such that the result is in range [-pi, +pi[
     *    e.g. this  30 deg (radians 1.05)  plus twa  +45 deg (radians +0.78) result 345 deg (radians 1.83)
     *    e.g. this  30 deg (radians 1.05)  plus twa -140 deg (radians -2.45) result 170 deg (radians 1.40)
     */
    Direction operator+(const Twa value) const;
    Direction& operator+=(const Twa value);
    Direction operator-(const Twa twa) const;

    /**
     * Calculate the course change from this Direction to other Direction.
     * The result is range [-pi, +pi[ which means that the smaller of the two possible course changes is selected
     * The sign of the result corresponds to the mathematical angle (counter-clockwise)
     * Thus a course change to starboard is negative and to port is positive
     *    e.g. this 30 deg (radians 1.05) other 345 deg (radians  1.83) change   45 deg (radians  0.78)
     *    e.g. this 30 deg (radians 1.05) other 170 deg (radians -1.40) change -140 deg (radians -2.45)
     */
    double course_change(const Direction other) const;

    /**
     * Calculate nautical wind direction from course and true wind angle
     *    e.g. this 120 deg (radians -0.52) twa -55 deg (radians -0.96) wind 65 deg (radians 0.44)
     */
    Direction get_wind(const Twa twa) const;

    /**
     * Calculate course from nautical wind direction and true wind angle
     */
    Direction get_course(const Twa twa) const;

private:
    /// Direction as radians in range [-pi, +pi[
    double val;

    /// Normalize value in-place to range [-pi, +pi[
    static void normalize(double& value);
};

std::ostream& operator<<(std::ostream& os, const Twa twa);

std::ostream& operator<<(std::ostream& os, const Direction dir);

#endif
