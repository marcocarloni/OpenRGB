/*---------------------------------------------------------*\
| OpenRGBCalibrationPage.cpp                                |
|                                                           |
|   User interface for matching the colors of devices       |
|                                                           |
|   This file is part of the OpenRGB project                |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include <algorithm>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPixmap>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include "OpenRGBCalibrationPage.h"
#include "ResourceManager.h"
#include "RGBController.h"
#include "SettingsManager.h"

/*---------------------------------------------------------*\
| Test colors.  The first button shows the normal lighting  |
| and the last one a moving rainbow.                        |
\*---------------------------------------------------------*/
typedef struct
{
    const char*     name;
    RGBColor        color;
} test_color;

static const test_color test_colors[] =
{
    { QT_TRANSLATE_NOOP("OpenRGBCalibrationPage", "Normal lighting"),   ToRGBColor(  0,   0,   0) },
    { QT_TRANSLATE_NOOP("OpenRGBCalibrationPage", "White"),             ToRGBColor(255, 255, 255) },
    { QT_TRANSLATE_NOOP("OpenRGBCalibrationPage", "Pale blue"),         ToRGBColor(193, 212, 255) },
    { QT_TRANSLATE_NOOP("OpenRGBCalibrationPage", "Light blue"),        ToRGBColor( 30, 140, 240) },
    { QT_TRANSLATE_NOOP("OpenRGBCalibrationPage", "Blue"),              ToRGBColor(  0,   0, 255) },
    { QT_TRANSLATE_NOOP("OpenRGBCalibrationPage", "Violet"),            ToRGBColor(150,  40, 230) },
    { QT_TRANSLATE_NOOP("OpenRGBCalibrationPage", "Pink"),              ToRGBColor(255, 120, 190) },
    { QT_TRANSLATE_NOOP("OpenRGBCalibrationPage", "Red"),               ToRGBColor(255,   0,   0) },
    { QT_TRANSLATE_NOOP("OpenRGBCalibrationPage", "Orange"),            ToRGBColor(230, 131,  54) },
    { QT_TRANSLATE_NOOP("OpenRGBCalibrationPage", "Yellow"),            ToRGBColor(255, 210,   0) },
    { QT_TRANSLATE_NOOP("OpenRGBCalibrationPage", "Green"),             ToRGBColor(  0, 255,   0) },
    { QT_TRANSLATE_NOOP("OpenRGBCalibrationPage", "Moving rainbow"),    ToRGBColor(  0,   0,   0) },
};

/*---------------------------------------------------------*\
| Depth lowers the channels that are weaker than the        |
| strongest one, unless they are off already                |
\*---------------------------------------------------------*/
static bool DepthChangesColor(RGBColor color)
{
    int channels[3] = { (int)RGBGetRValue(color), (int)RGBGetGValue(color), (int)RGBGetBValue(color) };
    int strongest   = std::max(channels[0], std::max(channels[1], channels[2]));

    for(int channel : channels)
    {
        if((channel > 0) && (channel < strongest))
        {
            return(true);
        }
    }

    return(false);
}

static const int TEST_COLOR_COUNT   = sizeof(test_colors) / sizeof(test_colors[0]);
static const int TEST_COLOR_NORMAL  = 0;
static const int TEST_COLOR_RAINBOW = TEST_COLOR_COUNT - 1;
static const int TEST_COLOR_COLUMNS = 6;

