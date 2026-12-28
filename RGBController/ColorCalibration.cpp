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
#include <chrono>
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

static RGBColor GetRainbowColor(double turns)
{
    double        hue       = (turns - std::floor(turns)) * 6.0;
    int           sector    = (int)hue;
    unsigned char rising    = (unsigned char)((hue - sector) * 255.0);
    unsigned char falling   = 255 - rising;

    switch(sector)
    {
        case 0:     return(ToRGBColor(255,     rising,  0      ));
        case 1:     return(ToRGBColor(falling, 255,     0      ));
        case 2:     return(ToRGBColor(0,       255,     rising ));
        case 3:     return(ToRGBColor(0,       falling, 255    ));
        case 4:     return(ToRGBColor(rising,  0,       255    ));
        default:    return(ToRGBColor(255,     0,       falling));
    }
}

ColorCalibration* ColorCalibration::get()
{
    static ColorCalibration instance;

    return(&instance);
}

bool ColorCalibration::IsEnabled(const nlohmann::json& settings)
{
    return(settings.is_object() && settings.contains("enabled") && settings["enabled"].is_boolean() && settings["enabled"].get<bool>());
}

std::vector<color_calibration_entry> ColorCalibration::ParseEntries(const nlohmann::json& settings)
{
    std::vector<color_calibration_entry> new_entries;

    if(settings.is_object() && settings.contains("devices") && settings["devices"].is_array())
    {
        for(const nlohmann::json& entry_json : settings["devices"])
        {
            if(!entry_json.is_object() || !entry_json.contains("name") || !entry_json["name"].is_string())
            {
                continue;
            }

            color_calibration_entry entry;

            entry.name  = entry_json["name"].get<std::string>();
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

    return(new_entries);
}

/*---------------------------------------------------------*\
| Find the entry with the name of the device, else the      |
| first one whose name is a part of it.  Returns -1 if      |
| there is none.                                            |
\*---------------------------------------------------------*/
int ColorCalibration::FindEntry(const std::vector<color_calibration_entry>& entries, const std::string& device_name)
{
    if(entries.empty())
    {
        return(-1);
    }

    std::string device  = ToLower(device_name);
    int         found   = -1;

    for(std::size_t entry_idx = 0; entry_idx < entries.size(); entry_idx++)
    {
        std::string name = ToLower(entries[entry_idx].name);

        if(name == device)
        {
            return((int)entry_idx);
        }

        if((found < 0) && (device.find(name) != std::string::npos))
        {
            found = (int)entry_idx;
        }
    }

    return(found);
}

void ColorCalibration::Configure(const nlohmann::json& settings)
{
    std::vector<color_calibration_entry> new_entries;

    if(IsEnabled(settings))
    {
        new_entries = ParseEntries(settings);
    }

    std::lock_guard<std::mutex> guard(mutex);
    entries.swap(new_entries);
}

void ColorCalibration::SetTestColor(int new_test_mode, RGBColor new_test_color)
{
    std::lock_guard<std::mutex> guard(mutex);

    test_mode   = new_test_mode;
    test_color  = new_test_color;
}

bool ColorCalibration::IsActive(const std::string& device_name)
{
    std::lock_guard<std::mutex> guard(mutex);

    return((test_mode != COLOR_CALIBRATION_TEST_OFF) || (FindEntry(entries, device_name) >= 0));
}

void ColorCalibration::Apply(const std::string& device_name, std::vector<RGBColor>& colors)
{
    std::lock_guard<std::mutex> guard(mutex);

    if(test_mode == COLOR_CALIBRATION_TEST_COLOR)
    {
        std::fill(colors.begin(), colors.end(), test_color);
    }
    else if(test_mode == COLOR_CALIBRATION_TEST_RAINBOW)
    {
        double turns = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count() * 0.15;

        for(std::size_t color_idx = 0; color_idx < colors.size(); color_idx++)
        {
            colors[color_idx] = GetRainbowColor(turns + ((double)color_idx / colors.size()));
        }
    }

    int entry_idx = FindEntry(entries, device_name);

    if(entry_idx >= 0)
    {
        for(RGBColor& color : colors)
        {
            color = Calibrate(color, entries[entry_idx]);
        }
    }
}

RGBColor ColorCalibration::CalibrateForDevice(const std::string& device_name, RGBColor color)
{
    std::lock_guard<std::mutex> guard(mutex);

    int entry_idx = FindEntry(entries, device_name);

    return((entry_idx >= 0) ? Calibrate(color, entries[entry_idx]) : color);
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
