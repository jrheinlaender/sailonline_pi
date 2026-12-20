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

//module MeteoRecord;

#include <iostream>

#include "MeteoRecord.h"

MeteoRecord::MeteoRecord()
{
    m_frame_time = timestamp(std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()));
    m_pvalues = nullptr;
}

MeteoRecord::MeteoRecord(const timestamp frame_time, const MeteoParameters type,
                         const double lon_min, const double lon_max, const double lat_min,
                         const double lat_max, const std::size_t lon_num, const std::size_t lat_num,
                         std::shared_ptr<std::vector<std::vector<double>>> pvalues)
    : m_frame_time(frame_time)
    , m_type(type)
    , m_lon_min(lon_min)
    , m_lon_max(lon_max)
    , m_lat_min(lat_min)
    , m_lat_max(lat_max)
    , m_lon_num(lon_num)
    , m_lat_num(lat_num)
    , m_pvalues(pvalues)
{
    m_lon_delta = (m_lon_max - m_lon_min) / (m_lon_num - 1);
    m_lat_delta = (m_lat_max - m_lat_min) / (m_lat_num - 1);
}

MeteoRecord::~MeteoRecord(void) {}

timestamp MeteoRecord::GetFrameTime() const { return m_frame_time; }

MeteoRecord::MeteoParameters MeteoRecord::GetType() const { return m_type; }
double MeteoRecord::GetLonDelta() const { return m_lon_delta; }
double MeteoRecord::GetLatDelta() const { return m_lat_delta; }

std::array<double, 4> MeteoRecord::FindPoint(const double lon, const double lat) const
{
    std::array<double, 4> result{};

    // Note: X-component = U-Component = West-East = Longitude = Ni = Di
    double llon = (lon < 0 ? lon + 360 : lon);
    if (llon < m_lon_min || lat < m_lat_min || llon > m_lon_max || lat > m_lat_max)
        return result;

    // TODO Handle datum line +-180 degrees longitude
    std::size_t coord_x = (llon - m_lon_min) / m_lon_delta;
    std::size_t coord_y = (lat - m_lat_min) / m_lat_delta;

    std::cout << "Point (" << llon << ", " << lat << ") found at "
              << "x=" << coord_x << "=" << (m_lon_min + coord_x * m_lon_delta) << " and "
              << "y=" << coord_y << "=" << (m_lat_min + coord_y * m_lat_delta) << std::endl;

    /**
    * Returned values: (A, B, C, D) with:
    *
    * C(x, y+1)   ...   D(x+1, y+1)
    * ...    (llon, lat) ...
    * A(x, y)     ...   B(x+1, y)
    *
    */
    if (coord_x == m_lon_num)
    {
        if (coord_y == m_lat_num)
        {
            // Single point only
            double A = m_pvalues->at(coord_x).at(coord_y);
            return { A, A, A, A };
        }
        else
        {
            // one x coordinate only
            double A = m_pvalues->at(coord_x).at(coord_y);
            double C = m_pvalues->at(coord_x).at(coord_y + 1);
            return { A, A, C, C };
        }
    }
    else if (coord_y == m_lat_num)
    {
        // one y coordinate only
        double A = m_pvalues->at(coord_x).at(coord_y);
        double B = m_pvalues->at(coord_x + 1).at(coord_y);
        return { A, B, A, B };
    }

    for (std::size_t n = 0; n < 4; ++n)
        result[n] = m_pvalues->at(coord_x + n % 2).at(coord_y + n / 2);

    return result;
}