OpenRGBCalibrationPage::OpenRGBCalibrationPage(QWidget *parent) :
    QWidget(parent)
{
    QVBoxLayout* page_layout    = new QVBoxLayout(this);

    description_label           = new QLabel();
    description_label->setWordWrap(true);
    page_layout->addWidget(description_label);

    enabled_checkbox            = new QCheckBox();
    page_layout->addWidget(enabled_checkbox);

    /*-----------------------------------------------------*\
    | Test color buttons                                    |
    \*-----------------------------------------------------*/
    test_group                  = new QGroupBox();
    test_buttons                = new QButtonGroup(this);
    QGridLayout* test_layout    = new QGridLayout(test_group);

    for(int color_idx = 0; color_idx < TEST_COLOR_COUNT; color_idx++)
    {
        QPushButton* button     = new QPushButton();

        button->setCheckable(true);

        if((color_idx != TEST_COLOR_NORMAL) && (color_idx != TEST_COLOR_RAINBOW))
        {
            RGBColor color      = test_colors[color_idx].color;
            QPixmap  pixmap(16, 16);

            pixmap.fill(QColor(RGBGetRValue(color), RGBGetGValue(color), RGBGetBValue(color)));
            button->setIcon(QIcon(pixmap));
        }

        test_buttons->addButton(button, color_idx);
        test_layout->addWidget(button, color_idx / TEST_COLOR_COLUMNS, color_idx % TEST_COLOR_COLUMNS);
    }

    test_buttons->button(TEST_COLOR_NORMAL)->setChecked(true);

    /*-----------------------------------------------------*\
    | Note for the test colors that depth does not change.  |
    | It keeps its place, so that the page does not move.   |
    \*-----------------------------------------------------*/
    depth_label                 = new QLabel();
    QSizePolicy depth_policy    = depth_label->sizePolicy();

    depth_policy.setRetainSizeWhenHidden(true);
    depth_label->setSizePolicy(depth_policy);
    depth_label->setVisible(false);
    test_layout->addWidget(depth_label, test_layout->rowCount(), 0, 1, TEST_COLOR_COLUMNS);

    page_layout->addWidget(test_group);

    /*-----------------------------------------------------*\
    | Devices                                               |
    \*-----------------------------------------------------*/
    QScrollArea* scroll_area    = new QScrollArea();
    QWidget*     scroll_widget  = new QWidget();
    QVBoxLayout* scroll_layout  = new QVBoxLayout(scroll_widget);

    no_devices_label            = new QLabel();
    devices_widget              = new QWidget();
    devices_layout              = new QVBoxLayout(devices_widget);

    devices_layout->setContentsMargins(0, 0, 0, 0);
    scroll_layout->addWidget(no_devices_label);
    scroll_layout->addWidget(devices_widget);
    scroll_layout->addStretch();
    scroll_area->setWidgetResizable(true);
    scroll_area->setWidget(scroll_widget);
    page_layout->addWidget(scroll_area, 1);

    /*-----------------------------------------------------*\
    | Buttons                                               |
    \*-----------------------------------------------------*/
    QHBoxLayout* button_layout  = new QHBoxLayout();

    reset_button                = new QPushButton();
    cancel_button               = new QPushButton();
    save_button                 = new QPushButton();

    button_layout->addWidget(reset_button);
    button_layout->addStretch();
    button_layout->addWidget(cancel_button);
    button_layout->addWidget(save_button);
    page_layout->addLayout(button_layout);

    timer                       = new QTimer(this);
    timer->setInterval(50);

    connect(enabled_checkbox,   &QCheckBox::toggled,        this, &OpenRGBCalibrationPage::OnEnabledToggled);
    connect(save_button,        &QPushButton::clicked,      this, &OpenRGBCalibrationPage::OnSaveClicked);
    connect(cancel_button,      &QPushButton::clicked,      this, &OpenRGBCalibrationPage::OnCancelClicked);
    connect(reset_button,       &QPushButton::clicked,      this, &OpenRGBCalibrationPage::OnResetClicked);
    connect(timer,              &QTimer::timeout,           this, &OpenRGBCalibrationPage::OnTimer);

    for(int color_idx = 0; color_idx < TEST_COLOR_COUNT; color_idx++)
    {
        connect(test_buttons->button(color_idx), &QAbstractButton::clicked, this, [this, color_idx]() { OnTestColorClicked(color_idx); });
    }

    UpdateText();
    SetChanged(false);
}

OpenRGBCalibrationPage::~OpenRGBCalibrationPage()
{
    ColorCalibration::get()->SetTestColor(COLOR_CALIBRATION_TEST_OFF);
}

void OpenRGBCalibrationPage::changeEvent(QEvent *event)
{
    if(event->type() == QEvent::LanguageChange)
    {
        UpdateText();
        RebuildDevices();
    }

    QWidget::changeEvent(event);
}

