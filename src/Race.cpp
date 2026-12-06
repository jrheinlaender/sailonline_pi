/***************************************************************************
 *   Copyright (C) 2026 by Jan Rheinl�nder                                 *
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

#include <sstream>
#include <chrono>

#include <wx/wx.h>

#include <curl/curl.h>

#include <pugixml.hpp>

#include "sailonline_pi.h"
#include "Sailonline.h"
#include "Race.h"
#include "SolApi.h"

Race::Race(sailonline_pi& plugin)
    : m_weather_stamp{}, m_sailonline_pi(plugin) {}

Race::~Race() {}

namespace
{
// Constants local to this file
/// Use this to approximate zero TWA
static constexpr double kTwaZero = 1E-3;
} // namespace

namespace
{
// TODO duplicate code with WR plugin

// Performance loss is half the boat speed after the tack/jibe, in percent.
double get_performance_loss_tack_jibe(const double stw) { return 0.5 * stw / 100.0; }

// Performance loss is ca. 0.07% per degree
// Assumes that first_twa and next_twa have the same sign
double get_performance_loss_course_change(const double first_twa, const double next_twa)
{
    return std::fabs(next_twa - first_twa) / 180.0 * M_PI / 25.0;
}

double get_performance(const double performance, const double theoretical_stw,
                       const double first_twa, const double next_twa)
{
    if (performance < 0.93)
        return performance;

    if (first_twa * next_twa > 0)
    {
        // Course change
        return performance - get_performance_loss_course_change(first_twa, next_twa);
    }
    else
    {
        // Tack or jibe
        return performance - get_performance_loss_tack_jibe(theoretical_stw * performance);
    }
}

double get_recovery_step(const double performance, const double step_seconds, const double stw)
{
    return std::min(1.0, performance + step_seconds * 3.0 / (20.0 * stw) / 100.0);
}

double get_recovery(const double performance, const double time_seconds,
                    const double theoretical_stw)
{
    if (performance >= 1.0)
        return 1.0;
    if (time_seconds <= 0.0)
        return performance;

    std::cout << "Recovery from " << performance << " at " << theoretical_stw << " kn in "
              << time_seconds << " s" << std::endl;

    double jump = std::min(time_seconds, 10.0); // TODO Find correct value for jump
    double current_stw = theoretical_stw * performance;
    double newperformance = performance;
    double current_time;

    // TODO Find closed formula for this
    for (current_time = jump; current_time <= time_seconds; current_time += jump)
    {
        newperformance = get_recovery_step(newperformance, jump, current_stw);
        if (newperformance >= 1.0)
            return 1.0;

        current_stw = theoretical_stw * newperformance;
    }

    // Remaining fractional jump
    double remainder = time_seconds - current_time;
    if (remainder > 0.0)
        return get_recovery_step(newperformance, remainder, current_stw);

    return newperformance;
}
} // namespace

Dc::Dc(const timestamp ts, const double lat_start, const double lon_start, const double course,
       const bool is_twa)
    : m_timestamp(ts)
    , m_lat_start(lat_start)
    , m_lon_start(lon_start)
    , m_is_twa(is_twa)
{
    if (m_is_twa)
        m_twa = course;
    else
        m_course = course;
}

std::vector<std::string> Race::GetErrors()
{
    std::vector<std::string> result;
    m_errors.swap(result);
    return result;
}

namespace
{
std::string curl_extract_cookie(CURL* curl, const std::string& name)
{
    struct curl_slist* cookies = nullptr;
    CURLcode result = curl_easy_getinfo(curl, CURLINFO_COOKIELIST, &cookies);
    std::string cookie("");

    if (result == CURLE_OK && cookies != nullptr)
    {
        struct curl_slist* each = cookies;
        while (each)
        {
            std::string c(each->data);
            size_t pos = c.find(name);

            if (pos != std::string::npos)
            {
                cookie = c.substr(pos + name.size() + 1);
                break;
            }

            each = each->next;
        }
        curl_slist_free_all(cookies);
    }

    return cookie;
}

static size_t curl_write_cb(void* contents, size_t size, size_t nmemb, void* userp)
{
    wxLogMessage("Receiving %zd bytes of data", size * nmemb);
    size_t realsize = size * nmemb;
    std::string* data = static_cast<std::string*>(userp);
    data->append(static_cast<const char*>(contents), realsize);

    wxSafeYield();

    return realsize;
}
} // namespace

bool Race::CallCurl(CURL* curl)
{
    CURLcode result = curl_easy_perform(curl);
    if (result != CURLE_OK)
    {
        m_errors.emplace_back("Curl error: " + std::to_string(result));
        return false;
    }

    return true;
}

std::string Race::GetUrl(const std::string& url, const wxFileName& target, const bool use_cached,
                         const std::string& message)
{
    if (target.Exists(wxFILE) && use_cached)
    {
        wxLogMessage("Reading already downloaded file %s", target.GetFullPath().c_str());
        wxString data;
        wxFile data_file(target.GetFullPath(), wxFile::read);
        data_file.ReadAll(&data);
        data_file.Close();
        return data.ToStdString();
    }

    if (!(OCPN_downloadFile(SetPlaceholders(url), target.GetFullPath(), "Downloading", message,
                            wxBitmap(), m_sailonline_pi.GetParentWindow(),
                            OCPN_DLDS_URL | OCPN_DLDS_ELAPSED_TIME | OCPN_DLDS_SPEED
                                | OCPN_DLDS_CAN_ABORT | OCPN_DLDS_AUTO_CLOSE,
                            30)
          == OCPN_DL_NO_ERROR))
    {
        m_errors.emplace_back(message + "\nFailed to download from " + url);
        return {};
    }

    wxString result;
    wxFile file(target.GetFullPath(), wxFile::read);
    file.ReadAll(&result);
    file.Close();

    if (result.empty())
    {
        m_errors.emplace_back(message + "\nDownloaded file is empty (" + url + ")");
        return {};
    }

    return result.ToStdString();
}

std::string Race::SetPlaceholders(const std::string& input) const
{
    // TODO Should this map be a member of class Race?
    static std::map<std::string, std::string> placeholders{ { "$$password", "21shukur%3AGozorI21" },
                                                            { "$$username", "Ibis" },
                                                            { "$$racenumber", "" },
                                                            { "$$token", "" },
                                                            { "$$boaturl", "/webclient/boat.xml" },
                                                            { "$$weatherurl", "" } };

    placeholders["$$racenumber"] = m_id;
    placeholders["$$token"] = m_sol_token;
    placeholders["$$boaturl"] = m_url;
    placeholders["$$weatherurl"] = m_weather_url;

    std::string result = input;

    for (const auto& p : placeholders)
    {
        auto pos = result.find(p.first);
        if (pos == std::string::npos)
            continue;

        result = result.replace(pos, p.first.size(), p.second);
    }

    return result;
}

bool Race::Login()
{
    // Are we already logged in?
    if (!m_sol_token.empty())
        return {};

    // Log in to sailonline.org to get more specific race data
    // Note: wxWebRequest stores cookies in the wxWebSession but they are not
    // accessible
    // Note: OCPN_postDataHttp() does not handle cookies
    // Therefore we must use another method
    wxLogMessage("Logging into race %s", m_id.c_str());
    CURLcode result = curl_global_init(CURL_GLOBAL_ALL);
    if (result != CURLE_OK)
    {
        m_errors.emplace_back("Curl error: " + std::to_string(result));
        return false;
    }

    CURL* curl = curl_easy_init();
    if (curl == nullptr)
    {
        m_errors.emplace_back("Curl error: curl_easy_init() failed");
        return false;
    }

    curl_easy_setopt(curl, CURLOPT_URL, SolApi::kSolUrl.c_str());
    // Some servers don't like requests without user agent
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "libcurl-agent/1.0");
    // Enable cookie engine
    curl_easy_setopt(curl, CURLOPT_COOKIEFILE, "");
    // Setup function to catch the page contents. This also suppresses output on
    // stdout
    std::string pagedata;
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void*)&pagedata);
    if (!CallCurl(curl))
        return false;
    std::string csrftoken = curl_extract_cookie(curl, "csrftoken");
    if (csrftoken.empty())
    {
        m_errors.emplace_back("Could not read CSRF token from sailonline.org");
        return false;
    }

    // Note that URL remains the same
    // TODO Configure GUI to enter username and password
    curl_easy_setopt(curl, CURLOPT_REFERER, SetPlaceholders(SolApi::kSolReferer).c_str());
    // Because sailonline.org redirects to
    // https://sailonline.org/windy/run/<racenumber>
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    std::string postdata = SetPlaceholders(SolApi::kSolPost) + csrftoken;
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, postdata.c_str());
    pagedata.clear();
    if (!CallCurl(curl))
        return false;

    // TODO Can this be more stable than scanning the javascript code of the page?
    size_t pos = pagedata.find("function getToken()\n{\n\treturn \"");
    std::string racetoken("");
    if (pos == std::string::npos)
    {
        m_errors.emplace_back("Could not find token for race " + m_id + ", did you register?");
        curl_easy_cleanup(curl);
        return false;
    }

    m_sol_token = pagedata.substr(pos + 31, 32);
    wxLogMessage("Successfully logged in with token '%s' for race %s", m_sol_token.c_str(),
                 m_id.c_str());

    curl_easy_cleanup(curl);
    return true;
}

wxString Race::GetRaceInfo()
{
    wxString result;

    // Check if raceinfo was already downloaded
    wxFileName raceinfo = m_sailonline_pi.GetDataDir("Race_" + m_id);
    raceinfo.SetFullName(wxString::Format("auth_raceinfo_%s.xml", m_id.c_str()));
    if (!raceinfo.Exists())
    {
        Login();

        if (m_sol_token.empty())
        {
            m_errors.emplace_back("Not logged into race " + m_id + ", did you register?");
            return {};
        }

        wxLogMessage("Downloading auth_raceinfo_%s.xml", m_id.c_str());
        result = GetUrl(SolApi::kSolRaceXmlUrl, raceinfo, false, "Finding race token");
        wxLogMessage("Cached raceinfo to auth_raceinfo_%s.xml", m_id.c_str());
    }
    else
    {
        wxLogMessage("Reading cached auth_raceinfo_%s.xml", m_id.c_str());
        wxFile raceinfo_file(raceinfo.GetFullPath(), wxFile::read);
        raceinfo_file.ReadAll(&result);
        raceinfo_file.Close();
    }

    if (result.empty() || result == "Bad token")
    {
        m_errors.emplace_back("Race token is invalid. Try logging in again");
        // TODO but currently the UI doesn't offer any way of re-logging-in ...
        return {};
    }

    /**
   * Format of the raceinfo file (the first part corresponds to racelist file)
   * <race>
   *   <id>2067</id>
   *   <name>PIC Coastal Classic Yacht Race 2026</name>
   *   <description>...</description>
   *   <message>Practice sailing. Race starts 23/10-22.30UTC. Currently 38 boats
   * registered.</message> <race_type></race_type> <start_time>Oct. 23, 2026,
   * 10:30 p.m.</start_time> <archived>False</archived> <minlon>173.0</minlon>
   *   <maxlon>178.0</maxlon>
   *   <minlat>-38.0</minlat>
   *   <maxlat>-34.0</maxlat>
   *
   *   <tilemap>h</tilemap>
   *   <url>/webclient/race_2067.xml</url>
   *     # https://www.sailonline.org/webclient/race_1967.xml?token=<TOKEN>
   *     # zlib-compressed xml file containing data about every boat in the race
   *     # From bash do printf "\x1f\x8b\x08\x00\x00\x00\x00\x00" |cat -
   *     # race_1967.xml |gzip -dc|more
   *     # Or use zlib-flate -uncompress < race1967.xml > race1967_flate.xml
   *   <weatherurl>/webclient/weatherinfo_133.xml</weatherurl>
   *   <traceUrl>/webclient/traces_133.xml</traceUrl>
   *     # https://www.sailonline.org/webclient/traces_1967.xml?token=<TOKEN>
   *     # zlib-compressed xml file containing tracks of all boats?
   *   <course> see DownloadWaypoints() </course>
   *   <boaturl>/webclient/boat.xml</boaturl>
   *   <boat> see DownloadPolar() </boat>
   *   <chatrooms>
   *     <chatroom id="1" name="English" />
   *     ...
   *   </chatrooms>
   * </race>
   */

    return result;
}

