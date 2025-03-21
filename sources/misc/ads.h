/*
 * Copyright (C) 2025 Reality Jump and LD2K
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <simulant/simulant.h>

typedef smlt::sig::signal<void ()> AdClickedSignal;
typedef smlt::sig::signal<void ()> AdDismissedSignal;

struct InterstitialAdData;

struct InterstitialAd {
    friend struct InterstitialAdData;

    std::unique_ptr<InterstitialAdData> data;

    bool is_ready() const;
    bool is_failed() const;
    bool show();

    InterstitialAd();

    // Uncopyable
    InterstitialAd(const InterstitialAd&) = delete;

private:
    DEFINE_SIGNAL(AdClickedSignal, signal_clicked);
    DEFINE_SIGNAL(AdDismissedSignal, signal_dismissed);
};

typedef std::shared_ptr<InterstitialAd> InterstitialAdPtr;

bool ads_initialize();
bool ads_is_initialized();
InterstitialAdPtr ads_load_interstitial();
