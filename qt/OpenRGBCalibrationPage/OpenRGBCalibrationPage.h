/*---------------------------------------------------------*\
| OpenRGBCalibrationPage.h                                  |
|                                                           |
|   User interface for matching the colors of devices       |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <vector>
#include <QButtonGroup>
#include <QCheckBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <nlohmann/json.hpp>
#include "ColorCalibration.h"
#include "RGBController.h"

class OpenRGBCalibrationPage : public QWidget
{
    Q_OBJECT

public:
    explicit OpenRGBCalibrationPage(QWidget *parent = nullptr);
    ~OpenRGBCalibrationPage();

    void UpdateDevices();

    static void RefreshLEDs();
    static QString GetDeviceText(RGBController* controller);

protected:
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private slots:
    void OnEnabledToggled(bool checked);
    void OnTestColorClicked(int id);
    void OnSaveClicked();
    void OnCancelClicked();
    void OnResetClicked();
    void OnTimer();

private:
    void AddSlider(QGridLayout* layout, int row, const QString& text, const QString& tooltip, std::size_t entry_idx, int color_calibration_entry::* value, int minimum, int maximum);
    void Apply();
    void RebuildDevices();
    void SetChanged(bool new_changed);
    void UpdateText();
    nlohmann::json GetSettings();

    /*-----------------------------------------------------*\
    | Entries of the devices that are present, and entries  |
    | in the settings that match none of them               |
    \*-----------------------------------------------------*/
    std::vector<color_calibration_entry>    entries;
    std::vector<QString>                    entry_texts;
    std::vector<color_calibration_entry>    other_entries;

    bool            changed         = false;
    bool            refresh_leds    = false;
    int             timer_ticks     = 0;

    QTimer*         timer;
    QLabel*         description_label;
    QCheckBox*      enabled_checkbox;
    QGroupBox*      test_group;
    QButtonGroup*   test_buttons;
    QLabel*         depth_label;
    QLabel*         no_devices_label;
    QWidget*        devices_widget;
    QVBoxLayout*    devices_layout;
    QPushButton*    save_button;
    QPushButton*    cancel_button;
    QPushButton*    reset_button;
};