// Auxiliary methods for evaluating xml nodes
namespace
{
std::string pugi_get_string(const pugi::xml_document& doc, const std::string& path)
{
    pugi::xml_node node = doc.select_node(path.c_str()).node();
    return node.first_child().value();
}

double pugi_get_double(const pugi::xml_node& node, std::string& err_msg)
{
    try
    {
        return std::stod(node.first_child().value());
    }
    catch (const std::invalid_argument& err)
    {
        err_msg = "Could not convert to double: ";
        return {};
    }
}

double pugi_get_double(const pugi::xml_document& doc, const std::string& path, std::string& err_msg)
{
    double result = pugi_get_double(doc.select_node(path.c_str()).node(), err_msg);
    if (!err_msg.empty())
        err_msg.append("'" + path + "'");
    return result;
}

int pugi_get_int(const pugi::xml_node& node, std::string& err_msg)
{
    try
    {
        return std::stoi(node.first_child().value());
    }
    catch (const std::invalid_argument& err)
    {
        err_msg = "Could not convert to integer: ";
        return {};
    }
}
/*
int pugi_get_int(const pugi::xml_document& doc, const std::string& path,
                    std::string& err_msg) {
  int result = pugi_get_int(doc.select_node(path.c_str()).node(), err_msg);
  if (!err_msg.empty())
    err_msg.append("'" + path + "'");
  return result;
}*/

timestamp pugi_get_time(const pugi::xml_document& doc, const std::string& path)
{
    pugi::xml_node node = doc.select_node(path.c_str()).node();
    std::istringstream ss(node.first_child().value());
    timestamp result;
    std::chrono::from_stream(ss, "%Y/%m/%d %H:%M:%S", result);
    return result;
}

timestamp pugi_get_time(const pugi::xml_node& node, const std::string& attr)
{
    std::istringstream ss(node.attribute(attr.c_str()).as_string());
    timestamp result;
    std::chrono::from_stream(ss, "%Y/%m/%d %H:%M:%S", result);
    return result;
}
} // namespace

