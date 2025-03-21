// Copyright (C) 2025 Reality Jump and LD2K
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <https://www.gnu.org/licenses/>.

#include <memory>

#include "ads.h"

#ifdef __ANDROID__
#include "../../libraries/android_native_app_glue.h"
#include "firebase/gma.h"
#include "firebase/gma/interstitial_ad.h"

static firebase::InitResult result;
static firebase::Future<firebase::gma::AdapterInitializationStatus> future;
#endif

// Note this is a dummy ad ID
#ifndef NDEBUG
#define AD_UNIT_ID "ca-app-pub-3940256099942544/9214589741"
#else
#define AD_UNIT_ID "ca-app-pub-3940256099942544/9214589741"
#endif


static bool initializing = false;

bool ads_initialize() {
    if(initializing) {
        S_WARN("Duplicate call to ads_initialize");
        return false;
    }

    S_ERROR("Initializing ads...");

    initializing = true;

#ifdef __ANDROID__
    android_app* aapp = (android_app*) smlt::get_app()->platform_state();
    auto j_activity = aapp->activity;
    JNIEnv* jni_env;
    aapp->activity->vm->AttachCurrentThread(&jni_env, NULL);

    future = firebase::gma::Initialize(jni_env, j_activity->clazz, &result);

    aapp->activity->vm->DetachCurrentThread();

    if (result != firebase::kInitResultSuccess) {
        S_ERROR("Failed to initialize ads");
        return false;
    }

    /* This next part marks ads as child-safe */
    firebase::gma::RequestConfiguration request_configuration =
        firebase::gma::GetRequestConfiguration();

    request_configuration.tag_for_child_directed_treatment =
        firebase::gma::RequestConfiguration::kChildDirectedTreatmentTrue;

    firebase::gma::SetRequestConfiguration(request_configuration);

#endif

    S_ERROR("Ads initialized successfully");
    return true;
}

bool ads_is_initialized() {
#ifdef __ANDROID__
    if (future.status() == firebase::kFutureStatusComplete &&
        future.error() == firebase::gma::kAdErrorCodeNone) {
        return true;
    } else {
        return false;
    }
#endif
    return true;
}

enum AdLoadStatus {
    AD_LOAD_INITIALIZING,
    AD_LOAD_LOADING,
    AD_LOAD_DONE,
    AD_LOAD_FAILED
};

struct InterstitialAd;

#ifdef __ANDROID__
struct InterstitialAdData : public firebase::gma::FullScreenContentListener {
    InterstitialAdData(InterstitialAd* parent):
        parent(parent) {}

    AdLoadStatus status = AD_LOAD_INITIALIZING;
    std::shared_ptr<firebase::gma::InterstitialAd> iad;

    InterstitialAd* parent = nullptr;

    void OnAdClicked() override {
        if(parent) {
            parent->signal_clicked_();
        }
    }

    void OnAdDismissedFullScreenContent() override {
        if(parent) {
            parent->signal_dismissed_();
        }
    }

    void OnAdFailedToShowFullScreenContent(const firebase::gma::AdError&) override {
        S_ERROR("Failed to show ad. Dismissing...");
        if(parent) {
            parent->signal_dismissed_();
        }
    }
};
#else
struct InterstitialAdData {
    AdLoadStatus status = AD_LOAD_INITIALIZING;

    InterstitialAdData(InterstitialAd*) {}
};
#endif


/* Usage..
 *
 * auto ad = ads_load_interstitial();
 * if(ad->is_ready()) {
 *  ad->signal_clicked().connect([]() {});
 *  ad->signal_dismissed().connect([](){});
 *  ad->show();
 * }
 */

std::shared_ptr<InterstitialAd> ads_load_interstitial() {
    if(!ads_is_initialized()) {
        return InterstitialAdPtr();
    }

#ifdef __ANDROID__
    auto ad = std::make_shared<InterstitialAd>();

    // Start a coroutine to get the ad ready for display
    smlt::get_app()->start_coroutine([=]() {
        try {
            android_app* aapp = (android_app*) smlt::get_app()->platform_state();
            auto j_activity = aapp->activity;

            auto iad = ad->data->iad = std::make_shared<firebase::gma::InterstitialAd>();
            auto ad_parent = static_cast<firebase::gma::AdParent>(j_activity->clazz);
            auto init_result = iad->Initialize(ad_parent);

            // Wait until the result is available
            while(init_result.status() != firebase::kFutureStatusComplete) {
                smlt::cr_yield();
            }

            S_ERROR("Ad initialized");

            if(init_result.error() != firebase::gma::kAdErrorCodeNone) {
                S_ERROR("Failed to initialize the ad");
                ad->data->status = AD_LOAD_FAILED;
                return;
            }

            S_WARN("Loading ad...");
            ad->data->status = AD_LOAD_LOADING;

            firebase::gma::AdRequest ad_request;
            auto load_ad_result = iad->LoadAd(AD_UNIT_ID, ad_request);

            // Wait until the ad is loaded
            while(load_ad_result.status() != firebase::kFutureStatusComplete) {
                smlt::cr_yield_for(smlt::Seconds(0.01f));
            }

            S_WARN("Ad load completed.. checking status");

            if(load_ad_result.error() != firebase::gma::kAdErrorCodeNone) {
                S_ERROR("Failed to load the ad");
                ad->data->status = AD_LOAD_FAILED;
                return;
            }

            S_ERROR("Ad loaded!");
            ad->data->status = AD_LOAD_DONE;
        } catch(...) {
            ad->data->status = AD_LOAD_FAILED;
            S_ERROR("Failed to load ads due to an exception");
        }
    });

    return ad;
#else
    return InterstitialAdPtr();
#endif
}

bool InterstitialAd::is_ready() const {
    return data->status == AD_LOAD_DONE;
}

bool InterstitialAd::is_failed() const {
    return data->status == AD_LOAD_FAILED;
}

bool InterstitialAd::show() {
#ifdef __ANDROID__
    if(data->status == AD_LOAD_DONE) {
        S_INFO("Displaying interstitial ad");
        // Start watching for changes
        data->iad->SetFullScreenContentListener(data.get());
        data->iad->Show();
        return true;
    } else {
        S_ERROR("Failed to display the ad, status was {0}", data->status);
        return false;
    }
#else
    return false;
#endif
}

InterstitialAd::InterstitialAd():
    data(std::make_unique<InterstitialAdData>(this)) {}
