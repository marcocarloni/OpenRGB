/*---------------------------------------------------------*\
| OpenRGBStartupColorPage.h                                 |
|                                                           |
|   User interface for storing a color in the devices       |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <string>
#include <vector>
#include <QCheckBox>
#include <QColor>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QWidget>

class OpenRGBStartupColorPage : public QWidget
{
    Q_OBJECT

public:
    explicit OpenRGBStartupColorPage(QWidget *parent = nullptr);
    ~OpenRGBStartupColorPage();

    void UpdateDevices();

protected:
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private slots:
    void OnColorClicked();
    void OnPreviewToggled(bool checked);
    void OnSaveClicked();

private:
    enum
    {
        STATUS_NONE,
        STATUS_SAVED,
        STATUS_FAILED,
    };

    typedef struct
    {
        std::string     name;
        std::string     location;
        bool            checked;
        int             status;
        QCheckBox*      checkbox;
        QLabel*         status_label;
    } startup_color_device;

    void SetColor(const QColor& new_color);
    void UpdatePreview();
    void UpdateSaveButton();
    void UpdateStatus();
    void UpdateText();

    std::vector<startup_color_device>   devices;
    std::vector<std::string>            other_devices;
    QColor                              color;

    QTimer*         timer;
    QLabel*         description_label;
    QLabel*         color_label;
    QPushButton*    color_button;
    QCheckBox*      preview_checkbox;
    QWidget*        devices_widget;
    QGridLayout*    devices_layout;
    QLabel*         other_devices_label;
    QPushButton*    save_button;
};
