/*---------------------------------------------------------*\
| LogitechHIDPP20OnboardProfile.h                           |
|                                                           |
|   Fixed color in the onboard profiles (feature 0x8100)    |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

class LogitechHIDPP20OnboardProfile
{
public:
    /*-----------------------------------------------------*\
    | Sends one function with 16 bytes of data, only once,  |
    | and fills in the 16 bytes of the answer.  A repeated  |
    | write would shift the data that follow.               |
    \*-----------------------------------------------------*/
    typedef std::function<bool(uint8_t function, const uint8_t* data, uint8_t* answer)> SendFunction;

    explicit LogitechHIDPP20OnboardProfile(SendFunction send_function);

    /*-----------------------------------------------------*\
    | Set a fixed color in every profile that is enabled.   |
    | Buttons, DPI and all the other settings are kept.     |
    \*-----------------------------------------------------*/
    bool                        SaveFixedColor(uint8_t red, uint8_t green, uint8_t blue);

    static uint16_t             GetChecksum(const std::vector<uint8_t>& sector);
    static bool                 ChecksumIsValid(const std::vector<uint8_t>& sector);
    static std::vector<uint8_t> WithFixedColor(const std::vector<uint8_t>& sector, uint8_t red, uint8_t green, uint8_t blue);

private:
    SendFunction                send;

    bool                        ReadSector(uint16_t sector_id, std::vector<uint8_t>& sector);
    bool                        WriteSector(uint16_t sector_id, const std::vector<uint8_t>& sector);
    bool                        ReplaceSector(uint16_t sector_id, const std::vector<uint8_t>& old_sector, const std::vector<uint8_t>& new_sector);
};