bool Race::DownloadPolar()
{
    pugi::xml_document race_doc;
    auto status = race_doc.load_string(GetRaceInfo());
    if (!status)
    {
        m_errors.emplace_back(std::string("Could not parse race file: ") + status.description());
        return false;
    }

    /**
   * Format of the boat information in raceinfo file
   * <boat>
   *   <id>459040</id>
   *   <syc>True</syc>
   *   <type>TP-52</type>
   *   <vpp>
   *     <name>TP 52</name>
   *     <tws_splined>0 1 2 ... 39</tws_splined> # knots
   *     <twa_splined>0 1 2 ... 180</twa_splined> # degrees
   *     <bs_splined>0 0 ... 0; 0.25 0.27 .. 0.71; ... </bs_splined> # m/s
   *   </vpp>
   * </boat>
   */

    // Get boat polar
    // TODO Use spline interpolation as indicated by XML format
    pugi::xml_node node_tws = race_doc.select_node("/race/boat/vpp/tws_splined").node();
    pugi::xml_node node_twa = race_doc.select_node("/race/boat/vpp/twa_splined").node();
    pugi::xml_node node_bs = race_doc.select_node("/race/boat/vpp/bs_splined").node();

    // Write polar to .csv file for import into weather routing plugin
    std::string polar_name = pugi_get_string(race_doc, "/race/boat/vpp/name");
    std::replace(polar_name.begin(), polar_name.end(), ' ', '_');
    wxFileName download_target = m_sailonline_pi.GetDataDir("Polar");
    download_target.SetFullName(wxString::Format("SOL_%s_polar.csv", polar_name.c_str()));
    wxLogMessage("Writing boat polar to %s", download_target.GetFullPath().c_str());
    wxFile polar_file(download_target.GetFullPath(), wxFile::write);
    if (polar_file.Error())
    {
        m_errors.emplace_back("Could not write to polar file");
        return false;
    }

    polar_file.Write("twa/tws;");
    std::stringstream tws_stream(node_tws.first_child().value());
    unsigned tws;
    while (tws_stream >> tws)
    {
        if (tws_stream.bad())
        {
            m_errors.emplace_back("Format error in TWS data, wind speed is not a valid integer");
            return false;
        }
        polar_file.Write(
            std::to_string(tws * 3600.0 / 1852.0)); // TODO is this constant defined somewhere?
        if (!tws_stream.eof())
            polar_file.Write(";");
    }
    polar_file.Write("\n");

    std::stringstream twa_stream(node_twa.first_child().value());
    std::stringstream bss_stream(node_bs.first_child().value());
    std::string twa;

    while (twa_stream >> twa)
    {
        std::string bs_line;
        if (!std::getline(bss_stream, bs_line, ';'))
        {
            m_errors.emplace_back(
                "Format error in TWA data, could not read next set of wind angles");
            return false;
        }

        polar_file.Write(twa);
        polar_file.Write(";");
        std::replace(bs_line.begin(), bs_line.end(), ' ', ';');
        polar_file.Write(bs_line);
        polar_file.Write("\n");
    }

    polar_file.Close();
    m_polarfile = download_target.GetFullName();
    wxLogMessage("Saved polar data to %s", download_target.GetFullPath().c_str());
    return true;
}

bool Race::DownloadWaypoints()
{
    pugi::xml_document race_doc;
    auto status = race_doc.load_string(GetRaceInfo());
    if (!status)
    {
        m_errors.emplace_back(std::string("Could not parse race file: ") + status.description());
        return false;
    }

    /**
   * Format of the waypoint information in raceinfo file
   * <course>
   *   <goal_radius>0.5</goal_radius> # nm
   *   <waypoint>
   *     <order>1</order>
   *     <name>Cowes Offshore</name>
   *     <lon>-1.2805</lon>
   *     <lat>50.7714</lat>
   *     <any_side>False</any_side>
   *   </waypoint>
   *   ...
   * </course>
   */

    // Get waypoints
    m_waypoints.clear();

    pugi::xml_node node_course = race_doc.select_node("/race/course").node();
    for (pugi::xml_node node_wp = node_course.first_child(); node_wp != nullptr;
         node_wp = node_wp.next_sibling())
    {
        if (strcmp(node_wp.name(), "waypoint") == 0)
        {
            std::shared_ptr<PlugIn_Waypoint> wp = std::make_shared<PlugIn_Waypoint>();

            for (pugi::xml_node node_wp_child = node_wp.first_child(); node_wp_child != nullptr;
                 node_wp_child = node_wp_child.next_sibling())
            {
                if (strcmp(node_wp_child.name(), "order") == 0)
                    wp->m_GUID = wxString::Format("SOL_%s_%s", m_id.c_str(),
                                                  node_wp_child.first_child().value());
                else if (strcmp(node_wp_child.name(), "name") == 0)
                    wp->m_MarkName = wxString(node_wp_child.first_child().value()).Trim();
                else if (strcmp(node_wp_child.name(), "lon") == 0)
                {
                    double lon = NAN;
                    if (wxString(node_wp_child.first_child().value()).ToDouble(&lon))
                        wp->m_lon = lon;
                }
                else if (strcmp(node_wp_child.name(), "lat") == 0)
                {
                    double lat = NAN;
                    if (wxString(node_wp_child.first_child().value()).ToDouble(&lat))
                        wp->m_lat = lat;
                }
            }

            m_waypoints.emplace_back(wp);

            // Add permanent waypoint to main application. Note: data is copied
            if (!UpdateSingleWaypoint(wp.get()))
                AddSingleWaypoint(wp.get(), true);
        }
    }

    return true;
}

std::list<Dc> Race::GetSolDcs()
{
    Login();

    if (m_sol_token.empty())
    {
        m_errors.emplace_back("Not logged into race " + m_id + ", did you register?");
        return {};
    }

    wxFileName dcdata_fn = m_sailonline_pi.GetDataDir("Race_" + m_id);
    dcdata_fn.SetFullName("dc.xml");
    std::string dcdata
        = GetUrl(SolApi::kSolDelayedUrl, dcdata_fn, false, "Finding delayed commands");
    if (dcdata.empty())
    {
        m_errors.emplace_back("No delayed commands found on " + SolApi::kSolDelayedUrl);
        return {};
    }

    pugi::xml_document dcdata_doc;
    auto status = dcdata_doc.load_string(dcdata.c_str());
    if (!status)
    {
        m_errors.emplace_back(std::string("Could not parse delayed commands data file: ")
                              + status.description());
        return {};
    }

    /**
   * The downloaded xml file has the following information
   * <commands>
   *     <cmd>
   *         <id>152574788</id>
   *         <type>cc</type>
   *         <value>2.70550468669</value> # radians
   *         <time>2026/11/10 20:48:50 UTC</time>
   *     </cmd>
   *     ...
   * </commands>
   */

    std::list<Dc> result;
    pugi::xml_node node_commands = dcdata_doc.select_node("/commands").node();

    for (pugi::xml_node node_cmd : node_commands.children("cmd"))
    {
        if (strcmp(node_cmd.name(), "cmd") == 0)
        {
            std::string err_msg{ "" };
            int id = pugi_get_int(node_cmd.child("id"), err_msg);
            std::string type = node_cmd.child("type").first_child().value();
            double course = pugi_get_double(node_cmd.child("value"), err_msg) / M_PI * 180.0;
            std::string time = node_cmd.child("time").first_child().value();

            if (!err_msg.empty())
            {
                m_errors.push_back("Invalid delayed command data: " + err_msg);
                return {};
            }

            std::istringstream ss(time);
            timestamp ts;
            std::chrono::from_stream(ss, "%Y/%m/%d %H:%M:%S UTC", ts);

            result.emplace_back(Dc{ ts, -1.0, -1.0, course, (type == "twa") });
            result.back().id = id;
        }
    }

    return result;
}

