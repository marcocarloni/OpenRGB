/*---------------------------------------------------------*\
| LogitechHIDPP20OnboardProfile.cpp                         |
|                                                           |
|   Fixed color in the onboard profiles (feature 0x8100)    |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <algorithm>
#include <cstring>
#include "CRC.h"
#include "LogitechHIDPP20OnboardProfile.h"

/*---------------------------------------------------------*\
| Feature 0x8100 functions                                  |
\*---------------------------------------------------------*/
#define FN_8100_GET_INFO                    0x00
#define FN_8100_READ                        0x50    // sector, offset
#define FN_8100_WRITE_START                 0x60    // sector, offset, size
#define FN_8100_WRITE_DATA                  0x70    // 16 bytes
#define FN_8100_WRITE_END                   0x80

/*---------------------------------------------------------*\
| Layout of a sector.  The checksum is in the last bytes.   |
\*---------------------------------------------------------*/
static const std::size_t    BLOCK_SIZE          = 16;
static const std::size_t    SECTOR_SIZE         = 255;
static const std::size_t    CHECKSUM_OFFSET     = SECTOR_SIZE - 2;

/*---------------------------------------------------------*\
| Four effects of 11 bytes: two while the device is in use  |
| and two while it is not, which are shown at half          |
| brightness.  A fixed color is 01 RR GG BB 02.             |
\*---------------------------------------------------------*/
static const std::size_t    EFFECTS_OFFSET      = 208;
static const std::size_t    EFFECT_SIZE         = 11;
static const std::size_t    EFFECT_COUNT        = 4;
static const std::size_t    LAST_BYTE_OFFSET    = EFFECTS_OFFSET + (EFFECT_SIZE * EFFECT_COUNT);

/*---------------------------------------------------------*\
| Sector 0 lists the profiles, 4 bytes each: sector,        |
| enabled, unused                                           |
\*---------------------------------------------------------*/
static const uint16_t       DIRECTORY_SECTOR    = 0x0000;
static const std::size_t    DIRECTORY_ENTRY     = 4;

LogitechHIDPP20OnboardProfile::LogitechHIDPP20OnboardProfile(SendFunction send_function)
{
    send = send_function;
}

uint16_t LogitechHIDPP20OnboardProfile::GetChecksum(const std::vector<uint8_t>& sector)
{
    return(CRCPP::CRC::Calculate(sector.data(), CHECKSUM_OFFSET, CRCPP::CRC::CRC_16_CCITTFALSE()));
}

bool LogitechHIDPP20OnboardProfile::ChecksumIsValid(const std::vector<uint8_t>& sector)
{
    return((sector.size() == SECTOR_SIZE)
        && (GetChecksum(sector) == (uint16_t)((sector[CHECKSUM_OFFSET] << 8) | sector[CHECKSUM_OFFSET + 1])));
}

std::vector<uint8_t> LogitechHIDPP20OnboardProfile::WithFixedColor(const std::vector<uint8_t>& sector, uint8_t red, uint8_t green, uint8_t blue)
{
    std::vector<uint8_t> new_sector = sector;

    for(std::size_t effect_idx = 0; effect_idx < EFFECT_COUNT; effect_idx++)
    {
        uint8_t* effect     = &new_sector[EFFECTS_OFFSET + (effect_idx * EFFECT_SIZE)];
        uint8_t  divisor    = (effect_idx < 2) ? 1 : 2;

        std::memset(effect, 0, EFFECT_SIZE);
        effect[0]           = 0x01;
        effect[1]           = red   / divisor;
        effect[2]           = green / divisor;
        effect[3]           = blue  / divisor;
        effect[4]           = 0x02;
    }

    new_sector[LAST_BYTE_OFFSET]    = 0x00;

    uint16_t checksum               = GetChecksum(new_sector);

    new_sector[CHECKSUM_OFFSET]     = (uint8_t)(checksum >> 8);
    new_sector[CHECKSUM_OFFSET + 1] = (uint8_t)(checksum & 0xFF);

    return(new_sector);
}

bool LogitechHIDPP20OnboardProfile::ReadSector(uint16_t sector_id, std::vector<uint8_t>& sector)
{
    sector.assign(SECTOR_SIZE, 0);

    for(std::size_t position = 0; position < SECTOR_SIZE; position += BLOCK_SIZE)
    {
        /*-------------------------------------------------*\
        | The last block must not go past the end           |
        \*-------------------------------------------------*/
        std::size_t offset              = std::min(position, SECTOR_SIZE - BLOCK_SIZE);
        uint8_t     data[BLOCK_SIZE]    = { (uint8_t)(sector_id >> 8), (uint8_t)(sector_id & 0xFF), (uint8_t)(offset >> 8), (uint8_t)(offset & 0xFF) };
        uint8_t     answer[BLOCK_SIZE]  = { };

        if(!send(FN_8100_READ, data, answer))
        {
            return(false);
        }

        std::copy(answer, answer + BLOCK_SIZE, sector.begin() + offset);
    }

    return(true);
}

