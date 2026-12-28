/*---------------------------------------------------------*\
| OpenRGBStartupColorPage.cpp                               |
|                                                           |
|   User interface for storing a color in the devices       |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <algorithm>
#include <QApplication>
#include <QColorDialog>
#include <QEvent>
#include <QHBoxLayout>
#include <QPixmap>
#include <QScrollArea>
#include <QVBoxLayout>
#include "ColorCalibration.h"
#include "OpenRGBCalibrationPage.h"
#include "OpenRGBStartupColorPage.h"
#include "ResourceManager.h"
#include "RGBController.h"
#include "SettingsManager.h"

#define STARTUP_COLOR_SETTINGS_KEY  "StartupColor"

static RGBColor ToRGB(const QColor& color)
{
    return(ToRGBColor(color.red(), color.green(), color.blue()));
}

OpenRGBStartupColorPage::OpenRGBStartupColorPage(QWidget *parent) :
    QWidget(parent)
{
    QVBoxLayout* page_layout    = new QVBoxLayout(this);

    description_label           = new QLabel();
    description_label->setWordWrap(true);
    page_layout->addWidget(description_label);

    /*-----------------------------------------------------*\
    | Color                                                 |
    \*-----------------------------------------------------*/
    QHBoxLayout* color_layout   = new QHBoxLayout();

    color_label                 = new QLabel();
    color_button                = new QPushButton();
    preview_checkbox            = new QCheckBox();

    color_layout->addWidget(color_label);
    color_layout->addWidget(color_button);
    color_layout->addSpacing(20);
    color_layout->addWidget(preview_checkbox);
    color_layout->addStretch();
    page_layout->addLayout(color_layout);

    /*-----------------------------------------------------*\
    | Devices                                               |
    \*-----------------------------------------------------*/
    QScrollArea* scroll_area    = new QScrollArea();
    QWidget*     scroll_widget  = new QWidget();
    QVBoxLayout* scroll_layout  = new QVBoxLayout(scroll_widget);

    devices_widget              = new QWidget();
    devices_layout              = new QGridLayout(devices_widget);
    other_devices_label         = new QLabel();

    devices_layout->setContentsMargins(0, 0, 0, 0);
    devices_layout->setHorizontalSpacing(30);
    devices_layout->setColumnStretch(1, 1);
    other_devices_label->setWordWrap(true);
    scroll_layout->addWidget(devices_widget);
    scroll_layout->addSpacing(10);
    scroll_layout->addWidget(other_devices_label);
    scroll_layout->addStretch();
    scroll_area->setWidgetResizable(true);
    scroll_area->setWidget(scroll_widget);
    page_layout->addWidget(scroll_area, 1);

    /*-----------------------------------------------------*\
    | Buttons                                               |
    \*-----------------------------------------------------*/
    QHBoxLayout* button_layout  = new QHBoxLayout();

    save_button                 = new QPushButton();

    button_layout->addStretch();
    button_layout->addWidget(save_button);
    page_layout->addLayout(button_layout);

    /*-----------------------------------------------------*\
    | The preview is sent again now and then, for devices   |
    | that need to be refreshed                             |
    \*-----------------------------------------------------*/
    timer                       = new QTimer(this);
    timer->setInterval(500);

    connect(color_button,       &QPushButton::clicked,  this, &OpenRGBStartupColorPage::OnColorClicked);
    connect(preview_checkbox,   &QCheckBox::toggled,    this, &OpenRGBStartupColorPage::OnPreviewToggled);
    connect(save_button,        &QPushButton::clicked,  this, &OpenRGBStartupColorPage::OnSaveClicked);
    connect(timer,              &QTimer::timeout,       this, &OpenRGBCalibrationPage::RefreshLEDs);

    /*-----------------------------------------------------*\
    | Start with the color that was stored last             |
    \*-----------------------------------------------------*/
    nlohmann::json settings = ResourceManager::get()->GetSettingsManager()->GetSettings(STARTUP_COLOR_SETTINGS_KEY);
    QColor         last_color;

    if(settings.is_object() && settings.contains("color") && settings["color"].is_string())
    {
        last_color = QColor(QString::fromStdString(settings["color"].get<std::string>()));
    }

    SetColor(last_color.isValid() ? last_color : QColor(255, 255, 255));
    UpdateText();
    UpdateSaveButton();
}

