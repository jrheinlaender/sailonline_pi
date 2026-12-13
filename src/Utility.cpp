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

double radians(const double value) { return std::numbers::pi * value / 180.0; }

double degrees(const double value) { return 180.0 * value / std::numbers::pi; }

double knots(const double value) { return value * 3600.0 / kNm; }

double mps(const double value) { return value / 3600.0 * kNm; }

double lerp2d(const double value_1, const double value_2, const double value_3,
              const double value_4, const double k_12, const double k_13)
{
    double value_12 = std::lerp(value_1, value_2, k_12);
    double value_34 = std::lerp(value_3, value_4, k_12);

    return std::lerp(value_12, value_34, k_13);
}
