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

#ifndef _METEORECORDSET_H_
#define _METEORECORDSET_H_

#include <chrono>
#include <map>

#include <MeteoRecord.h>

typedef std::chrono::time_point<std::chrono::system_clock, std::chrono::seconds> timestamp;

/**
* Class for managing GRIB records sets.
*
* While a MeteoRecord represents a single parameter's grid data (e.g.,
* temperature or wind-x component), MeteoRecordSet bundles related records
* together to provide a complete meteorological picture for one timestamp.
*/
class MeteoRecordSet
{
public:
    MeteoRecordSet(const timestamp stamp)
        : m_reference_time(stamp) {};

    virtual ~MeteoRecordSet();

    timestamp GetReferenceTime() const { return m_reference_time; };

    /// Find the record with the given type
    std::map<MeteoRecord::MeteoParameters, MeteoRecord>::const_iterator
    Find(const MeteoRecord::MeteoParameters type) const;

    /// Return an iterator beyond the last Record in the map
    std::map<MeteoRecord::MeteoParameters, MeteoRecord>::const_iterator End() const;

    /// Return the given record, or insert an empty one
    const MeteoRecord& operator[](const MeteoRecord::MeteoParameters type);

    /// Adds the record, unless a record of that type already exists
    void Add(const MeteoRecord::MeteoParameters type, MeteoRecord record);

private:
    /** Reference time for this set of records, as the number of seconds since
    * the epoch.
    */
    timestamp m_reference_time;

    // No need to store pointers, since the actual data of the MeteoRecord
    // is already a shared_ptr
    std::map<MeteoRecord::MeteoParameters, MeteoRecord> m_records;
};

#endif