bool Race::DownloadDcs()
{
    std::list<Dc> result{ GetSolDcs() };

    if (!m_errors.empty())
        return false;

    m_dcs.swap(result);
    return true;
}

bool Race::UploadDcs()
{
    std::list<Dc> current_dcs = GetSolDcs();

    if (!m_errors.empty())
        return false;

    // TODO optimize this by deleting and uploading alternately, depending on
    // timestamp

    // Delete existing delayed commands
    for (const auto& dc : current_dcs)
    {
        wxString result;
        _OCPN_DLStatus status = OCPN_postDataHttp(SetPlaceholders(SolApi::kSolDelayedDeleteUrl),
                                                  "id=" + std::to_string(dc.id), result, 60);

        if (status != OCPN_DL_NO_ERROR)
        {
            m_errors.emplace_back("Clearing delayed command failed: " + result.ToStdString());
            return false;
        }
    }

    // Upload new delayed commands
    std::size_t num = 0;

    for (auto dc = m_dcs.begin(); dc != m_dcs.end(); ++dc)
    {
        // Skip DCs in the past
        double delay = std::chrono::duration_cast<std::chrono::seconds>(
                           dc->m_timestamp - std::chrono::system_clock::now())
                           .count()
                       / 3600.0;

        // Skip DCs in the past
        if (delay < 0.0)
        {
            auto next_dc = dc;
            ++next_dc;

            if (next_dc != m_dcs.end())
            {
                double next_delay = std::chrono::duration_cast<std::chrono::seconds>(
                                        next_dc->m_timestamp - std::chrono::system_clock::now())
                                        .count()
                                    / 3600.0;
                if (next_delay >= 0.0)
                    delay = 0.0; // Adjust start of DC to now
            }
        }
        if (delay < 0.0)
            continue;

        double course = (dc->m_is_twa ? dc->m_twa : dc->m_course);

        wxString result;
        // TODO calculating delay from current time may introduce errors depending
        // on how long the POST operation takes
        _OCPN_DLStatus status = OCPN_postDataHttp(
            SetPlaceholders(SolApi::kSolDelayedCreateUrl),
            "command=" + std::string(dc->m_is_twa ? "twa" : "cc") + "&value="
                + std::to_string(course * M_PI / 180.0) + "&delay=" + std::to_string(delay),
            result, 60);

        if (status != OCPN_DL_NO_ERROR)
        {
            m_errors.emplace_back("Sending delayed command failed: " + result.ToStdString());
            return false;
        }

        std::cout << "DC #" << num << std::endl;
        // Limit number of uploaded DCs, to avoid flooding the SOL server
        if (++num > 30)
            break;
    }

    return true;
}

bool Race::DownloadBoatUrl()
{
    pugi::xml_document race_doc;
    auto status = race_doc.load_string(GetRaceInfo());
    if (!status)
    {
        m_errors.emplace_back(std::string("Could not parse race file: ") + status.description());
        return false;
    }

    m_url = pugi_get_string(race_doc, "/race/boaturl");
    return true;
}

bool Race::DownloadWeatherUrl()
{
    pugi::xml_document race_doc;
    auto status = race_doc.load_string(GetRaceInfo());
    if (!status)
    {
        m_errors.emplace_back(std::string("Could not parse race file: ") + status.description());
        return false;
    }

    m_weather_url = pugi_get_string(race_doc, "/race/weatherurl");
    return true;
}

const std::vector<std::shared_ptr<PlugIn_Waypoint>>& Race::GetWaypoints() const
{
    return m_waypoints;
}

const std::list<Dc>& Race::GetDcs() const { return m_dcs; }

std::list<Dc>& Race::GetDcs() { return m_dcs; }

std::tuple<double, double, double, double> Race::GetBoatData()
{
    Login();

    if (m_sol_token.empty())
    {
        m_errors.emplace_back("Not logged into race " + m_id + ", did you register?");
        return {};
    }

    wxFileName boatdata_fn = m_sailonline_pi.GetDataDir("Race_" + m_id);
    boatdata_fn.SetFullName("boat.xml");
    std::string boatdata = GetUrl(SolApi::kSolBoatDataUrl, boatdata_fn, false, "Finding boat data");
    if (boatdata.empty())
        return {};

    pugi::xml_document boatdata_doc;
    auto status = boatdata_doc.load_string(boatdata.c_str());
    if (!status)
    {
        m_errors.emplace_back(std::string("Could not parse boat data file: ")
                              + status.description());
        return {};
    }

    /**
   * The downloaded xml file has the following information
   * <data>
   *     <lmi>0</lmi>
   *     <boat>
   *         <id>452194</id>
   *         <name>Boat name</name>
   *         <start_time>2026/02/02 11:00:00 1770030000UTCC</start_time>
   *         <finish_time></finish_time>
   *         <twa>-1.44488360875</twa> # in radians
   *         <twd>0.662688729491</twd> # in radians
   *         <tws>7.85210627021</tws>  # in m/s
   *         <sog>20.4389749219</sog>  # in kn
   *         <efficiency>1.0</efficiency>
   *         <dtg>288.38021393</dtg>   # distance to go in nautical miles
   *         <dbl>4.81106013291</dbl>  # distance behind leader
   *         <lon>-130.832298414</lon>
   *         <lat>44.8420935342</lat>
   *         <cog>2.10757233825</cog>  # in radians
   *         <ranking>9</ranking>
   *         <current_leg>0</current_leg>
   *         <last_cmd_type>cc</last_cmd_type>
   *     </boat>
   * </data>
   */

    std::string err_msg{ "" };
    double latitude = pugi_get_double(boatdata_doc, "/data/boat/lat", err_msg);
    double longitude = pugi_get_double(boatdata_doc, "/data/boat/lon", err_msg);
    double course = pugi_get_double(boatdata_doc, "/data/boat/cog", err_msg) / M_PI * 180.0;
    double speed = pugi_get_double(boatdata_doc, "/data/boat/sog", err_msg);
    if (!err_msg.empty())
    {
        m_errors.push_back("Invalid boat data: " + err_msg);
        return {};
    }

    return { latitude, longitude, course, speed };
}

bool Race::GetWeatherInfo()
{
    Login();

    if (m_sol_token.empty())
    {
        m_errors.emplace_back("Not logged into race " + m_id + ", did you register?");
        return false;
    }

    wxFileName weatherdata_fn = m_sailonline_pi.GetDataDir("Race_" + m_id);
    weatherdata_fn.SetFullName(wxString::Format("weatherinfo_%s.xml", m_id.c_str()));
    std::string weatherdata
        = GetUrl(SolApi::kSolWeatherDataUrl, weatherdata_fn, false, "Finding weather data");
    if (weatherdata.empty())
    {
        m_errors.emplace_back("No weather data found at "
                              + SetPlaceholders(SolApi::kSolWeatherDataUrl));
        return false;
    }

    pugi::xml_document weatherdata_doc;
    auto status = weatherdata_doc.load_string(weatherdata.c_str());
    if (!status)
    {
        m_errors.emplace_back(std::string("Could not parse weather data file: ")
                              + status.description());
        return false;
    }

    /**
   * The downloaded xml file has the following information
   * <weatherinfo>
   *   <id>96</id>
   *   <last_updated>2026/02/22 10:22:10</last_updated>
   *   <url>http://sailonline.org/site_media/weather/xml/weather_96_global_gfs_20260222_1022.xml</url>
   * </weatherinfo>
   */

    m_weather_stamp = pugi_get_time(weatherdata_doc, "/weatherinfo/last_updated");
    m_weatherdata_url = pugi_get_string(weatherdata_doc, "/weatherinfo/url");
    return true;
}

