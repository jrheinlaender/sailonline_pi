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

#ifndef _METEOTIMELINE_H_
#define _METEOTIMELINE_H_

#include <MeteoRecordSet.h>
#include <MeteoRecord.h>

class Direction;

/**
   * Class for managing GRIB timelines.
   *
   * A timeline consists of a sequence of MeteoRecordSets, ordered by reference
   * time
   */
class MeteoTimeline
{
public:
    MeteoTimeline() {};
    virtual ~MeteoTimeline() {};

    bool Empty() const { return m_timeline.empty(); }

    /// Remove all MeteoRecordSets
    void Clear();

    /// Append a MeteoRecordSet, without checking for correct time sequence
    void Append(MeteoRecordSet set);

    /**
     * Get magnitude and angle value from X and Y records
     * Magnitude units are the units of the MeteoRecord
     * Direction is in radians [-pi, +pi[
     */
    std::pair<double, Direction>
    GetInterpolatedValue(const timestamp ts, const double lon, const double lat,
                         const MeteoRecord::MeteoParameters type_u,
                         const MeteoRecord::MeteoParameters type_v) const;

private:
    std::vector<MeteoRecordSet> m_timeline;
};

#endif