OpenRGBStartupColorPage::~OpenRGBStartupColorPage()
{
    if(preview_checkbox->isChecked())
    {
        ColorCalibration::get()->SetTestColor(COLOR_CALIBRATION_TEST_OFF);
    }
}

void OpenRGBStartupColorPage::changeEvent(QEvent *event)
{
    if(event->type() == QEvent::LanguageChange)
    {
        UpdateText();
        UpdateStatus();
    }

    QWidget::changeEvent(event);
}

void OpenRGBStartupColorPage::showEvent(QShowEvent *event)
{
    /*-----------------------------------------------------*\
    | The preview is drawn by the instance that controls    |
    | the devices                                           |
    \*-----------------------------------------------------*/
    preview_checkbox->setEnabled(!ResourceManager::get()->IsLocalClient());

    UpdateDevices();

    QWidget::showEvent(event);
}

void OpenRGBStartupColorPage::hideEvent(QHideEvent *event)
{
    /*-----------------------------------------------------*\
    | Never leave the preview on when the page is not seen  |
    \*-----------------------------------------------------*/
    preview_checkbox->setChecked(false);

    QWidget::hideEvent(event);
}

void OpenRGBStartupColorPage::UpdateDevices()
{
    std::vector<startup_color_device> old_devices = devices;

    devices.clear();
    other_devices.clear();

    QLayoutItem* item;

    while((item = devices_layout->takeAt(0)) != nullptr)
    {
        delete item->widget();
        delete item;
    }

    for(RGBController* controller : ResourceManager::get()->GetRGBControllers())
    {
        if(controller->GetFlags() & CONTROLLER_FLAG_VIRTUAL)
        {
            continue;
        }

        if(!controller->SupportsStartupColor())
        {
            other_devices.push_back(controller->GetDisplayName());
            continue;
        }

        startup_color_device device = { controller->GetName(), controller->GetLocation(), true, STATUS_NONE, nullptr, nullptr };

        for(const startup_color_device& old_device : old_devices)
        {
            if((old_device.name == device.name) && (old_device.location == device.location))
            {
                device.checked  = old_device.checked;
                device.status   = old_device.status;
            }
        }

        std::size_t device_idx  = devices.size();

        device.checkbox         = new QCheckBox(OpenRGBCalibrationPage::GetDeviceText(controller));
        device.status_label     = new QLabel();
        device.checkbox->setToolTip(QString::fromStdString(device.location));
        device.checkbox->setChecked(device.checked);

        connect(device.checkbox, &QCheckBox::toggled, this, [this, device_idx](bool checked)
        {
            devices[device_idx].checked = checked;
            UpdateSaveButton();
        });

        devices_layout->addWidget(device.checkbox,      (int)device_idx, 0);
        devices_layout->addWidget(device.status_label,  (int)device_idx, 1);
        devices.push_back(device);
    }

    UpdateStatus();
    UpdateSaveButton();
}

void OpenRGBStartupColorPage::SetColor(const QColor& new_color)
{
    QPixmap pixmap(48, 16);

    color = new_color;
    pixmap.fill(color);
    color_button->setIconSize(pixmap.size());
    color_button->setIcon(QIcon(pixmap));
    color_button->setText(color.name().toUpper());
}

void OpenRGBStartupColorPage::UpdatePreview()
{
    if(preview_checkbox->isChecked())
    {
        ColorCalibration::get()->SetTestColor(COLOR_CALIBRATION_TEST_COLOR, ToRGB(color));
        timer->start();
    }
    else
    {
        ColorCalibration::get()->SetTestColor(COLOR_CALIBRATION_TEST_OFF);
        timer->stop();
    }

    OpenRGBCalibrationPage::RefreshLEDs();
}

