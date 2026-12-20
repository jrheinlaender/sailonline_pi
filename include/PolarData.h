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

#ifndef _POLARDATA_H
#define _POLARDATA_H

#include <vector>

class Twa;

/**
    * Class for managing boat polar data.
    *
    * Polar data gives the boat speed through water for a combination of
    * true wind angle and true wind speed
    */

class PolarData
{
public:
    /// Create empty data
    PolarData();

    virtual ~PolarData();

    /**
     * Set the true wind speed values
     * @param tws_values In meter per second
     */
    void SetTwsValues(std::vector<double> tws_values);

    /**
     * Set the true wind angle values
     * param twa_values In radians from 0 to +pi
     */
    void SetTwaValues(std::vector<double> twa_values);

    /**
    * Append the speed vector to the end of the list of true wind angles
    * It is the caller's responsibility to ensure that the speeds match
    * an existing twa_value, and that the number of entries in the
    * speed vector matches the tws_values
    *
    * params speeds In meter per second
    */
    void AppendSpeeds(std::vector<double> speeds);

    /**
    * Check data for consistency
    *   Every row has the same number of speed entries as the m_tws_values vector
    *   The number of rows is equal to the length of the m_twa_values vector
    *
    * Ensure that columns and rows are complete and equally spaced
     */
    bool Initialize();

    /// Clear all data
    void Clear();

    /**
     * Find the boat speed for the given true wind angle and true wind speed
     *
     * @param twa True wind angle (0 to +pi: polar is assumed to be symmetric)
     * @param tws True wind speed (meter per second)
     * @return Boat speed through water (meter per second)
     */
    double FindSpeed(const Twa twa, const double tws) const;

    /**
    * Optimal sailing angles for maximum VMG in each sailing
    * direction. These values represent the wind angles that produce the best
    * progress toward or away from the wind direction.
    * The values are linearly interpolated to a precision of ca. 1Ê-4 rad (0.006°)
    *
    * Calculated on-the-fly and then cached
    *
    * @param tws True wind speed (meter per second)
    * @return upwind angle, downwind angle (radians from 0 to +pi)
    */
    std::pair<Twa, Twa> FindOptimalAngles(const double tws);

private:
    /// Convenience method. Returns meter per second
    double boatspeed(const std::size_t twa_idx, const std::size_t tws_idx) const
    {
        return m_speeds[twa_idx][tws_idx];
    }

    /**
     * Find optimal sailing angles for the tws at the given index in m_tws_values
     * @param Index into tws_values vector
     * @return upwind angle, downwind angle (radians from 0 to +i)
     */
    std::pair<double, double> FindOptimalAngles(const std::size_t tws_idx);

    /// Flag for initialization
    bool initialized;

    /// True wind speed values for which polar data is recorded in meter per second
    std::vector<double> m_tws_values;

    /// True wind angle values for which polar data is recorded in radians from 0 to +pi
    std::vector<double> m_twa_values;

    /**
     * Boat speed values in meter per second
     * True wind angle is first index, i.e. speed = m_pspeeds->at(twa).at(tws)
     */
    std::vector<std::vector<double>> m_speeds;

    /// Data for faster lookup
    double m_tws_delta; // meter per second
    double m_twa_delta; // radians from 0 to +pi

    /// Cache for optimal VMG angles
    std::vector<std::pair<double, double>> m_optimal_angles; // radians from 0 to +pi
};

#endif
