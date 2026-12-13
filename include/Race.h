/***************************************************************************
 *   Copyright (C) 2026 by Jan Rheinl�nder                              *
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

#ifndef _RACE_H_
#define _RACE_H_

#include <list>
#include <string>
#include <memory>
#include <chrono>

#include <wx/datetime.h>
#include <wx/filename.h>

typedef void CURL;
class PlugIn_Waypoint;
class sailonline_pi;
class MeteoTimeline;
class PolarData;

typedef std::chrono::time_point<std::chrono::system_clock, std::chrono::seconds> timestamp;

/**
 * Class that handles SOL delayed commands
 */
class Dc
{
public:
    int id; // Identifies this DC for the SOL server
    timestamp m_timestamp;
    double m_lat_start;
    double m_lon_start;
    double m_course;
    double m_tws; // True wind speed
    double m_twa; // True wind angle
    double m_stw; // Boat speed through water
    double m_opt_upwind; // Optimal angle for going upwind
    double m_opt_downwind; // Optimal angle for going downwind
    double m_perf_begin; // Performance directly after course change
    double m_perf_end; // Performance directly before next course change
    bool m_is_twa;

    Dc(const timestamp ts, const double lat_start, const double lon_start, const double course,
       const bool is_twa);
};

class Race
{
public:
    Race(sailonline_pi& plugin);
    ~Race();

    std::string m_id;
    std::string m_name;
    std::string m_description;
    std::string m_message;
    std::string m_start;
    std::string m_url; // Where to find boat position etc.
    std::string m_weather_url;
    std::string m_polarfile;
    timestamp m_weather_stamp; // Last forecast time
    std::string m_weatherdata_url; // Data of last forecast

    /// Return error messages and clear the error store
    std::vector<std::string> GetErrors();

    /// Extract polar from race XML
    bool DownloadPolar();

    /// Extract waypoints from race XML
    bool DownloadWaypoints();

    /// Download list of delayed commands
    bool DownloadDcs();

    /// Upload list of delayed commands
    bool UploadDcs();

    /// Extract URL of boat data XML from race XML
    bool DownloadBoatUrl();

    /// Extract URL of current weather data from race XML
    bool DownloadWeatherUrl();

    const std::vector<std::shared_ptr<PlugIn_Waypoint>>& GetWaypoints() const;

    const std::list<Dc>& GetDcs() const;
    std::list<Dc>& GetDcs();

    /// Get latitude, longitude, course and speed over ground of boat
    std::tuple<double, double, double, double> GetBoatData();

    /// Get true wind speed, boat speed and optimal angles from polar
    std::tuple<double, double, double, double>
    GetPolarData(const double latitude, const double longitude, const double course);

    /// Get information about last forecast (stored in m_weather_stamp)
    bool GetWeatherInfo();

    /// Get weather data and send it to grib_pi
    bool GetWeatherData();

    /// Get list of current DCs stored on SOL server
    std::list<Dc> GetSolDcs();

    /// Enrich the DC list with calculated values for diagnostic purposes
    void EnrichDcs();
    /// Try to shorten the DC list by joining legs with almost identical courses
    void SimplifyDcs(const int max_course_delta, const int max_twa_delta);
    /// Try to minimize performance loss when tacking and jibing
    void OptimizeManeuvers();
    /// Enforce TWA near the optimal angles limit to avoid going past the limit
    void ForceTwaNearLimits(const int max_twa_deviation);
    /// Create a track from the DC list
    void MakeTrack() const;

private:
    sailonline_pi& m_sailonline_pi;

    /// Stores error messages from functions
    std::vector<std::string> m_errors;

    std::string m_sol_token;

    // This must be list because of element insertion in OnDcModify()
    std::list<Dc> m_dcs;

    std::vector<std::shared_ptr<PlugIn_Waypoint>> m_waypoints;

    /// Stores the last GRIB data downloaded for this race
    std::shared_ptr<MeteoTimeline> m_pweatherdata;

    /// Stores the boat polar for this race
    std::shared_ptr<PolarData> m_ppolardata;

    /// Open connection to sailonline.org and get access token
    bool Login();

    /// Download detailed raceinfo XML
    wxString GetRaceInfo();

    // Messaging
    // Request grib values: True wind speed (knots) and true wind direction
    // (degrees)
    std::pair<double, double> GetWindData(const timestamp ts, double lat, double lon) const;

    /**
   * Request boat data: Boat speed
   * @param tws True wind speed (knots)
   * @param twa True wind angle
   *
   * @returns Boat speed through water (knots)
   */
    double GetSpeedThroughWater(double tws, double twa) const;

    // Request boat data: optimal upwind angle (degrees), optimal downwind angle
    // (degrees)
    std::pair<double, double> GetBoatOptimalAngles(double tws) const;

    /// Convenience funtion to shorten curl_easy_perform calls
    bool CallCurl(CURL* curl);

    /// Download data from a URL using the OCPN_downloadFile
    std::string GetUrl(const std::string& url, const wxFileName& target, const bool use_cached,
                       const std::string& message);

    /// Convencience function for placeholders in URLs
    std::string SetPlaceholders(const std::string& input) const;
};

#endif
