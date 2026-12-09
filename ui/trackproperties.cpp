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

#include "track.h"
#include "mainwindow.h"
#include "projectwidget.h"
#include "trackhandler.h"
#include "undoaction.h"
#include "undohandler.h"
#include "trackmesh.h"

#include "trackproperties.h"
#include "ui_trackproperties.h"
#include "trackstyle.h"
#include <QColorDialog>
#include <QComboBox>
#include <QLabel>
#include <QStandardItemModel>


extern MainWindow* gloParent;

namespace {
// A non-selectable group heading inside a combo box.
void addHeading(QComboBox* box, const QString& text)
{
    box->addItem(text);
    QStandardItemModel* model = qobject_cast<QStandardItemModel*>(box->model());
    QStandardItem* item = model->item(box->count()-1);
    item->setFlags(item->flags() & ~(Qt::ItemIsSelectable | Qt::ItemIsEnabled));
    QFont font = item->font();
    font.setBold(true);
    item->setFont(font);
}
}

TrackProperties::TrackProperties(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::TrackProperties)
{
    coasterBox = NULL;
    gaugeLabel = NULL;
    clearanceBox = NULL;
    ui->setupUi(this);
    curTrack = NULL;
    colorPicker = new QColorDialog(this);
    colorPicker->setOption(QColorDialog::ShowAlphaChannel, false);

    // The .ui file has a fixed size; let the layout size the dialog now that
    // it has more rows.
    setMinimumSize(0, 0);
    setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
    layout()->setSizeConstraint(QLayout::SetFixedSize);

    // Coaster type presets set the heartline height.
    coasterBox = new QComboBox(this);
    coasterBox->addItem(tr("Custom"));
    for(int i = 0; i < coasterPresetCount; ++i)
    {
        coasterBox->addItem(QString::fromUtf8(coasterPresets[i].name), i);
    }
    coasterBox->setMaxVisibleItems(20);
    gaugeLabel = new QLabel(this);
    gaugeLabel->setEnabled(false);

    // Custom styles after the built-in ones.
    builtinStyles = ui->styleBox->count();
    clearanceBox = new QComboBox(this);
    clearanceBox->addItem(tr("None"), QString());
    bool firstCustom = true;
    for(const TrackStyle::Info& info : TrackStyle::available())
    {
        if(info.clearance)
        {
            clearanceBox->addItem(info.displayName(), info.path);
        }
        else
        {
            if(firstCustom)
            {
                ui->styleBox->insertSeparator(ui->styleBox->count());
                addHeading(ui->styleBox, tr("Custom styles"));
                firstCustom = false;
            }
            ui->styleBox->addItem(info.displayName(), info.path);
        }
    }
    ui->styleBox->setMaxVisibleItems(25);
    clearanceBox->setMaxVisibleItems(25);

    QGridLayout* grid = ui->gridLayout_3;
    int row = grid->rowCount();
    grid->addWidget(new QLabel(tr("Coaster Type"), this), row, 0);
    grid->addWidget(coasterBox, row, 1, 1, 2);
    grid->addWidget(gaugeLabel, row+1, 1, 1, 2);
    grid->addWidget(new QLabel(tr("Clearance Envelope"), this), row+2, 0);
    grid->addWidget(clearanceBox, row+2, 1, 1, 2);

    connect(coasterBox, SIGNAL(activated(int)), this, SLOT(onCoasterBox_activated(int)));
}

void TrackProperties::onCoasterBox_activated(int index)
{
    if(index <= 0)
    {
        gaugeLabel->clear();
        return;
    }
    const CoasterPreset& preset = coasterPresets[coasterBox->itemData(index).toInt()];
    ui->heartlineBox->setValue(preset.heartline);
    gaugeLabel->setText(tr("Heartline %1 m, gauge %2 m").arg(preset.heartline).arg(preset.gauge));
}

void TrackProperties::selectStyle(QComboBox* box, const QString& path, int fallback)
{
    int index = path.isEmpty() ? -1 : box->findData(path);
    if(index < 0) index = fallback;
    box->setCurrentIndex(index);
}

TrackProperties::~TrackProperties()
{
    delete colorPicker;
    delete ui;
}


void TrackProperties::on_frictionBox_valueChanged(double)
{
}

