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
// True wind speeds and true wind angles that differ by less than this value are assumed to be equal
// Currently 0.001 meter per second and 0.001 rad (0.057°)
static constexpr double kSpacingDelta = 1E-3;
// True wind speed below which no boat movement is expected
static constexpr double kTwsZero = 1E-3;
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

    m_optimal_angles.clear(); // Clear cache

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

    m_optimal_angles.clear();
    m_optimal_angles.resize(m_tws_values.size());
    std::fill(m_optimal_angles.begin(), m_optimal_angles.end(),
              std::pair<double, double>{ 0.0, 0.0 });

    // TODO: In a later version, interpolate missing data and/or regularize the spacing?
    initialized = true;
    std::cout << "Found m_twa_delta=" << m_twa_delta << " and m_tws_delta=" << m_tws_delta
              << std::endl;
    return true;
}

double PolarData::FindSpeed(const Twa twa, const double tws) const
{
    std::cout << "FindSpeed for twa=" << twa << " and tws=" << tws << std::endl;
    if (!initialized)
        return -1.0;

    if (twa.value() <= 0.0 || tws <= kTwsZero)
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
        std::size_t twa_idx = static_cast<std::size_t>(twa.value() / m_twa_delta);
        double k = std::fmod(twa.value(), m_twa_delta);
        return std::lerp(m_speeds[twa_idx].back(), m_speeds[twa_idx + 1].back(), k);
    }

    std::size_t tws_idx = static_cast<std::size_t>(tws / m_tws_delta);
    std::size_t twa_idx = static_cast<std::size_t>(twa.value() / m_twa_delta);
    double tws_k = std::fmod(tws, m_tws_delta);
    double twa_k = std::fmod(twa.value(), m_twa_delta);
    double result = lerp2d(boatspeed(twa_idx, tws_idx), boatspeed(twa_idx, tws_idx + 1),
                           boatspeed(twa_idx + 1, tws_idx), boatspeed(twa_idx + 1, tws_idx + 1),
                           tws_k, twa_k);
    return result;
}

namespace
{
double iterSolveOptimalAngle(const double low_bs, const Twa low_twa, const double high_bs,
                             const Twa high_twa, const Twa twa_start)
{

    double d_twa = high_twa.value() - low_twa.value();
    double d_bs = high_bs - low_bs;
    double twa_low = low_twa.value();
    double twa_next = twa_start.value();
    double twa;
    unsigned it = 0;
    do
    {
        twa = twa_next;
        /**
     * The range of atan() is -pi/2 to +pi/2 degrees, therefore true wind angles
     * must be corrected. Note that using atan2() does not help. Since d_bs can
     * be positive or negative, while the denominator is always positive, the
     * result of atan2() will always be in the first or second quadrant.
     */
        twa_next = atan(d_bs / ((twa - twa_low) * d_bs + d_twa * low_bs));
        if (twa > std::numbers::pi / 2)
            twa_next += std::numbers::pi;
        if (twa > 3 * std::numbers::pi / 2)
            twa_next += std::numbers::pi;
    } while (std::fabs(twa_next - twa) > 1E-5 && ++it < 20);

    return twa_next;
}
}