bool Race::GetWeatherData()
{
    if (m_weather_stamp == timestamp{} || m_weatherdata_url.empty())
    {
        m_errors.emplace_back("No weather forecast exists, did you register in race?");
        return false;
    }

    std::string grib_name = m_weatherdata_url.substr(m_weatherdata_url.find_last_of("/") + 1);
    std::cout << "Grib name:" << grib_name << std::endl;

    wxFileName grib_fn = m_sailonline_pi.GetDataDir("Race_" + m_id + "/Weather");
    grib_fn.SetFullName(grib_name);
    std::string gribdata = GetUrl(m_weatherdata_url, grib_fn, true, "Finding grib data");

    if (gribdata.empty())
    {
        m_errors.emplace_back("No grib data found at " + m_weatherdata_url);
        return false;
    }

    pugi::xml_document gribdata_doc;
    auto status = gribdata_doc.load_string(gribdata.c_str());
    if (!status)
    {
        m_errors.emplace_back(std::string("Could not parse grib data file: ")
                              + status.description());
        return false;
    }

    /**
   * The downloaded xml file has the following information:
   * <weathersystem
   *    id="96"
   *    issue_time="2026/02/22 06:00:00"
   *    last_updated="2026/02/22 10:22:10"
   *    lon_min="-180"
   *    lon_max="22"
   *    lat_min="40"
   *    lat_max="88"
   *    lon_n_points="102"
   *    lon_increment="2"
   *    lat_n_points="97"
   *    lat_increment="0.5">
   *   <frames>
   *     <frame target_time="2026/02/22 09:00:00">
   *       <U>5.346 4.846 ... -4.734 (lat_n_points values);
   *          -4.893 ... -4.773;
   *           ... (lon_n_points sets)
   *       </U/>
   *       <V>-7.146 -4.946 ... 2.374; ...<V>
   *     </frame>
   *     ...
   *   </frames>
   * </weathersystem>
   */

    // Convert xml to grib format
    pugi::xml_node weathersystem = gribdata_doc.select_node("/weathersystem").node();
    if (pugi_get_time(weathersystem, "last_updated") != m_weather_stamp)
    {
        m_errors.emplace_back("Weather data mismatch: Was weather updated just now? Try again");
        return false;
    }

    timestamp issue_time = pugi_get_time(weathersystem, "issue_time");
    double lon_min = weathersystem.attribute("lon_min").as_double(0.0);
    double lon_max = weathersystem.attribute("lon_max").as_double(0.0);
    double lat_min = weathersystem.attribute("lat_min").as_double(0.0);
    double lat_max = weathersystem.attribute("lat_max").as_double(0.0);
    std::size_t lon_num = weathersystem.attribute("lon_n_points").as_int(0);
    double lon_inc = weathersystem.attribute("lon_increment").as_double(0.0);
    std::size_t lat_num = weathersystem.attribute("lat_n_points").as_int(0);
    double lat_inc = weathersystem.attribute("lat_increment").as_double(0.0);
    if (lon_min == lon_max || lat_min == lat_max || lon_num == 0 || lon_inc == 0.0 || lat_num == 0
        || lat_inc == 0.0)
    {
        m_errors.push_back("Invalid grib data: Could not read longitude and latitude values");
        return false;
    }

    // Note: X-component = U-Component = West-East = Longitude = Ni = Di
    pugi::xml_node node_frames = gribdata_doc.select_node("/weathersystem/frames").node();
    int frame = 0;
    m_weatherdata->Clear();

    for (pugi::xml_node node_frame = node_frames.first_child(); node_frame != nullptr;)
    {
        if (strcmp(node_frame.name(), "frame") != 0)
            continue;

        timestamp frame_time = pugi_get_time(node_frame, "target_time");
        pugi::xml_node node_u = node_frame.first_child();
        pugi::xml_node node_v = node_u.next_sibling();
        if (strcmp(node_u.name(), "U") != 0 || strcmp(node_v.name(), "V") != 0)
        {
            m_errors.push_back("Invalid grib data: Syntax error in U-V-data");
            return false;
        }

        std::size_t i = 0;
        std::size_t j = 0;

        std::stringstream u_stream(node_u.first_child().value());
        std::stringstream v_stream(node_v.first_child().value());
        double* u_raw = new double[lat_num * lon_num];
        double* v_raw = new double[lat_num * lon_num];
        auto p_u_grid_raw = std::make_shared<std::vector<std::vector<double>>>();
        auto p_v_grid_raw = std::make_shared<std::vector<std::vector<double>>>();
        p_u_grid_raw->reserve(lon_num);
        p_v_grid_raw->reserve(lon_num);
        std::vector<double> u_vec(lat_num);
        std::vector<double> v_vec(lat_num);
        std::string u_str;
        std::string v_str;

        while (u_stream >> u_str && v_stream >> v_str)
        {
            try
            {
                double u = std::stod(u_str);
                double v = std::stod(v_str);
                u_raw[j * lon_num + i] = u;
                v_raw[j * lon_num + i] = v; // data[j * Ni + i]
                u_vec[j] = u;
                v_vec[j] = v;
            }
            catch (const std::exception& e)
            {
                m_errors.emplace_back("Format error in U-V wind data at i=" + std::to_string(i)
                                      + " (lon) and j=" + std::to_string(j) + " (lat)"
                                      + ": Wind speed is not a valid double (" + e.what() + ")");
                delete[] u_raw;
                delete[] v_raw;
                return false;
            }

            ++j;
            if (j >= lat_num)
            {
                p_u_grid_raw->emplace_back(u_vec);
                p_v_grid_raw->emplace_back(v_vec);
                j = 0;
                ++i;
            }

            if (i >= lon_num)
            {
                if (u_stream.eof() && v_stream.eof())
                    break;

                m_errors.emplace_back("Invalid grib data: Too many data points");
                delete[] u_raw;
                delete[] v_raw;
                return false;
            }
        }

        if (i < lon_num)
        {
            m_errors.emplace_back("Invalid grib data: Not enough data points");
            delete[] u_raw;
            delete[] v_raw;
            return false;
        }

        MeteoRecord u_grid{
            frame_time, MeteoRecord::WIND_VX, lon_min, lon_max, lat_min, lat_max, lon_num,
            lat_num,    p_u_grid_raw
        };
        MeteoRecord v_grid{
            frame_time, MeteoRecord::WIND_VY, lon_min, lon_max, lat_min, lat_max, lon_num,
            lat_num,    p_v_grid_raw
        };
        MeteoRecordSet record_set{ frame_time };
        record_set.Add(MeteoRecord::WIND_VX, u_grid);
        record_set.Add(MeteoRecord::WIND_VY, v_grid);
        m_weatherdata->Append(record_set);

        // Note: Ownership of raw data is transferred here
        HostApi123::MeteoRecord u_record{ issue_time,
                                          frame_time,
                                          lat_min,
                                          lon_min,
                                          lat_max,
                                          lon_max,
                                          int(lat_num),
                                          int(lon_num),
                                          lat_inc,
                                          lon_inc,
                                          HostApi123::MeteoRecord::WIND_VX,
                                          u_raw };
        HostApi123::MeteoRecord v_record{ issue_time,
                                          frame_time,
                                          lat_min,
                                          lon_min,
                                          lat_max,
                                          lon_max,
                                          int(lat_num),
                                          int(lon_num),
                                          lat_inc,
                                          lon_inc,
                                          HostApi123::MeteoRecord::WIND_VY,
                                          v_raw };
        HostApi123::MeteoRecordSet* p_record_set = new HostApi123::MeteoRecordSet{ frame_time };
        p_record_set->Add(HostApi123::MeteoRecord::WIND_VX, std::move(u_record));
        p_record_set->Add(HostApi123::MeteoRecord::WIND_VY, std::move(v_record));

        // Check if we are at last frame
        node_frame = node_frame.next_sibling();

        // Send data to grib_pi
        // TODO This might be an optional feature with a checkbox
        Json::Value v;
        Json::FastWriter writer;

        v["Source"] = "SAILONLINE_PI";
        v["Type"] = "Request";
        v["Msg"] = "APPLY_METEO_TIMELINE_RECORD";
        v["Action"] = (frame == 0 ? "Clear" : (node_frame == nullptr ? "Finish" : "Append"));
        char ptr[64];
        snprintf(ptr, sizeof ptr, "%p", (void*)p_record_set);
        v["MeteoRecordSetPtr"] = ptr;

        SendPluginMessage("APPLY_METEO_TIMELINE_RECORD", writer.write(v));

        ++frame;
    }

    return true;
}

