#ifndef OPTIONSMENU_H
#define OPTIONSMENU_H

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

#include <QColor>
#include <QDialog>
#include <QString>
#include <QApplication>
#include <QDir>

enum eGLPolicy
{
    smart = 0,
    legacy = 1,
    forceCore = 2
};

enum eMeasures
{
    metricMPS = 0,
    metricKPH = 1,
    english = 2
};

class QColorDialog;
class QPushButton;

namespace Ui {
class optionsMenu;
}

class optionsMenu : public QDialog
{
    Q_OBJECT
    
public:
    explicit optionsMenu(QWidget *parent = 0);

    QString getSpeedString();
    QString getLengthString();
    double getSpeedFactor();
    double getLengthFactor();
    void saveToOptionsFile();
    bool loadFromOptionsFile();
    void setGLVersionString(QString version);
    ~optionsMenu();


    int maxUndoChanges;
    int measures;
    int glPolicy;
    QColor rollColor[4];
    QColor normColor[4];
    QColor latColor[4];
    QColor pitchColor[4];
    QColor yawColor[4];
    QColorDialog* colorPicker;
    int shadowQuality;
    int meshQuality;
    float fov;

    bool drawGrid;
    QColor backgroundColor;
    int theme;

protected:
    void showEvent(QShowEvent* event) override;

private slots:
    void onThemeBox_currentIndexChanged(int index);
    void onRejected();

    void on_buttonBox_accepted();

    void on_measureBox_currentIndexChanged(int index);

    void on_backgroundButton_released();

    void onbackgroundColor_received();

    void on_gridBox_stateChanged(int arg1);


    void on_shadowModeBox_currentIndexChanged(int index);

    void on_fovBox_valueChanged(double arg1);

    void on_fovSlider_valueChanged(int value);

    void on_meshQualityBox_currentIndexChanged(int index);

private:
    Ui::optionsMenu *ui;

    QString optionsFile;

    bool phantomChanges;
    int themeOnOpen;

    // Every color button and the color it edits.
    struct ColorButton { QPushButton* button; QColor* color; };
    QList<ColorButton> colorButtons;
    int pickedColor;                    // index into colorButtons

    void setupColorButtons();
    void pickColor(int index);
    Q_SLOT void onColorPicked();
};

#endif // OPTIONSMENU_H