void OpenRGBStartupColorPage::UpdateSaveButton()
{
    save_button->setEnabled(std::any_of(devices.begin(), devices.end(), [](const startup_color_device& device) { return(device.checked); }));
}

void OpenRGBStartupColorPage::UpdateStatus()
{
    for(startup_color_device& device : devices)
    {
        switch(device.status)
        {
            case STATUS_SAVED:
                device.status_label->setText(tr("Saved"));
                break;

            case STATUS_FAILED:
                device.status_label->setText(tr("Not saved. If the device is asleep, wake it up and try again."));
                break;

            default:
                device.status_label->setText("");
                break;
        }
    }

    QStringList names;

    for(const std::string& name : other_devices)
    {
        names.append(QString::fromStdString(name));
    }

    names.removeDuplicates();

    if(devices.empty() && names.isEmpty())
    {
        other_devices_label->setText(tr("No devices found."));
    }
    else
    {
        other_devices_label->setText(tr("Not available for: %1").arg(names.join(", ")));
    }

    other_devices_label->setVisible(devices.empty() || !names.isEmpty());
}

void OpenRGBStartupColorPage::OnColorClicked()
{
    QColor       old_color = color;
    QColorDialog dialog(color, this);

    /*-----------------------------------------------------*\
    | The preview follows the color while it is chosen      |
    \*-----------------------------------------------------*/
    connect(&dialog, &QColorDialog::currentColorChanged, this, [this](const QColor& new_color)
    {
        SetColor(new_color);

        if(preview_checkbox->isChecked())
        {
            UpdatePreview();
        }
    });

    bool accepted = (dialog.exec() == QDialog::Accepted);

    SetColor(accepted ? dialog.selectedColor() : old_color);

    if(accepted && (color != old_color))
    {
        for(startup_color_device& device : devices)
        {
            device.status = STATUS_NONE;
        }

        UpdateStatus();
    }

    if(preview_checkbox->isChecked())
    {
        UpdatePreview();
    }
}

void OpenRGBStartupColorPage::OnPreviewToggled(bool /*checked*/)
{
    UpdatePreview();
}

void OpenRGBStartupColorPage::OnSaveClicked()
{
    /*-----------------------------------------------------*\
    | Devices may be removed while detection is running     |
    \*-----------------------------------------------------*/
    if(ResourceManager::get()->GetDetectionPercent() < 100)
    {
        return;
    }

    save_button->setEnabled(false);
    QApplication::setOverrideCursor(Qt::WaitCursor);

    for(RGBController* controller : ResourceManager::get()->GetRGBControllers())
    {
        std::string name        = controller->GetName();
        std::string location    = controller->GetLocation();

        for(startup_color_device& device : devices)
        {
            if(device.checked && (device.name == name) && (device.location == location) && controller->SupportsStartupColor())
            {
                device.status = controller->SaveStartupColor(ToRGB(color)) ? STATUS_SAVED : STATUS_FAILED;
                break;
            }
        }
    }

    QApplication::restoreOverrideCursor();

    nlohmann::json settings;

    settings["color"] = color.name().toStdString();
    ResourceManager::get()->GetSettingsManager()->SetSettings(STARTUP_COLOR_SETTINGS_KEY, settings);
    ResourceManager::get()->GetSettingsManager()->SaveSettings();

    UpdateStatus();
    UpdateSaveButton();
}

void OpenRGBStartupColorPage::UpdateText()
{
    description_label->setText(tr("The color that the devices show by themselves, from power-on until OpenRGB starts and after it is closed. It is written to the memory of the devices only when you press the button. The color calibration is applied to it."));
    color_label->setText(tr("Color:"));
    preview_checkbox->setText(tr("Show it on the LEDs now"));
    save_button->setText(tr("Save to the devices"));
}
