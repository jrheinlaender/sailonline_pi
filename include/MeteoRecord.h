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

//export module MeteoRecord;
//import std;

#ifndef _METEORECORD_H_
#define _METEORECORD_H_

#include <chrono>
#include <vector>

typedef std::chrono::time_point<std::chrono::system_clock, std::chrono::seconds> timestamp;

/**
    * Class for managing GRIB records.
    *
    * A GRIB record represents a single parameter (like wind, pressure,
    * temperature) for one forecast time.
    */

class MeteoRecord
{
public:
    /**
     * Enumeration of meterological parameters for GRIB records.
     *
     * Must be in sync with enum in grib_record_set.h
     */
    enum MeteoParameters
    {
        WIND_VX, //!< Surface wind velocity X component in m/s
        WIND_VX850, //!< Wind velocity X component at 850 hPa in m/s
        WIND_VX700, //!< Wind velocity X component at 700 hPa in m/s
        WIND_VX500, //!< Wind velocity X component at 500 hPa in m/s
        WIND_VX300, //!< Wind velocity X component at 300 hPa in m/s
        WIND_VY, //!< Surface wind velocity Y component in m/s
        WIND_VY850, //!< Wind velocity Y component at 850 hPa in m/s
        WIND_VY700, //!< Wind velocity Y component at 700 hPa in m/s
        WIND_VY500, //!< Wind velocity Y component at 500 hPa in m/s
        WIND_VY300, //!< Wind velocity Y component at 300 hPa in m/s
        WIND_GUST, //!< Wind gust speed at surface in m/s
        PRESSURE, //!< Surface pressure in Pascal (Pa)
        WAVE_HEIGHT, //!< Significant wave height in meters
        WAVE_DIRECTION, //!< Wave direction
        WAVE_PERIOD, //!< Wave period
        CURRENT_VX, //!< Sea current velocity X component in m/s
        CURRENT_VY, //!< Sea current velocity Y component in m/s
        PRECIPITATION, //!< Precipitation data in millimeters per hour.
        CLOUD_COVER, //!< Total cloud cover in  % (percent, range 0-100%)
        AIR_TEMP, //!< Air temperature at 2m in Kelvin (K)
        AIR_TEMP850, //!< Air temperature at 850 hPa in Kelvin (K)
        AIR_TEMP700, //!< Air temperature at 700 hPa in Kelvin (K)
        AIR_TEMP500, //!< Air temperature at 500 hPa in Kelvin (K)
        AIR_TEMP300, //!< Air temperature at 300 hPa in Kelvin (K)
        SEA_TEMP, //!< Sea surface temperature in Kelvin (K)
        CAPE, //!< Convective Available Potential Energy in J/kg
        RADAR_REFL, //!< Composite radar reflectivity in dBZ (decibel rel. to Z)
        HUMIDITY_REL, //!< Surface relative humidity in % (percent, range 0-100%)
        HUMIDITY_REL850, //!< Relative humidity at 850 hPa in % (range 0-100%)
        HUMIDITY_REL700, //!< Relative humidity at 700 hPa in % (range 0-100%)
        HUMIDITY_REL500, //!< Relative humidity at 500 hPa in % (range 0-100%)
        HUMIDITY_REL300, //!< Relative humidity at 300 hPa in % (range 0-100%)
        GEOPOT_HEIGHT, //!< Surface geopotential height in gpm (geopotential m)
        GEOPOT_HEIGHT850, //!< Geopotential height at 850 hPa in gpm
        GEOPOT_HEIGHT700, //!< Geopotential height at 700 hPa in gpm
        GEOPOT_HEIGHT500, //!< Geopotential height at 500 hPa in gpm
        GEOPOT_HEIGHT300 //!< Geopotential height at 300 hPa in gpm
    };

    /// Create empty record dated now()
    MeteoRecord();

    /// Construct a MeteoRecord from raw data
    MeteoRecord(const timestamp frame_time, const MeteoParameters type, const double lon_min,
                const double lon_max, const double lat_min, const double lat_max,
                const std::size_t lon_num, const std::size_t lat_num,
                std::shared_ptr<std::vector<std::vector<double>>> pvalues);

    virtual ~MeteoRecord();

    bool Empty() const { return m_pvalues == nullptr; }

    // Get/Set
    timestamp GetFrameTime() const;
    MeteoParameters GetType() const;
    double GetLonDelta() const;
    double GetLatDelta() const;

    /**
     * Find the given point (lat, lon) in the grid
     *
     * @return Array of values at the grid points surrounding (lat, lon)
     */
    std::array<double, 4> FindPoint(const double lat, const double lon) const;

private:
    timestamp m_frame_time;
    MeteoParameters m_type;
    double m_lon_min, m_lon_max, m_lat_min, m_lat_max;
    // Number of grid points between min and max
    std::size_t m_lon_num, m_lat_num;
    // Increment between grid points
    double m_lon_delta, m_lat_delta;

    /**
     * Grid values, with longitude index first.
     * value = m_pvalues->at(coord_x).at(coord_y)
     */
    std::shared_ptr<std::vector<std::vector<double>>> m_pvalues;
};

#endif