void TrackProperties::on_heartlineBox_valueChanged(double value)
{
    // Typing a different height leaves the selected coaster type.
    if(!coasterBox) return;
    const int index = coasterBox->currentIndex();
    if(index > 0 && qAbs(coasterPresets[coasterBox->itemData(index).toInt()].heartline - value) > 0.001f)
    {
        coasterBox->setCurrentIndex(0);
        gaugeLabel->clear();
    }
}

void TrackProperties::on_defaultColorButton_released()
{
    colorPicker->setCurrentColor(curTrack->trackColors[0]);
    colorPicker->open(this, SLOT(ondefaultColor_received()));
}

void TrackProperties::ondefaultColor_received()
{
    curTrack->trackColors[0] = colorPicker->selectedColor();
    QPalette palette = ui->defaultColorButton->palette();
    palette.setColor(QPalette::ButtonText, curTrack->trackColors[0]);
    ui->defaultColorButton->setPalette(palette);
    curTrack->trackData->hasChanged = true;
}

void TrackProperties::on_sectionColorButton_released()
{
    colorPicker->setCurrentColor(curTrack->trackColors[1]);
    colorPicker->open(this, SLOT(onsectionColor_received()));
}

void TrackProperties::onsectionColor_received()
{
    curTrack->trackColors[1] = colorPicker->selectedColor();
    QPalette palette = ui->sectionColorButton->palette();
    palette.setColor(QPalette::ButtonText, curTrack->trackColors[1]);
    ui->sectionColorButton->setPalette(palette);
    curTrack->trackData->hasChanged = true;
}

void TrackProperties::on_transitionColorButton_released()
{
    colorPicker->setCurrentColor(curTrack->trackColors[2]);
    colorPicker->open(this, SLOT(ontransitionColor_received()));
}

void TrackProperties::ontransitionColor_received()
{
    curTrack->trackColors[2] = colorPicker->selectedColor();
    QPalette palette = ui->transitionColorButton->palette();
    palette.setColor(QPalette::ButtonText, curTrack->trackColors[2]);
    ui->transitionColorButton->setPalette(palette);
    curTrack->trackData->hasChanged = true;
}

void TrackProperties::on_drawBox_currentIndexChanged(int index)
{
    curTrack->trackData->drawHeartline = index;
}

void TrackProperties::on_styleBox_currentIndexChanged(int)
{
}

void TrackProperties::on_wireframeBox_stateChanged(int)
{
}