std::pair<double, double> Race::GetWindData(const timestamp ts, double lat,
                                            double lon) const {
  Json::Value v;
  Json::FastWriter writer;
  if (ts.time_since_epoch().count() <= 0) return {-1.0, -1.0};

  std::time_t t(ts.time_since_epoch().count());
  std::tm local_tm = *std::localtime(&t);

  v["EpochSeconds"] = std::to_string(ts.time_since_epoch().count());
  v["Day"] = local_tm.tm_mday;
  v["Month"] = local_tm.tm_mon;
  v["Year"] = local_tm.tm_year + 1900;
  v["Hour"] = local_tm.tm_hour;
  v["Minute"] = local_tm.tm_min;
  v["Second"] = local_tm.tm_sec;

  v["Source"] = "SAILONLINE_PI";
  v["Type"] = "Request";
  v["Msg"] = "GRIB_VALUES_REQUEST";
  v["lat"] = lat;
  v["lon"] = lon;
  v["WIND SPEED"] = 1;

  SendPluginMessage("GRIB_VALUES_REQUEST", writer.write(v));
  Json::Value reply = m_sailonline_pi.GetJsonMessage();
  if (reply != Json::nullValue && reply.isMember("WIND SPEED") &&
      reply.isMember("WIND DIR"))
    return {reply["WIND SPEED"].asDouble() * 3600 / 1852,
            reply["WIND DIR"].asDouble()};

  std::string errmsg = (reply != Json::nullValue ? reply["Error"].asString() : "No data returned");
  wxLogMessage("Invalid wind data: %s", errmsg.c_str());
        return { -1.0, -1.0 };
}

double Race::GetSpeedThroughWater(double tws, double twa) const
{
    if (std::fabs(twa) <= kTwaZero || tws < kTwsZero)
        return 0.0;

    Json::Value v;
    Json::FastWriter writer;

    v["Source"] = "SAILONLINE_PI";
    v["Type"] = "Request";
    v["Msg"] = "WR_BOATDATA_REQUEST";
    v["Data"] = "Speed";
    v["Racenumber"] = m_id;
    if (!m_waypoints.empty())
    {
        v["StartGUID"] = m_waypoints.front()->m_GUID.ToStdString();
        v["EndGUID"] = m_waypoints.back()->m_GUID.ToStdString();
    }
    v["tws"] = tws;
    v["twa"] = twa;

    SendPluginMessage("WR_BOATDATA_REQUEST", writer.write(v));
    Json::Value reply = m_sailonline_pi.GetJsonMessage();
    if (reply != Json::nullValue && reply.isMember("BOAT SPEED"))
        return reply["BOAT SPEED"].asDouble();

    std::string errmsg
        = (reply != Json::nullValue ? reply["Error"].asString() : "No data returned");
    wxLogMessage("Invalid speed through water: %s", errmsg.c_str());
    return -1.0;
}

std::pair<double, double> Race::GetBoatOptimalAngles(double tws) const
{
    Json::Value v;
    Json::FastWriter writer;

    v["Source"] = "SAILONLINE_PI";
    v["Type"] = "Request";
    v["Msg"] = "WR_BOATDATA_REQUEST";
    v["Data"] = "Angles";
    v["Racenumber"] = m_id;
    if (!m_waypoints.empty())
    {
        v["StartGUID"] = m_waypoints.front()->m_GUID.ToStdString();
        v["EndGUID"] = m_waypoints.back()->m_GUID.ToStdString();
    }
    v["tws"] = tws;

    SendPluginMessage("WR_BOATDATA_REQUEST", writer.write(v));
    Json::Value reply = m_sailonline_pi.GetJsonMessage();
    if (reply != Json::nullValue && reply.isMember("OPT UP") && reply.isMember("OPT DOWN"))
        return { reply["OPT UP"].asDouble(), reply["OPT DOWN"].asDouble() };

    std::string errmsg
        = (reply != Json::nullValue ? reply["Error"].asString() : "No data returned");
    wxLogMessage("Invalid optimal angles: %s", errmsg.c_str());
    return { -1.0, -1.0 };
}

void Race::SimplifyDcs(const int max_course_delta, const int max_twa_delta)
{
    if (m_dcs.size() < 2)
        return;

    // TODO This must use the functionality already implemented in WR plugin to
    // simplify the route

    // Current leg is from first_dc to last_dc
    auto first_dc = m_dcs.begin(); // First DC of a leg
    auto second_dc = first_dc; // Required because std::list does not allow first_dc + 1
    ++second_dc;
    auto last_dc = m_dcs.begin(); // Last DC that was investigated

    for (auto dc = second_dc; dc != m_dcs.end();)
    {
        double diff_course = std::fabs(dc->m_course - first_dc->m_course);
        double diff_twa = std::fabs(dc->m_twa - first_dc->m_twa);
        if (diff_course > 360.0)
            diff_course -= 360.0;
        if (diff_twa > 360.0)
            diff_twa -= 360.0;

        // Check for minimal course or twa changes and delete unnecessary waypoints
        // TODO Make limits for course/twa change configurable and maybe depend on
        // distance between waypoints (how detailed was the WR?)
        // TODO No land collision check!!!
        wxLogMessage("First DC: %3.3f, TWA %3.3f, last DC: %3.3f, TWA %3.3f, this DC: "
                     "%3.3f, TWA %3.3f",
                     first_dc->m_course, first_dc->m_twa, last_dc->m_course, last_dc->m_twa,
                     dc->m_course, dc->m_twa);

        if (diff_course < double(max_course_delta) && (!first_dc->m_is_twa || first_dc == last_dc))
        {
            wxLogMessage("Continuing current leg because of minimal course change");
            first_dc->m_is_twa = false;
            if (last_dc != first_dc)
                last_dc = m_dcs.erase(last_dc);
            else
                last_dc = dc;
            dc = last_dc;
            ++dc;
        }
        else if (diff_twa < double(max_twa_delta) && (first_dc->m_is_twa || first_dc == last_dc))
        {
            wxLogMessage("Continuing current leg because of minimal twa change");
            first_dc->m_is_twa = true;
            if (last_dc != first_dc)
                last_dc = m_dcs.erase(last_dc);
            else
                last_dc = dc;
            dc = last_dc;
            ++dc;
        }
        else
        {
            // Calculate new course / TWA
            if (first_dc != last_dc)
            {
                // TODO calculate exact twa that will bring us from
                // start to end waypoint when course is finalized
                first_dc->m_twa = 0.5 * (first_dc->m_twa + last_dc->m_twa);
                double new_dist;
                DistanceBearingMercator_Plugin(last_dc->m_lat_start, last_dc->m_lon_start,
                                               first_dc->m_lat_start, first_dc->m_lon_start,
                                               &first_dc->m_course, &new_dist);
                wxLogMessage("Wrote DC: %3.3f, TWA %3.3f", first_dc->m_course, first_dc->m_twa);
                first_dc = last_dc;
                // Note: dc must not be incremented, leg between first_dc and dc has not
                // been investigated yet
            }
            else
            {
                wxLogMessage("Wrote DC: %3.3f, TWA %3.3f", first_dc->m_course, first_dc->m_twa);
                first_dc = dc;
                last_dc = dc;
                ++dc;
            }
        }
    }
}