void OpenRGBCalibrationPage::showEvent(QShowEvent *event)
{
    /*-----------------------------------------------------*\
    | Test colors are drawn by the instance that controls   |
    | the devices                                           |
    \*-----------------------------------------------------*/
    test_group->setEnabled(!ResourceManager::get()->IsLocalClient());

    UpdateDevices();
    timer->start();

    QWidget::showEvent(event);
}

void OpenRGBCalibrationPage::hideEvent(QHideEvent *event)
{
    /*-----------------------------------------------------*\
    | Never leave a test color on when the page is not seen |
    \*-----------------------------------------------------*/
    test_buttons->button(TEST_COLOR_NORMAL)->setChecked(true);
    OnTestColorClicked(TEST_COLOR_NORMAL);
    OnTimer();
    timer->stop();

    QWidget::hideEvent(event);
}

bool OpenRGBCalibrationPage::eventFilter(QObject *object, QEvent *event)
{
    /*-----------------------------------------------------*\
    | Scrolling the page must not change the values         |
    \*-----------------------------------------------------*/
    if(event->type() == QEvent::Wheel)
    {
        event->ignore();
        return(true);
    }

    return(QWidget::eventFilter(object, event));
}

void OpenRGBCalibrationPage::UpdateDevices()
{
    /*-----------------------------------------------------*\
    | Keep changes that have not been saved yet             |
    \*-----------------------------------------------------*/
    nlohmann::json unsaved_settings;

    if(changed)
    {
        unsaved_settings = GetSettings();
    }

    std::vector<color_calibration_entry> old_entries = ColorCalibration::ParseEntries(changed ? unsaved_settings : ResourceManager::get()->GetSettingsManager()->GetSettings(COLOR_CALIBRATION_SETTINGS_KEY));
    std::vector<bool>                    old_used(old_entries.size(), false);

    entries.clear();
    entry_texts.clear();
    other_entries.clear();

    for(RGBController* controller : ResourceManager::get()->GetRGBControllers())
    {
        controller_flags flags  = controller->GetFlags();
        std::string      name   = controller->GetName();
        bool             listed = false;

        if((flags & CONTROLLER_FLAG_VIRTUAL) || ((flags & CONTROLLER_FLAG_REMOTE) && !ResourceManager::get()->IsLocalClient()))
        {
            continue;
        }

        for(const color_calibration_entry& entry : entries)
        {
            listed |= (entry.name == name);
        }

        if(listed)
        {
            continue;
        }

        color_calibration_entry entry   = { name, 100, 100, 100, 100 };
        int                     old_idx = ColorCalibration::FindEntry(old_entries, name);

        if(old_idx >= 0)
        {
            entry                       = old_entries[old_idx];
            entry.name                  = name;
            old_used[old_idx]           = true;
        }

        entries.push_back(entry);
        entry_texts.push_back(GetDeviceText(controller));
    }

    for(std::size_t old_idx = 0; old_idx < old_entries.size(); old_idx++)
    {
        if(!old_used[old_idx])
        {
            other_entries.push_back(old_entries[old_idx]);
        }
    }

    if(!changed)
    {
        QSignalBlocker blocker(enabled_checkbox);
        enabled_checkbox->setChecked(ColorCalibration::IsEnabled(ResourceManager::get()->GetSettingsManager()->GetSettings(COLOR_CALIBRATION_SETTINGS_KEY)));
    }

    RebuildDevices();
}

void OpenRGBCalibrationPage::RebuildDevices()
{
    QLayoutItem* item;

    while((item = devices_layout->takeAt(0)) != nullptr)
    {
        delete item->widget();
        delete item;
    }

    for(std::size_t entry_idx = 0; entry_idx < entries.size(); entry_idx++)
    {
        QGroupBox*   group  = new QGroupBox(entry_texts[entry_idx]);
        QGridLayout* layout = new QGridLayout(group);

        AddSlider(layout, 0, tr("Red"),   "", entry_idx, &color_calibration_entry::red,   0,  100);
        AddSlider(layout, 1, tr("Green"), "", entry_idx, &color_calibration_entry::green, 0,  100);
        AddSlider(layout, 2, tr("Blue"),  "", entry_idx, &color_calibration_entry::blue,  0,  100);
        AddSlider(layout, 3, tr("Depth"), tr("More makes washed out colors deeper. White is not changed."), entry_idx, &color_calibration_entry::depth, 40, 400);

        devices_layout->addWidget(group);
    }

    no_devices_label->setVisible(entries.empty());
    devices_widget->setEnabled(enabled_checkbox->isChecked());
}