bool LogitechHIDPP20OnboardProfile::WriteSector(uint16_t sector_id, const std::vector<uint8_t>& sector)
{
    uint8_t start[BLOCK_SIZE]   = { (uint8_t)(sector_id >> 8), (uint8_t)(sector_id & 0xFF), 0, 0, 0, (uint8_t)SECTOR_SIZE };
    uint8_t answer[BLOCK_SIZE]  = { };

    if(!send(FN_8100_WRITE_START, start, answer))
    {
        return(false);
    }

    uint16_t block_count = 0;

    for(std::size_t position = 0; position < SECTOR_SIZE; position += BLOCK_SIZE)
    {
        uint8_t data[BLOCK_SIZE];

        std::memset(data, 0xFF, BLOCK_SIZE);
        std::copy(sector.begin() + position, sector.begin() + std::min(position + BLOCK_SIZE, SECTOR_SIZE), data);

        /*-------------------------------------------------*\
        | The device answers with the number of blocks that |
        | it has received                                   |
        \*-------------------------------------------------*/
        block_count++;

        if(!send(FN_8100_WRITE_DATA, data, answer) || (((answer[0] << 8) | answer[1]) != block_count))
        {
            return(false);
        }
    }

    uint8_t end[BLOCK_SIZE] = { };

    return(send(FN_8100_WRITE_END, end, answer));
}

bool LogitechHIDPP20OnboardProfile::ReplaceSector(uint16_t sector_id, const std::vector<uint8_t>& old_sector, const std::vector<uint8_t>& new_sector)
{
    std::vector<uint8_t> read_sector;

    /*-----------------------------------------------------*\
    | What counts is what the device has in its memory      |
    \*-----------------------------------------------------*/
    for(int attempt = 0; attempt < 2; attempt++)
    {
        WriteSector(sector_id, new_sector);

        if(ReadSector(sector_id, read_sector) && (read_sector == new_sector))
        {
            return(true);
        }
    }

    /*-----------------------------------------------------*\
    | Put the old content back, the sector also has the     |
    | buttons and the DPI                                   |
    \*-----------------------------------------------------*/
    for(int attempt = 0; attempt < 3; attempt++)
    {
        if(ReadSector(sector_id, read_sector) && (read_sector == old_sector))
        {
            break;
        }

        WriteSector(sector_id, old_sector);
    }

    return(false);
}

bool LogitechHIDPP20OnboardProfile::SaveFixedColor(uint8_t red, uint8_t green, uint8_t blue)
{
    /*-----------------------------------------------------*\
    | Only the memory layout that is known: memory model 1, |
    | profile format 5, sectors of 255 bytes                |
    \*-----------------------------------------------------*/
    uint8_t data[BLOCK_SIZE]    = { };
    uint8_t info[BLOCK_SIZE]    = { };

    if(!send(FN_8100_GET_INFO, data, info) || (info[0] != 0x01) || (info[1] != 0x05) || (((info[7] << 8) | info[8]) != (int)SECTOR_SIZE))
    {
        return(false);
    }

    std::size_t             profile_count = std::min((std::size_t)info[3], (SECTOR_SIZE - 2) / DIRECTORY_ENTRY);
    std::vector<uint8_t>    directory;

    if(!ReadSector(DIRECTORY_SECTOR, directory) || !ChecksumIsValid(directory))
    {
        return(false);
    }

    /*-----------------------------------------------------*\
    | Read and check all the profiles before the first      |
    | write                                                 |
    \*-----------------------------------------------------*/
    std::vector<uint16_t>               sector_ids;
    std::vector<std::vector<uint8_t>>   sectors;

    for(std::size_t profile_idx = 0; profile_idx < profile_count; profile_idx++)
    {
        const uint8_t*  entry       = &directory[profile_idx * DIRECTORY_ENTRY];
        uint16_t        sector_id   = (uint16_t)((entry[0] << 8) | entry[1]);

        if((sector_id == 0xFFFF) || (sector_id == DIRECTORY_SECTOR))
        {
            break;
        }

        if(entry[2] != 0x01)
        {
            continue;
        }

        std::vector<uint8_t> sector;

        if(!ReadSector(sector_id, sector) || !ChecksumIsValid(sector))
        {
            return(false);
        }

        sector_ids.push_back(sector_id);
        sectors.push_back(sector);
    }

    for(std::size_t sector_idx = 0; sector_idx < sectors.size(); sector_idx++)
    {
        std::vector<uint8_t> new_sector = WithFixedColor(sectors[sector_idx], red, green, blue);

        if((new_sector != sectors[sector_idx]) && !ReplaceSector(sector_ids[sector_idx], sectors[sector_idx], new_sector))
        {
            return(false);
        }
    }

    return(!sectors.empty());
}