namespace
{
// Course change required to reach 93% performance is ca. 100.3 degrees
// Add 6 seconds of performance recovery at 5kn for time between course changes
// Add 10 seconds (1 server jump) of performance recovery at 5kn for recovery
// after maneuver
// TODO Make that precise in calculation below, depending on actual speed
// TODO Give safety margin for weather beyond next forecast
static constexpr double max_recovery = (6.0 + 10.0) * 3.0 / (20.0 * 5.0) / 100.0;
static constexpr double course_change_for_max_loss = (0.07 + max_recovery) * 180.0 / M_PI * 25.0;
} // namespace

void Race::OptimizeManeuvers()
{
    // Note: This assumes that EnrichDcs() has been called
    // TODO If this is called twice on the same list, it will create duplicate
    // TWAs
    // Note: This assumes a symmetric polar throughout
    // Note: A course change of exactly 180 degrees will be treated as a tack
    // (not sure what SOL does)
    // TODO Take into account that performance may not be 100% to start with!!
    double first_twa = m_dcs.begin()->m_twa;
    auto second_dc = m_dcs.begin();
    ++second_dc;

    for (auto p_dc = second_dc; p_dc != m_dcs.end(); ++p_dc)
    {
        double next_twa = p_dc->m_twa;
        double sign = first_twa > 0.0 ? 1.0 : -1.0;

        if (first_twa * next_twa > 0)
        {
            // Course change. Performance loss is ca. 0.07% per degree
            // TODO Optimize by calculating performance recovery to reach exactly 93%
            if (std::fabs(next_twa - first_twa) > course_change_for_max_loss)
            {
                // Note: std::list::emplace() does not invalidate any iterators
                // Note: Two seconds difference is required to preserve the order of the
                // DCs
                m_dcs.emplace(p_dc, Dc{ p_dc->m_timestamp - std::chrono::seconds(2), -1.0, -1.0,
                                        first_twa + sign * course_change_for_max_loss, true });
                // ... and the existing dc finalizes the course change to next_twa
                wxLogMessage("Splitting course change of %3.3f degrees to limit loss at 93%",
                             std::fabs(next_twa - first_twa));
            }
        }
        else if (std::fabs(first_twa - next_twa) > 180.0)
        {
            // Jibe
            /* The performance loss for a jibe is half the boat speed after the jibe,
       * in percent. The performance loss for a course change (without jibe) is
       * ca. 0.07% per degree There are two possible strategies:
       * 1. Drive performance just below the 93% limit by two course changes.
       *    Then jibe to next_twa without further performance loss.
       *    This only makes sense if boat speed after the jibe is greater than
       * 14 knots, because in this case the jibe performance loss would be
       * greater than 7%
       * 2. Jibe to TWA 180 degrees, then harden in to next_twa
       *    This only makes sense if the added performance loss for jibe and
       * course change is less than the performance loss for directly jibing to
       * next_twa
       */
            double stw_before_wind = GetSpeedThroughWater(p_dc->m_tws, 180.0);
            double next_stw = GetSpeedThroughWater(p_dc->m_tws, next_twa);

            if (next_stw > 14.0)
            {
                // Strategy 1
                // TODO Optimize by calculating performance recovery to reach exactly
                // 93%
                double twa_delta = 180.0 - std::fabs(first_twa);
                // Change course upwind (delta1), then downwind to 180 degrees (delta2):
                // twa_delta + 2 * delta1 = course_change_for_max_loss
                double delta1 = 0.5 * (course_change_for_max_loss - twa_delta);
                // TODO Take into account loss in VMG due to the course changes and
                // their duration Insert two course changes, filling only required
                // fields
                m_dcs.emplace(p_dc, Dc{ p_dc->m_timestamp - std::chrono::seconds(4), -1.0, -1.0,
                                        first_twa - sign * delta1, true });
                m_dcs.emplace(p_dc, Dc{ p_dc->m_timestamp - std::chrono::seconds(2), -1.0, -1.0,
                                        sign * 180.0, true });
                // ... and the existing dc finalizes the course change to next_twa
                wxLogMessage("Optimized jibe to %3.3f knots to limit loss at 93%", next_stw);
            }
            else
            {
                // Strategy 2
                // Performance loss for direct jibe to next_twa
                double loss = get_performance_loss_tack_jibe(next_stw);
                // Performance loss for jibe to 180 degrees, then course change to
                // next_twa
                double loss1 = get_performance_loss_tack_jibe(stw_before_wind);
                double loss2 = get_performance_loss_course_change(180.0, std::fabs(next_twa));
                if (loss1 + loss2 < loss)
                {
                    // TODO optimize this by jibing to some course between 180 degrees and
                    // next_twa
                    // TODO Take into account loss in VMG due to the course changes and
                    // their duration
                    m_dcs.emplace(p_dc, Dc{ p_dc->m_timestamp - std::chrono::seconds(2), -1.0, -1.0,
                                            sign * 180.0, true });
                    // ... and the existing dc finalizes the course change to next_twa
                    wxLogMessage("Optimized jibe to %3.3f knots by splitting the jibe", next_stw);
                }
            }
        }
        else
        {
            // Tack
            /* The performance loss for a tack is half the boat speed after the tack,
       * in percent. The performance loss for a course change (without tack) is
       * ca. 0.07% per degree.
       * Strategy: Tack to 0� (zero boat speed) with no performance loss.
       * Change course to next_twa
       */
            double next_speed = GetSpeedThroughWater(p_dc->m_tws, next_twa);
            // Performance loss for direct tack to next_twa
            double loss1 = get_performance_loss_tack_jibe(next_speed);
            // Performance loss for course change from 0° to next_twa
            double loss2 = get_performance_loss_course_change(0.0, next_twa);
      std::cout << "Optimizing tack, speed after tack=" << next_speed
                << ", loss1=" << loss1 << ", loss2=" << loss2 << std::endl;
            if (loss1 > loss2)
            {
                m_dcs.emplace(p_dc, Dc{ p_dc->m_timestamp - std::chrono::seconds(2), -1.0, -1.0,
                                        -sign * kTwaZero, true });
                // ... and the existing dc finalizes the course change to next_twa
                wxLogMessage("Optimized tack to %3.3f by splitting the tack", next_speed);
            }
        }

        first_twa = next_twa;
    }
}