std::pair<double, double> PolarData::FindOptimalAngles(const std::size_t tws_idx)
{
    std::pair<double, double> result{ 0.0, 0.0 };

    if (!initialized)
        return result;


    if (m_optimal_angles[tws_idx] != std::pair<double, double>{ 0.0, 0.0 })
        return m_optimal_angles[tws_idx];

    // Index 0 = upwind, index 1 = downwind
    std::array<std::pair<std::size_t, double>, 2> vmg_max{
        std::pair<std::size_t, double>{ 0, 0.0 }, std::pair<std::size_t, double>{ 0, 0.0 }
    };

    // Find twa for maximum vmg for upwind and downwind angles
    for (const Twa twa : m_twa_values)
    {
        std::size_t twa_idx = static_cast<std::size_t>(twa.value() / m_twa_delta);
        double vmg = cos(twa.value()) * boatspeed(twa_idx, tws_idx);
        if (twa.value() <= std::numbers::pi / 2)
        {
            if (vmg > vmg_max[0].second)
                vmg_max[0] = { twa_idx, vmg };
        }
        else
        {
            if (vmg < vmg_max[1].second)
                vmg_max[1] = { twa_idx, vmg };
        }
    }


    // interpolate the best vmg (as it often lies between entries in the polar)
    for (size_t idx = 0; idx < 2; ++idx)
    {
        int upwind = (idx == 0 ? 1 : -1);
        double twa_idx_m = vmg_max[idx].first;

        if (twa_idx_m > 0 && twa_idx_m < m_twa_values.size() - 1)
        {
            std::size_t twa_idx_l = twa_idx_m - 1;
            std::size_t twa_idx_r = twa_idx_m + 1;
            double twa_l = m_twa_values[twa_idx_l];
            double twa_m = m_twa_values[twa_idx_m];
            double twa_r = m_twa_values[twa_idx_r];
            double bs_l = boatspeed(twa_idx_l, tws_idx);
            double bs_m = boatspeed(twa_idx_m, tws_idx);
            double bs_r = boatspeed(twa_idx_r, tws_idx);

            /**
            * Check gradient to decide whether extremum is left or right of max_twa
            * Note that it is possible to have an extremum on either side
            */
            double d_bs_l = bs_m - bs_l;
            double d_bs_r = bs_r - bs_m;
            double d_twa_l = twa_m - twa_l;
            double d_twa_r = twa_r - twa_m;
            double vmg_l = 0.0;
            double vmg_r = 0.0;
            double twa_1 = twa_m; // Best guess at result
            double twa_2 = twa_m;

            if (d_twa_l > 1E-6)
            {
                double grad_l = d_bs_l / d_twa_l * cos(twa_m) - sin(twa_m) * bs_m;
                if (grad_l * upwind < 0.0)
                    twa_1 = iterSolveOptimalAngle(bs_l, twa_l, bs_m, twa_m, twa_m - 0.25 * d_twa_l);
                // Find VMG from linear interpolated bs at twa
                vmg_l = upwind * cos(twa_1) * (bs_m - (twa_m - twa_1) / d_twa_l * d_bs_l);
            }
            if (d_twa_r > 1E-6)
            {
                double grad_r = d_bs_r / d_twa_r * cos(twa_m) - sin(twa_m) * bs_m;
                if (grad_r * upwind > 0.0)
                    twa_2 = iterSolveOptimalAngle(bs_m, twa_m, bs_r, twa_r, twa_m + 0.25 * d_twa_r);
                vmg_r = upwind * cos(twa_2) * (bs_m + (twa_2 - twa_m) / d_twa_r * d_bs_r);
            }

            if (idx == 0)
                result.first = vmg_l > vmg_r ? twa_1 : twa_2;
            else
                result.second = vmg_l > vmg_r ? twa_1 : twa_2;
        }
    }

    // Cache result for further use
    m_optimal_angles[tws_idx] = result;

    return result;
}

std::pair<Twa, Twa> PolarData::FindOptimalAngles(const double tws)
{
    if (tws < 0.0)
        return { -1.0, -1.0 };

    // Search polar rows between which the wind speed lies
    std::size_t tws_idx = static_cast<std::size_t>(tws / m_tws_delta);

    // No optimal angles can be found at zero wind speed
    // TODO Use 45° and 135° as best guess?
    if (tws_idx == 0 && m_tws_values.front() < kTwsZero)
        return FindOptimalAngles(
            m_tws_values[1]); // Initialize() checks for m_tws_values.size() >= 2

    if (tws_idx == m_tws_values.size() - 1)
        return FindOptimalAngles(m_tws_values.back());

    const auto opt_before = FindOptimalAngles(tws_idx);
    const auto opt_after = FindOptimalAngles(tws_idx + 1);

    // Linear interpolation, could be improved by using 1st derivatives
    double tws_ratio = std::fmod(tws, m_tws_delta);

    return { std::lerp(opt_before.first, opt_after.first, tws_ratio),
             std::lerp(opt_before.second, opt_after.second, tws_ratio) };
}