void TrackProperties::on_buttonBox_accepted()
{
    if(curTrack->trackData->fFriction != ui->frictionBox->value()) {
        curTrack->trackData->fFriction = ui->frictionBox->value();
        curTrack->trackData->updateTrack(0, 0);

        if(!curTrack->mUndoHandler->busy) {
            undoAction* temp = new undoAction(curTrack, changeTrackFriction);
            temp->toValue = QVariant(ui->frictionBox->value());
            curTrack->mUndoHandler->addAction(temp);
            gloParent->setUndoButtons();
        }
    }

    if(curTrack->trackData->fResistance != ui->resistanceBox->value()*1e-5) {
        curTrack->trackData->fResistance = ui->resistanceBox->value()*1e-5;
        curTrack->trackData->updateTrack(0, 0);

        if(!curTrack->mUndoHandler->busy) {
            undoAction* temp = new undoAction(curTrack, changeTrackResistance);
            temp->toValue = QVariant(ui->resistanceBox->value()*1e-5);
            curTrack->mUndoHandler->addAction(temp);
            gloParent->setUndoButtons();
        }
    }


    if(curTrack->trackData->fHeart != ui->heartlineBox->value()) {
        mnode* anchor = curTrack->trackData->anchorNode;
        glm::vec3 temp = anchor->vPosHeart(curTrack->trackData->fHeart);
        float roll = anchor->fRoll*F_PI/180;
        float pitch = anchor->getPitch()*F_PI/180;
        float yaw = curTrack->trackData->startYaw*F_PI/180;
        float x = -cos(yaw)*temp.z+sin(yaw)*temp.x+curTrack->trackData->startPos.x;
        float y = temp.y+curTrack->trackData->startPos.y;
        float z = cos(yaw)*temp.x+sin(yaw)*temp.z+curTrack->trackData->startPos.z;

        undoAction *tempx, *tempy, *tempz;
        if(!curTrack->mUndoHandler->busy) {
            tempx = new undoAction(curTrack, changeAnchorPosX);
            tempx->fromValue = QVariant(curTrack->trackData->startPos.x);

            tempy = new undoAction(curTrack, changeAnchorPosY);
            tempy->fromValue = QVariant(curTrack->trackData->startPos.y);
            tempy->nextAction = tempx;

            tempz = new undoAction(curTrack, changeAnchorPosZ);
            tempz->fromValue = QVariant(curTrack->trackData->startPos.z);
            tempz->nextAction = tempy;
        }

        curTrack->trackData->fHeart = ui->heartlineBox->value();

        curTrack->trackData->startPos.x = -(cos(yaw)*sin(pitch)*cos(roll)+sin(yaw)*sin(roll))*curTrack->trackData->fHeart + x;
        curTrack->trackData->startPos.y = (cos(pitch)*cos(roll))*curTrack->trackData->fHeart + y;
        curTrack->trackData->startPos.z = (sin(yaw)*sin(pitch)*cos(roll)-cos(yaw)*sin(roll))*curTrack->trackData->fHeart + z;

        curTrack->trackData->updateTrack(0, 0);
        if(!curTrack->mUndoHandler->busy) {
            tempx->toValue = QVariant(curTrack->trackData->startPos.x);
            tempy->toValue = QVariant(curTrack->trackData->startPos.y);
            tempz->toValue = QVariant(curTrack->trackData->startPos.z);

            undoAction* temp = new undoAction(curTrack, changeTrackHeartline);
            temp->toValue = QVariant(ui->heartlineBox->value());
            temp->nextAction = tempz;
            curTrack->mUndoHandler->addAction(temp);
            gloParent->setUndoButtons();
        }
    }


    const int styleIndex = ui->styleBox->currentIndex();
    const QString customStyle = styleIndex >= builtinStyles ? ui->styleBox->currentData().toString() : QString();
    const QString clearanceStyle = clearanceBox->currentData().toString();
    bool styleChanged = false;
    if(styleIndex < builtinStyles && curTrack->trackData->style != (enum trackStyle)styleIndex) {
        curTrack->trackData->style = (enum trackStyle)styleIndex;
        styleChanged = true;
    }
    if(curTrack->trackData->customStyle != customStyle || curTrack->trackData->clearanceStyle != clearanceStyle) {
        curTrack->trackData->customStyle = customStyle;
        curTrack->trackData->clearanceStyle = clearanceStyle;
        styleChanged = true;
    }
    if(styleChanged) {
        curTrack->mMesh->buildMeshes(0);
        curTrack->trackData->hasChanged = true;
    }

    if(curTrack->mMesh->isWireframe != ui->wireframeBox->isChecked()) {
        curTrack->mMesh->isWireframe = ui->wireframeBox->isChecked();
        curTrack->mMesh->buildMeshes(0);
        curTrack->trackData->hasChanged = true;
    }

}

void TrackProperties::on_buttonBox_rejected()
{
    return;
}

void TrackProperties::openForTrack(trackHandler* _curTrack)
{
    if(_curTrack != curTrack) {
        curTrack = _curTrack;

        ui->frictionBox->setValue(curTrack->trackData->fFriction);
        ui->heartlineBox->setValue(curTrack->trackData->fHeart);
        ui->resistanceBox->setValue(curTrack->trackData->fResistance*1e5);

        QPalette palette = ui->defaultColorButton->palette();
        palette.setColor(QPalette::ButtonText, curTrack->trackColors[0]);
        ui->defaultColorButton->setPalette(palette);
        palette.setColor(QPalette::ButtonText, curTrack->trackColors[1]);
        ui->sectionColorButton->setPalette(palette);
        palette.setColor(QPalette::ButtonText, curTrack->trackColors[2]);
        ui->transitionColorButton->setPalette(palette);

        ui->drawBox->setCurrentIndex(curTrack->trackData->drawHeartline);
        ui->wireframeBox->setChecked(curTrack->mMesh->isWireframe);

    }
    // Always refresh the style pickers; they can change without reopening for
    // another track (loading a file, undo).
    selectStyle(ui->styleBox, curTrack->trackData->customStyle, curTrack->trackData->style);
    selectStyle(clearanceBox, curTrack->trackData->clearanceStyle, 0);
    int preset = 0;
    for(int i = 0; i < coasterPresetCount && !preset; ++i)
    {
        if(qAbs(coasterPresets[i].heartline - curTrack->trackData->fHeart) < 0.001f) preset = i + 1;
    }
    coasterBox->setCurrentIndex(preset);
    onCoasterBox_activated(preset);
    this->show();
}
