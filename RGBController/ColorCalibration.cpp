/*---------------------------------------------------------*\
| ColorCalibration.cpp                                      |
|                                                           |
|   Optional per-device color calibration, applied to the   |
|   per-LED colors right before they are sent to a device   |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <algorithm>
#include <cctype>
#include <cmath>
#include "ColorCalibration.h"

static std::string ToLower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return((char)std::tolower(c)); });

    return(text);
}

static int GetPercent(const nlohmann::json& entry_json, const char* key, int minimum, int maximum)
{
    if(!entry_json.contains(key) || !entry_json[key].is_number())
    {
        return(100);
    }

    double value = entry_json[key].get<double>();

    return((int)std::lround(std::min(std::max(value, (double)minimum), (double)maximum)));
}

ColorCalibration* ColorCalibration::get()
{
    static ColorCalibration instance;

    return(&instance);
}

void ColorCalibration::Configure(const nlohmann::json& settings)
{
    std::vector<color_calibration_entry> new_entries;

    if(settings.is_object()
    && settings.contains("enabled") && settings["enabled"].is_boolean() && settings["enabled"].get<bool>()
    && settings.contains("devices") && settings["devices"].is_array())
    {
        for(const nlohmann::json& entry_json : settings["devices"])
        {
            if(!entry_json.is_object() || !entry_json.contains("name") || !entry_json["name"].is_string())
            {
                continue;
            }

            color_calibration_entry entry;

            entry.name  = ToLower(entry_json["name"].get<std::string>());
            entry.red   = GetPercent(entry_json, "red",   0,  100);
            entry.green = GetPercent(entry_json, "green", 0,  100);
            entry.blue  = GetPercent(entry_json, "blue",  0,  100);
            entry.depth = GetPercent(entry_json, "depth", 40, 400);

            if(!entry.name.empty())
            {
                new_entries.push_back(entry);
            }
        }
    }

    std::lock_guard<std::mutex> guard(mutex);
    entries.swap(new_entries);
}

bool ColorCalibration::Find(const std::string& device_name, color_calibration_entry& entry)
{
    std::lock_guard<std::mutex> guard(mutex);

    if(entries.empty())
    {
        return(false);
    }

    std::string name = ToLower(device_name);

    for(const color_calibration_entry& candidate : entries)
    {
        if(name.find(candidate.name) != std::string::npos)
        {
            entry = candidate;
            return(true);
        }
    }

    return(false);
}

RGBColor ColorCalibration::Calibrate(RGBColor color, const color_calibration_entry& entry)
{
    float channels[3]   = { (float)RGBGetRValue(color), (float)RGBGetGValue(color), (float)RGBGetBValue(color) };
    int   percents[3]   = { entry.red, entry.green, entry.blue };
    float strongest     = std::max(channels[0], std::max(channels[1], channels[2]));

    if(strongest <= 0.0f)
    {
        return(color);
    }

    for(int channel = 0; channel < 3; channel++)
    {
        if(entry.depth != 100)
        {
            channels[channel] = std::pow(channels[channel] / strongest, entry.depth / 100.0f) * strongest;
        }

        channels[channel] = std::round(channels[channel] * percents[channel] / 100.0f);
    }

    return(ToRGBColor((unsigned char)channels[0], (unsigned char)channels[1], (unsigned char)channels[2]));
}