void OpenRGBCalibrationPage::AddSlider(QGridLayout* layout, int row, const QString& text, const QString& tooltip, std::size_t entry_idx, int color_calibration_entry::* value, int minimum, int maximum)
{
    QLabel*   label     = new QLabel(text);
    QSlider*  slider    = new QSlider(Qt::Horizontal);
    QSpinBox* spin_box  = new QSpinBox();

    slider->setRange(minimum, maximum);
    slider->setValue(entries[entry_idx].*value);
    spin_box->setRange(minimum, maximum);
    spin_box->setSuffix("%");
    spin_box->setValue(entries[entry_idx].*value);

    label->setToolTip(tooltip);
    slider->setToolTip(tooltip);
    slider->installEventFilter(this);
    spin_box->installEventFilter(this);

    connect(slider,   &QSlider::valueChanged,                    spin_box, &QSpinBox::setValue);
    connect(spin_box, QOverload<int>::of(&QSpinBox::valueChanged), slider, &QSlider::setValue);
    connect(slider,   &QSlider::valueChanged,                    this, [this, entry_idx, value](int new_value)
    {
        entries[entry_idx].*value = new_value;
        SetChanged(true);
        Apply();
    });

    layout->addWidget(label,    row, 0);
    layout->addWidget(slider,   row, 1);
    layout->addWidget(spin_box, row, 2);
    layout->setColumnMinimumWidth(0, 80);
    layout->setColumnStretch(1, 1);
}

nlohmann::json OpenRGBCalibrationPage::GetSettings()
{
    nlohmann::json settings;

    settings["enabled"] = enabled_checkbox->isChecked();
    settings["devices"] = nlohmann::json::array();

    /*-----------------------------------------------------*\
    | Devices that are present are listed even with the     |
    | default values, so that no other entry matches them   |
    \*-----------------------------------------------------*/
    for(const std::vector<color_calibration_entry>* list : { &entries, &other_entries })
    {
        for(const color_calibration_entry& entry : *list)
        {
            nlohmann::json entry_json;

            entry_json["name"]  = entry.name;
            entry_json["red"]   = entry.red;
            entry_json["green"] = entry.green;
            entry_json["blue"]  = entry.blue;
            entry_json["depth"] = entry.depth;

            settings["devices"].push_back(entry_json);
        }
    }

    return(settings);
}

/*---------------------------------------------------------*\
| Use the values of the page without saving them            |
\*---------------------------------------------------------*/
void OpenRGBCalibrationPage::Apply()
{
    if(!ResourceManager::get()->IsLocalClient())
    {
        ColorCalibration::get()->Configure(GetSettings());
        refresh_leds = true;
    }
}

void OpenRGBCalibrationPage::SetChanged(bool new_changed)
{
    changed = new_changed;
    save_button->setEnabled(changed);
    cancel_button->setEnabled(changed);
}

void OpenRGBCalibrationPage::OnEnabledToggled(bool checked)
{
    devices_widget->setEnabled(checked);
    SetChanged(true);
    Apply();
}

void OpenRGBCalibrationPage::OnTestColorClicked(int id)
{
    if(id == TEST_COLOR_NORMAL)
    {
        ColorCalibration::get()->SetTestColor(COLOR_CALIBRATION_TEST_OFF);
    }
    else if(id == TEST_COLOR_RAINBOW)
    {
        ColorCalibration::get()->SetTestColor(COLOR_CALIBRATION_TEST_RAINBOW);
    }
    else
    {
        ColorCalibration::get()->SetTestColor(COLOR_CALIBRATION_TEST_COLOR, test_colors[id].color);
    }

    depth_label->setVisible((id != TEST_COLOR_NORMAL) && (id != TEST_COLOR_RAINBOW) && !DepthChangesColor(test_colors[id].color));

    refresh_leds = true;
}

