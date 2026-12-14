/*
#    FVD++, an advanced coaster design tool for NoLimits
#    Copyright (C) 2012-2015, Stephan "Lenny" Alt <alt.stephan@web.de>
#
#    This program is free software: you can redistribute it and/or modify
#    it under the terms of the GNU General Public License as published by
#    the Free Software Foundation, either version 3 of the License, or
#    (at your option) any later version.
#
#    This program is distributed in the hope that it will be useful,
#    but WITHOUT ANY WARRANTY; without even the implied warranty of
#    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#    GNU General Public License for more details.
#
#    You should have received a copy of the GNU General Public License
#    along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

#include "optionsmenu.h"
#include "ui_optionsmenu.h"
#include "qcolordialog.h"
#include <fstream>
#include "undohandler.h"
#include "osx/common.h"
#include "glviewwidget.h"
#include "mainwindow.h"
#include "trackmesh.h"
#include "theme.h"
#include <QComboBox>
#include <QPushButton>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

extern MainWindow* gloParent;
extern glViewWidget* glView;

namespace
{
// Graph colors by function: line and fill, then the same for the selected
// transition. Mid tones that can be read on dark and light themes.
const QRgb defaultGraphColors[5][2] = {
    { 0xffe05252, 0xffff8a80 },     // roll
    { 0xff4c8dff, 0xff8ab4ff },     // normal force
    { 0xff35b06b, 0xff6fe3a0 },     // lateral force
    { 0xff1fb0bd, 0xff5ee6f2 },     // pitch
    { 0xffd39a1e, 0xffffcf5c }      // yaw
};
// What versions before the modern GUI wrote on their first start.
const QRgb oldGraphColors[5][2] = {
    { 0xff780000, 0xffff0000 }, { 0xff000078, 0xff0000ff }, { 0xff007800, 0xff00ff00 },
    { 0xff007878, 0xff00ffff }, { 0xff787800, 0xffffff00 }
};

void setGraphColors(QColor* colors, const QRgb (&defaults)[2])
{
    for(int i = 0; i < 4; ++i) {
        colors[i] = QColor(defaults[i/2]);
        if(i % 2) colors[i].setAlpha(25);
    }
}

bool hasGraphColors(const QColor* colors, const QRgb (&defaults)[2])
{
    QColor expected[4];
    setGraphColors(expected, defaults);
    for(int i = 0; i < 4; ++i) {
        if(colors[i].rgba() != expected[i].rgba()) return false;
    }
    return true;
}
}

optionsMenu::optionsMenu(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::optionsMenu)
{
    maxUndoChanges = 50000;
    phantomChanges = false;
    theme = Theme::Default;  // older options files have no theme entry

    QColor* const graphColors[5] = { rollColor, normColor, latColor, pitchColor, yawColor };

    // Per-user settings: the program folder is read-only once installed.
    // Older versions kept options.cfg next to the executable; take that over once.
    {
        const QString configDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        QDir().mkpath(configDir);
        optionsFile = configDir + "/options.cfg";
        const QString legacyFile = common::getResource("options.cfg", true);
        if(!QFileInfo::exists(optionsFile) && QFileInfo::exists(legacyFile)) {
            QFile::copy(legacyFile, optionsFile);
        }
    }

    if(!QFileInfo(QString(optionsFile)).exists() || !loadFromOptionsFile()) {
        measures = 0;
        drawGrid = true;
        backgroundColor = QColor(80, 140, 160);
#ifndef Q_OS_MAC // on Win / Unix
        glPolicy = 0;   // unused, kept for the options file format
#endif
#ifdef Q_OS_MAC
        glPolicy = 1;
#endif
        meshQuality = 1;
        shadowQuality = 1;
        fov = 90.0;
        for(int i = 0; i < 5; ++i) setGraphColors(graphColors[i], defaultGraphColors[i]);
        saveToOptionsFile();
    }
    // The old defaults are hardly visible on a dark theme. Colors that were
    // chosen by the user stay.
    for(int i = 0; i < 5; ++i) {
        if(hasGraphColors(graphColors[i], oldGraphColors[i])) setGraphColors(graphColors[i], defaultGraphColors[i]);
    }

    // Before any widget exists, so that all of them are set up for the style.
    Theme::apply(theme);

    ui->setupUi(this);

    ui->themeBox->addItems(Theme::names());
    ui->themeBox->setCurrentIndex(theme);
    themeOnOpen = theme;
    connect(ui->themeBox, &QComboBox::currentIndexChanged, this, &optionsMenu::onThemeBox_currentIndexChanged);
    connect(this, &QDialog::rejected, this, &optionsMenu::onRejected);

    ui->gridBox->setChecked(drawGrid);

    colorPicker = new QColorDialog(this);
    setupColorButtons();

    phantomChanges = true;
    ui->fovBox->setValue(fov);
    ui->fovSlider->setValue(fov*10);
    ui->shadowModeBox->setCurrentIndex(shadowQuality);
    ui->meshQualityBox->setCurrentIndex(meshQuality);
    phantomChanges = false;
    this->ui->measureBox->setCurrentIndex(measures);
}

optionsMenu::~optionsMenu()
{
    delete ui;
}

QString optionsMenu::getSpeedString()
{
    switch(measures) {
    case 0:
        return QString("m/s");
        break;
    case 1:
        return QString("km/h");
        break;
    case 2:
        return QString("mph");
        break;
    default:
        return QString("error");
        break;
    }
}

QString optionsMenu::getLengthString()
{
    switch(measures) {
    case 0:
        return QString("m");
        break;
    case 1:
        return QString("m");
        break;
    case 2:
        return QString("ft");
        break;
    default:
        return QString("error");
        break;
    }
}

double optionsMenu::getSpeedFactor()
{
    switch(measures) {
    case 0:
        return 1.0;
        break;
    case 1:
        return 3.6;
        break;
    case 2:
        return 2.2369356;
        break;
    default:
        return 0.0;
        break;
    }
}

double optionsMenu::getLengthFactor()
{
    switch(measures) {
    case 0:
        return 1.0;
        break;
    case 1:
        return 1.0;
        break;
    case 2:
        return 1/0.3048;
        break;
    default:
        return 0.0;
        break;
    }
}

void optionsMenu::setupColorButtons()
{
    colorButtons = {
        { ui->rollColor0, &rollColor[0] }, { ui->rollColor1, &rollColor[1] },
        { ui->rollColor2, &rollColor[2] }, { ui->rollColor3, &rollColor[3] },
        { ui->normColor0, &normColor[0] }, { ui->normColor1, &normColor[1] },
        { ui->normColor2, &normColor[2] }, { ui->normColor3, &normColor[3] },
        { ui->latColor0, &latColor[0] }, { ui->latColor1, &latColor[1] },
        { ui->latColor2, &latColor[2] }, { ui->latColor3, &latColor[3] },
        { ui->pitchColor0, &pitchColor[0] }, { ui->pitchColor1, &pitchColor[1] },
        { ui->pitchColor2, &pitchColor[2] }, { ui->pitchColor3, &pitchColor[3] },
        { ui->yawColor0, &yawColor[0] }, { ui->yawColor1, &yawColor[1] },
        { ui->yawColor2, &yawColor[2] }, { ui->yawColor3, &yawColor[3] }
    };
    pickedColor = -1;
    for(int i = 0; i < colorButtons.size(); ++i) {
        Theme::setSwatch(colorButtons[i].button, *colorButtons[i].color);
        connect(colorButtons[i].button, &QPushButton::clicked, this, [this, i]() { pickColor(i); });
    }
    Theme::setSwatch(ui->backgroundButton, backgroundColor);
}

void optionsMenu::pickColor(int index)
{
    pickedColor = index;
    colorPicker->setOption(QColorDialog::ShowAlphaChannel, true);
    colorPicker->setCurrentColor(*colorButtons[index].color);
    colorPicker->open(this, SLOT(onColorPicked()));
}

void optionsMenu::onColorPicked()
{
    const ColorButton& picked = colorButtons[pickedColor];
    *picked.color = colorPicker->selectedColor();
    Theme::setSwatch(picked.button, *picked.color);
}

void optionsMenu::on_buttonBox_accepted()
{
    saveToOptionsFile();
    gloParent->updateInfoPanel();
}

void optionsMenu::saveToOptionsFile()   // Ercan: Config file Erstellung hier
{
    std::fstream fout(optionsFile.toLocal8Bit().data(), std::ios::out);
    fout << "FVD Options File\ndelete to reset\n\n";
    fout << "Measures " << measures << "\n";
    fout << "DrawGrid " << drawGrid << "\n";
    fout << "backgroundColor " << backgroundColor.red() << " " << backgroundColor.green() << " " << backgroundColor.blue() << "\n";
    fout << "glPolicy " << glPolicy << "\n";
    fout << "fov " << fov << "\n";
    fout << "shadowQuality " << shadowQuality << "\n";
    fout << "meshQuality " << meshQuality << "\n";
    fout << "nSelRollLine " << rollColor[0].red() << " " << rollColor[0].green() << " " << rollColor[0].blue() << " " << rollColor[0].alpha() << "\n";
    fout << "nSelRollBack " << rollColor[1].red() << " " << rollColor[1].green() << " " << rollColor[1].blue() << " " << rollColor[1].alpha() << "\n";
    fout << "selRollLine " << rollColor[2].red() << " " << rollColor[2].green() << " " << rollColor[2].blue() << " " << rollColor[2].alpha() << "\n";
    fout << "selRollBack " << rollColor[3].red() << " " << rollColor[3].green() << " " << rollColor[3].blue() << " " << rollColor[3].alpha() << "\n";

    fout << "nSelNormLine " << normColor[0].red() << " " << normColor[0].green() << " " << normColor[0].blue() << " " << normColor[0].alpha() << "\n";
    fout << "nSelNormBack " << normColor[1].red() << " " << normColor[1].green() << " " << normColor[1].blue() << " " << normColor[1].alpha() << "\n";
    fout << "selNormLine " << normColor[2].red() << " " << normColor[2].green() << " " << normColor[2].blue() << " " << normColor[2].alpha() << "\n";
    fout << "selNormBack " << normColor[3].red() << " " << normColor[3].green() << " " << normColor[3].blue() << " " << normColor[3].alpha() << "\n";

    fout << "nSelLatLine " << latColor[0].red() << " " << latColor[0].green() << " " << latColor[0].blue() << " " << latColor[0].alpha() << "\n";
    fout << "nSelLatBack " << latColor[1].red() << " " << latColor[1].green() << " " << latColor[1].blue() << " " << latColor[1].alpha() << "\n";
    fout << "selLatLine " << latColor[2].red() << " " << latColor[2].green() << " " << latColor[2].blue() << " " << latColor[2].alpha() << "\n";
    fout << "selLatBack " << latColor[3].red() << " " << latColor[3].green() << " " << latColor[3].blue() << " " << latColor[3].alpha() << "\n";

    fout << "nSelPitchLine " << pitchColor[0].red() << " " << pitchColor[0].green() << " " << pitchColor[0].blue() << " " << pitchColor[0].alpha() << "\n";
    fout << "nSelPitchBack " << pitchColor[1].red() << " " << pitchColor[1].green() << " " << pitchColor[1].blue() << " " << pitchColor[1].alpha() << "\n";
    fout << "selPitchLine " << pitchColor[2].red() << " " << pitchColor[2].green() << " " << pitchColor[2].blue() << " " << pitchColor[2].alpha() << "\n";
    fout << "selPitchBack " << pitchColor[3].red() << " " << pitchColor[3].green() << " " << pitchColor[3].blue() << " " << pitchColor[3].alpha() << "\n";

    fout << "nSelYawLine " << yawColor[0].red() << " " << yawColor[0].green() << " " << yawColor[0].blue() << " " << yawColor[0].alpha() << "\n";
    fout << "nSelYawBack " << yawColor[1].red() << " " << yawColor[1].green() << " " << yawColor[1].blue() << " " << yawColor[1].alpha() << "\n";
    fout << "selYawLine " << yawColor[2].red() << " " << yawColor[2].green() << " " << yawColor[2].blue() << " " << yawColor[2].alpha() << "\n";
    fout << "selYawBack " << yawColor[3].red() << " " << yawColor[3].green() << " " << yawColor[3].blue() << " " << yawColor[3].alpha() << "\n";

    fout << "theme " << Theme::key(theme).toStdString() << "\n";

    fout.close();
}

bool optionsMenu::loadFromOptionsFile()   // Ercan: Config file Auslesen hier
{
    std::fstream fin(optionsFile.toLocal8Bit().data(), std::ios::in);
    bool ok;
    char input[100];
    for(int i = 0; i < 7; ++i)
    {
        fin >> input;
    }
    /*do {
        fin >> input;
    } while(QString(input) != QString("Measures"));*/
    fin >> input;
    measures = QString(input).toInt(&ok);
    if(!ok) return false;
    fin >> input;
    fin >> input;
    drawGrid = QString(input).toInt(&ok);
    if(!ok) return false;
    fin >> input;
    fin >> input;
    backgroundColor.setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    backgroundColor.setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    backgroundColor.setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    fin >> input;
    glPolicy = QString(input).toInt(&ok);
    if(!ok) return false;
    fin >> input;
    fin >> input;
    fov = QString(input).toFloat(&ok);
    if(!ok) return false;
    fin >> input;
    fin >> input;
    shadowQuality = QString(input).toInt(&ok);
    if(!ok) return false;
    fin >> input;
    fin >> input;
    meshQuality = QString(input).toInt(&ok);
    if(!ok) return false;
    fin >> input;
    fin >> input;
    rollColor[0].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    rollColor[0].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    rollColor[0].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    rollColor[0].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    rollColor[1].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    rollColor[1].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    rollColor[1].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    rollColor[1].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    rollColor[2].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    rollColor[2].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    rollColor[2].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    rollColor[2].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    rollColor[3].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    rollColor[3].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    rollColor[3].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    rollColor[3].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    normColor[0].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    normColor[0].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    normColor[0].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    normColor[0].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    normColor[1].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    normColor[1].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    normColor[1].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    normColor[1].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    normColor[2].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    normColor[2].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    normColor[2].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    normColor[2].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    normColor[3].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    normColor[3].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    normColor[3].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    normColor[3].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    latColor[0].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    latColor[0].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    latColor[0].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    latColor[0].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    latColor[1].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    latColor[1].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    latColor[1].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    latColor[1].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    latColor[2].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    latColor[2].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    latColor[2].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    latColor[2].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    latColor[3].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    latColor[3].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    latColor[3].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    latColor[3].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    pitchColor[0].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    pitchColor[0].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    pitchColor[0].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    pitchColor[0].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    pitchColor[1].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    pitchColor[1].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    pitchColor[1].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    pitchColor[1].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    pitchColor[2].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    pitchColor[2].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    pitchColor[2].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    pitchColor[2].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    pitchColor[3].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    pitchColor[3].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    pitchColor[3].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    pitchColor[3].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    yawColor[0].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    yawColor[0].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    yawColor[0].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    yawColor[0].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    yawColor[1].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    yawColor[1].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    yawColor[1].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    yawColor[1].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    yawColor[2].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    yawColor[2].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    yawColor[2].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    yawColor[2].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    fin >> input;
    fin >> input;
    yawColor[3].setRed(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    yawColor[3].setGreen(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    yawColor[3].setBlue(QString(input).toInt(&ok));
    if(!ok) return false;
    fin >> input;
    yawColor[3].setAlpha(QString(input).toInt(&ok));
    if(!ok) return false;

    // Optional entries added later; missing ones keep their defaults.
    if((fin >> input) && QString(input) == "theme" && (fin >> input))
    {
        theme = Theme::fromKey(QString(input));
    }

    fin.close();
    return true;
}

void optionsMenu::showEvent(QShowEvent* event)
{
    themeOnOpen = theme;
    QDialog::showEvent(event);
}

void optionsMenu::onThemeBox_currentIndexChanged(int index)
{
    theme = index;
    Theme::apply(theme);    // live preview; saved on OK, reverted on Cancel
}

void optionsMenu::onRejected()
{
    if(theme == themeOnOpen) return;
    theme = themeOnOpen;
    ui->themeBox->setCurrentIndex(theme);
}

void optionsMenu::on_measureBox_currentIndexChanged(int index)
{
    measures = index;
}

void optionsMenu::setGLVersionString(QString version)
{
    this->ui->glInfoLabel->setText(QString("Graphics device: ").append(version));
}

void optionsMenu::on_backgroundButton_released()
{
    colorPicker->setOption(QColorDialog::ShowAlphaChannel, false);
    colorPicker->setCurrentColor(backgroundColor);
    colorPicker->open(this, SLOT(onbackgroundColor_received()));
}

void optionsMenu::onbackgroundColor_received()
{
    glView->setBackgroundColor(colorPicker->selectedColor());
    backgroundColor = colorPicker->selectedColor();
    Theme::setSwatch(ui->backgroundButton, backgroundColor);
}

void optionsMenu::on_gridBox_stateChanged(int arg1)
{
    drawGrid = arg1;
}

void optionsMenu::on_shadowModeBox_currentIndexChanged(int index)
{
    shadowQuality = index;
}

void optionsMenu::on_fovBox_valueChanged(double arg1)
{
    phantomChanges = true;
    fov = arg1;
    ui->fovSlider->setValue(arg1*10);
    phantomChanges = false;
}

void optionsMenu::on_fovSlider_valueChanged(int value)
{
    phantomChanges = true;
    fov = value/10.f;
    ui->fovBox->setValue(fov);
    phantomChanges = false;
}

void optionsMenu::on_meshQualityBox_currentIndexChanged(int index)
{
    meshQuality = index;
    if(gloParent->project == NULL) return;
    QList<trackHandler*> TL = gloParent->getTrackList();
    for(int i = 0; i < TL.size(); ++i)
    {
        TL[i]->mMesh->buildMeshes(0);
    }
}
