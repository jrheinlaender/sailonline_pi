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

#include <cmath>
#include <iostream>

#include <MeteoTimeline.h>
#include <MeteoRecordSet.h>

void MeteoTimeline::Clear() { m_timeline.clear(); }

void MeteoTimeline::Append(MeteoRecordSet set) { m_timeline.emplace_back(std::move(set)); }

namespace
{
double smoothe_k(const double k) { return (3.0 - 2.0 * k) * k * k; }

// TODO Use std::lerp (C++20)
double lerp(const double a, const double b, const double t) { return a + t * (b - a); }

double magnitude(const double u, const double v) { return sqrt(pow(u, 2) + pow(v, 2)); }

// Angle in radians between -PI and +PI
double angle(const double u, const double v) { return atan2(v, u); }
}

std::pair<double, double>
MeteoTimeline::GetInterpolatedValue(const timestamp ts, const double lon, const double lat,
                                    const MeteoRecord::MeteoParameters type_u,
                                    const MeteoRecord::MeteoParameters type_v) const
{
    std::pair<double, double> result{ -1.0, -1.0 };
    std::cout << "Interpolating for " << ts << " at(" << lon << ", " << lat << ")" << std::endl;

    // Search matching MeteoRecordSet
    // Note: std::lower_bound() returns the first RecordSet that is not ordered before ts
    auto it_set_high = std::lower_bound(m_timeline.begin(), m_timeline.end(), ts,
                                        [](const MeteoRecordSet& lhs, timestamp rhs) -> bool
                                        { return lhs.GetReferenceTime() < rhs; });
    // TODO Extrapolate for case it_set_high == m_timeline.end() if distance is
    // acceptable?
    if (it_set_high == m_timeline.end())
        return result; // time is later than last recordset
    if (it_set_high == m_timeline.begin())
        return result; // time is before first recordset
    auto it_set_low = it_set_high - 1;
    std::cout << "Recordset before: " << it_set_low->GetReferenceTime()
              << ", after: " << it_set_high->GetReferenceTime() << std::endl;

    // Get records with given type
    auto it_rec_u_low = it_set_low->Find(type_u);
    auto it_rec_v_low = it_set_low->Find(type_v);
    auto it_rec_u_high = it_set_high->Find(type_u);
    auto it_rec_v_high = it_set_high->Find(type_v);

    if (it_rec_u_low == it_set_low->End() || it_rec_v_low == it_set_low->End()
        || it_rec_u_high == it_set_low->End() || it_rec_v_high == it_set_low->End())
        return result;

    /**
    * Get interpolation base points, surrounding (lon, lat)
    * Returned values: (A, B, C, D) with:
    *
    * C(x, y+1)   ...   D(x+1, y+1)
    * ...    (lon, lat) ...
    * A(x, y)     ...   B(x+1, y)
    *
    * Note: X-component = U-component = West ->East  = Longitude = Ni = Di
    *       Y-component = V-component = North->South = Latitude  = Nj = Dj
    */
    // TODO Since all grids are identical, the 2-4th FindPoint() can be simplified
    std::array<double, 4> low_u = it_rec_u_low->second.FindPoint(lon, lat);
    std::array<double, 4> low_v = it_rec_v_low->second.FindPoint(lon, lat);
    std::array<double, 4> high_u = it_rec_u_high->second.FindPoint(lon, lat);
    std::array<double, 4> high_v = it_rec_v_high->second.FindPoint(lon, lat);

    // TODO: It might be worthwhile to cache the results up to here

    double k_temporal
        = double((ts - it_set_low->GetReferenceTime()).count())
          / double((it_set_high->GetReferenceTime() - it_set_low->GetReferenceTime()).count());
    std::cout << "Temporal interpolation with k=" << k_temporal << std::endl;

    /**
    * Temporal smoothing
    * Cost: 1x (3 MUL, 1 ADD) if applicable
    */
    k_temporal = smoothe_k(k_temporal);

    // Temporal interpolation
    std::array<double, 4> u;
    std::array<double, 4> v;

    for (std::size_t n = 0; n < 4; ++n)
    {
        /**
         * Cost: 8x (1 MUL, 2 ADD)
         */
        u[n] = lerp(low_u[n], high_u[n], k_temporal);
        v[n] = lerp(low_v[n], high_v[n], k_temporal);
        std::cout << "Point " << n << " u-value from " << low_u[n] << " to " << high_u[n]
                  << ", result=" << u[n] << std::endl;
        std::cout << "Point " << n << " v-value from " << low_v[n] << " to " << high_v[n]
                  << ", result=" << v[n] << std::endl;
    }

    // Note: Since records are assumed to have identical grids, it is sufficient to calculate this from the low records
    // TODO And since u and v grids are identical, k_u_x == k_v_x etc.
    double k_u_x = std::fabs(std::fmod(lon, it_rec_u_low->second.GetLonDelta())
                             / it_rec_u_low->second.GetLonDelta());
    double k_u_y = std::fabs(std::fmod(lat, it_rec_u_low->second.GetLatDelta())
                             / it_rec_u_low->second.GetLatDelta());
    double k_v_x = std::fabs(std::fmod(lon, it_rec_v_low->second.GetLonDelta())
                             / it_rec_v_low->second.GetLonDelta());
    double k_v_y = std::fabs(std::fmod(lat, it_rec_v_low->second.GetLatDelta())
                             / it_rec_v_low->second.GetLatDelta());
    // The interpolation basepoint is always West and South of (lat, lon)
    if (lon < 0)
    {
        k_u_x = 1.0 - k_u_x;
        k_v_x = 1.0 - k_v_x;
    }
    if (lat < 0)
    {
        k_u_y = 1.0 - k_u_y;
        k_v_y = 1.0 - k_v_y;
    }

    std::cout << "lon=" << lon << ", Delta=" << it_rec_u_low->second.GetLonDelta() << std::endl;
    std::cout << "lat=" << lat << ", Delta=" << it_rec_u_low->second.GetLatDelta() << std::endl;
    std::cout << "Spatial interpolation with k_u_x=" << k_u_x << ", k_u_y=" << k_u_y << std::endl;

    /**
    * Spatial interpolation
    * Cost:
    *   Scalar:
    *     (6 MUL, 6 ADD) for x- and y-components
    *     2 MUL, 1 SQRT, 1 ATAN
    */
    double u_AB = lerp(u[0], u[1], k_u_x); // A to B
    double u_CD = lerp(u[2], u[3], k_u_x); // C to D
    double U = lerp(u_AB, u_CD, k_u_y); // AB to CD
    double v_AB = lerp(v[0], v[1], k_v_x); // A to B
    double v_CD = lerp(v[2], v[3], k_v_x); // C to D
    double V = lerp(v_AB, v_CD, k_v_y); // AB to CD

    std::cout << "U=" << U << ", V=" << V << ", M=" << magnitude(U, V) << ", A=" << angle(U, V)
              << "(" << -angle(U, V) / 3.141592 * 180.0 - 90.0 << "°)" << std::endl;

    //TODO !!!!!!!!!!!!!!!! Units? Metereological wind direction?
    // angle(u,v) = atan2(v,u)
    // u = x-direction, positive to the right (east)
    // v = y-direction, positive upwards (north)
    // radians 0     = 90° east
    // radians pi/2  = 0° north
    // radians -pi/2 = 180° south
    // radians +-pi  = 270° west
    return { magnitude(U, V) * 3600.0 / 1852.0, -angle(U, V) / 3.141592 * 180.0 - 90.0 };
}
