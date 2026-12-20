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

#include <numbers>
#include <cmath>

#include "Utility.h"

using std::numbers::pi;

namespace
{
// One nautical mile in meters
static constexpr double kNm = 1852.0;
}

double radians(const double degrees) { return pi * degrees / 180.0; }

double degrees(const double radians) { return 180.0 * radians / pi; }

double nautical_mile(const double meters) { return meters / kNm; }

double knots(const double mps) { return mps * 3600.0 / kNm; }

double mps(const double knots) { return knots / 3600.0 * kNm; }

double kph(const double mps) { return mps / 1000.0 * 3600.0; }

double magnitude(const double u, const double v) { return sqrt(pow(u, 2) + pow(v, 2)); }

double lerp2d(const double value_1, const double value_2, const double value_3,
              const double value_4, const double k_12, const double k_13)
{
    double value_12 = std::lerp(value_1, value_2, k_12);
    double value_34 = std::lerp(value_3, value_4, k_12);

    return std::lerp(value_12, value_34, k_13);
}

// Implementation of class Twa
Twa::Twa(const Direction wind, const Direction course)
{
    val = course.value() - wind.value();
    normalize(val);
}
void Twa::normalize() { normalize(val); }

bool Twa::operator==(const Twa other) const { return val == other.val; }

bool Twa::operator!=(const Twa other) const { return val != other.val; }

bool Twa::operator>=(const Twa other) const { return val >= other.val; }

double Twa::degrees() const { return ::degrees(val); }

Twa Twa::abs() const { return std::fabs(val); }

int Twa::sign() const { return val < 0.0 ? -1 : +1; }

bool Twa::upwind() const { return std::fabs(val) <= pi / 2; }

bool Twa::is_tack_or_jibe(const Twa other) const
{
    // This simply checks that the true wind angles have different sign
    return val * other.val < 0.0;
}

bool Twa::is_jibe(const Twa other) const { return std::fabs(val - other.val) > pi; }

Twa Twa::add(const double value) const
{
    double result = val + value;
    normalize(result);
    return result;
}

double Twa::twa_change(const Twa other) const
{
    double result = other.val - val;

    if (result < -pi)
        result += 2 * pi;
    else if (result >= pi)
        result -= 2 * pi;

    return result;
}

Twa Twa::average(const Twa other) const
{
    double avg = 0.5 * (val + other.val);

    /**
     * The above average is good for the following cases:
     *    a) Both Twas are either positive or negative
     *    b) Angle between Twas is smaller than 180 degrees
     *       i.e. std::fabs(val - other.val) <= pi
     * Otherwise it must be corrected by -pi (examples):
     *    -2   and +180: -91
     *    -170 and +176: -177
     */

    return (std::fabs(val - other.val) > pi) ? avg - pi : avg;
}

void Twa::normalize(double& value)
{
    if (value < -pi)
        value += 2 * pi;
    else if (value > pi)
        value -= 2 * pi;
}

// Implementation of class Direction
Direction::Direction(const double u, const double v)
{
    val = std::atan2(v, u);
    if (val >= pi)
        val -= 2 * pi; // atan2() has range [-pi, +pi]
}

Direction& Direction::from_compass()
{
    val = -1 * radians(val - 90.0);
    if (val >= pi)
        val -= 2 * pi;
    return *this;
}

Direction& Direction::from_metereological()
{
    val -= pi;
    if (val < -pi)
        val += 2 * pi;
    return *this;
}

double Direction::compass() const
{
    double result = -1 * ::degrees(val) + 90.0;
    return (result < 0.0 ? result + 360.0 : result);
}

// Comparison
bool Direction::operator==(const Direction other) const { return val == other.val; }

// Arithmetic
Direction Direction::operator+(const Twa twa) const
{
    double result = val + twa.value();
    normalize(result);
    return result;
}

Direction& Direction::operator+=(const Twa twa)
{
    val += twa.value();
    normalize(val);
    return *this;
}

Direction Direction::operator-(const Twa twa) const
{
    double result = val - twa.value();
    normalize(result);
    return result;
}

double Direction::course_change(const Direction other) const
{
    double result = other.val - val;
    normalize(result);
    return result;
}

Direction Direction::get_wind(const Twa twa) const { return *this - twa; }

Direction Direction::get_course(const Twa twa) const { return *this + twa; }

void Direction::normalize(double& value)
{
    if (value < -pi)
        value += 2 * pi;
    else if (value >= pi)
        value -= 2 * pi;
}

std::ostream& operator<<(std::ostream& os, const Twa twa)
{
    os << twa.value();
    return os;
}

std::ostream& operator<<(std::ostream& os, const Direction dir)
{
    os << dir.value();
    return os;
}
