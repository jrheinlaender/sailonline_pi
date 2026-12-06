/***************************************************************************
 *   Copyright (C) 2025 by Jan Rheinländer                              *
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

#ifndef _SAILONLINEUI_H_
#define _SAILONLINEUI_H_

#include <memory>

#include <wx/timer.h>

#include "SailonlineUiBase.h"

class wxCloseEvent;
class wxCommandEvent;
class wxTimerEvent;

class sailonline_pi;
class Sailonline;
class Race;

/**
 * Class that handles the Sailonline user interface.
 */
class SailonlineUi : public SailonlineUiBase
{
public:
    SailonlineUi(wxWindow* parent, sailonline_pi& plugin);
    ~SailonlineUi();

    bool Show(bool show);

    void UpdateDcList();

    std::shared_ptr<Race> GetSelectedRace() { return m_prace; }

private:
    sailonline_pi& m_sailonline_pi;

    SailonlinePanel* m_ppanel;

    // Current race visible in UI
    std::shared_ptr<Race> m_prace;

    std::vector<std::string> m_init_errors;

    /// Timer to move the boat by NMEA
    wxTimer m_tMoveBoat;
    /// Interval to query SOL for boat data
    int m_interval_boatquery;

    // Pages
    enum
    {
        RaceDescription = 0,
        RaceInformation = 1,
        RaceDcList = 2,
        RaceRouting = 3
    } Pages;

    // Show data on selected notebook page
    void ShowPage(const int page);

    // Events
    // Don't destroy, otherwise sailonline_pi::DeInit() will crash
    void OnClose(wxCloseEvent&) { Hide(); }
    void OnClose(wxCommandEvent&) { Hide(); }
    void OnRaceSelected(wxListEvent& event);
    void OnPolarDownload(wxCommandEvent& event);
    void OnWeatherDownload(wxCommandEvent& event);
    void OnStartStopTracking(wxCommandEvent& event);
    void OnDcDownload(wxCommandEvent& event);
    void OnDcUpload(wxCommandEvent& event);
    void OnDcFromTrack(wxCommandEvent& event);
    void OnDcModify(wxCommandEvent& event);
    void OnCopyDcs(wxCommandEvent& event);
    void OnMoveBoat(wxTimerEvent& event);

    /// Update dc panel with data from current race
    void FillDcList();

    // Shortcut to Sailonline data
    const std::shared_ptr<Sailonline> GetSol() const;

    /// Log the errors from m_prace->GetErrors() and show a message box
    void HandleErrors(const std::string& title);
};

#endif