void OpenRGBCalibrationPage::OnSaveClicked()
{
    ResourceManager::get()->GetSettingsManager()->SetSettings(COLOR_CALIBRATION_SETTINGS_KEY, GetSettings());
    ResourceManager::get()->GetSettingsManager()->SaveSettings();

    SetChanged(false);
    refresh_leds = true;
}

void OpenRGBCalibrationPage::OnCancelClicked()
{
    SetChanged(false);
    UpdateDevices();
    Apply();
}

void OpenRGBCalibrationPage::OnResetClicked()
{
    for(color_calibration_entry& entry : entries)
    {
        entry.red   = 100;
        entry.green = 100;
        entry.blue  = 100;
        entry.depth = 100;
    }

    SetChanged(true);
    RebuildDevices();
    Apply();
}

void OpenRGBCalibrationPage::OnTimer()
{
    timer_ticks++;

    /*-----------------------------------------------------*\
    | The rainbow moves, and a fixed test color is sent     |
    | twice a second for devices that need to be refreshed  |
    \*-----------------------------------------------------*/
    int test_id = test_buttons->checkedId();

    if(refresh_leds || (test_id == TEST_COLOR_RAINBOW) || ((test_id != TEST_COLOR_NORMAL) && (timer_ticks % 10 == 0)))
    {
        refresh_leds = false;
        RefreshLEDs();
    }
}

/*---------------------------------------------------------*\
| Name of a device as shown to the user, followed by the    |
| names given to its zones, if any                          |
\*---------------------------------------------------------*/
QString OpenRGBCalibrationPage::GetDeviceText(RGBController* controller)
{
    QString     text = QString::fromStdString(controller->GetDisplayName());
    QStringList zone_names;

    for(std::size_t zone_idx = 0; zone_idx < controller->GetZoneCount(); zone_idx++)
    {
        if((controller->GetZoneFlags((unsigned int)zone_idx) & ZONE_FLAG_MANUALLY_CONFIGURED_NAME) && (controller->GetZoneLEDsCount((unsigned int)zone_idx) > 0))
        {
            zone_names.append(QString::fromStdString(controller->GetZoneDisplayName((unsigned int)zone_idx)));
        }
    }

    if(!zone_names.isEmpty())
    {
        text += " (" + zone_names.join(", ") + ")";
    }

    /*-----------------------------------------------------*\
    | A single & would be shown as a shortcut               |
    \*-----------------------------------------------------*/
    return(text.replace("&", "&&"));
}

void OpenRGBCalibrationPage::RefreshLEDs()
{
    /*-----------------------------------------------------*\
    | Devices may be removed while detection is running     |
    \*-----------------------------------------------------*/
    if(ResourceManager::get()->GetDetectionPercent() < 100)
    {
        return;
    }

    for(RGBController* controller : ResourceManager::get()->GetRGBControllers())
    {
        /*-------------------------------------------------*\
        | Leave devices alone that run a mode of their own  |
        \*-------------------------------------------------*/
        int active_mode = controller->GetActiveMode();

        if((controller->GetFlags() & (CONTROLLER_FLAG_VIRTUAL | CONTROLLER_FLAG_REMOTE))
        || (active_mode < 0) || (controller->GetModeColorMode(active_mode) != MODE_COLORS_PER_LED))
        {
            continue;
        }

        controller->UpdateLEDs();
    }
}

void OpenRGBCalibrationPage::UpdateText()
{
    description_label->setText(tr("LEDs of different brands show the same color differently. Pick a test color and move the sliders until the devices look alike. Try white first, then a few vivid colors. The calibration is used for every color sent to the LEDs, but not for modes that run on the device itself."));
    enabled_checkbox->setText(tr("Enable Color Calibration"));
    test_group->setTitle(tr("Test color"));
    depth_label->setText(tr("Depth has no effect on this color. To set it, use a mixed color such as pale blue, pink or orange."));
    no_devices_label->setText(tr("No devices found."));
    save_button->setText(tr("Save"));
    cancel_button->setText(tr("Cancel"));
    reset_button->setText(tr("Reset"));

    for(int color_idx = 0; color_idx < TEST_COLOR_COUNT; color_idx++)
    {
        test_buttons->button(color_idx)->setText(tr(test_colors[color_idx].name));
    }
}
