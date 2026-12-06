/***************************************************************************
 *   Copyright (C) 2026 by Jan Rheinländer                                 *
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

#include <wx/wx.h>

#include <boost/algorithm/string.hpp>

#include <pugixml.hpp>

#include "sailonline_pi.h"
#include "Sailonline.h"
#include "Race.h"
#include "SolApi.h"

Sailonline::Sailonline(sailonline_pi& plugin)
    : m_sailonline_pi(plugin)
{
    wxLogMessage("Initializing Sailonline");

    // Check if we are online
    if (!OCPN_isOnline())
    {
        m_errors.emplace_back("No internet access");
        return;
    }

    // Fill racelist
    // Build target filename
    wxFileName download_target = m_sailonline_pi.GetDataDir();
    download_target.SetFullName("racelist.xml");
    wxLogMessage("Downloading racelist to %s", download_target.GetFullPath().c_str());

    // Download racelist
    if (!(OCPN_downloadFile(SolApi::kUrlRacelist, download_target.GetFullPath(), "Downloading",
                            "Fetching list of races", wxBitmap(), m_sailonline_pi.GetParentWindow(),
                            OCPN_DLDS_URL | OCPN_DLDS_ELAPSED_TIME | OCPN_DLDS_SPEED
                                | OCPN_DLDS_CAN_ABORT | OCPN_DLDS_AUTO_CLOSE,
                            30)
          == OCPN_DL_NO_ERROR))
    {
        m_errors.emplace_back("Failed to download list of races from " + SolApi::kUrlRacelist);
        return;
    }

    // Load racelist into xml parser
    pugi::xml_document racelist_doc;
    auto status = racelist_doc.load_file(download_target.GetFullPath().mb_str());
    if (!status)
    {
        wxLogError("Could not parse racelist file: %s", status.description());
        return;
    }

    /**
   * Format of racelist file
   * <races>
   *   <race>
   *     <id>2067</id>
   *     <name>PIC Coastal Classic Yacht Race 2026</name>
   *     <description>...</description>
   *     <message>Practice sailing. Race starts 23/10-22.30UTC. Currently 38
   * boats registered.</message> <race_type></race_type> <start_time>Oct. 23,
   * 2026, 10:30 p.m.</start_time> <archived>False</archived>
   *     <minlon>173.0</minlon>
   *     <maxlon>178.0</maxlon>
   *     <minlat>-38.0</minlat>
   *     <maxlat>-34.0</maxlat>
   *     <mapurl>http://sailonline.org/site_media/maps/xmlmaps/h.xml</mapurl>
   *     <url>/webclient/race_2067.xml</url>
   *   </race>
   */

    // Parse xml and fill list of races
    m_races.clear();
    pugi::xml_node node_races = racelist_doc.child("races");

    for (pugi::xml_node node_race = node_races.first_child(); node_race != nullptr;
         node_race = node_race.next_sibling())
    {
        if (strcmp(node_race.name(), "race") == 0)
        {
            std::shared_ptr<Race> prace = std::make_shared<Race>(m_sailonline_pi);

            for (pugi::xml_node node_race_child = node_race.first_child();
                 node_race_child != nullptr; node_race_child = node_race_child.next_sibling())
            {
                if (strcmp(node_race_child.name(), "id") == 0)
                {
                    prace->m_id = node_race_child.first_child().value();
                    boost::trim(prace->m_id);
                }
                else if (strcmp(node_race_child.name(), "name") == 0)
                {
                    prace->m_name = node_race_child.first_child().value();
                    boost::trim(prace->m_name);
                }
                else if (strcmp(node_race_child.name(), "description") == 0)
                {
                    prace->m_description = node_race_child.first_child().value();
                    boost::trim(prace->m_description);
                }
                else if (strcmp(node_race_child.name(), "message") == 0)
                {
                    prace->m_message = node_race_child.first_child().value();
                    boost::trim(prace->m_message);
                }
                else if (strcmp(node_race_child.name(), "start_time") == 0)
                {
                    prace->m_start = node_race_child.first_child().value();
                    boost::trim(prace->m_start);
                }
                else if (strcmp(node_race_child.name(), "url") == 0)
                {
                    prace->m_url = node_race_child.first_child().value();
                    boost::trim(prace->m_url);
                }
            }

            m_races.emplace(prace->m_id, std::move(prace));
            // TODO Extract lat/lon boundaries and set in routing
        }
    }
}

Sailonline::~Sailonline()
{
    // TODO Clean up racelist.xml?
}

std::shared_ptr<Race> Sailonline::GetRace(const std::string& racenumber) const
{
    auto prace = m_races.find(racenumber);
    if (prace == m_races.end())
        return nullptr;

    return prace->second;
}

std::vector<std::string> Sailonline::GetErrors()
{
    std::vector<std::string> result;
    std::swap(m_errors, result);
    return result;
}
