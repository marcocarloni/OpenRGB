/*---------------------------------------------------------*\
| ColorCalibration.h                                        |
|                                                           |
|   Optional per-device color calibration, applied to the   |
|   per-LED colors right before they are sent to a device   |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <mutex>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include "RGBControllerInterface.h"

#define COLOR_CALIBRATION_SETTINGS_KEY  "ColorCalibration"

/*---------------------------------------------------------*\
| Calibration of one kind of device.                        |
|                                                           |
|   name:             part of the device name, any case     |
|   red, green, blue: how much of each channel to use, in % |
|   depth:            in %, 100 leaves the color as it is,  |
|                     more lowers the weaker channels for   |
|                     LEDs that wash colors out.  Greys are |
|                     not changed by it.                    |
\*---------------------------------------------------------*/
typedef struct
{
    std::string     name;
    int             red;
    int             green;
    int             blue;
    int             depth;
} color_calibration_entry;

/*---------------------------------------------------------*\
| Test colors, shown in place of the colors of the devices  |
| while a calibration is being set                          |
\*---------------------------------------------------------*/
enum
{
    COLOR_CALIBRATION_TEST_OFF,
    COLOR_CALIBRATION_TEST_COLOR,
    COLOR_CALIBRATION_TEST_RAINBOW,
};

class ColorCalibration
{
public:
    static ColorCalibration*    get();

    static RGBColor             Calibrate(RGBColor color, const color_calibration_entry& entry);
    static bool                 IsEnabled(const nlohmann::json& settings);
    static std::vector<color_calibration_entry>
                                ParseEntries(const nlohmann::json& settings);
    static int                  FindEntry(const std::vector<color_calibration_entry>& entries, const std::string& device_name);

    void                        Configure(const nlohmann::json& settings);
    void                        SetTestColor(int new_test_mode, RGBColor new_test_color = 0);

    bool                        IsActive(const std::string& device_name);
    void                        Apply(const std::string& device_name, std::vector<RGBColor>& colors);
    RGBColor                    CalibrateForDevice(const std::string& device_name, RGBColor color);

private:
    std::mutex                              mutex;
    std::vector<color_calibration_entry>    entries;
    int                                     test_mode   = COLOR_CALIBRATION_TEST_OFF;
    RGBColor                                test_color  = 0;
};
