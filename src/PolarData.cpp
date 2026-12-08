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

#include "Utility.h"
#include "PolarData.h"

namespace
{
static constexpr double kSpacingDelta = 1E-3;
}

PolarData::PolarData()
    : initialized(false)
{
}

PolarData::~PolarData() {}

void PolarData::SetTwsValues(std::vector<double> tws_values)
{
    m_tws_values = std::move(tws_values);
    initialized = false;
}

void PolarData::SetTwaValues(std::vector<double> twa_values)
{
    m_twa_values = std::move(twa_values);
    initialized = false;
}

void PolarData::AppendSpeeds(std::vector<double> speeds)
{
    m_speeds.emplace_back(std::move(speeds));
    initialized = false;
}

void PolarData::Clear()
{
    m_twa_values.clear();
    m_tws_values.clear();
    m_speeds.clear();
    initialized = false;
}

bool PolarData::Initialize()
{
    if (initialized)
        return true;

    // Consistency checks
    if (m_tws_values.size() < 2 || m_twa_values.size() < 2 || m_speeds.empty())
        return false;

    if (m_speeds.size() != m_twa_values.size())
        return false;

    if (m_speeds.front().size() != m_tws_values.size())
        return false;

    // Check completeness and spacing
    m_tws_delta = m_tws_values[1] - m_tws_values[0];
    for (std::size_t i = 2; i < m_tws_values.size(); ++i)
        if (std::fabs(m_tws_values[i] - m_tws_values[i - 1] - m_tws_delta) > kSpacingDelta)
            return false;

    m_twa_delta = m_twa_values[1] - m_twa_values[0];
    for (std::size_t i = 2; i < m_twa_values.size(); ++i)
        if (std::fabs(m_twa_values[i] - m_twa_values[i - 1] - m_twa_delta) > kSpacingDelta)
            return false;

    // TODO: In a later version, interpolate missing data and/or regularize the spacing?
    initialized = true;
    std::cout << "Found m_twa_delta=" << m_twa_delta << " and m_tws_delta=" << m_tws_delta
              << std::endl;
    return true;
}

double PolarData::FindSpeed(const double twa, const double tws) const
{
    std::cout << "FindSpeed for twa=" << twa << " and tws=" << tws << std::endl;
    // TODO Currently twa is in degrees and tws in m/s
    if (!initialized)
        return -1.0;

    if (twa <= 0.0 || twa >= 180.0 || tws <= 0.0)
        return 0.0;

    // Note: No extrapolation happens for extreme values
    if (twa >= m_twa_values.back())
    {
        if (tws >= m_tws_values.back())
        {
            return m_speeds.back().back();
        }
        else
        {
            // The check tws >= m_tws_values.back() ensures that tws_idx < m_tws_values.size() - 1
            std::size_t tws_idx = static_cast<std::size_t>(tws / m_tws_delta);
            double k = std::fmod(tws, m_tws_delta);
            return std::lerp(m_speeds.back()[tws_idx], m_speeds.back()[tws_idx + 1], k);
        }
    }
    else if (tws >= m_tws_values.back())
    {
        // The check twa >= m_twa_values.back() ensures that twa_idx < m_twa_values.size() - 1
        std::size_t twa_idx = static_cast<std::size_t>(twa / m_twa_delta);
        double k = std::fmod(twa, m_twa_delta);
        return std::lerp(m_speeds[twa_idx].back(), m_speeds[twa_idx + 1].back(), k);
    }

    std::size_t tws_idx = static_cast<std::size_t>(tws / m_tws_delta);
    std::size_t twa_idx = static_cast<std::size_t>(twa / m_twa_delta);
    std::cout << "tws_idx=" << tws_idx << ", twa_idx=" << twa_idx << std::endl;
    double tws_k = std::fmod(tws, m_tws_delta);
    double twa_k = std::fmod(twa, m_twa_delta);
    std::cout << "tws_k=" << tws_k << ", twa_k=" << twa_k << std::endl;
    return lerp2d(m_speeds[twa_idx][tws_idx], m_speeds[twa_idx][tws_idx + 1],
                  m_speeds[twa_idx + 1][tws_idx], m_speeds[twa_idx + 1][tws_idx + 1], tws_k, twa_k);
}

}