void Race::ForceTwaNearLimits(const int max_twa_deviation)
{
    // Note: This assumes that EnrichDcs() has been called

    for (auto p_dc = m_dcs.begin(); p_dc != m_dcs.end(); ++p_dc)
    {
        if (p_dc->m_is_twa)
            continue;

        if (std::fabs(p_dc->m_twa - p_dc->m_opt_upwind) < max_twa_deviation
            || std::fabs(p_dc->m_twa - p_dc->m_opt_downwind) < max_twa_deviation)
        {
            p_dc->m_is_twa = true;
            wxLogMessage(
                "Changed course %3.3f to TWA %3.3f, limit is %3.3f", p_dc->m_course, p_dc->m_twa,
                (std::fabs(p_dc->m_twa) > 90.0 ? p_dc->m_opt_downwind : p_dc->m_opt_upwind));
        }
    }
}

void Race::EnrichDcs()
{
    auto previous_dc = m_dcs.begin();

    for (auto dc = m_dcs.begin(); dc != m_dcs.end(); ++dc)
    {
        // Calculate extra values
        if (dc->m_lat_start == -1.0 && dc != m_dcs.begin())
        {
            // DC course change optimization doesn't fill these fields
            double dist = previous_dc->m_stw * (dc->m_timestamp - previous_dc->m_timestamp).count()
                          / 3600.0;
            PositionBearingDistanceMercator_Plugin(previous_dc->m_lat_start,
                                                   previous_dc->m_lon_start, previous_dc->m_course,
                                                   dist, &dc->m_lat_start, &dc->m_lon_start);
        }

        double twd;
        std::tie(dc->m_tws, twd) = GetWindData(dc->m_timestamp, dc->m_lat_start, dc->m_lon_start);
        if (dc->m_is_twa)
        {
            dc->m_course = twd - dc->m_twa;
            if (dc->m_course > 360.0)
                dc->m_course -= 360.0;
            else if (dc->m_course < 0.0)
                dc->m_course += 360.0;
        }
        else
        {
            // Get TWA from course
            dc->m_twa = NAN;
            if (dc->m_tws >= 0.0)
            {
                dc->m_twa = twd - dc->m_course; // positive sign: starboard tack
                if (dc->m_twa < -180.0)
                    dc->m_twa += 360.0;
                else if (dc->m_twa > 180.0)
                    dc->m_twa -= 360.0;
            }
        }

        dc->m_stw = GetSpeedThroughWater(dc->m_tws, dc->m_twa);
        auto [max_up, max_down] = GetBoatOptimalAngles(dc->m_tws);
        if (max_up > 180.0)
            max_up = 360.0 - max_up;
        if (max_down > 180.0)
            max_down = 360.0 - max_down;
        double sign = (dc->m_twa > 0 ? 1.0 : -1.0);
        dc->m_opt_upwind = max_up * sign;
        dc->m_opt_downwind = max_down * sign;
        // Performance right after the course change
        // TODO Get parent heading at begin of DC from WR
        dc->m_perf_begin = (previous_dc->m_twa == 0.0)
                               ? 1.0
                               : get_performance(previous_dc->m_perf_end, dc->m_stw,
                                                 previous_dc->m_twa, dc->m_twa);
        auto next_dc = dc;
        ++next_dc;
        dc->m_perf_end
            = (next_dc == m_dcs.end())
                  ? 1.0
                  : get_recovery(dc->m_perf_begin, (next_dc->m_timestamp - dc->m_timestamp).count(),
                                 dc->m_stw);

        previous_dc = dc;
    }
}

// Race starts with perf. loss after course change from TWA 0
// Set course change sufficiently early before race start
//
// Updates happen every 10s (or 30s if last DC is a long time ago)
// Comment by bonknhoot (Jan) 29.7.2026 in race #1978 chat
void Race::MakeTrack() const
{
    if (m_dcs.empty())
        return;

    PlugIn_Track track;
    track.m_NameString = "SOL " + m_id + " " + std::format("%x %H:%M", m_dcs.front().m_timestamp);
    track.m_StartString = "Start";
    track.m_EndString = "End";
    track.m_GUID = GetNewGUID();

    double current_lat = m_dcs.front().m_lat_start;
    double current_lon = m_dcs.front().m_lon_start;
  double performance = 1.0;
  double previous_twa =
      m_dcs.front().m_twa;  // TODO Get parent heading at begin of DC from WR

    // Recalculate the track from the dcs as precisely as possible
    for (auto dc = m_dcs.begin(); dc != m_dcs.end(); ++dc)
    {
        // Note that pWaypointList stores pointers only, and does not manage their
        // memory
        PlugIn_Waypoint* pwaypoint = new PlugIn_Waypoint(current_lat, current_lon, "dot",
                                                         _("SOL route point"), wxEmptyString);
        pwaypoint->m_CreateTime = dc->m_timestamp.time_since_epoch().count();
        // TODO Remove the ToUTC() as soon as bug #621 is fixed in main program
        pwaypoint->m_CreateTime = pwaypoint->m_CreateTime.ToUTC();
        track.pWaypointList->Append(pwaypoint);

        auto next_dc = dc;
        ++next_dc;
        double time_seconds = (next_dc != m_dcs.end())
                                  ? (next_dc->m_timestamp - dc->m_timestamp).count()
                                  : 11.0; // TODO use jump length

        // Note: Waypoints are only created at DC timestamps, not at every jump
        timestamp current_time = dc->m_timestamp;
        double jump = std::min(time_seconds, 10.0); // TODO sometimes this can be 30s
        std::chrono::seconds jump_span(long(std::round(jump)));

        for (; current_time < next_dc->m_timestamp + jump_span; current_time + jump_span)
        {
            // Handle last, fractional jump
            if (current_time > next_dc->m_timestamp)
            {
                jump = (current_time - next_dc->m_timestamp).count();
                current_time = next_dc->m_timestamp;
            }

            // Get course and twa
            auto [tws, twd] = GetWindData(current_time, current_lat, current_lon);
            double twa;
            double course;
            if (dc->m_is_twa)
            {
                twa = dc->m_twa;
                course = twd - twa;
            }
            else
            {
                twa = twd - dc->m_course; // positive sign: starboard tack
                if (twa < -180.0)
                    twa += 360.0;
                else if (twa > 180.0)
                    twa -= 360.0;
                course = dc->m_course;
            }

            // Get theoretical speed, performance and current speed
            double theoretical_stw = GetSpeedThroughWater(tws, twa);
            if (theoretical_stw < 1E-3)
                break; // Avoid infinite loop
            performance = get_performance(performance, theoretical_stw, previous_twa, twa);
            double current_stw = theoretical_stw * performance;

            // Performance recovery
            if (performance < 1.0)
            {
                performance = get_recovery_step(performance, jump, current_stw);
                current_stw = theoretical_stw * performance;
            }


            double dist = current_stw * jump / 3600.0;
            PositionBearingDistanceMercator_Plugin(current_lat, current_lon, course, dist,
                                                   &current_lat, &current_lon);
        }

        double temp;
        double diff_dist;
        DistanceBearingMercator_Plugin(current_lat, current_lon, next_dc->m_lat_start,
                                       next_dc->m_lon_start, &temp, &diff_dist);
    }

    AddPlugInTrack(&track); // Note: Contents are copied
    // The destructor does not do this
    track.pWaypointList->DeleteContents(true);
    track.pWaypointList->Clear();
}
